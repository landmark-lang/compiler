use crate::ast::{AstKind, AstValue, DataType, NodeId, ValueType};

use super::consts::{EmissionData, LmkEmitter, LmkTypeMeta};

impl LmkEmitter {
    pub fn emit_type_identifier(&self, arena: &crate::ast::AstArena, ast: NodeId) -> Option<String> {
        let node = arena.get(ast)?;
        match node.kind {
            AstKind::Namespace => {
                Some(node.alias.replace("::", "_"))
            }
            AstKind::ClassDeclaration => {
                if let Some(internal) = self.get_internal_ident(&node) {
                    return Some(internal);
                }
                let ctx_addr = node.parent.map_or(0, |p| p % 0xFFFF);
                Some(format!("type_{:x}_{}", ctx_addr, node.id))
            }
            AstKind::EnumDeclaration => {
                if let Some(internal) = self.get_internal_ident(&node) {
                    return Some(internal);
                }
                let ctx_addr = node.parent.map_or(0, |p| p % 0xFFFF);
                Some(format!("enum_{:x}_{}", ctx_addr, node.id))
            }
            AstKind::FunctionalType => {
                Some(format!("Fn_{}", ast))
            }
            AstKind::TupleType => {
                Some(format!("tuple_{}", ast))
            }
            AstKind::VariableDeclaration => {
                if node.scope != 0 {
                    return Some(node.id.clone());
                }
                let parent = node.parent.unwrap_or(0);
                match arena.get(parent).map(|p| p.kind) {
                    Some(AstKind::EnumDeclaration | AstKind::EnumVariant) => {
                        Some(format!("var_{:x}_{}", parent, node.id))
                    }
                    _ => Some(format!("global_{:x}_{}", parent, node.id)),
                }
            }
            AstKind::FunctionDeclaration => {
                let parent = node.parent.unwrap_or(0);
                let parent_kind = arena.get(parent).map(|p| p.kind);
                let is_external = node.flags & crate::ast::FLAG_EXTERNAL != 0;
                let scope = node.scope;
                if !is_external && scope == 0 && parent_kind != Some(AstKind::ClassDeclaration) {
                    Some(format!("__fn_{:x}_{}", parent, node.id))
                } else if parent_kind == Some(AstKind::ClassDeclaration) {
                    let class_id = self.emit_type_identifier(arena, parent).unwrap_or_default();
                    Some(format!("{}_{:x}_{}_{}", class_id, parent, node.id, ast))
                } else {
                    Some(node.id.clone())
                }
            }
            AstKind::GenericType => {
                Some("std_lmk_any".to_owned())
            }
            _ => None,
        }
    }

    fn get_internal_ident(&self, node: &crate::ast::AstNode) -> Option<String> {
        let id = match node.id.as_str() {
            "any" => "std_lmk_any",
            "boolean" => "std_lmk_boolean",
            "byte" => "std_lmk_byte",
            "intptr" => "std_lmk_intptr",
            "int16" => "std_lmk_int16",
            "uintptr" => "std_lmk_uintptr",
            "uint16" => "std_lmk_uint16",
            "int32" => "std_lmk_int32",
            "uint32" => "std_lmk_uint32",
            "int64" => "std_lmk_int64",
            "uint64" => "std_lmk_uint64",
            "int128" => "std_lmk_int128",
            "uint128" => "std_lmk_uint128",
            "float32" => "std_lmk_float32",
            "float64" => "std_lmk_float64",
            "float128" => "std_lmk_float128",
            "string" => "std_lmk_string",
            "fn" => "std_lmk_fn",
            "ByteArray" => "std_lmk_bytearray",
            _ => return None,
        };
        Some(id.to_owned())
    }

    pub fn emit_type_ident(&self, arena: &crate::ast::AstArena, ast: NodeId) -> String {
        let node = match arena.get(ast) {
            Some(n) => n,
            None => return "void".to_owned(),
        };
        let base = self.emit_type_identifier(arena, ast);
        match node.kind {
            AstKind::EnumDeclaration => {
                format!("enum {}", base.as_deref().unwrap_or("void"))
            }
            AstKind::TupleType => {
                format!("struct {}", base.as_deref().unwrap_or("void"))
            }
            AstKind::ClassDeclaration => {
                if self.get_internal_ident(node).is_some() {
                    base.unwrap_or_else(|| "void".to_owned())
                } else {
                    format!("struct {}", base.as_deref().unwrap_or("void"))
                }
            }
            _ => base.unwrap_or_else(|| "void".to_owned()),
        }
    }

