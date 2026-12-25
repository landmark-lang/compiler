use super::LmkAstResolver;
use crate::ast::{DataType, NodeId, ValueType};

impl LmkAstResolver {
    pub fn resolve_string_literal(&mut self, literal: NodeId) {
        // Check if string type metadata already exists
        let cached = self.get_type_metadata_by_alias("std::lmk::string::string");
        if let Some(meta) = cached {
            if let Some(ref type_node) = meta.type_node {
                self.set_data_type(literal, type_node.clone());
            }
            return;
        }

        // Look up "string" class in the source namespace
        let ns_id = match self.get_namespace(literal) {
            Some(id) => id,
            None => {
                self.emit_error(
                    "RES-STRING-001",
                    "Cannot find string class. Incomplete stdlib definition.".to_owned(),
                    literal,
                );
                return;
            }
        };

        let (str_class, str_alias) = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                None => return,
            };
            let found = match self.lookup_symbol_in_namespace(&arena, ns_id, "string") {
                Some(id) => id,
                None => {
                    drop(arena);
                    self.emit_error(
                        "RES-STRING-001",
                        "Cannot find string class. Incomplete stdlib definition.".to_owned(),
                        literal,
                    );
                    return;
                }
            };
            let node = match arena.get(found) {
                Some(n) => n,
                None => return,
            };
            (found, node.alias.clone())
        };

        let str_dt = DataType {
            type_data: Some(str_class),
            typename: str_alias.clone(),
            value_type: ValueType::Object,
            template: None,
            is_reference_type: false,
        };

        let type_id = self.next_type_id();
        self.add_type_metadata(&str_alias, type_id, str_dt.clone());
        self.set_data_type(literal, str_dt);
    }
}
