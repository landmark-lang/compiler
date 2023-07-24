use std::{path::PathBuf, io::Result};

use crate::util::console::lmk_print_error;

use self::consts::{LmkSymbol, LmkAst, LmkAstFlags, LmkAstScope, LmkAstOperands, LmkAstDirectives};
use super::lexer::{Token, TokenType};

pub mod consts;

pub struct LmkParser {
	/// The list of tokens inside of this 
	pub tokens: Vec<Token>,

	/// This is the current index of this parser.
	pub index: usize,

	/// The namespaces that this 
	pub imports: Vec<LmkSymbol>,

	/// The absolute path to the file that is running 
	pub file: String,
}

impl LmkParser {
	pub fn new(tokens: Vec<Token>, file: PathBuf) -> Self {
		let parser: LmkParser = LmkParser { 
			tokens,
			index: 0,
			file: String::from(file.to_str().unwrap_or("??")),
			imports: Vec::<LmkSymbol>::new() 
		};

		// First order of business would be to build the import statements.

		return parser;
	}

	fn eat(&mut self, expected: TokenType, error_message: String) -> Token {
		let tok = self.tokens[self.index].clone();

		if tok.token_type != expected {
			lmk_print_error(self.file.as_str(), format!("Unexpected token type {:?}. Expected {:?} which is {}", tok.token_type, expected, error_message).as_str(), tok.line, tok.column)
		}

		// Advance the context of the parser.
		self.index += 1;

		// Return the token we found.
		return tok;
	}

	fn peek(&mut self) -> Token {
		if self.index + 1 > self.tokens.len() {
			lmk_print_error(self.file.as_str(), "Unexpected end of file", self.tokens[self.index].line, self.tokens[self.index].column)
		}

		return self.tokens[self.index + 1].clone();
	}

	pub fn parse(&mut self, id: &str) -> Result<LmkAst> {
		let size = self.tokens.len();
		let flags = LmkAstFlags::Locked.to_u32() | LmkAstFlags::Su.to_u32() | LmkAstFlags::Final.to_u32();
		let scope = LmkAstScope::Internal.to_u32();
		let op = LmkAstOperands::None.to_u32();
		let directive = LmkAstDirectives::None.to_u32();
		let mut children: Vec<LmkAst> = Vec::new();
		let mut symbols: Vec<LmkSymbol> = Vec::new();

		while self.index < size {
			let mut token = self.tokens[self.index].clone();

			if token.token_type == TokenType::TokenInclude {
				// Now, we should be seeing something else next.
			}

			else {
				println!("{}", token.to_string());
				self.index += 1;
			}

			if self.index >= size {
				break;
			}

			token = self.tokens[self.index].clone(); 
		}

		Ok(LmkAst{
			ast_type: consts::AstType::Namespace,
			id: Box::new(String::from(id)),
			flags, 
			scope,
			op,
			directive,
			parent: None,
			children,
			value: None,
			lhs: None,
			rhs: None,
			context: None,
			symbols
		})
	}
}