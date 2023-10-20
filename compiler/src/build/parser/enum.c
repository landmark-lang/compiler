#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>

static inline LmkAst* lmk_parser_parseEnumVariant(LmkParser* this, LmkAst* context) {
	// First, eat the identifier for this enum's variant.
	LmkToken* token = lmk_parser_peek(this, 0);

	// Build the AST.
	LmkAst* ast = lmk_ast_init(AST_VariableDeclaration, context, token->line, token->column, context->source);
	ast->flags = ASTFlag_Static | ASTFlag_Final;
	ast->scope |= ASTScope_Public;
	ast->symbolType = ASTSymbol_Literal;

	// Keep the variable known since its something useful
	LmkVariable* var = ast->value.asValue;
	var->type = ValueType_Concrete;
	var->typeClass = context;
	var->typename = context->alias;

	// Now... eat the identifier again.
	token = lmk_parser_eat(this, TokenIdentifier, "an identifier unique to this enum variant that denotes its name");

	// Set up the information about this AST
	ast->id = token->value;
	lmk_parser_setAliasFromContext(this, context, ast);

	// This works fine.
	lmk_table_insert(__compiler->symbolTable, ast->alias, TypeString, (LmkMapValue) {.as_ref = ast->alias});

	// Return the AST.
	return ast;
}

LmkAst* lmk_parser_parseEnumDeclaration(LmkParser* this, LmkAst* context) {
	// First, eat the enum token.
	lmk_parser_eat(this, TokenEnum, "First, eat the enum token.");

	// Second, check out what comes next.
	LmkToken* token = lmk_parser_eat(this, TokenIdentifier, "a unique identifier that denotes the name of this enum");

	// Yeah, this is fine.
	LmkAst* ast = lmk_ast_init(AST_EnumDeclaration, context, token->line, token->column, context->source);

	// Set the ID and column
	ast->id = token->value;
	lmk_parser_setAliasFromContext(this, context, ast);

	// Eat up the left parenthesis for this enum's declaration
	lmk_parser_eat(this, TokenLBrace, "an opening brace '{' to start up the body of this enum declaration");

	// Now advance the token forward.
	token = lmk_parser_peek(this, 0);

	// This is a problem
	while(token->type != TokenRBrace) {
		// Add the next variant we parse to this 
		lmk_ast_addChild(ast, lmk_parser_parseEnumBody(this, ast));

		// Then advance the parser forward.
		token = lmk_parser_peek(this, 0);

		// If we come across a comma, consume it and then restore state with it.
		if(token->type != TokenRBrace) {
			lmk_parser_eat(this, TokenComma, "comma while parsing enum declaration");
			token = lmk_parser_peek(this, 0);
		}
	}

	// Eat up the right parenthesis for this enum's declaration 
	lmk_parser_eat(this, TokenRBrace, "an opening brace '}' to end the body of this enum declaration");

	// Add this to the symbol table.
	lmk_table_insert(__compiler->symbolTable, ast->alias, TypeString, (LmkMapValue) {.as_ref = ast->alias});

	// Return this enum after building it.
	return ast;
}

LmkAst* lmk_parser_parseEnumBody(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast = null;

	if(token->type == TokenAnnotation) {
		Vec(LmkAst*)* attributes = lmk_parser_parseAttributeReference(this, context);
		ast = lmk_parser_parseFunctionDeclaration(this, context);
		ast->attributes = attributes;
	}

	else if(token->type == TokenScopeNamespace) {
		int scope = 0;

		// If this is a scope modifier...
		lmk_parser_eat(this, TokenScopeNamespace, "eating scope for enum element");

		// This is internal, right?
		if(str_equals(token->value, "internal")) {
			scope |= ASTScope_Internal;
		}

		else {
			scope |= ASTScope_Declared;
		}

		// Then we do this.
		ast = lmk_parser_parseEnumBody(this, context);

		// Append this to where we need to put it.
		ast->scope |= scope;
	}

	else if(token->type == TokenIdentifier) {
		ast = lmk_parser_parseEnumVariant(this, context);
	}

	else {
		ast = lmk_parser_parseFunctionDeclaration(this, context);
	}

	return ast;
}