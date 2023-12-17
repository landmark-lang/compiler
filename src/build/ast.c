#include <lmc/ast.h>
#include <lmk/alloc_tracker.h>
#include <lmc/console.h>
#include <lmk/lmia.h>
#include <lmc/build.h>
#include <lmc/parser.h>

static LmkAst* lmk_ast_cloneWithParent(LmkAst* this, LmkAst* parent);

void lmk_ast_dumpTree(LmkAst* value) {
	LmkAst* focus = value;
	LmkAst* parentFunction = lmk_ast_getParentFunction(value);

	// Get the parent class.
	LmkAst* holder = lmk_parser_getParentClass(__compiler->parser, value);

	// If these do not match..
	if(is_not_undefined(holder)) {
		printf("Class Context: %s\n", lmk_str_toCString(holder->alias));
	}

	printf("(%s :: %s) ===> ", lmk_str_toCString(parentFunction->alias), lmk_str_toCString(parentFunction->value.asFunction->returnType->alias));

	while(is_not_undefined(focus)) {
		char * result = lmk_str_toCString(focus->alias);

		if(focus->type == AST_FunctionCall) {
			LmkString* mm = lmk_str_cloneString(focus->value.asFunctionCall->id->tag);
			lmk_str_push_char(mm, '#');
			lmk_str_pushString(mm, focus->value.asFunctionCall->id->signature);
			lmk_str_push(mm, " => ");
			lmk_str_pushString(mm, focus->value.asFunctionCall->typename);
			result = lmk_str_toCString(mm);
		}

		else if(focus->type == AST_Identifier) {
			LmkString* mm = lmk_str_init(null, true);
			lmk_str_pushString(mm, focus->alias);
			lmk_str_push(mm, " => ");
			lmk_str_pushString(mm, focus->value.asIdentifier->typename);
			result = lmk_str_toCString(mm);
		}

		else if(focus->type == AST_VariableDeclaration) {
			LmkString* mm = lmk_str_init(null, true);
			lmk_str_pushString(mm, focus->id);
			lmk_str_push(mm, " => ");
			lmk_str_pushString(mm, focus->value.asValue->typename);
			result = lmk_str_toCString(mm);
		}

		printf("%p::%s(%.2d)", focus, result, focus->type);
		focus = focus->parent;

		if(is_undefined(focus)) {
			printf("\n");
		}

		else {
			printf(" -> ");
		}
	}
}

boolean lmk_ast_isValidId(LmkString* id) {
	return !str_equals_any(id, (char*[]) { 
		// First the numeric types.
		"byte",
		"intptr",
		"int16",
		"int32",
		"int64",
		"int128",
		"float32",
		"float64",
		"float128",
		"uintptr",
		"uint16",
		"uint32",
		"uint64",
		"uint128",

		// Second, the reference types.
		"boolean",
		"any",
		"string",
		"Map",
		"KeyPair",
		"tuple",
		"fn",
		"List",

		// Third, the Box types.
		"Pointer",
		"Nullable",
		"Ref",

		// Fourth, the Async Tasks abstractions
		"Stream",
		"Runnable", 
		"Thread",
		"Event",

		// Fifth, the reflection oriented things
		"LmkSymbol",
		"ByteArray",
		"LmkSymbolType",

		// Sixth, the standard behavior implementations
		"From",
		"Assignable",
		"Box",
		"Collection",
		"IndexedCollection",
		"Iterable",
		"Sliceable",

		// Seventh, the error handling types.
		"Error",
		"Result",
		"ErrorKind",

		// Last, the standard functions.
		"main",
		"onPanic",
		"awaitThread"
	}, 45);
}

boolean lmk_isNumberType(LmkAst* ast) {
	return str_equals_any(ast->id, (char*[]){ "byte", "intptr", "int16", "int32", "int64", "int128", "float32", "float64", "float128", "uintptr", "uint16", "uint32", "uint64", "uint128"}, 14);
}

boolean lmk_isObjectType(LmkAst* ast) {
	return ast->type == AST_ClassDeclaration 
		&& !lmk_isNumberType(ast)
		&& !str_equals_any(ast->id, (char*[]){"any", "boolean", "fn", "ByteArray"}, 4);
}

