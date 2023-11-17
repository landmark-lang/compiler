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

LmkEmissionPair lmk_emit_typeIdentifier(LmkASTOptimizer* this, LmkAstContext* ast) {
	LmkString* header = lmk_str_init(null, true);
	LmkString* content = lmk_str_init(null, true);

	// Return this emission pair as is.
	return (LmkEmissionPair) {
		.header = header,
		.content = content,
		.filename = null
	};
}

LmkEmissionPair lmk_emit_expression(LmkASTOptimizer* this, LmkAstContext* ast) {
	LmkString* header = lmk_str_init(null, true);
	LmkString* content = lmk_str_init(null, true);

	// Return this emission pair as is.
	return (LmkEmissionPair) {
		.header = header,
		.content = content,
		.filename = null
	};
}
