use crate::ast::{AstKind, AstOp, AstValue, NodeId};

use super::consts::{EmissionData, LmkEmitter};

impl LmkEmitter {
    pub fn emit_function_body(
        &mut self, arena: &crate::ast::AstArena, pair: &mut EmissionData,
        fn_id: NodeId, body: &mut String, indent: usize,
    ) {
        let fn_node = match arena.get(fn_id) {
            Some(n) => n,
            None => return,
        };
        let fn_data = match &fn_node.value {
            AstValue::Function(f) => f,
            _ => return,
        };

        for &child_id in &fn_data.children.children {
            body.push_str(&self.emit_indent(indent));
            self.emit_statement(arena, pair, child_id, body, indent);
        }
    }

    pub fn emit_statement(
        &mut self, arena: &crate::ast::AstArena, pair: &mut EmissionData,
        stmt_id: NodeId, body: &mut String, indent: usize,
    ) {
        let node = match arena.get(stmt_id) {
            Some(n) => n,
            None => return,
        };

        match node.kind {
            AstKind::VariableDeclaration => {
                let var = match &node.value {
                    AstValue::Variable(v) => v,
                    _ => return,
                };
                let type_ident = var.data_type.as_ref().map(|dt| dt.typename.as_str()).unwrap_or("void");
                let var_ident = self.emit_type_identifier(arena, stmt_id).unwrap_or_else(|| node.id.clone());

                if let Some(ref init) = var.initial_value {
                    body.push_str(&format!("{} {} = ", type_ident, var_ident));
                    self.emit_expression(arena, pair, *init, body);
                    body.push_str(";\n");
                } else {
                    body.push_str(&format!("{} {} = {{0}};\n", type_ident, var_ident));
                }
            }
            AstKind::Directive => {
                let dir = match &node.value {
                    AstValue::Directive(d) => d,
                    _ => return,
                };
                match dir.kind {
                    crate::ast::DirectiveKind::Return => {
                        body.push_str("return");
                        if let Some(arg) = dir.arg1 {
                            body.push(' ');
                            self.emit_expression(arena, pair, arg, body);
                        }
                        body.push_str(";\n");
                    }
                    crate::ast::DirectiveKind::Break => {
                        body.push_str("break;\n");
                    }
                    crate::ast::DirectiveKind::Continue => {
                        body.push_str("continue;\n");
                    }
                    crate::ast::DirectiveKind::Defer => {
                        body.push_str("// defer not supported in C backend\n");
                    }
                    crate::ast::DirectiveKind::None => {}
                }
            }
            AstKind::If | AstKind::When | AstKind::While => {
                let cond = match &node.value {
                    AstValue::Conditional(c) => c,
                    _ => return,
                };

                if node.kind == AstKind::If || node.kind == AstKind::When {
                    body.push_str("if(");
                } else {
                    body.push_str("while(");
                }
                if let Some(cond_expr) = cond.condition {
                    self.emit_expression(arena, pair, cond_expr, body);
                }
                body.push_str(") {\n");

                for &child_id in &cond.children.children {
                    body.push_str(&self.emit_indent(indent + 1));
                    self.emit_statement(arena, pair, child_id, body, indent + 1);
                }

                if node.kind == AstKind::When {
                    body.push_str(&format!("{}lmk_exit(0xFEED);\n", self.emit_indent(indent + 1)));
                }

                body.push_str(&format!("{}}}\n\n", self.emit_indent(indent)));

                if let Some(else_id) = cond.branch {
                    if let Some(else_node) = arena.get(else_id) {
                        if else_node.kind == AstKind::Else {
                            body.push_str(&format!("{}else {{\n", self.emit_indent(indent)));
                            let else_cond = match &else_node.value {
                                AstValue::Conditional(c) => c,
                                _ => return,
                            };
                            for &child_id in &else_cond.children.children {
                                body.push_str(&self.emit_indent(indent + 1));
                                self.emit_statement(arena, pair, child_id, body, indent + 1);
                            }
                            body.push_str(&format!("{}}}\n\n", self.emit_indent(indent)));
                        }
                    }
                }
            }
            AstKind::Forever => {
                body.push_str("while(true) {\n");
                if let AstValue::Conditional(cond) = &node.value {
                    for &child_id in &cond.children.children {
                        body.push_str(&self.emit_indent(indent + 1));
                        self.emit_statement(arena, pair, child_id, body, indent + 1);
                    }
                }
                body.push_str(&format!("{}}}\n\n", self.emit_indent(indent)));
            }
            _ => {
                self.emit_expression(arena, pair, stmt_id, body);
                body.push_str(";\n");
            }
        }
    }

