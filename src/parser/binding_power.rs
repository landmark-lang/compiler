use super::Parser;
use crate::model::token::TokenKind;

pub type BindingPower = u8;

pub const BP_DEFAULT: BindingPower = 0;
pub const BP_ASSIGNMENT: BindingPower = 10;
pub const BP_LOGICAL_OR: BindingPower = 20;
pub const BP_LOGICAL_AND: BindingPower = 30;
pub const BP_EQUALITY: BindingPower = 40;
pub const BP_COMPARISON: BindingPower = 50;
pub const BP_BITWISE_OR: BindingPower = 60;
pub const BP_BITWISE_XOR: BindingPower = 70;
pub const BP_BITWISE_AND: BindingPower = 80;
pub const BP_SHIFT: BindingPower = 90;
pub const BP_SUM: BindingPower = 100;
pub const BP_PRODUCT: BindingPower = 110;
pub const BP_PREFIX: BindingPower = 120;
pub const BP_KEYWORD_PREFIX: BindingPower = 121;
pub const BP_POSTFIX: BindingPower = 130;

impl Parser {
    pub fn binding_power_for(&self, kind: TokenKind) -> BindingPower {
        self.postfix_binding_power(kind)
            .or_else(|| self.infix_binding_power(kind).map(|(left_bp, _)| left_bp))
            .unwrap_or(BP_DEFAULT)
    }

    pub fn prefix_binding_power(&self, kind: TokenKind) -> Option<BindingPower> {
        if matches!(
            kind,
            TokenKind::TypeOf | TokenKind::Typename | TokenKind::SizeOf
        ) {
            return Some(BP_KEYWORD_PREFIX);
        }

        matches!(
            kind,
            TokenKind::Minus | TokenKind::Not | TokenKind::Reference | TokenKind::Await
        )
        .then_some(BP_PREFIX)
    }

    pub fn postfix_binding_power(&self, kind: TokenKind) -> Option<BindingPower> {
        matches!(kind, TokenKind::LParen | TokenKind::LBracket).then_some(BP_POSTFIX)
    }

    pub fn infix_binding_power(&self, kind: TokenKind) -> Option<(BindingPower, BindingPower)> {
        match kind {
            TokenKind::AssignEqual
            | TokenKind::AssignPlus
            | TokenKind::AssignMinus
            | TokenKind::AssignDivide
            | TokenKind::AssignMultiply
            | TokenKind::AssignModulus
            | TokenKind::AssignLabel => Some((BP_ASSIGNMENT, BP_ASSIGNMENT)),
            TokenKind::LogicalOr => Some((BP_LOGICAL_OR, BP_LOGICAL_OR + 1)),
            TokenKind::LogicalAnd => Some((BP_LOGICAL_AND, BP_LOGICAL_AND + 1)),
            TokenKind::LogicalEquals | TokenKind::LogicalNot => {
                Some((BP_EQUALITY, BP_EQUALITY + 1))
            }
            TokenKind::Lesser
            | TokenKind::LesserOrEqual
            | TokenKind::Greater
            | TokenKind::GreaterOrEqual
            | TokenKind::InstanceOf
            | TokenKind::As => Some((BP_COMPARISON, BP_COMPARISON + 1)),
            TokenKind::BitwiseOr => Some((BP_BITWISE_OR, BP_BITWISE_OR + 1)),
            TokenKind::BitwiseXor => Some((BP_BITWISE_XOR, BP_BITWISE_XOR + 1)),
            TokenKind::BitwiseAnd => Some((BP_BITWISE_AND, BP_BITWISE_AND + 1)),
            TokenKind::BitwiseLShift | TokenKind::BitwiseRShift => Some((BP_SHIFT, BP_SHIFT + 1)),
            TokenKind::Plus | TokenKind::Minus => Some((BP_SUM, BP_SUM + 1)),
            TokenKind::Multiply
            | TokenKind::Divide
            | TokenKind::DivideFloor
            | TokenKind::Modulus => Some((BP_PRODUCT, BP_PRODUCT + 1)),
            TokenKind::DotClass | TokenKind::StaticReference => Some((BP_POSTFIX, BP_POSTFIX + 1)),
            _ => None,
        }
    }
}
