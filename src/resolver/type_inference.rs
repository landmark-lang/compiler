use std::collections::HashMap;

use crate::ast::{DataType, GenericTemplate, NodeId, ValueType};
use crate::resolver::LmkAstResolver;

/// Context for inferring generic type parameters from concrete call arguments.
#[derive(Debug, Clone, Default)]
pub struct InferenceContext {
    /// Generic parameter name → inferred concrete type.
    pub mapping: HashMap<String, DataType>,
}

impl LmkAstResolver {
    /// Build an inference context by unifying the generic parameter list of a
    /// declaration with the concrete argument types at a call site.
    ///
    /// `decl_template` — the `GenericTemplate` from the declared function/class.
    /// `decl_params`  — the parameter `NodeId`s from the declaration (each carries a DataType).
    /// `arg_types`    — the resolved `DataType` for each call argument.
    ///
    /// Returns `InferenceContext` with the inferred mapping, or an error string.
    pub fn infer_generic_from_args(
        &self,
        decl_template: &GenericTemplate,
        decl_params: &[NodeId],
        arg_types: &[DataType],
    ) -> Result<InferenceContext, String> {
        let mut ctx = InferenceContext::default();

        // First pass: unify each (decl_param, arg_type) pair.
        for (decl_param_id, arg_type) in decl_params.iter().zip(arg_types.iter()) {
            let decl_data_type = {
                let arena = self
                    .arena
                    .read()
                    .map_err(|_| "failed to read arena".to_owned())?;
                let node = arena
                    .get(*decl_param_id)
                    .ok_or_else(|| "missing decl param node".to_owned())?;
                let var = node
                    .as_variable()
                    .ok_or_else(|| "decl param is not a variable".to_owned())?;
                var.data_type
                    .clone()
                    .ok_or_else(|| "decl param has no data type".to_owned())?
            };

            self.unify(&decl_data_type, arg_type, &mut ctx.mapping)?;
        }

        // If any generic params are still unbound, try to fill from the
        // decl_template itself (e.g., if the return type has a generic that
        // wasn't covered by params, it stays unresolved for now).
        for entry in &decl_template.list {
            if entry.value_type == ValueType::Generic && !ctx.mapping.contains_key(&entry.typename)
            {
                // If the arg wasn't provided, we leave it unbound.
                // The caller must handle this case.
            }
        }

        Ok(ctx)
    }

    /// Unify a declaration-side `DataType` (which may be a generic parameter)
    /// with a concrete `DataType`.  Records the binding in `mapping`.
    ///
    /// - If `decl_type` is `ValueType::Generic`, bind it to `arg_type`.
    /// - If both are concrete and match, recurse into nested templates.
    /// - Wildcards (`?`) in arg_type always unify.
    /// - Otherwise, return an error.
    pub fn unify(
        &self,
        decl_type: &DataType,
        arg_type: &DataType,
        mapping: &mut HashMap<String, DataType>,
    ) -> Result<(), String> {
        // Wildcard argument always unifies.
        if arg_type.typename == "?" {
            return Ok(());
        }

        if decl_type.value_type == ValueType::Generic {
            // This is a generic parameter — bind it.
            if mapping.contains_key(&decl_type.typename) {
                if let Some(existing) = mapping.get(&decl_type.typename) {
                    if existing.typename != arg_type.typename {
                        return Err(format!(
                            "conflicting types for '{}': '{}' vs '{}'",
                            decl_type.typename, existing.typename, arg_type.typename
                        ));
                    }
                }
                // Even if typename matches, unify nested templates.
                let existing_clone = mapping.get(&decl_type.typename).cloned();
                if let Some(existing) = existing_clone {
                    if let (Some(ref et), Some(ref at)) = (&existing.template, &arg_type.template) {
                        for (e, a) in et.list.iter().zip(at.list.iter()) {
                            self.unify(e, a, mapping)?;
                        }
                    }
                }
            } else {
                mapping.insert(decl_type.typename.clone(), arg_type.clone());
            }
            return Ok(());
        }

        // Concrete types must match by name.
        if decl_type.typename != arg_type.typename {
            return Err(format!(
                "type mismatch: expected '{}', got '{}'",
                decl_type.typename, arg_type.typename
            ));
        }

        // Recurse into nested templates (e.g., List[T] vs List[int]).
        match (&decl_type.template, &arg_type.template) {
            (Some(dt), Some(at)) => {
                if dt.list.len() != at.list.len() {
                    return Err(format!(
                        "template argument count mismatch for '{}'",
                        decl_type.typename
                    ));
                }
                for (d, a) in dt.list.iter().zip(at.list.iter()) {
                    self.unify(d, a, mapping)?;
                }
            }
            (None, None) => {}
            (None, Some(_)) => {
                return Err(format!(
                    "unexpected template arguments for '{}'",
                    decl_type.typename
                ));
            }
            (Some(_), None) => {
                return Err(format!(
                    "missing template arguments for '{}'",
                    decl_type.typename
                ));
            }
        }

        Ok(())
    }

