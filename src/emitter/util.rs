use crate::ast::{AstKind, NodeId};

use super::consts::{LmkEmitter};

impl LmkEmitter {
    pub fn emit_type_table(&mut self, _arena: &crate::ast::AstArena, _main_file: &str, num_types: usize) {
        let main_emission = &mut self.main_function_emission;
        main_emission.body_contents.push_str(&format!(
            "static inline void $___lmk_rt_initTypeTable() {{\n\
             \t$typeTable = lmk_table_init({});\n",
            num_types,
        ));
        for (_, meta) in &self.saved_types {
            main_emission.body_contents.push_str(&format!(
                "\tlmk_table_set($typeTable, {}, lmk_type_init(\"{}\", {}, {}));\n",
                meta.code, meta.alias, meta.alias.len(), meta.code,
            ));
        }
        main_emission.body_contents.push_str("}\n\n");
    }

    pub fn emit_static_initializers(&mut self) {
        self.static_data_emission.body_contents.push_str("}\n");
        self.main_function_emission
            .body_contents
            .push_str(&self.static_data_emission.body_contents);
    }

    pub fn emit_on_panic_stub(&mut self, arena: &crate::ast::AstArena) {
        if self.locate_function_by_id(arena, "onPanic", "fn(std::lmk::base::Error)").is_none() {
            self.main_function_emission.body_contents.push_str(
                "std_lmk_boolean onPanic(std_lmk_Error error) { return false; }\n\n",
            );
        }
    }

    pub fn emit_await_thread_stub(&mut self, arena: &crate::ast::AstArena) {
        if self.locate_function_by_id(arena, "awaitThread", "fn(std::lmk::base::Thread)").is_none() {
            self.main_function_emission.body_contents.push_str(
                "std_lmk_boolean awaitThread(std_lmk_Thread thread) { return false; }\n\n",
            );
        }
    }

    pub fn emit_main_function(&mut self, arena: &crate::ast::AstArena) {
        let main_fn = self.find_main_function(arena);
        self.main_function_emission.body_contents.push_str(
            "int main(int argc, char** args) {\n\
             \tlmk_gc_init(&$__gc, &argc);\n\
             \t$objectCount = 0;\n\
             \t$___lmk_rt_initTypeTable();\n\
             \t$___lmk_rt_initStatic();\n",
        );
        if let Some((fn_ident, _)) = main_fn {
            self.main_function_emission
                .body_contents
                .push_str(&format!("\t{}(__lmk_prepareEnvironment(argc, args));\n", fn_ident));
        }
        self.main_function_emission.body_contents.push_str(
            "\tlmk_table_deallocate($typeTable);\n\
             \tlmk_gc_destroy(&$__gc);\n\
             \treturn 0;\n\
             }\n",
        );
    }

    fn find_main_function(&self, arena: &crate::ast::AstArena) -> Option<(String, NodeId)> {
        let main_ns = self.main_namespace_node?;
        let ns_node = arena.get(main_ns)?;
        let ns = ns_node.as_namespace()?;
        for &child in &ns.children.children {
            let c = arena.get(child)?;
            if c.kind == AstKind::FunctionDeclaration && c.id == "main" {
                let fn_data = c.as_function()?;
                if let Some(ref ident) = fn_data.identifier {
                    if ident.signature == "fn(mut std::sys::env::Environment)" {
                        let fn_ident = self.emit_type_identifier(arena, child)
                            .unwrap_or_else(|| "__fn_main".to_owned());
                        return Some((fn_ident, child));
                    }
                }
            }
        }
        None
    }
}