LmkString* lmk_ast_expectedLocation(LmkString* id) {
	if(str_equals_any(id, (char*[]) { 
		// First the numeric types.
		"byte",
		"intptr",
		"int16",
		"int32",
		"int64",
		"int128",
		"float32",
		"float64",
		"float128",
		"uintptr",
		"uint16",
		"uint32",
		"uint64",
		"uint128",

		// Second, the reference types.
		"boolean",
		"any",
		"string",
		"Map",
		"KeyPair",
		"tuple",
		"fn",
		"List",
		"Arena",
		"Vector",
		"ByteArray",
		"Ref",

		// Third, the Box types.
		"Pointer",
		"Nullable",

		// Fourth, the Async Tasks abstractions
		"Stream",
		"Runnable", 

		// Fifth, the reflection oriented things
		"LmkSymbol",
		"LmkSymbolType",

		// Sixth, the standard behavior implementations
		"From",
		"Assignable",
		"Box",
	}, 35)) {
		return str_clone("std::lmk::base");
	}

	else if(str_equals_any(id, (char*[]){ "Iterable"}, 1)) {
		return str_clone("std::lmk::iterable");
	}

	else if(str_equals_any(id, (char*[]){ "Error", "Result", "ErrorKind" }, 3)) {
		return str_clone("std::lmk::result");
	}

	else if(str_equals_any(id, (char*[]){ "Collection", "IndexedCollection", "Sliceable", "Sortable", "Reducible"}, 5)) {
		return str_clone("std::lmk::collection");
	}

	else if(str_equals_any(id, (char*[]){ "onPanic", "awaitThread", "main"}, 3)) {
		LmkString* value = lmk_str_cloneString(__compiler->manifest->name);
		lmk_str_push(value, "::main");
		return value;
	}

	else if(str_equals(id, "Thread")) {
		return str_clone("std::task::runnable");		
	}

	else if(str_equals(id, "Event")) {
		return str_clone("std::task::event");		
	}

	return str_clone("<null>");
}

static inline void lmk_terminateDuplicateUseInScope(LmkAst* this, LmkAst* ast) {
	if(this->type == AST_FunctionDeclaration && ast->type == AST_FunctionDeclaration) {
		//? If these functions do not have the same signature...
		if(!lmk_str_equals(this->value.asFunction->signature, ast->value.asFunction->signature)) {
			return;
		}
	}

	char buffer[512];
	snprintf(buffer, 512, "Duplicate use of the identifier '%s' on a symbol in the same scope.", ast->id->raw);
	__lmkPrintError(this->source, buffer, ast->line, ast->column, true);
}

static inline Vec(LmkAst*)* lmk_ast_cloneChildren(LmkAst* parent, Vec(LmkAst*)* children) {
	if(is_undefined(children)) {
		return null;
	}
	
	Vec(LmkAst*)* value = lmk_vec_init_sized(TypePointer, children->length);

	// This is fair.
	for(int i = 0; i < children->length; i++) {
		LmkAst* child = lmk_vec_itemAt(children, i);
		LmkAst* usedParent = child->parent->type == AST_Namespace ? child->parent : parent;

		// Clone this one.
		child = lmk_ast_cloneWithParent(child, usedParent);

		// Push this one there.
		lmk_vec_push(value, child);
	}

	return value;
}

