//! Interpret the same reverse-order owner cleanup as the native backend.
//! Store the binding slot instead of its name so shadowing cannot redirect
//! an older cleanup to a newly declared value.
use super::*;

pub(super) enum Cleanup {
    Defer(NodeId),
    Owner(usize),
    Arena(usize),
}

impl Eval<'_> {
    /// Transfer a directly named owner to a new binding or return slot.
    pub(super) fn take(&mut self, env: &mut Env, id: NodeId) -> Res<Constant> {
        let value = self.expression(env, id)?;
        let n = self.node(id);
        if n.as_identifier().is_some() {
            if let Some((Constant::Location(slot), _, _)) = env.get(&n.id) {
                if self.owners.remove(slot) {
                    self.cells[*slot].value = None;
                }
            }
        }
        Ok(value)
    }

    pub(super) fn dispose(&mut self, value: Constant) -> Res<()> {
        let ty = value.ty();
        if !self.semantics().needs_drop(&ty)? {
            return Ok(());
        }
        if let Some(id) = self.semantics().destructor(&ty) {
            let context = Access::new(self.node(id).context.unwrap_or(NULL_NODE), &ty.0);
            let old = std::mem::replace(&mut self.access, context);
            let result = self.invoke(
                &ty,
                Some(value.clone()),
                Lookup::Named("drop", None),
                vec![],
                &[],
            );
            self.access = old;
            result?;
        }
        match value {
            Constant::Record { mut fields, .. } => {
                for (field, _) in self.semantics().fields(&ty)?.into_iter().rev() {
                    if let Some(item) = fields.remove(&field) {
                        self.dispose(item)?;
                    }
                }
            }
            Constant::Tuple(items) | Constant::Variant { fields: items, .. } => {
                for item in items.into_iter().rev() {
                    self.dispose(item)?;
                }
            }
            _ => (),
        }
        Ok(())
    }
}
