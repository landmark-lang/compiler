#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>

LmkString* lmk_getTypename(LmkAst* ast) {
	if(is_undefined(ast)) {
		return null;
	}

	else if(ast->type == AST_Identifier) {
		return lmk_getTypename(ast->value.tagged);
	}

	else if(ast->type == AST_FunctionCall) {
		return ast->value.asFunctionCall->typename;
	}

	else if(ast->type == AST_FunctionDeclaration) {
		return ast->value.asFunction->typename;
	}

	else if(ast->type == AST_Expression || ast->type == AST_StaticReference || ast->type == AST_ObjectReference) {
		return ast->value.asExpression->typename;
	}

	else {
		return ast->value.asValue->typename;
	}
}

LmkAst* lmk_getDataType(LmkAst* ast) {
	if(is_undefined(ast)) {
		return null;
	}

	else if(ast->type == AST_Identifier) {
		return lmk_getDataType(ast->value.tagged);
	}

	else if(ast->type == AST_FunctionCall) {
		return ast->value.asFunctionCall->returnType;
	}

	else if(ast->type == AST_FunctionDeclaration) {
		return ast->value.asFunction->returnType;
	}

	else if(ast->type == AST_Expression || ast->type == AST_StaticReference || ast->type == AST_ObjectReference) {
		return ast->value.asExpression->typeClass;
	}

	else {
		return ast->value.asValue->typeClass;
	}
}

LmkValueType lmk_getValueType(LmkAst* ast) {
	if(is_undefined(ast)) {
		return ValueType_Concrete;
	}

	else if(ast->type == AST_Identifier) {
		return lmk_getValueType(ast->value.tagged);
	}

	else if(ast->type == AST_FunctionCall) {
		return lmk_getValueType(ast->value.asFunctionCall->parent);
	}

	else if(ast->type == AST_FunctionDeclaration) {
		return ast->value.asFunction->type;
	}

	else if(ast->type == AST_Expression || ast->type == AST_StaticReference || ast->type == AST_ObjectReference) {
		return ast->value.asExpression->type;
	}

	else {
		return ast->value.asValue->type;
	}
}

boolean lmk_isBoolean(LmkAst* ast) {
	if(is_undefined(ast)) {
		return false;
	}

	else if(ast->type == AST_Identifier) {
		return lmk_isBoolean(ast->value.tagged);
	}

	else if(ast->type == AST_FunctionCall) {
		return str_equals(ast->value.asFunctionCall->typename, "std::lmk::base::boolean");
	}

	else if(ast->type == AST_FunctionDeclaration) {
		return false;
	}

	else if(ast->type == AST_Expression || ast->type == AST_StaticReference || ast->type == AST_ObjectReference) {
		return str_equals(ast->value.asExpression->typename, "std::lmk::base::boolean");
	}

	else {
		return str_equals(ast->value.asValue->typename, "std::lmk::base::boolean");
	}
}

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

static inline boolean lmk_ast_isLogicalOperation(LmkAst* ast) {
	if(ast->type != AST_Expression) {
		return false;
	}

	// Fetch the operation directly
	LmkExpression* op = ast->value.asExpression;

	// Return this fair
	return op->op == ASTOp_ConditionalAnd || op->op == ASTOp_ConditionalOr || op->op == ASTOp_Equals || 
		op->op == ASTOp_NotEquals || op->op == ASTOp_Greater || op->op == ASTOp_Lesser || 
		op->op == ASTOp_GreaterOrEqual || op->op == ASTOp_LesserOrEqual || op->op == ASTOp_InstanceOf || op->op == ASTOp_UnaryIsNull;
}

static inline boolean lmk_ast_isBitwiseOperation(LmkAst* ast) {
	if(ast->type != AST_Expression) {
		return false;
	}

	// Fetch the operation directly
	LmkExpression* op = ast->value.asExpression;

	// Return this fair
	return op->op == ASTOp_Not || op->op == ASTOp_And || op->op == ASTOp_Or || op->op == ASTOp_Xor ||
	op->op == ASTOp_LeftShift || op->op == ASTOp_RightShift;
}

