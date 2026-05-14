use super::LmkAstResolver;
use crate::ast::{AstKind, AstValue, DataType, GenericTemplate, NodeId, ValueType};

impl LmkAstResolver {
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

    pub fn substitute_type_template(
        &self,
        ast: NodeId,
        template: &GenericTemplate,
        data_type: &DataType,
    ) -> NodeId {
        let original_template = match self.generic_template_for(ast) {
            Some(template) => template,
            None => return ast,
        };

        if std::ptr::eq(original_template.as_ref(), template) {
            return ast;
        }

        if let Err(error) = self.is_template_satisfied_by(&original_template, template) {
            eprintln!(
                "Failed to substitute type template for '{}': {}",
                data_type.typename, error
            );
        }

        ast
    }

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
    use std::sync::{Arc, RwLock};

    use super::*;
    use crate::ast::{AstArena, AstValue, GenericTemplate};
    use crate::config::PackageManifest;
    use crate::parser::Parser;

    fn parse_generics_fixture() -> (AstArena, NodeId, NodeId, GenericTemplate) {
        let mut parser = Parser::new("/tmp", PackageManifest::default());
        parser.file = "fixture.lmk".to_owned();
        parser.tokens = crate::lexer::Lexer::new(
            "class Serializable;\nclass Actual;\nclass Carrier[type T == Serializable];\n",
            "fixture.lmk",
        )
        .tokenize();

        let mut arena = AstArena::new();
        let ns = parser
            .parse_namespace(&mut arena, "test::main")
            .expect("fixture namespace parses");
        let children = arena
            .get(ns)
            .and_then(|node| node.as_namespace())
            .expect("namespace payload")
            .children
            .children
            .clone();
        let serializable = children[0];
        let impl_class = children[1];
        let box_class = children[2];

        if let Some(node) = arena.get_mut(impl_class) {
            if let Some(class_data) = node.as_class_mut() {
                class_data.dependencies.push(serializable);
            }
        }

        let source_template = arena
            .get(box_class)
            .and_then(|node| node.as_class())
            .and_then(|class_data| class_data.generic_template.clone())
            .map(|boxed| *boxed)
            .expect("box generic template");

        (arena, serializable, impl_class, source_template)
    }

    #[test]
    fn template_satisfiability_accepts_dependency_constraint() {
        let (arena, _serializable, impl_class, source_template) = parse_generics_fixture();
        let substitute = GenericTemplate {
            list: vec![DataType {
                type_data: Some(impl_class),
                typename: "Actual".to_owned(),
                value_type: ValueType::Object,
                template: None,
                is_reference_type: false,
            }],
            unsatisfied_entries: 0,
            is_declaration: false,
            value: "[Impl]".to_owned(),
        };

        let resolver = LmkAstResolver::new("/tmp", Arc::new(RwLock::new(arena)));
        assert!(resolver
            .is_template_satisfied_by(&source_template, &substitute)
            .is_ok());
    }

    #[test]
    fn template_satisfiability_rejects_missing_dependency_constraint() {
        let (mut arena, _serializable, impl_class, source_template) = parse_generics_fixture();
        if let Some(node) = arena.get_mut(impl_class) {
            if let AstValue::Class(ref mut class_data) = node.value {
                class_data.dependencies.clear();
            }
        }
        let substitute = GenericTemplate {
            list: vec![DataType {
                type_data: Some(impl_class),
                typename: "Actual".to_owned(),
                value_type: ValueType::Object,
                template: None,
                is_reference_type: false,
            }],
            unsatisfied_entries: 0,
            is_declaration: false,
            value: "[Impl]".to_owned(),
        };

        let resolver = LmkAstResolver::new("/tmp", Arc::new(RwLock::new(arena)));
        let error = resolver
            .is_template_satisfied_by(&source_template, &substitute)
            .expect_err("constraint should fail");
        assert_eq!(error, "constraint is allowed but not satisfied");
    }
}
