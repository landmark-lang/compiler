//! Bind calls without interpreting argument expressions or rendering C. Both
//! consumers pass the types of already evaluated arguments. Candidate failure
//! is local, so trying another overload cannot repeat a side effect.
use super::*;
use crate::{optimizer::Constant, resolver::access::Access};

/// The result of checking a concrete callable, independent of the native ABI.
#[derive(Clone, Debug)]
pub struct Signature {
    pub params: Vec<Ty>,
    pub result: Ty,
    pub receiver: bool,
    pub mutable: bool,
}

/// Only a selected declaration may be executed or specialized. The bindings
/// remain available for nested types in the body and for reflection.
#[derive(Debug)]
pub struct BoundCall {
    pub id: NodeId,
    pub sub: Sub,
    pub sig: Signature,
}

/// A named call can be qualified by an import. Operators instead select a
/// subset of declarations by identity. An 'as' lookup supplies its result.
#[derive(Clone, Copy)]
pub enum Lookup<'a> {
    Named(&'a str, Option<NodeId>),
    Operator(&'a str, Option<&'a Ty>),
}

/// Integer constants participate in range checks even in a native call.
/// The generated code tests the same bounds for dynamic conversions.
pub struct Argument<'a> {
    pub ty: Ty,
    pub known: Option<&'a Constant>,
}

/// A call site has a lexical caller, a possible static owner and an optional
/// receiver. Some(false) represents a value that cannot be mutated.
#[derive(Clone, Copy)]
pub struct Call<'a> {
    pub access: &'a Access,
    pub owner: &'a Ty,
    pub receiver: Option<bool>,
    /// A receiver may be immutable without having a compiler-known value.
    pub known_receiver: bool,
    pub lookup: Lookup<'a>,
    pub args: &'a [Argument<'a>],
    pub explicit: &'a [Ty],
}

impl Ty {
    /// A partial type may guide a nested callback but cannot enter code generation.
    pub fn concrete(&self) -> bool {
        !self.0.is_empty() && self.1.iter().all(Ty::concrete)
    }

    /// A missing slot imposes no constraint. Concrete siblings still have
    /// to match exactly because callback adapters cannot coerce their ABI.
    pub fn accepts_shape(&self, actual: &Ty) -> bool {
        self.0.is_empty()
            || (self.0 == actual.0
                && self.1.len() == actual.1.len()
                && self
                    .1
                    .iter()
                    .zip(&actual.1)
                    .all(|(a, b)| a.accepts_shape(b)))
    }

    /// Preserve only structural information shared by all candidates.
    fn intersect(&mut self, other: &Ty) {
        if self.0 != other.0 || self.1.len() != other.1.len() {
            *self = Self::default();
        } else {
            for (a, b) in self.1.iter_mut().zip(&other.1) {
                a.intersect(b);
            }
        }
    }

    /// Implicit conversion is deliberately narrower than an explicit cast.
    /// User conversions participate in operator lookup, never in this test.
    pub fn converts_to(&self, target: &Ty, explicit: bool) -> bool {
        self == target
            || self.is("Never")
            || (self.integer() && target.integer())
            || ((self.integer() || self.float()) && target.float())
            || (self.is("Ref") && target.is("any"))
            || (explicit
                && target.is("string")
                && (self.integer() || self.float() || self.is("boolean")))
    }

    /// Infer only variables introduced by this method. Owner variables were
    /// substituted before inference, including any aliases in the parameters.
    fn infer(&self, actual: &Ty, names: &[&str], out: &mut Sub) -> Res<()> {
        if actual.0.is_empty() || actual.is("Never") {
            return Ok(());
        }
        if let Some(index) = self.0.strip_prefix("$method") {
            if !actual.concrete() {
                return Ok(());
            }
            let key = names[index.parse::<usize>().expect("method variable")];
            let bound = out.entry(key.into()).or_insert_with(|| actual.clone());
            if bound != actual {
                return Err(format!(
                    "Conflicting types for {key}: {} and {}",
                    bound.label(),
                    actual.label()
                ));
            }
        } else if self.0 == actual.0 && self.1.len() == actual.1.len() {
            for (pattern, t) in self.1.iter().zip(&actual.1) {
                pattern.infer(t, names, out)?;
            }
        }
        Ok(())
    }
}

