#include <lmc/ast.h>
#include <lmk/alloc_tracker.h>
#include <lmc/console.h>
#include <lmk/lmia.h>
#include <lmc/build.h>
#include <lmc/parser.h>

static inline void lmk_terminateDuplicateUseInScope(LmkAst* this, LmkAst* ast) {
	char buffer[1024];
	snprintf(buffer, 1024, "Duplicate use of the identifier '%s' on a symbol in the same scope.", ast->id->raw);
	__lmkPrintError(this->source, buffer, ast->line, ast->column, true);	
}


/// @since 0.0.1
/// @brief Internal helper function used to check whther an AST qualifies as a valid and invocable function.
/// FIXME: Introduce a patch that adds support for generics.
/// TODO: In its current state this would completely fall apart when generics are even slightly introduced. Fix this.
static LmkAst* lmk_ast_functionEquals(LmkAst* this, LmkFunctionId* fnId) {	
	//! We are considering two cases here: 
	//! 1) When the function we are looking for was declared as a function
	//! 2) When the function we are looking for was declared as a variable.

	//! Case number 2	
	if(
		this->resolvedType == AST_VariableDeclaration 
		&& this->value.asValue->type == ValueType_Functional
	) {
		//* If the typeClass matches the signature, then we fly.
		if(
			lmk_str_equals(fnId->signature, this->value.asValue->typeClass->alias) && 
			lmk_str_equals(fnId->tag, this->id)
		) {
			return this;
		}
	}

	//! Case number 1
	if(this->resolvedType == AST_FunctionDeclaration && is_not_undefined(this->id)) {
		//? If this is a match.
		if(lmk_str_equals(fnId->full, this->id)) {
			return this;
		}

		//? If the tags match, then this is probably the same function BUT... they didn't match...
		//? the logical assertion would be that this is a function call that makes a generic substitution.
		if(lmk_str_equals(fnId->tag, this->value.asFunction->tag)) {
			return lmk_parser_substituteTypeTemplate(__compiler->parser, this->context, this, fnId->template);
		}
	}

	// Return false.
	return false;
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
	ast->attributes = null;
	ast->flags = ast->scope = 0; // Chained assignments... yay!
	ast->alias = null;
	ast->symbolType = 0;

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

		case AST_Expression:
		case AST_StaticReference:
		case AST_ObjectReference: {
			ast->value.asExpression = lmk_alloc_alloc(__arena, sizeof(LmkExpression));
			ast->value.asExpression->lhs = null;
			ast->value.asExpression->rhs = null;
			ast->value.asExpression->op = 0;
			ast->value.asExpression->type = ValueType_Concrete;
			ast->value.asExpression->typeClass = null;
			ast->value.asExpression->typename = null;
		}	break;

		case AST_BooleanLiteral:
		case AST_FloatLiteral:
		case AST_NullLiteral:
		case AST_StringLiteral:
		case AST_IntLiteral:
		case AST_LongLiteral: {
			ast->symbolType = ASTSymbol_Literal;
		}

		case AST_VariableDeclaration: {
			ast->value.asValue = lmk_alloc_alloc(__arena, sizeof(LmkVariable));
			ast->scope = 0;
			ast->value.asValue->type = 0;
			ast->value.asValue->location = 0;
			ast->value.asValue->typeClass = null;
			ast->value.asValue->locker = null;
			ast->value.asValue->typename = null;
		}	break;

		case AST_GenericType: {
			ast->value.asGenericType = lmk_alloc_alloc(__arena, sizeof(LmkGenericType));
			ast->value.asGenericType->disallow = false;
			ast->value.asGenericType->filters = null;
		}	break;

		case AST_Identifier: {
			ast->value.tagged = null;
		}	break;

		case AST_FunctionDeclaration: {
			ast->value.asFunction = lmk_alloc_alloc(__arena, sizeof(LmkFunction));
			ast->value.asFunction->children = lmk_vec_init(TypePointer);
			ast->value.asFunction->locals = 0;
			ast->value.asFunction->params = lmk_vec_init(TypePointer);
			ast->value.asFunction->returnType = null;
			ast->value.asFunction->signature = lmk_str_init("fn", true);
			ast->value.asFunction->tag = null;
			ast->value.asFunction->template = null;
			ast->value.asFunction->type = ValueType_Concrete;
			ast->value.asFunction->typename = null;
		}	break;

		case AST_BaseDeclaration: {
			ast->value.asBase = lmk_alloc_alloc(__arena, sizeof(LmkBase));
			ast->value.asBase->functions = lmk_vec_init(TypePointer);
			ast->value.asBase->template = null;
			ast->value.asBase->tag = null;
		}	break;

		case AST_ClassDeclaration: {
			ast->value.asClass = lmk_alloc_alloc(__arena, sizeof(LmkClass));
			ast->value.asClass->children = lmk_vec_init(TypePointer);
			ast->value.asClass->dependencies = null;
			ast->value.asClass->fields = 0;
			ast->value.asClass->template = null;
			ast->value.asClass->original = ast;
		}	break;

		case AST_FunctionalType: {
			ast->value.asFunctionalType = lmk_alloc_alloc(__arena, sizeof(LmkFunctionalType));
			ast->value.asFunctionalType->flags = 0;
			ast->value.asFunctionalType->signature = lmk_str_init("fn", true);
			ast->value.asFunctionalType->params = lmk_vec_init(TypePointer);
		}	break;

		case AST_If:
		case AST_While:
		case AST_When: {
			ast->value.asIf = lmk_alloc_alloc(__arena, sizeof(LmkIf));
			ast->value.asIf->children = lmk_vec_init(TypePointer);
			ast->value.asIf->elseBranch = null;
			ast->value.asIf->condition = null;
		}	break;

		case AST_Else:
		case AST_Forever: 
		case AST_TupleLiteral:
		case AST_TupleType: {
			ast->alias = lmk_str_init(null, true);
			ast->value.children = lmk_vec_init(TypePointer);
		}	break;

		case AST_EnumDeclaration: {
			ast->value.asEnum = lmk_alloc_alloc(__arena, sizeof(LmkEnum));
			ast->value.asEnum->variants = 0;
			ast->value.asEnum->children = lmk_vec_init(TypePointer);
		}	break;

		case AST_Namespace: {
			ast->value.asNamespace = lmk_alloc_alloc(__arena, sizeof(LmkNamespace));
			ast->value.asNamespace->children = lmk_vec_init(TypePointer);
			ast->value.asNamespace->globals = 0;
		}	break;

		case AST_Directive: {
			ast->value.asDirective = lmk_alloc_alloc(__arena, sizeof(LmkDirective));
			ast->value.asDirective->arg1 = null;
			ast->value.asDirective->arg2 = null;
			ast->value.asDirective->dir = ASTDirective_None;
		}	break;

		default: {
			printf("Cause: %d\n", type);
			__lmkPrintError(source, "Unknown AST type.", line, column, true);
		}	break;
	}

	return ast;
}