    pub fn emit_functional_type(&mut self, arena: &crate::ast::AstArena, pair: &mut EmissionData, ast: NodeId) {
        let node = match arena.get(ast) {
            Some(n) => n,
            None => return,
        };
        let ft = match &node.value {
            AstValue::FunctionalType(ft) => ft,
            _ => return,
        };

        let sig_key = &ft.signature;
        if self.is_interned(sig_key) {
            return;
        }

        if node.emitted {
            return;
        }
        if let Ok(mut arena_mut) = self.resolver.arena.write() {
            if let Some(n) = arena_mut.get_mut(ast) {
                n.emitted = true;
            }
        }

        for &pid in &ft.params {
            if let Some(p) = arena.get(pid) {
                match p.kind {
                    AstKind::TupleType => self.emit_tuple_type(arena, pair, pid),
                    AstKind::FunctionalType => self.emit_functional_type(arena, pair, pid),
                    AstKind::EnumDeclaration | AstKind::ClassDeclaration => {
                        self.emit_type_ident(arena, pid);
                    }
                    _ => {}
                }
            }
        }

        let return_type = ft.return_type.as_ref().map(|rt| rt.typename.as_str()).unwrap_or("void");
        let param_types: Vec<String> = ft.params.iter().map(|&pid| {
            arena.get(pid).and_then(|p| {
                if p.kind == AstKind::Identifier {
                    Some(p.id.clone())
                } else {
                    Some(self.emit_type_ident(arena, pid))
                }
            }).unwrap_or_else(|| "void".to_owned())
        }).collect();

        let ident = self.emit_type_identifier(arena, ast).unwrap_or_else(|| format!("Fn_{}", ast));
        pair.header_contents.push_str(&format!(
            "\ntypedef {} (*{})({});\n",
            return_type,
            ident,
            param_types.join(", "),
        ));

        let meta = LmkTypeMeta {
            alias: sig_key.clone(),
            code: self.next_type_code(),
            node_id: Some(ast),
        };
        self.intern_type(sig_key, meta);
    }

    pub fn emit_tuple_type(&mut self, arena: &crate::ast::AstArena, pair: &mut EmissionData, ast: NodeId) {
        let node = match arena.get(ast) {
            Some(n) => n,
            None => return,
        };
        let children = match &node.value {
            AstValue::Block(b) => &b.children,
            _ => return,
        };

        let key = format!("tuple_{}", ast);
        if self.is_interned(&key) {
            return;
        }

        if node.emitted {
            return;
        }
        if let Ok(mut arena_mut) = self.resolver.arena.write() {
            if let Some(n) = arena_mut.get_mut(ast) {
                n.emitted = true;
            }
        }

        for (i, &child) in children.iter().enumerate() {
            if let Some(c) = arena.get(child) {
                match c.kind {
                    AstKind::TupleType => self.emit_tuple_type(arena, pair, child),
                    AstKind::FunctionalType => self.emit_functional_type(arena, pair, child),
                    AstKind::EnumDeclaration | AstKind::ClassDeclaration => {
                        self.emit_type_ident(arena, child);
                    }
                    _ => {}
                }
            }
            let field_type = self.emit_type_ident(arena, child);
            pair.header_contents.push_str(&format!("    {} ${};\n", field_type, i));
        }

        let ident = self.emit_type_identifier(arena, ast).unwrap_or_else(|| format!("tuple_{}", ast));
        pair.header_contents.push_str(&format!("\nstruct {} {{\n", ident));
        for (i, &child) in children.iter().enumerate() {
            let field_type = self.emit_type_ident(arena, child);
            pair.header_contents.push_str(&format!("    {} ${};\n", field_type, i));
        }
        pair.header_contents.push_str("};\n");

        let meta = LmkTypeMeta {
            alias: key.clone(),
            code: self.next_type_code(),
            node_id: Some(ast),
        };
        self.intern_type(&key, meta);
    }

