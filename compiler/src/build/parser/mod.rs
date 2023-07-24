use std::{path::PathBuf, io::Result, env};

use crate::util::console::lmk_print_error;

use self::consts::{LmkSymbol, LmkAst, LmkAstFlags, LmkAstScope, LmkAstOperands, LmkAstDirectives};
use super::{lexer::{Token, TokenType, self}, manifest::LmkManifest};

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

	/// The
	root: String,

	/// The Landmark manifest associated with the entire namespace importation.
	manifest: Option<LmkManifest>
}

impl LmkParser {
	pub fn new(tokens: Vec<Token>, file: PathBuf) -> Self {
		let parser: LmkParser = LmkParser { 
			tokens,
			index: 0,
			root: String::new(),
			manifest: None,
			file: String::from(file.canonicalize().unwrap().to_str().unwrap_or("??")),
			imports: Vec::<LmkSymbol>::new() 
		};

		// First order of business would be to build the import statements.

		return parser;
	}

	fn eat(&mut self, expected: TokenType, error_message: &str) -> Token {
		let tok = self.tokens[self.index].clone();

		if tok.token_type != expected {
			lmk_print_error(self.file.as_str(), format!("Unexpected token type {:?}. Expected {:?} which is {}", tok.token_type, expected, error_message).as_str(), tok.line, tok.column)
		}

		// Advance the context of the parser.
		self.index += 1;

		// Return the token we found.
		return tok;
	}

	fn peek_next(&mut self) -> Token {
		if self.index + 1 > self.tokens.len() {
			lmk_print_error(self.file.as_str(), "Unexpected end of file", self.tokens[self.index].line, self.tokens[self.index].column)
		}

		return self.tokens[self.index + 1].clone();
	}

	fn peek(&mut self) -> Token{
		if self.index > self.tokens.len() {
			lmk_print_error(self.file.as_str(), "Unexpected end of file", self.tokens[self.index].line, self.tokens[self.index].column)
		}

		return self.tokens[self.index].clone();
	}

	fn parse_inclusion_specific(&mut self, symbols: &mut Vec<LmkSymbol>) {
		// First, we resolve the import
	}

	fn parse_end_of_line(&mut self) {
		self.eat(TokenType::TokenSemicolon, "a statement termination");
	}

	fn include_from_std(&mut self, path: &str) -> Option<LmkAst> {
		// Get the standard library path
		let lmk_std = self.get_lmk_root().join("std");

		if !lmk_std.exists() || !lmk_std.is_dir() {
			lmk_print_error(lmk_std.to_str().unwrap_or("???"), "Could not find the standar library. This is a ciritical error.", 1, 1);
		}
		
		let mut ret: Box<LmkAst>;

		let (_, path) = path.split_at(6);
		let mut path = String::from(path);
		path.push_str(".lmk");

		let path = lmk_std.join(path);

		return None;
	}

	fn include_from_self(&mut self, path: &str) -> Option<LmkAst>{
		let src =  self.get_self_path();

		if !src.exists() || !src.is_dir() {
			lmk_print_error(src.to_str().unwrap_or("???"), "Could not find the sources directory.", 1, 1);
		}

		// Get the tail end of this string
		let (_, path) = path.split_at(7);
		let mut path = String::from(path);
		path.push_str(".lmk");

		// Now... we ride.
		let ns_file = src.join(&path);

		// If the path does not exist OR it is not a file...
		if !ns_file.exists() || !ns_file.is_file() {
			lmk_print_error(path.as_str(), "Bad import. The compiler could not fnid the specified file.", 0, 0);
		}

		let tokens = lexer::tokenize_stream(ns_file);
		
		// If there is an error...
		if tokens.is_err() {
			lmk_print_error(path.as_str(), "Unable to parse the specified namespace file.", 0, 0);
		}

		// Now you can unwrap the previous value.
		let tokens = tokens.unwrap();

		// Next, preserve the previous state of the entire parser.
		let old_root = self.root.clone();
		let old_tokens = self.tokens.clone();
		let old_file = self.file.clone();
		let old_imports = self.imports.clone();
		let old_manifest = self.manifest.clone().unwrap();
		let old_index = self.index.clone();

		// Afterwards, update the state.
		self.file 		= String::from(path.clone());
		self.tokens		= tokens;
		self.index		= 0; // This should start at 0 too.

		let ast = self.parse(self.imports.len().to_string().as_str(), &old_root.as_str(), old_manifest.clone());

		// If there is an error...
		if ast.is_err() {
			lmk_print_error(path.as_str(), "Unable to parse the specified namespace file.", 0, 0);
		}

		// Reset the state.
		self.file = old_file;
		self.tokens = old_tokens;
		self.root = old_root;
		self.imports = old_imports;
		self.manifest = Some(old_manifest);
		self.index = old_index;

		return None;
	}

