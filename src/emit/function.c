#include <lmc/emit.h>

static inline void lmk_emit_lineIndentation(LmkASTOptimizer* this, LmkAst* ast, LmkString* content, int previous) {
	int indents = previous;

	while(indents > 0) {
		lmk_str_push(content, "\t");
		indents--;
	}
}

void lmk_emit_expression(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair) {
	LmkString* header = pair.header;
	LmkString* content = pair.content;

	
}

void lmk_emit_functionBody(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair) {
	LmkString* header = pair.header;
	LmkString* content = pair.content;
	int indentation = 1;

	LmkFunction* fn = ast->value.asFunction;
	Vec(LmkAst*)* children = fn->children;

	// Iterate on each child of this AST.
	for(int i = 0; i < children->length; i++) {
		LmkAst* child = lmk_vec_itemAt(children, i);

		if(i + 1 < children->length) {
			// First, emit the indentation.
			lmk_emit_lineIndentation(this, ast, content, indentation);
		}

		// Let us begin to emit this boy.
		if(child->type == AST_VariableDeclaration) {
			lmk_emit_variableDeclaration(this, child, pair);
		}

		// Next, let us try to make sense of this.
	}
}
