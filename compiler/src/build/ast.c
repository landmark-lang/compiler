#include <lmc/ast.h>
#include <lmk/alloc_tracker.h>
#include <lmc/console.h>

static inline void lmk_terminateDuplicateUseInScope(LmkAst* this, LmkAst* ast) {
	char buffer[1024];
	snprintf(buffer, 1024, "Duplicate use of the identifier '%s' on a symbol in the same scope.", ast->id->raw);
	__lmkPrintError(this->source, buffer, ast->line, ast->column, true);	
}

LmkAst* lmk_ast_init(LmkAstType type, LmkAst* context, uint32_t line, uint32_t column, LmkString* source) {
	LmkAst* ast = lmk_alloc_alloc(__arena, sizeof(LmkAst));
	ast->type = type;
	ast->resolvedType = type;
	ast->line = line;
	ast->column = column;
	ast->source = source;
	ast->context = context;
	ast->id = null;
	ast->flags = ast->scope = 0; // Chained assignments... yay!
	ast->alias = null;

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
			ast->scope = type == AST_FunctionParameter ? ASTScope_Local : 0;
			ast->value.asVariable->type = 0;
			ast->value.asVariable->typeClass = null;
			ast->value.asVariable->typename = null;
		}	break;

		case AST_FunctionAsValue:
		case AST_FunctionDeclaration: {
			ast->value.asFunction = lmk_alloc_alloc(__arena, sizeof(LmkFunction));
			ast->value.asFunction->alias = null;
			ast->value.asFunction->attributes = null;
			ast->value.asFunction->children = lmk_vec_init(TypePointer);
			ast->flags = 0;
			ast->value.asFunction->params = lmk_vec_init(TypePointer);
			ast->value.asFunction->returnType = null;
			ast->value.asFunction->signature = lmk_str_init(null, true);
			ast->value.asFunction->tag = null;
			ast->value.asFunction->template = null;
			ast->value.asFunction->type = ValueType_Concrete;
			ast->value.asFunction->typename = null;
		}	break;

		case AST_Namespace: {
			ast->value.asNamespace = lmk_alloc_alloc(__arena, sizeof(LmkNamespace));
			ast->value.asNamespace->children = lmk_vec_init(TypePointer);
			ast->value.asNamespace->globals = lmk_vec_init(TypePointer);
		}	break;

		default: {
			printf("Cause: %d\n", type);
			__lmkPrintError(source, "Unknown AST type.", line, column, true);
		}	break;
	}

	return ast;
}

void lmk_ast_addChild(LmkAst* this, LmkAst* ast) {
	if(this->type == AST_Namespace) {
		LmkVector* children = ast->type == AST_VariableDeclaration ? this->value.asNamespace->globals : this->value.asNamespace->children;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(lmk_str_equals(child->id, ast->id)) {
				lmk_terminateDuplicateUseInScope(this, ast);
			}
		}

		// Now, we can push.
		lmk_vec_push(children, ast);
	}

	else if(this->type == AST_EnumDeclaration) {
		LmkVector* children = ast->type == AST_EnumVariant ? this->value.asEnum->variants : this->value.asEnum->functions;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(lmk_str_equals(child->id, ast->id)) {
				lmk_terminateDuplicateUseInScope(this, ast);
			}
		}

		// Now, we can push.
		lmk_vec_push(children, ast);
	}
}