#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>
#include <lmk/alloc_tracker.h>

LmkFunctionId* lmk_parser_parseFunctionId(LmkParser* this, LmkAst* context) {
	LmkFunctionId* fnId = lmk_alloc_alloc(__arena, sizeof(LmkFunctionId));

	// Next, we should try doing something interesting.
	

	return fnId;
}

LmkAst* lmk_parser_getClassDeclaration(LmkParser* this, LmkAst* context, LmkString* id) {

}

LmkAst* lmk_parser_parserTypeIdentifier(LmkParser* this, LmkAst* context) {

}

LmkAst* lmk_parser_getFunctionById(LmkParser* this, LmkFunctionId* fnId) {

}