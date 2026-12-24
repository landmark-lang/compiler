//! Integer evaluation at the declared Landmark width. Store signed values
//! sign-extended in the same 128-bit container used for unsigned values.
//! A range check follows arithmetic. Shifts intentionally discard high bits
//! exactly as the unsigned intermediate in the C emitter does.
use super::*;

fn layout(ty: &str) -> Option<(bool, u32)> {
    let width = match ty {
        "byte" => 8,
        "int16" | "uint16" => 16,
        "int32" | "uint32" => 32,
        "int" | "int64" | "uint" | "uint64" => 64,
        "int128" | "uint128" => 128,
        _ => return None,
    };
    Some((ty.starts_with("int"), width))
}

impl Constant {
    /// Check both the source sign and the destination range before conversion.
    pub fn at_width(&self, ty: &str) -> Res<Self> {
        let Some((signed, width)) = layout(ty) else {
            return Ok(self.clone());
        };
        let (bits, negative) = match self {
            Self::Int(v) => (*v as u128, *v < 0),
            Self::Integer(bits, source) => {
                (*bits, source.starts_with("int") && (*bits as i128) < 0)
            }
            _ => return Err(format!("Expected integer for {ty}")),
        };
        let limit = if signed {
            i128::MAX as u128 >> (128 - width)
        } else {
            u128::MAX >> (128 - width)
        };
        if negative && (!signed || (bits as i128) < -(limit as i128) - 1)
            || !negative && bits > limit
        {
            return Err(format!("Integer overflow outside {ty}"));
        }
        Ok(if ty == "int" {
            Self::Int(bits as i64)
        } else {
            Self::Integer(bits, ty.into())
        })
    }
    pub(super) fn index(&self) -> Res<usize> {
        let bits = match self {
            Self::Int(i) => *i as u128,
            Self::Integer(bits, _) => *bits,
            _ => return Err("Expected integer index".into()),
        };
        usize::try_from(bits).map_err(|_| "Compile-time array index out of bounds".into())
    }
}

/// A typed operand determines the calculation width. For binary arithmetic
/// Landmark converts the right operand to the left operand's type.
pub(super) fn calculate(op: AstOp, left: Option<Constant>, right: Constant) -> Res<Constant> {
    let ty = left.as_ref().unwrap_or(&right).name();
    let (signed, width) = layout(&ty).ok_or("Expected integer operand")?;
    let bits = |value: Constant| -> Res<u128> {
        match value.at_width(&ty)? {
            Constant::Int(i) => Ok(i as u128),
            Constant::Integer(v, _) => Ok(v),
            _ => Err("Expected integer".into()),
        }
    };
    let x = bits(left.unwrap_or(Constant::Int(0)))?;
    let y = bits(right)?;
    let typed = |value| Constant::Integer(value, ty.clone());
    if matches!(op, LeftShift | RightShift) {
        if y >= width as u128 {
            return Err("Invalid compile-time shift".into());
        }
        let shifted = if op == LeftShift {
            x << y
        } else if signed {
            ((x as i128) >> y) as u128
        } else {
            x >> y
        };
        let extend = 128 - width;
        let out = if signed {
            (((shifted << extend) as i128) >> extend) as u128
        } else {
            (shifted << extend) >> extend
        };
        return typed(out).at_width(&ty);
    }
    // Use Rust's checked primitives with the correct signedness. In
    // particular, unsigned 128-bit division must retain the top bit.
    macro_rules! arithmetic {
        ($a:expr,$b:expr) => {{
            let (a, b) = ($a, $b);
            match op {
                Lesser => return Ok(Constant::Bool(a < b)),
                Greater => return Ok(Constant::Bool(a > b)),
                LesserOrEqual => return Ok(Constant::Bool(a <= b)),
                GreaterOrEqual => return Ok(Constant::Bool(a >= b)),
                Equals => return Ok(Constant::Bool(a == b)),
                NotEquals => return Ok(Constant::Bool(a != b)),
                Addition | AssignAdd => a.checked_add(b),
                UnaryNegate | Subtract | AssignSubtract => a.checked_sub(b),
                Multiply | AssignMultiply => a.checked_mul(b),
                Divide | DivideFloor | AssignDivide => a.checked_div(b),
                Modulo | AssignRemainder => a.checked_rem(b),
                And => Some(a & b),
                Or => Some(a | b),
                Xor => Some(a ^ b),
                _ => None,
            }
            .map(|v| v as u128)
        }};
    }
    let out = if signed {
        let (a, b) = (x as i128, y as i128);
        let result = arithmetic!(a, b);
        if op == DivideFloor && result.is_some() && a % b != 0 && (a < 0) != (b < 0) {
            result.map(|q| (q as i128 - 1) as u128)
        } else {
            result
        }
    } else {
        arithmetic!(x, y)
    };
    typed(out.ok_or("Invalid constant arithmetic, division by zero or overflow")?).at_width(&ty)
}
