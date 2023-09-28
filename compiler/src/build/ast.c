#include <lmc/ast.h>
#include <lmk/alloc_tracker.h>
#include <lmc/console.h>

LmkAst* lmk_ast_init(LmkAstType type, LmkAst* context, uint32_t line, uint32_t column, LmkString* source) {
	LmkAst* ast = lmk_alloc_alloc(__arena, sizeof(LmkAst));
	ast->type = type;
	ast->resolvedType = type;
	ast->line = line;
	ast->column = column;
	ast->source = source;
	ast->context = context;
	ast->id = null;

	switch(type) {
		case AST_Annotation:
		case AST_FunctionCall: {
			ast->value.asFunctionCall = lmk_alloc_alloc(__arena, sizeof(LmkFunctionCall));
			ast->value.asFunctionCall->params = lmk_vec_init(TypePointer);
			ast->value.asFunctionCall->parent = null;
			ast->value.asFunctionCall->returnType = null;
			ast->value.asFunctionCall->template = null;
			ast->value.asFunctionCall->typename = null;
		}	break;

		case AST_FunctionParameter:
		case AST_VariableDeclaration: {
			ast->value.asVariable = lmk_alloc_alloc(__arena, sizeof(LmkVariable));
			ast->value.asVariable->alias = null;
			ast->value.asVariable->flags = type == AST_FunctionParameter ? ASTScope_Local : 0;
			ast->value.asVariable->type = 0;
			ast->value.asVariable->typeClass = null;
			ast->value.asVariable->typename = null;
		}	break;

		case AST_FunctionAsValue:
		case AST_FunctionDeclaration: {
			ast->value.asFunction = lmk_alloc_alloc(__arena, sizeof(LmkFunction));
		}	break;

		default: {
			printf("Cause: %d\n", type);
			__lmkPrintError(source->raw, "Unknown AST type.", line, column, true);
		}	break;
	}

	return ast;
}