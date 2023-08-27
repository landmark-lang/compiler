#include <lmc/parser.h>
#include <lmk/console.h>


LmkAst* lmk_parser_parseFieldDeclaration(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_eat(this, TokenIdentifier, "a valid identifier that denotes the field that is being parsed"); // Look to what is next.
	LmkAst* ast = lmk_ast_init(LmkAstType_VariableDeclaration);
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	return ast;
}