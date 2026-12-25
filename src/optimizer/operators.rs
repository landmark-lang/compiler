//! Staged operators share the backend's overload protocol. Mutations take
//! a location before evaluating the RHS. This is especially important when
//! the key calls a function or the RHS changes another member of the owner.
use super::*;

impl Eval<'_> {
    pub(super) fn operator(
        &mut self,
        env: &mut Env,
        e: &LmkExpression,
        op: AstOp,
        rhs: NodeId,
    ) -> Res<Constant> {
        let assignment = matches!(
            op,
            InlineAssign
                | AssignConstruct
                | AssignAdd
                | AssignSubtract
                | AssignMultiply
                | AssignDivide
                | AssignRemainder
        );
        let Some(left) = e.left else {
            let v = self.expression(env, rhs)?;
            let token = op.spelling().ok_or("Unsupported unary operator")?;
            let ty = v.ty();
            if self.symbols.has_operator(&ty, token, 1) {
                return self.invoke(&ty, Some(v), Lookup::Operator(token, None), vec![], &[]);
            }
            return calc(op, None, v);
        };
        if assignment {
            if let Some(index) = self
                .node(left)
                .as_expression()
                .filter(|index| index.operator == Some(SubscriptGet))
            {
                return self.index_assign(env, index, op, rhs);
            }
        }
        let location = if assignment || self.addressable(env, left) {
            Some(self.location(env, left)?)
        } else {
            None
        };
        let a = if let Some(i) = location {
            self.read(&Constant::Location(i))?
        } else {
            self.expression(env, left)?
        };
        if op == ConditionalAnd && a == Constant::Bool(false)
            || op == ConditionalOr && a == Constant::Bool(true)
        {
            return Ok(a);
        }
        let ty = a.ty();
        if matches!(op, Typecast | InstanceOf) {
            let n = self.node(rhs);
            let d = DataType {
                typename: n.id.clone(),
                type_data: Some(rhs),
                ..Default::default()
            };
            let d = n.type_operand.as_ref().unwrap_or(&d);
            let target = if op == InstanceOf {
                self.semantics().pattern(d, &self.sub)?
            } else {
                self.semantics().ty(d, &self.sub)?
            };
            if op == InstanceOf {
                return Ok(Constant::Bool(self.semantics().satisfies(&ty, &target)));
            }
            if ty == target {
                return Ok(a);
            }
            if self.symbols.has_operator(&ty, "as", 1) {
                return self.invoke(
                    &ty,
                    Some(a),
                    Lookup::Operator("as", Some(&target)),
                    vec![],
                    &[],
                );
            }
            if target.is("string") {
                return Ok(Constant::Str(match a {
                    Constant::Integer(bits, t) if t.starts_with("int") => {
                        (bits as i128).to_string()
                    }
                    Constant::Integer(bits, _) => bits.to_string(),
                    Constant::Int(i) => i.to_string(),
                    Constant::Bool(b) => b.to_string(),
                    Constant::Float(f) => float_text(f),
                    Constant::Float32(f) => float_text(f as f64),
                    _ => return Err("Invalid compile-time string conversion".into()),
                }));
            }
            return a.convert_to(&target.label());
        }
        let replace = matches!(op, InlineAssign | AssignConstruct)
            && self.semantics().needs_drop(&ty)?
            && !self.symbols.has_operator(&ty, "=", 2);
        if replace
            && self.node(left).as_identifier().is_some()
            && self.node(rhs).as_identifier().is_some()
            && self.node(left).id == self.node(rhs).id
        {
            if !location.is_some_and(|i| self.cells[i].writable) {
                return Err("Assignment requires a mutable location".into());
            }
            return Ok(a);
        }
        let b = if replace {
            self.take(env, rhs)?
        } else {
            self.expression(env, rhs)?
        };
        if let Constant::ArrayView(slot, _) = &a {
            if op == SubscriptGet {
                return self.array_get(*slot, &b);
            }
        }
        let token = op.spelling().ok_or("Unsupported compile-time operator")?;
        if !(ty.is("Array") && op == SubscriptGet || ty.is("string") && op == Equals)
            && self.symbols.has_operator(&ty, token, 2)
        {
            let receiver = location.map(Constant::Location).unwrap_or(a);
            return self.invoke(
                &ty,
                Some(receiver),
                Lookup::Operator(token, None),
                vec![b],
                &[],
            );
        }
        if matches!(op, Equals | NotEquals)
            && !(ty.integer()
                || ty.float()
                || matches!(ty.0.as_str(), "boolean" | "Ref" | "string" | "any"))
        {
            return Err(format!("Invalid comparison on {}", ty.label()));
        }
        if replace {
            self.dispose(a.clone())?;
        }
        let result = if matches!(op, InlineAssign | AssignConstruct) {
            b
        } else {
            calc(op, Some(a), b)?
        };
        if assignment {
            let i = location.ok_or("Invalid comptime assignment")?;
            self.store(i, result)?;
            return self.read(&Constant::Location(i));
        }
        Ok(result)
    }

    /// Snapshot a key once, including any calls it contains. A compound
    /// update is a getter, an operation on the item and one setter.
    fn index_assign(
        &mut self,
        env: &mut Env,
        index: &LmkExpression,
        op: AstOp,
        rhs: NodeId,
    ) -> Res<Constant> {
        let i = self.location(env, index.left.ok_or("Missing receiver")?)?;
        if !self.cells[i].writable {
            return Err("Indexed assignment needs a mutable receiver".into());
        }
        let receiver = Constant::Location(i);
        let key = self.expression(env, index.right.ok_or("Missing key")?)?;
        let object = self.read(&receiver)?;
        let owner = object.ty();
        let current = if op == InlineAssign {
            None
        } else if let Constant::ArrayView(slot, _) = &object {
            Some(self.array_get(*slot, &key)?)
        } else {
            Some(self.invoke(
                &owner,
                Some(receiver.clone()),
                Lookup::Operator("[]", None),
                vec![key.clone()],
                &[],
            )?)
        };
        let rhs = self.expression(env, rhs)?;
        let value = if let Some(current) = current {
            let ty = current.ty();
            let token = op.spelling().unwrap();
            if self.symbols.has_operator(&ty, token, 2) {
                let slot = self.allocate(current, ty.label(), true, false)?;
                let item = Constant::Location(slot);
                self.invoke(
                    &ty,
                    Some(item.clone()),
                    Lookup::Operator(token, None),
                    vec![rhs],
                    &[],
                )?;
                self.read(&item)?
            } else if self.symbols.has_operator(&ty, &token[..1], 2) {
                self.invoke(
                    &ty,
                    Some(current),
                    Lookup::Operator(&token[..1], None),
                    vec![rhs],
                    &[],
                )?
            } else {
                calc(op, Some(current), rhs)?
            }
        } else {
            rhs
        };
        if let Constant::ArrayView(slot, elem) = object {
            self.array_set(slot, &key, value, &elem)
        } else {
            self.invoke(
                &owner,
                Some(receiver),
                Lookup::Operator("[]=", None),
                vec![key, value],
                &[],
            )
        }
    }
}

/// Match the runtime's %.17g conversion, including exponent padding and
/// removal of trailing fractional zeroes. Rust's default shortest rendering
/// can differ for a value such as 0.1.
fn float_text(value: f64) -> String {
    let scientific = format!("{value:.16e}");
    let Some((mantissa, exponent)) = scientific.split_once('e') else {
        return scientific;
    };
    let exponent: i32 = exponent.parse().unwrap_or(0);
    let trim = |s: &str| s.trim_end_matches('0').trim_end_matches('.').to_owned();
    if !(-4..17).contains(&exponent) {
        format!("{}e{exponent:+03}", trim(mantissa))
    } else if exponent == 16 {
        format!("{value:.0}")
    } else {
        trim(&format!(
            "{value:.precision$}",
            precision = (16 - exponent) as usize
        ))
    }
}
