#include <lmc/parser.h>
#include <lmk/console.h>
#include <lmc/build.h>

LmkAst* lmk_parseEnumVariant(LmkParser* this, LmkAst* context) {
	// First, eat the identifier for this enum's variant.
	LmkToken* token = lmk_parser_peek(this, 0);

	// Build the AST.
	LmkAst* ast = lmk_ast_init(LmkAstType_EnumVariant);

	
	// Terminate this
	if(lmk_isDeclaredInScope(context, ast->id)) {
		lmk_terminateAlreadyDeclaredInScope(this, ast);
	}

	// If this is a scope modifier...
	if(token->type == TokenScopeNamespace) {
		lmk_parser_eat(this, TokenScopeNamespace, "eating scope for enum variant");

		// This is internal, right?
		if(str_equals(token->value, "internal")) {
			ast->scope = LmkAstScope_Internal;
		}

		else {
			ast->scope = LmkAstScope_Declared;
		}

		// Move the token forward afterwards.
		token = lmk_parser_peek(this, 0);
	}

	else {
		ast->scope = context->scope;
	}

	// Now... eat the identifier again.
	token = lmk_parser_eat(this, TokenIdentifier, "an identifier unique to this enum variant that denotes its name");

	// Now assign other attributes to the AST.
	ast->line = token->line;
	ast->column = token->column;
	ast->typeClass = context;
	ast->context = context;
	ast->dataType = context->alias;
	ast->typeName = context->alias;
	ast->index = context->variables++;
	ast->mutable = false;
	ast->flags = LmkAstFlag_Static | LmkAstFlag_Final;
	ast->scope |= LmkAstScope_Public; // Yeah, that does the trick.

	// Set up the information about this AST
	ast->id = token->value;
	lmk_setAliasFromContext(this, context, ast);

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
	LmkAst* ast = lmk_ast_init(LmkAstType_EnumDeclaration);
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	ast->context = context;
	ast->children = lmk_vec_init(TypePointer);
	ast->children->mutable = true;
	ast->typeClass = ast;
	ast->symbolType = LmkSymbolType_Enum;

	// Set the ID and column
	ast->id = token->value;
	lmk_setAliasFromContext(this, context, ast);

	// This is fair.
	if(lmk_isDeclaredInScope(context, ast->id)) {
		lmk_terminateAlreadyDeclaredInScope(this, ast);
	}

	// Eat up the left parenthesis for this enum's declaration
	lmk_parser_eat(this, TokenLBrace, "an opening brace '{' to start up the body of this enum declaration");

	// Now advance the token forward.
	token = lmk_parser_peek(this, 0);

	// This is a problem
	while(token->type != TokenRBrace) {
		// Add the next variant we parse to this 
		lmk_ast_addChild(ast, lmk_parseEnumVariant(this, ast));

		// Then advance the parser forward.
		token = lmk_parser_peek(this, 0);

		// If we come across a comma, consume it and then restore state with it.
		if(token->type == TokenComma) {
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