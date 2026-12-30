//! User C imports cross two boundaries. Landmark checks lexical permission and
//! representation even for unused declarations. The host compiler checks the
//! selected C prototype against its header in an isolated translation unit.
//! No user header or preprocessor definition enters the runtime or package C.
use crate::{
    ast::{NodeId, FLAG_COMPTIME, FLAG_EXPORTED, FLAG_NATIVE, FLAG_UNSAFE},
    resolver::symbols::attr,
    semantic::{Semantics, Sub, Ty},
};

/// An already validated import. The public prototype names the generated
/// adapter, never the foreign symbol. This permits aliases and static inlines.
#[derive(Clone)]
pub struct Bridge {
    pub(crate) name: String,
    pub(crate) prototype: String,
    pub(crate) symbol: String,
    pub(crate) contract: String,
    pub(crate) source: String,
    pub(crate) unit: String,
    /// Landmark parameter indices narrowed to size_t on smaller hosts.
    sizes: Vec<usize>,
    /// Arrays explicitly lent to a foreign byte writer for this call only.
    writable: Vec<usize>,
}

/// Reject tokens that could escape a header name or introduce C syntax.
/// The actual C compiler still diagnoses keywords and absent declarations.
fn identifier(s: &str) -> bool {
    s.starts_with(|ch: char| ch.is_ascii_alphabetic() || ch == '_')
        && s.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'_')
}

/// Managed pointers only expose scalar storage. In particular C cannot
/// overwrite an arena dependency, closure environment or another pointer.
fn scalar(t: &Ty) -> bool {
    t.1.is_empty() && (t.integer() || t.float() || t.is("boolean"))
}

impl Bridge {
    /// Build both sides from the same resolved signature, after alias expansion.
    /// The signature in the header is checked before C can implicitly convert
    /// an argument, discard qualifiers or truncate a return value.
    pub(crate) fn resolve(ctx: Semantics<'_>, id: NodeId) -> Result<Self, String> {
        let n = ctx.node(id);
        let f = n.as_function().unwrap();
        if n.flags & FLAG_UNSAFE == 0 {
            return Err("C declarations require unsafe foreign fn".into());
        }
        if n.flags & FLAG_NATIVE == 0
            || n.flags & (FLAG_EXPORTED | FLAG_COMPTIME) != 0
            || f.generic_template.is_some()
            || f.params
                .iter()
                .any(|&p| ctx.node(p).flags & FLAG_COMPTIME != 0)
            || n.attributes
                .iter()
                .any(|(key, _)| !matches!(key.as_str(), "header" | "symbol" | "cSize" | "cMutable"))
        {
            return Err("Expected a non-generic, bodyless unsafe foreign fn with only #header, #symbol, #cSize and #cMutable".into());
        }
        let header = attr(n, "header").ok_or("C imports require #header(\"name.h\")")?;
        if !header.split('/').all(|part| {
            !matches!(part, "" | "." | "..")
                && part
                    .bytes()
                    .all(|b| b.is_ascii_alphanumeric() || b"_.-+".contains(&b))
        }) {
            return Err("Invalid C header path".into());
        }
        let symbol = attr(n, "symbol").unwrap_or(&n.id);
        if !identifier(symbol) || symbol.starts_with("lm_cbridge_") {
            return Err("Invalid C symbol name".into());
        }
        let sig = ctx.signature(id, &Sub::new())?;
        if !(scalar(&sig.result)
            || sig.result.is("void")
            || sig.result.is("any")
            || sig.result.is("ByteArray"))
        {
            return Err(format!(
                "Unsupported C return type {}. Use a scalar or an opaque any handle",
                sig.result.label()
            ));
        }
        // Equal widths are insufficient for C function compatibility.
        // On Darwin, for instance, size_t and uint64_t are distinct types.
        let mut sizes = vec![];
        let mut returns_size = false;
        if let Some(names) = attr(n, "cSize") {
            for label in names.split(',').map(str::trim) {
                if label == "return" && sig.result.is("uint") && !returns_size {
                    returns_size = true;
                } else if let Some(i) = f
                    .params
                    .iter()
                    .position(|&p| ctx.node(p).id == label)
                    .filter(|i| sig.params[*i].is("uint") && !sizes.contains(i))
                {
                    sizes.push(i);
                } else {
                    return Err(format!(
                        "#cSize requires unique uint parameters or a uint return: {label}"
                    ));
                }
            }
        }
        // A mutable local binding and a mutable C pointer are independent
        // contracts. Never silently discard const on an existing binding.
        let mut writable = Vec::new();
        if let Some(names) = attr(n, "cMutable") {
            for label in names.split(',').map(str::trim) {
                let index = f
                    .params
                    .iter()
                    .position(|&p| ctx.node(p).id == label)
                    .filter(|i| {
                        sig.params[*i] == Ty::of("Array", Ty::simple("byte"))
                            && !writable.contains(i)
                    })
                    .ok_or_else(|| {
                        format!("#cMutable requires unique Array[byte] parameters: {label}")
                    })?;
                writable.push(index);
            }
        }
        let mut types = Vec::new();
        for (i, t) in sig.params.iter().enumerate() {
            if sizes.contains(&i) {
                types.push("size_t".into());
                continue;
            }
            if scalar(t)
                || t.is("any")
                || t.is("ByteArray")
                || (t.is("Ref") && matches!(t.1.as_slice(), [inner] if scalar(inner)))
            {
                types.push(t.c());
            } else if t.is("string") {
                types.push("const char *".into());
            } else if t == &Ty::of("Array", Ty::simple("byte")) {
                let pointer = if writable.contains(&i) {
                    "uint8_t *"
                } else {
                    "const uint8_t *"
                };
                types.extend([pointer.into(), "size_t".into()]);
            } else {
                return Err(format!("Unsupported C parameter type {}. Use a C shim for aggregate or callback arguments", t.label()));
            }
        }
        let output = if returns_size {
            "size_t".into()
        } else {
            sig.result.c()
        };
        let mut parameters = Vec::new();
        let mut arguments = Vec::new();
        for (i, ty) in types.iter().enumerate() {
            parameters.push(format!("{ty} lm_arg_{i}"));
            arguments.push(format!("lm_arg_{i}"));
        }
        if types.is_empty() {
            types.push("void".into());
            parameters.push("void".into());
        }
        let contract = format!("{output} (*)({})", types.join(", "));
        let ns = &ctx.node(n.context.unwrap()).id;
        let package = ns
            .split("::")
            .next()
            .unwrap()
            .replace(|ch: char| !ch.is_ascii_alphanumeric(), "_");
        let name = format!("lm_cbridge_{package}_{id}");
        let decl = format!("{output} {name}({})", parameters.join(", "));
        let ret = if sig.result.is("void") { "" } else { "return " };
        let args = arguments.join(", ");
        let unit = format!(
            r#"#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <{header}>
_Static_assert(_Generic(&{symbol}, {contract}: 1, default: 0), "C signature mismatch for {symbol}");
{decl} {{ {ret}({symbol})({args}); }}
"#
        );
        Ok(Self {
            sizes,
            writable,
            name,
            prototype: format!("{decl};\n"),
            source: n.source.clone(),
            symbol: symbol.into(),
            contract,
            unit,
        })
    }

