#include <lmc/ast.h>
#include <lmk/string.h>

LmkAst* lmk_ast_init(uint32_t type) {
	LmkAst* ast = calloc(1, sizeof(LmkAst));
	ast->type = type;

	// To set up the children vector the right way
	ast->children.disposableItems = false;
	ast->children.mutable = true;
	ast->children.single = sizeof(void*);
	ast->children.size = 4;
	ast->children.type = Pointer;
	ast->children.raw = calloc(4, sizeof(void*));

	// Set up the dependencies vector too.
	ast->dependencies.disposableItems = false;
	ast->dependencies.mutable = true;
	ast->dependencies.single = sizeof(void*);
	ast->dependencies.size = 4;
	ast->dependencies.type = Pointer;
	ast->dependencies.raw = calloc(4, sizeof(void*));

	// Return the created AST
	return ast;
}

void lmk_ast_addChild(LmkAst* this, LmkAst* child) {
	// That's really just all.
	lmk_vec_push(&this->children, child);
}

void lmk_ast_addDependency(LmkAst* this, LmkAst* child) {
	// That's really just all.
	lmk_vec_push(&this->dependencies, child);
}

LmkAst* lmk_ast_getSymbolById(LmkAst* this, char* id) {
	LmkAst* child = lmk_vec_next(&this->children);
	
	while(is_not_undefined(child)) {
		if(str_equals(child->id, id)) {
			return child;
		}

		// So... we probably did not find it.
		child = lmk_vec_next(&this->children);
	}
	
	// Reset the cursor.
	this->children.cursor = 0;
	return null;
}

LmkAst* lmk_ast_getSymbolByAlias(LmkAst* this, char* alias) {
	LmkAst* child = lmk_vec_next(&this->children);
	
	while(is_not_undefined(child)) {
		if(str_equals(child->alias, alias)) {
			return child;
		}

		// So... we probably did not find it.
		child = lmk_vec_next(&this->children);
	}
	
	// Reset the cursor.
	this->children.cursor = 0;
	return null;
}

void lmk_ast_dealloc(LmkAst* this) {
	// Deallocate the children first
	LmkAst* child = lmk_vec_next(&this->children);

	// While this is not undefined.
	while(is_not_undefined(child)) {
		if(is_not_undefined(child)) {
			lmk_ast_dealloc(child);
		}

		child = lmk_vec_next(&this->children);
	}

	// Deallocate this at the end.
	free(this->children.raw);


	// Deallocate the children first
	LmkAst* dependency = lmk_vec_next(&this->dependencies);

	// While this is not undefined.
	while(is_not_undefined(dependency)) {
		if(is_not_undefined(dependency) && dependency->importedDirectly) {
			lmk_ast_dealloc(dependency); // Deallocate this if it was imported directly
		}

		dependency = lmk_vec_next(&this->dependencies);
	}

	// Deallocate this at the end.
	free(this->dependencies.raw);

	if(is_not_undefined(this->dataType)) {
		free(this->dataType);
		this->dataType = undefined;
	}

	if(is_not_undefined(this->alias)) {
		free(this->alias);
		this->alias = undefined;
	}

	if(is_not_undefined(this->lhs)) {
		lmk_ast_dealloc(this->lhs);
	}

	if(is_not_undefined(this->raw)) {
		free(this->raw);
		this->raw = undefined;
	}

	if(is_not_undefined(this->rhs)) {
		lmk_ast_dealloc(this->rhs);
	}

	if(is_not_undefined(this->value)) {
		lmk_ast_dealloc(this->value);
	}

	// Clear up the pointer it this
	free(this);
	this = undefined;
}


char* lmk_ast_toString(LmkAst* this) {
	// We use this to build the string that we are returning.
	char* buffer = calloc(4096, sizeof(char));
	// Write this to the buffer.
	sprintf(buffer, "<%s::%.2hx type_id='%s' alias='%s'>", this->id, this->type, this->dataType, this->alias);
	
	LmkString* str = lmk_str_init(buffer, true);
	memset(buffer, 0, str->length); // Reset the contents of the buffer afterwards.

	// If this has a LHS
	if(is_not_undefined(this->lhs)) {
		lmk_str_push(str, lmk_ast_toString(this->lhs));
	}

	else {
		LmkAst* child = lmk_vec_next(&this->children);

		// While there are still children.
		while(is_not_undefined(child)) {
			lmk_str_push(str, lmk_ast_toString(child));

			// Move forward.
			child = lmk_vec_next(&this->children);
		}
	}

	// Well, we'd leave this till later on.
	char* value = str_clone(str->raw);
	
	// Deallocate the string since we no longer need it.
	lmk_str_dealloc(str);
	free(buffer); // We no longer need the buffer.
	return value;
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
	this->op == LmkAstOp_InstanceOf || this->op == LmkAstOp_Uses ||
	this->op == LmkAstOp_Not;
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