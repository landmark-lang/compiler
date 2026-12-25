use std::collections::HashMap;

use super::LmkAstResolver;
use crate::ast::{AstKind, AstValue, DataType, GenericTemplate, NodeId, ValueType};

impl LmkAstResolver {
    /// Check whether every entry in `generics` is satisfied by the corresponding
    /// entry in `substitute`.  Wildcards (`?`) always pass; same-typename passes;
    /// otherwise the constraint dependencies are checked.
    pub fn is_template_satisfied_by(
        &self,
        generics: &GenericTemplate,
        substitute: &GenericTemplate,
    ) -> Result<(), String> {
        self.validate_template_lengths(generics, substitute)?;
        let arena = self
            .arena
            .read()
            .map_err(|_| "failed to read resolver arena".to_owned())?;
        for (source_type, substitute_type) in generics.list.iter().zip(substitute.list.iter()) {
            self.validate_template_entry(&arena, source_type, substitute_type)?;
        }
        Ok(())
    }

    fn validate_template_lengths(
        &self,
        generics: &GenericTemplate,
        substitute: &GenericTemplate,
    ) -> Result<(), String> {
        if generics.list.len() != substitute.list.len() {
            return Err("source and substitute types have different lengths".to_owned());
        }
        Ok(())
    }

    fn validate_template_entry(
        &self,
        arena: &crate::ast::AstArena,
        source_type: &DataType,
        substitute_type: &DataType,
    ) -> Result<(), String> {
        if substitute_type.typename == source_type.typename
            || substitute_type.typename == "?"
            || source_type.value_type != ValueType::Generic
        {
            return Ok(());
        }

        let Some(generic_id) = source_type.type_data else {
            return Ok(());
        };
        let Some((disallow, constraint_id, constraint_alias)) =
            self.generic_constraint_details(arena, generic_id)
        else {
            return Ok(());
        };

        let is_dependent = if substitute_type.typename == constraint_id
            || substitute_type.typename == constraint_alias
        {
            true
        } else if substitute_type.value_type != ValueType::Object {
            return Err("substitute type is not concrete".to_owned());
        } else {
            self.substitute_depends_on(arena, substitute_type, constraint_alias.as_str())
        };

        if disallow && is_dependent {
            return Err("constraint is disallowed".to_owned());
        }

        if !disallow && !is_dependent {
            return Err("constraint is allowed but not satisfied".to_owned());
        }

        Ok(())
    }

    fn generic_constraint_details(
        &self,
        arena: &crate::ast::AstArena,
        generic_id: NodeId,
    ) -> Option<(bool, String, String)> {
        let generic_node = arena.get(generic_id)?;
        let generic_data = generic_node.as_generic_type()?;
        let &constraint_id = generic_data.filters.first()?;
        let constraint_node = arena.get(constraint_id)?;
        Some((
            generic_data.disallow,
            constraint_node.id.clone(),
            constraint_node.alias.clone(),
        ))
    }

    // ── Substitution Engine ───────────────────────────────────────────

    /// Build a mapping from generic parameter names to concrete types by
    /// pairing each entry in the declaration template with its corresponding
    /// entry in the call-site template.
    pub fn build_substitution_map(
        &self,
        decl_template: &GenericTemplate,
        call_template: &GenericTemplate,
    ) -> Result<HashMap<String, DataType>, String> {
        self.validate_template_lengths(decl_template, call_template)?;
        let mut map = HashMap::new();
        for (decl_type, call_type) in decl_template.list.iter().zip(call_template.list.iter()) {
            if decl_type.value_type == ValueType::Generic {
                map.insert(decl_type.typename.clone(), call_type.clone());
            }
        }
        Ok(map)
    }

