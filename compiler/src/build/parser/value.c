#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>

static inline uint8_t lmk_getOperatorPrecedence(LmkToken* token) {
	switch(token->type) {
		// For the product type operators.
		case TokenAs:
		case TokenMultiply:
		case TokenDivide:
		case TokenModulus:
		case TokenDivideFloor:
		case TokenPow: {
			return 0;
		}

		// Now... the bitwise operators.
		case TokenBitwiseAnd:
		case TokenBitwiseLShift:
		case TokenBitwiseRShift:
		case TokenBitwiseXor:
		case TokenBitwiseOr: {
			return 1;
		}

		// Now... for the comparison operators.
		case TokenLogicalEquals:
		case TokenLogicalNot:
		case TokenGreater:
		case TokenGreaterOrEqual:
		case TokenLesser:
		case TokenLesserOrEqual: {
			return 2;
		}


		// Now... for the logical relationship operators.
		case TokenLogicalAnd:
		case TokenLogicalOr:
		case TokenInstanceOf: {
			return 3;
		}

		// This is fair enough.
		case TokenPlus:
		case TokenMinus: {
			return 4;
		}

		case TokenAssignConstruct:
		case TokenAssignDivide:
		case TokenAssignEqual:
		case TokenAssignMinus:
		case TokenAssignModulus:
		case TokenAssignMultiply:
		case TokenAssignPlus:
		case TokenAssignWhenNull: {
			return 5;
		}

		default: {
			return 99;
		}
	}
}

static inline boolean lmk_isCompatibleTypecast(LmkExpression* expr) {
	LmkAst* ast  = expr->lhs;
	LmkAst* type = expr->rhs;

	//! If this is a functional type...
	if(type->type == AST_FunctionalType)
		return false;

	//? First, we check for integer types.
	//? Second, the strange condition with 'any' type.
	//? Third, check for generic up-casting (from the base generic model to a substituted type).
	//? Fourth, check for the implementation of the From<?> base.

	//! For now just default to true.
	return true;
}

static inline boolean lmk_ast_isLogicalOperation(LmkAst* ast) {
	if(ast->type != AST_Expression) {
		return false;
	}

	// Fetch the operation directly
	LmkExpression* op = ast->value.asExpression;

	// Return this fair
	return op->op == ASTOp_ConditionalAnd || op->op == ASTOp_ConditionalOr || op->op == ASTOp_Equals || 
		op->op == ASTOp_NotEquals || op->op == ASTOp_Greater || op->op == ASTOp_Lesser || ASTOp_GreaterOrEqual ||
		op->op == ASTOp_LesserOrEqual || op->op == ASTOp_InstanceOf;
}

static inline void lmk_adjustExpressionType(LmkParser* this, LmkAst* ast) {
	if(is_undefined(ast) || ast->value.asExpression->op & ASTOp_InlineAssign || is_not_undefined(ast->value.asExpression->typename)) {
		// We do nothing.
	}

	// Extract the operand
	LmkExpression* op = ast->value.asExpression;

	// If this is a logical operation
	if(lmk_ast_isLogicalOperation(ast)) {
		op->typeClass = lmk_parser_getClassDeclaration(this, ast->context, str_clone("boolean"));
		op->typename = op->typeClass->alias;
		op->type = ValueType_Concrete;
	}

	// if this is a typecast...
	else if(op->op == ASTOp_Typecast) {
		LmkAst* ast = op->lhs;
		LmkAst* type = op->rhs;

		// Check if this is NOT a compatible typecast.
		if(!lmk_isCompatibleTypecast(op)) {
			char buffer[1024];
			snprintf(
				buffer,
				1024, 
				"Invalid type cast. The type on the left hand side '%s' cannot be transformed to the type '%s' on the right hand side. Worth noting, it is not allowed to cast to functional types. Consider implementing the `From<%s>` for the type '%s'.",
				ast->value.asValue->typename->raw,
				type->alias->raw,
				type->alias->raw,
				ast->value.asValue->typename->raw
			);
			__lmkPrintError(this->file, "", ast->line, ast->column, true);
		}

		// Since this is a compatible typecast...
		op->typeClass = type;
		op->typename = type->alias;

		// Set the value type.
		if(type->resolvedType == AST_GenericType) {
			op->type = ValueType_Template;
		}

		else if(type->resolvedType == AST_TupleType) {
			op->type = ValueType_Tuple;
		}

		else if(type->resolvedType == AST_FunctionalType) {
			op->type = ValueType_Functional;
		}

		else {
			op->type = ValueType_Concrete;
		}		
	}

	else {
		op->typeClass = lmk_parser_getClassDeclaration(this, ast->context, str_clone("int"));
		op->typename = op->typeClass->alias;
		op->type = ValueType_Concrete;
	}
}

LmkAst* lmk_parser_parseExpression(LmkParser* this, LmkAst* context) {
	return null;
}

LmkAst* lmk_parser_parseExpressionUnit(LmkParser* this, LmkAst* context) {
	return null;
}

LmkAst* lmk_parser_parseAssignmentOperator(LmkParser* this, LmkAst* context) {
	return null;
}

