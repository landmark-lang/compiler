use crate::ast::{AstKind, AstValue, NodeId, ValueType};

use super::consts::{EmissionData, LmkEmitter};

impl LmkEmitter {
    pub fn emit_class_fields(&mut self, arena: &crate::ast::AstArena, class_id: NodeId, pair: &mut EmissionData) {
        let class_node = match arena.get(class_id) {
            Some(n) => n,
            None => return,
        };
        let class_data = match &class_node.value {
            AstValue::Class(c) => c,
            _ => return,
        };

        let type_ident = self.emit_type_identifier(arena, class_id).unwrap_or_else(|| "unknown".to_owned());
        let mut body = String::new();
        body.push_str(&format!("\nstruct {} {{\n", type_ident));
        body.push_str("\t$LmkReflection\n");

        for &child_id in &class_data.children.children {
            let child = match arena.get(child_id) {
                Some(c) => c,
                None => continue,
            };
            if child.kind != AstKind::VariableDeclaration {
                continue;
            }
            let var = match &child.value {
                AstValue::Variable(v) => v,
                _ => continue,
            };
            if let Some(ref dt) = var.data_type {
                if let Some(tn) = dt.type_data {
                    if let Some(tn_node) = arena.get(tn) {
                        match tn_node.kind {
                            AstKind::TupleType => self.emit_tuple_type(arena, pair, tn),
                            AstKind::FunctionalType => self.emit_functional_type(arena, pair, tn),
                            AstKind::ClassDeclaration | AstKind::EnumDeclaration => {
                                if tn != class_id {
                                    let _ = self.emit_class(arena, tn);
                                }
                            }
                            _ => {}
                        }
                    }
                }
                body.push_str(&format!("    {} {};\n", dt.typename, child.id));
            }
        }

        body.push_str("} __attribute__((packed));\n");
        pair.header_contents.push_str(&body);
    }

    pub fn emit_class_methods(&mut self, arena: &crate::ast::AstArena, class_id: NodeId, pair: &mut EmissionData) {
        let class_node = match arena.get(class_id) {
            Some(n) => n,
            None => return,
        };
        let class_data = match &class_node.value {
            AstValue::Class(c) => c,
            _ => return,
        };

        for &child_id in &class_data.children.children {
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
                                if tn != class_id {
                                    let _ = self.emit_class(arena, tn);
                                }
                            }
                            _ => {}
                        }
                    }
                }
            }

            let mut decl = String::new();
            let rt_name = fn_data.return_type.as_ref().map(|rt| rt.typename.as_str()).unwrap_or("void");
            let fn_ident = self.emit_type_identifier(arena, child_id).unwrap_or_else(|| child.id.clone());
            decl.push_str(&format!("{} {}(", rt_name, fn_ident));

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
                                    if tn != class_id {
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

            if child.symbol_type == crate::ast::SymbolType::ClassFunction {
                if let Some(ref rt) = fn_data.return_type {
                    if !matches!(rt.value_type, ValueType::Primitive) {
                        let type_id = rt.type_data.map(|tn| self.emit_type_id(arena, tn)).unwrap_or(0);
                        let type_ident = self.emit_type_ident(arena, rt.type_data.unwrap_or(0));
                        definition.push_str(&format!("\t$initInstance({}, {})\n", type_ident, type_id));
                    }
                }
            }

            self.emit_function_body(arena, pair, child_id, &mut definition, 1);

            definition.push_str("}\n\n");
            decl.push_str(";\n");

            pair.filename.push_str(&decl);
            pair.body_contents.push_str(&definition);
        }
    }

    pub fn emit_class(&mut self, arena: &crate::ast::AstArena, class_id: NodeId) -> EmissionData {
        let class_node = match arena.get(class_id) {
            Some(n) => n,
            None => return EmissionData::default(),
        };
        if class_node.emitted {
            return EmissionData::default();
        }
        if let Ok(mut arena_mut) = self.resolver.arena.write() {
            if let Some(n) = arena_mut.get_mut(class_id) {
                n.emitted = true;
            }
        }

        let _class_data = match &class_node.value {
            AstValue::Class(c) => c,
            _ => return EmissionData::default(),
        };

        let mut header = String::new();
        let content = String::new();
        let extra = String::new();

        if let Some(builtin) = self.emit_builtin_typedef(arena, class_id) {
            header.push_str(&builtin);
            return EmissionData { header_contents: header, body_contents: content, filename: extra };
        }

        self.emit_class_fields(arena, class_id, &mut EmissionData {
            header_contents: String::new(),
            body_contents: content.clone(),
            filename: extra.clone(),
        });

        self.emit_class_methods(arena, class_id, &mut EmissionData {
            header_contents: header.clone(),
            body_contents: content.clone(),
            filename: extra.clone(),
        });

        EmissionData { header_contents: header, body_contents: content, filename: extra }
    }

    fn emit_builtin_typedef(&self, arena: &crate::ast::AstArena, class_id: NodeId) -> Option<String> {
        let node = arena.get(class_id)?;
        let typedef = match node.id.as_str() {
            "any" => "typedef void*",
            "boolean" => "typedef uint8_t",
            "byte" => "typedef uint8_t",
            "intptr" => "typedef intptr_t",
            "int16" => "typedef int16_t",
            "uintptr" => "typedef uintptr_t",
            "uint16" => "typedef uint16_t",
            "int32" => "typedef int32_t",
            "uint32" => "typedef uint32_t",
            "int64" => "typedef int64_t",
            "uint64" => "typedef uint64_t",
            "int128" => "typedef __int128_t",
            "uint128" => "typedef __uint128_t",
            "float32" => "typedef float",
            "float64" => "typedef double",
            "float128" => "typedef __float128",
            "fn" => "typedef void",
            "ByteArray" => "typedef std_lmk_byte*",
            _ => return None,
        };
        let type_ident = self.emit_type_identifier(arena, class_id)?;
        Some(format!("{} type_{};\n", typedef, type_ident))
    }
}
