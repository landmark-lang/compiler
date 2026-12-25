//! Contexts in the interpreter are evaluation-local indices. The host never
//! runs libuv or exposes allocator addresses. Keep explicit incoming and
//! outgoing edges so a cycle of closed contexts can retire as a unit.
//! Interpreter cells remain tombstones until evaluation finishes.
use super::*;
use std::collections::BTreeSet;

#[derive(Default)]
struct Arena {
    closed: bool,
    retired: bool,
    pins: usize,
    boxes: Vec<usize>,
    owners: BTreeSet<usize>,
    targets: BTreeSet<usize>,
}

#[derive(Clone, Copy)]
pub(super) struct Frame {
    pub local: usize,
    pub destination: usize,
    pub receiver: Option<usize>,
    caller: usize,
}

pub(super) struct Regions {
    arenas: Vec<Arena>,
    pub frame: Frame,
    pub arrays: Vec<usize>,
    pub callbacks: Vec<usize>,
}

impl Default for Regions {
    fn default() -> Self {
        Self {
            arenas: vec![Arena::default(), Arena::default()],
            frame: Frame {
                local: 1,
                destination: 1,
                receiver: None,
                caller: 0,
            },
            arrays: vec![],
            callbacks: vec![],
        }
    }
}

impl Regions {
    pub fn create(&mut self) -> usize {
        let id = self.arenas.len();
        self.arenas.push(Arena::default());
        id
    }

    pub fn enter(&mut self, args: &[Constant], receiver: Option<usize>) -> Frame {
        let local = self.create();
        let destination = args
            .iter()
            .find_map(|arg| match arg {
                Constant::Context(id) => Some(*id),
                _ => None,
            })
            .unwrap_or(local);
        let caller = self.frame.destination;
        std::mem::replace(
            &mut self.frame,
            Frame {
                local,
                destination,
                receiver,
                caller,
            },
        )
    }

    fn link(&mut self, owner: usize, target: usize) {
        if target != 0 && owner != target && self.arenas[owner].targets.insert(target) {
            self.arenas[target].owners.insert(owner);
        }
    }

    pub fn pin(&mut self, id: usize) {
        self.arenas[id].pins += 1;
    }
    pub fn unpin(&mut self, id: usize) {
        self.arenas[id].pins -= 1;
    }

    // Only follow recorded owners of the candidate arena. A live lexical
    // owner or pin anywhere upstream keeps the entire group alive.
    fn releasable(&self, id: usize) -> bool {
        let mut pending = vec![id];
        let mut seen = BTreeSet::new();
        while let Some(i) = pending.pop() {
            let arena = &self.arenas[i];
            if arena.retired || !seen.insert(i) {
                continue;
            }
            if !arena.closed || arena.pins != 0 {
                return false;
            }
            pending.extend(&arena.owners);
        }
        true
    }
}

impl Eval<'_> {
    pub(super) fn keep_value(&mut self, owner: usize, v: &Constant) {
        self.retain_in(owner, v, false);
    }

    fn retain_in(&mut self, owner: usize, v: &Constant, returning: bool) {
        let target = match v {
            Constant::Context(i) => *i,
            Constant::Pointer(Some(i), _) | Constant::Address(Some(i)) | Constant::Location(i) => {
                self.cells[*i].arena
            }
            Constant::ArrayView(i, _) => self.regions.arrays[*i],
            Constant::Callable(i, _) => self.regions.callbacks[*i],
            Constant::Record { fields, .. } => {
                for item in fields.values() {
                    self.retain_in(owner, item, returning);
                }
                return;
            }
            Constant::Tuple(items)
            | Constant::Array(items, _)
            | Constant::Variant { fields: items, .. } => {
                for item in items {
                    self.retain_in(owner, item, returning);
                }
                return;
            }
            _ => return,
        };
        // Arena IDs are monotonic. An open context predating this call is
        // already owned by an ancestor, just like lm_return_context in C.
        if returning && target < self.regions.frame.local && !self.regions.arenas[target].closed {
            return;
        }
        self.regions.link(owner, target);
    }

    pub(super) fn keep_return(&mut self, v: &Constant) {
        self.retain_in(self.regions.frame.caller, v, true);
    }

    pub(super) fn boxed(&mut self, arena: usize, value: Constant, ty: String) -> Res<usize> {
        self.keep_value(arena, &value);
        let slot = self.allocate(value, ty, true, true)?;
        self.cells[slot].arena = arena;
        self.regions.arenas[arena].boxes.push(slot);
        Ok(slot)
    }

    pub(super) fn leave_frame(&mut self, previous: Frame, flow: Res<Flow>) -> Res<Flow> {
        let local = self.regions.frame.local;
        self.regions.frame = previous;
        if flow.is_ok() || self.raised.is_some() {
            self.close_arena(local)?;
        }
        flow
    }

    pub(super) fn close_arena(&mut self, id: usize) -> Res<()> {
        self.regions.arenas[id].closed = true;
        self.release_arena(id)
    }

    pub(super) fn release_arena(&mut self, id: usize) -> Res<()> {
        let mut pending = vec![id];
        while let Some(i) = pending.pop() {
            if self.regions.arenas[i].retired || !self.regions.releasable(i) {
                continue;
            }
            let arena = &mut self.regions.arenas[i];
            arena.retired = true;
            pending.extend(&arena.targets);
            for slot in std::mem::take(&mut arena.boxes).into_iter().rev() {
                // Explicit deletion and move have already taken their cell.
                if let Some(value) = self.cells[slot].value.take() {
                    self.dispose(value)?;
                }
            }
        }
        Ok(())
    }
}
