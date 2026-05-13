use crate::ast::{
    LmkBase, LmkBaseImplementation, LmkBlock, LmkClass, LmkConditional, LmkEnum, LmkFunction,
    LmkNamespace, NodeId,
};

impl LmkBase {
    pub fn get_children(&self) -> &LmkBlock {
        &self.children
    }
}

impl LmkBaseImplementation {
    pub fn get_children(&self) -> &LmkBlock {
        &self.children
    }
}

impl LmkClass {
    pub fn get_children(&self) -> &LmkBlock {
        &self.children
    }

    pub fn add_implemented_base(&mut self, dependency: NodeId) {
        self.dependencies.push(dependency);
    }

    pub fn has_dependency(&self, dependency: NodeId) -> bool {
        self.dependencies.contains(&dependency)
    }
}

impl LmkConditional {
    pub fn get_children(&self) -> &LmkBlock {
        &self.children
    }
}

impl LmkEnum {
    pub fn get_children(&self) -> &LmkBlock {
        &self.children
    }
}

impl LmkFunction {
    pub fn get_children(&self) -> &LmkBlock {
        &self.children
    }
}

impl LmkNamespace {
    pub fn get_children(&self) -> &LmkBlock {
        &self.children
    }
}

impl LmkBlock {
    pub fn get_children(&self) -> &LmkBlock {
        self
    }
}
