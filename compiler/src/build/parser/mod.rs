use std::{path::PathBuf, io::Result, env, fs::File};

use crate::{util::console::{lmk_print_error, lmk_print_warning}, build::manifest::{self}};

use self::consts::{LmkAst, LmkAstFlags, LmkAstScope, LmkAstOperands, LmkAstDirectives, LmkSymbolType, AstType};
use super::{lexer::{Token, TokenType, self}, manifest::LmkManifest};

pub mod consts;

pub struct LmkParser {
	/// The list of tokens inside of this 
	pub tokens: Vec<Token>,

	/// This is the current index of this parser.
	pub index: usize,

	/// The namespaces that this 
	pub imports: Vec<Box<LmkAst>>,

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
			imports: Vec::<Box<LmkAst>>::new()
		};

		// First order of business would be to build the import statements.

		return parser;
	}

	/// This is a function used to get the modifiers on a given object present inside a namespace. You see, this is used to
	/// add specifity to the access level of any given obejct.
	fn get_modifiers_in_namespace(&mut self) -> (u32, u32) {
		let mut token = self.peek();

		let mut scope = 0u32;
		let mut flags = 0u32;
		let mut found_ns_scope = false;
		let mut found_location_scope = false;
		let mut found_auth_scope = false;
		let mut found_dynamic = false;

		while Self::is_modifier_for_symbol(&token) {
			// If the next token is still a modifier...
			token = self.eat(token.token_type, "??"); // Just eat it.

			match token.token_type {
				TokenType::TokenScopeNamespace => {
					if token.value == "__declared" {
						if found_ns_scope {
							lmk_print_error(&self.file, "Duplicate namespace level access specifier on a single symbol. One symbol can only have one namespace-level access specifier at a time.", token.line, token.column)
						}
	
						scope |= LmkAstScope::Declared.to_u32();
						found_ns_scope = true;
					}

					else if token.value == "internal" {
						if found_ns_scope {
							lmk_print_error(&self.file, "Duplicate namespace level access specifier on a single symbol. One symbol can only have one namespace-level access specifier at a time.", token.line, token.column)
						}
	
						scope |= LmkAstScope::Internal.to_u32();
						found_ns_scope = true;
					}
				},

				TokenType::TokenSu => {
					if found_auth_scope {
						lmk_print_error(&self.file, "Duplicate authorization access specifier on a single symbol. One symbol can only have one authorization access specifier at a time.", token.line, token.column)
					}

					flags |= LmkAstFlags::Su.to_u32();
					found_auth_scope = true;
				},

				TokenType::TokenExternal => {
					if found_location_scope {
						lmk_print_error(&self.file, "Duplicate location access specifier on a single symbol. One symbol can only have one location access specifier at a time.", token.line, token.column)
					}

					flags |= LmkAstFlags::External.to_u32();
					found_location_scope = true;
				},

				TokenType::TokenNative => {
					if found_location_scope {
						lmk_print_error(&self.file, "Duplicate location access specifier on a single symbol. One symbol can only have one location access specifier at a time.", token.line, token.column)
					}

					flags |= LmkAstFlags::Native.to_u32();
					found_location_scope = true;
				},

				TokenType::TokenDynamic => {
					if found_dynamic {
						lmk_print_error(&self.file, "As nice as it sounds to have 'dynamic dynamic' objects or 'dynamic dynamic dynamic' objects, you really can only add one dynamic at a time.", token.line, token.column)
					}

					flags |= LmkAstFlags::Dynamic.to_u32();
					found_dynamic = true;
				},

				_  => {}
			}
			
			// First, peek for the next token.
			token = self.peek();
		}

		// If you never found a namespace scope...
		if !found_ns_scope {
			// Then the default scope is private.
			scope |= LmkAstScope::Private.to_u32();
		}

		return (scope, flags);
	}

	fn get_modifiers_in_class(&mut self) -> (u32, u32) {
		let mut token = self.peek();

		let mut scope = 0u32;
		let mut flags = 0u32;
		let mut found_ns_scope = false;
		let mut found_class_scope = false;
		let mut found_location_scope = false;
		let mut found_auth_scope = false;
		let mut found_dynamic = false;

		while Self::is_modifier_for_symbol(&token) {
			// If the next token is still a modifier...
			token = self.eat(token.token_type, "??"); // Just eat it.

			match token.token_type {
				TokenType::TokenScopeNamespace => {
					if token.value == "__declared" {
						if found_ns_scope {
							lmk_print_error(&self.file, "Duplicate namespace level access specifier on a single symbol. One symbol can only have one namespace-level access specifier at a time.", token.line, token.column)
						}
	
						scope |= LmkAstScope::Declared.to_u32();
						found_ns_scope = true;
					}

					else if token.value == "internal" {
						if found_ns_scope {
							lmk_print_error(&self.file, "Duplicate namespace level access specifier on a single symbol. One symbol can only have one namespace-level access specifier at a time.", token.line, token.column)
						}
	
						scope |= LmkAstScope::Internal.to_u32();
						found_ns_scope = true;
					}
				},

				TokenType::TokenSu => {
					if found_auth_scope {
						lmk_print_error(&self.file, "Duplicate authorization access specifier on a single symbol. One symbol can only have one authorization access specifier at a time.", token.line, token.column)
					}

					flags |= LmkAstFlags::Su.to_u32();
					found_auth_scope = true;
				},

				TokenType::TokenExternal => {
					if found_location_scope {
						lmk_print_error(&self.file, "Duplicate location access specifier on a single symbol. One symbol can only have one location access specifier at a time.", token.line, token.column)
					}

					flags |= LmkAstFlags::External.to_u32();
					found_location_scope = true;
				},

				TokenType::TokenNative => {
					if found_location_scope {
						lmk_print_error(&self.file, "Duplicate location access specifier on a single symbol. One symbol can only have one location access specifier at a time.", token.line, token.column)
					}

					flags |= LmkAstFlags::Native.to_u32();
					found_location_scope = true;
				},

				TokenType::TokenDynamic => {
					if found_dynamic {
						lmk_print_error(&self.file, "As nice as it sounds to have 'dynamic dynamic' objects or 'dynamic dynamic dynamic' objects, you really can only add one dynamic at a time.", token.line, token.column)
					}

					flags |= LmkAstFlags::Dynamic.to_u32();
					found_dynamic = true;
				},

				TokenType::TokenScopeClass => {
					if token.value == "exclusive" {
						if found_class_scope {
							lmk_print_error(&self.file, "Duplicate class level access specifier on a single symbol. One symbol can only have one class-level access specifier at a time.", token.line, token.column)
						}
	
						scope |= LmkAstScope::Exclusive.to_u32();
						found_class_scope = true;
					}
	
					else if token.value == "public" {
						if found_class_scope {
							lmk_print_error(&self.file, "Duplicate class level access specifier on a single symbol. One symbol can only have one class-level access specifier at a time.", token.line, token.column)
						}
	
						scope |= LmkAstScope::Public.to_u32();
						found_class_scope = true;
					}
	
					else if token.value == "classified" {
						if found_class_scope {
							lmk_print_error(&self.file, "Duplicate class level access specifier on a single symbol. One symbol can only have one class-level access specifier at a time.", token.line, token.column)
						}
	
						scope |= LmkAstScope::Classified.to_u32();
					}
				},
	
				_ => {}
			}

			// First, peek for the next token.
			token = self.peek();
		}

		// If you never found a class level scope...
		if !found_class_scope {
			// Then the default scope is exclusive.
			scope |= LmkAstScope::Exclusive.to_u32();
		}

		return (scope, flags);
	}

	fn get_matching_operator(token_type: &TokenType) -> LmkAstOperands {
		match token_type {
			TokenType::TokenIncrement => {
				LmkAstOperands::Increment
			},

			TokenType::TokenDecrement => {
				LmkAstOperands::Decrement
			},

			TokenType::TokenPlus => {
				LmkAstOperands::Addition
			},
			
			TokenType::TokenMinus => {
				LmkAstOperands::Substract
			},

			TokenType::TokenDivide => {
				LmkAstOperands::Divide
			},
			
			TokenType::TokenDivideFloor => {
				LmkAstOperands::DivideFloor
			},

			TokenType::TokenMultiply => {
				LmkAstOperands::Multiply
			},
			
			TokenType::TokenPow => {
				LmkAstOperands::RaiseToPower
			},

			TokenType::TokenModulus => {
				LmkAstOperands::Modulo
			},

			_ => {
				LmkAstOperands::None
			}
		}
	} 

	fn is_modifier_for_symbol(token: &Token) -> bool {
		token.token_type == TokenType::TokenScopeClass || token.token_type == TokenType::TokenScopeNamespace 
			|| token.token_type == TokenType::TokenSu || token.token_type == TokenType::TokenExternal 
			|| token.token_type == TokenType::TokenNative || token.token_type == TokenType::TokenDynamic
	}

	fn is_arithmetic_operator(token: &Token) -> bool {
		token.token_type == TokenType::TokenIncrement || token.token_type == TokenType::TokenDecrement ||
		token.token_type == TokenType::TokenPlus || token.token_type == TokenType::TokenMinus ||
		token.token_type == TokenType::TokenDivide || token.token_type == TokenType::TokenDivideFloor ||
		token.token_type == TokenType::TokenMultiply || token.token_type == TokenType::TokenPow ||
		token.token_type == TokenType::TokenModulus
	}

	/*fn parse_inner_expression(&mut self, lhs: Option<Box<LmkAst>>, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {

	}*/

	fn parse_expression(&mut self, lhs: Option<Box<LmkAst>>, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		let token = self.peek();
		let already_grouped = if token.token_type == TokenType::TokenLparen { self.eat(TokenType::TokenLparen, "??"); true } else { false };

		// The next token
		let mut token = self.peek();
		let mut lhs = lhs;

		// If this is a lready a grouped expression....
		if already_grouped {
			// Let's reorganize the left hand side.
		 	lhs = self.parse_statement(context, parent);
			token = self.peek(); // Now we are looking at the correct top.

			// Eat the closing parenthesis in and of itself.
			self.eat(TokenType::TokenRparen, "a closing parenthesis ')'");

			// Now, we want to parse the right hand side so we advance to what is probably another operation.
			token = self.peek();
		}

		// If this token is an arithmetic operator and this is NOT a grouped expression OR this is a grouped expressino
		// but... we are at the ending...
		if !Self::is_arithmetic_operator(&token) {	
			// If this is not an arithmetic operator... return the left hand side. Simple.
			return lhs;
		}

		// First, we parse the operator.
		let token = self.eat(token.token_type, "From OP assignment");

		// Eat the operator first then.
		let op = Self::get_matching_operator(&token.token_type).to_u32();

		// Parse the right hand side as well...
		let rhs = self.parse_statement(context, parent);

		// If the right hand side is not a valid AST...
		if rhs.is_none() {
			lmk_print_error(&self.file, &format!("Unknown error and the token type was {:?}", token.token_type), token.line, token.column)
		}

		println!("LHS: {}\nRHS: {}", lhs.clone().unwrap().to_string(), rhs.clone().unwrap().to_string());

		// If we found no other way, just return the LHS.
		Some(Box::new(LmkAst {
			symbol_type: LmkSymbolType::Expression.to_u32(),
			data_type: String::from("Expression"),
			id: Box::from(format!("expr on line #{}", token.line)),
			mutable: false,
			ast_type: AstType::Expression.to_u32(),
			flags: LmkAstFlags::Locked.to_u32() | LmkAstFlags::Su.to_u32() | LmkAstFlags::Final.to_u32(),
			scope: LmkAstScope::Internal.to_u32(),
			op,
			directive: LmkAstDirectives::None.to_u32(),
			parent: if parent.is_none() { None } else { Some( parent.unwrap().clone()) },
			children: None,
			value: None,
			lhs,
			rhs,
			context: if context.is_none() { None } else { Some( context.unwrap().clone()) },
			raw: None,
			dependencies: None,
		}))
	}

	fn parse_statement(&mut self, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		let mut token = self.peek();

		if token.token_type == TokenType::TokenSemicolon {
			lmk_print_warning(&self.file, "Found an empty statement", "A stray semicolon", token.line, token.column);

			// Discard the semicolon now.
			self.eat(TokenType::TokenSemicolon, "??");
		}

		// First, we parse unary addition or subtration
		else if token.token_type == TokenType::TokenMinus {
			// Just eat it. Whatever it was. We do not care.
			self.eat(TokenType::TokenMinus, "??");

			// We expect to find a number next.
			let next = self.peek();

			// If the next token is not an integer or floating point number.
			if next.token_type != TokenType::TokenLiteralInt && next.token_type != TokenType::TokenLiteralFloat {
				lmk_print_error(&self.file, &format!("Unexpected token after a unary negation. Expected an integer or floating point literal but found a '{:?}'", next.token_type), next.line, next.column)
			}

			// This works too
			let mut next = self.eat(next.token_type, "??");
			let number_type = next.token_type.clone();

			// If this was negative...
			{
				let old = next.clone().value;
				next.value.clear();
				next.value.push_str("-");
				next.value.push_str(&old);
			}

			let mut id = String::from(context.unwrap().clone().data_type);
			id.push_str(if number_type == TokenType::TokenLiteralFloat { "::<anonymous>::<std::types::float::float>::raw" } else { "::<anonymous>::<std::types::integer::int>::raw"});

			// After swapping out the tokens
			let lhs = Some(Box::new(LmkAst {
				symbol_type: LmkSymbolType::Literal.to_u32(),
				data_type: String::from(if number_type == TokenType::TokenLiteralFloat { "std::types::float::float" } else { "std::types::integer::int"}),
				id: Box::from(id),
				mutable: false,
				ast_type: if number_type == TokenType::TokenLiteralFloat { AstType::Float.to_u32() } else { AstType::Integer.to_u32() },
				flags: LmkAstFlags::Locked.to_u32() | LmkAstFlags::Su.to_u32() | LmkAstFlags::Final.to_u32(),
				scope: LmkAstScope::Internal.to_u32(),
				op: LmkAstOperands::None.to_u32(),
				directive: LmkAstDirectives::None.to_u32(),
				parent: if parent.is_none() { None } else { Some( parent.unwrap().clone()) },
				children: None,
				value: None,
				lhs: None,
				rhs: None,
				context: None,
				raw: Some(next.value),
				dependencies: None,
			}));

			// Okay, we check if this is an expression and then return what we parsed.
			return self.parse_expression(lhs, context, parent);
		}

		else if token.token_type == TokenType::TokenLiteralInt {
			// Just eat it.
			token = self.eat(token.token_type, "??");

			// Create the identifier for this literal.
			let mut id = String::from(context.unwrap().clone().data_type);
			id.push_str( "::<anonymous>::<std::types::integer::int>::raw");

			// After swapping out the tokens
			let lhs = Some(Box::new(LmkAst {
				symbol_type: LmkSymbolType::Literal.to_u32(),
				data_type: String::from("std::types::integer::int"),
				id: Box::from(id),
				mutable: false,
				ast_type: AstType::Integer.to_u32() ,
				flags: LmkAstFlags::Locked.to_u32() | LmkAstFlags::Su.to_u32() | LmkAstFlags::Final.to_u32(),
				scope: LmkAstScope::Internal.to_u32(),
				op: LmkAstOperands::None.to_u32(),
				directive: LmkAstDirectives::None.to_u32(),
				parent: if parent.is_none() { None } else { Some( parent.unwrap().clone()) },
				children: None,
				value: None,
				lhs: None,
				rhs: None,
				context: None,
				raw: Some(token.value),
				dependencies: None,
			}));

			// Okay, we check if this is an expression and then return what we parsed.
			return self.parse_expression(lhs, context, parent);
		}

		else if token.token_type == TokenType::TokenLiteralFloat {
			// Just eat it.
			token = self.eat(token.token_type, "??");

			// Create the identifier for this literal.
			let mut id = String::from(context.unwrap().clone().data_type);
			id.push_str( "::<anonymous>::<std::types::float::float>::raw");

			// After swapping out the tokens
			let lhs = Some(Box::new(LmkAst {
				symbol_type: LmkSymbolType::Literal.to_u32(),
				data_type: String::from("std::types::float::float"),
				id: Box::from(id),
				mutable: false,
				ast_type: AstType::Float.to_u32() ,
				flags: LmkAstFlags::Locked.to_u32() | LmkAstFlags::Su.to_u32() | LmkAstFlags::Final.to_u32(),
				scope: LmkAstScope::Internal.to_u32(),
				op: LmkAstOperands::None.to_u32(),
				directive: LmkAstDirectives::None.to_u32(),
				parent: if parent.is_none() { None } else { Some( parent.unwrap().clone()) },
				children: None,
				value: None,
				lhs: None,
				rhs: None,
				context: None,
				raw: Some(token.value),
				dependencies: None,
			}));

			// Okay, we check if this is an expression and then return what we parsed.
			return self.parse_expression(lhs, context, parent);
		}

		else if token.token_type == TokenType::TokenLiteralString {
			// First, eat the string itself.
			self.eat(TokenType::TokenLiteralString, "??");

			// Next it is time to push the value forward as an Ast.
			let mut id = String::from(context.unwrap().clone().data_type);
			id.push_str("::<anonymous>::<std::types::string::string>::raw");

			// After swapping out the tokens
			return Some(Box::new(LmkAst {
				symbol_type: LmkSymbolType::Literal.to_u32(),
				data_type: String::from("std::types::string::string"),
				id: Box::from(id),
				mutable: false,
				ast_type: AstType::String.to_u32(),
				flags: LmkAstFlags::Locked.to_u32() | LmkAstFlags::Su.to_u32() | LmkAstFlags::Final.to_u32(),
				scope: LmkAstScope::Internal.to_u32(),
				op: LmkAstOperands::None.to_u32(),
				directive: LmkAstDirectives::None.to_u32(),
				parent: if parent.is_none() { None } else { Some( parent.unwrap().clone()) },
				children: None,
				value: None,
				lhs: None,
				rhs: None,
				context: None,
				raw: Some(token.value),
				dependencies: None,
			}));
		}

		else if token.token_type == TokenType::TokenLiteralNull {
			// Just eat it.
			token = self.eat(token.token_type, "??");

			// Create the identifier for this literal.
			let mut id = String::from(context.unwrap().clone().data_type);
			id.push_str( "::<anonymous>::<std::types::option::nullable_i::<T>>::None");

			// After swapping out the tokens
			return Some(Box::new(LmkAst {
				symbol_type: LmkSymbolType::Literal.to_u32(),
				data_type: String::from("std::types::option::nullable_i::<T>::None"),
				id: Box::from(id),
				mutable: false,
				ast_type: AstType::Null.to_u32() ,
				flags: LmkAstFlags::Locked.to_u32() | LmkAstFlags::Su.to_u32() | LmkAstFlags::Final.to_u32(),
				scope: LmkAstScope::Internal.to_u32(),
				op: LmkAstOperands::None.to_u32(),
				directive: LmkAstDirectives::None.to_u32(),
				parent: if parent.is_none() { None } else { Some( parent.unwrap().clone()) },
				children: None,
				value: None,
				lhs: None,
				rhs: None,
				context: None,
				raw: Some(token.value),
				dependencies: None,
			}));
		}

		else if token.token_type == TokenType::TokenLiteralBoolean {
			// Just eat it.
			token = self.eat(token.token_type, "??");

			// Create the identifier for this literal.
			let mut id = String::from(context.unwrap().clone().data_type);
			id.push_str( "::<anonymous>::<std::types::bool::boolean>::raw");

			// After swapping out the tokens
			return Some(Box::new(LmkAst {
				symbol_type: LmkSymbolType::Literal.to_u32(),
				data_type: String::from("std::types::bool::boolean::raw"),
				id: Box::from(id),
				mutable: false,
				ast_type: AstType::Boolean.to_u32() ,
				flags: LmkAstFlags::Locked.to_u32() | LmkAstFlags::Su.to_u32() | LmkAstFlags::Final.to_u32(),
				scope: LmkAstScope::Internal.to_u32(),
				op: LmkAstOperands::None.to_u32(),
				directive: LmkAstDirectives::None.to_u32(),
				parent: if parent.is_none() { None } else { Some( parent.unwrap().clone()) },
				children: None,
				value: None,
				lhs: None,
				rhs: None,
				context: None,
				raw: Some(token.value),
				dependencies: None,
			}));
		}

		else if token.token_type == TokenType::TokenIdentifier {
			// Just eat it.
			token = self.eat(token.token_type, "??");

			// Create the identifier for this literal.
			let mut id = String::from(context.unwrap().clone().data_type);
			id.push_str("::");
			id.push_str( &token.value);

			// After swapping out the tokens
			let lhs = Some(Box::new(LmkAst {
				symbol_type: LmkSymbolType::Literal.to_u32(),

				// TODO: You see, it would be more acceptable if we infer the data type of the object using 
				data_type: String::from("<Identifier>"),
				id: Box::from(id),
				mutable: false,
				ast_type: AstType::Boolean.to_u32() ,
				flags: LmkAstFlags::Locked.to_u32() | LmkAstFlags::Su.to_u32() | LmkAstFlags::Final.to_u32(),
				scope: LmkAstScope::Internal.to_u32(),
				op: LmkAstOperands::None.to_u32(),
				directive: LmkAstDirectives::None.to_u32(),
				parent: if parent.is_none() { None } else { Some( parent.unwrap().clone()) },
				children: None,
				value: None,
				lhs: None,
				rhs: None,
				context: None,
				raw: Some(token.value),
				dependencies: None,
			}));

			// Look for the next token.
			token = self.peek();

			// If the next token is an arithmetic operator....
			if Self::is_arithmetic_operator(&token) {
				return self.parse_expression(lhs, context, parent);
			}

			// Just return the identifier back anyways.
			return lhs;
		}

		else if token.token_type == TokenType::TokenLparen {
			return self.parse_parenthesis_lead(parent, context);
		}

		else if Self::is_modifier_for_symbol(&token) {
			let (scope, flags) = self.get_modifiers_in_namespace();

			// First, we parse the ast that this is modifying.
			let ast = self.parse_statement(context, parent);

			// Now for what is on top of the check list is what we would inspect.
			token = self.peek();

			// Then we update the scope and flags of the AST.
			if ast.is_none() {
				return None;
				lmk_print_error(&self.file, "Unable to parse the file correctly. Encountered an error.", token.line, token.column);
			}

			// Unwrap the abstract syntax tree.
			let mut ast = ast.unwrap();

			// Update the flags and scope of the abstract syntax tree.
			ast.flags = flags;
			ast.scope = scope; 

			// Return this ast as a result
			return Some(ast);
		}

		else if token.token_type == TokenType::TokenLet {
			println!("Remember to implement the LET expression!!!");
			self.index += 1;
		}

		else if token.token_type == TokenType::TokenReference {
			println!("Remember to implement the Reference expression!!!");
			self.index += 1;
		}

		else {
			println!("Unimplemented parser for {}", token.to_string());
			self.index += 1;
		}
		None
	}

	fn add_import(&mut self, name: String, symbol: Box<LmkAst>) -> bool {
		let size = self.imports.len();
		let mut i = 0;

		while i < size  {
			let single = self.imports[i].clone();
			if *single.id == name {
				return false;
			}
			i += 1;
		}

		// Then import this symbol
		self.imports.push(symbol);
		return true;
	}

	fn get_import(&mut self, name: &str) -> Option<Box<LmkAst>> {
		let size = self.imports.len();
		let mut i = 0;

		while i < size  {
			let single = self.imports[i].clone();

			// If the path or name of this symbol is something that already exists in scope...
			if single.data_type == name || *single.id == name {
				return Some(single); // Then we have it here.
			}
			i += 1;
		}

		None
	}

	fn join_imports(&mut self, other: &Self) {
		for import in other.imports.clone() {
			if self.get_import(import.data_type.as_str()).is_none() 
			&& self.get_import(import.id.as_str()).is_none()  {
				self.add_import(import.data_type.clone(), import);
			}
		}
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

	fn peek(&mut self) -> Token{
		if self.index >= self.tokens.len() {
			lmk_print_error(self.file.as_str(), "Unexpected end of file", self.tokens.last().unwrap().line, self.tokens.last().unwrap().column)
		}

		return self.tokens[self.index].clone();
	}

	fn peek_by(&mut self, count: usize) -> Token {
		let index = self.index + count;

		if index > self.tokens.len() {
			lmk_print_error(self.file.as_str(), "Unexpected end of file", self.tokens.last().unwrap().line, self.tokens.last().unwrap().column)
		}

		return self.tokens[index].clone();
	}

	fn parse_tuple(&mut self, parent: Option<&Box<LmkAst>>, context: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		self.eat(TokenType::TokenLparen, "Expected a parenthesis bro.");
		
		// Let this be.
		let mut token = self.peek();
		let mut children = Vec::<Box<LmkAst>>::new();

		/// This is used to derive when an statement or parse is a problem in a tuple.
		fn is_problem_in_tuple(ast: &Box<LmkAst>) -> bool {
			ast.ast_type == AstType::Unused.to_u32() || (ast.ast_type != AstType::ArrayAccess.to_u32() && 
			ast.ast_type != AstType::ArrayLiteral.to_u32() && ast.ast_type != AstType::Boolean.to_u32() &&
			ast.ast_type != AstType::Expression.to_u32() && ast.ast_type != AstType::Float.to_u32() &&
			ast.ast_type != AstType::FunctionCall.to_u32() && ast.ast_type != AstType::Identifier.to_u32() &&
			ast.ast_type != AstType::Integer.to_u32() && ast.ast_type != AstType::MapAccess.to_u32() &&
			ast.ast_type != AstType::MapLiteral.to_u32() && ast.ast_type != AstType::Null.to_u32() &&
			ast.ast_type != AstType::RunnableCall.to_u32() && ast.ast_type != AstType::String.to_u32() &&
			ast.ast_type != AstType::TupleAccess.to_u32())
		}

		// While this is not a closing parenthesis.
		while token.token_type != TokenType::TokenRparen {
			// First peek inwards..
			token = self.peek();
			
			// After we look ahead, we parse this token.
			let ast = self.parse_statement(context, parent);

			// Yeah...if we couldn't parse s**t... 
			if ast.is_none() {
				// Bail.
				lmk_print_error(&self.file, &format!("Unexpected token {:?}", token.token_type), token.line, token.column);
			}

			// Now, we double check this to see if we are not seeing something we expect to see.
			let ast = ast.unwrap(); 

			// If this is not supposed to be in a tuple...
			if is_problem_in_tuple(&ast) {
				// Bail.
				lmk_print_error(&self.file, &format!("Unexpected token '{:?}' in a tuple. Expected a value literal, identifer, or an expression.", token.token_type), token.line, token.column);
			}

			// Push this inside the abstract syntax tree.
			children.push(ast);

			// Update token to be the one after where we really are right now.
			token = self.peek();

			// If this is a closing parenthesis
			if token.token_type == TokenType::TokenRparen {
				break; // Leave
			}

			self.eat(TokenType::TokenComma, "a comma (',') to separate ist of entries in this tuple");
		}

		// Create the identifier for this literal.
		let mut id = String::from(context.unwrap().clone().data_type);
		id.push_str( "::<anonymous>::<std::types::tuple::tuple_i>::raw");

		// Eat the closing parenthesis.
		self.eat(TokenType::TokenRparen, "Expected a closing parenthesis ')'");

		Some(Box::new(LmkAst {
			symbol_type: LmkSymbolType::Literal.to_u32(),
			data_type: String::from("std::types::tuple::tuple_i"),
			id: Box::from(id),
			mutable: false,
			ast_type: AstType::TupleLiteral.to_u32() ,
			flags: LmkAstFlags::Locked.to_u32() | LmkAstFlags::Su.to_u32() | LmkAstFlags::Final.to_u32(),
			scope: LmkAstScope::Internal.to_u32(),
			op: LmkAstOperands::None.to_u32(),
			directive: LmkAstDirectives::None.to_u32(),
			parent: if parent.is_none() { None } else { Some( parent.unwrap().clone()) },
			children: None,
			value: None,
			lhs: None,
			rhs: None,
			context: None,
			raw: None,
			dependencies: None,
		}))
	}

	fn parse_parenthesis_lead(&mut self, parent: Option<&Box<LmkAst>>, context: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		// After we look ahead of the first value... whaat exactly do we find?
		let determinant = self.peek_by(2);
		let next = self.peek_by(1);

		// If this is an empty, typle, tell the user first.
		if next.token_type == TokenType::TokenRparen {
			lmk_print_warning(&self.file, "Found an empty tuple. This doesn't do anything and has no meaning.", "here", next.line, next.column);
		}

		// If this is a tuple — either because 2 tokens away, we have a comma meaning it contains a list,
		// is in fact an empty pair of parentheses, or it has only one entry... — we parse it as a tuple.
		if determinant.token_type == TokenType::TokenComma || next.token_type == TokenType::TokenRparen 
		|| determinant.token_type == TokenType::TokenRparen {
			self.parse_tuple(context, parent)
		}

		else {
			self.parse_expression(None, context, parent)
		}
	}

	fn parse_inclusion_specific(&mut self) {
		// First, we eat the from token
		self.eat(TokenType::TokenFrom, "??");

		// After that, we collect the URI of the import
		let token = self.eat(TokenType::TokenLiteralString, "a valid string that denotes a namespace URI");

		// Trim the white spaces.
		let path = token.value.trim();

		// This is the abstract syntax tree of the namespace we are importing.
		let ast: Box<LmkAst>;

		// If this is an importation from the standard library...
		if path.starts_with("std://") {
			// This is the 
			ast = self.include_from_std(path);
		}

		else if path.starts_with("self://") {
			ast = self.include_from_self(path);
		}

		else {
			ast = self.include_from_library(path);
		}

		// After the specific kini to import, we expect to see the include keyword.
		self.eat(TokenType::TokenInclude, "the 'include' keyword");

		// Keeping this here for space optimization.
		let ns_id = String::from(path).replace("://", "::").replace("/", "::");

		// Next, eat the opening parenthesis
		let mut token = self.eat(TokenType::TokenLparen, "'('");

		while token.token_type != TokenType::TokenRparen {
			let symbol_token = self.eat(TokenType::TokenIdentifier, "an identifier denoting the name of a Symbol (a function, runnable, class, base, attribute, etc)");

			// Retrieve the actual ID from the token.
			let symbol_id = symbol_token.value;

			// Get the symbol from its parent.
			let ast = ast.get_symbol(symbol_id.as_str());

			// If this symbol was not defined.
			if ast.is_none() {
				lmk_print_error(self.file.as_str(), format!("No such symbol in the namespace with the name {}", symbol_id).as_str(), symbol_token.line, symbol_token.column);
			}
			
			// Now to build the fully qualified name.
			let mut data_type = ns_id.clone();
			data_type.push_str("::"); // Push the namespace operator first.
			data_type.push_str(&symbol_id);

			let mut ast = ast.unwrap();
			ast.id.clear();
			ast.id.push_str(&data_type);

			// Finally, properly add this import.
			self.add_import(data_type, ast); 

			// Look ahead for the current token.
			let next = self.peek();

			if next.token_type == TokenType::TokenComma {
				self.eat(TokenType::TokenComma, "??");
			}

			// If we made it this far,
			token = self.eat(TokenType::TokenRparen, "')'");
		}

		// Eat the semicolon afterwards and then we are good.
		self.parse_end_of_line();

	}

	fn parse_end_of_line(&mut self) {
		self.eat(TokenType::TokenSemicolon, "a statement termination");
	}

	fn include_from_std(&mut self, path: &str) -> Box<LmkAst> {
		// Get the standard library path
		let lmk_std = self.get_lmk_root().join("std");

		if !lmk_std.exists() || !lmk_std.is_dir() {
			lmk_print_error(lmk_std.to_str().unwrap_or("???"), "Could not find the standar library. This is a ciritical error.", 1, 1);
		}

		let (_, path) = path.split_at(6);
		let mut path = String::from(path);
		path.push_str(".lmk");

		// Now... we ride.
		let ns_file = lmk_std.join(&path);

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
		let old_tokens = self.tokens.clone();
		let old_file = self.file.clone();
		let old_index = self.index.clone();

		// Afterwards, update the state.
		self.file 		= String::from(path.clone());
		self.tokens		= tokens;
		self.index		= 0; // This should start at 0 too.

		let mut new_id = String::from("std::");
		new_id.push_str(&path.replace(".lmk", ""));

		// Doing this is fair enough.
		let ast = self.parse(&new_id, self.root.clone().as_str(), self.manifest.clone().unwrap());

		// If there is an error...
		if ast.is_err() {
			lmk_print_error(path.as_str(), "Unable to parse the specified namespace file.", 0, 0);
		}

		// Reset the state.
		self.file = old_file;
		self.tokens = old_tokens;
		self.index = old_index;

		return ast.unwrap();
	}

	fn include_from_self(&mut self, path: &str) -> Box<LmkAst> {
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
		let old_tokens = self.tokens.clone();
		let old_file = self.file.clone();
		let old_index = self.index.clone();

		// Afterwards, update the state.
		self.file 		= String::from(path.clone());
		self.tokens		= tokens;
		self.index		= 0; // This should start at 0 too.

		// Doing this is fair enough.
		let mut new_id = String::from(self.manifest.clone().unwrap().name);
		new_id.push_str("::"); 
		new_id.push_str(&path.replace(".lmk", ""));

		let ast = self.parse(&new_id, self.root.clone().as_str(), self.manifest.clone().unwrap());

		// If there is an error...
		if ast.is_err() {
			lmk_print_error(path.as_str(), "Unable to parse the specified namespace file.", 0, 0);
		}

		// Reset the state.
		self.file = old_file;
		self.tokens = old_tokens;
		self.index = old_index;

		return ast.unwrap();
	}

	fn include_from_library(&mut self, path: &str)  -> Box<LmkAst> {
		// Time to check manifest files.
		let libs = self.get_lib_path();

		if !libs.exists() || !libs.is_dir() {
			lmk_print_error(libs.to_str().unwrap_or("???"), "Could not find the path of all third-party libraries in the landmark root", 1, 1);
		}

		let index = path.find("://");

		if index.is_none() {
			lmk_print_error(path, "Invalid namespace URI", 0, 0);
		}

		// First, fetch the name of the library and the path of the file inside the library we want to import.
		let (library_name, path) = path.split_at(index.unwrap() + 3);
		let library_name = library_name.replace("://", "");
		let mut path = String::from(path);
		path.push_str(".lmk"); // Append the necesary file extension to the URI

		// Next, we much check dependencies...
		let manifest = self.manifest.clone();
		let manifest = manifest.unwrap();
		let dependency = manifest.get_dependency(&library_name); // Locate the dependency with this identifier.

		// If this manifest has no dependencies or...
		if manifest.dependencies.is_empty() || dependency.is_none() { // If it does not exist...
			lmk_print_error(path.as_str(), format!("Cannot find the dependecy '{}' declared inside of the manifest.", library_name).as_str(), 0, 0);
		}

		// Unwrap the dependency for cleaner code.
		let dependency = dependency.unwrap();

		// Now... we ride on by adding the library's name and version to the path buffer.
		let lib_root = libs.join(library_name.clone()).join(dependency.version_code.to_string());
		let ns_file  = lib_root.join("src").join(&path);

		// If the path does not exist OR it is not a file...
		if !ns_file.exists() || !ns_file.is_file() {
			lmk_print_error(path.as_str(), "Bad import. The compiler could not fnid the specified file.", 0, 0);
		}

		// Tokenize the namespace.
		let tokens = lexer::tokenize_stream(ns_file.clone());
		
		// If there is an error...
		if tokens.is_err() {
			lmk_print_error(path.as_str(), "Unable to parse the specified namespace file.", 0, 0);
		}

		// Now you can unwrap the previous value.
		let tokens = tokens.unwrap();
		let lib_manifest = File::open(lib_root.join("config.json"));

		// If the manifest file could not be opened...
		if lib_manifest.is_err() {
			lmk_print_error(lib_root.join("config.json").to_str().unwrap(), "Unable to parse the manifest file of library. It is either corrupted or does not exist.", 1, 1);
		}
	
		// Read the actual manifest file now~~
		let lib_manifest = manifest::read_manifest(lib_manifest.unwrap());

		// If the manifest file could not be read..
		if lib_manifest.is_err() {
			lmk_print_error(lib_root.join("config.json").to_str().unwrap(), "Unable to parse the manifest file of library. It is either corrupted or does not exist.", 1, 1);
		}

		// Unwrap the manifest just because....
		let lib_manifest = lib_manifest.unwrap();

		// Okay, spawn a new parser JUST to parse this one.
		let mut lib_parser = LmkParser::new(tokens, ns_file);
		

		let mut ns_id = String::from(library_name.clone());
		ns_id.push_str("::");
		ns_id.push_str(&path.replace(".lmk", ""));

		let ast = lib_parser.parse(ns_id.as_str(), lib_root.join("src").to_str().unwrap(), lib_manifest);

		// If there is an error...
		if ast.is_err() {
			lmk_print_error(path.as_str(), "Unable to parse the specified namespace file.", 0, 0);
		}

		// If there were no errors up to this point, join the dependencies together.
		self.join_imports(&lib_parser); // If this was all
		return ast.unwrap();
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

	fn parse_inclusion(&mut self) {
		// First, eat the include statement. We do not need it.
		self.eat(TokenType::TokenInclude, "????");

		// Next we expect to see a string.
		let token = self.eat(TokenType::TokenLiteralString, "a valid string that denotes a namespace URI");

		// Trim the white spaces.
		let path = token.value.trim();

		// This is the abstract syntax tree of the namespace we are importing.
		let mut ast: Box<LmkAst>;

		// The identifer we are importing this namespace as.
		let ns_id: String;

		// If this is an importation from the standard library...
		if path.starts_with("std://") {
			// This is the 
			ast = self.include_from_std(path);
		}

		else if path.starts_with("self://") {
			ast = self.include_from_self(path);
		}

		else {
			ast = self.include_from_library(path);
		}

		let next = self.peek();

		// If the next token happens to be an as....
		if next.token_type == TokenType::TokenAs {
			// First, eat that as
			self.eat(TokenType::TokenAs, "??");

			// Next eat the identifier.
			ns_id = self.eat(TokenType::TokenIdentifier, "an identifier for the alias import").value;

			// The new identifier of the abstract syntax tree is thus.
			ast.id.clear(); // Clear the contents of the identifier...
			ast.id.push_str(ns_id.as_str());
		}

		else {
			ns_id = String::from(path);
		}

		let ast_data_type = ast.clone().data_type;

		if !self.add_import(ns_id, ast) {
			lmk_print_warning(self.file.as_str(), "Skipping an import because it has already been imported", ast_data_type, token.line, token.column - 7);
		} // Add this to the import pool if it does not exist.

		// Now, just eat through this.
		self.parse_end_of_line();
	}

	pub fn parse(&mut self, id: &str, root: &str, manifest_file: LmkManifest) -> Result<Box<LmkAst>> {
		// First, we update the necessary stuff.
		if self.root.is_empty() { // If this has not been initialized... push this there. 
			self.root.push_str(root); // Append the project's root directory to this
		}

		if self.manifest.is_none() {
			self.manifest = Some(manifest_file);
		}

		// Second, we break this bad boy. Break him, real good.
		let size = self.tokens.len();

		let mut children = Vec::<Box<LmkAst>>::new();

		// The abstract syntax tree we would be returning.
		let mut ast = Box::new(LmkAst{
			ast_type: consts::AstType::Namespace.to_u32(),
			id: Box::new(String::from(id)),
			flags: LmkAstFlags::Locked.to_u32() | LmkAstFlags::Su.to_u32() | LmkAstFlags::Final.to_u32(), 
			scope: LmkAstScope::Internal.to_u32(),
			op: LmkAstOperands::None.to_u32(),
			directive: LmkAstDirectives::None.to_u32(),			
			parent: None,
			symbol_type: LmkSymbolType::Namespace.to_u32(),
			mutable: false,
			data_type: String::from(id).replace("://", "::").replace("/", "::").trim_end_matches(".lmk").to_string(),
			children: Some(Vec::new()),
			value: None,
			raw: None,
			lhs: None,
			rhs: None,
			context: None,
			dependencies: Some(Vec::new())
		});

		while self.index < size {
			let mut token = self.tokens[self.index].clone();

			if token.token_type == TokenType::TokenInclude {
				// We expect a string literal next.
				self.parse_inclusion();
			}

			else if token.token_type == TokenType::TokenFrom {
				self.parse_inclusion_specific();
			}

			else {
				let result = self.parse_statement(Some(&ast), Some(&ast));

				if result.is_some() {
					children.push(result.unwrap());
				}
			}

			if self.index >= size {
				break;
			}

			token = self.tokens[self.index].clone();
		}

		// Finally, return the insertion of this operation.
		let _ = ast.dependencies.insert(self.imports.clone());
		ast.children = Some(children);
		Ok(ast)
	}
}