use crate::ast::{AstKind, AstValue, NodeId};

use super::consts::{EmissionData, LmkEmitter};

impl LmkEmitter {
    pub fn emit_namespace_types(
        &mut self, arena: &crate::ast::AstArena, ns_id: NodeId, pair: &mut EmissionData,
    ) {
        let ns_node = match arena.get(ns_id) {
            Some(n) => n,
            None => return,
        };
        let ns = match &ns_node.value {
            AstValue::Namespace(ns) => ns,
            _ => return,
        };

        for &child_id in &ns.children.children {
            let child = match arena.get(child_id) {
                Some(c) => c,
                None => continue,
            };
            match child.kind {
                AstKind::Namespace => {
                    let child_emission = self.emit_namespace(arena, child_id);
                    pair.header_contents.push_str(&child_emission.header_contents);
                    pair.body_contents.push_str(&child_emission.body_contents);
                    pair.filename.push_str(&child_emission.filename);
                }
                AstKind::AttributeDeclaration => {}
                AstKind::BaseDeclaration => {
                    let child_emission = self.emit_base(child_id);
                    pair.header_contents.push_str(&child_emission.header_contents);
                    pair.body_contents.push_str(&child_emission.body_contents);
                    pair.filename.push_str(&child_emission.filename);
                }
                AstKind::ClassDeclaration => {
                    let child_emission = self.emit_class(arena, child_id);
                    pair.header_contents.push_str(&child_emission.header_contents);
                    pair.body_contents.push_str(&child_emission.body_contents);
                    pair.filename.push_str(&child_emission.filename);
                }
                AstKind::EnumDeclaration => {
                    let child_emission = self.emit_enum(arena, child_id);
                    pair.header_contents.push_str(&child_emission.header_contents);
                    pair.body_contents.push_str(&child_emission.body_contents);
                    pair.filename.push_str(&child_emission.filename);
                }
                _ => {}
            }
        }
    }