    pub fn emit_expression(
        &mut self, arena: &crate::ast::AstArena, pair: &mut EmissionData,
        expr_id: NodeId, body: &mut String,
    ) {
        let node = match arena.get(expr_id) {
            Some(n) => n,
            None => return,
        };

        if node.kind != AstKind::Expression {
            self.emit_expression_unit(arena, pair, expr_id, body);
            return;
        }

        let expr = match &node.value {
            AstValue::Expression(e) => e,
            _ => return,
        };

        let Some(op) = expr.operator else {
            if let Some(left) = expr.left {
                self.emit_expression(arena, pair, left, body);
            }
            return;
        };

        match op {
            AstOp::Not => {
                body.push('!');
                if let Some(left) = expr.left {
                    self.emit_expression(arena, pair, left, body);
                }
            }
            AstOp::UnaryNegate => {
                body.push('-');
                if let Some(left) = expr.left {
                    self.emit_expression(arena, pair, left, body);
                }
            }
            AstOp::SizeOf => {
                body.push_str("sizeof(");
                if let Some(left) = expr.left {
                    let left_type = self.emit_type_ident(arena, left);
                    body.push_str(&left_type);
                }
                body.push(')');
            }
            AstOp::TypeOf => {
                if let Some(left) = expr.left {
                    let type_id = self.emit_type_id(arena, left);
                    body.push_str(&type_id.to_string());
                }
            }
            AstOp::Typename => {
                if let Some(left) = expr.left {
                    let left_type = self.emit_type_ident(arena, left);
                    body.push_str(&format!("lmk_str_new(\"{}\", {})", left_type, left_type.len()));
                }
            }
            AstOp::Async | AstOp::AsyncVoid => {}
            AstOp::Typecast => self.emit_typecast(arena, pair, expr_id, body),
            AstOp::InstanceOf => self.emit_type_comparison(arena, pair, expr_id, body),
            AstOp::InlineAssign => {
                if let Some(left) = expr.left {
                    self.emit_expression(arena, pair, left, body);
                }
                body.push_str(" = ");
                if let Some(right) = expr.right {
                    self.emit_expression(arena, pair, right, body);
                }
            }
            _ => {
                body.push('(');
                if let Some(left) = expr.left {
                    self.emit_expression(arena, pair, left, body);
                }
                body.push_str(self.operator_str(op));
                if let Some(right) = expr.right {
                    self.emit_expression(arena, pair, right, body);
                }
                body.push(')');
            }
        }
    }

    fn emit_expression_unit(
        &mut self, arena: &crate::ast::AstArena, pair: &mut EmissionData,
        expr_id: NodeId, body: &mut String,
    ) {
        let node = match arena.get(expr_id) {
            Some(n) => n,
            None => return,
        };

        match node.kind {
            AstKind::Identifier => {
                self.emit_identifier_expression(arena, expr_id, body, false);
            }
            AstKind::BaseDeclaration | AstKind::ClassDeclaration | AstKind::EnumDeclaration
            | AstKind::FunctionalType | AstKind::TupleType => {
                let ident = self.emit_type_ident(arena, expr_id);
                body.push_str(&ident);
            }
            AstKind::IntLiteral | AstKind::LongLiteral | AstKind::NullLiteral
            | AstKind::FloatLiteral | AstKind::BooleanLiteral => {
                body.push_str(&node.alias);
            }
            AstKind::StringLiteral => {
                body.push_str(&format!("lmk_str_new(\"{}\", {})", node.id, node.id.len()));
            }
            AstKind::CharacterLiteral => {
                body.push_str(&node.id);
            }
            AstKind::FunctionCall => {
                let call = match &node.value {
                    AstValue::FunctionCall(c) => c,
                    _ => return,
                };
                if let Some(ref fn_id) = call.function_identifier {
                    body.push_str(&fn_id.tag);
                }
                body.push('(');
                if let Some(tagged) = call.tagged {
                    if let Some(tagged_node) = arena.get(tagged) {
                        if tagged_node.symbol_type == crate::ast::SymbolType::ClassFunction {
                            if let Some(parent) = tagged_node.parent {
                                if let Some(parent_node) = arena.get(parent) {
                                    if parent_node.symbol_type == crate::ast::SymbolType::ClassFunction {
                                        body.push_str("this");
                                    } else {
                                        body.push_str("null");
                                    }
                                }
                            }
                        }
                    }
                }
                for (i, &arg_id) in call.arguments.iter().enumerate() {
                    if i > 0 || call.tagged.is_some() {
                        body.push_str(", ");
                    }
                    let arg = match arena.get(arg_id) {
                        Some(a) => a,
                        None => continue,
                    };
                    if arg.flags & crate::ast::FLAG_REFERENCE != 0 {
                        body.push('&');
                    }
                    self.emit_expression(arena, pair, arg_id, body);
                }
                body.push(')');
            }
            AstKind::StaticReference => {
                let ref_data = match &node.value {
                    AstValue::PropertyReference(r) => r,
                    _ => return,
                };
                if let Some(val) = ref_data.value {
                    self.emit_expression(arena, pair, val, body);
                }
            }
            AstKind::ObjectReference => {
                let obj_str = self.emit_object_reference(arena, pair, expr_id);
                body.push_str(&obj_str);
            }
            AstKind::TupleLiteral => {
                self.emit_tuple_literal(arena, pair, expr_id, body);
            }
            AstKind::ListLiteral => {
                self.emit_array_literal(arena, pair, expr_id, body);
            }
            AstKind::ObjectLiteral => {
                let obj = match &node.value {
                    AstValue::ObjectLiteral(o) => o,
                    _ => return,
                };
                if let Some(ref dt) = obj.data_type {
                    let type_ident = self.emit_type_ident(arena, dt.type_data.unwrap_or(0));
                    body.push_str(&format!("({}) {{ ", type_ident));
                    for prop in &obj.properties {
                        body.push_str(&format!(".{} = ", prop.name));
                        if let Some(val) = prop.value {
                            self.emit_expression(arena, pair, val, body);
                        }
                        body.push_str(", ");
                    }
                    body.push_str("}");
                }
            }
            _ => {}
        }
    }