    /// Given a `DataType` that may reference generic parameter names, substitute
    /// each parameter using the inference mapping.
    pub fn substitute_inferred(
        &self,
        data_type: &DataType,
        inference: &InferenceContext,
    ) -> DataType {
        if let Some(concrete) = inference.mapping.get(&data_type.typename) {
            return concrete.clone();
        }

        let new_template = data_type.template.as_ref().map(|gt| {
            let list: Vec<DataType> = gt
                .list
                .iter()
                .map(|dt| self.substitute_inferred(dt, inference))
                .collect();
            GenericTemplate {
                list,
                ..gt.as_ref().clone()
            }
        });

        DataType {
            template: new_template.map(Box::new),
            ..data_type.clone()
        }
    }

    /// Convenience: apply inference to a function's return type given the
    /// declaration node and inference context.
    pub fn infer_return_type(
        &self,
        func_id: NodeId,
        inference: &InferenceContext,
    ) -> Option<DataType> {
        let return_type = {
            let arena = self.arena.read().ok()?;
            let node = arena.get(func_id)?;
            let f = node.as_function()?;
            f.return_type.clone()
        };
        return_type.map(|rt| self.substitute_inferred(&rt, inference))
    }

    /// Convenience: query whether a node is a function with a generic template.
    pub fn fn_has_generic_template(&self, func_id: NodeId) -> bool {
        match self.arena.read().ok() {
            Some(arena) => arena
                .get(func_id)
                .and_then(|n| n.as_function())
                .and_then(|f| f.generic_template.as_ref())
                .is_some(),
            None => false,
        }
    }

