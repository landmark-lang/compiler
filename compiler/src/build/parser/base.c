#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>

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
			if(scope & ASTScope_Internal || scope & ASTScope_Declared) {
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

		else if(token->type == TokenScopeClass) {
			if(scope & ASTScope_Exclusive || scope & ASTScope_Classified || scope & ASTScope_Public) {
				__lmkPrintError(this->file, "Duplicate use of access level modifier at the type context.", token->line, token->column, true);
			}

			if(str_equals(token->value, "public")) {
				scope |= ASTScope_Public;
			}

			else if(str_equals(token->value, "exclusive")) {
				scope |= ASTScope_Exclusive;
			}

			else {
				scope |= ASTScope_Classified;
			}
		}

		else if(token->type == TokenStatic) {
			if(flags & ASTFlag_Static) {
				__lmkPrintError(this->file, "As... okay, a static static symbol probably would never be nice at any context. I don't know.", token->line, token->column, true);
			}

			flags |= ASTFlag_Static;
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

	//? If this had no class-level access specifiers.
	if(!(scope & ASTScope_Exclusive || scope & ASTScope_Classified || scope & ASTScope_Public)) {
		scope |= ASTScope_Exclusive;
	}

	//* Return the modifiers.
	return (LmkModifiers) {
		.flags = flags,
		.scope = scope,
	};
}

LmkAst* lmk_parser_parseBaseDeclaration(LmkParser* this, LmkAst* context) {
	// First, eat the class token.
	lmk_parser_eat(this, TokenBase, "the `base` token to signify the start of the declaration of a base");

	// Second, declare the AST.
	LmkToken* token = lmk_parser_eat(this, TokenIdentifier, "a valid identifier that denotes the name of this base that is being declared");

	// Now... let us check this identifier to see if it is a reserved word and this declaration was not made inside the base namespace.
	if(!str_equals(context->alias, "std::lmk::base") && str_equals_any(token->value, (char*[]) {
		"Nullable",
		"InlinedInitialize",
		"Assignable",
		"Box",
		"Stream",
		"Runnable",
		"ObjectLifecycle",
		"Pointer",
		"Map",
		"KeyPair",
		"array",
		"boolean",
		"any",
		"float",
		"char",
		"long",
		"very_long",
		"very_precise",
		"byte",
		"int",
		"string",
		"Function",
		"Variable",
		"Type",
		"tuple",
		"fn",
	}, 25)) {
		char buffer[1024];
		snprintf(buffer, 1024, "Illegal identifier. The identifier '%s' is reserved for a Landmark type and is not allowed for use by a user-level app or library.", token->value->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Now... this is fine.
	LmkAst* ast = lmk_ast_init(AST_BaseDeclaration, context, token->line, token->column, context->source);
	ast->id = lmk_str_cloneString(token->value);
	lmk_parser_setAliasFromContext(this, context, ast); // Set the alias of this class.

	//* The tag of this class is the value we see next.
	ast->value.asBase->tag = token->value;

	// This is fair enough.
	// Look to what is next...
	token = lmk_parser_peek(this, 0);

	//* If this is a template type...
	if(token->type == TokenLesser) {
		ast->value.asBase->template = lmk_parser_parseTemplateDeclaration(this, context);
		lmk_str_pushString(ast->alias, ast->value.asBase->template->value);
		token = lmk_parser_peek(this, 0); // GO ahead one more time
	}

	else {
		//* If this has no templates, go ahead and put this in the symbol table.
		lmk_table_insert(__compiler->symbolTable, ast->alias, TypeString, (LmkMapValue) {.as_ref = ast->alias});
	}

	// Next, parse the body of this base.
	if(token->type == TokenSemicolon) {
		lmk_parser_eat(this, TokenSemicolon, "Huh... could not eat the semicolon when declaring a base. How strange.");
	}

	// Then we expect to see an opening brace
	else {
		// First eat the opening brace...
		lmk_parser_eat(this, TokenLBrace, "a left curly brace '{' to mark the start of the body of this base");
		token = lmk_parser_peek(this, 0); // Advance like this.

		// While this is not at the end
		while(token->type != TokenRBrace) {
			LmkAst* statement = lmk_parser_parseBaseBody(this, ast); // First, parse this statement

			// Add this statement to this guy.
			lmk_ast_addChild(ast, statement);

			// Then... look ahead.
			token = lmk_parser_peek(this, 0);
		}

		// After everything eat the closing curly brace
		lmk_parser_eat(this, TokenRBrace, "a right curly brace '}' to mark the end of the body of this base declaration");
	}

	// Next, return the AST.
	return ast;
}

LmkAst* lmk_parser_parseBaseBody(LmkParser* this, LmkAst* context) {
	LmkModifiers modifiers = lmk_parser_eatModifiers(this);
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast = null;

	if(token->type == TokenAnnotation) {
		Vec(LmkAst*)* attributes = lmk_parser_parseAttributeReference(this, context);
		ast = lmk_parser_parseClassBody(this, context);
		ast->attributes = attributes;
	}

	else {
		ast = lmk_parser_parseFunctionDeclaration(this, context);
	}

	// Now, add the necessary information.
	ast->flags |= modifiers.flags;
	ast->scope |= modifiers.scope;

	return ast;
}

LmkAst* lmk_parser_parseBaseImplementation(LmkParser* this, LmkAst* context) {
	return null;
}