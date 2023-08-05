use std::{path::PathBuf, io::Result, env, fs::File};

use crate::{util::console::{lmk_print_error, lmk_print_warning, lmk_print_internal_error}, build::manifest::{self}};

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
	manifest: Option<LmkManifest>,

	/// The currently running import jobs
	import_jobs: Vec<String>
}

impl LmkParser {
	pub fn new(tokens: Vec<Token>, file: PathBuf) -> Self {
		let parser: LmkParser = LmkParser { 
			tokens,
			index: 0,
			root: String::new(),
			manifest: None,
			import_jobs: Vec::new(),
			file: String::from(file.canonicalize().unwrap().to_str().unwrap_or("??")),
			imports: Vec::<Box<LmkAst>>::new()
		};

		// First order of business would be to build the import statements.

		return parser;
	}

	fn get_operator_precedence(token: &Token) -> u32 {
		match token.token_type {
			// The operators with highest precedence
			TokenType::TokenMultiply | TokenType::TokenDivideFloor | TokenType::TokenDivide |
			TokenType::TokenModulus | TokenType::TokenPow | TokenType::TokenAs => {
				return 0;
			},

			// Next, we parse the operators with less precedence than that.
			TokenType::TokenBitwiseAnd | TokenType::TokenBitwiseLshift | TokenType::TokenBitwiseXor |
			TokenType::TokenBitwiseRshift | TokenType::TokenBitwiseRshiftZero | TokenType::TokenBitwiseOr  => {
				return 1;
			},

			TokenType::TokenGreater |  TokenType::TokenGreaterOrEqual | TokenType::TokenLesser |
			TokenType::TokenLesserOrEqual | TokenType::TokenLogicalEquals | TokenType::TokenLogicalNot => {
				return 2;
			},

			// Next operators with less precedence than that.
			TokenType::TokenLogicalAnd | TokenType::TokenLogicalOr |
			TokenType::TokenInstanceOf | TokenType::TokenUses => {
				return 3;
			},

			// The operators with even less precedence...
			TokenType::TokenPlus | TokenType::TokenMinus => {
				return 4;
			},

			// Finally the operators with the least precedence
			TokenType::TokenAssignMultiply | TokenType::TokenAssignDivide | TokenType::TokenAssignEqual |
			TokenType::TokenAssignModulus | TokenType::TokenAssignMinus | TokenType::TokenAssignWhenNull |
			TokenType::TokenAssignPlus => {
				return 5;
			},

			_ => {
				return 999999;
			}
		}
	}

	fn get_type_id(&self, token: &Token) -> &str{
		// If this is a method, treat it as such.
		if token.token_type == TokenType::TokenFunction || token.token_type == TokenType::TokenRunnable {
			return "std::types::method::method_i";
		}

		if token.token_type != TokenType::TokenPrimitiveType {
			return "std::types::object::object_i";
		}

		match token.value.as_str() {
			"boolean" => {
				"std::types::boolean::boolean"
			},
			
			"int" => {
				"std::types::integer::int"
			},
			
			"long" => {
				"std::types::integer::long"
			},
			
			"float" => {
				"std::types::float::float"
			},
			
			"string" => {
				"std::types::string::string"
			},
			
			"any" => {
				"std::types::base::any"
			},

			reserved => {
				lmk_print_error(&self.file, &format!("Attempted usage of the reserved keyword {}. No support has been added for this syntax yet in this version of Landmark because polls are still being conducted on its practicality.", reserved), token.line, token.column);
				"std::types::internal"
			},
		}
	}