LmkAst* lmk_ast_getParentFunction(LmkAst* this) {
	LmkAst* ast = this;

	while(is_not_undefined(ast) && ast->type != AST_FunctionDeclaration)
		ast = ast->context; // Just move upward.

	// Return whatever we have here.
	return ast;
}

LmkAst* lmk_ast_getChild(LmkAst* this, LmkString* id, boolean recursive) {
	if(is_undefined(this)) {
		return null;
	}

	if(this->type == AST_Namespace) {
		LmkVector* children = this->value.asNamespace->children;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(lmk_str_equals(child->id, id)) {
				children->cursor = 0;
				return child;
			}
		}
	}

	else if(this->type == AST_BaseDeclaration) {
		LmkVector* children = this->value.asBase->functions;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(lmk_str_equals(child->id, id)) {
				children->cursor = 0;
				return child;
			}
		}
	}

	else if(this->type == AST_ClassDeclaration) {
		LmkVector* children = this->value.asClass->children;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(lmk_str_equals(child->id, id)) {
				children->cursor = 0;
				return child;
			}
		}
	}

	else if(this->type == AST_EnumDeclaration) {
		LmkVector* children = this->value.asEnum->children;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(lmk_str_equals(child->id, id)) {
				children->cursor = 0;
				return child;
			}
		}
	}

	else if(this->type == AST_FunctionDeclaration) {
		LmkVector* children = this->value.asFunction->children;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(lmk_str_equals(child->id, id)) {
				children->cursor = 0;
				return child;
			}
		}

		//* Move the children to the function parameters
		children = this->value.asFunction->params;

		//* Now, look through all function parameters.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(lmk_str_equals(child->id, id)) {
				children->cursor = 0;
				return child;
			}
		}
	}

	else if(this->type == AST_If || this->type == AST_When || this->type == AST_While) {
		// This is fair.
		LmkVector* children = this->value.asIf->children;

		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(lmk_str_equals(child->id, id)) {
				children->cursor = 0;
				return child;
			}
		}
	}

	else {
		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(this->value.children); is_not_undefined(child); child = lmk_vec_next(this->value.children)) {
			if(lmk_str_equals(child->id, id)) {
				this->value.children->cursor = 0;
				return child;
			}
		}
	}

	//* If this is recursive
	if(recursive) {
		// Look at the parent again.
		return lmk_ast_getChild(this->context, id, recursive);
	}

	// We did not find anything. Do not stress us.
	return null;
}

