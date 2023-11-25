#include <lmc/emit.h>

static inline void lmk_emit_lineIndentation(LmkASTOptimizer* this, LmkString* content, int previous) {
	int indents = previous;

	while(indents > 0) {
		lmk_str_push(content, "\t");
		indents--;
	}
}

static inline void lmk_emit_statementInFunction(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair, int* pIndent) {
	LmkString* content = pair.content;

	//? If this is a variable declaration... let us begin to emit this boy.
	if(ast->type == AST_VariableDeclaration) {
		lmk_emit_variableDeclaration(this, ast, pair);
		
		// Extract its value
		LmkVariable* var = ast->value.asValue;

		//? If this has an initial value, emit it forward.
		if(is_not_undefined(var->initialValue)) {
			lmk_emit_lineIndentation(this, content, *pIndent);
			lmk_str_pushString(content, lmk_emit_getIdentifier(ast));
			lmk_str_push(content, " = ");
			lmk_emit_expression(this, var->initialValue, pair);
			lmk_str_push(content, ";\n");
		}
	}

}

void lmk_emit_expression(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair) {
	LmkString* header = pair.header;
	LmkString* content = pair.content;

	
}

void lmk_emit_functionBody(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair) {
	LmkString* content = pair.content;
	int indentation = 1;

	LmkFunction* fn = ast->value.asFunction;
	Vec(LmkAst*)* children = fn->children;

	// Iterate on each child of this AST.
	for(int i = 0; i < children->length; i++) {
		LmkAst* child = lmk_vec_itemAt(children, i);

		if(i + 1 < children->length) {
			// First, emit the indentation.
			lmk_emit_lineIndentation(this, content, indentation);
		}

		// Emit this statment in function.
		lmk_emit_statementInFunction(this, child, pair, &indentation);
	}
}