    fn emit_identifier_expression(
        &mut self, arena: &crate::ast::AstArena,
        ident_id: NodeId, body: &mut String, no_deref: bool,
    ) {
        let node = match arena.get(ident_id) {
            Some(n) => n,
            None => return,
        };
        let ident = match &node.value {
            AstValue::Identifier(i) => i,
            _ => return,
        };

        if let Some(tagged) = ident.tagged {
            if let Some(tagged_node) = arena.get(tagged) {
                if tagged_node.kind == AstKind::FunctionDeclaration {
                    body.push('&');
                }
            }
        }

        if node.id == "this" && !no_deref {
            body.push_str(&format!("(*{})", node.id));
        } else {
            body.push_str(&node.id);
        }
    }

    fn emit_typecast(
        &mut self, arena: &crate::ast::AstArena, pair: &mut EmissionData,
        expr_id: NodeId, body: &mut String,
    ) {
        let expr = match arena.get(expr_id) {
            Some(n) => n,
            None => return,
        };
        let e = match &expr.value {
            AstValue::Expression(e) => e,
            _ => return,
        };
        let Some(left) = e.left else { return };
        let Some(right) = e.right else { return };

        let target_type = self.emit_type_ident(arena, right);
        let source_type = self.get_data_type_at(arena, left);

        if self.is_number_type_by_name(&target_type) && self.is_number_type_by_name(&source_type.as_deref().unwrap_or("")) {
            body.push_str(&format!("(({})", target_type));
            self.emit_expression(arena, pair, left, body);
            body.push(')');
        } else if source_type.as_deref() == Some("any") && !self.is_ref_type_name(&target_type) {
            body.push_str(&format!("(*({}*)", target_type));
            self.emit_expression(arena, pair, left, body);
            body.push(')');
        } else if source_type.as_deref() == Some("any") {
            body.push_str(&format!("({})&", target_type));
            self.emit_expression(arena, pair, left, body);
        } else {
            body.push_str(&format!("(std_lmk_any)&"));
            self.emit_expression(arena, pair, left, body);
        }
    }

    fn emit_type_comparison(
        &mut self, arena: &crate::ast::AstArena, _pair: &mut EmissionData,
        expr_id: NodeId, body: &mut String,
    ) {
        let expr = match arena.get(expr_id) {
            Some(n) => n,
            None => return,
        };
        let e = match &expr.value {
            AstValue::Expression(e) => e,
            _ => return,
        };
        let Some(left) = e.left else { return };
        let Some(right) = e.right else { return };

        let left_node = match arena.get(left) {
            Some(n) => n,
            None => return,
        };
        let name = if left_node.kind == AstKind::Identifier {
            if left_node.id == "this" {
                left_node.id.clone()
            } else {
                left_node.id.clone()
            }
        } else {
            String::new()
        };
        let access = if left_node.id == "this" || name.is_empty() { "." } else { "->" };

        let type_id = self.emit_type_id(arena, right);
        body.push_str(&format!("{}{}$type == {}", name, access, type_id));
    }

