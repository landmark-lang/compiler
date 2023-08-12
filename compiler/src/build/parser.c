#include <lmc/parser.h>
#include <lmk/console.h>

inline void terminate_unexpected_end_of_file(char* path, size_t line, size_t column) {
	__lmkPrintError(path, "Unexpected end of file", line, column, true);
}

void lmk_parser_terminateUnexpectedTokenInNamespace(char* path, LmkToken* token) {
	char buffer[4096];
	sprintf(buffer, "Unexpected token '%s' in a namespace body. Expected a function, class, base, attribute, runnable, or variable declaration; or an include type statement.", token->value);
	__lmkPrintError(path, buffer, token->line, token->column, true);
}

LmkParser* lmk_parser_init(Vec(LmkToken*)* tokens, char* entry, char* root, LmkPackageManifest* manifest) {
	LmkParser* parser = calloc(1, sizeof(LmkParser));
	parser->file = entry;
	parser->manifest = manifest;
	parser->root = root;
	parser->tokens = tokens;

	// Set up the import jobs
	parser->importJobs.disposableItems = true;
	parser->importJobs.mutable = true;
	parser->importJobs.single = sizeof(void*);
	parser->importJobs.size = 4;
	parser->importJobs.type = Pointer;
	parser->importJobs.raw = calloc(4, sizeof(void*));

	// Set up the imports
	parser->imports.disposableItems = false;
	parser->imports.mutable = true;
	parser->imports.single = sizeof(void*);
	parser->imports.size = 4;
	parser->imports.type = Pointer;
	parser->imports.raw = calloc(4, sizeof(void*));

	// Set up the token vector
	tokens->cursor = 0;
	tokens->mutable = false;

	// Return this parser
	return parser;
}

void lmk_parser_dealloc(LmkParser* this) {
	// Deallocate the import job vector
	char* next = lmk_vec_next(&this->importJobs);
	while(is_not_undefined(next)) {
		free(next);
		next = lmk_vec_next(&this->importJobs);
	}

	free(this->importJobs.raw);

	// Deallocate the import vector too
	LmkAst* import = lmk_vec_next(&this->imports);
	while(is_not_undefined(import)) {
		lmk_ast_dealloc(import);
		next = lmk_vec_next(&this->imports);
	}

	free(this->imports.raw);

	// Deallocate the list of tokens associated with this parser.
	lmk_vec_dealloc(this->tokens);

	// Deallocate the manifest file
	lmk_manifest_dealloc(this->manifest);

	// Deallocate the strings inside of this
	free(this->file); 
	free(this->root);

	// These are undefined now.
	free(this);
	this = undefined;
}

LmkToken* lmk_parser_eat(LmkParser* this, TokenType expected, const char* errorMessage) {
	LmkToken* token = lmk_vec_next(this->tokens);

	if(is_undefined(token)) {
		return null;
	}

	if(token->type != expected) {
		char buffer[4096];
		sprintf(buffer, "Unexpected token '%s'. Expected %s", token->value, errorMessage);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// You can return the token.
	return token;
}

LmkToken* lmk_parser_peek(LmkParser* this, size_t ahead) {
	if((this->tokens->cursor + ahead) > this->tokens->length) {
		LmkToken* last = this->tokens->raw[this->tokens->length - 1];
		terminate_unexpected_end_of_file(this->file, last->line, last->column);
	}

	return this->tokens->raw[this->tokens->cursor + ahead];
}

inline uint32_t get_matching_operator(TokenType token_type) {
	switch(token_type) {
		case TokenPlus: {
			return LmkAstOp_Addition;
		}
		
		case TokenMinus: {
			return LmkAstOp_Subtract;
		}

		case TokenDivide: {
			return LmkAstOp_Divide;
		}
		
		case TokenDivideFloor: {
			return LmkAstOp_DivideFloor;
		}

		case TokenMultiply: {
			return LmkAstOp_Multiply;
		}
		
		case TokenPow: {
			return LmkAstOp_RaiseToPower;
		}

		case TokenModulus: {
			return LmkAstOp_Modulo;
		}


		// Now... for logical operators.
		case TokenLogicalAnd: {
			return LmkAstOp_ConditionalAnd;
		}

		case TokenLogicalOr: {
			return LmkAstOp_ConditionalOr;
		}

		case TokenLogicalEquals: {
			return LmkAstOp_Equals;
		}

		case TokenLogicalNot: {
			return LmkAstOp_NotEquals;
		}

		case TokenGreater: {
			return LmkAstOp_Greater;
		}

		case TokenGreaterOrEqual: {
			return LmkAstOp_GreaterOrEqual;
		}

		case TokenLesser: {
			return LmkAstOp_Lesser;
		}

		case TokenLesserOrEqual: {
			return LmkAstOp_LesserOrEqual;
		}

		case TokenInstanceOf: {
			return LmkAstOp_InstanceOf;
		}

		case TokenUses: {
			return LmkAstOp_Uses;
		}



		// Now, onto bitwise operation.
		case TokenBitwiseAnd: {
			return LmkAstOp_And;
		}

		case TokenBitwiseLShift: {
			return LmkAstOp_LeftShift;
		}

		case TokenBitwiseOr: {
			return LmkAstOp_Or;
		}

		case TokenBitwiseRShift: {
			return LmkAstOp_RightShift;
		}

		case TokenBitwiseXor: {
			return LmkAstOp_Xor;
		}

		case TokenNot: {
			return LmkAstOp_Not;
		}


		case TokenAs: {
			return LmkAstOp_Typecast;
		}

		case TokenWhenNull: {
			return LmkAstOp_TernaryWhenNull;
		}

		default: {
			return LmkAstOp_None;
		}
	}
}

LmkAst* lmk_parser_parseIncludeStatement(LmkParser* this) {
	lmk_parser_eat(this, TokenInclude, "??");
	return null;
}

LmkAst* lmk_parser_parseSpecificIncludeStatement(LmkParser* this) {
	return null;
}

LmkAst* lmk_parser_parseStatementInNamespace(LmkParser* this, LmkAst* namespace) {
	LmkToken* token = lmk_parser_peek(this, 0);

	if(token->type == TokenFunction) {

	}

	else if(token->type == TokenLet) {

	}

	else {
		lmk_parser_terminateUnexpectedTokenInNamespace(this->file, token);
	}
}

LmkAst* lmk_parser_parse(LmkParser* this, char* id) {
	LmkAst* ast = lmk_ast_init(LmkAstType_Namespace);
	ast->id = str_clone(id);
	ast->alias = str_clone(id);
	ast->dataType = str_clone("$std::internal::__namespace_i");

	LmkToken* token = lmk_parser_peek(this, 0);

	// While this is not the end of the file...
	while(token->type != TokenEof) {
		if(token->type == TokenInclude) {
			lmk_parser_parseIncludeStatement(this);
		}

		else if(token->type == TokenFrom) {
			lmk_parser_parseSpecificIncludeStatement(this);
		}

		else {
			LmkAst* result = lmk_parser_parseStatementInNamespace(this, ast);

			if(is_undefined(result)) {
				__lmkPrintError(__FILE__, "Internal error. A parse result for the lmk_parser_parseStatementInNamespace(LmkParser*) function returned an undefined pointer.", token->line, token->column, true);
			}

			// Append this to the children in the AST>
			lmk_ast_addChild(ast, result);
		}

		// Advance.
		printf("We moved forward.\n");
		token = lmk_parser_peek(this, 0);
	}

	// Eat the trailing EOF token.
	lmk_parser_eat(this, TokenEof, "end of the file");

	// Return the abstract syntax tree.
	return ast;	
}