//! Tagged unions and exhaustive pattern selection.

use super::*;
impl Generator<'_> {
    pub(super) fn is_enum(&self, t: &Ty) -> bool {
        self.semantics().is_enum(t)
    }
    pub(super) fn variants(&self, t: &Ty) -> Res<Vec<(String, Vec<Ty>)>> {
        self.semantics().variants(t)
    }
    /// Validate the payload and initialize only the selected union member.
    pub(super) fn construct(
        &mut self,
        s: &Scope,
        t: Ty,
        name: &str,
        args: Vec<Value>,
    ) -> Res<Value> {
        self.symbols
            .variant_access(self.a, &s.access(), &t.0, name)?;
        let variants = self.variants(&t)?;
        let (tag, (_, params)) = variants
            .iter()
            .enumerate()
            .find(|(_, v)| v.0 == name)
            .ok_or_else(|| format!("Unknown variant {name}"))?;
        if params.len() != args.len() {
            return Err(format!("{name} expects {} arguments", params.len()));
        }
        self.register(&t)?;
        let mut init = format!("({{ {} variant_value={{.tag={tag}}}; ", t.c());
        for (i, (p, v)) in params.iter().zip(args).enumerate() {
            init += &format!(
                "variant_value.data.v_{name}.p{i}={}; ",
                self.convert(v, p, false)?.transfer()
            );
        }
        Ok(Value::new(t, init + "variant_value; })"))
    }
    /// Evaluate the subject once and bind payload names within the matching arm.
    /// Require a single result type and exhaustive, distinct tags. A corrupted
    /// runtime tag must fail before any inactive union member is read.
    pub(super) fn match_expr(
        &mut self,
        s: &Scope,
        id: NodeId,
        m: &LmkMatchBody,
        expected: Option<&Ty>,
    ) -> Res<Value> {
        let x = self.expr(s, m.conditional.ok_or("Empty match")?, None)?;
        let variants = self.variants(&x.ty)?;
        let mut arms = String::new();
        let mut seen = HashSet::new();
        let mut result = expected.cloned();
        for (pattern, body) in &m.entries {
            let mut local = s.clone();
            let p = self.node(*pattern);
            let p = if let Some(r) = p.as_property_reference() {
                self.node(r.value.unwrap())
            } else {
                p
            };
            let (tag, (_, params)) = variants
                .iter()
                .enumerate()
                .find(|(_, v)| v.0 == p.id)
                .ok_or_else(|| error(p, "Unknown pattern"))?;
            self.symbols
                .variant_access(self.a, &s.access(), &x.ty.0, &p.id)?;
            if !seen.insert(tag) {
                return Err(error(p, "Duplicate pattern"));
            }
            let bindings = p
                .as_function_call()
                .map(|c| self.args(c))
                .unwrap_or_default();
            if params.len() != bindings.len() {
                return Err(error(p, "Incorrect pattern arity"));
            }
            for (i, (param, var)) in params.iter().zip(bindings).enumerate() {
                let name = &self.node(var).id;
                if name != "_" {
                    local.vars.insert(
                        name.clone(),
                        Value::new(param.clone(), format!("subject_{id}.data.v_{}.p{i}", p.id))
                            .place(false),
                    );
                }
            }
            let [v] = body.children.as_slice() else {
                return Err(error(p, "Expected a match expression arm"));
            };
            let val = self.expr(&local, *v, result.as_ref())?;
            if val.ty.is("Never") {
                arms += &format!("case {tag}: {};\n", val.code);
            } else {
                let target = result.get_or_insert(val.ty.clone());
                let value = self.convert(val, target, false)?;
                if target.is("void") {
                    arms += &format!("case {tag}: {}; break;\n", value.code);
                } else {
                    arms += &format!("case {tag}: match_{id}={}; break;\n", value.code);
                }
            }
        }
        if seen.len() != variants.len() {
            return Err("Non-exhaustive match".into());
        }
        // A match used for effects (such as reporting a cancelled task)
        // has no C result slot. Still evaluate exactly one selected arm.
        let t = result.unwrap_or_else(|| Ty::simple("Never"));
        let (slot, output) = if t.is("void") || t.is("Never") {
            (String::new(), "(void)0".to_string())
        } else {
            (
                format!("{} match_{id}={{0}}; ", t.c()),
                format!("match_{id}"),
            )
        };
        Ok(Value::new(t,format!(
            "({{ {} subject_{id}={}; {slot}switch(subject_{id}.tag){{{arms}default:lm_fail(\"Invalid enum tag\");}} {output}; }})",
            x.ty.c(),x.code
        )))
    }
}
