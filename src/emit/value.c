#include <lmc/parser.h>
#include <lmc/console.h>

static inline boolean lmk_isNumber(LmkAst* ast) {
	if(ast->type == AST_FunctionCall) {
		return str_equals_any(ast->value.asFunctionCall->typename, (char*[]){ "std::lmk::base::int", "std::lmk::base::byte", "std::lmk::base::long", "std::lmk::base::float", "std::lmk::base::very_precise"}, 5);
	}

	else if(ast->type == AST_FunctionDeclaration) {
		return false;
	}

	else if(ast->type == AST_Expression || ast->type == AST_StaticReference || ast->type == AST_ObjectReference) {
		return str_equals_any(ast->value.asExpression->typename, (char*[]){ "std::lmk::base::int", "std::lmk::base::byte", "std::lmk::base::long", "std::lmk::base::float", "std::lmk::base::very_precise"}, 5);
	}

	else {
		return str_equals_any(ast->value.asValue->typename, (char*[]){ "std::lmk::base::int", "std::lmk::base::byte", "std::lmk::base::long", "std::lmk::base::float", "std::lmk::base::very_precise"}, 5);
	}
}

static inline boolean lmk_isAny(LmkAst* ast) {
	if(ast->type == AST_FunctionCall) {
		return str_equals(ast->value.asFunctionCall->typename, "std::lmk::base::any");
	}

	else if(ast->type == AST_FunctionDeclaration) {
		return false;
	}

	else if(ast->type == AST_Expression || ast->type == AST_StaticReference || ast->type == AST_ObjectReference) {
		return str_equals(ast->value.asExpression->typename, "std::lmk::base::any");
	}

	else {
		return str_equals(ast->value.asValue->typename, "std::lmk::base::any");
	}
}

static inline boolean lmk_isNumberType(LmkAst* ast) {
	return str_equals_any(ast->alias, (char*[]){ "std::lmk::base::int", "std::lmk::base::byte", "std::lmk::base::long", "std::lmk::base::float", "std::lmk::base::very_precise"}, 5);
}

static inline boolean lmk_isCompatibleTypecast(LmkExpression* expr) {
	/*LmkAst* ast  = expr->lhs;
	LmkAst* type = expr->rhs;
	LmkAst* astDataType = lmk_getDataType(ast);

	//! If this is a functional type...
	if(type->type == AST_FunctionalType)
		return false;

	// You are not allowed to cast.
	if(str_equals_any(lmk_getTypename(ast), (char*[]){ "null", "undefined" }, 2))
		return false;

	//? First, we check for number types.
	if(lmk_isNumber(ast) && lmk_isNumberType(type)) {
		return true;
	}

	//? Second, the strange condition with 'any' type.
	if(lmk_isAny(ast) || str_equals(type->alias, "std::lmk::base::any")) {
		return true;
	}

	//! If this is not a class declaration... it's impossible to move forward.
	if(astDataType->type != AST_ClassDeclaration || type->type != AST_ClassDeclaration) {
		return false;
	}

	//? Third, check for generic downcasting (from the base generic model to a substituted type).		
	if(astDataType == type->value.asClass->original) {
		//* Generic down-casting is detected when the type of the expression is discovered to be the generic base
		//* of the type on the right hand side.
		return true;
	}

	//? Fourth, check for the implementation of the To<?> base.
	LmkString* alias = lmk_str_init(null, true);
	lmk_str_push(alias, "std::lmk::base::To<");
	lmk_str_pushString(alias, astDataType->alias);
	lmk_str_push_char(alias, '>');

	// This is fair.	
	if(lmk_parser_classImplements(type, alias))
		return true;

	//! Then it is not a compatible typecast.
	return false;*/
}