static inline boolean lmk_ast_isArithmeticOperation(LmkAst* ast) {
	if(ast->type != AST_Expression) {
		return false;
	}

	// Fetch the operation directly
	LmkExpression* op = ast->value.asExpression;

	// Return this fair
	return op->op == ASTOp_Addition || op->op == ASTOp_Divide || op->op == ASTOp_DivideFloor|| 
	op->op == ASTOp_Modulo || op->op == ASTOp_Multiply || op->op == ASTOp_RaiseToPower ||
	op->op == ASTOp_Subtract || op->op == ASTOp_UnaryNegate;
}

static inline void lmk_adjustExpressionType(LmkParser* this, LmkAst* ast) {
	if(is_undefined(ast) || ast->value.asExpression->op & ASTOp_InlineAssign || is_not_undefined(ast->value.asExpression->typename)) {
		// We do nothing.
		return;
	}

	// Extract the operand
	LmkExpression* op = ast->value.asExpression;

	// if this is a typecast...
	if(op->op == ASTOp_Typecast) {
		LmkAst* type = op->rhs;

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

	// If this is a numeric operation.
	else if(lmk_ast_isBitwiseOperation(ast) || lmk_ast_isArithmeticOperation(ast)) {
		op->typeClass = lmk_parser_getClassDeclaration(this, ast->context, str_clone("int"));
		op->typename = op->typeClass->alias;
		op->type = ValueType_Concrete;
	}

	// If this is a logical operation.
	else {
		op->typeClass = lmk_parser_getClassDeclaration(this, ast->context, str_clone("boolean"));
		op->typename = op->typeClass->alias;
		op->type = ValueType_Concrete;
	}
}

LmkAst* lmk_parser_parseSubscriptOperator(LmkParser* this, LmkAst* context, LmkAst* lhs) {
	// Look at the next token.
	LmkToken* token = lmk_parser_peek(this, 0);

	//? If this is not a subscript operation...
	if(token->type != TokenLBracket) {
		return lhs;
	}

	// Do the subscript operation.
	lmk_parser_eat(this, TokenLBracket, "the '[' token to start a subscript operation");

	// Move forward.
	LmkAst* ast = lmk_ast_init(AST_Expression, context, token->line, token->column, context->source);
	LmkExpression* expr = ast->value.asExpression;
	expr->op = ASTOp_Subscript;
	expr->lhs = lhs;
	expr->rhs = lmk_parser_parseExpression(this, context);

	// Parse the end of the subscript operation.
	lmk_parser_eat(this, TokenRBracket, "the ']' token to end a subscript operation");

	// Return the AST.
	return ast;
}

static inline LmkAst* lmk_parser_parseExpressionWithLHS(LmkParser* this, LmkAst* context, LmkToken* token, LmkAst* lhs) {
	// First, build the expression
	LmkOp opCode = lmk_getMatchingOperator(token->type);
	LmkAst* ast = lmk_parser_buildExpression(this, context, opCode, lhs, null);
	LmkExpression* expr = ast->value.asExpression;

	// Something like this.
	if(expr->op == ASTOp_Typecast) {
		expr->rhs = lmk_parser_parseTypeIdentifier(this, context); // Parse the expression from this context.
	}

	else {
		expr->rhs = lmk_parser_parseExpression(this, context); // Parse the expression from this context.
	}

	// Adjust the type information of the expression
	lmk_adjustExpressionType(this, ast);

	// Return this abstract syntax tree.
	return lmk_parser_parseSubscriptOperator(this, context, ast);
}

static LmkAst* lmk_parser_parseExpression_L0(LmkParser* this, LmkAst* context) {
	// First, parse the fundamental unit of this expression.
	LmkAst* lhs = lmk_parser_parseExpressionUnit(this, context);

	// If this is an operator..
	LmkToken* token = lmk_parser_peek(this, 0);

	// This is interesting.
	if(lmk_getOperatorPrecedence(token) == 0) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "Critical error from " __FILE__);

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	return lhs;
}

static LmkAst* lmk_parser_parseExpression_L1(LmkParser* this, LmkAst* context) {
	// First, parse the fundamental unit of this expression.
	LmkAst* lhs = lmk_parser_parseExpression_L0(this, context);

	// If this is an operator..
	LmkToken* token = lmk_parser_peek(this, 0);

	// This is interesting.
	if(lmk_getOperatorPrecedence(token) == 1) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "Critical error from " __FILE__);

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	return lhs;
}

