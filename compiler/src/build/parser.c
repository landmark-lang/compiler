#include <lmc/parser.h>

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

LmkAst* lmk_parser_parse(LmkParser* this, char* id) {
	LmkAst* ast = lmk_ast_init(LmkAstType_Namespace);

	// Return the abstract syntax tree.
	return ast;	
}