void lmk_fix_expression(LmkAst* ast) {
	/*if(lmk_isBoolean(lhs) && !lmk_isLogicalOperator(token)) {
		__lmkPrintError(this->file, "The left hand side of an expression was evaluated to be a logical operation. Therefore, the operation and the right hand side must be logical.", token->line, token->column, true);
	}

	if((lmk_ast_isBitwiseOperation(lhs) || lmk_ast_isArithmeticOperation(lhs)) && lmk_isLogicalOperator(token)) {
		__lmkPrintError(this->file, "The left hand side of an expression was evaluated to be a mathematical operation. Therefore, the operation and the right hand side must be mathematical.", token->line, token->column, true);
	}
	
	// Check if this is NOT a compatible typecast.
	if(!lmk_isCompatibleTypecast(op)) {
		char buffer[1024];
		snprintf(
			buffer,
			1024, 
			"Invalid type cast. The type on the left hand side '%s' cannot be transformed to the type '%s' on the right hand side. Worth noting, it is not allowed to cast to functional types. Consider implementing the `To<%s, %s>` for the type '%s'.",
			lmk_getTypename(ast)->raw,
			type->alias->raw,
			lmk_getTypename(ast)->raw,
			type->alias->raw,
			lmk_getTypename(ast)->raw
		);
		__lmkPrintError(this->file, buffer, ast->line, ast->column, true);
	}
	*/
}

void lmk_fix_assignmentOperator(LmkAst* ast) {
	/*
	// If the left and right hand sides are not equivalent..
	if(!lmk_str_equals(lmk_getTypename(lhs), lmk_getTypename(rhs))) {
		char buffer[1024];
		snprintf(buffer, 1024, "The left hand side cannot be assigned the value on the right hand side. The type '%s' does not equal to the type '%s'", lmk_getTypename(lhs)->raw, lmk_getTypename(rhs)->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}
	*/
}

void lmk_fix_Something() {
	// If this is null
	/*if(is_undefined(rhs)) {
		__lmkPrintError(this->file, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). RHS of assignment operation returned an undefined pointer.", token->line, token->column, true);
	}

	// This is fair enough.
	if(rhs->type == AST_ClassDeclaration || rhs->type == AST_BaseDeclaration || rhs->type == AST_EnumDeclaration) {
		__lmkPrintError(this->file, "The right hand side of an expression can never denote a type.", token->line, token->column, true);
	}

	// If this is an identifier for something else.
	if(rhs->type == AST_Identifier) {
		rhs = rhs->value.tagged; // Reference the original variable directly.
		typeClass = rhs->value.asValue->typeClass;
		valueType = rhs->value.asValue->type;
		typeName  = typeClass->alias;
	}

	else if(rhs->type == AST_FunctionCall) {
		typeClass = rhs->value.asFunctionCall->returnType;

		// Set the value type.
		if(typeClass->resolvedType == AST_GenericType) {
			valueType = ValueType_Template;
		}

		else if(typeClass->resolvedType == AST_TupleType) {
			valueType = ValueType_Tuple;
		}

		else if(typeClass->resolvedType == AST_FunctionalType) {
			valueType = ValueType_Functional;
		}

		else {
			valueType = ValueType_Concrete;
		}

		typeName = typeClass->alias;
	}

	else if(rhs->type == AST_Expression || rhs->type == AST_StaticReference || rhs->type == AST_ObjectReference) {
		typeClass	= rhs->value.asExpression->typeClass;
		valueType	= rhs->value.asExpression->type;
		typeName	= typeClass->alias;
	}

	else if(rhs->type == AST_FunctionDeclaration) {
		typeClass = rhs->value.asFunction->returnType;
		typeName = typeClass->alias;

		// Set the value type.
		if(typeClass->resolvedType == AST_GenericType) {
			valueType = ValueType_Template;
		}

		else if(typeClass->resolvedType == AST_TupleType) {
			valueType = ValueType_Tuple;
		}

		else if(typeClass->resolvedType == AST_FunctionalType) {
			valueType = ValueType_Functional;
		}

		else {
			valueType = ValueType_Concrete;
		}
	}

	else if(rhs->symbolType == ASTSymbol_Literal) {
		typeClass = rhs->value.asValue->typeClass;
		valueType = rhs->value.asValue->type;
		typeName  = typeClass->alias;
	}

	else {
		printf("Cause: %d\n", rhs->type);
		__lmkPrintError(this->file, "Unexpected value for the right hand side of an assignment operation.", token->line, token->column, true);
	}

	// Now, if this already has an assigned data type...
	if(is_not_undefined(typeClass) && !lmk_str_equals(lmk_getTypename(rhs), typeClass->alias)) {
		char buffer[1024];
		snprintf(buffer, 1024, "The left hand side cannot be assigned the value on the right hand side. The type '%s' does not equal to the type '%s'", lmk_getTypename(rhs)->raw, typeClass->alias->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}*/	
}