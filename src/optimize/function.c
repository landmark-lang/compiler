#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/optimize.h>

static inline void lmk_opt_optimizeDirective(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {

}

static inline void lmk_opt_optimizeStatement(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	//? If this is a conditional control structure...
	if(ast->resolvedType == AST_If || ast->resolvedType == AST_When || ast->resolvedType == AST_While) {
		// Fetch the conditional expression.
		LmkIf* conditional = ast->value.asIf;

		// Optimize the condition first.
		lmk_opt_optimizeExpression(this, parser, conditional->condition);

		// These are our children.
		for(int i = 0; i < conditional->children->length; i++) {
			// Get the single expression in here.
			LmkAst* child = lmk_vec_itemAt(conditional->children, i);

			// After that, we optimize it.
			lmk_opt_optimizeStatement(this, parser, child);
		}

		// If this has an else branch...
		if(is_not_undefined(conditional->elseBranch)) {
			lmk_opt_optimizeStatement(this, parser, conditional->elseBranch);
		}
	}

	//? If this is an unconditional control structure...
	else if(ast->resolvedType == AST_Else || ast->resolvedType == AST_When || ast->resolvedType == AST_Forever || ast->resolvedType == AST_While) {
		// These are our children.
		for(int i = 0; i < ast->value.children->length; i++) {
			// Get the single expression in here.
			LmkAst* child = lmk_vec_itemAt(ast->value.children, i);

			// After that, we optimize it.
			lmk_opt_optimizeStatement(this, parser, child);
		}
	}

	//? If this is a variable declaration..
	else if(ast->resolvedType == AST_VariableDeclaration) {
		lmk_opt_optimizeVariableDeclaration(this, parser, ast);
	}

	//? If this is a directive...
	else if(ast->resolvedType == AST_Directive) {
		lmk_opt_optimizeDirective(this, parser, ast);
	}

	//? If this is an expression...
	else if (ast->resolvedType == AST_Expression) {
		lmk_opt_optimizeExpression(this, parser, ast);
	}

	//? If this is an object reference...
	else if(ast->resolvedType == AST_ObjectReference) {
		lmk_opt_optimizeObjectReference(this, parser, ast);
	}

	//? If this is a static reference...
	else if(ast->resolvedType == AST_StaticReference) {
		lmk_opt_optimizeStaticReference(this, parser, ast);
	}

	//? If this is a function call...
	else if(ast->resolvedType == AST_FunctionCall) {
		lmk_opt_optimizeFunctionCall(this, parser, ast);
	}

	//? If this is something else....
	else {
		__lmkPrintError(ast->source, "Unexpected expression.", ast->line, ast->column, true);
	}
}

void lmk_opt_optimizeFunctionCall(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {

}

LmkAst* lmk_opt_optimizeFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	LmkFunction* function = ast->value.asFunction;

	//? For each item in this function.
	for(int i = 0; i < function->children->length; i++) {
		//* The current item.
		LmkAst* item = lmk_vec_itemAt(function->children, i);

		//* Optimize this statement.
		lmk_opt_optimizeStatement(this, parser, item);
	}

	// Still return the AST since it is technically what we are optimizing for.
	return ast;
}