#include <lmc/ast.h>
#include <lmk/string.h>
#include <lmk/alloc_tracker.h>

LmkAst* lmk_ast_init(uint32_t type) {
	LmkAst* ast = lmk_alloc_alloc(__arena, sizeof(LmkAst));
	ast->type = type;
	ast->index = 0;
	ast->variables = 0;

	// The resolved types starts out as type before we expand on it.
	ast->resolvedType = type;
	return ast;
}

LmkAst* lmk_ast_copy(LmkAst* this) {
	LmkAst* ast = lmk_alloc_alloc(__arena, sizeof(LmkAst));

	ast->alias = lmk_str_init(undefined, true);
	lmk_str_pushString(ast->alias, this->alias);

	ast->unsatisfiedTemplates = this->unsatisfiedTemplates;
	ast->attributes = this->attributes;
	ast->children = this->children;
	ast->column = this->column;
	ast->context = this->context;
	ast->dataType = this->dataType;
	ast->dependencies = this->dependencies;
	ast->directive = this->directive;
	ast->index = this->index;
	ast->variables = this->variables;
	ast->flags = this->flags;

	ast->id = lmk_str_init(undefined, true);
	lmk_str_pushString(ast->id, this->id);

	ast->importedDirectly = this->importedDirectly;
	ast->lhs = this->lhs;
	ast->line = this->line;
	ast->mutable = this->mutable;
	ast->op = this->op;
	
	if(is_not_undefined(this->raw)) {
		ast->raw = lmk_str_init(undefined, true);
		lmk_str_pushString(ast->raw, this->raw);
	}

	ast->resolvedType = this->resolvedType;
	ast->rhs = this->rhs;
	ast->scope = this->scope;
	ast->symbolType = this->symbolType;
	ast->template = this->template;
	ast->type = this->type;
	ast->typeClass = this->typeClass;
	ast->typeName = this->typeName;
	return ast;
}

inline LmkAst* lmk_getParentNamespace(LmkAst* ast) {
	LmkAst* parent = ast;

	// While this is outside of it.
	while(parent->type != LmkAstType_Namespace) {
		// Advance first.
		parent = parent->context;

		// If this is not defined...
		if (is_undefined(parent)) {
			return null;
		}
	}

	return parent;
}

static boolean lmk_ast_is_legal(LmkAst* this, LmkAst* other) {
	LmkAst* namespace = lmk_getParentNamespace(this);

	if(is_not_undefined(other) && other->type != LmkAstType_Namespace && other->flags & LmkAstFlag_Static) {
		if((other->scope & LmkAstScope_Internal) 
			&& !lmk_str_equals(namespace->alias, other->context->alias)) {
			return false;
		}
	}

	return true;
}

LmkAst* lmk_ast_getChildFrom(LmkAst* this, LmkString* id) {
	LmkAst* child;

	// We first start with the parameters for functions
	if(this->type == LmkAstType_FunctionDeclaration) {
		// Look into the children of the parameters.
		child = lmk_vec_next(this->lhs->children);

		while(is_not_undefined(child)) {
			if(lmk_str_equals(child->id, id)) {
				this->lhs->children->cursor = 0;
				if(!lmk_ast_is_legal(this, child)) {
					return null;
				}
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
				if(!lmk_ast_is_legal(this, child)) {
					return null;
				}
				return child;
			}

			// So... we probably did not find it.
			child = lmk_vec_next(this->template->children);
		}

		// Reset the cursor anyways.
		this->template->children->cursor = 0;
	}
	
	// If this was not a function declaration, or we couldn't find it there and we have children...
	if(is_not_undefined(this->children)) {
		child = lmk_vec_next(this->children);

		while(is_not_undefined(child)) {
			if(lmk_str_equals(child->id, id)) {
				this->children->cursor = 0;
				if(!lmk_ast_is_legal(this, child)) {
					return null;
				}
				return child;
			}

			// So... we probably did not find it.
			child = lmk_vec_next(this->children);
		}
		
		// Reset the cursor.
		this->children->cursor = 0;
	}

	// Do not advance to the parents.
	return null;
}

