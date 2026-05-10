use super::{LmkAstResolver, LmkTypeMetadata};
use crate::ast::{DataType, NodeId};

impl LmkAstResolver {
    pub fn get_runtime_alias(&self, alias: &str, prefix: &str) -> String {
        format!("{prefix}{alias}")
    }

    pub fn get_type_metadata_by_alias(&self, alias: &str) -> Option<LmkTypeMetadata> {
        self.type_alias_map.get(alias).cloned()
    }

    pub fn add_type_metadata(&mut self, alias: &str, id: u64, data_type: DataType) {
        let runtime_alias = self.get_runtime_alias(alias, "type_");
        let metadata = LmkTypeMetadata {
            alias: alias.to_owned(),
            type_id: id,
            runtime_alias,
            type_node: Some(data_type),
        };
        self.type_metadata_map.insert(id, metadata.clone());
        self.type_alias_map.insert(alias.to_owned(), metadata);
    }

    pub fn resolve_type_identifier(&mut self, _type_identifier: NodeId) {}
    pub fn resolve_type_alias(&mut self, _type_alias: NodeId) {}
    pub fn resolve_functional_type(&mut self, _data_type: &DataType) {}
    pub fn resolve_concrete_type(&mut self, _data_type: &DataType) {}
    pub fn resolve_from_generic_template(&mut self, _data_type: &DataType) {}
    pub fn resolve_tuple_type(&mut self, _data_type: &DataType) {}
    pub fn resolve_generic_type(&mut self, _data_type: &DataType) {}
    pub fn resolve_type(&mut self, _data_type: &DataType) {}
}
