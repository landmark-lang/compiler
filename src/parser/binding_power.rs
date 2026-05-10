use super::Parser;
use crate::ast::NodeId;

#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord)]
pub enum BindingPower {
    Default = 0,
    Assignment = 10,
    Logical = 20,
    Equality = 30,
    Comparison = 40,
    Sum = 50,
    Product = 60,
    Prefix = 70,
    Call = 80,
}

pub type NudHandler = fn(&mut Parser, NodeId, NodeId) -> super::ParseResult<NodeId>;
pub type LedHandler =
    fn(&mut Parser, NodeId, NodeId, NodeId, BindingPower) -> super::ParseResult<NodeId>;
pub type StatementHandler = fn(&mut Parser, NodeId, NodeId) -> super::ParseResult<NodeId>;
