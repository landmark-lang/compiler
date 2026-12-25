//! Error boundaries operate on ordinary expressions. Generated calls retain
//! the usual ABI and propagate through their lexical cleanup checkpoints.
//! A failed await follows exactly the same path. Cancellation bypasses a
//! recovery boundary and still unwinds the surrounding task.
use super::*;

impl Generator<'_> {
    /// Lower try(expression), try(work, arguments...) and the analogous
    /// catch(work, handler, arguments...). The handler runs outside its own
    /// boundary so it can decline the error or raise a different one.
    pub(super) fn recover(
        &mut self,
        s: &Scope,
        id: NodeId,
        c: &LmkFunctionCall,
        catch: bool,
    ) -> Res<Value> {
        let inputs = self.args(c);
        if inputs.len() < 1 + usize::from(catch) || c.generic_template.is_some() {
            return Err(if catch {
                "Expected catch(work, handler, arguments...)".into()
            } else {
                "Expected try(work, arguments...)".into()
            });
        }
        let error = Ty::simple("Error");
        let boolean = Ty::simple("boolean");
        self.register(&error)?;
        let mut inner = s.clone();
        let failed = format!("failed_{id}");
        inner.recover = Some(failed.clone());
        let work = self.expr(&inner, inputs[0], None)?;
        let rest = &inputs[1 + usize::from(catch)..];
        let operation = if work.ty.is("fn") {
            let args = rest
                .iter()
                .map(|&i| self.expr(&inner, i, None))
                .collect::<Res<Vec<_>>>()?;
            self.call_value(&inner, work, args)?
        } else {
            if !rest.is_empty() {
                return Err("Expected a callable before additional arguments".into());
            }
            work
        };
        let empty = operation.ty.is("void") || operation.ty.is("Never");
        let success = if empty {
            Ty::simple("Unit")
        } else {
            operation.ty.clone()
        };
        let ty = if catch {
            boolean.clone()
        } else {
            Ty("Result".into(), vec![success.clone(), error.clone()])
        };
        self.register(&ty)?;
        if !catch
            && self.variants(&ty)?
                != [
                    ("Okay".into(), vec![success]),
                    ("Err".into(), vec![error.clone()]),
                ]
        {
            return Err("Result[T,E] requires Okay(T) followed by Err(E)".into());
        }
        let mut out = format!(
            "({{ __label__ {failed}, recovered_{id}; {} attempt_{id}={{0}}; ",
            ty.c()
        );
        let mut handle = String::new();
        if catch {
            let expected = Ty("fn".into(), vec![error.clone(), boolean.clone()]);
            let handler = self.expr(s, inputs[1], Some(&expected))?;
            if handler.ty != expected {
                return Err("catch handler must be fn(Error) => boolean".into());
            }
            out += &format!("{} handler_{id}={}; ", expected.c(), handler.code);
            let handled = self.call_value(
                s,
                Value::new(expected, format!("handler_{id}")),
                vec![Value::new(error.clone(), format!("caught_{id}"))],
            )?;
            handle += &format!(
                "attempt_{id}={}; if(!attempt_{id}){{lm_rethrow(failure_{id}); {} }}",
                handled.code,
                s.checkpoint()
            );
        } else {
            handle += &format!("attempt_{id}.tag=1; attempt_{id}.data.v_Err.p0=caught_{id};");
        }
        if empty || catch {
            out += &format!("(void)({}); ", operation.code);
        } else {
            out += &format!("attempt_{id}.data.v_Okay.p0={}; ", operation.transfer());
        }
        // Even a literal without a nested call has a valid boundary. The
        // frame owns the error across suspension of the recovery handler.
        out+=&format!("if(lm_failure_pending()) goto {failed}; goto recovered_{id}; {failed}: {{
            lmk_LandmarkError *failure_{id}=lm_take_failure();
                        {} caught_{id}={{.f_rawMessage=failure_{id}->message,.f_rawStackTrace=failure_{id}->reason,.f_rawCode=failure_{id}->code}};
            {handle}
        }} recovered_{id}: attempt_{id}; }})",error.c());
        Ok(Value::new(ty, out))
    }
}
