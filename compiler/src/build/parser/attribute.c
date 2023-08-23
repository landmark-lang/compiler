#include <lmc/parser.h>
#include <lmk/console.h>

Vec(LmkAst*)* lmk_parser_parseAttributes(LmkParser* this, LmkAst* context) {
	Vec(LmkAst*)* attributes = lmk_vec_init(Pointer);
	attributes->mutable = true;

	return attributes;	
}