use crate::ast::{AstKind, AstValue, NodeId};

use super::consts::{EmissionData, LmkEmitter};

impl LmkEmitter {
    pub fn emit_enum_variant(&mut self, arena: &crate::ast::AstArena, enum_id: NodeId, pair: &mut EmissionData) {
        let enum_node = match arena.get(enum_id) {
            Some(n) => n,
            None => return,
        };
        let enum_data = match &enum_node.value {
            AstValue::Enum(e) => e,
            _ => return,
        };

        let type_ident = self.emit_type_identifier(arena, enum_id).unwrap_or_else(|| "unknown".to_owned());
        let mut body = String::new();
        body.push_str(&format!("\nenum {} {{\n", type_ident));

        for &child_id in &enum_data.children.children {
            let child = match arena.get(child_id) {
                Some(c) => c,
                None => continue,
            };
            if child.kind == AstKind::EnumVariant {
                body.push_str(&format!("    {},\n", child.id));
            }
        }

        body.push_str("};\n");
        pair.header_contents.push_str(&body);
    }

    pub fn emit_enum_functions(&mut self, arena: &crate::ast::AstArena, enum_id: NodeId, pair: &mut EmissionData) {
        let enum_node = match arena.get(enum_id) {
            Some(n) => n,
            None => return,
        };
        let enum_data = match &enum_node.value {
            AstValue::Enum(e) => e,
            _ => return,
        };

        for &child_id in &enum_data.children.children {
            let child = match arena.get(child_id) {
                Some(c) => c,
                None => continue,
            };
            if child.kind != AstKind::FunctionDeclaration {
                continue;
            }

            let fn_data = match &child.value {
                AstValue::Function(f) => f,
                _ => continue,
            };

            if let Some(ref rt) = fn_data.return_type {
                if let Some(tn) = rt.type_data {
                    if let Some(tn_node) = arena.get(tn) {
                        match tn_node.kind {
                            AstKind::TupleType => self.emit_tuple_type(arena, pair, tn),
                            AstKind::FunctionalType => self.emit_functional_type(arena, pair, tn),
                            AstKind::ClassDeclaration | AstKind::EnumDeclaration => {
                                if tn != enum_id {
                                    let _ = self.emit_class(arena, tn);
                                }
                            }
                            _ => {}
                        }
                    }
                }
            }

            let rt_name = fn_data.return_type.as_ref().map(|rt| rt.typename.as_str()).unwrap_or("void");
            let fn_ident = self.emit_type_identifier(arena, child_id).unwrap_or_else(|| child.id.clone());
            let mut decl = format!("{} {}(", rt_name, fn_ident);

            for (i, &pid) in fn_data.params.iter().enumerate() {
                let p = match arena.get(pid) {
                    Some(n) => n,
                    None => continue,
                };
                let p_var = match &p.value {
                    AstValue::Variable(v) => v,
                    _ => continue,
                };
                if let Some(ref dt) = p_var.data_type {
                    if let Some(tn) = dt.type_data {
                        if let Some(tn_node) = arena.get(tn) {
                            match tn_node.kind {
                                AstKind::TupleType => self.emit_tuple_type(arena, pair, tn),
                                AstKind::FunctionalType => self.emit_functional_type(arena, pair, tn),
                                AstKind::ClassDeclaration | AstKind::EnumDeclaration => {
                                    if tn != enum_id {
                                        let _ = self.emit_class(arena, tn);
                                    }
                                }
                                _ => {}
                            }
                        }
                    }
                    let ptype = if self.is_this_param(arena, pid, Some(dt)) {
                        format!("{}*", dt.typename)
                    } else {
                        dt.typename.clone()
                    };
                    if i > 0 {
                        decl.push_str(", ");
                    }
                    decl.push_str(&format!("{} {}", ptype, p.id));
                }
            }
            decl.push(')');

            let mut definition = decl.clone();
            definition.push_str(" {\n");
            self.emit_function_body(arena, pair, child_id, &mut definition, 1);
            definition.push_str("}\n\n");
            decl.push_str(";\n");

            pair.filename.push_str(&decl);
            pair.body_contents.push_str(&definition);
        }
    }

    pub fn emit_enum(&mut self, arena: &crate::ast::AstArena, enum_id: NodeId) -> EmissionData {
        let enum_node = match arena.get(enum_id) {
            Some(n) => n,
            None => return EmissionData::default(),
        };
        if enum_node.emitted {
            return EmissionData::default();
        }
        if let Ok(mut arena_mut) = self.resolver.arena.write() {
            if let Some(n) = arena_mut.get_mut(enum_id) {
                n.emitted = true;
            }
        }

        let header = String::new();
        let content = String::new();
        let extra = String::new();

        self.emit_enum_variant(arena, enum_id, &mut EmissionData {
            header_contents: String::new(),
            body_contents: content.clone(),
            filename: extra.clone(),
        });

        self.emit_enum_functions(arena, enum_id, &mut EmissionData {
            header_contents: header.clone(),
            body_contents: content.clone(),
            filename: extra.clone(),
        });

        EmissionData { header_contents: header, body_contents: content, filename: extra }
    }
}
