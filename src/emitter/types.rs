//! Concrete types, generic substitutions and the C representation shared by
//! function signatures, storage, callbacks and reflection.

use super::*;
/// Generic bindings for one concrete declaration, including its receiver
/// under `Self`. Ordered keys keep specialization names deterministic.
pub(super) type Sub = BTreeMap<String, Ty>;
/// A resolved type and its ordered arguments. Tuples store element types.
/// Function types store the result after the parameters, even for void.
#[derive(Clone, Debug, Default, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub(super) struct Ty(pub String, pub Vec<Ty>);
impl Ty {
    /// Recover a validated aggregate type from a staged value.
    pub fn from_label(label: &str) -> Self {
        let (name, args) = optimizer::type_parts(label);
        Self(
            name.into(),
            args.iter().map(|t| Self::from_label(t)).collect(),
        )
    }
    pub fn simple(name: &str) -> Self {
        Self(name.into(), vec![])
    }
    pub fn of(name: &str, t: Ty) -> Self {
        Self(name.into(), vec![t])
    }
    pub fn is(&self, name: &str) -> bool {
        self.0 == name
    }
    /// Source-facing name for diagnostics, reflection and constraint errors.
    pub fn label(&self) -> String {
        if self.1.is_empty() {
            return self.0.clone();
        }
        format!(
            "{}[{}]",
            self.0,
            self.1.iter().map(Ty::label).collect::<Vec<_>>().join(", ")
        )
    }
    /// Length-prefix each component to distinguish nested argument lists and
    /// identifiers containing underscores in generated C symbols.
    pub fn key(&self) -> String {
        let mut s = format!("{}_{}", self.0.len(), self.0);
        for t in &self.1 {
            let k = t.key();
            s += &format!("_{}_{k}", k.len());
        }
        s
    }
    pub fn integer(&self) -> bool {
        matches!(
            self.0.as_str(),
            "int"
                | "int16"
                | "int32"
                | "int64"
                | "int128"
                | "byte"
                | "uint"
                | "uint16"
                | "uint32"
                | "uint64"
                | "uint128"
        )
    }
    pub fn float(&self) -> bool {
        matches!(self.0.as_str(), "float32" | "float64")
    }
    /// Map a concrete type to its C ABI spelling. Ref adds exactly one pointer
    /// level. Its ownership and validity information live in the runtime ledger.
    pub fn c(&self) -> String {
        match self.0.as_str() {
            "void" | "Never" => "void",
            "boolean" => "bool",
            "byte" | "Unit" => "uint8_t",
            "Task" => "lm_Task *",
            // The runtime owns native handles. Landmark copies share identity,
            // descriptor state and close semantics with the original object.
            "TcpListener" | "TcpConnection" | "UdpSocket" | "Datagram" | "PipeListener" | "PipeConnection" | "File" | "FileInfo" | "FileEvent" => "lm_IO *",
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
    /// Bind the owner's type arguments once before resolving fields or methods.
    pub(super) fn sub(&self, t: &Ty) -> Res<Sub> {
        let mut sub = Sub::from([("Self".into(), t.clone())]);
        if let Some(&id) = self.symbols.types.get(&t.0) {
            let template = match &self.node(id).value {
                AstValue::Class(c) => &c.generic_template,
                AstValue::Enum(e) => &e.generic_template,
                _ => return Ok(sub),
            };
            let params = template
                .as_ref()
                .map(|g| g.list.as_slice())
                .unwrap_or_default();
            if t.1.len() != params.len() {
                return Err(format!("{} expects {} type arguments", t.0, params.len()));
            }
            for (p, v) in params.iter().zip(&t.1) {
                self.bind(&mut sub, p, v)?;
            }
        }
        Ok(sub)
    }
    /// Apply the generic parameter's positive or negative base filters before
    /// exposing its concrete type to the remainder of the declaration.
    pub(super) fn bind(&self, sub: &mut Sub, p: &DataType, v: &Ty) -> Res<()> {
        let node = self.node(p.type_data.ok_or("Missing generic parameter")?);
        self.symbols.validate_argument(self.a, node, &v.0)?;
        sub.insert(node.id.clone(), v.clone());
        Ok(())
    }
    /// Resolve a parsed type under the caller's current generic substitutions.
    pub(super) fn ty(&self, d: &DataType, sub: &Sub) -> Res<Ty> {
        self.resolve_type(d, sub, 0)
    }
    /// Follow aliases and nested type operands with a bounded recursion depth.
    /// Reject unresolved names and illegal element types before layout.
    fn resolve_type(&self, d: &DataType, sub: &Sub, depth: usize) -> Res<Ty> {
        if depth > 64 {
            return Err("Recursive type alias".into());
        }
        let name = d.typename.split('[').next().unwrap();
        if let Some(t) = sub.get(name) {
            return Ok(t.clone());
        }
        let ns = d
            .type_data
            .and_then(|i| self.node(i).context)
            .unwrap_or(NULL_NODE);
        let key = self.symbols.type_key(ns, name)?;
        let name = key.as_str();
        let mut args = vec![];
        let nested = |x: &DataType| self.resolve_type(x, sub, depth + 1);
        if matches!(name, "tuple" | "fn") {
            let Some(id) = d.type_data else {
                return Ok(Ty::simple("void"));
            };
            let n = self.node(id);
            let ft = n.as_functional_type();
            let params = if let Some(f) = ft {
                &f.params
            } else {
                &n.as_block().ok_or("Malformed tuple type")?.children
            };
            for &p in params {
                args.push(nested(
                    self.node(p)
                        .type_operand
                        .as_ref()
                        .ok_or("Missing nested type")?,
                )?);
            }
            if let Some(f) = ft {
                args.push(
                    f.return_type
                        .as_ref()
                        .map(nested)
                        .transpose()?
                        .unwrap_or_else(|| Ty::simple("void")),
                );
            }
        } else {
            if let Some(&id) = self.symbols.types.get(name) {
                if let Some(alias) = &self.node(id).type_operand {
                    // Bind arguments in the caller first. A parameter of the
                    // alias may deliberately shadow a caller type variable.
                    let params = self
                        .node(id)
                        .as_type_alias()
                        .and_then(|a| a.generic_template.as_ref())
                        .map(|g| g.list.as_slice())
                        .unwrap_or_default();
                    let given = d
                        .template
                        .as_ref()
                        .map(|g| g.list.as_slice())
                        .unwrap_or_default();
                    if params.len() != given.len() {
                        return Err(format!("{name} expects {} type arguments", params.len()));
                    }
                    let mut local = Sub::new();
                    for (p, arg) in params.iter().zip(given) {
                        self.bind(&mut local, p, &nested(arg)?)?;
                    }
                    return self.resolve_type(alias, &local, depth + 1);
                }
            } else {
                return Err(format!("Unknown type {name}"));
            }
            if let Some(t) = &d.template {
                for arg in &t.list {
                    args.push(nested(arg)?);
                }
            }
        }
        let ty = Ty(name.into(), args);
        if !matches!(name, "tuple" | "fn") {
            self.sub(&ty)?;
        }
        if ty.1.iter().any(|t| t.is("void") || t.is("Never")) && !ty.is("fn") {
            return Err(format!("Invalid element type in {}", ty.label()));
        }
        Ok(ty)
    }
    /// Return fields in layout order, substituting the concrete owner's arguments.
    pub(super) fn fields(&self, t: &Ty) -> Res<Vec<(String, Ty)>> {
        if t.is("tuple") {
            return Ok(t
                .1
                .iter()
                .enumerate()
                .map(|(i, v)| (i.to_string(), v.clone()))
                .collect());
        }
        let Some(c) = self
            .symbols
            .types
            .get(&t.0)
            .and_then(|&id| self.node(id).as_class())
        else {
            return Ok(vec![]);
        };
        let sub = self.sub(t)?;
        let mut out = vec![];
        for &id in &c.children.children {
            let n = self.node(id);
            if let Some(v) = n.as_variable() {
                out.push((n.id.clone(), self.ty(v.data_type.as_ref().unwrap(), &sub)?));
            }
        }
        Ok(out)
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
        if let Some(&id) = self.codes.get(t) {
            return Ok(id);
        }
        if t.key().len() > 2048 {
            return Err("Unbounded generic type expansion".into());
        }
        let code = self.codes.len() + 32;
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
        Ok(code)
    }
}