    /// Evaluate every Landmark expression exactly once in source order. Do
    /// pointer checks last, as a later argument can suspend or delete a box.
    /// A short-lived frame owns terminated copies until the C call returns.
    pub(crate) fn call<'a>(
        &self,
        id: NodeId,
        args: impl Iterator<Item = (&'a Ty, &'a str)>,
    ) -> (String, String) {
        let mut setup = String::new();
        let mut checks = String::new();
        let mut values = vec![];
        let mut strings = false;
        for (i, (ty, expr)) in args.enumerate() {
            let v = format!("lm_in_{id}_{i}");
            setup += &format!("{} {v}={expr}; ", ty.c());
            if self.sizes.contains(&i) {
                checks += &format!(r#"if ({v} > SIZE_MAX) lm_fail("C size_t overflow"); "#);
            }
            if ty.is("string") {
                strings = true;
                checks += &format!(
                    r#"if ({v}.length && __builtin_memchr({v}.data,0,{v}.length)) lm_fail("Embedded NUL in C string");
                    const char *{v}_z=(const char *)lm_text((const char *){v}.data,{v}.length).data; "#
                );
                values.push(format!("{v}_z"));
            } else if ty.is("Array") {
                if self.writable.contains(&i) {
                    checks += &format!(
                        r#"if ({v}.length && ({v}.width != 1 || !lm_writable({v}.data,{v}.length))) lm_fail("Invalid C output buffer"); "#
                    );
                    values.push(format!("(uint8_t *){v}.data"));
                } else {
                    values.push(format!("(const uint8_t *){v}.data"));
                }
                values.push(format!("{v}.length"));
            } else {
                if ty.is("Ref") {
                    checks += &format!(
                        r#"if ({v} && !lm_writable({v},sizeof(*{v}))) lm_fail("Invalid or read-only C reference"); "#
                    );
                }
                values.push(v);
            }
        }
        if strings {
            setup += "LM_FRAME(NULL,NULL); ";
        }
        setup += &checks;
        (setup, format!("{}({})", self.name, values.join(", ")))
    }
}