void lmk_ast_addChild(LmkAst* this, LmkAst* child) {
	// That's really just all.
	lmk_vec_push(this->children, child);
}

void lmk_ast_addDependency(LmkAst* this, LmkAst* child) {
	// That's really just all.
	lmk_vec_push(this->dependencies, child);
}

LmkAst* lmk_ast_getSymbolById(LmkAst* this, LmkString* id) {
	LmkAst* child;

	// We first start with the parameters for functions
	if(this->type == LmkAstType_FunctionDeclaration) {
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
	
	// If this was not a function declaration, or we couldn't find it there and we have children...
	if(is_not_undefined(this->children)) {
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
	}

	// If this has a context at all...
	if(is_not_undefined(this->context)) {
		// Look for it in the parent context too.
		return lmk_ast_getSymbolById(this->context, id);
	}

	// Else, return null.
	return null;
}

LmkAst* lmk_ast_getSymbolByRaw(LmkAst* this, LmkString* raw) {
	LmkAst* child;

	// We first start with the parameters for functions
	if(this->type == LmkAstType_FunctionDeclaration) {
		// Look into the children of the parameters.
		child = lmk_vec_next(this->lhs->children);

		while(is_not_undefined(child)) {
			if(lmk_str_equals(child->raw, raw)) {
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
			if(lmk_str_equals(child->raw, raw)) {
				this->template->children->cursor = 0;
				return child;
			}

			// So... we probably did not find it.
			child = lmk_vec_next(this->template->children);
		}

		// Reset the cursor anyways.
		this->template->children->cursor = 0;
	}
	
	// If this was not a function declaration, or we couldn't find it there and we have children...
	if(is_not_undefined(this->children)) {
		child = lmk_vec_next(this->children);

		while(is_not_undefined(child)) {
			if(lmk_str_equals(child->raw, raw)) {
				this->children->cursor = 0;
				return child;
			}

			// So... we probably did not find it.
			child = lmk_vec_next(this->children);
		}
		
		// Reset the cursor.
		this->children->cursor = 0;
	}

	// If this has a context at all...
	if(is_not_undefined(this->context)) {
		// Look for it in the parent context too.
		return lmk_ast_getSymbolByRaw(this->context, raw);
	}

	// Else, return null.
	return null;
}

LmkAst* lmk_ast_getSymbolByAlias(LmkAst* this, LmkString* alias) {
	LmkAst* child;

	// We first start with the parameters for functions
	if(this->type == LmkAstType_FunctionDeclaration) {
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
	
	// If this was not a function declaration, or we couldn't find it there and we have children...
	if(is_not_undefined(this->children)) {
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
	}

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
		if(this->type != LmkAstType_Identifier) {
			lmk_str_pushString(str, lmk_ast_printPadded(this->lhs, indent));
		}

		else {
			lmk_str_push(str, indentation);
			lmk_str_push(str, "    <@..>\n");
		}
	}

	if(is_not_undefined(this->rhs)) {
		if(this->rhs->type != LmkAstType_FunctionDeclaration) {
			lmk_str_pushString(str, lmk_ast_printPadded(this->rhs, indent));
		}

		else {
			lmk_str_push(str, indentation);
			lmk_str_push(str, "    <fn.>\n");
		}
	}

	if(is_not_undefined(this->children)) {
		if(this->type == LmkAstType_Namespace && !lmk_str_contains(this->id, lmk_str_init("::", false))) {
			lmk_str_pushString(str, lmk_str_init(indentation, false));
			lmk_str_push(str, "    <...>\n");
		}	else {
			LmkAst* child = lmk_vec_next(this->children);

			// While there are still children.
			while(is_not_undefined(child)) {
				lmk_str_pushString(str, lmk_ast_printPadded(child, indent + 1));

				// Move forward.
				child = lmk_vec_next(this->children);
			}

			this->children->cursor = 0;
		}
	}

	// Deallocate the string since we no longer need it.
	return str;
}

LmkString* lmk_ast_toString(LmkAst* this) {
	return lmk_ast_printPadded(this, 0);
}

boolean lmk_ast_isUnaryOperation(LmkAst* this) {
	return this->op == LmkAstOp_UnaryIsNull || this->op == LmkAstOp_Not;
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