    pub fn emit_namespace_globals(
        &mut self, arena: &crate::ast::AstArena, ns_id: NodeId, pair: &mut EmissionData,
    ) {
        let ns_node = match arena.get(ns_id) {
            Some(n) => n,
            None => return,
        };
        let ns = match &ns_node.value {
            AstValue::Namespace(ns) => ns,
            _ => return,
        };

        for &child_id in &ns.children.children {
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
                            _ => {}
                        }
                    }
                }
            }

            let type_ident = var.data_type.as_ref().map(|dt| dt.typename.as_str()).unwrap_or("void");
            let var_ident = self.emit_type_identifier(arena, child_id).unwrap_or_else(|| child.id.clone());

            pair.header_contents.push_str(&format!("extern {} {};\n", type_ident, var_ident));
            pair.body_contents.push_str(&format!("{} {};\n", type_ident, var_ident));

            if let Some(ref init) = var.initial_value {
                let mut expr_code = String::new();
                self.emit_expression(arena, pair, *init, &mut expr_code);
                self.static_data_emission
                    .body_contents
                    .push_str(&format!("\t{} = {};\n", var_ident, expr_code));
            } else {
                self.static_data_emission
                    .body_contents
                    .push_str(&format!("\t{} = ({}) {{0}};\n", var_ident, type_ident));
            }
        }
    }

    pub fn emit_namespace_functions(
        &mut self, arena: &crate::ast::AstArena, ns_id: NodeId, pair: &mut EmissionData,
    ) {
        let ns_node = match arena.get(ns_id) {
            Some(n) => n,
            None => return,
        };
        let ns = match &ns_node.value {
            AstValue::Namespace(ns) => ns,
            _ => return,
        };

        for &child_id in &ns.children.children {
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
                            _ => {}
                        }
                    }
                }
            }

            let is_external = child.flags & crate::ast::FLAG_EXTERNAL != 0;
            let scope = child.scope;
            let is_local = scope & crate::ast::SCOPE_LOCAL != 0;

            let rt_name = fn_data.return_type.as_ref().map(|rt| rt.typename.as_str()).unwrap_or("void");
            let fn_ident = self.emit_type_identifier(arena, child_id).unwrap_or_else(|| child.id.clone());
            let extern_prefix = if is_external { "extern " } else { "" };

            let mut decl = format!("{}{} {}(", extern_prefix, rt_name, fn_ident);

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
                                _ => {}
                            }
                        }
                    }
                    if i > 0 {
                        decl.push_str(", ");
                    }
                    decl.push_str(&format!("{} {}", dt.typename, p.id));
                }
            }
            decl.push(')');

            if !is_external {
                let mut definition = decl.clone();
                definition.push_str(" {\n");
                self.emit_function_body(arena, pair, child_id, &mut definition, 1);
                definition.push_str("}\n\n");
                decl.push_str(";\n");
                pair.body_contents.push_str(&definition);
            } else {
                decl.push_str(";\n");
            }

            if !is_local {
                pair.header_contents.push_str(&decl);
            }
        }
    }

    pub fn emit_namespace(&mut self, arena: &crate::ast::AstArena, ns_id: NodeId) -> EmissionData {
        let ns_node = match arena.get(ns_id) {
            Some(n) => n,
            None => return EmissionData::default(),
        };
        let ns = match &ns_node.value {
            AstValue::Namespace(ns) => ns,
            _ => return EmissionData::default(),
        };

        let ns_ident = self.emit_type_identifier(arena, ns_id).unwrap_or_else(|| "unknown".to_owned());
        let mut header = String::new();
        let mut content = String::new();
        let _extra = String::new();
        let mut pair = EmissionData {
            header_contents: String::new(),
            body_contents: String::new(),
            filename: ns_ident.clone(),
        };

        header.push_str("// Auto-generated by Landmark Compiler. DO NOT EDIT.\n\n");
        header.push_str(&format!("#ifndef {}_H\n", ns_ident.to_uppercase()));
        header.push_str(&format!("#define {}_H\n", ns_ident.to_uppercase()));
        header.push_str("#pragma once\n\n");

        if ns_ident == "std_lmk_base" {
            header.push_str("#include <lmk/const.h>\n\n");
        } else {
            let import_chain = self.get_include_chain(&ns_ident);
            for inc in &import_chain {
                header.push_str(&format!("#include \"{}\"\n", inc));
            }
            header.push('\n');
        }

        for &import_id in &ns.imports {
            if let Some(import_node) = arena.get(import_id) {
                let import_ident = self.emit_type_identifier(arena, import_id)
                    .unwrap_or_else(|| import_node.id.replace("::", "_"));
                header.push_str(&format!("#include \"{}.lmk.h\"\n", import_ident));
            }
        }
        header.push('\n');

        self.emit_namespace_types(arena, ns_id, &mut pair);
        header.push_str(&pair.header_contents);

        if ns_ident != "std_lmk_base" {
            self.emit_namespace_globals(arena, ns_id, &mut pair);
            header.push_str(&pair.header_contents);
            self.emit_namespace_functions(arena, ns_id, &mut pair);
            header.push_str(&pair.header_contents);
            content.push_str(&pair.body_contents);

            content = format!("#include \"{}.lmk.h\"\n\n{}", ns_ident, content);
        }

        header.push_str(&format!("\n#endif /* {}_H */\n", ns_ident.to_uppercase()));

        EmissionData {
            header_contents: header,
            body_contents: content,
            filename: ns_ident,
        }
    }

    pub fn emit_base(&mut self, _base_id: NodeId) -> EmissionData {
        EmissionData::default()
    }

    fn get_include_chain(&self, ns_ident: &str) -> Vec<String> {
        let mut chain = Vec::new();
        match ns_ident {
            "std_lmk_base" => {}
            "std_memory" => chain.push("std_lmk_base.lmk.h".to_owned()),
            "std_lmk_any" => chain.push("std_memory.lmk.h".to_owned()),
            "std_lmk_boolean" => chain.push("std_lmk_any.lmk.h".to_owned()),
            "std_lmk_byte" => chain.push("std_lmk_any.lmk.h".to_owned()),
            "std_lmk_int16" => chain.push("std_lmk_byte.lmk.h".to_owned()),
            "std_lmk_int32" => chain.push("std_lmk_int16.lmk.h".to_owned()),
            "std_lmk_int64" => chain.push("std_lmk_int32.lmk.h".to_owned()),
            "std_lmk_int128" => chain.push("std_lmk_int64.lmk.h".to_owned()),
            "std_lmk_float32" => chain.push("std_lmk_int32.lmk.h".to_owned()),
            "std_lmk_float64" => chain.push("std_lmk_float32.lmk.h".to_owned()),
            "std_lmk_float128" => chain.push("std_lmk_float64.lmk.h".to_owned()),
            "std_lmk_string" => chain.push("std_lmk_float128.lmk.h".to_owned()),
            "std_lmk_fn" => chain.push("std_lmk_string.lmk.h".to_owned()),
            "std_lmk_range" => chain.push("std_lmk_fn.lmk.h".to_owned()),
            "std_sys_env" => chain.push("std_lmk_range.lmk.h".to_owned()),
            "std_std" => {}
            _ => chain.push("std_std.lmk.h".to_owned()),
        }
        chain
    }
}
