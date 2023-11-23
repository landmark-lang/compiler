#include <lmc/emit.h>

void lmk_emit_expression(LmkASTOptimizer* this, LmkAstContext* ast, LmkEmissionPair pair) {
	LmkString* header = pair.header;
	LmkString* content = pair.content;

	
}

void lmk_emit_functionBody(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair) {
	LmkString* header = pair.header;
	LmkString* content = pair.content;

	LmkFunction* fn = ast->value.asFunction;
	Vec(LmkAst*)* children = fn->children;

	// Iterate on each child of this AST.
	for(int i = 0; i < children->length; i++) {
		LmkAst* child = lmk_vec_itemAt(children, i);

		// Let us begin to emit this boy.
		if(child->type == AST_VariableDeclaration) {
			lmk_emit_variableDeclaration(this, child, pair);
		}

		// Next, let us try to make sense of this.
	}
}
