use crate::ast::{AstArena, AstKind, AstValue, NodeId};

use super::consts::{EmissionData, LmkEmitter};
use super::impls::new_emission_data;

impl LmkEmitter {
    pub fn emit_namespace(&self, arena: &AstArena, namespace_id: NodeId) -> EmissionData {
        let mut data = new_emission_data();

        if let Some(ns_node) = arena.get(namespace_id) {
            if let AstValue::Namespace(ns) = &ns_node.value {
                for &child_id in &ns.children.children {
                    if let Some(child) = arena.get(child_id) {
                        if child.kind == AstKind::BaseDeclaration {
                            self.emit_base(arena, child_id, &mut data);
                        }
                    }
                }
            }
        }

        data
    }

    pub fn emit_base(&self, _arena: &AstArena, _base_id: NodeId, _data: &mut EmissionData) {}
}