    fn emit_tuple_literal(
        &mut self, arena: &crate::ast::AstArena, pair: &mut EmissionData,
        expr_id: NodeId, body: &mut String,
    ) {
        let node = match arena.get(expr_id) {
            Some(n) => n,
            None => return,
        };
        let children = match &node.value {
            AstValue::Block(b) => &b.children,
            _ => return,
        };

        if let Some(dt) = self.resolver.get_data_type(expr_id) {
            if let Some(tn) = dt.type_data {
                self.emit_tuple_type(arena, pair, tn);
                let type_ident = self.emit_type_ident(arena, tn);
                body.push_str(&format!("({}) {{ ", type_ident));
                for (i, &child) in children.iter().enumerate() {
                    body.push_str(&format!(".${} = ", i));
                    self.emit_expression(arena, pair, child, body);
                    body.push_str(", ");
                }
                body.push_str("}");
            }
        }
    }

    fn emit_array_literal(
        &mut self, arena: &crate::ast::AstArena, pair: &mut EmissionData,
        expr_id: NodeId, body: &mut String,
    ) {
        let node = match arena.get(expr_id) {
            Some(n) => n,
            None => return,
        };
        let children = match &node.value {
            AstValue::Block(b) => &b.children,
            _ => return,
        };

        let ctor = self.locate_function_by_id(arena, "__new_vector", "fn(std::lmk::base::any, std::lmk::base::int32)");
        if let Some(ctor_id) = ctor {
            let ctor_ident = self.emit_type_identifier(arena, ctor_id).unwrap_or_else(|| "__new_vector".to_owned());
            let item_type = arena.get(expr_id).and_then(|_n| {
                self.resolver.get_data_type(expr_id)
            }).map(|dt| dt.typename).unwrap_or_else(|| "void".to_owned());
            body.push_str(&format!("{}(({}[]){{ ", ctor_ident, item_type));
            for (i, &child) in children.iter().enumerate() {
                if i > 0 {
                    body.push_str(", ");
                }
                self.emit_expression(arena, pair, child, body);
            }
            body.push_str(&format!(" }}, {})", children.len()));
        }
    }

    fn emit_object_reference(
        &mut self, arena: &crate::ast::AstArena, pair: &mut EmissionData,
        expr_id: NodeId,
    ) -> String {
        let node = match arena.get(expr_id) {
            Some(n) => n,
            None => return String::new(),
        };
        let ref_data = match &node.value {
            AstValue::PropertyReference(r) => r,
            _ => return String::new(),
        };

        let lhs = match ref_data.head {
            Some(head) => {
                let head_node = match arena.get(head) {
                    Some(n) => n,
                    None => return String::new(),
                };
                if head_node.kind == AstKind::Identifier {
                    if head_node.id == "this" {
                        format!("(*{})", head_node.id)
                    } else {
                        head_node.id.clone()
                    }
                } else {
                    let mut s = String::new();
                    self.emit_expression(arena, pair, head, &mut s);
                    s
                }
            }
            None => return String::new(),
        };

        let rhs = ref_data.value;
        let next = ref_data.next;

        if let Some(next_id) = next {
            if let Some(next_node) = arena.get(next_id) {
                if next_node.kind == AstKind::FunctionCall {
                    let call = match &next_node.value {
                        AstValue::FunctionCall(c) => c,
                        _ => return String::new(),
                    };
                    let mut result = if head_node_is_this(arena, ref_data.head) {
                        format!("{}.{}(", lhs, ref_data.name)
                    } else {
                        format!("{}->{}(", lhs, ref_data.name)
                    };
                    result.push('&');
                    result.push_str(&lhs);
                    if let Some(ref _fn_id) = call.function_identifier {
                        for &arg_id in call.arguments.iter() {
                            result.push_str(", ");
                            self.emit_expression(arena, pair, arg_id, &mut result);
                        }
                    }
                    result.push(')');
                    return result;
                }
            }
        }

        if let Some(rhs_id) = rhs {
            let rhs_node = match arena.get(rhs_id) {
                Some(n) => n,
                None => return String::new(),
            };
            if rhs_node.kind == AstKind::FunctionCall {
                let call = match &rhs_node.value {
                    AstValue::FunctionCall(c) => c,
                    _ => return String::new(),
                };
                let mut result = format!("{}->{}(", lhs, ref_data.name);
                if head_node_is_this(arena, ref_data.head) {
                    result.push_str(&lhs);
                } else {
                    result.push('&');
                    result.push_str(&lhs);
                }
                for &arg_id in call.arguments.iter() {
                    result.push_str(", ");
                    self.emit_expression(arena, pair, arg_id, &mut result);
                }
                result.push(')');
                return result;
            }

            let access = if head_node_is_this(arena, ref_data.head) { "." } else { "->" };
            if rhs_node.kind == AstKind::ObjectReference {
                let nested = self.emit_object_reference(arena, pair, rhs_id);
                format!("{}->{}.{}", lhs, ref_data.name, nested)
            } else {
                format!("{}{}{}", lhs, access, ref_data.name)
            }
        } else {
            let access = if head_node_is_this(arena, ref_data.head) { "." } else { "->" };
            format!("{}{}{}", lhs, access, ref_data.name)
        }
    }

