use std::collections::{HashMap, HashSet};

use super::consts::{EmissionData, LmkEmitter, LmkTypeMeta};
use crate::resolver::LmkAstResolver;

impl LmkEmitter {
    pub fn new(main_namespace_node: Option<usize>, resolver: LmkAstResolver) -> Self {
        Self {
            indent_level: 0,
            current_file: String::new(),
            static_data_emission: EmissionData::default(),
            main_function_emission: EmissionData::default(),
            resolver,
            main_namespace_node,
            type_code_counter: 0,
            saved_types: HashMap::new(),
            emitted_nodes: HashSet::new(),
        }
    }

    pub fn next_type_code(&mut self) -> u64 {
        self.type_code_counter += 1;
        self.type_code_counter
    }

    pub fn intern_type(&mut self, key: &str, meta: LmkTypeMeta) {
        self.saved_types.entry(key.to_owned()).or_insert(meta);
    }

    pub fn get_interned(&self, key: &str) -> Option<&LmkTypeMeta> {
        self.saved_types.get(key)
    }

    pub fn is_interned(&self, key: &str) -> bool {
        self.saved_types.contains_key(key)
    }
}

pub fn new_emission_data() -> EmissionData {
    EmissionData::default()
}
