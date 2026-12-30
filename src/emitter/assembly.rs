//! Emit GNU asm directly in the selected function. The C compiler owns
//! register allocation, target constraints and instruction diagnostics.
use super::*;

impl Generator<'_> {
    /// All templates are volatile. The caller remains responsible for declaring
    /// register and memory effects. No user string is interpolated as C code.
    pub(super) fn assembly(&mut self, s: &Scope, asm: &Assembly) -> Res<String> {
        if !s.allow_unsafe {
            return Err("Inline assembly requires an unsafe block or unsafe fn".into());
        }
        if s.worker {
            return Err("Worker isolation forbids inline assembly".into());
        }
        let mut setup = String::from("{\n");
        let mut template = quote(&asm.template);
        if asm.extended {
            for (output, operands) in [(true, &asm.outputs), (false, &asm.inputs)] {
                let mut list = vec![];
                for (i, operand) in operands.iter().enumerate() {
                    let v = self.expr(s, operand.expression, None)?;
                    let ty = &v.ty;
                    if !(ty.integer()
                        || ty.float()
                        || ty.is("boolean")
                        || ty.is("any")
                        || ty.is("Ref"))
                    {
                        return Err(format!(
                            "Assembly requires a scalar or pointer operand, got {}",
                            ty.label()
                        ));
                    }
                    if output
                        && (!v.place
                            || !v.writable
                            || s.comptime.contains(&self.node(operand.expression).id))
                    {
                        return Err("Assembly output requires writable runtime storage".into());
                    }
                    // Sequence address calculation and side effects before asm.
                    // Preserve lvalues for memory constraints and literal constant
                    // expressions for immediate constraints even at -O0.
                    let name = if output {
                        format!("lm_asm_out_{i}")
                    } else {
                        format!("lm_asm_in_{i}")
                    };
                    let code = if output || (v.place && operand.constraint.contains('m')) {
                        setup += &format!("__auto_type {name} = &({});\n", v.code);
                        format!("*{name}")
                    } else if v.constant.is_some() {
                        v.code
                    } else {
                        setup += &format!("{} {name} = {};\n", ty.c(), v.code);
                        name
                    };
                    let label = operand
                        .name
                        .as_ref()
                        .map(|key| format!("[{key}] "))
                        .unwrap_or_default();
                    list.push(format!("{label}{}({code})", quote(&operand.constraint)));
                }
                template += &format!(" : {}", list.join(", "));
            }
            template += &format!(
                " : {}",
                asm.clobbers
                    .iter()
                    .map(|v| quote(v))
                    .collect::<Vec<_>>()
                    .join(", ")
            );
        }
        Ok(format!("{setup}__asm__ __volatile__({template});\n}}\n"))
    }
}