    fn operator_str(&self, op: AstOp) -> &'static str {
        match op {
            AstOp::Addition => " + ",
            AstOp::And => " & ",
            AstOp::ConditionalAnd => " && ",
            AstOp::ConditionalOr => " || ",
            AstOp::Divide => " / ",
            AstOp::DivideFloor => " / ",
            AstOp::Equals => " == ",
            AstOp::Greater => " > ",
            AstOp::GreaterOrEqual => " >= ",
            AstOp::LeftShift => " << ",
            AstOp::Lesser => " < ",
            AstOp::LesserOrEqual => " <= ",
            AstOp::Modulo => " % ",
            AstOp::Multiply => " * ",
            AstOp::NotEquals => " != ",
            AstOp::Or => " | ",
            AstOp::RightShift => " >> ",
            AstOp::Subtract => " - ",
            _ => " ? ",
        }
    }

    fn get_data_type_at(&self, arena: &crate::ast::AstArena, node_id: NodeId) -> Option<String> {
        let node = arena.get(node_id)?;
        match &node.value {
            AstValue::Variable(v) => v.data_type.as_ref().map(|dt| dt.typename.clone()),
            AstValue::Expression(e) => e.data_type.as_ref().map(|dt| dt.typename.clone()),
            AstValue::Identifier(i) => i.data_type.as_ref().map(|dt| dt.typename.clone()),
            AstValue::FunctionCall(c) => c.data_type.as_ref().map(|dt| dt.typename.clone()),
            _ => self.resolver.get_data_type(node_id).map(|dt| dt.typename),
        }
    }

    fn is_number_type_by_name(&self, name: &str) -> bool {
        matches!(name,
            "int16" | "int32" | "int64" | "int128" | "intptr"
            | "uint16" | "uint32" | "uint64" | "uint128" | "uintptr"
            | "float32" | "float64" | "float128" | "byte" | "boolean"
            | "std_lmk_int16" | "std_lmk_int32" | "std_lmk_int64" | "std_lmk_int128" | "std_lmk_intptr"
            | "std_lmk_uint16" | "std_lmk_uint32" | "std_lmk_uint64" | "std_lmk_uint128" | "std_lmk_uintptr"
            | "std_lmk_float32" | "std_lmk_float64" | "std_lmk_float128" | "std_lmk_byte" | "std_lmk_boolean"
        )
    }

    fn is_ref_type_name(&self, name: &str) -> bool {
        matches!(name, "any" | "ByteArray" | "std_lmk_any" | "std_lmk_bytearray")
    }

    pub(crate) fn locate_function_by_id(
        &self, arena: &crate::ast::AstArena, tag: &str, sig: &str,
    ) -> Option<NodeId> {
        let parent = self.main_namespace_node?;
        let parent_node = arena.get(parent)?;
        let ns = parent_node.as_namespace()?;
        for &child in &ns.children.children {
            let c = arena.get(child)?;
            if c.kind == AstKind::FunctionDeclaration && c.id == tag {
                let fn_data = c.as_function()?;
                let decl_sig = fn_data.identifier.as_ref().map(|id| id.signature.clone()).unwrap_or_default();
                if decl_sig == sig {
                    return Some(child);
                }
            }
        }
        None
    }
}

fn head_node_is_this(arena: &crate::ast::AstArena, head: Option<NodeId>) -> bool {
    head.and_then(|h| arena.get(h))
        .map(|n| n.id == "this")
        .unwrap_or(false)
}
