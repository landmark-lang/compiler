#include <lmc/parser.h>
#include <lmk/console.h>


LmkAst* lmk_parser_parseBaseDeclaration(LmkParser* this, LmkAst* context) {
	lmk_parser_eat(this, TokenBase, "?? Failed to eat `base` keyword in itself ??"); 
	LmkToken* token = lmk_parser_eat(this, TokenIdentifier, "a valid identifier that denotes the name of this base that is being declared"); // Look to what is next.

	LmkAst* ast = lmk_ast_init(LmkAstType_BaseDefinition);
	ast->line = token->line;
	ast->column = token->column;
	ast->children = lmk_vec_init(Pointer);
	ast->children->mutable = true; // This should be editable.
	ast->id = token->value;
	ast->mutable = false;

	// Set the alias of this base
	lmk_setAliasFromContext(this, context, ast);
	ast->typeClass = ast; // This is this one in and of itself.
	ast->dataType = ast->alias;
	ast->typeName = str_clone(lmk_getTypeName(this, str_clone("object_i")));

	// Look to what is next...
	token = lmk_parser_peek(this, 0);

	// If this is a template type...
	if(token->type == TokenLesser) {
		ast->template = lmk_parser_parseTemplateDeclaration(this, context);
		token = lmk_parser_peek(this, 0); // GO ahead one more time
	}

	// If this lacks its own body...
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


			// Then... look ahead.
			token = lmk_parser_peek(this, 0);
		}


		// After everything eat the closing curly brace
		lmk_parser_eat(this, TokenRBrace, "a right curly brace '}' to mark the end of the body of this base declaration");
	}

	return ast;
}