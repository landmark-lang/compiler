//! Lexical destruction is an explicit base contract. A method called drop
//! has no special meaning unless it implements the Droppable requirement.
//! Indirect handles have their own lifetime and do not recursively destroy
//! the value of another binding.
use super::*;

impl Semantics<'_> {
    /// Resolve the implementation by owner, including specialized owners.
    pub fn destructor(&self, t: &Ty) -> Option<NodeId> {
        let required = Ty::simple("Droppable");
        let entry = self
            .symbols
            .implementations
            .iter()
            .find(|imp| imp.matches(t, &required))?;
        self.node(entry.id)
            .as_base_implementation()?
            .children
            .children
            .iter()
            .copied()
            .find(|&id| {
                let method = self.node(id);
                method.id == "drop"
                    && method.as_function().is_some_and(|f| {
                        f.params.len() == 1
                            && self.node(f.params[0]).id == "this"
                            && f.generic_template.is_none()
                    })
            })
    }

    /// Shared arrays and reference reads copy a value without consuming
    /// the original. Reject nested owners too, including enum payloads.
    pub fn require_copyable(&self, t: &Ty, operation: &str) -> Res<()> {
        if self.needs_drop(t)? {
            return Err(format!(
                "{operation} cannot copy Droppable type {}. Transfer an owned Ref[T] instead",
                t.label()
            ));
        }
        Ok(())
    }

    /// Descend through owned fields, tuples and active enum payloads only.
    /// Layout validation already rules out cycles through by-value fields.
    pub fn needs_drop(&self, t: &Ty) -> Res<bool> {
        if self.destructor(t).is_some() {
            return Ok(true);
        }
        if self
            .symbols
            .implementations
            .iter()
            .all(|imp| !imp.base.is("Droppable"))
        {
            return Ok(false);
        }
        if self.is_enum(t) {
            for (_, fields) in self.variants(t)? {
                for field in fields {
                    if self.needs_drop(&field)? {
                        return Ok(true);
                    }
                }
            }
        } else {
            for (_, ty) in self.fields(t)? {
                if self.needs_drop(&ty)? {
                    return Ok(true);
                }
            }
        }
        Ok(false)
    }
}
