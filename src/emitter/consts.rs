use crate::ast::NodeId;
use crate::resolver::LmkAstResolver;

#[derive(Debug, Clone, Default)]
pub struct EmissionData {
    pub header_contents: String,
    pub body_contents: String,
    pub filename: String,
}

#[derive(Debug, Clone)]
pub struct LmkEmitter {
    pub indent_level: usize,
    pub current_file: String,
    pub static_data_emission: EmissionData,
    pub main_function_emission: EmissionData,
    pub resolver: LmkAstResolver,
    pub main_namespace_node: Option<NodeId>,
}