inline static LmkAst* lmk_ast_cloneWithParent(LmkAst* this, LmkAst* parent) {
	if(is_undefined(this)) {
		return null;
	}

	//? If this is a class declaration and it has no template.
	if(this->type == AST_ClassDeclaration && is_undefined(this->value.asClass->template)) {
		return this;
	}

	//? If this is a base declaration and it has no template.
	if(this->type == AST_BaseDeclaration && is_undefined(this->value.asBase->template)) {
		return this;
	}

	//? If this is a generic type...
	if(this->type == AST_GenericType) {
		return this;
	}

	//? If this is a namespace...
	if(this->type == AST_Namespace) {
		return this; // There is never a reason to clone a namespace. AFAIK.
	}

	LmkAst* ast = lmk_alloc_alloc(__arena, sizeof(LmkAst));
	ast->type = this->type;
	ast->emitted = this->emitted;
	ast->resolvedType = this->resolvedType;
	ast->line = this->line;
	ast->column = this->column;
	ast->source = this->source;
	ast->context = this->context;
	ast->parent = parent;
	ast->id = lmk_str_cloneString(this->id);
	ast->attributes = lmk_ast_cloneChildren(ast, this->attributes);
	ast->flags = this->flags;
	ast->scope = this->scope;
	ast->alias = lmk_str_cloneString(this->alias);
	ast->symbolType = this->symbolType;

	switch(this->type) {
		case AST_Annotation:
		case AST_FunctionCall: {
			ast->value.asFunctionCall = lmk_alloc_alloc(__arena, sizeof(LmkFunctionCall));
			ast->value.asFunctionCall->params = lmk_ast_cloneChildren(ast, this->value.asFunctionCall->params);
			ast->value.asFunctionCall->parent = this->value.asFunctionCall->parent;
			ast->value.asFunctionCall->returnType = this->value.asFunctionCall->returnType;
			ast->value.asFunctionCall->template = is_undefined(this->value.asFunctionCall->template) ? this->value.asFunctionCall->id->template : this->value.asFunctionCall->template;
			ast->value.asFunctionCall->typename = lmk_str_cloneString(this->value.asFunctionCall->typename);

			// Now, we clone the function's ID.
			ast->value.asFunctionCall->id = lmk_alloc_alloc(__arena, sizeof(LmkFunctionId));
			ast->value.asFunctionCall->id->params = ast->value.asFunctionCall->params;
			ast->value.asFunctionCall->id->constructor = this->value.asFunctionCall->id->constructor;
			ast->value.asFunctionCall->id->signature = lmk_str_cloneString(this->value.asFunctionCall->id->signature);
			ast->value.asFunctionCall->id->tag = lmk_str_cloneString(this->value.asFunctionCall->id->tag);
			ast->value.asFunctionCall->id->template = ast->value.asFunctionCall->template;
		}	break;

		case AST_Expression:
		case AST_StaticReference:
		case AST_ObjectReference: {
			ast->value.asExpression = lmk_alloc_alloc(__arena, sizeof(LmkExpression));
			
			// If the left hand side is a type... 
			if(
				is_undefined(this->value.asExpression->lhs) ||
				this->value.asExpression->lhs->type == AST_FunctionDeclaration ||
				this->value.asExpression->lhs->type == AST_ClassDeclaration ||
				this->value.asExpression->lhs->type == AST_BaseDeclaration ||
				this->value.asExpression->lhs->type == AST_EnumDeclaration  ||
				this->value.asExpression->lhs->type == AST_TupleType ||
				this->value.asExpression->lhs->type == AST_GenericType ||
				this->value.asExpression->lhs->type == AST_Namespace ||
				this->value.asExpression->lhs->type == AST_FunctionalType
			) {
				// We cannot clone types themselves..
				ast->value.asExpression->lhs = this->value.asExpression->lhs;
			}

			// We can clone this.
			else {
				ast->value.asExpression->lhs = lmk_ast_cloneWithParent(this->value.asExpression->lhs, parent);
			}

			// If the right hand side is a type... 
			if(
				is_undefined(this->value.asExpression->rhs) ||
				this->value.asExpression->rhs->type == AST_FunctionDeclaration ||
				this->value.asExpression->rhs->type == AST_ClassDeclaration ||
				this->value.asExpression->lhs->type == AST_BaseDeclaration ||
				this->value.asExpression->rhs->type == AST_EnumDeclaration  ||
				this->value.asExpression->rhs->type == AST_TupleType ||
				this->value.asExpression->rhs->type == AST_GenericType ||
				this->value.asExpression->rhs->type == AST_Namespace ||
				this->value.asExpression->rhs->type == AST_FunctionalType
			) {
				// We cannot clone types themselves..
				ast->value.asExpression->rhs = this->value.asExpression->rhs;
			}

			// We can clone this.
			else {
				ast->value.asExpression->rhs = lmk_ast_cloneWithParent(this->value.asExpression->rhs, parent);
			}

			ast->value.asExpression->op = this->value.asExpression->op;
			ast->value.asExpression->type = this->value.asExpression->type;
			ast->value.asExpression->typeClass = this->value.asExpression->typeClass;
			ast->value.asExpression->typename = lmk_str_cloneString(this->value.asExpression->typename);
		}	break;

		case AST_BooleanLiteral:
		case AST_FloatLiteral:
		case AST_NullLiteral:
		case AST_StringLiteral:
		case AST_IntLiteral:
		case AST_LongLiteral: {
			ast->symbolType = this->symbolType;
		}
		case AST_VariableDeclaration: {
			ast->value.asValue = lmk_alloc_alloc(__arena, sizeof(LmkVariable));
			ast->value.asValue->type = this->value.asValue->type;
			ast->value.asValue->location = this->value.asValue->location;
			ast->value.asValue->typeClass = this->value.asValue->typeClass;
			ast->value.asValue->locker = this->value.asValue->locker;
			ast->value.asValue->initialValue = lmk_ast_cloneWithParent(this->value.asValue->initialValue, parent);
			ast->value.asValue->typename = lmk_str_cloneString(this->value.asValue->typename);
		}	break;

		case AST_FunctionDeclaration: {
			ast->value.asFunction = lmk_alloc_alloc(__arena, sizeof(LmkFunction));
			ast->value.asFunction->children = lmk_ast_cloneChildren(ast, this->value.asFunction->children);
			ast->value.asFunction->locals = this->value.asFunction->locals;
			ast->value.asFunction->params = lmk_ast_cloneChildren(ast, this->value.asFunction->params);
			ast->value.asFunction->returnType = this->value.asFunction->returnType;
			ast->value.asFunction->signature = lmk_str_cloneString(this->value.asFunction->signature);
			ast->value.asFunction->tag = lmk_str_cloneString(this->value.asFunction->tag);
			ast->value.asFunction->template = this->value.asFunction->template;
			ast->value.asFunction->type = this->value.asFunction->type;
			ast->value.asFunction->typename = lmk_str_cloneString(this->value.asFunction->typename);
		}	break;

		case AST_BaseDeclaration: {
			ast->value.asBase = lmk_alloc_alloc(__arena, sizeof(LmkBase));
			ast->value.asBase->functions = lmk_ast_cloneChildren(ast, this->value.asBase->functions);
			ast->value.asBase->template = this->value.asBase->template;
			ast->value.asBase->tag = lmk_str_cloneString(this->value.asBase->tag);
		}	break;

		case AST_ClassDeclaration: {
			ast->value.asClass = lmk_alloc_alloc(__arena, sizeof(LmkClass));
			ast->value.asClass->children = lmk_ast_cloneChildren(ast, this->value.asClass->children);
			ast->value.asClass->dependencies = lmk_ast_cloneChildren(ast, this->value.asClass->dependencies);
			ast->value.asClass->fields = this->value.asClass->fields;
			ast->value.asClass->template = this->value.asClass->template;
			ast->value.asClass->original = this->value.asClass->original;
			ast->value.asClass->base = this->value.asClass->base;
			ast->value.asClass->tag = lmk_str_cloneString(this->value.asClass->tag);
		}	break;

		case AST_FunctionalType: {
			ast->value.asFunctionalType = lmk_alloc_alloc(__arena, sizeof(LmkFunctionalType));
			ast->value.asFunctionalType->flags = this->value.asFunctionalType->flags;
			ast->value.asFunctionalType->signature = lmk_str_cloneString(this->value.asFunctionalType->signature);
			ast->value.asFunctionalType->params = lmk_ast_cloneChildren(ast, this->value.asFunctionalType->params);
			ast->value.asFunctionalType->returnType = this->value.asFunctionalType->returnType;
		}	break;

		case AST_If:
		case AST_While:
		case AST_When: {
			ast->value.asIf = lmk_alloc_alloc(__arena, sizeof(LmkIf));
			ast->value.asIf->children = lmk_ast_cloneChildren(ast, this->value.asIf->children);
			ast->value.asIf->elseBranch = lmk_ast_cloneWithParent(this->value.asIf->elseBranch, parent);
			ast->value.asIf->condition = lmk_ast_cloneWithParent(this->value.asIf->condition, ast);
		}	break;

		case AST_ArrayLiteral:
		case AST_AttributeDeclaration:
		case AST_Else:
		case AST_Forever: 
		case AST_TupleLiteral:
		case AST_TupleType: {
			ast->alias = lmk_str_cloneString(this->alias);
			ast->value.children = lmk_ast_cloneChildren(ast, this->value.children);
		}	break;

		case AST_EnumDeclaration: {
			ast->value.asEnum = lmk_alloc_alloc(__arena, sizeof(LmkEnum));
			ast->value.asEnum->variants = this->value.asEnum->variants;
			ast->value.asEnum->children = lmk_ast_cloneChildren(ast, this->value.asEnum->children);
		}	break;

		case AST_Directive: {
			ast->value.asDirective = lmk_alloc_alloc(__arena, sizeof(LmkStatement));

			// If the right hand side is a type... 
			if(
				this->value.asDirective->dir != ASTDirective_Continue &&
				this->value.asDirective->dir != ASTDirective_Break
			) {
				ast->value.asDirective->arg1 = lmk_ast_cloneWithParent(this->value.asDirective->arg1, parent);
			}

			else {
				ast->value.asDirective->arg1 = this->value.asDirective->arg1;
			}

			ast->value.asDirective->arg2 = lmk_ast_cloneWithParent(this->value.asDirective->arg2, parent);
			ast->value.asDirective->dir = this->value.asDirective->dir;
		}	break;

		case AST_FunctionArgument: {
			ast->value.asArgument = lmk_ast_cloneWithParent(this->value.asArgument, parent);
		}	break;

		case AST_Identifier: {
			ast->value.asIdentifier = lmk_alloc_alloc(__arena, sizeof(LmkIdentifier));
			ast->value.asIdentifier->type = this->value.asIdentifier->type;
			ast->value.asIdentifier->tagged = this->value.asIdentifier->tagged;
			ast->value.asIdentifier->typeClass = this->value.asIdentifier->typeClass;
			ast->value.asIdentifier->typename = lmk_str_cloneString(this->value.asIdentifier->typename);
		}	break;

		default: {
			printf("Cause: %d\n", this->type);
			__lmkPrintError(this->source, "Unknown AST type.", this->line, this->column, true);
		}	break;
	}

	return ast;
}

