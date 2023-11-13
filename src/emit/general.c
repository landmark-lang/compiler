#include <lmc/emit.h>

LmkString* lmk_emit_addressOf(LmkAst* ast) {
	char buffer[64];
	memset(buffer, 0, 64);
	snprintf(buffer, 64, "%p", ast);
	return str_clone(buffer);
}

LmkString* lmk_emit_getIdentifier(LmkAst* ast) {
	if(ast->type == AST_Namespace) {
		LmkString* id = lmk_str_cloneString(ast->alias);
		lmk_str_replace(id, str_clone("::"), str_clone("_"));
		return id;
	}

	return null;
} 