    /// Try to infer generics both from:
    /// 1. An explicit call-site template (if provided)
    /// 2. The argument types (for unbound params)
    ///
    /// Returns the inference context with as many params bound as possible.
    pub fn infer_generic_for_call(
        &self,
        func_id: NodeId,
        call_template: Option<&GenericTemplate>,
        arg_types: &[DataType],
    ) -> Result<InferenceContext, String> {
        let (decl_template, decl_params) = {
            let arena = self
                .arena
                .read()
                .map_err(|_| "failed to read arena".to_owned())?;
            let node = arena
                .get(func_id)
                .ok_or_else(|| "function not found".to_owned())?;
            let f = node
                .as_function()
                .ok_or_else(|| "node is not a function".to_owned())?;
            let dt = f
                .generic_template
                .clone()
                .ok_or_else(|| "function has no generic template".to_owned())?;
            (dt, f.params.clone())
        };

        let mut ctx = InferenceContext::default();

        // Pre-fill from explicit call-site template.
        if let Some(ct) = call_template {
            for (decl_entry, call_entry) in decl_template.list.iter().zip(ct.list.iter()) {
                if decl_entry.value_type == ValueType::Generic {
                    ctx.mapping
                        .insert(decl_entry.typename.clone(), call_entry.clone());
                }
            }
        }

        // Fill remaining from argument unification.
        for (param_id, arg_type) in decl_params.iter().zip(arg_types.iter()) {
            let decl_data_type = {
                let arena = self
                    .arena
                    .read()
                    .map_err(|_| "failed to read arena".to_owned())?;
                let node = arena
                    .get(*param_id)
                    .ok_or_else(|| "missing param node".to_owned())?;
                let var = node
                    .as_variable()
                    .ok_or_else(|| "param is not a variable".to_owned())?;
                var.data_type
                    .clone()
                    .ok_or_else(|| "param has no data type".to_owned())?
            };
            self.unify(&decl_data_type, arg_type, &mut ctx.mapping)?;
        }

        Ok(ctx)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::{Arc, RwLock};

    fn resolver() -> LmkAstResolver {
        LmkAstResolver::new("/tmp", Arc::new(RwLock::new(crate::ast::AstArena::new())))
    }

    fn dt(name: &str) -> DataType {
        DataType {
            type_data: None,
            typename: name.to_owned(),
            value_type: ValueType::Object,
            template: None,
            is_reference_type: false,
        }
    }

    fn generic(name: &str) -> DataType {
        DataType {
            type_data: None,
            typename: name.to_owned(),
            value_type: ValueType::Generic,
            template: None,
            is_reference_type: false,
        }
    }

    #[test]
    fn unify_binds_generic_to_concrete() {
        let r = resolver();
        let mut map = HashMap::new();
        assert!(r.unify(&generic("T"), &dt("int"), &mut map).is_ok());
        assert_eq!(map.get("T").unwrap().typename, "int");
    }

    #[test]
    fn unify_conflicting_types_errors() {
        let r = resolver();
        let mut map = HashMap::new();
        map.insert("T".to_owned(), dt("int"));
        assert!(r.unify(&generic("T"), &dt("string"), &mut map).is_err());
    }

    #[test]
    fn unify_matching_concrete() {
        let r = resolver();
        let mut map = HashMap::new();
        assert!(r.unify(&dt("int"), &dt("int"), &mut map).is_ok());
    }

    #[test]
    fn unify_mismatched_concrete() {
        let r = resolver();
        let mut map = HashMap::new();
        assert!(r.unify(&dt("int"), &dt("string"), &mut map).is_err());
    }

    #[test]
    fn unify_wildcard_always_ok() {
        let r = resolver();
        let mut map = HashMap::new();
        assert!(r.unify(&dt("int"), &dt("?"), &mut map).is_ok());
    }

    #[test]
    fn unify_same_generic_twice_no_conflict() {
        let r = resolver();
        let mut map = HashMap::new();
        assert!(r.unify(&generic("T"), &dt("int"), &mut map).is_ok());
        assert!(r.unify(&generic("T"), &dt("int"), &mut map).is_ok());
        assert_eq!(map.get("T").unwrap().typename, "int");
    }

    #[test]
    fn substitute_inferred_plain() {
        let r = resolver();
        let mut ctx = InferenceContext::default();
        ctx.mapping.insert("T".to_owned(), dt("int"));
        let result = r.substitute_inferred(&generic("T"), &ctx);
        assert_eq!(result.typename, "int");
    }

    #[test]
    fn substitute_inferred_unbound_preserved() {
        let r = resolver();
        let ctx = InferenceContext::default();
        let result = r.substitute_inferred(&generic("T"), &ctx);
        assert_eq!(result.typename, "T");
        assert_eq!(result.value_type, ValueType::Generic);
    }

    #[test]
    fn substitute_inferred_nested_template() {
        let r = resolver();
        let mut ctx = InferenceContext::default();
        ctx.mapping.insert("T".to_owned(), dt("int"));
        let input = DataType {
            type_data: None,
            typename: "List".to_owned(),
            value_type: ValueType::Object,
            template: Some(Box::new(GenericTemplate {
                list: vec![generic("T")],
                unsatisfied_entries: 0,
                is_declaration: false,
                value: String::new(),
            })),
            is_reference_type: false,
        };
        let result = r.substitute_inferred(&input, &ctx);
        assert_eq!(result.typename, "List");
        let t = result.template.unwrap();
        assert_eq!(t.list[0].typename, "int");
    }
}
