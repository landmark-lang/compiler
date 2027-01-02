//! Translate resolved Landmark types to their C representations. The same
//! type identities are shared with the interpreter and base contract checks.
use super::*;

impl Ty {
    /// Map a concrete type to its C ABI spelling. Ref adds exactly one pointer
    /// level. Its ownership and validity information live in the runtime ledger.
    pub fn c(&self) -> String {
        match self.0.as_str() {
            "void" | "Never" => "void",
            "boolean" => "bool",
            "byte" | "Unit" => "uint8_t",
            "Context" => "lmk_Lifetime *",
            "Task" => "lm_Task *",
            "MutexGate" => "lm_Mutex *",
            "Condition" => "lm_Condition *",
            "DynamicLibrary" => "lm_Library *",
            "ChildProcess" => "lm_Child *",
            "ProcessStatus" | "ProcessOutput" => "lm_ProcessOutput *",
            "SharedRef" => "lm_Shared *",
            "AtomicRef" => "lm_AtomicRef *",
            "AtomicInt" => "lm_Atomic *",
            "IntChannel" => "lm_Channel *",
            "TaskGroup" => "lm_Group *",
            "CancellationSource" | "CancellationToken" => "lm_Cancellation *",
            // The runtime owns native handles. Landmark copies share identity,
            // descriptor state and close semantics with the original object.
            name if optimizer::host_snapshot(name) => "lm_Host *",
            name if optimizer::io_object(name) => "lm_IO *",
            "int" | "int64" => "int64_t",
            "uint" | "uint64" => "uint64_t",
            "int16" => "int16_t",
            "int32" => "int32_t",
            "uint16" => "uint16_t",
            "uint32" => "uint32_t",
            "int128" => "__int128",
            "uint128" => "unsigned __int128",
            "float32" => "float",
            "float64" => "double",
            "any" => "void *",
            "ByteArray" => "uint8_t *",
            "string" => "lmk_String",
            "Array" => "lmk_Array",
            "Environment" => "lmk_Environment",
            "Ref" => return format!("{} *", self.1[0].c()),
            _ => return format!("lm_{}", self.key()),
        }
        .into()
    }
}
impl Generator<'_> {
    pub(super) fn semantics(&self) -> Semantics<'_> {
        Semantics {
            a: self.a,
            symbols: &self.symbols,
        }
    }

    pub(super) fn sub(&self, t: &Ty) -> Res<Sub> {
        self.semantics().owner(t)
    }

    pub(super) fn ty(&self, d: &DataType, sub: &Sub) -> Res<Ty> {
        self.semantics().ty(d, sub)
    }

    /// Return fields in layout order, substituting the concrete owner's arguments.
    pub(super) fn fields(&self, t: &Ty) -> Res<Vec<(String, Ty)>> {
        self.semantics().fields(t)
    }
    /// Reserve one runtime code and emit one layout per concrete type.
    ///
    /// Reserve the code before descending into fields so pointer recursion can
    /// refer to a forward declaration. By-value fields need a complete layout
    /// before their owner. The first 32 codes are reserved for runtime use.
    pub(super) fn register(&mut self, t: &Ty) -> Res<usize> {
        if t.is("void") || t.is("Never") {
            return Ok(0);
        }
        // Follow concrete fields and generic arguments below, so a hosted
        // handle cannot enter a static image inside another record.
        if self.freestanding
            && (optimizer::io_object(&t.0)
                || matches!(
                    t.0.as_str(),
                    "Context"
                        | "Task"
                        | "Environment"
                        | "Ref"
                        | "fn"
                        | "any"
                        | "ByteArray"
                        | "int128"
                        | "uint128"
                )
                || self.semantics().destructor(t).is_some())
        {
            return Err(format!(
                "Freestanding does not support {} or its runtime services",
                t.label()
            ));
        }
        if let Some(&id) = self.codes.get(t) {
            return Ok(id);
        }
        if t.key().len() > 2048 {
            return Err("Unbounded generic type expansion".into());
        }
        let layout = self.semantics().layout(t)?;
        if t.is("SharedRef") || t.is("AtomicRef") {
            self.shared_payload(t)?;
        }
        if t.is("Array") {
            if let Some(elem) = t.1.first() {
                self.semantics().require_copyable(elem, "Array")?;
            }
        }
        let code = self.symbols.registry.id(t);
        self.codes.insert(t.clone(), code);
        let c = t.c();
        let compound = c.starts_with("lm_") && !c.contains('*');
        if compound {
            self.forwards += &format!("typedef struct {c} {c};\n");
        }
        for arg in &t.1 {
            self.register(arg)?;
        }
        if !compound {
            self.assert_layout(&c, &layout);
            return Ok(code);
        }
        let mut body = String::new();
        if t.is("fn") {
            let (result, params) = t.1.split_last().ok_or("Missing function result")?;
            body += &format!(
                "void *env; {} (*call)(void *{});",
                result.c(),
                params
                    .iter()
                    .map(|p| format!(", {}", p.c()))
                    .collect::<String>()
            );
        } else if self.is_enum(t) {
            body += "unsigned tag; union { ";
            let variants = self.variants(t)?;
            for (name, _) in &variants {
                self.symbols.registry.variant(t, name);
            }
            // Ref.deref and zero initialization share this standard-library ABI.
            if t.is("Option") && variants != [("None".into(), vec![]), ("Some".into(), t.1.clone())]
            {
                return Err("Option[T] requires None followed by Some(T)".into());
            }
            for (name, params) in variants {
                body += "struct { unsigned char marker; ";
                for (i, p) in params.iter().enumerate() {
                    self.register(p)?;
                    body += &format!("{} p{i}; ", p.c());
                }
                body += &format!("}} v_{name}; ");
            }
            body += "} data;";
        } else {
            for (field, ty) in self.fields(t)? {
                self.register(&ty)?;
                body += &format!("{} f_{field}; ", ty.c());
            }
            if body.is_empty() {
                body += "unsigned char marker;";
            }
        }
        self.definitions += &format!("struct {c} {{ {body} }};\n");
        self.assert_layout(&c, &layout);
        Ok(code)
    }

    /// Reject an ABI disagreement at compile time instead of letting it
    /// change a buffer length or field offset in a running application.
    fn assert_layout(&mut self, c: &str, layout: &crate::semantic::layout::Layout) {
        self.definitions+=&format!("_Static_assert(sizeof({c})=={} && _Alignof({c})=={}, \"Landmark ABI layout mismatch\");\n",layout.size,layout.align);
    }
}
