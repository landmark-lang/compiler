use super::consts::{EmissionData, LmkEmitter};
use crate::resolver::LmkAstResolver;

impl LmkEmitter {
    pub fn new(main_namespace_node: Option<usize>, resolver: LmkAstResolver) -> Self {
        Self {
            indent_level: 0,
            current_file: String::new(),
            static_data_emission: new_emission_data(),
            main_function_emission: new_emission_data(),
            resolver,
            main_namespace_node,
        }
    }
}

pub fn new_emission_data() -> EmissionData {
    EmissionData::default()
}
