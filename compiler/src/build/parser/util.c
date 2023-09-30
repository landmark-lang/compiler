#include <lmc/parser.h>
#include <lmc/console.h>

static inline void terminate_unexpected_end_of_file(LmkString* path, size_t line, size_t column) {
	__lmkPrintError(path, "Unexpected end of file", line, column, true);
}

boolean lmk_isModifierForSymbol(LmkToken* token) {
	return token->type == TokenScopeClass || token->type == TokenScopeNamespace 
		|| token->type == TokenUnsafe || token->type == TokenExternal 
		|| token->type == TokenNative || token->type == TokenStatic || token->type == TokenAsync;
}

boolean lmk_isArithmeticOperator(LmkToken* token) {
	return token->type == TokenPlus || token->type == TokenMinus 
		|| token->type == TokenDivide || token->type == TokenDivideFloor 
		|| token->type == TokenMultiply || token->type == TokenPow 
		|| token->type == TokenModulus;
}

boolean lmk_isBitwiseOperator(LmkToken* token) {
	return token->type == TokenBitwiseAnd || token->type ==  TokenBitwiseLShift ||
	token->type == TokenBitwiseXor || token->type == TokenBitwiseRShift || token->type == TokenBitwiseOr;
}

boolean lmk_isLogicalOperator(LmkToken* token)  {
	return 	token->type == TokenLogicalAnd || token->type == TokenGreater ||
	 token->type == TokenGreaterOrEqual || token->type == TokenLesser ||
	 token->type == TokenLesserOrEqual || token->type == TokenLogicalNot ||
	 token->type == TokenLogicalEquals || token->type == TokenLogicalOr ||
	 token->type == TokenInstanceOf;
}

boolean lmk_isAssignmentOperator(LmkToken* token) {
	return token->type == TokenAssignDivide || token->type == TokenAssignEqual 
	  || token->type == TokenAssignMinus || token->type == TokenAssignModulus 
	  || token->type == TokenAssignMultiply || token->type == TokenAssignPlus
	  || token->type == TokenAssignWhenNull || token->type == TokenAssignConstruct;
}

boolean lmk_isOperator(LmkToken* token) {
	return token->type == TokenAs ||  lmk_isArithmeticOperator(token) || lmk_isLogicalOperator(token) || lmk_isBitwiseOperator(token);
}

void lmk_setAliasFromContext(LmkParser* this, LmkAst* context, LmkAst* symbol) {
	// First, set up the value for this.
	LmkString* value = lmk_str_init(null, true);

	// Push the alias of the namespace first.
	lmk_str_pushString(value, context->alias);

	// If this comes from a class-like structure and the symbol is not static
	if((context-> type == AST_ClassDeclaration || context->type == AST_AttributeDeclaration ||
		context->type == AST_BaseDeclaration) && !(symbol->flags & ASTFlag_Static)) {
		lmk_str_push_char(value, '.'); // Push the distance first.	
	}

	else if(context->type == AST_FunctionDeclaration) {
		lmk_str_push_char(value, '@'); // Push the distance first.
	}

	else {
		lmk_str_push(value, "::"); // Push the distance first.
	}

	// Push the string.
	lmk_str_pushString(value, symbol->id); // Push the identifier next.

	// This is now the alias for this symbol.
	symbol->alias = value;
}

LmkToken* lmk_parser_eat(LmkParser* this, TokenType expected, const char* errorMessage) {
	LmkToken* token = lmk_vec_next(this->tokens);

	if(is_undefined(token) || (token->type == TokenEof && expected != TokenEof)) {
		LmkToken* last = this->tokens->raw[this->tokens->length - 1];
		terminate_unexpected_end_of_file(this->file, last->line, last->column);
	}

	if(token->type != expected) {
		char buffer[4096];
		sprintf(buffer, "Unexpected token '%s'. Expected %s", lmk_str_toCString(token->value), errorMessage);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// You can return the token->
	return token;
}

void lmk_parser_parseEndOfStatement(LmkParser* this) {
	lmk_parser_eat(this, TokenSemicolon, "a semicolon ';' that represents the end of this statement");
}

LmkToken* lmk_parser_peek(LmkParser* this, size_t ahead) {
	if((this->tokens->cursor + ahead) > this->tokens->length || (this->tokens->cursor + ahead) < 0) {
		LmkToken* last = this->tokens->raw[this->tokens->length - 1];
		terminate_unexpected_end_of_file(this->file, last->line, last->column);
	}

	return this->tokens->raw[this->tokens->cursor + ahead];
}

LmkOp lmk_getMatchingOperator(TokenType token_type) {
	switch(token_type) {
		case TokenPlus: {
			return ASTOp_Addition;
		}
		
		case TokenMinus: {
			return ASTOp_Subtract;
		}

		case TokenDivide: {
			return ASTOp_Divide;
		}
		
		case TokenDivideFloor: {
			return ASTOp_DivideFloor;
		}

		case TokenMultiply: {
			return ASTOp_Multiply;
		}
		
		case TokenPow: {
			return ASTOp_RaiseToPower;
		}

		case TokenModulus: {
			return ASTOp_Modulo;
		}


		// Now... for logical operators.
		case TokenLogicalAnd: {
			return ASTOp_ConditionalAnd;
		}

		case TokenLogicalOr: {
			return ASTOp_ConditionalOr;
		}

		case TokenLogicalEquals: {
			return ASTOp_Equals;
		}

		case TokenLogicalNot: {
			return ASTOp_NotEquals;
		}

		case TokenGreater: {
			return ASTOp_Greater;
		}

		case TokenGreaterOrEqual: {
			return ASTOp_GreaterOrEqual;
		}

		case TokenLesser: {
			return ASTOp_Lesser;
		}

		case TokenLesserOrEqual: {
			return ASTOp_LesserOrEqual;
		}

		case TokenInstanceOf: {
			return ASTOp_InstanceOf;
		}



		// Now, onto bitwise operation.
		case TokenBitwiseAnd: {
			return ASTOp_And;
		}

		case TokenBitwiseLShift: {
			return ASTOp_LeftShift;
		}

		case TokenBitwiseOr: {
			return ASTOp_Or;
		}

		case TokenBitwiseRShift: {
			return ASTOp_RightShift;
		}

		case TokenBitwiseXor: {
			return ASTOp_Xor;
		}

		case TokenNot: {
			return ASTOp_Not;
		}

		case TokenAs: {
			return ASTOp_Typecast;
		}

		default: {
			return 0;
		}
	}
}