impl Semantics<'_> {
    /// Resolve parameter shapes once for both consumers. A reference argument
    /// passes a Ref[T] in the source type system, including its constraints.
    pub fn signature(&self, id: NodeId, sub: &Sub) -> Res<Signature> {
        let f = self.node(id).as_function().ok_or("Expected callable")?;
        let mut params = vec![];
        let mut receiver = false;
        let mut mutable = false;
        for &pid in &f.params {
            let p = self.node(pid);
            if p.id == "this" {
                if !params.is_empty() || receiver || !sub.contains_key("Self") {
                    return Err("Invalid receiver".into());
                }
                receiver = true;
                mutable = p.flags & FLAG_MUTABLE != 0;
                if mutable && p.flags & FLAG_COMPTIME != 0 {
                    return Err("A comptime receiver cannot be mutable".into());
                }
            } else {
                let mut t = match p.as_variable().and_then(|v| v.data_type.as_ref()) {
                    Some(d) => self.ty(d, sub)?,
                    None => sub.get(&format!("$param{pid}")).cloned().ok_or_else(||
                        format!("Cannot infer type of callback parameter '{}'. Add an annotation or supply a callback signature", p.id))?,
                };
                if p.flags & FLAG_REFERENCE != 0 {
                    t = Ty::of("Ref", t);
                    self.owner(&t)?;
                }
                params.push(t);
            }
        }
        let result = match sub.get(&format!("$return{id}")) {
            Some(t) => t.clone(),
            None => self.ty(f.return_type.as_ref().ok_or("Missing return type")?, sub)?,
        };
        Ok(Signature {
            params,
            result,
            receiver,
            mutable,
        })
    }

    /// Prefer exact arguments, then a concrete method, then a local module.
    /// Otherwise equivalent overloads can offer a staged receiver and a
    /// runtime fallback. Never evaluate a receiver to make a candidate fit.
    /// Keep a diagnostic from failed candidates without rejecting a different
    /// applicable overload. Equal scores always produce an ambiguity error.
    pub fn select(&self, call: Call<'_>) -> Res<BoundCall> {
        self.select_expected(call, None)
    }

    /// A result context fills unbound variables only. Conversion and overload
    /// ranking continue to use the actual argument types.
    pub fn select_expected(&self, call: Call<'_>, expected: Option<&Ty>) -> Res<BoundCall> {
        let (name, module, ids) = match call.lookup {
            Lookup::Named(name, None) if call.owner.0.is_empty() => (
                name,
                None,
                self.symbols.free_functions(self.a, call.access.ns, name),
            ),
            Lookup::Named(name, ns) => (name, ns, self.symbols.candidates(&call.owner.0, name)),
            Lookup::Operator(token, _) => {
                let key = (call.owner.0.clone(), token.into(), call.args.len() + 1);
                (
                    token,
                    None,
                    self.symbols
                        .operators
                        .get(&key)
                        .cloned()
                        .unwrap_or_default(),
                )
            }
        };
        let mut matches = vec![];
        let mut reason = None;
        for id in ids {
            let n = self.node(id);
            if !self.symbols.applicable(id, call.owner) || module.is_some() && n.context != module {
                continue;
            }
            let f = n.as_function().unwrap();
            let receiver = f.params.first().is_some_and(|&p| self.node(p).id == "this");
            if receiver != call.receiver.is_some()
                || f.params.len() != call.args.len() + usize::from(receiver)
            {
                continue;
            }
            if !call.explicit.is_empty() && call.explicit.len() != parameters(n).len() {
                continue;
            }
            let staged = receiver && self.node(f.params[0]).flags & FLAG_COMPTIME != 0;
            if staged && !call.known_receiver {
                reason.get_or_insert_with(|| "this must be known at compile time".into());
                continue;
            }
            match self.candidate(id, &call, expected) {
                Ok(Some((cost, bound))) => matches.push((
                    (
                        cost,
                        f.generic_template.is_some(),
                        n.context != Some(call.access.ns),
                        !staged,
                    ),
                    bound,
                )),
                Ok(None) => (),
                Err(msg) => reason = Some(msg),
            }
        }
        matches.sort_by_key(|v| v.0);
        let mut iter = matches.into_iter();
        let Some((score, bound)) = iter.next() else {
            if let Some(reason) = reason {
                let kind = if matches!(call.lookup, Lookup::Operator(..)) {
                    "operator"
                } else {
                    "function"
                };
                return Err(format!("No compatible {kind} {name}: {reason}"));
            }
            let args = call
                .args
                .iter()
                .map(|a| a.ty.label())
                .collect::<Vec<_>>()
                .join(", ");
            let owner = call.owner.label();
            return Err(match call.lookup {
                Lookup::Named(..) => format!("No compatible function {owner}::{name}({args})"),
                Lookup::Operator(_, Some(t)) => {
                    format!("No conversion from {owner} to {}", t.label())
                }
                Lookup::Operator(..) => {
                    format!("No compatible operator {name} on {owner} for ({args})")
                }
            });
        };
        if iter.next().is_some_and(|other| other.0 == score) {
            return Err(format!(
                "Ambiguous {} {name}",
                if matches!(call.lookup, Lookup::Operator(..)) {
                    "operator"
                } else {
                    "function"
                }
            ));
        }
        Ok(bound)
    }

    /// Collect structural constraints without requiring all generic slots to
    /// be filled. An empty actual type represents an unevaluated argument.
    fn infer_arguments<'a>(
        &'a self,
        id: NodeId,
        call: &Call<'_>,
        sub: &Sub,
        expected: Option<&Ty>,
    ) -> Res<(Vec<&'a str>, Sub)> {
        let n = self.node(id);
        let params = parameters(n);
        let names = params
            .iter()
            .map(|p| self.node(p.type_data.unwrap()).id.as_str())
            .collect::<Vec<_>>();
        let mut patterns = sub.clone();
        for (i, &name) in names.iter().enumerate() {
            patterns.insert(name.into(), Ty::simple(&format!("$method{i}")));
        }
        let mut inferred = Sub::new();
        let f = n.as_function().unwrap();
        for (&p, arg) in f
            .params
            .iter()
            .skip(usize::from(call.receiver.is_some()))
            .zip(call.args)
        {
            let param = self.node(p);
            let t = param
                .as_variable()
                .and_then(|v| v.data_type.as_ref())
                .ok_or("Missing parameter type")?;
            let mut ty = self.pattern(t, &patterns)?;
            if param.flags & FLAG_REFERENCE != 0 {
                ty = Ty::of("Ref", ty);
            }
            ty.infer(&arg.ty, &names, &mut inferred)?;
        }
        if let Lookup::Operator("as", Some(t)) = call.lookup {
            self.pattern(f.return_type.as_ref().unwrap(), &patterns)?
                .infer(t, &names, &mut inferred)?;
        }
        if let (Some(result), Some(target)) = (&f.return_type, expected) {
            if names.len() != inferred.len() {
                let mut contextual = Sub::new();
                self.pattern(result, &patterns)?
                    .infer(target, &names, &mut contextual)?;
                for (key, value) in contextual {
                    inferred.entry(key).or_insert(value);
                }
            }
        }
        Ok((names, inferred))
    }

    /// Resolve the parameter types shared by viable overloads. Never specialize
    /// or evaluate a candidate here. Unknown nested slots stay empty until
    /// another argument (often a callback result) supplies their type.
    pub fn argument_hints(&self, call: Call<'_>, expected: Option<&Ty>) -> Vec<Ty> {
        let Lookup::Named(name, module) = call.lookup else {
            return vec![];
        };
        let ids = if call.owner.0.is_empty() && module.is_none() {
            self.symbols.free_functions(self.a, call.access.ns, name)
        } else {
            self.symbols.candidates(&call.owner.0, name)
        };
        let mut hints: Option<Vec<Ty>> = None;
        let mut best_cost = usize::MAX;
        for id in ids {
            let n = self.node(id);
            let f = n.as_function().unwrap();
            let skip = usize::from(call.receiver.is_some());
            if !self.symbols.applicable(id, call.owner)
                || module.is_some() && n.context != module
                || f.params.len() != call.args.len() + skip
                || f.params.first().is_some_and(|&p| self.node(p).id == "this")
                    != call.receiver.is_some()
                || (skip == 1
                    && !call.known_receiver
                    && self.node(f.params[0]).flags & FLAG_COMPTIME != 0)
                || (skip == 1
                    && call.receiver == Some(false)
                    && self.node(f.params[0]).flags & FLAG_MUTABLE != 0)
                || call.access.check(self.symbols, n, &call.owner.0).is_err()
                || (!call.explicit.is_empty() && parameters(n).len() != call.explicit.len())
            {
                continue;
            }
            let Ok(mut sub) = (if call.owner.0.is_empty() {
                Ok(Sub::new())
            } else {
                self.owner(call.owner)
            }) else {
                continue;
            };
            if !parameters(n).is_empty() {
                if call.explicit.is_empty() {
                    let Ok((names, mut inferred)) = self.infer_arguments(id, &call, &sub, expected)
                    else {
                        continue;
                    };
                    for name in names {
                        sub.insert(name.into(), inferred.remove(name).unwrap_or_default());
                    }
                } else if self
                    .bind_all(&mut sub, parameters(n), call.explicit, name, true)
                    .is_err()
                {
                    continue;
                }
            }
            let Ok(types) = f
                .params
                .iter()
                .skip(skip)
                .map(|&pid| {
                    let p = self.node(pid);
                    let mut ty = self.pattern(
                        p.as_variable()
                            .unwrap()
                            .data_type
                            .as_ref()
                            .ok_or("Missing parameter type")?,
                        &sub,
                    )?;
                    if p.flags & FLAG_REFERENCE != 0 {
                        ty = Ty::of("Ref", ty);
                    }
                    Ok(ty)
                })
                .collect::<Res<Vec<_>>>()
            else {
                continue;
            };
            if call.args.iter().zip(&types).any(|(a, t)| {
                if a.ty.is("fn") && t.is("fn") {
                    return a.ty.1.len() != t.1.len()
                        || a.ty
                            .1
                            .iter()
                            .zip(&t.1)
                            .any(|(l, r)| l.concrete() && r.concrete() && l != r);
                }
                a.ty.concrete() && t.concrete() && !a.ty.converts_to(t, false)
            }) {
                continue;
            }
            // Apply the same conversion preference as final selection to
            // already known arguments. Ties retain only shared evidence.
            let cost = call
                .args
                .iter()
                .zip(&types)
                .filter(|(a, t)| a.ty.concrete() && t.concrete() && &a.ty != *t)
                .count();
            if cost > best_cost {
                continue;
            }
            if cost < best_cost {
                hints = None;
                best_cost = cost;
            }
            if let Some(prior) = &mut hints {
                for (a, b) in prior.iter_mut().zip(types) {
                    a.intersect(&b);
                }
            } else {
                hints = Some(types);
            }
        }
        hints.unwrap_or_default()
    }

    /// Specialize a named generic function from the expected callback
    /// signature. Keep the same constraint checks as for a direct invocation.
    pub fn named_callback(&self, id: NodeId, access: &Access, expected: &Ty) -> Res<Sub> {
        let n = self.node(id);
        let (result, inputs) = expected.1.split_last().ok_or("Expected callback type")?;
        let args = inputs
            .iter()
            .map(|t| Argument {
                ty: t.clone(),
                known: None,
            })
            .collect::<Vec<_>>();
        let mut sub = Sub::new();
        let (names, mut bindings) = self.infer_arguments(
            id,
            &Call {
                access,
                owner: &Ty::default(),
                receiver: None,
                known_receiver: false,
                lookup: Lookup::Named(&n.id, None),
                args: &args,
                explicit: &[],
            },
            &sub,
            Some(result),
        )?;
        let types = names
            .into_iter()
            .map(|key| {
                bindings
                    .remove(key)
                    .ok_or_else(|| format!("Cannot infer {key}"))
            })
            .collect::<Res<Vec<_>>>()?;
        self.bind_all(&mut sub, parameters(n), &types, &n.id, true)?;
        Ok(sub)
    }

    /// Preserve explicit parts of a mixed signature while inferring the
    /// remaining slots. Empty slots never become concrete substitutions.
    pub fn callback_shape(&self, id: NodeId, sub: &Sub) -> Res<Ty> {
        let f = self.node(id).as_function().ok_or("Expected callback")?;
        let mut shape = Vec::with_capacity(f.params.len() + 1);
        for &pid in &f.params {
            let p = self.node(pid);
            let mut t = p
                .as_variable()
                .unwrap()
                .data_type
                .as_ref()
                .map(|d| self.ty(d, sub))
                .transpose()?
                .unwrap_or_default();
            if p.flags & FLAG_REFERENCE != 0 {
                t = Ty::of("Ref", t);
            }
            shape.push(t);
        }
        let result = f
            .return_type
            .as_ref()
            .filter(|d| d.type_data.is_some() || d.typename != "fn")
            .map(|d| self.ty(d, sub))
            .transpose()?
            .unwrap_or_default();
        shape.push(result);
        Ok(Ty("fn".into(), shape))
    }

    /// Keep inferred literal slots local to this specialization. A generic
    /// caller can instantiate the same AST with different callback types.
    pub fn callback_sub(&self, id: NodeId, parent: &Sub, expected: Option<&Ty>) -> Res<Sub> {
        let mut sub = parent.clone();
        let f = self.node(id).as_function().unwrap();
        if let Some(t) = expected.filter(|t| t.is("fn")) {
            if t.1.len() != f.params.len() + 1 {
                return Err(format!(
                    "No compatible callback. Expected {} callback parameters, got {}",
                    t.1.len().saturating_sub(1),
                    f.params.len()
                ));
            }
            for (&pid, ty) in f.params.iter().zip(&t.1) {
                if ty.concrete() && self.node(pid).as_variable().unwrap().data_type.is_none() {
                    sub.insert(format!("$param{pid}"), ty.clone());
                }
            }
            if let Some(result) = t.1.last().filter(|r| r.concrete()) {
                if f.return_type
                    .as_ref()
                    .is_some_and(|d| d.type_data.is_none() && d.typename == "fn")
                {
                    sub.insert(format!("$return{id}"), result.clone());
                }
            }
        }
        Ok(sub)
    }

    fn candidate(
        &self,
        id: NodeId,
        call: &Call<'_>,
        expected: Option<&Ty>,
    ) -> Res<Option<(usize, BoundCall)>> {
        let n = self.node(id);
        let mut sub = if call.owner.0.is_empty() {
            Sub::new()
        } else {
            self.owner(call.owner)?
        };
        let params = parameters(n);
        if !params.is_empty() {
            let mut args = call.explicit.to_vec();
            if args.is_empty() {
                let (names, mut inferred) = self.infer_arguments(id, call, &sub, expected)?;
                for name in names {
                    args.push(
                        inferred
                            .remove(name)
                            .ok_or_else(|| format!("Cannot infer {name} for {}", n.id))?,
                    );
                }
            }
            self.bind_all(&mut sub, params, &args, &n.id, true)?;
        }
        let sig = self.signature(id, &sub)?;
        if let Lookup::Operator(_, Some(target)) = call.lookup {
            if sig.result != *target {
                return Ok(None);
            }
        }
        let mut cost = 0;
        for (arg, target) in call.args.iter().zip(&sig.params) {
            if !arg.ty.converts_to(target, false) {
                return Ok(None);
            }
            if arg.ty.integer() && target.integer() {
                if let Some(known) = arg.known {
                    known.at_width(&target.0)?;
                }
            }
            cost += usize::from(arg.ty != *target);
        }
        call.access.check(self.symbols, n, &call.owner.0)?;
        if sig.mutable && call.receiver != Some(true) {
            return Err(format!("{} needs a mutable receiver", n.id));
        }
        Ok(Some((cost, BoundCall { id, sub, sig })))
    }
}
