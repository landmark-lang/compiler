use super::Parser;
use crate::ast::NodeId;
use crate::model::token::TokenKind;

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

impl Parser {
    pub fn binding_power_for(&self, kind: TokenKind) -> BindingPower {
        match kind {
            TokenKind::AssignEqual
            | TokenKind::AssignPlus
            | TokenKind::AssignMinus
            | TokenKind::AssignDivide
            | TokenKind::AssignMultiply
            | TokenKind::AssignModulus
            | TokenKind::AssignLabel => BindingPower::Assignment,
            TokenKind::LogicalOr => BindingPower::Logical,
            TokenKind::LogicalAnd => BindingPower::Equality,
            TokenKind::LogicalEquals | TokenKind::LogicalNot => BindingPower::Comparison,
            TokenKind::Lesser
            | TokenKind::LesserOrEqual
            | TokenKind::Greater
            | TokenKind::GreaterOrEqual
            | TokenKind::InstanceOf => BindingPower::Comparison,
            TokenKind::Plus | TokenKind::Minus => BindingPower::Sum,
            TokenKind::Multiply
            | TokenKind::Divide
            | TokenKind::DivideFloor
            | TokenKind::Modulus
            | TokenKind::BitwiseAnd
            | TokenKind::BitwiseOr
            | TokenKind::BitwiseLShift
            | TokenKind::BitwiseRShift
            | TokenKind::BitwiseXor => BindingPower::Product,
            TokenKind::As => BindingPower::Call,
            TokenKind::DotClass => BindingPower::Call,
            TokenKind::LBracket => BindingPower::Call,
            _ => BindingPower::Default,
        }
    }
}
