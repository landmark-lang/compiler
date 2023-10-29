#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/optimize.h>

static inline void lmk_opt_optimizeExpressionUnit(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {

}

static inline void lmk_opt_optimizeAssignmentExpression(LmkASTOptimizer* this, LmkParser* parser, LmkExpression* expr) {
	if(expr->op == ASTOp_InlineAssign) {
		return; // We do nothing.
	}
}

void lmk_opt_optimizeObjectReference(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {

}

void lmk_opt_optimizeStaticReference(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {

}

LmkAstContext* lmk_opt_optimizeNamespace(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// Print this result.
	LmkAstContext* result = lmk_context_init();

	// Initialize the context fields.
	result->functions = lmk_vec_init(TypePointer);
	result->types = lmk_vec_init(TypePointer);
	result->values = lmk_vec_init(TypePointer);

	// Let us iterate on each 
	for(int i = 0; i < ast->value.asNamespace->children->length; i++) {
		// This is it.
		LmkAst* current = lmk_vec_itemAt(ast->value.asNamespace->children, i);

		//? If this is a class...
		if(current->type == AST_ClassDeclaration) {
			lmk_vec_push(result->types, lmk_opt_optimizeClass(this, parser, current));
		}

		//? If this is an attribute declaration
		else if(current->type == AST_AttributeDeclaration) {
			lmk_vec_push(result->types, lmk_opt_optimizeAttribute(this, parser, current));
		}

		//? If this is a base declaration
		else if(current->type == AST_BaseDeclaration) {
			lmk_vec_push(result->types, lmk_opt_optimizeBase(this, parser, current));
		}

		//? If this is an enum declaration
		else if(current->type == AST_EnumDeclaration) {
			lmk_vec_push(result->types, lmk_opt_optimizeEnum(this, parser, current));
		}

		//? If this is a function declaration
		else if(current->type == AST_FunctionDeclaration) {
			lmk_vec_push(result->functions, lmk_opt_optimizeFunction(this, parser, current));
		}

		//? Print out the variable declaration
		else if(current->type == AST_VariableDeclaration) {
			lmk_vec_push(result->values, lmk_opt_optimizeVariableDeclaration(this, parser, current));
		}

		//? If this is an import skip it.
		else if(current->type == AST_Namespace) {}

		//? Address this unexpected development.
		else {
			printf("\nCause: %d\n", current->type);
			__lmkPrintError(current->source, "Unexpected symbol inside a namespace.", current->line, current->column, true);
		}
	}

	// This is fair.
	return result;
}

void lmk_opt_optimizeExpression(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	//? If this is not an expression but an expression unit...
	if(ast->type != AST_Expression) {
		lmk_opt_optimizeExpressionUnit(this, parser, ast); 
		return; //! Finish here and end.
	}

	LmkExpression* expression = ast->value.asExpression;

	//? If this expression is an inline assignment.
	if((expression->op & ASTOp_InlineAssign) == ASTOp_InlineAssign) {
		// Optimize the left hand side.
		lmk_opt_optimizeExpressionUnit(this, parser, expression->lhs);

		// Now... optimize the right hand side.
		lmk_opt_optimizeExpression(this, parser, expression->rhs);

		// Now... it's time to do what is required of us for this assignment tye.
		lmk_opt_optimizeAssignmentExpression(this, parser, expression);
	}

	//? This is fair.
	else if(is_undefined(expression->typename)) {
		printf("\nUninitialized expression from %s at [%d, %d] as (%d)", ast->source->raw, ast->line, ast->column, expression->op);
	}

	// TODO: Validate that the left and right hand sides are what we expect to see.
}

LmkAst* lmk_opt_optimizeVariableDeclaration(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {

	// Return it back.
	return ast;
}
