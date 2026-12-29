//! Arrays and functions have identity inside one evaluation. Copying a
//! descriptor preserves that identity. At a staging boundary arrays are
//! serialized recursively and interpreter-local addresses are rejected.
use super::*;

pub(super) struct Callback {
    pub id: NodeId,
    pub env: Env,
    pub sub: Sub,
    pub access: Access,
}

impl Eval<'_> {
    /// Store the contents once. Copying an Array[T] then copies one index,
    /// just as generated C copies a pointer, length and element width.
    pub(super) fn array(&mut self, items: Vec<Constant>, elem: Ty) -> Res<Constant> {
        self.array_in(self.regions.frame.destination, items, elem)
    }
    pub(super) fn array_in(
        &mut self,
        arena: usize,
        items: Vec<Constant>,
        elem: Ty,
    ) -> Res<Constant> {
        self.semantics().require_copyable(&elem, "Array")?;
        self.charge_storage(items.len().max(1))?;
        for v in &items {
            self.keep_value(arena, v);
        }
        self.regions.arrays.push(arena);
        let index = self.arrays.len();
        self.arrays.push(items);
        Ok(Constant::ArrayView(index, elem))
    }

    pub(super) fn array_get(&self, slot: usize, key: &Constant) -> Res<Constant> {
        self.arrays[slot]
            .get(key.index()?)
            .cloned()
            .ok_or_else(|| "Compile-time array index out of bounds".into())
    }

    pub(super) fn array_set(
        &mut self,
        slot: usize,
        key: &Constant,
        value: Constant,
        elem: &Ty,
    ) -> Res<Constant> {
        self.keep_value(self.regions.arrays[slot], &value);
        let target = self.arrays[slot]
            .get_mut(key.index()?)
            .ok_or("Compile-time array index out of bounds")?;
        *target = value.convert_to(&elem.label())?;
        Ok(Constant::Unit)
    }

    /// Import a previously materialized constant into this evaluation.
    pub(super) fn thaw(&mut self, c: &mut Constant) -> Res<()> {
        match c {
            Constant::Array(items, elem) => {
                for v in items.iter_mut() {
                    self.thaw(v)?;
                }
                *c = self.array(std::mem::take(items), elem.clone())?;
            }
            Constant::Tuple(v) | Constant::Variant { fields: v, .. } => {
                v.iter_mut().try_for_each(|v| self.thaw(v))?
            }
            Constant::Record { fields, .. } => {
                fields.values_mut().try_for_each(|v| self.thaw(v))?
            }
            _ => (),
        }
        Ok(())
    }

    /// Keep aliases live until the whole expression has completed. Bounded
    /// materialization catches cycles in records containing arrays of Self.
    pub(super) fn freeze(&self, c: &mut Constant, depth: usize, left: &mut usize) -> Res<()> {
        if depth > 96 {
            return Err("Cyclic or deeply nested compile-time value".into());
        }
        *left = left
            .checked_sub(1)
            .ok_or("comptime storage quota exceeded")?;
        if let Constant::ArrayView(index, ty) = c {
            let values = &self.arrays[*index];
            if values.len() > *left {
                return Err("comptime storage quota exceeded".into());
            }
            *c = Constant::Array(values.clone(), ty.clone());
        }
        match c {
            Constant::Array(v, _) | Constant::Tuple(v) | Constant::Variant { fields: v, .. } => {
                for item in v {
                    self.freeze(item, depth + 1, left)?;
                }
            }
            Constant::Record { fields, .. } => {
                for item in fields.values_mut() {
                    self.freeze(item, depth + 1, left)?;
                }
            }
            Constant::Callable(..) => {
                return Err("Compile-time closure cannot escape into runtime storage".into())
            }
            _ => (),
        }
        Ok(())
    }

    /// A closure snapshots captured bindings at creation. Mutable captures
    /// use private cells shared by calls through copies of the same callback.
    pub(super) fn callback(&mut self, env: &Env, id: NodeId, anonymous: bool) -> Res<Constant> {
        let node = self.node(id);
        let sub = if anonymous {
            self.sub.clone()
        } else {
            Sub::new()
        };
        let access = if anonymous {
            self.access.clone()
        } else {
            self.access.check(self.symbols, node, "")?;
            Access::new(node.context.unwrap_or(NULL_NODE), "")
        };
        if node.flags & (FLAG_EXTERNAL | FLAG_UNSAFE) != 0
            || attr(node, "native").is_some()
            || attr(node, "intrinsic").is_some()
        {
            return Err("Runtime-only call in comptime".into());
        }
        let sig = self.semantics().signature(id, &sub)?;
        let mut args = sig.params;
        args.push(sig.result);
        let mut captured = Env::new();
        if anonymous {
            let names = self.semantics().capture_names(id);
            for (name, (v, writable, t)) in env {
                if !names.contains(name.as_str()) {
                    continue;
                }
                let mut value = self.read(v)?;
                self.keep_value(self.regions.frame.destination, &value);
                if *writable {
                    value = Constant::Location(self.snapshot(value, true)?);
                }
                captured.insert(name.clone(), (value, *writable, t.clone()));
            }
        }
        let arena = self.regions.frame.destination;
        self.regions.callbacks.push(arena);
        for (v, _, _) in captured.values() {
            self.keep_value(arena, v);
        }
        let index = self.callbacks.len();
        self.callbacks.push(Callback {
            id,
            env: captured,
            sub,
            access,
        });
        Ok(Constant::Callable(index, Ty("fn".into(), args)))
    }

    pub(super) fn apply_callback(
        &mut self,
        callback: Constant,
        args: Vec<Constant>,
    ) -> Res<Constant> {
        self.branch()?;
        if self.depth >= 64 {
            return Err("comptime recursion limit exceeded".into());
        }
        let Constant::Callable(index, ty) = callback else {
            return Err("Expected an assigned callback".into());
        };
        let (result, params) = ty.1.split_last().ok_or("Missing callable result")?;
        if params.len() != args.len() {
            return Err("Incorrect callback argument count".into());
        }
        let previous = self.regions.enter(&args, None);
        let frame = &self.callbacks[index];
        let n = self.node(frame.id);
        let f = n.as_function().unwrap();
        let mut env = frame.env.clone();
        for ((&pid, ty), value) in f.params.iter().zip(params).zip(args) {
            let p = self.node(pid);
            env.insert(
                p.id.clone(),
                (
                    value.convert_to(&ty.label())?,
                    p.flags & FLAG_MUTABLE != 0,
                    ty.label(),
                ),
            );
        }
        let access = std::mem::replace(&mut self.access, frame.access.clone());
        let sub = std::mem::replace(&mut self.sub, frame.sub.clone());
        self.depth += 1;
        let result_type = std::mem::replace(&mut self.return_type, result.clone());
        let flow = self.block(&mut env, &f.children);
        let flow = self.leave_frame(previous, flow);
        self.return_type = result_type;
        if flow.is_err() {
            self.trace_failure(n, result);
        }
        self.depth -= 1;
        self.access = access;
        self.sub = sub;
        match flow.map_err(|msg| {
            format!(
                "{msg}\n  in comptime callback at {}:{}:{}",
                n.source, n.line, n.column
            )
        })? {
            Flow::Return(value) => value.convert_to(&result.label()),
            Flow::Next if result.is("void") => Ok(Constant::Unit),
            _ => Err("Missing compile-time return".into()),
        }
    }
}
