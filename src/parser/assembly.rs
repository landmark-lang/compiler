//! GNU basic and extended assembly. Only the template, constraints and
//! clobbers are literals. Operand expressions use the normal Landmark parser.
use super::{ParseResult, Parser};
use crate::{
    ast::{Assembly, AssemblyOperand, AstArena, AstKind, AstValue, NodeId},
    model::token::TokenKind as K,
};
use std::collections::HashSet;

impl Parser {
    /// C assembly strings cannot represent an embedded zero to the assembler.
    fn asm_string(&mut self, expected: &str) -> ParseResult<String> {
        let token = self.eat(K::LiteralString, expected)?;
        if token.value.contains('\0') {
            return Err(self.error("ASM", "Assembly strings cannot contain NUL"));
        }
        Ok(token.value)
    }

    /// Consume up to three colon-delimited lists. The lexer combines adjacent
    /// colons into a static-reference token, including in `asm("" ::: "memory")`.
    pub(super) fn parse_assembly(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let start = self.eat(K::Identifier, "asm")?;
        let id = arena.init_ast(
            AstKind::Assembly,
            self.file.clone(),
            Some(context),
            Some(parent),
            start.span.line,
            start.span.column,
        );
        if self.next().kind == K::Identifier && self.next().value == "volatile" {
            self.cursor += 1;
        }
        self.eat(K::LParen, "'(' before assembly template")?;
        let mut asm = Assembly {
            template: self.asm_string("an assembly template string literal")?,
            ..Default::default()
        };
        let mut section = 0;
        let mut names = HashSet::new();
        while self.next().kind != K::RParen {
            section += match self.next().kind {
                K::Colon => 1,
                K::StaticReference => 2,
                _ => return Err(self.error("ASM", "Expected ':' or ')' in assembly")),
            };
            if section > 3 {
                return Err(self.error("ASM", "Assembly accepts only outputs, inputs and clobbers"));
            }
            self.cursor += 1;
            if matches!(self.next().kind, K::Colon | K::StaticReference | K::RParen) {
                continue;
            }
            loop {
                if section == 3 {
                    let clobber = self.asm_string("a clobber string")?;
                    if clobber.is_empty() {
                        return Err(self.error("ASM", "Empty assembly clobber"));
                    }
                    asm.clobbers.push(clobber);
                } else {
                    let name = if self.next().kind == K::LBracket {
                        self.cursor += 1;
                        let name = self.eat(K::Identifier, "an assembly operand name")?.value;
                        if !name.is_ascii() || !names.insert(name.clone()) {
                            return Err(self.error(
                                "ASM",
                                "Assembly operand names must be unique ASCII identifiers",
                            ));
                        }
                        self.eat(K::RBracket, "']' after assembly operand name")?;
                        Some(name)
                    } else {
                        None
                    };
                    let constraint = self.asm_string("an assembly constraint string")?;
                    if section == 1 && (!constraint.starts_with(['=', '+']) || constraint.len() < 2)
                    {
                        return Err(self.error(
                            "ASM",
                            "Assembly output constraints must start with '=' or '+'",
                        ));
                    }
                    if section == 2 && (constraint.is_empty() || constraint.contains(['=', '+'])) {
                        return Err(self.error("ASM", "Invalid assembly input constraint"));
                    }
                    self.eat(K::LParen, "'(' before assembly operand")?;
                    let expression = self.parse_expression(arena, id, context)?;
                    self.eat(K::RParen, "')' after assembly operand")?;
                    let operand = AssemblyOperand {
                        name,
                        constraint,
                        expression,
                    };
                    if section == 1 {
                        asm.outputs.push(operand);
                    } else {
                        asm.inputs.push(operand);
                    }
                }
                if self.next().kind != K::Comma {
                    break;
                }
                self.cursor += 1;
            }
        }
        asm.extended = section > 0;
        self.cursor += 1;
        self.parse_end_of_statement()?;
        arena.get_mut(id).unwrap().value = AstValue::Assembly(Box::new(asm));
        Ok(id)
    }
}