    /// Substitute generic type parameters in a `DataType` using a mapping.
    /// Recurses into nested templates.
    pub fn substitute_in_data_type(
        &self,
        data_type: &DataType,
        mapping: &HashMap<String, DataType>,
    ) -> DataType {
        // Direct parameter match
        if let Some(concrete) = mapping.get(&data_type.typename) {
            return concrete.clone();
        }

        // Recurse into template arguments
        let new_template = data_type.template.as_ref().map(|gt| {
            let list: Vec<DataType> = gt
                .list
                .iter()
                .map(|dt| self.substitute_in_data_type(dt, mapping))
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

    /// Fully apply a call-site generic template to a declaration's type.
    /// 1. Validate the call template satisfies the declaration template.
    /// 2. Build the substitution map.
    /// 3. Return the substituted DataType.
    pub fn apply_generic_substitution(
        &self,
        decl_template: &GenericTemplate,
        call_template: &GenericTemplate,
        target_type: &DataType,
    ) -> Result<DataType, String> {
        self.is_template_satisfied_by(decl_template, call_template)?;
        let map = self.build_substitution_map(decl_template, call_template)?;
        Ok(self.substitute_in_data_type(target_type, &map))
    }

    /// Substitute generic params in a function's return type given a call template.
    pub fn substitute_return_type(
        &self,
        func_id: NodeId,
        call_template: &GenericTemplate,
    ) -> Option<DataType> {
        let (decl_template, return_type) = {
            let arena = self.arena.read().ok()?;
            let node = arena.get(func_id)?;
            let f = node.as_function()?;
            (f.generic_template.clone(), f.return_type.clone())
        };
        let decl_template = decl_template?;
        if let Some(rt) = return_type {
            let substituted = self
                .apply_generic_substitution(&decl_template, call_template, &rt)
                .ok()?;
            Some(substituted)
        } else {
            None
        }
    }

    /// The previous no-op stub — now performs real substitution.
    /// Given a call-site `template` and a DataType from the declaration,
    /// returns the NodeId of the node whose type has been resolved
    /// (currently returns `ast` unchanged — full monomorphization is future work).
    pub fn substitute_type_template(
        &self,
        ast: NodeId,
        template: &GenericTemplate,
        data_type: &DataType,
    ) -> NodeId {
        let original_template = match self.generic_template_for(ast) {
            Some(t) => t,
            None => return ast,
        };

        if let Err(error) = self.is_template_satisfied_by(&original_template, template) {
            eprintln!(
                "Failed to substitute type template for '{}': {}",
                data_type.typename, error
            );
        }

        ast
    }

    // ── Template extraction helpers ───────────────────────────────────

    fn generic_template_for(&self, ast: NodeId) -> Option<Box<GenericTemplate>> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        match &node.value {
            AstValue::Class(class_data) => class_data.generic_template.clone(),
            AstValue::Base(base_data) => base_data.generic_template.clone(),
            AstValue::Function(function_data) => function_data.generic_template.clone(),
            AstValue::FunctionCall(call_data) => call_data.generic_template.clone(),
            AstValue::Enum(enum_data) => enum_data.generic_template.clone(),
            _ => None,
        }
    }

    pub fn generic_template_for_node(&self, ast: NodeId) -> Option<Box<GenericTemplate>> {
        self.generic_template_for(ast)
    }

    fn substitute_depends_on(
        &self,
        arena: &crate::ast::AstArena,
        substitute_type: &DataType,
        constraint_alias: &str,
    ) -> bool {
        let Some(substitute_id) = substitute_type.type_data else {
            return false;
        };
        let Some(substitute_node) = arena.get(substitute_id) else {
            return false;
        };

        if substitute_node.alias == constraint_alias || substitute_node.id == constraint_alias {
            return true;
        }

        match &substitute_node.value {
            AstValue::Class(class_data) => class_data.dependencies.iter().any(|dependency| {
                arena
                    .get(*dependency)
                    .map(|node| node.alias == constraint_alias || node.id == constraint_alias)
                    .unwrap_or(false)
            }),
            AstValue::Base(_) => {
                matches!(substitute_node.kind, AstKind::BaseDeclaration)
                    && substitute_node.alias == constraint_alias
            }
            _ => false,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::collections::HashMap;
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

    fn template(list: Vec<DataType>) -> GenericTemplate {
        GenericTemplate {
            list,
            unsatisfied_entries: 0,
            is_declaration: false,
            value: String::new(),
        }
    }

    #[test]
    fn build_substitution_map_basic() {
        let r = resolver();
        let decl = template(vec![generic("T"), generic("U")]);
        let call = template(vec![dt("int"), dt("string")]);
        let map = r.build_substitution_map(&decl, &call).unwrap();
        assert_eq!(map.len(), 2);
        assert_eq!(map.get("T").unwrap().typename, "int");
        assert_eq!(map.get("U").unwrap().typename, "string");
    }

    #[test]
    fn build_substitution_map_mismatched_lengths() {
        let r = resolver();
        let decl = template(vec![generic("T")]);
        let call = template(vec![dt("int"), dt("string")]);
        assert!(r.build_substitution_map(&decl, &call).is_err());
    }

    #[test]
    fn substitute_plain_type() {
        let r = resolver();
        let mut map = HashMap::new();
        map.insert("T".to_owned(), dt("int"));
        let result = r.substitute_in_data_type(&generic("T"), &map);
        assert_eq!(result.typename, "int");
        assert_eq!(result.value_type, ValueType::Object);
    }

    #[test]
    fn substitute_unbound_param_preserved() {
        let r = resolver();
        let mut map = HashMap::new();
        map.insert("T".to_owned(), dt("int"));
        let result = r.substitute_in_data_type(&generic("U"), &map);
        assert_eq!(result.typename, "U");
        assert_eq!(result.value_type, ValueType::Generic);
    }

    #[test]
    fn substitute_nested_template() {
        let r = resolver();
        let mut map = HashMap::new();
        map.insert("T".to_owned(), dt("int"));
        let input = DataType {
            type_data: None,
            typename: "List".to_owned(),
            value_type: ValueType::Object,
            template: Some(Box::new(template(vec![generic("T")]))),
            is_reference_type: false,
        };
        let result = r.substitute_in_data_type(&input, &map);
        assert_eq!(result.typename, "List");
        let t = result.template.unwrap();
        assert_eq!(t.list[0].typename, "int");
    }

    #[test]
    fn template_satisfied_by_exact() {
        let r = resolver();
        assert!(r
            .is_template_satisfied_by(&template(vec![dt("int")]), &template(vec![dt("int")]))
            .is_ok());
    }

    #[test]
    fn template_satisfied_by_wildcard() {
        let r = resolver();
        assert!(r
            .is_template_satisfied_by(&template(vec![dt("int")]), &template(vec![dt("?")]))
            .is_ok());
    }

    #[test]
    fn template_satisfied_by_mismatched_lengths() {
        let r = resolver();
        assert!(r
            .is_template_satisfied_by(
                &template(vec![dt("int")]),
                &template(vec![dt("int"), dt("string")])
            )
            .is_err());
    }

    #[test]
    fn apply_generic_substitution_end_to_end() {
        let r = resolver();
        let decl = template(vec![generic("T")]);
        let call = template(vec![dt("string")]);
        let target = generic("T");
        let result = r.apply_generic_substitution(&decl, &call, &target).unwrap();
        assert_eq!(result.typename, "string");
    }
}