LmkAst* lmk_ast_getFunctionById(LmkAst* this, LmkFunctionId* fnId, boolean recursive) {
	if(this->type == AST_Namespace) {
		LmkVector* children = this->value.asNamespace->children;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			LmkAst* ast = lmk_ast_functionEquals(child, fnId);
			
			if(is_not_undefined(ast)) {
				children->cursor = 0;
				return ast;
			}
		}
	}

	else if(this->type == AST_BaseDeclaration) {
		LmkVector* children = this->value.asBase->functions;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			LmkAst* ast = lmk_ast_functionEquals(child, fnId);
			
			if(is_not_undefined(ast)) {
				children->cursor = 0;
				return ast;
			}
		}
	}

	else if(this->type == AST_ClassDeclaration) {
		LmkVector* children = this->value.asClass->children;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			LmkAst* ast = lmk_ast_functionEquals(child, fnId);
			
			if(is_not_undefined(ast)) {
				children->cursor = 0;
				return ast;
			}
		}
	}

	else if(this->type == AST_EnumDeclaration) {
		LmkVector* children = this->value.asEnum->children;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			LmkAst* ast = lmk_ast_functionEquals(child, fnId);
			
			if(is_not_undefined(ast)) {
				children->cursor = 0;
				return ast;
			}
		}
	}

	else if(this->type == AST_FunctionDeclaration) {
		// First, we check if the functions are matching.
		if(lmk_ast_functionEquals(this, fnId)) {
			return this;
		}

		// Now, we can move forward.
		LmkVector* children = this->value.asFunction->children;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			LmkAst* ast = lmk_ast_functionEquals(child, fnId);
			
			if(is_not_undefined(ast)) {
				children->cursor = 0;
				return ast;
			}
		}

		//* Move the children to the function parameters
		children = this->value.asFunction->params;

		//* Now, look through all function parameters.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			LmkAst* ast = lmk_ast_functionEquals(child, fnId);
			
			if(is_not_undefined(ast)) {
				children->cursor = 0;
				return ast;
			}
		}
	}

	else {
		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(this->value.children); is_not_undefined(child); child = lmk_vec_next(this->value.children)) {
			LmkAst* ast = lmk_ast_functionEquals(child, fnId);
			
			if(is_not_undefined(ast)) {
				this->value.children->cursor = 0;
				return ast;
			}
		}
	}

	//* If this is recursive
	if(recursive) {
		// Look at the parent again.
		return lmk_ast_getFunctionById(this->context, fnId, recursive);
	}

	// We did not find anything.
	return null;
}

