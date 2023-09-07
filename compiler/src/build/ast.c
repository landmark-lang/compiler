#include <lmc/ast.h>
#include <lmk/string.h>
#include <lmk/alloc_tracker.h>

LmkAst* lmk_ast_init(uint32_t type) {
	LmkAst* ast = lmk_alloc_alloc(__arena, sizeof(LmkAst));
	ast->type = type;

	// Set up the dependencies vector too.
	ast->dependencies.disposableItems = false;
	ast->dependencies.mutable = true;
	ast->dependencies.single = sizeof(void*);
	ast->dependencies.size = 4;
	ast->dependencies.type = Pointer;
	ast->dependencies.raw = lmk_alloc_alloc(__arena, 4 * sizeof(void*));

	// Return the created AST
	return ast;
}

void lmk_ast_addChild(LmkAst* this, LmkAst* child) {
	// That's really just all.
	lmk_vec_push(this->children, child);
}

void lmk_ast_addDependency(LmkAst* this, LmkAst* child) {
	// That's really just all.
	lmk_vec_push(&this->dependencies, child);
}

LmkAst* lmk_ast_getSymbolById(LmkAst* this, LmkString* id) {
	LmkAst* child;

	// We first start with the parameters for functions or runnables.
	if(this->type == LmkAstType_FunctionDeclaration || this->type == LmkAstType_RunnableDeclaration) {
		// Look into the children of the parameters.
		child = lmk_vec_next(this->lhs->children);

		while(is_not_undefined(child)) {
			if(lmk_str_equals(child->id, id)) {
				this->lhs->children->cursor = 0;
				return child;
			}

			// So... we probably did not find it.
			child = lmk_vec_next(this->lhs->children);
		}

		// Reset the cursor anyways.
		this->lhs->children->cursor = 0;
	}

	// If this has a template declaration...
	if(is_not_undefined(this->template)) {
		child = lmk_vec_next(this->template->children);

		while(is_not_undefined(child)) {
			if(lmk_str_equals(child->id, id)) {
				this->template->children->cursor = 0;
				return child;
			}

			// So... we probably did not find it.
			child = lmk_vec_next(this->template->children);
		}

		// Reset the cursor anyways.
		this->template->children->cursor = 0;
	}
	
	// If this was not a function or runnable declaration, or we couldn't find it there...
	child = lmk_vec_next(this->children);

	while(is_not_undefined(child)) {
		if(lmk_str_equals(child->id, id)) {
			this->children->cursor = 0;
			return child;
		}

		// So... we probably did not find it.
		child = lmk_vec_next(this->children);
	}
	
	// Reset the cursor.
	this->children->cursor = 0;

	// If this has a context at all...
	if(is_not_undefined(this->context)) {
		// Look for it in the parent context too.
		return lmk_ast_getSymbolById(this->context, id);
	}

	// Else, return null.
	return null;
}

LmkAst* lmk_ast_getSymbolByAlias(LmkAst* this, LmkString* alias) {
	LmkAst* child;

	// We first start with the parameters for functions or runnables.
	if(this->type == LmkAstType_FunctionDeclaration || this->type == LmkAstType_RunnableDeclaration) {
		// Look into the children of the parameters.
		child = lmk_vec_next(this->lhs->children);

		while(is_not_undefined(child)) {
			if(lmk_str_equals(child->alias, alias)) {
				this->lhs->children->cursor = 0;
				return child;
			}

			// So... we probably did not find it.
			child = lmk_vec_next(this->lhs->children);
		}

		// Reset the cursor anyways.
		this->lhs->children->cursor = 0;
	}
	
	// If this was not a function or runnable declaration, or we couldn't find it there...
	child = lmk_vec_next(this->children);

	while(is_not_undefined(child)) {
		if(lmk_str_equals(child->alias, alias)) {
			this->children->cursor = 0;
			return child;
		}

		// So... we probably did not find it.
		child = lmk_vec_next(this->children);
	}
	
	// Reset the cursor.
	this->children->cursor = 0;

	// If this has a context at all...
	if(is_not_undefined(this->context)) {
		// Look for it in the parent context too.
		return lmk_ast_getSymbolByAlias(this->context, alias);
	}

	return null;
}

