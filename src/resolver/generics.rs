use super::LmkAstResolver;
use crate::ast::{DataType, GenericTemplate, NodeId};

impl LmkAstResolver {
    pub fn is_template_satisfied_by(
        &self,
        _generics: &GenericTemplate,
        _substitute: &GenericTemplate,
    ) -> Result<(), String> {
        Ok(())
    }

    pub fn substitute_type_template(
        &self,
        ast: NodeId,
        _template: &GenericTemplate,
        _data_type: &DataType,
    ) -> NodeId {
        ast
    }
}
