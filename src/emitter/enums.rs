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
        let plan = self.semantics().match_plan(&s.access(), &x.ty.0, m)?;
        let mut result = expected.cloned();
        for arm in plan {
            let mut local = s.clone();
            for tag in &arm.tags {
                arms += &format!("case {tag}: ");
            }
            let (variant, params) = &variants[arm.tags[0]];
            // Snapshot the subject once. The fallback binds that complete
            // value without touching an unknown union member.
            let mut bind = |id: NodeId, ty: &Ty, code: String| {
                let name = &self.node(id).id;
                if name != "_" {
                    if let Some(facts) = self.facts.as_mut() {
                        facts.types.entry(id).or_default().insert(ty.clone());
                    }
                    local.comptime.remove(name);
                    local
                        .vars
                        .insert(name.clone(), Value::new(ty.clone(), code).place(false));
                }
            };
            if let Some(binding) = arm.whole {
                bind(binding, &x.ty, format!("subject_{id}"));
            }
            for (i, (param, binding)) in params.iter().zip(arm.bindings).enumerate() {
                bind(
                    binding,
                    param,
                    format!("subject_{id}.data.v_{variant}.p{i}"),
                );
            }
            let val = self.expr(&local, arm.expression, result.as_ref())?;
            if val.ty.is("Never") {
                arms += &format!("{};\n", val.code);
            } else {
                let target = result.get_or_insert(val.ty.clone());
                let value = self.convert(val, target, false)?;
                if target.is("void") {
                    arms += &format!("{}; break;\n", value.code);
                } else {
                    arms += &format!("match_{id}={}; break;\n", value.code);
                }
            }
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
        // A match on a temporary borrows the active payload until the
        // selected arm finishes. Named subjects retain their lexical owner.
        let subject = self.temporary_binding(&format!("subject_{id}"), &x, &t, false)?;
        Ok(Value::new(t,format!(
            "({{ {subject}{slot}switch(subject_{id}.tag){{{arms}default:lm_fail(\"Invalid enum tag\");}} {output}; }})"
        )))
    }
}
