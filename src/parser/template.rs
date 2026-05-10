use super::{ParseResult, Parser};
use crate::ast::{DataType, GenericTemplate, NodeId};

impl GenericTemplate {
    pub fn is_satisfied(&self) -> bool {
        self.unsatisfied_entries == 0
    }

    pub fn is_unsatisfied(&self) -> bool {
        self.unsatisfied_entries > 0
    }

    pub fn is_declaration(&self) -> bool {
        self.is_declaration
    }
}

impl Parser {
    /// Stable parity surface for `parseGenerics`.
    pub fn parse_generic_template(
        &mut self,
        _parent: NodeId,
        _context: NodeId,
    ) -> ParseResult<GenericTemplate> {
        Ok(GenericTemplate {
            list: Vec::new(),
            unsatisfied_entries: 0,
            is_declaration: false,
            value: String::new(),
        })
    }

    /// Stable parity surface for type argument parsing in stable parser.
    pub fn parse_type_argument_list(&mut self) -> ParseResult<Vec<DataType>> {
        Ok(Vec::new())
    }
}