	fn get_lmk_root(&mut self) -> PathBuf {
		let args: Vec<String> = env::args().collect();
		let path = args[0].clone();
		let mut path = PathBuf::from(path).canonicalize().unwrap_or(PathBuf::from("/"));
		let path_val = path.to_str().unwrap_or("/bin/lmc").to_string();
		let index = path_val.rfind("/bin/lmc").unwrap_or(0);
		
		// Split the strings so we know what's up.
		let (first, _) = path_val.split_at(index);

		// Clear the previous contents of the path.
		path.clear();

		// Push the first part.
		path = path.join(first);

		// Now we can return this.
		return path;
	}

	fn get_lib_path(&mut self) -> PathBuf {
		return self.get_lmk_root().join("lib");
	}

	fn get_self_path(&mut self) -> PathBuf {
		return PathBuf::from(self.root.clone());
	}

	fn parse_inclusion(&mut self, symbols: &mut Vec<LmkSymbol>) {
		// First, eat the include statement. We do not need it.
		self.eat(TokenType::TokenInclude, "????");

		// Next we expect to see a string.
		let path = self.eat(TokenType::TokenLiteralString, "a valid string that denotes a namespace URI");

		// Trim the white spaces.
		let path = path.value.trim();

		// If this is an importation from the standard library...
		if path.starts_with("std://") {
			// This is the 
			let ast = self.include_from_std(path);
		}

		else if path.starts_with("self://") {
			let ast = self.include_from_self(path);
		}

		else {
			// Time to check manifest files.
			let libs = self.get_lib_path();

			if !libs.exists() || !libs.is_dir() {
				lmk_print_error(libs.to_str().unwrap_or("???"), "Could not find the path of all third-party libraries in the landmark root", 1, 1);
			}
		}

		let next = self.peek();

		// If the next token happens to be an as....
		if next.token_type == TokenType::TokenAs {
			// First, eat that as
			self.eat(TokenType::TokenAs, "??");

			// Next eat the identifier.
			let ns_id = self.eat(TokenType::TokenIdentifier, "an identifier for the alias import");
		}

		// Now, just eat through this.
		self.parse_end_of_line();
	}

	pub fn parse(&mut self, id: &str, root: &str, manifest_file: LmkManifest) -> Result<LmkAst> {
		// First, we update the necessary stuff.
		self.root.push_str(root); // Append the project's root directory to this
		self.manifest = Some(manifest_file);

		// Second, we break this bad boy. Break him, real good.
		let size = self.tokens.len();
		let flags = LmkAstFlags::Locked.to_u32() | LmkAstFlags::Su.to_u32() | LmkAstFlags::Final.to_u32();
		let scope = LmkAstScope::Internal.to_u32();
		let op = LmkAstOperands::None.to_u32();
		let directive = LmkAstDirectives::None.to_u32();
		let mut children: Vec<Box<LmkAst>> = Vec::new();
		let mut symbols: Vec<LmkSymbol> = Vec::new();

		while self.index < size {
			let mut token = self.tokens[self.index].clone();

			if token.token_type == TokenType::TokenInclude {
				// We expect a string literal next.
				self.parse_inclusion(&mut symbols);
			}

			else if token.token_type == TokenType::TokenFrom {
				self.parse_inclusion_specific(&mut symbols);
			}

			else {
				println!("Unimplemented parser for {}", token.to_string());
				self.index += 1;
			}

			if self.index >= size {
				break;
			}

			token = self.tokens[self.index].clone(); 
		}

		Ok(LmkAst{
			ast_type: consts::AstType::Namespace.to_u32(),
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