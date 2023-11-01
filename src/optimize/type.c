#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/optimize.h>

LmkAstContext* lmk_opt_optimizeAttribute(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	LmkAstContext* result = lmk_context_init();
	result->functions = lmk_vec_init(TypePointer);

	Vec(LmkAst*)* children = ast->value.children; // Get the children here.

	for(int i = 0; i < children->length; i++) {
		// Get the item at this index here.
		LmkAst* current = lmk_vec_itemAt(children, i);

		// This is fair enough.
		lmk_vec_push(result->functions, lmk_opt_optimizeFunction(this, parser, current));
	}

	return result;
}

LmkAstContext* lmk_opt_optimizeBase(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {

}

LmkAstContext* lmk_opt_optimizeClass(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {

}

LmkAstContext* lmk_opt_optimizeEnum(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {

}
