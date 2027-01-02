//! Lower automatic destruction into the same lexical cleanup list as defer.
//! The arena retains storage through cleanup. Landmark code runs at
//! scope boundaries, even on an early return, error or cancellation.
use super::*;

impl Value {
    /// Move a named owner into a new binding or return value. A guard in
    /// its original scope prevents both a second move and a double drop.
    pub(super) fn transfer(&self) -> String {
        if let Some(flag) = &self.owner_flag {
            format!(
                "({{ {} moving_value={}; {flag}=false; moving_value; }})",
                self.ty.c(),
                self.code
            )
        } else {
            self.code.clone()
        }
    }
}

impl Generator<'_> {
    /// Each concrete destructor has a uniform pointer signature so it can
    /// also be used for a box that is explicitly deleted. User cleanup sees
    /// intact fields before recursive cleanup in reverse declaration order.
    pub(super) fn drop_helper(&mut self, t: &Ty) -> Res<Option<String>> {
        if !self.semantics().needs_drop(t)? {
            return Ok(None);
        }
        let name = format!("lm_drop_{}", t.key());
        if !self.seen.insert(name.clone()) {
            return Ok(Some(name));
        }
        self.prototypes += &format!("static void {name}(void *raw);\n");
        let mut body = format!("static void {name}(void *raw) {{ {} *owner=raw; \n", t.c());
        if let Some(id) = self.semantics().destructor(t) {
            let sig = self.specialize(id, self.sub(t)?, None, &BTreeMap::new())?;
            body += &format!(
                "lm_Cleanup unwinding=lm_cleanup_enter(); {}(owner); lm_cleanup_exit(unwinding);\n",
                sig.name
            );
        }
        if self.is_enum(t) {
            body += "switch (owner->tag) {\n";
            for (tag, (variant, params)) in self.variants(t)?.iter().enumerate() {
                body += &format!("case {tag}:\n");
                for (i, p) in params.iter().enumerate().rev() {
                    if let Some(drop) = self.drop_helper(p)? {
                        body += &format!("{drop}(&owner->data.v_{variant}.p{i});\n");
                    }
                }
                body += "break;\n";
            }
            body += "default: lm_fail(\"Invalid enum tag during cleanup\"); }\n";
        } else {
            for (field, ty) in self.fields(t)?.into_iter().rev() {
                if let Some(drop) = self.drop_helper(&ty)? {
                    body += &format!("{drop}(&owner->f_{field});\n");
                }
            }
        }
        self.body += &(body + "}\n");
        Ok(Some(name))
    }

    /// A borrowed temporary has no lexical owner to run its destructor.
    /// Evaluate the initializer before arming cleanup so a failed acquisition
    /// cannot drop uninitialized storage. Leave named borrows and explicit
    /// destruction alone. An owned result can carry the payload out of the
    /// expression, as in tryAcquire().unwrap().
    pub(super) fn temporary_binding(
        &mut self,
        name: &str,
        value: &Value,
        result: &Ty,
        explicit_drop: bool,
    ) -> Res<String> {
        let c = value.ty.c();
        let expr = &value.code;
        if !value.place
            && !explicit_drop
            && self.semantics().needs_drop(&value.ty)?
            && !self.semantics().needs_drop(result)?
        {
            let drop = self
                .drop_helper(&value.ty)?
                .ok_or("Missing temporary cleanup")?;
            return Ok(format!(
                "{c} init_{name}={expr}; {c} {name} __attribute__((cleanup({drop})))=init_{name}; "
            ));
        }
        Ok(format!("{c} {name}={expr}; "))
    }

    pub(super) fn own_binding(
        &mut self,
        s: &mut Scope,
        id: NodeId,
        value: &mut Value,
        global: bool,
        out: &mut String,
    ) -> Res<()> {
        let Some(drop) = self.drop_helper(&value.ty)? else {
            return Ok(());
        };
        let flag = format!("owned_{id}");
        if global {
            self.body += &format!("static _Thread_local bool {flag};\n");
            *out += &format!("{flag}=true;\n");
        } else {
            *out += &format!("bool {flag}=true;\n");
        }
        let cleanup = format!("if({flag}){{ {flag}=false; {drop}(&({})); }}\n", value.code);
        if global {
            self.global_drops.push(cleanup);
        } else {
            s.deferred.push((s.loops, cleanup));
        }
        value.code = format!(
            "(*({{ if(!{flag}) lm_fail(\"Value used after ownership transfer\"); &({}); }}))",
            value.code
        );
        value.owner_flag = Some(flag);
        Ok(())
    }
}
