#include <lmc/parser.h>
#include <lmk/console.h>

Vec(LmkAst*)* lmk_parser_parseAttributes(LmkParser* this, LmkAst* context) {
	Vec(LmkAst*)* attributes = lmk_vec_init(Pointer);
	attributes->mutable = true;

	return attributes;	
}

LmkAst* lmk_parser_parseAttributeDeclaration(LmkParser* this, LmkAst* context) {
	lmk_parser_eat(this, TokenAttribute, "failed to eat 'attr' in declaration of an attribute.");	
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast = lmk_ast_init(LmkAstType_AttributeDefinition);
	return ast;
}