	/// This is a function used to get the modifiers on a given object present inside a namespace. You see, this is used to
	/// add specificity to the access level of any given obejct.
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
			scope |= LmkAstScope::Internal.to_u32();
		}

		return (scope, flags);
	}

	/// This is a function used to retrieve the 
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

		// If you never found a namespace level scope...
		if !found_ns_scope {
			scope |= LmkAstScope::Internal.to_u32();
		}

		return (scope, flags);
	}

	/// This is a function used to retrieve the operator a token represents.
	fn get_matching_operator(token_type: &TokenType) -> LmkAstOperands {
		match token_type {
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


			// Now... for logical operators.
			TokenType::TokenLogicalAnd => {
				LmkAstOperands::ConditionalAnd
			},

			TokenType::TokenLogicalOr => {
				LmkAstOperands::ConditionalOr
			},

			TokenType::TokenLogicalEquals => {
				LmkAstOperands::Equals
			},

			TokenType::TokenLogicalNot => {
				LmkAstOperands::NotEquals
			}

			TokenType::TokenGreater => {
				LmkAstOperands::Greater
			},

			TokenType::TokenGreaterOrEqual => {
				LmkAstOperands::GreaterOrEqual
			},

			TokenType::TokenLesser => {
				LmkAstOperands::Lesser
			},

			TokenType::TokenLesserOrEqual => {
				LmkAstOperands::LesserOrEqual
			},

			TokenType::TokenInstanceOf => {
				LmkAstOperands::InstanceOf
			},

			TokenType::TokenUses => {
				LmkAstOperands::Uses
			},



			// Now, onto bitwise operation.
			TokenType::TokenBitwiseAnd => {
				LmkAstOperands::And
			},

			TokenType::TokenBitwiseLshift => {
				LmkAstOperands::LeftShift
			},

			TokenType::TokenBitwiseOr => {
				LmkAstOperands::Or
			},

			TokenType::TokenBitwiseRshift => {
				LmkAstOperands::RightShift
			},

			TokenType::TokenBitwiseRshiftZero => {
				LmkAstOperands::RightShiftZero
			},

			TokenType::TokenBitwiseXor => {
				LmkAstOperands::Xor
			},

			TokenType::TokenNot => {
				LmkAstOperands::Not
			},


			TokenType::TokenAs => {
				LmkAstOperands::Typecast
			},

			TokenType::TokenWhenNull => {
				LmkAstOperands::TernaryWhenNull
			},

			_ => {
				LmkAstOperands::None
			}
		}
	} 

	/// This is a function used to check if a given token is a modifier for a symbol. This can be called only inside of
	/// namespaces. 
	fn is_modifier_for_symbol(token: &Token) -> bool {
		token.token_type == TokenType::TokenScopeClass || token.token_type == TokenType::TokenScopeNamespace 
			|| token.token_type == TokenType::TokenSu || token.token_type == TokenType::TokenExternal 
			|| token.token_type == TokenType::TokenNative || token.token_type == TokenType::TokenDynamic
	}

	/// This is a function used to check if a given operator is in fact an arithmetic operator.
	fn is_arithmetic_operator(token: &Token) -> bool {
		token.token_type == TokenType::TokenPlus || token.token_type == TokenType::TokenMinus ||
		token.token_type == TokenType::TokenDivide || token.token_type == TokenType::TokenDivideFloor ||
		token.token_type == TokenType::TokenMultiply || token.token_type == TokenType::TokenPow ||
		token.token_type == TokenType::TokenModulus
	}

	/// This is a function used to check if a given operator is in fact a bitwise operator.
	fn is_bitwise_operator(token: &Token) -> bool {
		match token.token_type {
			TokenType::TokenBitwiseAnd | TokenType::TokenBitwiseLshift | TokenType::TokenBitwiseXor |
			TokenType::TokenBitwiseRshift | TokenType::TokenBitwiseRshiftZero | TokenType::TokenBitwiseOr
			| TokenType::TokenNot => {
				return true;
			},

			_ => {
				false	
			}
		}	
	}

	/**
	 This is used to check if a given operator denotes a 
	 */
	fn is_logical_operator(token: &Token) -> bool {
		match token.token_type {
			TokenType::TokenLogicalAnd | TokenType::TokenGreater |  TokenType::TokenGreaterOrEqual |
			TokenType::TokenLesser | TokenType::TokenLesserOrEqual | TokenType::TokenLogicalNot |
			TokenType::TokenLogicalEquals | TokenType::TokenLogicalOr | TokenType::TokenInstanceOf |
			TokenType::TokenUses => {
				true
			},

			_ => {
				false
			}
		}
	}

	/**
	 This is used to check if a given operator denotes a binary or unary operator.
	 */
	fn is_operator(token: &Token) -> bool {
		token.token_type == TokenType::TokenAs ||  Self::is_arithmetic_operator(token) || Self::is_logical_operator(token) || Self::is_bitwise_operator(token)
	}

	/**
	This is used to lookup a variable but in this case, we know it is local to some scope.
	 */
	fn get_variable_by_id_locally(&self, ast: Option<&mut LmkAst>, identifier: &str) -> Option<Box<LmkAst>> {
		// If this ASTs still has a parent...
		if ast.is_some(){
			let ast = ast.unwrap();
			let children = ast.children.clone();
			let size = children.unwrap().len();
			let mut i = 0;

			while i < size  {
				let single = self.imports[i].clone();

				// If the path or name of this symbol is something that already exists in scope...
				if *single.id == identifier && single.ast_type == AstType::VariableDeclaration.to_u32() {
					println!("\n\nFound it in the parent");
					return Some(single); // Then we have it here.
				}
				i += 1;
			}

			// Broken this here.
			println!("Elapsed the scope moving to {}: {}", ast.id, ast.data_type);

			let mut parent: Option<Box<LmkAst>> = None;

			if ast.parent.is_none() { 
				parent = None; 
			} else { 
				parent = ast.parent.clone();
			}

			let parent = parent;
			
			if parent.is_none() {
				// Move to your parent.
				return self.get_variable_by_id_locally(None, identifier);
			}

			else {
				let parent = parent.clone();
				let mut parent = parent.unwrap();
				let parent = parent.as_mut();
				return self.get_variable_by_id_locally(Some(parent), identifier);
			}
		}

		None
	}
 
	/**
	This function is used to lookup a variable starting from the current scope. It is honestly a wasteful operation.
	In my opinion, at least.
	 */
	fn get_variable_by_id(&self, function: Option<&mut LmkAst>, ast: Option<Box<LmkAst>>, identifier: &str) -> Option<Box<LmkAst>> {
		let ast = &ast.unwrap();
		if ast.children.is_none() {
			lmk_print_error(&self.file, &lmk_print_internal_error("ast.children.is_none()", "get_variable_by_id"), line!() as usize, column!() as usize);
		}

		// Count the number of kids this AST has...
		let mut children = ast.children.clone();
		let mut size = children.clone().unwrap().len();

		// If this is a namespace... kind of.
		if function.is_none() {
			// The number of imports inside of the namespace
			let import_count = self.imports.len(); 
			let mut i = 0;

			loop  {
				let mut j = 0;

				{
					let children = children.unwrap();

					while j < size {
						let current = children[j].clone();

						if current.id.as_str() == identifier && current.ast_type == AstType::VariableDeclaration.to_u32() {
							return Some(current);
						}

						// Increase the value of J by 1.
						j += 1;
					}

				}

				// When this is greater than or equal to the number of imports... just bail.
				if i >= import_count {
					break;
				}

				let single = self.imports[i].clone();
				children = single.children;
				size = children.clone().unwrap().len();
				i += 1;
			}
		}

		else {
			// Return this value.
			return self.get_variable_by_id_locally(function, identifier);
		}
		None
	}

	/**
	 This function is used to perform a thorough lookup to find the type of any given class, attribute,
	 or base using its declared identifier. You see, this is kind of just something like that.
	 */
	fn get_type_by_id(&self, ast: Option<Box<LmkAst>>, identifier: &str) -> Option<Box<LmkAst>>{
		let ast = &ast.unwrap();
		if ast.children.is_none() {
			lmk_print_error(&self.file, &lmk_print_internal_error("? ast.childre.is_none()", "get_variable_by_id"), 0, 0);
		}

		// Count the number of kids this AST has...
		let mut children = ast.children.clone();
		let mut size = children.clone().unwrap().len();

		// The numer of imports inside of the namespace
		let import_count = self.imports.len(); 
		let mut i = 0;

		loop  {
			let mut j = 0;

			{
				let children = children.unwrap();

				while j < size {
					let current = children[j].clone();

					if (current.id.as_str() == identifier || current.data_type.as_str() == identifier) && current.ast_type == AstType::ClassDefinition.to_u32() {
						return Some(current);
					}

					// Increase the value of J by 1.
					j += 1;
				}

			}

			// When this is greater than or equal to the number of imports... just bail.
			if i >= import_count {
				break;
			}

			let single = self.imports[i].clone();
			children = single.children;
			size = children.clone().unwrap().len();
			i += 1;
		}

		None
	}

	fn parse_typename(&mut self, _: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		let mut val_type: Option<Token> = None;
		let token = self.peek();

		// If this is a primitive type...
		if token.token_type == TokenType::TokenPrimitiveType {
			val_type = Some(self.eat(TokenType::TokenPrimitiveType, "??"));
		}

		else {
			val_type = Some(self.eat(TokenType::TokenIdentifier, "an identifier of a class that denotes a type"));
		}

		// Now... let us lookup this type.
		self.get_type_by_id(parent.cloned(), &val_type.clone().unwrap().value)
	}

	// Parse expressions of the highest precedence.
	/**
	 This function is used to parse expressions with the highest amount of precedence. Therefore, it is also used to 
	 parse typecasting.
	 */
	fn parse_expression_term_0(&mut self, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		// The only thing with greater precedence, would be a literal or variable identifier.
		let lhs: Option<Box<LmkAst>> = self.parse_statement(None, context, parent, true); 

		// Look at what goes next.
		let mut token = self.peek();

		// While this has the precedence of 0....
		if Self::get_operator_precedence(&token) == 0 {
			token = self.eat(token.token_type, 
				&lmk_print_internal_error("eat(token.token_type where precedence is 0)",
				"parse_expression_term_0"
				)
			);

			// This is an expression....
			let mut binary_operation = LmkAst::new(AstType::Expression); 
			binary_operation.lhs = lhs.clone();
			binary_operation.op = Self::get_matching_operator(&token.token_type).to_u32();

			if binary_operation.op == LmkAstOperands::Typecast.to_u32() {
				println!("Found a typecast operation. But those are not yet properly parsed.");
				binary_operation.rhs = self.parse_statement(None, context, parent, true);
			}

			else {
				binary_operation.rhs = self.parse_expression(context, parent);
			}

			binary_operation.symbol_type = LmkSymbolType::Expression.to_u32();
			binary_operation.id = Box::from(format!("expr on line #{}", token.line));
			binary_operation.line = token.line;
			binary_operation.column = token.column;
			return Some(Box::from(binary_operation));
		}

		// Just return the left hand side so the other one can build on it.
		lhs
	}

	/**
	 * This is the function call sued to parse expressions with the second highest amount of precedence.
	 */
	fn parse_expression_term_1(&mut self, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		// Check if the left hand side is an expression with one-step higher precedence than yours.
		let lhs = self.parse_expression_term_0(context, parent);

		// After parsing the statement with higher precedence from before... we expect an operator.
		let mut token = self.peek();

		// If this has the precedence of 1....
		if Self::get_operator_precedence(&token) == 1 {
			token = self.eat(token.token_type, 
				&lmk_print_internal_error("eat(token.token_type where precedence is 1)",
				"parse_expression_term_1"
				)
			);

			// This is an expression....
			let mut binary_operation = LmkAst::new(AstType::Expression); 
			binary_operation.lhs = lhs.clone();
			binary_operation.op = Self::get_matching_operator(&token.token_type).to_u32();
			binary_operation.rhs = self.parse_expression(context, parent);
			binary_operation.symbol_type = LmkSymbolType::Expression.to_u32();
			binary_operation.id = Box::from(format!("expr on line #{}", token.line));
			binary_operation.line = token.line;
			binary_operation.column = token.column;
			return Some(Box::from(binary_operation));
		}

		// Just return the left hand side so the other one can build on it.
		lhs
	}

	/**
	 * This is the function call used to parse expressions with highest - 2 amount of precedence
	 */
	fn parse_expression_term_2(&mut self, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		// Check if the left hand side is an expression with one-step higher precedence than yours.
		let lhs = self.parse_expression_term_1(context, parent);

		// After parsing the statement with higher precedence from before... we expect an operator.
		let mut token = self.peek();

		// If this has the precedence of 2....
		if Self::get_operator_precedence(&token) == 2 {
			token = self.eat(token.token_type, 
				&lmk_print_internal_error("eat(token.token_type where precedence is 2)",
				"parse_expression_term_2"
				)
			);

			// This is an expression....
			let mut binary_operation = LmkAst::new(AstType::Expression); 
			binary_operation.lhs = lhs.clone();
			binary_operation.op = Self::get_matching_operator(&token.token_type).to_u32();
			binary_operation.rhs = self.parse_expression(context, parent);
			binary_operation.symbol_type = LmkSymbolType::Expression.to_u32();
			binary_operation.id = Box::from(format!("expr on line #{}", token.line));
			binary_operation.line = token.line;
			binary_operation.column = token.column;
			return Some(Box::from(binary_operation));
		}

		// Just return the left hand side so the other one can build on it.
		lhs
	}

	/**
	 * This is the function call used to parse expressions with highest - 3 amount of precedence
	 */
	fn parse_expression_term_3(&mut self, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		// Check this with an expression with one-step higher precedence than yours.
		let lhs = self.parse_expression_term_2(context, parent);

		// After parsing the statement with higher precedence from before... we expect an operator.
		let mut token = self.peek();

		// If this has the precedence of 3....
		if Self::get_operator_precedence(&token) == 3 {
			token = self.eat(token.token_type, 
				&lmk_print_internal_error("eat(token.token_type where precedence is 3)",
				"parse_expression_term_3"
				)
			);

			// This is an expression....
			let mut binary_operation = LmkAst::new(AstType::Expression); 
			binary_operation.lhs = lhs.clone();
			binary_operation.op = Self::get_matching_operator(&token.token_type).to_u32();
			binary_operation.rhs = self.parse_expression(context, parent);
			binary_operation.symbol_type = LmkSymbolType::Expression.to_u32();
			binary_operation.id = Box::from(format!("expr on line #{}", token.line));
			binary_operation.line = token.line;
			binary_operation.column = token.column;
			return Some(Box::from(binary_operation));
		}

		// Just return the left hand side so the other one can build on it.
		lhs
	}

	/**
	 * This is the function used to parse expressions with the least amount of precedence.
	 */
	fn parse_expression_term_4(&mut self, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		// Check this with an expression with one-step higher precedence than yours.
		let lhs = self.parse_expression_term_3(context, parent);

		// After parsing the statement with higher precedence from before... we expect an operator.
		let mut token = self.peek();

		// If this has the precedence of 4....
		if Self::get_operator_precedence(&token) == 4 {
			token = self.eat(token.token_type, 
				&lmk_print_internal_error("eat(token.token_type where precedence is 4)",
				"parse_expression_term_4"
				)
			);

			// This is an expression....
			let mut binary_operation = LmkAst::new(AstType::Expression); 
			binary_operation.lhs = lhs.clone();
			binary_operation.op = Self::get_matching_operator(&token.token_type).to_u32();
			binary_operation.rhs = self.parse_expression(context, parent);
			binary_operation.symbol_type = LmkSymbolType::Expression.to_u32();
			binary_operation.id = Box::from(format!("expr on line #{}", token.line));
			binary_operation.line = token.line;
			binary_operation.column = token.column;
			return Some(Box::from(binary_operation));
		}

		// Just return the left hand side so the other one can build on it.
		lhs
	}

	/**
	 * This is the function call used to parse binary operations and expressions.
	 */
	fn parse_expression(&mut self, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		// Check this with an expression with one-step higher precedence than yours.
		let mut token = self.peek();
		let lhs: Option<Box<LmkAst>>;

		let had_paren = token.token_type == TokenType::TokenLParen;

		// If this is a grouped expression, since these are the only thing with precedence over 0....
		if had_paren {
			// First, eat the left parenthesis.
			self.eat(TokenType::TokenLParen, "??");

			// Parse the expression inside of it if it is a grouped expression.
			lhs = self.parse_expression(context, parent);

			// Eat the closing parenthesis in and of itself.
			self.eat(TokenType::TokenRParen, "a closing parenthesis ')'");
		}

		else {
			// Else, we try to build this starting with an expression of the 3rd realm in syntax.
			lhs = self.parse_expression_term_4(context, parent);
		}

		// After parsing the statement with higher precedence from before... we expect an operator.
		token = self.peek();

		// If this is in face, still an operator...
		if Self::is_operator(&token) {
			token = self.eat(token.token_type, 
				&lmk_print_internal_error("eat(token.token_type)",
				"parse_expression"
				)
			);

			// This is an expression....
			let mut binary_operation = LmkAst::new(AstType::Expression); 
			binary_operation.lhs = lhs.clone();
			binary_operation.op = Self::get_matching_operator(&token.token_type).to_u32();
			binary_operation.rhs = self.parse_expression(context, parent);
			binary_operation.symbol_type = LmkSymbolType::Expression.to_u32();
			binary_operation.id = Box::from(format!("expr on line #{}", token.line));
			binary_operation.line = token.line;
			binary_operation.column = token.column;
			return Some(Box::from(binary_operation));
		}

		// Just return the left hand side so the other one can build on it.
		lhs	
	}

	/// This is a helper function used internally to parse the syntax that is a variable declaration.
	fn parse_variable_declaration(&mut self, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>, local: bool) -> Option<Box<LmkAst>> {
		// Eat the LET token first.
		self.eat(TokenType::TokenLet, &lmk_print_internal_error("eat(TokenLet) in parse(TokenLet)", "parse_statement"));

		// These are the flags we identify the variable with.
		let mut flags = 0u32;

		// Let's take a look at the next token.
		let mut token = self.peek();

		// If the type of the next token is final... meaning this is the declaration of a finalalized assignment...
		if token.token_type == TokenType::TokenFinal {
			flags |= LmkAstFlags::Final.to_u32(); // Yeah, now this is final
			self.eat(TokenType::TokenFinal, &lmk_print_internal_error("eat(TokenFinal) in parse(TokenLet)", "parse_statement"));

			// Move the token variable forward though so things are properly set up for parsing what comes after it.
			token = self.peek();
		}

		// If the programmer declared the variable to be mutable...
		if token.token_type == TokenType::TokenMutable {
			flags |= LmkAstFlags::Mutable.to_u32();
			self.eat(TokenType::TokenMutable, &lmk_print_internal_error("eat(TokenMutable) in parse(TokenLet)", "parse_statement"));

			// Now, this token should be moved forward again so we can set things up for the identifier.
			token = self.peek();
		}

		// We can move forward with some things in life, and this is one of them. NOW we can parse identifier.
		let val_identifier = self.eat(TokenType::TokenIdentifier, "an identifier to accompany this let expression.");
		let mut id = val_identifier.value;
		let pure_id = id.clone();
		id.clear();
		id.push_str(&context.unwrap().raw.clone().unwrap());
		id.push_str("::");
		id.push_str(&pure_id);
		let long_id = id; 

		// Look at what we currently have at the top of the stack.
		token = self.peek();

		// If it is in fact a colon...
		let mut val_type: Option<Token> = None;
		let mut type_class: Option<Box<LmkAst>> = None;
		let mut rhs: Option<Box<LmkAst>> = None;

		// At first, you see, there is really no operation going on here.
		let mut op = LmkAstOperands::None.to_u32();

		// If this is a colon...
		if token.token_type == TokenType::TokenColon {
			self.eat(TokenType::TokenColon, &lmk_print_internal_error("eat(TokenColon) in parse(TokenLet)", "parse_statement"));

			// Let us check what comes after the colon.
			token = self.peek();

			// If this is a primitive type...
			if token.token_type == TokenType::TokenPrimitiveType {
				val_type = Some(self.eat(TokenType::TokenPrimitiveType, "??"));
			}

			else {
				val_type = Some(self.eat(TokenType::TokenIdentifier, "an identifier of a class that denotes a type"));
			}

			// Now... let us lookup this type.
			type_class = self.get_type_by_id(parent.cloned(), &val_type.clone().unwrap().value);
		}

		// If we CAN move forward...
		token  = self.peek();

		// If this is an assignment operation...
		if token.token_type == TokenType::TokenAssignEqual  {
			// Eat the equals to sign
			self.eat(TokenType::TokenAssignEqual, &lmk_print_internal_error("eat(TokenAssignEqual) in parse(TokenLet)", "parse_statement"));

			// Then the operation becomes an assignment operation.
			op = LmkAstOperands::InlineAssign.to_u32();

			let tok = self.peek();

			if tok.token_type == TokenType::TokenLet {
				lmk_print_error(&self.file, "Unexpected use of the let keyword. I say, it is forbidden to chain variable declarations in such a manner 🧐", tok.line, tok.column);
			}

			// After that parse the statement on the right hand side as our value.
			rhs = self.parse_statement(None, context, parent, false);

			// To infer the type of this expression, this can never be none.
			if rhs.is_none() {
				lmk_print_error(&self.file, &lmk_print_internal_error("rhs.is_none() when parsing variable declaration and assignment with the let keyword", "pasrse_statement"), tok.line, tok.column)
			}

			let rhs = rhs.clone().unwrap();

			// If this is an expression...
			fn get_val_type(rhs: Box<LmkAst>) -> String {
				if rhs.ast_type == AstType::Expression.to_u32() {
					// If an arithmetic or bitwise operation is between them...
					if rhs.is_arithmetic_operator() || rhs.is_bitwise_operator() {
						return String::from("int");
					}

					else if rhs.is_logical_operator() {
						return String::from("boolean");
					}

					else if rhs.is_unary_operation() {
						let curr = rhs.lhs.clone();

						if curr.is_some() {
							let current = curr.unwrap();
							
							if !current.is_unary_operation() {
								return get_val_type(current);
							}
						}

						return String::from("boolean");
					}
				}

				else if rhs.ast_type == AstType::String.to_u32() {
					return String::from("string");
				}

				else if rhs.ast_type == AstType::Integer.to_u32() {
					return String::from("int");
				}

				else if rhs.ast_type == AstType::Boolean.to_u32() {
					return String::from("boolean");
				}

				else if rhs.ast_type == AstType::Float.to_u32() {
					return String::from("float");
				}

				String::from("any")
			}
			
			// If this has not been set, update it.
			if val_type.is_none() {
				let mut tp = tok.clone();
				tp.token_type = TokenType::TokenPrimitiveType;
				tp.value.clear();
				tp.value.push_str(&get_val_type(rhs));
				val_type = Some(tp);
			}
		}

		// Return this expression...
		let mut ast = LmkAst::new(AstType::VariableDeclaration);
		ast.id = Box::from(pure_id);
		ast.mutable=  flags & LmkAstFlags::Mutable.to_u32() != 0; // If this is mutable..
		ast.ast_type = AstType::VariableDeclaration.to_u32();

		let val_type = val_type.unwrap();

		if val_type.token_type == TokenType::TokenPrimitiveType {
			ast.data_type = String::from(self.get_type_id(&val_type));
		}

		else {
			let type_class = type_class.clone();
			if type_class.is_some() {
				ast.data_type = type_class.unwrap().raw.unwrap_or(String::from("std::types::base::object_i"));
			}
		}
		
		ast.flags = flags;
		ast.scope = if local { LmkAstScope::Local.to_u32() } else { 0u32 }; 
		ast.op = op; 
		ast.parent = parent.cloned();
		ast.value = type_class;
		ast.context = context.cloned();
		ast.raw = Some(long_id.clone());
		ast.rhs = rhs;
		ast.line = token.line;
		ast.column = token.column;
		
		let var = Some(Box::from(ast));

		// Parse the end of the line.
		self.parse_end_of_line();
		return var;
	}

	/// This is a function used to parse statements that can only be found in function blocks.
	fn parse_statement_in_block(&mut self, block_parent: &mut LmkAst, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		let mut token = self.peek();

		if token.token_type == TokenType::TokenIf {
			// Eat the if statement.
			self.eat(TokenType::TokenIf, "??");

			// Reassign token to the thing currently on top.
			token = self.peek();

			// Create the ast we would be returning....
			let mut ast = LmkAst::new(AstType::If);
			ast.id = Box::new(String::from("if"));
			ast.line = token.line;
			ast.column = token.column;
			ast.parent = Some(Box::from(block_parent.to_owned()));
			ast.context = context.cloned();

			let condition = self.parse_expression(context, parent);

			// This cannot ever return none
			if condition.is_none() {
				lmk_print_error(&self.file, &lmk_print_internal_error("condition.is_none()", "parse_statement_in_block"), token.line, token.column)
			}

			// Now, we are going to need to unwrap this lad.
			let cond  = condition.clone().unwrap();

			// If this is a boolean expression....
			if cond.ast_type == AstType::Expression.to_u32() && cond.is_logical_operator() {
				// We do... this.
				ast.value = condition;
			}

			else if cond.ast_type == AstType::Boolean.to_u32() {
				// We do... this.
				ast.value = condition;
				lmk_print_warning(&self.file, "This expression would always evaluate to", cond.raw.unwrap_or(String::from("?")), cond.line, cond.column)
			}

			else {
				lmk_print_error(&self.file, "Expected a logical expression, a variable, or a function call that would evaluate to be a boolean expression.", token.line, token.column)
			}

			// Now... we must parse the block or single statement as it is....
			token = self.peek();

			// If this is a parenthesis...
			ast.lhs = self.parse_statement_in_block(block_parent, context, parent);

			// After parsing the block... we meet the else statement.
			token = self.peek();

			let ast = Some(Box::from(ast));

			// If this is an else statement...
			if token.token_type == TokenType::TokenElse {
				// Eat the else statement first.
				self.eat(TokenType::TokenElse, "??");
				
				// Create the else AST.
				let mut else_ast = LmkAst::new(AstType::Else);
				else_ast.line = token.line;
				else_ast.column = token.column;
				else_ast.parent = ast.clone();
				else_ast.context = context.cloned();
	
				// Yeah, parse the body of the else statement then,
				else_ast.lhs = self.parse_statement_in_block(block_parent, context, parent);
			}

			// Return this AST.
			return ast;
		}

		else if token.token_type == TokenType::TokenLet {
			return self.parse_variable_declaration(context, parent, true);
		}

		else if token.token_type == TokenType::TokenLBrace {
			return self.parse_statement_block(block_parent, context, parent);
		}

		else {
			let val = self.parse_statement(Some(block_parent), context, parent, false);
			self.parse_end_of_line();
			return val;
		}
	}

	/// This is the helper function used to parse function calls.
	fn parse_function_call(&mut self, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		let identifier = self.eat(TokenType::TokenIdentifier, "");
		self.eat(TokenType::TokenLParen, "expected an opening parenthesis '(' to show the start of the function arguments");

		// create the function call we'd be returning.
		let mut call = LmkAst::new(AstType::FunctionCall);
		call.id = Box::from(identifier.clone().value);
		call.line = identifier.line;
		call.column = identifier.column;

		// Peek to look at the token on top.
		let mut token = self.peek();

		// While we are not at the end of this argument list...
		while token.token_type != TokenType::TokenRParen {
			// Parse the single expression we have here.
			let arg = self.parse_expression(context, parent);
			
			// If this is set...
			if arg.is_some() {
				call.add_child(arg.unwrap());
			}

			// Look after this again
			token = self.peek();

			// If this is a comma
			if token.token_type == TokenType::TokenComma {
				self.eat(TokenType::TokenComma, "??");
				token = self.peek();
			}

			else {
				// Leave the loop.
				break;
			}
		}

		self.eat(TokenType::TokenRParen, "expected a closing parenthesis ')' to mark the end of this argument list");

		// Return this function call
		Some(Box::from(call))
	}

	fn parse_statement_block(&mut self, function: &mut LmkAst, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		let mut body = LmkAst::new(AstType::Block);
		let mut token = self.peek();
		body.line = token.line;
		body.column = token.column;
		body.id = Box::from(String::from("block"));
		body.children = Some(Vec::new());

		self.eat(TokenType::TokenLBrace, "an opening curly brace '{' to start the block body");
		
		// Update this to what comes after the left brace.
		token = self.peek();
		
		while token.token_type != TokenType::TokenRBrace {
			let child = self.parse_statement_in_block(function, context, parent);

			if child.is_some() {
				body.add_child(child.unwrap());
			}

			// Then again... look ahead.
			token = self.peek();
		}

		// Eat the closing brace.
		self.eat(TokenType::TokenRBrace, "a closing curly brace '}' to mark the end of the block");

		Some(Box::from(body))
	}

	/// This is the function used to parse the arguments in a function call when declaring the function. You see, the
	/// entire premise of optional functionality.
	fn parse_args_for_declaration(&mut self, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		let mut args = LmkAst::new(AstType::SymbolList);
		args.symbol_type = LmkSymbolType::List.to_u32();
		args.children = Some(Vec::new());

		self.eat(TokenType::TokenLParen, "a left parenthesis '(' to open up the list of arguments for this function");

		// The current token we are looking at.
		let mut token = self.peek();
		args.line = token.line;
		args.column = token.column;

		// While this argument list is still... listing....
		while token.token_type != TokenType::TokenRParen {
			let param_name: Token = self.eat(TokenType::TokenIdentifier, "a valid identifer that denotes the name of a function parameter.");
			self.eat(TokenType::TokenColon, "a colon that would have been before the type of this parameter");

			let mut ast = LmkAst::new(AstType::VariableDeclaration);
			ast.id = Box::from(param_name.value);
	
			// The token that is currently on top.
			token = self.peek();

			// If this is a reference type of pass...
			if token.token_type == TokenType::TokenReference {
				// First, eat the reference.
				self.eat(TokenType::TokenReference, &lmk_print_internal_error("", ""));

				// Change this to a reference type.
				ast.ast_type = AstType::Reference.to_u32();

				// What is at the top right now?
				let token = self.peek();

				// If this is a mutable reference...
				if token.token_type == TokenType::TokenMutable {
					self.eat(TokenType::TokenMutable, "from parse_args_for_declaration while eat(TokenMutable)");
					ast.flags |= LmkAstFlags::Mutable.to_u32();
				}
			}

			// What is currently at the top... should be a typename.
			let arg_type = self.parse_typename(context, parent);
			

			// If this is the way this is...
			if arg_type.is_some() {
				let arg_type = arg_type.unwrap();
				ast.data_type = arg_type.raw.clone().unwrap();

				// This is the right hand side.
				ast.rhs = Some(arg_type);	
			}

			// Point this to the token at the top.
			token = self.peek();

			// If this is a comma...
			if token.token_type == TokenType::TokenComma {
				self.eat(TokenType::TokenComma, "from eat(TokenComma) in parse_args_for_declaration");

				// After eating the comma, change the current token in focus.
				token = self.peek();
			}
		}

		// Eat the closing parenthesis.
		self.eat(TokenType::TokenRParen, "a right parenthesis ')' to close up the list of arguments in the function.");

		Some(Box::from(args))
	}

	fn parse_statement_in_namespace(&mut self, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>, standalone: bool) -> Option<Box<LmkAst>> {
		// Get the token at the top of the token list.
		let mut token = self.peek();

		if token.token_type == TokenType::TokenFunction {
			self.eat(TokenType::TokenFunction, &lmk_print_internal_error("eat(TokenFunction)", "parse_statement"));

			// Now... what comes next is the function's identifier.
			let mut ast = LmkAst::new(AstType::FunctionDeclaration);


			// Eat the identifier.
			let identifier = self.eat(TokenType::TokenIdentifier, "a valid Landmark identifier which represents the name of this function");

			// If it is in fact a colon...
			let mut val_type: Option<Token> = None;
			let mut type_class: Option<Box<LmkAst>> = None;

			// Create the true name of this variable.
			let mut id = String::from(context.unwrap().clone().id.as_str());
			id.push_str("::");
			id.push_str( &identifier.value);

			// Assign the identifier to the simpler one.
			ast.id = Box::from(identifier.value);
			ast.line = identifier.line;
			ast.column = identifier.column;
			ast.children = Some(Vec::new());
			ast.dependencies = Some(Vec::new());
			ast.symbol_type = LmkSymbolType::Method.to_u32();
			ast.parent = parent.cloned();
			ast.context = context.cloned();

			// Now... the parameters are the left hand side.
			ast.value = self.parse_args_for_declaration(context, parent);

			// If this is null
			if ast.value.is_none() {
				lmk_print_error(&self.file, &lmk_print_internal_error("ast.value.is_none() while parsing function declaration", "parse_statement"), token.line, token.column)
			}

			// Look at what is currently on top.
			token = self.peek();

			// Is this a function declaration?
			if token.token_type == TokenType::TokenColon {
				self.eat(TokenType::TokenColon, &lmk_print_internal_error("eat(TokenColon) in parse(TokenLet)", "parse_statement"));

				// Let us check what comes after the colon.
				token = self.peek();
				ast.data_type.clear();

				// If this is a primitive type...
				if token.token_type == TokenType::TokenPrimitiveType {
					val_type = Some(self.eat(TokenType::TokenPrimitiveType, "??"));
					ast.data_type.push_str(self.get_type_id(&val_type.clone().unwrap()));
				}

				else {
					val_type = Some(self.eat(TokenType::TokenIdentifier, "an identifier of a class that denotes a type"));
					ast.data_type.push_str(&val_type.clone().unwrap().value);
				}

				// Now... let us lookup this type.
				type_class = self.get_type_by_id(parent.cloned(), &val_type.clone().unwrap().value);
			}

			else {
				let mut token = self.peek().clone();
				token.value = String::from("function");
				token.token_type = TokenType::TokenFunction;
				
				// Assign the type ID.
				ast.data_type.push_str(self.get_type_id(&token));
				type_class = self.get_type_by_id(parent.cloned(), self.get_type_id(&token));
			}


			// Now... the parameters are the left hand side.
			ast.lhs = self.parse_statement_block(&mut ast, context, parent);

			// If this is null
			if ast.lhs.is_none() {
				lmk_print_error(&self.file, &lmk_print_internal_error("ast.lhs.is_none() while parsing function body during declaration", "parse_statement"), token.line, token.column)
			}	

			// This is the raw value of this thing
			ast.raw = Some(id);

			// This is the type of this function.
			ast.rhs = type_class;

			return Some(Box::from(ast));
		}

		else if Self::is_modifier_for_symbol(&token) {
			let (scope, flags) = self.get_modifiers_in_namespace();

			// First, we parse the ast that this is modifying.
			let ast = self.parse_statement_in_namespace(context, parent, false);

			// Now for what is on top of the check list is what we would inspect.
			token = self.peek();

			// Then we update the scope and flags of the AST.
			if ast.is_none() {
				lmk_print_error(&self.file, &format!("Unable to parse the file correctly. Encountered an error while processing modifiers for a symbol. Problematic token was '{:?}'", token.token_type), token.line, token.column);
			}

			// Unwrap the abstract syntax tree.
			let mut ast = ast.unwrap();

			// Update the flags and scope of the abstract syntax tree.
			ast.flags |= flags;
			ast.scope |= scope;

			// Return this ast as a result
			return Some(ast);
		}

		else if token.token_type == TokenType::TokenLet {
			return self.parse_variable_declaration(context, parent, false);
		}

		else  {
			return self.parse_statement(None, context, parent, standalone);
		}
	}

	fn parse_statement(&mut self, function: Option<&mut LmkAst>, context: Option<&Box<LmkAst>>, parent: Option<&Box<LmkAst>>, standalone: bool) -> Option<Box<LmkAst>> {
		let mut token = self.peek();

		if token.token_type == TokenType::TokenSemicolon {
			lmk_print_warning(&self.file, "Found an empty statement", "A stray semicolon", token.line, token.column);

			// Discard the semicolon now.
			self.eat(TokenType::TokenSemicolon, "??");
		}

		// If this is a unary not operation...
		else if token.token_type == TokenType::TokenNot {
			// First, eat the unary negation operation.
			self.eat(TokenType::TokenNot, &lmk_print_internal_error("eat(TokenNot)", "parse_statement"));

			let mut result = LmkAst::new(AstType::Expression);
			let arg = self.parse_statement(None, context, parent, standalone);
			result.lhs = arg;
			result.op = LmkAstOperands::Not.to_u32();
			result.symbol_type = LmkSymbolType::Expression.to_u32();
			result.id = Box::from(format!("unary not expr on line #{}", token.line));
			result.line = token.line;
			result.column = token.column;
			// Return this as our result.
			return Some(Box::from(result));
		}

		// If this is a unary not null operation
		else if token.token_type == TokenType::TokenQuestionMark {
			// First, eat the unary negation operation.
			self.eat(TokenType::TokenQuestionMark, &lmk_print_internal_error("eat(TokenQuestionMark)", "parse_statement"));

			let mut result = LmkAst::new(AstType::Expression);
			let arg = self.parse_statement(None, context, parent, standalone);
			result.lhs = arg;
			result.op = LmkAstOperands::UnaryNotNull.to_u32();
			result.symbol_type = LmkSymbolType::Expression.to_u32();
			result.id = Box::from(format!("unary not null expr on line #{}", token.line));
			result.line = token.line;
			result.column = token.column;
			// Return this as our result.
			return Some(Box::from(result));
		}

		// If this is a unary is null operation
		else if token.token_type == TokenType::TokenWhenNull {
			// First, eat the unary negation operation.
			self.eat(TokenType::TokenWhenNull, &lmk_print_internal_error("eat(TokenWhenNull)", "parse_statement"));

			let mut result = LmkAst::new(AstType::Expression);
			let arg = self.parse_statement(None, context, parent, standalone);
			result.lhs = arg;
			result.op = LmkAstOperands::UnaryIsNull.to_u32();
			result.symbol_type = LmkSymbolType::Expression.to_u32();
			result.id = Box::from(format!("unary is null expr on line #{}", token.line));
			result.line = token.line;
			result.column = token.column;
			// Return this as our result.
			return Some(Box::from(result));
		}

		else if token.token_type == TokenType::TokenLiteralInt {
			// Create the identifier for this literal.
			let mut id = String::from(context.unwrap().clone().data_type);
			id.push_str( "::<anonymous>::<std::types::integer::int>::raw");

			// Next, we push the literal value to the AST
			let mut ast = LmkAst::new(AstType::Integer);
			ast.symbol_type = LmkSymbolType::Literal.to_u32();
			ast.data_type = String::from("std::types::integer::int::raw");
			ast.raw = Some(token.value);
			ast.id = Box::from(id);
			let lhs = Some(Box::new(ast));

			if standalone {
				// Return this if we stand alone.
				self.eat(token.token_type, "??");
				return lhs;
			}

			// Okay, we check if this is an expression and then return what we parsed.
			return self.parse_expression(context, parent);
		}

		else if token.token_type == TokenType::TokenLiteralFloat {

			// Create the identifier for this literal.
			let mut id = String::from(context.unwrap().clone().data_type);
			id.push_str( "::<anonymous>::<std::types::float::float>::raw");

			// Next, we push the literal value to the AST
			let mut ast = LmkAst::new(AstType::Float);
			ast.symbol_type = LmkSymbolType::Literal.to_u32();
			ast.data_type = String::from("std::types::float::float::raw");
			ast.raw = Some(token.value);
			ast.id = Box::from(id);
			ast.line = token.line;
			ast.column = token.column;
			let lhs = Some(Box::new(ast));

			if standalone {
				self.eat(token.token_type, "??");
				return lhs;
			}

			// Okay, we check if this is an expression and then return what we parsed.
			return self.parse_expression(context, parent);
		}

		else if token.token_type == TokenType::TokenLiteralString {
			// Next it is time to push the value forward as an Ast.
			let mut id = String::from(context.unwrap().clone().data_type);
			id.push_str("::<anonymous>::<std::types::string::string>::raw");

			// Next, we push the literal value to the AST
			let mut ast = LmkAst::new(AstType::String);
			ast.symbol_type = LmkSymbolType::Literal.to_u32();
			ast.data_type = String::from("std::types::string::string::raw");
			ast.raw = Some(token.value);
			ast.id = Box::from(id);
			ast.line = token.line;
			ast.column = token.column;
			let lhs = Some(Box::new(ast));

			if standalone {
				// Eat the string literal.
				self.eat(TokenType::TokenLiteralString, "??");
				return lhs;
			}

			return self.parse_expression(context, parent);
		}

		else if token.token_type == TokenType::TokenLiteralNull {
			// Create the identifier for this literal.
			let mut id = String::from(context.unwrap().clone().data_type);
			id.push_str( "::<anonymous>::<std::types::base::nullable_i::<T>>::None");

			// Next, we push the literal value to the AST
			let mut ast = LmkAst::new(AstType::Null);
			ast.symbol_type = LmkSymbolType::Literal.to_u32();
			ast.data_type = String::from("std::types::base::nullable_i::<T>::None");
			ast.raw = Some(token.value);
			ast.id = Box::from(id);
			ast.line = token.line;
			ast.column = token.column;
			let lhs = Some(Box::new(ast));

			if standalone {
				self.eat(token.token_type, "??");
				return lhs;
			}

			return self.parse_expression(context, parent);
		}

		else if token.token_type == TokenType::TokenLiteralBoolean {
			// Create the identifier for this literal.
			let mut id = String::from(context.unwrap().clone().data_type);
			id.push_str( "::<anonymous>::<std::types::bool::boolean>::raw");

			// Next, we push the literal value to the AST
			let mut ast = LmkAst::new(AstType::Boolean);
			ast.symbol_type = LmkSymbolType::Literal.to_u32();
			ast.data_type = String::from("std::types::bool::boolean::raw");
			ast.raw = Some(token.value);
			ast.id = Box::from(id);
			ast.line = token.line;
			ast.column = token.column;
			let lhs = Some(Box::new(ast));

			if standalone {
				self.eat(token.token_type, "??");
				return lhs;
			}

			return self.parse_expression(context, parent);
		}

		else if token.token_type == TokenType::TokenIdentifier {
			if self.peek_by(1).token_type == TokenType::TokenLParen {
				return self.parse_function_call(context, parent);
			}
			
			let var = self.get_variable_by_id(function, context.cloned(), &token.value);

			if var.is_none() {
				// First, we should check it names a type.
				lmk_print_error(&self.file, &format!("Use of an undeclared variable with the name '{}'", token.value), token.line, token.column);
			}

			let var = var.unwrap(); 

			// Create the identifier for this literal.
			let mut id = String::from(context.unwrap().clone().id.as_str());
			id.push_str("::");
			id.push_str( &token.value);

			// After swapping out the tokens
			let mut ast = LmkAst::new(AstType::Identifier);
			ast.data_type = var.data_type;
			ast.id = var.id;
			ast.mutable = var.mutable;
			ast.symbol_type = LmkSymbolType::Identifier.to_u32();
			ast.flags = var.flags;
			ast.scope =  var.scope;
			ast.op = var.op;
			ast.directive = var.directive;
			ast.parent = var.parent;
			ast.children = var.children;
			ast.value = var.value;
			ast.lhs = var.lhs;
			ast.rhs = var.rhs;
			ast.context = var.context;
			ast.raw = var.raw;
			ast.dependencies = var.dependencies;
			ast.line = token.line;
			ast.column = token.column;
			let lhs = Some(Box::new(ast));

			// Look for the next token.
			token = self.peek();

			if standalone {
				self.eat(token.token_type, "??");
				return lhs;
			}

			// If the next token is an arithmetic operator....
			else if Self::is_operator(&token) {
				return self.parse_expression(context, parent);
			}

			// Just return the identifier back anyways.
			return lhs;
		}

		else if token.token_type == TokenType::TokenLParen {
			return self.parse_parenthesis_lead(parent, context);
		}

		else if token.token_type == TokenType::TokenReference {
			lmk_print_error(&self.file, "Unexpected use of the reference token. The reference token can only be used when declaring the arguments in a function or when passing arguments to a function call. For more information check the documentation about borrowing in Landmark.", token.line, token.column)
		}

		else {
			lmk_print_error(&self.file, &format!("Unexpected token type '{:?}'. Expected a mathematical, logical, or bitwise expression; a string, boolean, integer, or floating-point literal; a closure or statement block; or an identifier, static reference, or object reference.", token.token_type), token.line, token.column)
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
		self.eat(TokenType::TokenLParen, "Expected a parenthesis bro.");
		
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
		while token.token_type != TokenType::TokenRParen {
			// First peek inwards..
			token = self.peek();
			
			// After we look ahead, we parse this token.
			let ast = self.parse_statement(None, context, parent, false);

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
			if token.token_type == TokenType::TokenRParen {
				break; // Leave
			}

			self.eat(TokenType::TokenComma, "a comma (',') to separate ist of entries in this tuple");
		}

		// Create the identifier for this literal.
		let mut id = String::from(context.unwrap().clone().data_type);
		id.push_str( "::<anonymous>::<std::types::tuple::tuple_i>::raw");

		// Eat the closing parenthesis.
		self.eat(TokenType::TokenRParen, "Expected a closing parenthesis ')'");

		let mut ast = LmkAst::new(AstType::TupleLiteral);
		ast.symbol_type = LmkSymbolType::Literal.to_u32();
		ast.data_type = String::from("std::types::tuple::tuple_i");
		ast.id = Box::from(id);
		ast.line = token.line;
		ast.column = token.column;
		ast.ast_type = AstType::TupleLiteral.to_u32();
		ast.flags = LmkAstFlags::Locked.to_u32() | LmkAstFlags::Su.to_u32() | LmkAstFlags::Final.to_u32();
		ast.scope = LmkAstScope::Internal.to_u32();
		ast.op = LmkAstOperands::None.to_u32();
		ast.directive =  LmkAstDirectives::None.to_u32();
		Some(Box::from(ast))
	}

	fn parse_parenthesis_lead(&mut self, parent: Option<&Box<LmkAst>>, context: Option<&Box<LmkAst>>) -> Option<Box<LmkAst>> {
		// After we look ahead of the first value... whaat exactly do we find?
		let determinant = self.peek_by(2);
		let next = self.peek_by(1);

		// If this is an empty, typle, tell the user first.
		if next.token_type == TokenType::TokenRParen {
			lmk_print_warning(&self.file, "Found an empty tuple. This doesn't do anything and has no meaning.", "here", next.line, next.column);
		}

		// If this is a tuple — either because 2 tokens away, we have a comma meaning it contains a list,
		// is in fact an empty pair of parentheses, or it has only one entry... — we parse it as a tuple.
		if determinant.token_type == TokenType::TokenComma || next.token_type == TokenType::TokenRParen 
		|| determinant.token_type == TokenType::TokenRParen {
			self.parse_tuple(context, parent)
		}

		else {
			self.parse_expression(context, parent)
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
		let mut token = self.eat(TokenType::TokenLParen, "'('");

		while token.token_type != TokenType::TokenRParen {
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
			token = self.eat(TokenType::TokenRParen, "')'");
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
			lmk_print_error(lmk_std.to_str().unwrap_or("???"), "Could not find the standard library. This is a ciritical error.", 1, 1);
		}

		let (_, path) = path.split_at(6);
		let mut path = String::from(path);
		path.push_str(".lmk");

		// Now... we ride.
		let ns_file = lmk_std.join(&path);

		// If the path does not exist OR it is not a file...
		if !ns_file.exists() || !ns_file.is_file() {
			lmk_print_error(path.as_str(), "Bad import. The compiler could not find the specified file.", 0, 0);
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
			lmk_print_error(path.as_str(), "Bad import. The compiler could not find the specified file.", 0, 0);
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
			lmk_print_error(path.as_str(), "Bad import. The compiler could not find the specified file.", 0, 0);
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

	fn is_import_job_running(&self, job: &str) -> bool {
		let size = self.import_jobs.len();
		let mut i = 0;

		while i < size {
			let current  = self.import_jobs[i].clone();

			if current == job {
				return true;
			}

			i += 1;
		}

		return false;
	}

	fn add_import_job(&mut self, job: &str) -> usize {
		self.import_jobs.push(String::from(job));
		return self.import_jobs.len() - 1;
	}

	fn remove_import_job(&mut self, job_id: usize) {
		self.import_jobs.remove(job_id);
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
		
		// Was this import done with some kind of alias.
		let aliased_import: bool;

		// The ID import the import job
		let mut job_id = 0usize;

		// If this is an attempt to import the main namespace...
		if path == "self://main" {
			lmk_print_error(&self.file, "Illegal import instruction. No namespace is authorized to import the main namespace.", token.line, token.column)
		}

		// URL index
		let url_index = path.find("://");

		// If the URL index does not exist.
		if url_index.is_none() {
			lmk_print_error(&self.file, "Expected a valid Landmark namespace URL", token.line, token.column);
		}

		// Now to check if an import job is running.
		if self.is_import_job_running(path) {
			lmk_print_error(&self.file, &format!("Found an infinitely recursive dependency to '{}'. This means that this was imported while an import job was already runnning for it.", path.clone()), token.line, token.column)
		}

		else {
			// We are already importing this so... notify.
			job_id = self.add_import_job(path.clone());
		}

		// Check this out.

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

		// For now just spit the AST to the console window
		println!("{}", ast.to_string());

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

			// This is an aliased import
			aliased_import = true;
		}

		else {
			ns_id = String::from(path);
			aliased_import = false;
		}

		// This is the data type of the asy.
		let ast_data_type = ast.clone().data_type;

		// Add this to the import pool if it does not exist.
		if !self.add_import(ns_id, ast) {
			if aliased_import {
				lmk_print_warning(self.file.as_str(), "Skipping an import because the import alias has already been used by another symbol in the scope. Skipped:", ast_data_type, token.line, token.column - 7);
			}

			else {
				lmk_print_warning(self.file.as_str(), "Skipping an import because it has already been imported. Skipped:", ast_data_type, token.line, token.column - 7);
			}
		}

		// Now, remove this import job.
		self.remove_import_job(job_id);

		// Now, just eat through this.
		self.parse_end_of_line();
	}

	fn preprocess_include_file(&mut self, file_name: &str, manifest_file: LmkManifest) {
		if self.get_import("??std_preload").is_some() {
			return; // Just don't do anything.
		}

		let lmk_std = self.get_lmk_root().join("std");

		if !lmk_std.exists() || !lmk_std.is_dir() {
			lmk_print_error(lmk_std.to_str().unwrap_or("???"), "Could not find the standard library. This is a ciritical error.", 1, 1);
		}

		// Now... we ride.
		let ns_file = lmk_std.join(file_name);

		// If the path does not exist OR it is not a file...
		if !ns_file.exists() || !ns_file.is_file() {
			lmk_print_error(file_name, "Bad import. The compiler could not fnid the specified file.", 0, 0);
		}

		let tokens = lexer::tokenize_stream(ns_file);
		
		// If there is an error...
		if tokens.is_err() {
			lmk_print_error(file_name, "Unable to parse the specified namespace file.", 0, 0);
		}

		// Now you can unwrap the previous value.
		let tokens = tokens.unwrap();

		// Next, preserve the previous state of the entire parser.
		let old_tokens = self.tokens.clone();
		let old_file = self.file.clone();
		let old_index = self.index.clone();

		// Afterwards, update the state.
		self.file 		= String::from(file_name);
		self.tokens		= tokens;
		self.index		= 0; // This should start at 0 too.

		// The new ID of this file....
		let mut new_id = String::from("std::");
		new_id.push_str(&file_name.replace(".lmk", ""));

		// Doing this is fair enough.
		let ast = self.parse(&new_id, self.root.clone().as_str(), manifest_file);

		// If there is an error...
		if ast.is_err() {
			lmk_print_error(file_name, "Unable to parse the specified namespace file.", 0, 0);
		}

		// Reset the state.
		self.file = old_file;
		self.tokens = old_tokens;
		self.index = old_index;

		// Hmm... an unnecessary waste of time
		if !self.add_import(String::from("??std_preload"), ast.unwrap()) {
			lmk_print_error(&self.file, "!self.add_import()", 0, 0);
		}

		// Clear this because this function would change its value.
		self.root.clear();
		self.manifest = None;
	}

	pub fn preprocess_include_std(&mut self, manifest_file: LmkManifest) {
		// Include the standard library ahead of time.
		self.preprocess_include_file("std.lmk", manifest_file);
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

		let mut ast = LmkAst::new(AstType::Namespace);
		ast.id = Box::new(String::from(id));
		ast.flags = LmkAstFlags::Locked.to_u32() | LmkAstFlags::Su.to_u32() | LmkAstFlags::Final.to_u32();
		ast.scope = LmkAstScope::Internal.to_u32();
		ast.children = Some(Vec::new());
		ast.symbol_type = LmkSymbolType::Namespace.to_u32();
		ast.data_type = String::from(id).replace("://", "::").replace("/", "::").trim_end_matches(".lmk").to_string();
		ast.raw = Some(String::from(id).replace("://", "::").replace("/", "::").trim_end_matches(".lmk").to_string());
		ast.dependencies = Some(Vec::new());

		// The abstract syntax tree we would be returning.
		let mut ast = Box::new(ast);
		let mut token = self.tokens[self.index].clone();
		ast.line = token.line;
		ast.column = token.column;

		while self.index < size {
			if token.token_type == TokenType::TokenInclude {
				// We expect a string literal next.
				self.parse_inclusion();
			}

			else if token.token_type == TokenType::TokenFrom {
				self.parse_inclusion_specific();
			}

			else if token.token_type == TokenType::TokenEof {
				self.eat(TokenType::TokenEof, "end of file");
				break;
			}

			else {
				let result = self.parse_statement_in_namespace(Some(&ast), Some(&ast), false);

				// This works excellently.
				if result.is_some() {
					ast.add_child(result.unwrap());
				}
			}

			if self.index >= size {
				break;
			}

			token = self.tokens[self.index].clone();
		}

		// Finally, return the insertion of this operation.
		let _ = ast.dependencies.insert(self.imports.clone());
		Ok(ast)
	}
}