LmkAst* lmk_parser_parseVariableDeclaration(LmkParser* this, LmkAst* context) {
	// First off, eat the variable declaration.
	lmk_parser_eat(this, TokenLet, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to parse let token.");

	// Now, for the next token in the token stream...
	LmkToken* token = lmk_parser_peek(this, 0); 

	// This is a variable declaration.
	LmkAst* ast = lmk_ast_init(AST_VariableDeclaration, context, token->line, token->column, context->source);
	LmkVariable* var = ast->value.asValue;

	// If the next token is a final modifier...
	if(token->type == TokenFinal) {
		lmk_parser_eat(this, TokenFinal, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to eat the `final` token.");
		ast->flags |= ASTFlag_Final; // This is now final.
		token = lmk_parser_peek(this, 0); // Look ahead again.
	}

	// If the next token is the mutable modifier.
	if(token->type == TokenMutable) {
		lmk_parser_eat(this, TokenMutable, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to eat the `mut` token.");
		ast->flags |= ASTFlag_Mutable; // This is now mutable.
		token = lmk_parser_peek(this, 0); // Look ahead again.
	}

	// Fair enough.
	token = lmk_parser_eat(this, TokenIdentifier, "an identifier to accompany this let expression");
	ast->id = token->value; // Yeah, this is fair enough as our identifier.

	// The data type of this variable.
	LmkString* typeName = null;
	LmkValueType valueType = ValueType_Concrete;
	LmkAst* typeClass = null; // Well... the class that represents the type of this variable.

	// Now, for the stuff that has to do with inline assignments.
	uint32_t op = 0;
	LmkAst* rhs = null;

	// Move to the next token.
	token = lmk_parser_peek(this, 0); // Look ahead by this much.

	// If the next token is a colon
	if(token->type == TokenColon) {
		// First, eat the colon token.
		lmk_parser_eat(this, TokenColon, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to eat the `:` token.");

		// Check what is next.
		token = lmk_parser_peek(this, 0);

		//? If this was declared nullable...
		if(token->type == TokenQuestionMark) {
			ast->flags |= ASTFlag_Nullable;

			// Eat the mutable token
			lmk_parser_eat(this, TokenQuestionMark, "???");

			// Advance.
			token = lmk_parser_peek(this, 0);
		}

		// This is fair enough.
		LmkAst* type = lmk_parser_parseTypeIdentifier(this, context);
		typeName = type->alias;
		typeClass = type;

		// Set the value type.
		if(type->resolvedType == AST_GenericType) {
			valueType = ValueType_Template;
		}

		else if(type->resolvedType == AST_TupleType) {
			valueType = ValueType_Tuple;
		}

		else if(type->resolvedType == AST_FunctionalType) {
			valueType = ValueType_Functional;
		}

		else {
			valueType = ValueType_Concrete;
		}

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);
	}

	// Now to parse any right hand assignment expressions...
	if(token->type == TokenAssignEqual) {
		// Eat the assignment operator token.
		lmk_parser_eat(this, TokenAssignEqual, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to eat a '=' token.");

		// This is now an inline assignment operation.
		op = ASTOp_InlineAssign;

		// Move the token forward.
		token = lmk_parser_peek(this, 0);

		// This is what the rhs is.
		rhs = lmk_parser_parseExpression(this, context);

		// If this is null
		if(is_undefined(rhs)) {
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

		else {
			printf("Cause: %d\n", rhs->type);
			__lmkPrintError(this->file, "Unexpected value for the right hand side of an assignment operation.", token->line, token->column, true);
		}

		// Now, if this already has an assigned data type...
		if(is_not_undefined(typeClass)) {
			goto bailout;
		}
	}

	// Now, before returning...
	bailout:
	lmk_parser_setAliasFromContext(this, context, ast);

	// Assign the data type, typename, operator, and type class to the abstract syntax tree.
	var->typename = typeName;
	var->typeClass = typeClass;
	var->type = valueType;

	//? Into the symbol table you go
	lmk_table_insert(__compiler->symbolTable, ast->id, TypeString, (LmkMapValue) {.as_ref = ast->id});

	//? If this is a global variable, insert it into the symbol table.
	if(context->type == AST_Namespace) {
		lmk_table_insert(__compiler->symbolTable, ast->alias, TypeString, (LmkMapValue) {.as_ref = ast->alias});
	}

	//! Eat the trailing semi-colon. right here and now. 
	lmk_parser_parseEndOfStatement(this);

	//? If we HAVE a right hand side...
	if(is_not_undefined(rhs)) {
		//! First, we do this in case the right hand side has its own unique flags.
		ast->flags |= rhs->flags;

		//! Second, push the declarative AST to the context. This is so that the next assignment operation
		//! is parsed properly.
		lmk_ast_addChild(context, ast);

		// Build this up.
		LmkAst* other = lmk_parser_buildExpression(this, context, op, ast, rhs);
		LmkExpression* expr = other->value.asExpression;

		// Set up the value type.
		expr->type = valueType;
		expr->typeClass = typeClass;
		expr->typename = typeName;

		//* Return the assignment operation after we are done.
		return other;
	}

	//* Then you can just return this lad otherwise.
	return ast;
}