LmkString* lmk_ast_printPadded(LmkAst* this, int indent) {
	char indentation[512];
	memset(indentation, 0, 512);

	for(int i = 0; i < indent; i++) {
		strcat(indentation, "    ");
	}

	// We use this to build the string that we are returning.
	char* buffer = lmk_alloc_alloc(__arena, 4096 * sizeof(char));

	// Write this to the buffer.
	sprintf(
		buffer,
		"%s<%s::%.2hx type_id='%s' alias='%s' flags='%s%s'>\n",
		indentation, 
		is_not_undefined(this->id) ? lmk_str_toCString(this->id) : "(null)", 
		this->type, is_not_undefined(this->dataType) ? lmk_str_toCString(this->dataType) : "(null)", 
		is_not_undefined(this->alias) ? lmk_str_toCString(this->alias) : "(null)",
		this->flags & LmkAstFlag_Mutable ? "m" : "-",  this->flags & LmkAstFlag_Final ? "f" : "-");

	LmkString* str = lmk_str_init(buffer, true);
	memset(buffer, 0, str->length); // Reset the contents of the buffer afterwards.

	if(is_not_undefined(this->template)) {
		lmk_str_pushString(str, lmk_ast_printPadded(this->template, indent +1));
	}

	// If this has a LHS
	if(is_not_undefined(this->lhs)) {
		lmk_str_pushString(str, lmk_ast_printPadded(this->lhs, indent));
	}

	if(is_not_undefined(this->rhs)) {
		lmk_str_pushString(str, lmk_ast_printPadded(this->rhs, indent));
	}

	if(is_not_undefined(this->children)) {
		LmkAst* child = lmk_vec_next(this->children);

		// While there are still children.
		while(is_not_undefined(child)) {
			lmk_str_pushString(str, lmk_ast_printPadded(child, indent + 1));

			// Move forward.
			child = lmk_vec_next(this->children);
		}

		this->children->cursor = 0;
	}

	// Deallocate the string since we no longer need it.
	return str;
}

LmkString* lmk_ast_toString(LmkAst* this) {
	return lmk_ast_printPadded(this, 0);
}

boolean lmk_ast_isUnaryOperation(LmkAst* this) {
	return this->op == LmkAstOp_UnaryIsNull || this->op == LmkAstOp_UnaryNotNull ||
	this->op == LmkAstOp_Not;
}

/// This is a function used to check if a given operator is in fact an arithmetic operator.
boolean lmk_ast_isArithmeticOperation(LmkAst* this) {
	return this->op == LmkAstOp_Addition || this->op == LmkAstOp_Subtract ||
	this->op == LmkAstOp_Divide || this->op == LmkAstOp_DivideFloor ||
	this->op == LmkAstOp_Multiply || this->op == LmkAstOp_RaiseToPower ||
	this->op == LmkAstOp_Modulo;
}

/// This is a function used to check if this AST denotes a bitwise operator.
boolean lmk_ast_isBitwiseOperation(LmkAst* this) {
	return this->op == LmkAstOp_And || this->op == LmkAstOp_LeftShift ||
	this->op == LmkAstOp_Xor || this->op == LmkAstOp_RightShift ||
	this->op == LmkAstOp_Or || this->op == LmkAstOp_Not;
}

/// This is a function used to check if this AST denotes a logical operation.
boolean lmk_ast_isLogicalOperation(LmkAst* this) {
	return this->op == LmkAstOp_ConditionalAnd || this->op == LmkAstOp_Greater ||
	this->op == LmkAstOp_GreaterOrEqual || this->op == LmkAstOp_Lesser || 
	this->op == LmkAstOp_LesserOrEqual || this->op == LmkAstOp_NotEquals ||
	this->op == LmkAstOp_Equals || this->op == LmkAstOp_ConditionalOr ||
	this->op == LmkAstOp_InstanceOf || this->op == LmkAstOp_Not || 
	str_equals(this->typeName, "std::lmk::base::boolean") || str_equals(this->dataType, "std::lmk::base::boolean");
}

/// This is a function used to check if this AST denotes an inline assignment.
boolean lmk_ast_isInlineAssignment(LmkAst* this) {
	return (this->op & LmkAstOp_InlineAssign) != 0;
}

/// This is a function used to check if this ast denotes any kind of operation.
boolean lmk_ast_isOperator(LmkAst* this) {
	return this->op != LmkAstOp_None;
}

boolean lmk_ast_isDirective(LmkAst* this)  {
	return this->directive != LmkAstDirective_None;
}