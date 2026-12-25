//! Only an explicit Landmark raise sets the pending failure. Parser errors,
//! arithmetic traps, interpreter limits and calls requiring a live event loop
//! remain compiler diagnostics, even inside a try expression.
use super::*;

/// The value travels separately from the diagnostic. Keep the success type of
/// the outermost failed operation to build Result[T, Error] without executing
/// an unselected branch or trying the operation a second time.
pub(super) struct Raised {
    pub error: Constant,
    pub result: Ty,
}

impl Eval<'_> {
    pub(super) fn raise(&mut self, value: Constant) -> Res<Constant> {
        let Constant::Record { owner, fields, .. } = &value else {
            return Err("Expected Error".into());
        };
        if owner != "Error" {
            return Err("Expected Error".into());
        }
        let (Some(Constant::Str(code)), Some(Constant::Str(message))) =
            (fields.get("rawCode"), fields.get("rawMessage"))
        else {
            return Err("Invalid Error representation".into());
        };
        let diagnostic = format!("Uncaught comptime error {code}: {message}");
        self.raised = Some(Raised {
            error: value,
            result: Ty::simple("Never"),
        });
        Err(diagnostic)
    }

    /// Append the frame while unwinding. Reading the trace later never needs
    /// a pointer to a discarded environment or borrowed AST string.
    pub(super) fn trace_failure(&mut self, node: &AstNode, result: &Ty) {
        if let Some(raised) = &mut self.raised {
            raised.result = result.clone();
            if let Constant::Record { fields, .. } = &mut raised.error {
                if let Some(Constant::Str(trace)) = fields.get_mut("rawStackTrace") {
                    let file = std::path::Path::new(&node.source)
                        .file_name()
                        .and_then(|s| s.to_str())
                        .unwrap_or(&node.source);
                    trace.push_str(&format!(
                        "\n  at {} ({}:{}:{})",
                        node.id, file, node.line, node.column
                    ));
                }
            }
        }
    }

    pub(super) fn recover(&mut self, env: &mut Env, n: &AstNode) -> Res<Constant> {
        let catch = n.id == "catch";
        let ids = self.arguments(n)?;
        let offset = 1 + usize::from(catch);
        if ids.len() < offset || n.as_function_call().unwrap().generic_template.is_some() {
            return Err("Expected a protected operation and optional handler".into());
        }
        let handler = if catch {
            let handler = self.expression(env, ids[1])?;
            if handler.ty()
                != Ty(
                    "fn".into(),
                    vec![Ty::simple("Error"), Ty::simple("boolean")],
                )
            {
                return Err("catch handler must be fn(Error) => boolean".into());
            }
            Some(handler)
        } else {
            None
        };
        let operation = self.take(env, ids[0]).and_then(|work| {
            if matches!(work, Constant::Callable(..)) {
                let args = ids[offset..]
                    .iter()
                    .map(|&id| self.expression(env, id))
                    .collect::<Res<_>>()?;
                self.apply_callback(work, args)
            } else if ids.len() != offset {
                Err("Expected a callable before additional arguments".into())
            } else {
                Ok(work)
            }
        });
        let (success, tag, payload) = match operation {
            Ok(value) => {
                if catch {
                    self.dispose(value)?;
                    return Ok(Constant::Bool(false));
                }
                let value = if value == Constant::Unit {
                    Constant::Zero(Ty::simple("Unit"))
                } else {
                    value
                };
                (value.ty(), "Okay", value)
            }
            Err(diagnostic) => {
                let Some(mut failure) = self.raised.take() else {
                    return Err(diagnostic);
                };
                if let Some(handler) = handler {
                    if self.apply_callback(handler, vec![failure.error.clone()])?
                        == Constant::Bool(true)
                    {
                        return Ok(Constant::Bool(true));
                    }
                    failure.result = Ty::simple("boolean");
                    self.raised = Some(failure);
                    return Err(diagnostic);
                }
                let result = self
                    .operand_type(env, ids[0])
                    .ok()
                    .filter(|t| !t.is("fn"))
                    .unwrap_or(failure.result);
                let success = if result.is("Never") || result.is("void") {
                    Ty::simple("Unit")
                } else {
                    result
                };
                (success, "Err", failure.error)
            }
        };
        self.variant(
            "Result",
            vec![success.label(), "Error".into()],
            tag,
            vec![payload],
        )
    }

    /// A cleanup may raise internally and handle that error. The incoming
    /// error remains authoritative after cleanup. A real compiler diagnostic
    /// is never suppressed by a preceding language-level exception.
    pub(super) fn cleanup(
        &mut self,
        env: &mut Env,
        actions: Vec<Cleanup>,
        mut flow: Res<Flow>,
    ) -> Res<Flow> {
        if flow.is_err() && self.raised.is_none() {
            return flow;
        }
        // Generated defers and value drops execute before C leaves the
        // enclosing block and runs its named lifetime cleanup guards.
        let (arenas, actions): (Vec<_>, Vec<_>) = actions
            .into_iter()
            .partition(|a| matches!(a, Cleanup::Arena(_)));
        for action in actions.into_iter().rev().chain(arenas.into_iter().rev()) {
            let previous = self.raised.take();
            let completed = match action {
                Cleanup::Arena(i) => self.close_arena(i),
                Cleanup::Defer(id) => self.expression(env, id).map(|_| ()),
                Cleanup::Owner(slot) if self.owners.remove(&slot) => {
                    self.dispose(self.read(&Constant::Location(slot))?)
                }
                _ => Ok(()),
            };
            if let Err(msg) = completed {
                if self.raised.is_none() {
                    return Err(msg);
                }
                if previous.is_none() {
                    flow = Err(msg);
                }
            }
            if previous.is_some() {
                self.raised = previous;
            }
        }
        flow
    }
}
