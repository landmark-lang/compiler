#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>

void lmk_parser_terminateUnexpectedTokenInNamespace(char* path, LmkToken* token) {
	char buffer[1024];
	snprintf(buffer, 1024, "Unexpected token '%s' in a namespace body. Expected a function, class, enum, base, attribute, or variable declaration; a base implementation; or an include type statement.", lmk_str_toCString(token->value));
	__lmkPrintError(str_clone(path), buffer, token->line, token->column, true);
}

LmkAst* lmk_parse_statementInNamespace(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast = null;

	if(token->type == TokenFunction) {

	}

	else {
		lmk_parser_terminateUnexpectedTokenInNamespace(this->file->raw, token);
	}

	return ast;
}