    pub fn emit_type_id(&mut self, arena: &crate::ast::AstArena, node_id: NodeId) -> u64 {
        let node = match arena.get(node_id) {
            Some(n) => n,
            None => return 0,
        };
        let key = match node.kind {
            AstKind::FunctionalType => {
                match &node.value {
                    AstValue::FunctionalType(ft) => ft.signature.clone(),
                    _ => format!("fn_{}", node_id),
                }
            }
            _ => node.alias.clone(),
        };

        if key.is_empty() {
            let code = self.next_type_code();
            return code;
        }

        if let Some(existing) = self.get_interned(&key) {
            return existing.code;
        }

        let code = self.next_type_code();
        let meta = LmkTypeMeta {
            alias: key.clone(),
            code,
            node_id: Some(node_id),
        };
        self.intern_type(&key, meta);
        code
    }

    pub fn emit_variable_declaration(&mut self, arena: &crate::ast::AstArena, pair: &mut EmissionData, var_id: NodeId) {
        let node = match arena.get(var_id) {
            Some(n) => n,
            None => return,
        };
        let var = match &node.value {
            AstValue::Variable(v) => v,
            _ => return,
        };

        let var_type = var.data_type.as_ref();
        let type_node = var_type.and_then(|dt| dt.type_data);

        if let Some(tn) = type_node {
            if let Some(tn_node) = arena.get(tn) {
                match tn_node.kind {
                    AstKind::TupleType => self.emit_tuple_type(arena, pair, tn),
                    AstKind::FunctionalType => self.emit_functional_type(arena, pair, tn),
                    _ => {}
                }
            }
        }

        let type_ident = var_type.map(|dt| dt.typename.as_str()).unwrap_or("void");
        let var_ident = self.emit_type_identifier(arena, var_id).unwrap_or_else(|| node.id.clone());

        if let Some(ref init) = var.initial_value {
            let mut expr_code = String::new();
            self.emit_expression(arena, pair, *init, &mut expr_code);
            pair.body_contents.push_str(&format!("{} {} = {};\n", type_ident, var_ident, expr_code));
        } else {
            let is_obj = var_type.map(|dt| dt.value_type == ValueType::Object).unwrap_or(false);
            let is_func = var_type.map(|dt| dt.value_type == ValueType::Functional).unwrap_or(false);
            if is_obj && !is_func && type_node.map_or(true, |tn| !self.is_number_type(tn)) {
                if let Some(type_node) = type_node {
                    let type_id = self.emit_type_id(arena, type_node);
                    pair.body_contents.push_str(&format!(
                        "{} {} = ({})) {{0}};\n{}.$type = {};\n",
                        type_ident, var_ident, type_ident, var_ident, type_id,
                    ));
                }
            } else {
                pair.body_contents.push_str(&format!("{} {} = ({}) {{0}};\n", type_ident, var_ident, type_ident));
            }
        }
    }

    fn is_number_type(&self, type_node: NodeId) -> bool {
        let arena = match self.resolver.arena.read().ok() {
            Some(a) => a,
            None => return false,
        };
        let node = match arena.get(type_node) {
            Some(n) => n,
            None => return false,
        };
        matches!(node.id.as_str(),
            "int16" | "int32" | "int64" | "int128" | "intptr"
            | "uint16" | "uint32" | "uint64" | "uint128" | "uintptr"
            | "float32" | "float64" | "float128" | "byte" | "boolean"
        )
    }

    fn is_reference_type(&self, data_type: Option<&DataType>) -> bool {
        data_type.map_or(false, |dt| {
            dt.is_reference_type || matches!(dt.typename.as_str(), "any" | "ByteArray")
        })
    }

    pub(crate) fn is_this_param(&self, arena: &crate::ast::AstArena, param_id: NodeId, data_type: Option<&DataType>) -> bool {
        let node = match arena.get(param_id) {
            Some(n) => n,
            None => return false,
        };
        node.id == "this" && !self.is_reference_type(data_type)
    }

    pub(crate) fn emit_indent(&self, level: usize) -> String {
        "\t".repeat(level)
    }
}
