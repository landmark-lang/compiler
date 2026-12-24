//! Tagged unions and exhaustive pattern selection.

use super::*;
impl Generator<'_> {
    pub(super) fn is_enum(&self, t: &Ty) -> bool {
        self.symbols
            .types
            .get(&t.0)
            .is_some_and(|&id| self.node(id).kind == AstKind::EnumDeclaration)
    }
    /// Resolve payloads in declaration order. Position determines the ABI tag.
    pub(super) fn variants(&self, t: &Ty) -> Res<Vec<(String, Vec<Ty>)>> {
        let sub = self.sub(t)?;
        let en = self
            .symbols
            .types
            .get(&t.0)
            .and_then(|&id| self.node(id).as_enum())
            .ok_or("Expected an enum")?;
        let mut result = vec![];
        for &id in &en.children.children {
            let n = self.node(id);
            if let Some(v) = n.as_enum_variant() {
                result.push((
                    n.id.clone(),
                    v.parameters
                        .iter()
                        .map(|p| self.ty(p, &sub))
                        .collect::<Res<_>>()?,
                ));
            }
        }
        Ok(result)
    }
    /// Validate the payload and initialize only the selected union member.
    pub(super) fn construct(&mut self, t: Ty, name: &str, args: Vec<Value>) -> Res<Value> {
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
        let mut init = format!("({}){{.tag={tag}", t.c());
        for (i, (p, v)) in params.iter().zip(args).enumerate() {
            init += &format!(", .data.v_{name}.p{i}={}", self.convert(v, p, false)?.code);
        }
        Ok(Value::new(t, init + "}"))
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
                arms += &format!(
                    "case {tag}: match_{id}={}; break;\n",
                    self.convert(val, target, false)?.code
                );
            }
        }
        if seen.len() != variants.len() {
            return Err("Non-exhaustive match".into());
        }
        let t = result.ok_or("Cannot infer match result")?;
        Ok(Value::new(t.clone(),format!("({{ {} subject_{id}={}; {} match_{id}={{0}}; switch(subject_{id}.tag){{{arms}default:lm_fail(\"Invalid enum tag\");}} match_{id}; }})",x.ty.c(),x.code,t.c())))
    }
}