static LmkAst* lmk_parser_parseExpression_L2(LmkParser* this, LmkAst* context) {
	// First, parse the fundamental unit of this expression.
	LmkAst* lhs = lmk_parser_parseExpression_L1(this, context);

	// If this is an operator..
	LmkToken* token = lmk_parser_peek(this, 0);

	// This is interesting.
	if(lmk_getOperatorPrecedence(token) == 2) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "Critical error from " __FILE__);

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	return lhs;
}

static LmkAst* lmk_parser_parseExpression_L3(LmkParser* this, LmkAst* context) {
	// First, parse the fundamental unit of this expression.
	LmkAst* lhs = lmk_parser_parseExpression_L2(this, context);

	// If this is an operator..
	LmkToken* token = lmk_parser_peek(this, 0);

	// This is interesting.
	if(lmk_getOperatorPrecedence(token) == 3) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "Critical error from " __FILE__);

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	return lhs;
}

static LmkAst* lmk_parser_parseExpression_L4(LmkParser* this, LmkAst* context) {
	// First, parse the fundamental unit of this expression.
	LmkAst* lhs = lmk_parser_parseExpression_L3(this, context);

	// If this is an operator..
	LmkToken* token = lmk_parser_peek(this, 0);

	// This is interesting.
	if(lmk_getOperatorPrecedence(token) == 4) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "Critical error from " __FILE__);

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	return lhs;
}

LmkOp lmk_getMatchingOperator(TokenType token_type) {
	switch(token_type) {
		case TokenPlus: {
			return ASTOp_Addition;
		}
		
		case TokenMinus: {
			return ASTOp_Subtract;
		}

		case TokenDivide: {
			return ASTOp_Divide;
		}
		
		case TokenDivideFloor: {
			return ASTOp_DivideFloor;
		}

		case TokenMultiply: {
			return ASTOp_Multiply;
		}
		
		case TokenPow: {
			return ASTOp_RaiseToPower;
		}

		case TokenModulus: {
			return ASTOp_Modulo;
		}


		// Now... for logical operators.
		case TokenLogicalAnd: {
			return ASTOp_ConditionalAnd;
		}

		case TokenLogicalOr: {
			return ASTOp_ConditionalOr;
		}

		case TokenLogicalEquals: {
			return ASTOp_Equals;
		}

		case TokenLogicalNot: {
			return ASTOp_NotEquals;
		}

		case TokenGreater: {
			return ASTOp_Greater;
		}

		case TokenGreaterOrEqual: {
			return ASTOp_GreaterOrEqual;
		}

		case TokenLesser: {
			return ASTOp_Lesser;
		}

		case TokenLesserOrEqual: {
			return ASTOp_LesserOrEqual;
		}

		case TokenInstanceOf: {
			return ASTOp_InstanceOf;
		}



		// Now, onto bitwise operation.
		case TokenBitwiseAnd: {
			return ASTOp_And;
		}

		case TokenBitwiseLShift: {
			return ASTOp_LeftShift;
		}

		case TokenBitwiseOr: {
			return ASTOp_Or;
		}

		case TokenBitwiseRShift: {
			return ASTOp_RightShift;
		}

		case TokenBitwiseXor: {
			return ASTOp_Xor;
		}

		case TokenNot: {
			return ASTOp_Not;
		}


		// The lone operator and the one which performs a type cast.
		case TokenAs: {
			return ASTOp_Typecast;
		}



		// For the assignment operators...
		case TokenAssignPlus: {
			return ASTOp_AssignAdd;
		}

		case TokenAssignConstruct: {
			return ASTOp_AssignConstruct;
		}

		case TokenAssignDivide: {
			return ASTOp_AssignDivide;
		}

		case TokenAssignEqual: {
			return ASTOp_InlineAssign;
		}

		case TokenAssignMinus: {
			return ASTOp_AssignSubtract;
		}

		case TokenAssignModulus: {
			return ASTOp_AssignRemainder;
		}

		case TokenAssignMultiply: {
			return ASTOp_AssignMultiply;
		}

		case TokenAssignWhenNull: {
			return ASTOp_TernaryWhenNull;
		}

		default: {
			return 0;
		}
	}
}

