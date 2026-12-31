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
        if let Some(index) = self.0.strip_prefix("$method") {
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
                let d = p
                    .as_variable()
                    .and_then(|v| v.data_type.as_ref())
                    .ok_or("Missing parameter type")?;
                let mut t = self.ty(d, sub)?;
                if p.flags & FLAG_REFERENCE != 0 {
                    t = Ty::of("Ref", t);
                    self.owner(&t)?;
                }
                params.push(t);
            }
        }
        let result = self.ty(f.return_type.as_ref().ok_or("Missing return type")?, sub)?;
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
            match self.candidate(id, &call) {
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

    fn candidate(&self, id: NodeId, call: &Call<'_>) -> Res<Option<(usize, BoundCall)>> {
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