LmkAst* lmk_ast_clone(LmkAst* this) {
	return lmk_ast_cloneWithParent(this, this->parent);
}

LmkAst* lmk_ast_init(LmkAstType type, LmkAst* parent, LmkAst* context, uint32_t line, uint32_t column) {
	LmkAst* ast = lmk_alloc_alloc(__arena, sizeof(LmkAst));
	ast->type = type;
	ast->emitted = false;
	ast->resolvedType = type;
	ast->line = line;
	ast->column = column;
	ast->source = is_not_undefined(context) ? context->source : null;
	ast->context = context;
	ast->parent = parent;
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
			ast->value.asValue->initialValue = null;
			ast->value.asValue->typename = null;
		}	break;

		case AST_GenericType: {
			ast->value.asGenericType = lmk_alloc_alloc(__arena, sizeof(LmkGenericType));
			ast->value.asGenericType->disallow = false;
			ast->value.asGenericType->filters = null;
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
			ast->value.asFunctionalType->returnType = null;
		}	break;

		case AST_If:
		case AST_While:
		case AST_When: {
			ast->value.asIf = lmk_alloc_alloc(__arena, sizeof(LmkIf));
			ast->value.asIf->children = lmk_vec_init(TypePointer);
			ast->value.asIf->elseBranch = null;
			ast->value.asIf->condition = null;
		}	break;

		case AST_ArrayLiteral:
		case AST_AttributeDeclaration:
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
			ast->value.asDirective = lmk_alloc_alloc(__arena, sizeof(LmkStatement));
			ast->value.asDirective->arg1 = null;
			ast->value.asDirective->arg2 = null;
			ast->value.asDirective->dir = ASTDirective_None;
		}	break;

		case AST_FunctionArgument: {
			ast->value.asArgument = null;
		}	break;

		case AST_Identifier: {
			ast->value.asIdentifier = lmk_alloc_alloc(__arena, sizeof(LmkIdentifier));
			ast->value.asIdentifier->type = 0;
			ast->value.asIdentifier->tagged = null;
			ast->value.asIdentifier->typeClass = null;
			ast->value.asIdentifier->typename = null;
		}	break;

		default: {
			printf("Cause: %d\n", type);
			__lmkPrintError(context->source, "Unknown AST type.", line, column, true);
		}	break;
	}

	return ast;
}