LmkAst* lmk_parser_parseExpression(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* lhs = null;

	//? If this is a unary NOT expression
	if(token->type == TokenNot) {
		lmk_parser_eat(this, TokenNot, "the '!' token. From " __FILE__);
		lhs = lmk_parser_buildExpression(this, context, ASTOp_Not, lmk_parser_parseExpressionUnit(this, context), null);

		// Fix this.
		lmk_adjustExpressionType(this, lhs);
	}

	//? The unary negation operation.
	else if(token->type == TokenMinus) {
		lmk_parser_eat(this, TokenMinus, "the '-' token. From " __FILE__);
		lhs = lmk_parser_buildExpression(this, context, ASTOp_UnaryNegate, lmk_parser_parseExpression(this, context), null);

		// Fix this.
		lmk_adjustExpressionType(this, lhs);
	}

	//? If this is a unary not expression.
	else if(token->type == TokenQuestionMark) {
		lmk_parser_eat(this, TokenQuestionMark, "the '?' token. From " __FILE__);
		lhs = lmk_parser_buildExpression(this, context, ASTOp_UnaryIsNull, lmk_parser_parseExpressionUnit(this, context), null);

		// Fix this.
		lmk_adjustExpressionType(this, lhs);
	}

	else {
		// The left hand side here would be some expression that might be at the lowest level of precedence.
		lhs = lmk_parser_parseExpression_L4(this, context);
	}

	// Look forward.
	token = lmk_parser_peek(this, 0);

	// This is fair enough.
	if(lmk_isOperator(token)) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "Critical error from " __FILE__);

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);	
	}

	// This is fair enough.
	return lmk_parser_parseSubscriptOperator(this, context, lhs);
}

LmkAst* lmk_parser_parseAssignmentOperator(LmkParser* this, LmkAst* context, LmkAst* lhs) {
	// Get the token at the top.
	LmkToken* token = lmk_parser_peek(this, 0);

	//! If this is not mutable...
	if((lhs->flags & ASTFlag_Mutable) != ASTFlag_Mutable) {
		__lmkPrintError(this->file, "The left hand side of this expression is not a mutable expression. This means that its value cannot be reassigned, changed, or anything like that.", token->line, token->column, true);
	}

	// Eat the next token.
	token = lmk_parser_eat(this, token->type, "the '=', ':=', '+=', '-=', '*=', '/=', or '%=' operator");

	// Since this is mutable...
	LmkOp op = lmk_getMatchingOperator(token->type);

	// Parse the right hand side.
	LmkAst* rhs = lmk_parser_parseExpression(this, context);

	// If you want to assign a null value to a non null type...
	if(rhs->type == AST_NullLiteral && (lhs->flags & ASTFlag_Nullable) != ASTFlag_Nullable) {
		__lmkPrintError(this->file, "The left hand side cannot be assigned the value on the right hand side. Attempted to assign a null value to a non-nullable variable.", token->line, token->column, true);
	}

	// Return the built expression.
	return lmk_parser_buildExpression(this, context, op, lhs, rhs);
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

	// Now, before returning...
	lmk_parser_setAliasFromContext(this, context, ast);

	// The data type of this variable.
	LmkString* typeName = null;
	LmkValueType valueType = ValueType_Concrete;
	LmkAst* typeClass = null; // Well... the class that represents the type of this variable.

	// Now, for the stuff that has to do with inline assignments.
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

		// This is what the rhs is.
		rhs = lmk_parser_parseExpression(this, context);

		//! First, we do this in case the right hand side has its own unique flags.
		ast->flags |= rhs->flags;
	}

	//? If this variable declaration specified no type... and has no initial value.
	if(is_undefined(rhs) && is_undefined(typeClass)) {
		__lmkPrintError(this->file, "A variable declaration is only allowed to omit its type information when it has an initial value", token->line, token->column, true);
	}

	// Assign the data type, typename, operator, and type class to the abstract syntax tree.
	var->typename = typeName;
	var->typeClass = typeClass;
	var->type = valueType;
	var->initialValue = rhs;

	//* Then you can just return this lad otherwise.
	return ast;
}
