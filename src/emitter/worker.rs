//! Generate a distinct, isolated specialization for libuv. A function
//! pointer alone carries no proof that its environment is transferable.
//! Resolve the named declaration again with no globals or captures, and
//! check every operation while lowering the worker's actual body.
use super::*;

impl Ty {
    pub(super) fn worker_scalar(&self) -> bool {
        self.integer() || self.float() || self.is("boolean") || self.is("Unit")
    }
    pub(super) fn transferable(&self) -> bool {
        self.worker_scalar() || self.is("AtomicInt") || self.is("IntChannel")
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
