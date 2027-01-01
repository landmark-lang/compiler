//! Generate a distinct, isolated specialization for libuv. A function
//! pointer alone carries no proof that its environment is transferable.
//! Resolve the named declaration again with no globals or captures, and
//! check every operation while lowering the worker's actual body.
use super::*;

/// The compiler and editor share the pool worker allowlist. These native
/// operations touch only synchronized storage and cannot park a coroutine.
pub(super) fn permitted_method(n: &AstNode) -> bool {
    matches!(
        attr(n, "intrinsic"),
        Some("shared_read" | "atomic_ref_read")
    ) || matches!(
        attr(n, "native"),
        Some(
            "lm_atomic_load"
                | "lm_atomic_store"
                | "lm_atomic_compare"
                | "lm_atomic_add"
                | "lm_channel_send"
                | "lm_channel_receive_or"
                | "lm_channel_size"
                | "lm_channel_closed"
                | "lm_channel_close"
        )
    )
}

impl Ty {
    pub(super) fn worker_scalar(&self) -> bool {
        self.integer() || self.float() || self.is("boolean") || self.is("Unit")
    }
    pub(super) fn transferable(&self) -> bool {
        self.worker_scalar()
            || self.is("AtomicInt")
            || self.is("IntChannel")
            || self.is("SharedRef")
            || self.is("AtomicRef")
    }
}

impl Generator<'_> {
    pub(super) fn worker_adapter(
        &mut self,
        work: &Value,
        input: &Value,
        result: &Ty,
    ) -> Res<String> {
        let id = work
            .named
            .ok_or("parallel requires a named function without captures")?;
        if !input.ty.transferable() || !result.worker_scalar() {
            return Err(
                "parallel expects a scalar or synchronized input and a scalar result".into(),
            );
        }
        let node = self.node(id);
        if node.flags & (FLAG_EXTERNAL | FLAG_NATIVE) != 0
            || attr(node, "native").is_some()
            || attr(node, "intrinsic").is_some()
        {
            return Err("parallel requires a Landmark function body".into());
        }
        let sig = self.specialize_mode(id, Sub::new(), None, &BTreeMap::new(), true)?;
        if sig.params != [input.ty.clone()] || sig.result != *result {
            return Err("Incorrect worker signature".into());
        }
        let adapter = format!("lm_parallel_{id}");
        if self.seen.insert(adapter.clone()) {
            self.body+=&format!("static void {adapter}(void *input,void *output){{*({} *)output={}(*({} *)input);}}\n",result.c(),sig.name,input.ty.c());
        }
        Ok(format!(
            "lm_parallel({adapter},&{},sizeof({}),sizeof({}))",
            input.code,
            input.ty.c(),
            result.c()
        ))
    }
}

impl Generator<'_> {
    /// A published snapshot can outlive the thread that created it. Reuse
    /// the stricter thread *result* rules, including for each array element.
    /// Only the outermost string/array descriptor has a deep-copy adapter.
    pub(super) fn shared_payload(&self, handle: &Ty) -> Res<()> {
        let [payload] = handle.1.as_slice() else {
            return Err("Expected one shared payload type".into());
        };
        if payload.is("string") {
            return Ok(());
        }
        let flat = if payload.is("Array") {
            payload.1.first().ok_or("Missing shared array element")?
        } else {
            payload
        };
        self.thread_payload(flat, false).map_err(|_| format!(
            "{} requires pointer-free, copyable data, a string or an array of pointer-free values", handle.label()
        ))
    }

    /// Check the entire by-value layout before copying bytes between loops.
    /// Input handles borrow their parent arena through the joining task.
    /// The child arena is gone by join, so outputs cannot carry handles.
    fn thread_payload(&self, ty: &Ty, input: bool) -> Res<()> {
        if ty.worker_scalar() || (input && ty.transferable()) {
            return Ok(());
        }
        if !ty.c().ends_with('*')
            && !ty.is("Array")
            && !ty.is("string")
            && !ty.is("fn")
            && !ty.is("Environment")
            && self.semantics().destructor(ty).is_none()
        {
            if self.is_enum(ty) {
                for (_, fields) in self.variants(ty)? {
                    for field in fields {
                        self.thread_payload(&field, input)?;
                    }
                }
                return Ok(());
            }
            let fields = self.fields(ty)?;
            if !fields.is_empty() {
                for (_, field) in fields {
                    self.thread_payload(&field, input)?;
                }
                return Ok(());
            }
        }
        Err(format!(
            "Thread.start cannot transfer {} as {} across event loops",
            ty.label(),
            if input { "input" } else { "output" }
        ))
    }

    /// A dedicated OS thread can execute the ordinary resumable ABI. Only
    /// the function identity crosses the boundary, never a closure environment.
    pub(super) fn thread_adapter(
        &mut self,
        work: &Value,
        input: Option<&Value>,
        result: &Ty,
    ) -> Res<String> {
        let id = work
            .named
            .ok_or("Thread.start requires a named function without captures")?;
        let node = self.node(id);
        if node.flags & (FLAG_EXTERNAL | FLAG_NATIVE) != 0
            || attr(node, "native").is_some()
            || attr(node, "intrinsic").is_some()
            || self.symbols.bridges.contains_key(&id)
        {
            return Err("Thread.start requires a Landmark function body".into());
        }
        let sig = self.signature(id, &Sub::new())?;
        if sig.params.len() != usize::from(input.is_some())
            || sig.params.first() != input.map(|v| &v.ty)
            || !(sig.result == *result || (sig.result.is("void") && result.is("Unit")))
        {
            return Err("Incorrect thread entry signature".into());
        }
        self.thread_payload(result, false)?;
        self.semantics().require_copyable(result, "Thread.start")?;
        let (param, source) = if let Some(value) = input {
            self.thread_payload(&value.ty, true)?;
            self.semantics()
                .require_copyable(&value.ty, "Thread.start")?;
            (
                format!(",*({} *)raw", value.ty.c()),
                format!("&{},sizeof({})", value.code, value.ty.c()),
            )
        } else {
            (String::new(), "NULL,0".into())
        };
        let adapter = format!("lm_entry_{id}");
        if self.seen.insert(adapter.clone()) {
            let call = format!("lm_adapter_{id}(NULL{param})");
            let store = if sig.result.is("void") {
                format!("{call}; *(uint8_t *)out=0;")
            } else {
                format!("*({} *)out={call};", result.c())
            };
            self.body += &format!("static void {adapter}(void *raw,void *out){{{store}}}\n");
        }
        Ok(format!(
            "lm_thread_start({adapter},{source},sizeof({}))",
            result.c()
        ))
    }
}
