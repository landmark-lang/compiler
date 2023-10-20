#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>

// Eat the modifiers here.
static inline
LmkModifiers lmk_parser_eatModifiers(LmkParser* this) {
	LmkToken* token = lmk_parser_peek(this, 0);
	uint32_t flags = 0;
	uint32_t scope = 0;

	// Eat this guy right up.
	forever {
		// First, check out namespace level access-level specifiers
		if(token->type == TokenScopeNamespace) {
			// If the scope has already been set.
			if(scope) {
				__lmkPrintError(this->file, "Duplicate use of access level modifier at the namespace context.", token->line, token->column, true);
			}

			// Since we have not found anything yet...
			if(str_equals(token->value, "internal")) {
				scope |= ASTScope_Internal;
			}

			else {
				scope |= ASTScope_Declared;
			}
		}

		// If this is the unsafe tokens.
		else if(token->type == TokenUnsafe) {
			if(flags & ASTFlag_Unsafe) {
				__lmkPrintError(this->file, "As convenient as an unsafe unsafe symbol would sound, well, it does not exist... yet. 👀", token->line, token->column, true);
			}

			flags |= ASTFlag_Unsafe;
		}

		// If this is the foreign token.
		else if(token->type == TokenExternal) {
			if(flags & ASTFlag_External) {
				__lmkPrintError(this->file, "As convenient as an foreign foreign symbol would sound, well, it does not exist... yet. 👀", token->line, token->column, true);
			}

			flags |= ASTFlag_External;
		}

		// Destroy the loop
		else {
			// End the loop.
			break;
		}

		//* If you made it this far, eat the token.
		lmk_parser_eat(this, token->type, "???");
		token = lmk_parser_peek(this, 0);
	}

	// Since this is something in a namespace, it has to be static.
	flags |= ASTFlag_Static;

	return (LmkModifiers) {
		.flags = flags,
		.scope = scope,
	};
}

static inline
void lmk_parser_terminateUnexpectedTokenInNamespace(char* path, LmkToken* token) {
	char buffer[1024];
	snprintf(buffer, 1024, "Unexpected token '%s' in a namespace body. Expected a function, class, enum, base, attribute, or variable declaration; a base implementation; or an include type statement.", lmk_str_toCString(token->value));
	__lmkPrintError(str_clone(path), buffer, token->line, token->column, true);
}

LmkAst* lmk_parse_statementInNamespace(LmkParser* this, LmkAst* context) {
	LmkModifiers modifiers = lmk_parser_eatModifiers(this);
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast = null;

	if(token->type == TokenAttribute) {
		// Eat the attributes.
		ast = lmk_parser_parseAttributeDeclaration(this, context);
	}

	else if(token->type == TokenBase) {
		ast = lmk_parser_parseBaseDeclaration(this, context);
	}

	else if(token->type == TokenClass) {
		ast = lmk_parser_parseClassDeclaration(this, context);
	}

	else if(token->type == TokenEnum) {
		ast = lmk_parser_parseEnumDeclaration(this, context);
	}

	else if(token->type == TokenFunction) {
		ast = lmk_parser_parseFunctionDeclaration(this, context);
	}

	else if(token->type == TokenLet) {
		ast = lmk_parser_parseVariableDeclaration(this, context);
	}

	else if(token->type == TokenAnnotation) {
		Vec(LmkAst*)* attributes = lmk_parser_parseAttributeReference(this, context);
		ast = lmk_parse_statementInNamespace(this, context);
		ast->attributes = attributes;
	}

	else {
		lmk_parser_terminateUnexpectedTokenInNamespace(this->file->raw, token);
	}

	//? If this is not undefined... move along.
	if(is_not_undefined(ast)) {
		ast->scope |= modifiers.scope;
		ast->flags |= modifiers.flags;
	}

	// Return this AST.
	return ast;
}
