//! The generated ownership barriers know the exact type of each value.
//! A borrow within its own lifetime is free. An escaping descriptor keeps
//! its entire backing arena alive, including unrelated objects in it.
//! For by-value aggregates walk the instantiated fields or active variant.
//! Arrays, boxes and captures install their own edges when written.
use super::*;

impl Generator<'_> {
    pub(super) fn hold(&self, ty: &Ty, owner: &str, value: &str) -> Res<String> {
        if self.freestanding
            || ty.integer()
            || ty.float()
            || matches!(
                ty.0.as_str(),
                "Unit" | "Environment" | "boolean" | "void" | "Never"
            )
        {
            return Ok(String::new());
        }
        let ptr = match ty.0.as_str() {
            "Context" if owner == "lm_caller()" => {
                return Ok(format!("lm_return_context({value}); "))
            }
            "Context" => return Ok(format!("lm_region_depend({owner},{value}); ")),
            "string" | "Array" => format!("({value}).data"),
            "fn" => format!("({value}).env"),
            _ if ty.c().ends_with('*') => value.to_owned(),
            _ if self.is_enum(ty) => {
                let mut cases = String::new();
                for (tag, (name, fields)) in self.variants(ty)?.iter().enumerate() {
                    let mut body = String::new();
                    for (i, t) in fields.iter().enumerate() {
                        body += &self.hold(t, owner, &format!("({value}).data.v_{name}.p{i}"))?;
                    }
                    if !body.is_empty() {
                        cases += &format!("case {tag}: {body}break; ");
                    }
                }
                return Ok(if cases.is_empty() {
                    String::new()
                } else {
                    format!("switch(({value}).tag){{{cases}default:break;}} ")
                });
            }
            _ => {
                let mut body = String::new();
                for (key, t) in self.fields(ty)? {
                    body += &self.hold(&t, owner, &format!("({value}).f_{key}"))?;
                }
                return Ok(body);
            }
        };
        if owner == "lm_caller()" {
            return Ok(format!("lm_return_hold({ptr}); "));
        }
        Ok(format!("lm_region_hold({owner},{ptr}); "))
    }

    /// Context literals are addresses of lifetime descriptors, not pointers
    /// to the stored values. Resolve __local at the call site, before entry
    /// into the allocating callee. Never manufacture a receiver context.
    pub(super) fn context_literal(&self, s: &Scope, literal: &str) -> Res<Value> {
        if self.freestanding {
            return Err("Freestanding has no runtime lifetime or allocator".into());
        }
        if s.worker {
            return Err("Worker isolation forbids contexts".into());
        }
        let code = match literal {
            "__static" | "$static" => "__static",
            "__local" | "$local" => "lm_local()",
            "__object" | "$object" if s.receiver => "lm_object()",
            "__object" | "$object" => return Err("__object requires an enclosing receiver".into()),
            _ => return Err(format!("Unknown context {literal}")),
        };
        Ok(Value::new(Ty::simple("Context"), code))
    }
}