void lmk_ast_addChild(LmkAst* this, LmkAst* ast) {
	if(is_undefined(ast)) {
		__lmkPrintError(this->source, "Attempted to add undefined AST to a group.", this->line, this->column, true);
		return;
	}

	if(this->type == AST_Namespace) {
		LmkVector* children = this->value.asNamespace->children;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(is_undefined(child->id)) {
				// If this has no identifier, skip it.
				continue;
			}

			if(lmk_str_equals(child->id, ast->id)) {
				lmk_terminateDuplicateUseInScope(this, ast);
			}
		}

		if(ast->type == AST_VariableDeclaration) {
			ast->value.asValue->location = this->value.asNamespace->globals++ | LmkRef_Global;
		}

		// Now, we can push.
		lmk_vec_push(children, ast);
	}

	else if(this->type == AST_BaseDeclaration) {
		LmkVector* children = this->value.asBase->functions;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(is_undefined(child->id)) {
				// If this has no identifier, skip it.
				continue;
			}

			if(lmk_str_equals(child->id, ast->id)) {
				lmk_terminateDuplicateUseInScope(this, ast);
			}
		}

		// Now, we can push.
		lmk_vec_push(children, ast);
	}

	else if(this->type == AST_ClassDeclaration) {
		LmkVector* children = this->value.asClass->children;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(is_undefined(child->id)) {
				// If this has no identifier, skip it.
				continue;
			}

			if(lmk_str_equals(child->id, ast->id)) {
				lmk_terminateDuplicateUseInScope(this, ast);
			}
		}

		// Keep this up there.
		if(ast->type == AST_VariableDeclaration) {
			ast->value.asValue->location = this->value.asClass->fields++;
		}

		// Now, we can push.
		lmk_vec_push(children, ast);
	}

	else if(this->type == AST_EnumDeclaration) {
		LmkVector* children = this->value.asEnum->children;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(is_undefined(child->id)) {
				// If this has no identifier, skip it.
				continue;
			}

			if(lmk_str_equals(child->id, ast->id)) {
				lmk_terminateDuplicateUseInScope(this, ast);
			}
		}

		// Keep this up there.
		if(ast->type == AST_VariableDeclaration) {
			ast->value.asValue->location = this->value.asEnum->variants++;
		}

		// Now, we can push.
		lmk_vec_push(children, ast);
	}

	else if(this->type == AST_FunctionDeclaration) {
		LmkVector* children = this->value.asFunction->children;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(is_undefined(child->id)) {
				// If this has no identifier, skip it.
				continue;
			}

			if(lmk_str_equals(child->id, ast->id)) {
				lmk_terminateDuplicateUseInScope(this, ast);
			}
		}

		// Keep this up there.
		if(ast->type == AST_VariableDeclaration) {
			ast->value.asValue->location = this->value.asFunction->locals++;
		}

		// Now, we can push.
		lmk_vec_push(children, ast);
	}

	else if(this->type == AST_FunctionalType) {
		lmk_vec_push(this->value.asFunctionalType->params, ast);
	}

	else if(this->type == AST_If || this->type == AST_When || this->type == AST_While) {
		// First, we find the source function.
		LmkAst* function = lmk_ast_getParentFunction(this);

		// If this does not work out.
		if(is_undefined(function)) {
			__lmkPrintError(this->source, "Could not find the parent function of this AST.", this->line, this->column, true);
			return;
		}

		// This is fair.
		LmkVector* children = this->value.asIf->children;

		// For each child in this namespace.
		for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
			if(is_undefined(child->id)) {
				// If this has no identifier, skip it.
				continue;
			}

			if(lmk_str_equals(child->id, ast->id)) {
				lmk_terminateDuplicateUseInScope(this, ast);
			}
		}

		// Since this was not found in scope...
		if(ast->type == AST_VariableDeclaration) {
			ast->value.asValue->location = function->value.asFunction->locals++; // Yeah, we keep calculating the index of this AST.
		}

		// Then just push it.
		lmk_vec_push(children, ast);
	}

	else {
		// First, we find the source function.
		LmkAst* function = lmk_ast_getParentFunction(this);

		// If this does not work out.
		if(is_undefined(function)) {
			__lmkPrintError(this->source, "Could not find the parent function of this AST.", this->line, this->column, true);
			return;
		}

		// Since we found the function...
		for(
			LmkAst* found = lmk_vec_next(this->value.children);
			is_not_undefined(ast->id) && is_not_undefined(found);
			found = lmk_vec_next(this->value.children)
		) {
			// Look forward again to find more stuff.
			if(lmk_str_equals(this->id, ast->id)) {
				lmk_terminateDuplicateUseInScope(this, ast);
			}
		}

		// Since this was not found in scope...
		if(ast->type == AST_VariableDeclaration) {
			ast->value.asValue->location = function->value.asFunction->locals++; // Yeah, we keep calculating the index of this AST.
		}

		// Add this to the list of AST's.
		lmk_vec_push(this->value.children, ast);
	}
}