LmkAst* lmk_ast_getParentFunction(LmkAst* this) {
	LmkAst* ast = this;

	while(is_not_undefined(ast) && ast->type != AST_FunctionDeclaration)
		ast = ast->parent; // Just move upward.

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
		for(int i = 0; i < children->length; i++) {
			LmkAst* child = lmk_vec_itemAt(children, i);

			if(lmk_str_equals(child->id, id)) {
				return child;
			}
		}
	}

	else if(this->type == AST_BaseDeclaration) {
		LmkVector* children = this->value.asBase->functions;

		// For each child in this namespace.
		for(int i = 0; i < children->length; i++) {
			LmkAst* child = lmk_vec_itemAt(children, i);

			if(lmk_str_equals(child->id, id)) {
				return child;
			}
		}
	}

	else if(this->type == AST_ClassDeclaration) {
		LmkVector* children = this->value.asClass->children;

		// For each child in this namespace.
		for(int i = 0; i < children->length; i++) {
			LmkAst* child = lmk_vec_itemAt(children, i);

			if(lmk_str_equals(child->id, id)) {
				return child;
			}
		}
	}

	else if(this->type == AST_EnumDeclaration) {
		LmkVector* children = this->value.asEnum->children;

		// For each child in this namespace.
		for(int i = 0; i < children->length; i++) {
			LmkAst* child = lmk_vec_itemAt(children, i);

			if(lmk_str_equals(child->id, id)) {
				return child;
			}
		}
	}

	else if(this->type == AST_FunctionDeclaration) {
		LmkVector* children = this->value.asFunction->children;

		// For each child in this namespace.
		for(int i = 0; i < children->length; i++) {
			LmkAst* child = lmk_vec_itemAt(children, i);

			if(lmk_str_equals(child->id, id)) {
				return child;
			}
		}

		//* Move the children to the function parameters
		children = this->value.asFunction->params;

		//* Now, look through all function parameters.
		for(int i = 0; i < children->length; i++) {
			LmkAst* child = lmk_vec_itemAt(children, i);

			if(lmk_str_equals(child->id, id)) {
				return child;
			}
		}
	}

	else if(this->type == AST_If || this->type == AST_When || this->type == AST_While) {
		// This is fair.
		LmkVector* children = this->value.asIf->children;

		for(int i = 0; i < children->length; i++) {
			LmkAst* child = lmk_vec_itemAt(children, i);

			if(lmk_str_equals(child->id, id)) {
				return child;
			}
		}
	}

	else if(
		this->type == AST_TupleType || this->type == AST_TupleLiteral ||
		this->type == AST_Forever || this->type  == AST_Else ||
		this->type == AST_ArrayLiteral || this->type == AST_AttributeDeclaration
	) {
		// For each child in this namespace.
		Vec(LmkAst*)* children = this->value.children;

		// Something like this.
		for(int i = 0; i < children->length; i++) {
			LmkAst* child = lmk_vec_itemAt(children, i);

			if(lmk_str_equals(child->id, id)) {
				return child;
			}
		}
	}

	else {
		LmkAst* searched = this;

		//? While we have not identified a suitable parent.
		while(
			is_not_undefined(searched) &&
			searched->type != AST_TupleType && searched->type != AST_TupleLiteral &&
			searched->type != AST_Forever && searched->type  != AST_Else && 
			searched->type != AST_ArrayLiteral && searched->type != AST_AttributeDeclaration &&
			searched->type != AST_If && searched->type != AST_When && searched->type != AST_While &&
			searched->type != AST_FunctionDeclaration && searched->type != AST_EnumDeclaration &&
			searched->type != AST_ClassDeclaration && searched->type != AST_BaseDeclaration && 
			searched->type != AST_Namespace 
		) {
			searched = searched->parent;
		}

		//? If this was not found...
		if(is_undefined(searched)) {
			if(this->type == AST_Expression) {
				printf("Expression Type: %d @ [%s](%d, %d)\n", this->value.asExpression->op, lmk_str_toCString(this->source), this->line, this->column);
			}

			else {
				printf("Type: %d @ [%s](%d, %d)\n", this->type, lmk_str_toCString(this->source), this->line, this->column);
			}

			lmk_ast_dumpTree(this);
			*((int*)0xBADB002) = 11; // Trap bruh.
		}

		//? We look for it here instead.
		return lmk_ast_getChild(searched, id, recursive);
	}

	//* If this is recursive
	if(recursive) {
		// Look at the parent again.
		return lmk_ast_getChild(this->parent, id, recursive);
	}

	// We did not find anything. Do not stress us.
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
				lmk_terminateDuplicateUseInScope(child, ast);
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
				lmk_terminateDuplicateUseInScope(child, ast);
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
				lmk_terminateDuplicateUseInScope(child, ast);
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
				lmk_terminateDuplicateUseInScope(child, ast);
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
				lmk_terminateDuplicateUseInScope(child, ast);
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
				lmk_terminateDuplicateUseInScope(child, ast);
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
		if(is_undefined(function) && this->type != AST_AttributeDeclaration) {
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
				lmk_terminateDuplicateUseInScope(found, ast);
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
