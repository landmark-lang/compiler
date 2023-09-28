#include <lmc/parser.h>
#include <lmc/build.h>
#include <lmk/console.h>

uint8_t lmk_getOperatorPrecedence(LmkToken* token) {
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

		default: {
			return 99;
		}
	}
}

void lmk_parser_adjustExpressionType(LmkParser* this, LmkAst* context, LmkAst* ast) {
	// Adjust the type information for the LHS
	if(is_undefined(ast) || ast->op & LmkAstOp_InlineAssign) {
		// We do nothing.
	}

	else if(lmk_ast_isLogicalOperation(ast)) {
		ast->dataType = str_clone(lmk_getTypeName(this, str_clone("boolean")));
		ast->typeName = ast->dataType;
		ast->typeClass = lmk_getClassDeclaration(this, context, str_clone("boolean"));
	}

	// if this is a typecast...
	else if(ast->op == LmkAstOp_Typecast) {
		if(ast->rhs->type != LmkAstType_TypeIdentifier && ast->rhs->type != LmkAstType_ClassDefinition) {
			__lmkPrintError(this->file, "Found a typecast expression but the right hand side was not a typename.", ast->rhs->line, ast->rhs->column, true);
		}

		ast->typeName = ast->rhs->typeName;
		ast->typeClass = ast->rhs->typeClass;
		ast->dataType = ast->rhs->dataType;
	}

	// If there is no op
	else if(is_not_undefined(ast->typeName)) {
		// We do nothing.
	}

	else {
		ast->dataType = str_clone(lmk_getTypeName(this, str_clone("int")));
		ast->typeName = ast->dataType;
		ast->typeClass = lmk_getClassDeclaration(this, context, str_clone("int"));
	}
}

LmkAst* lmk_parserUtil_createOperatorCall(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);

	// This is funny...
	LmkAst* ast = lmk_ast_init(LmkAstType_FunctionCall);
	ast->line = token->line;
	ast->column = token->column;
	ast->id = str_clone("$inlineOperator");
	ast->lhs = lmk_ast_init(LmkAstType_Parametric);
	ast->lhs->line = token->line;
	ast->lhs->column = token->column;
	ast->lhs->mutable = false;
	ast->lhs->id = str_clone("$functionArgs");
	ast->lhs->context = ast;
	ast->lhs->children = lmk_vec_init(TypePointer);
	ast->lhs->children->mutable = true;

	// Return the abstract syntax tree.
	return ast;
}

LmkAst* lmk_parser_parseAssignmentExpression(LmkParser* this, LmkAst* context, LmkAst* lhs) {
		// The token currently on top.
	LmkToken* token = lmk_parser_peek(this, 0);

	// If this is not mutable...
	if(!(lhs->flags & LmkAstFlag_Mutable)) {
		__lmkPrintError(this->file, "The left hand side of this expression is not a mutable expression. This means that its value cannot be reassigned, changed, or anything like that.", token->line, token->column, true);
	}

	// If this is an equal to sign
	if(token->type == TokenAssignEqual) {
		lmk_parser_eat(this, TokenAssignEqual, "??? Assign Equal while parsing initialization");

		// Now... initialize this abstract syntax tree and let us be done with it.
		LmkAst* ast = lmk_ast_init(LmkAstType_Statement);
		ast->op = LmkAstOp_InlineAssign;
		ast->line = token->line;
		ast->column = token->column;
		ast->mutable = false;
		ast->lhs = lhs;
		ast->id = str_clone("$assignmentOperation");
		ast->rhs = lmk_parser_parseExpression(this, context);
		ast->symbolType = LmkSymbolType_None;

		// This is nice.
		if(!lmk_str_equals(ast->lhs->dataType, ast->rhs->dataType) && !str_equals(ast->lhs->typeClass->id, "any")) {
			char buffer[1024];
			sprintf(buffer, "Cannot assign the value of the right hand side to the left hand side of this expression. Reason is that the type of the right hand side is '%s' and the type of the left hand side is '%s'", lmk_str_toCString(ast->rhs->dataType), lmk_str_toCString(ast->lhs->dataType));
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		if(ast->rhs->type == LmkAstType_FunctionalType) {
			ast->raw = lmk_str_cloneString(lhs->id);
		}

		return ast;
	}

	else if(token->type == TokenAssignConstruct) {
		return lmk_parser_parseInlineAllocator(this, context, lhs);
	}

	// This is fine
	token = lmk_parser_eat(this, token->type, "???");
	LmkAst* ast = lmk_parserUtil_createOperatorCall(this, context);

	// First... we put the syntax sugar.
	if(is_undefined(lmk_parser_classImplements(lhs->typeClass, str_clone("Assignable")))) {
		char buffer[1024];
		snprintf(buffer, 1024, "The type '%s' does not inherit from the base Assignable. This is required before any instance of a class is allowed to use any of the inline assignment operators ('+=', '-=', '*=', '/=', and '%%=')", lhs->typeClass->alias->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// The identifier of the function in question.
	LmkString* functionId = lmk_str_init(null, true);

	switch(token->type) {
		case TokenAssignDivide: {
			lmk_str_push(functionId, "assignDivide(");
		}	break;

		case TokenAssignMinus: {
			lmk_str_push(functionId, "assignSubtract(");
		}	break;

		case TokenAssignModulus: {
			lmk_str_push(functionId, "assignRemainder(");
		}	break;

		case TokenAssignMultiply: {
			lmk_str_push(functionId, "assignMultiply(");
		}	break;

		case TokenAssignPlus: {
			lmk_str_push(functionId, "assignAdd(");
		}	break;

		default: {
			__lmkPrintError(this->file, "Invalid assignment operator", token->line, token->column, true);
		}	break;
	}

	// Second... we eat the expression at the right hand side.
	LmkAst* rhs = lmk_parser_parseExpression(this, context);

	// Push this to the ID...
	lmk_str_pushString(functionId, rhs->dataType);

	// Push this to the top of that one
	lmk_str_push_char(functionId, ')');

	// Retrieve the invocation function...
	LmkAst* function = lmk_ast_getChildFrom(lhs->typeClass, functionId);

	// Is this broken?
	if(is_undefined(function)) {
		__lmkPrintError(this->file, "Critical error.", token->line, token->column, true);
	}
	
	// Now... we push the object to this first...
	lmk_ast_addChild(ast->lhs, lmk_parseVariableWithHint(this, token, context, lhs));

	// Now... we push the operand second
	lmk_ast_addChild(ast->lhs, rhs);

	// Now... it is time to do your work.
	ast->typeClass = function->typeClass;
	ast->typeName = function->typeName;
	ast->dataType = function->dataType;
	ast->rhs = function;

	// Return this abstract syntax tree.
	return ast;
}

LmkAst* lmk_parser_parseExpressionWithLHS(LmkParser* this, LmkAst* context, LmkToken* token, LmkAst* lhs) {
	if(lmk_is_assignment_operator(token)) {
		return lmk_parser_parseAssignmentExpression(this, context, lhs);
	}

	if(lhs->op != LmkAstOp_Typecast) {
		if(lmk_ast_isLogicalOperation(lhs) && !lmk_is_logical_operator(token)) {
			__lmkPrintError(this->file, "The left hand side of an expression was evaluated to be a logical operation. Therefore, the operation and the right hand side must be logical.", token->line, token->column, true);
		}

		if((lmk_ast_isBitwiseOperation(lhs) || lmk_ast_isArithmeticOperation(lhs)) && lmk_is_logical_operator(token)) {
			__lmkPrintError(this->file, "The left hand side of an expression was evaluated to be a mathematical operation. Therefore, the operation and the right hand side must be mathematical.", token->line, token->column, true);
		}
	}

	// This is what we are returning.
	LmkAst* ast = lmk_ast_init(LmkAstType_Expression);
	ast->line = token->line;
	ast->column = token->column;
	ast->lhs = lhs;
	ast->id = str_clone("$expression");
	ast->op = get_matching_operator(token->type);
	ast->symbolType = LmkSymbolType_Expression;

	// Something like this.
	if(ast->op == LmkAstOp_Typecast) {
		ast->rhs = lmk_parser_parseTypeForDeclaration(this, context); // Parse the expression from this context.
	}

	else {
		ast->rhs = lmk_parser_parseExpression(this, context); // Parse the expression from this context.
	}

	// Adjust the type information of the expression
	lmk_parser_adjustExpressionType(this, context, ast);

	// Return this abstract syntax tree.
	return ast;
}

LmkAst* lmk_parser_parseExpression_0(LmkParser* this, LmkAst* context) {	
	// Start by parsing any expressions in range of a higher order of precedence. For the highest precedence
	// 0, the only possible symbol that can have a higher order of precedence is a statement.
	LmkAst* lhs = lmk_parser_parseStatement(this, context, true);

	LmkToken* token = lmk_parser_peek(this, 0);

	if(token->type == TokenStaticReference) {
		// First, parse structural references...
		lhs = lmk_parser_parseStructuralReference(this, context, lhs);
	}

	// Just shift this forward in case it has any field references.
	lhs = lmk_parser_parseObjectReference(this, context, lhs);

	// Peek to see the token at the very top of this.
	token = lmk_parser_peek(this, 0);

	// If this operator has a precedence of 3.
	if(lmk_getOperatorPrecedence(token) == 0) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "???");

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	// Just return the left hand side.
	return lhs;
}

LmkAst* lmk_parser_parseExpression_1(LmkParser* this, LmkAst* context) {
	// Start by parsing any expressions in range of a higher order of precedence.
	LmkAst* lhs = lmk_parser_parseExpression_0(this, context);

	// Peek to see the token at the very top of this.
	LmkToken* token = lmk_parser_peek(this, 0);

	// Set the type up for this.
	lmk_parser_adjustExpressionType(this, context, lhs);

	// If this operator has a precedence of 1.
	if(lmk_getOperatorPrecedence(token) == 1) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "???");

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	// Just return the left hand side.
	return lhs;	
}

LmkAst* lmk_parser_parseExpression_2(LmkParser* this, LmkAst* context) {
	// Start by parsing any expressions in range of a higher order of precedence.
	LmkAst* lhs = lmk_parser_parseExpression_1(this, context);

	// Peek to see the token at the very top of this.
	LmkToken* token = lmk_parser_peek(this, 0);

	// Set the type up for this.
	lmk_parser_adjustExpressionType(this, context, lhs);

	// If this operator has a precedence of 2.
	if(lmk_getOperatorPrecedence(token) == 2) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "???");

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	// Just return the left hand side.
	return lhs;
}

LmkAst* lmk_parser_parseExpression_3(LmkParser* this, LmkAst* context) {
	// Start by parsing any expressions in range of a higher order of precedence.
	LmkAst* lhs = lmk_parser_parseExpression_2(this, context);

	// Peek to see the token at the very top of this.
	LmkToken* token = lmk_parser_peek(this, 0);

	// Set the type up for this.
	lmk_parser_adjustExpressionType(this, context, lhs);

	// If this operator has a precedence of 3.
	if(lmk_getOperatorPrecedence(token) == 3) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "???");

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	// Just return the left hand side.
	return lhs;
}

LmkAst* lmk_parser_parseExpression_4(LmkParser* this, LmkAst* context) {
	// Start by parsing any expressions in range of a higher order of precedence.
	LmkAst* lhs = lmk_parser_parseExpression_3(this, context);

	// Peek to see the token at the very top of this.
	LmkToken* token = lmk_parser_peek(this, 0);

	// Set the type up for this.
	lmk_parser_adjustExpressionType(this, context, lhs);

	// If this operator has a precedence of 4.
	if(lmk_getOperatorPrecedence(token) == 4) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "???");

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	// This is fair enough.
	if(lmk_is_assignment_operator(token)) {
		return lmk_parser_parseAssignmentExpression(this, context, lhs);
	}

	// Just return the left hand side.
	return lhs;
}

LmkAst* lmk_parser_parseExpression(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* lhs = null;
	boolean alreadyGrouped = token->type == TokenLParen;

	// If this is already grouped
	if(alreadyGrouped) {
		// Eat the left parenthesis.
		lmk_parser_eat(this, TokenLParen, "??????????");
		lhs = lmk_parser_parseExpression(this, context); // The left hand side should typically be an expression parse away.
		lmk_parser_eat(this, TokenRParen, "a closing parenthesis ')' to mark the end of this grouped expression.");
	}

	else {
		// The left hand side here would be some expression that might be at the lowest level of precedence.
		lhs = lmk_parser_parseExpression_4(this, context);
	}

	// Adjust the type of this one now
	lmk_parser_adjustExpressionType(this, context, lhs);

	// Now we look at what comes next after the LHS.
	token = lmk_parser_peek(this, 0);

	// If the next token is still an operator
	if(lmk_is_operator(token)) {
		token = lmk_parser_eat(this, token->type, "??????");

		// If the left hand side was a logical operation and this is not a logical operator....
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	// Well... to catch the potential class references that might be attached to objects.
	return lmk_parser_parseObjectReference(this, context, lhs);
}

LmkAst* lmk_initializeTupleType(LmkParser* this, LmkAst* context, LmkToken* token) {
	LmkAst* ast = lmk_ast_init(LmkAstType_TupleType);
	ast->line = token->line;
	ast->column = token->column;
	ast->id = str_clone("tuple");
	ast->typeClass = lmk_getClassDeclaration(this, context, str_clone("tuple"));
	ast->children = lmk_vec_init(TypePointer);
	ast->children->mutable = true;
	return ast;
}

static LmkAst* lmk_createTemplateForType(LmkAst* key, LmkAst* value) {
	LmkAst* templateGroup = lmk_ast_init(LmkAstType_TemplateDefinition);
	templateGroup->line = 999;
	templateGroup->column = 999;
	templateGroup->mutable = true;
	templateGroup->children = lmk_vec_init(TypePointer);
	templateGroup->children->mutable = true;
	templateGroup->id = str_clone("$templateGroup");


	// Now, let' take the key-value pairs.
	if(is_not_undefined(key)) {
		lmk_ast_addChild(templateGroup, key);
	}

	if(is_not_undefined(value)) {
		lmk_ast_addChild(templateGroup, value);
	}

	// Return this template group
	return templateGroup; // This is the template you are to use.
}

static LmkAst* lmk_implementTemplateForPair(LmkParser* this, LmkAst* context, LmkToken* token, LmkAst* keyType, LmkAst* valueType, char* class) {
	LmkAst* typeClass = lmk_getClassDeclaration(this, context,  str_clone(class));
	LmkAst* template = lmk_createTemplateForType(keyType, valueType);
	template->raw = lmk_str_init(null, true);
	lmk_str_push_char(template->raw, '<');
	lmk_str_pushString(template->raw, keyType->alias);
	lmk_str_push(template->raw, ", ");
	lmk_str_pushString(template->raw, valueType->alias);
	lmk_str_push_char(template->raw, '>');

	LmkString* id = str_clone(class);
	lmk_str_pushString(id, template->raw);

	// This is fair enough
	LmkAst* found = lmk_ast_getChildFrom(typeClass->context, id);

	// Fair enough.
	if(is_undefined(found)) {
		typeClass = lmk_parser_substituteForTemplate(this, context, typeClass, template);
		lmk_str_pushString(typeClass->id, template->raw);
		lmk_str_pushString(typeClass->alias, template->raw);

		// After the final update, insert what was fixed into the symbol table.
		lmk_table_insert(__compiler->symbolTable, typeClass->alias, TypeString, (LmkMapValue) {.as_ref = typeClass->alias});
	}

	else {
		typeClass = found;
	}

	return typeClass;
}

LmkAst* lmk_parser_parseStatement(LmkParser* this, LmkAst* context, boolean standalone) {
	// First, we look at the token on top.
	LmkToken* token = lmk_parser_peek(this, 0);

	// If this is an empty statement
	if(token->type == TokenSemicolon) {
		if(__compiler->warningLevel > LMK_LEVEL_WARNING_NONE) {
			__lmkPrintWarning(this->file, "Found an empty statement (which is basically a stray semicolon)", token->line, token->column);
		}

		// Eat the semicolon
		lmk_parser_eat(this, TokenSemicolon, "????????????");
	}

	else if(token->type == TokenLParen) {
		// At this level, this is all that can happen in a parenthesis.
		return lmk_parser_parseExpression(this, context);
	}

	// If this is a unary negation...
	else if(token->type == TokenMinus) {
		// Eat the token first.
		lmk_parser_eat(this, token->type, "????????????");

		// Now...
		LmkAst* unaryNegation = lmk_ast_init(LmkAstType_Expression);
		unaryNegation->line = token->line;
		unaryNegation->column = token->column;
		unaryNegation->op = LmkAstOp_UnaryNegate;
		unaryNegation->symbolType = LmkSymbolType_Expression;
		unaryNegation->id = str_clone("$std::internal::ops");
		unaryNegation->rhs = lmk_parser_parseExpression(this, context);
		unaryNegation->dataType = unaryNegation->rhs->dataType;
		unaryNegation->typeName = unaryNegation->rhs->typeName;
		unaryNegation->typeClass = unaryNegation->rhs->typeClass;
		return unaryNegation;
	}

	// If this is a unary not operation
	else if(token->type == TokenNot) {
		// Eat the token first.
		lmk_parser_eat(this, token->type, "????????????");

		// Now...
		LmkAst* ast = lmk_ast_init(LmkAstType_Expression);
		ast->line = token->line;
		ast->column = token->column;
		ast->op = LmkAstOp_Not;
		ast->symbolType = LmkSymbolType_Expression;
		ast->id = str_clone("$std::internal::ops");
		ast->rhs = lmk_parser_parseExpression(this, context);
		ast->typeClass = ast->rhs->typeClass;
		return ast;
	}

	// If this is a unary not null operation
	else if(token->type == TokenQuestionMark) {
		// Eat the token first.
		lmk_parser_eat(this, token->type, "????????????");

		// Now...
		LmkAst* ast = lmk_ast_init(LmkAstType_Expression);
		ast->line = token->line;
		ast->column = token->column;
		ast->op = LmkAstOp_UnaryIsNull;
		ast->symbolType = LmkSymbolType_Expression;
		ast->id = str_clone("$std::internal::ops");
		ast->typeClass = lmk_getClassDeclaration(this, context, str_clone("boolean"));
		ast->rhs = lmk_parser_parseExpression(this, context);
		ast->typeName = str_clone(lmk_getTypeName(this, str_clone("boolean")));
		ast->dataType = ast->typeName;
		return ast;
	}

	// If this is an integer literal...
	else if(token->type == TokenLiteralInt) {	// Now...
		LmkAst* ast = lmk_ast_init(LmkAstType_Integer);
		ast->line = token->line;
		ast->column = token->column;
		ast->symbolType = LmkSymbolType_Literal;
		ast->id = str_clone("$raw<int>");
		ast->context = context;
		ast->typeName = str_clone("std::lmk::base::int");
		ast->dataType = ast->typeName;
		ast->typeClass = lmk_getClassDeclaration(this, context, str_clone("int"));
		ast->raw = token->value; // The raw value of this AST.
		
		if(standalone) {
			// Eat the token then.
			lmk_parser_eat(this, token->type, "????????????");
			return ast;
		}

		// Now, attempt to parse a mathematical expression in this context.		
		return lmk_parser_parseExpression(this, context);
	}

	// If this is a floating point literal...
	else if(token->type == TokenLiteralFloat) {	// Now...
		LmkAst* ast = lmk_ast_init(LmkAstType_Float);
		ast->line = token->line;
		ast->column = token->column;
		ast->symbolType = LmkSymbolType_Literal;
		ast->id = str_clone("$raw<float>");
		ast->context = context;
		ast->typeName = str_clone("std::lmk::decimal::float<64>");
		ast->dataType = ast->typeName;
		ast->typeClass = lmk_getClassDeclaration(this, context, str_clone("float"));
		ast->raw = token->value; // The raw value of this AST.

		if(standalone) {
			// Eat the token then.
			lmk_parser_eat(this, token->type, "????????????");
			return ast;
		}

		// Now, attempt to parse a mathematical expression in this context.		
		return lmk_parser_parseExpression(this, context);
	}

	// If this is a String literal...
	else if(token->type == TokenLiteralString) {	// Now...
		LmkAst* ast = lmk_ast_init(LmkAstType_String);
		ast->line = token->line;
		ast->column = token->column;
		ast->symbolType = LmkSymbolType_Literal;
		ast->id = str_clone("$raw<string>");
		ast->typeName = str_clone("std::lmk::base::string");
		ast->context = context;
		ast->dataType = ast->typeName;
		ast->typeClass = lmk_getClassDeclaration(this, context, str_clone("string"));
		ast->raw = token->value; // The raw value of this AST.

		if(standalone) {
			// Eat the token then.
			lmk_parser_eat(this, token->type, "????????????");
			return ast;
		}

		// Now, attempt to parse a mathematical expression in this context.		
		return lmk_parser_parseExpression(this, context);
	}

	// Now for null literals...
	else if(token->type == TokenLiteralNull) {
		LmkAst* ast = lmk_ast_init(LmkAstType_Null);
		ast->line = token->line;
		ast->column = token->column;
		ast->symbolType = LmkSymbolType_Literal;
		ast->id = str_clone("$raw<Nullable>");
		ast->context = context;
		ast->typeName = str_clone("std::lmk::base::Nullable");
		ast->dataType = ast->typeName;
		ast->typeClass = lmk_getClassDeclaration(this, context, str_clone("Nullable"));
		ast->raw = token->value; // The raw value of this AST.

		if(standalone) {
			// Eat the token then.
			lmk_parser_eat(this, token->type, "????????????");
			return ast;
		}

		// Now, attempt to parse a mathematical expression in this context.		
		return lmk_parser_parseExpression(this, context);
	}

	// Now for boolean literals...
	else if(token->type == TokenLiteralBoolean) {
		LmkAst* ast = lmk_ast_init(LmkAstType_Boolean);
		ast->line = token->line;
		ast->column = token->column;
		ast->symbolType = LmkSymbolType_Literal;
		ast->id = str_clone("$raw<boolean>");
		ast->typeName = str_clone("std::lmk::base::boolean");
		ast->context = context;
		ast->dataType = ast->typeName;
		ast->typeClass = lmk_getClassDeclaration(this, context, str_clone("boolean"));
		ast->raw = token->value; // The raw value of this AST.

		if(standalone) {
			// Eat the token then.
			lmk_parser_eat(this, token->type, "????????????");
			return ast;
		}

		// Now, attempt to parse a mathematical expression in this context.		
		return lmk_parser_parseExpression(this, context);
	}

	else if(token->type == TokenTuple) {
		// First, eat the tuple token.
		lmk_parser_eat(this, TokenTuple, "??? TUPLE as Value ???");

		// Next, we eat the opening parenthesis
		lmk_parser_eat(this, TokenLParen, "an opening parenthesis '(' to define the body of this tuple");

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		// Now, to declare a tuple.
		LmkAst* ast = lmk_ast_init(LmkAstType_TupleLiteral);
		ast->line = token->line;
		ast->column = token->column;
		ast->symbolType = LmkSymbolType_Literal;
		ast->id = str_clone("$raw<tuple>");
		ast->context = context;
		ast->typeName = str_clone(lmk_getTypeName(this, str_clone("tuple")));
		ast->dataType = ast->typeName;
		ast->typeClass = lmk_initializeTupleType(this, context, token);
		ast->children = lmk_vec_init(TypePointer);
		ast->children->mutable = true;

		// Make this string so we can keep some kind of unique ID for this tuple.
		LmkString* str = lmk_str_init(lmk_getTypeName(this, str_clone("tuple")), true);
		lmk_str_push_char(str, '(');

		// While this is not the end.
		while(token->type != TokenRParen) {
			// Just add this into the tuple, whatever it is.
			// If this even happens...
			LmkAst* tupleItem = lmk_parser_parseExpression(this, context);

			if(is_undefined(tupleItem->id)) {
				tupleItem->id = str_clone("$tupleItem");
			}

			// Now to push something to this tuple's value.
			lmk_str_pushString(str, tupleItem->dataType);
			lmk_ast_addChild(ast->typeClass, tupleItem->typeClass);

			// Move the token forward once more.
			token = lmk_parser_peek(this, 0);

			// If we find a comma...
			if(token->type == TokenComma) {
				// Now to push something to this tuple's value.
				lmk_str_push(str, ", ");

				// Eat the comma
				lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the body of a tuple literal.\n");

				// Move forward and push this to the list of parameters.
				token = lmk_parser_peek(this, 0);
			}

			// This is what we to the top.
			lmk_vec_push(ast->children, tupleItem);
		}

		// Push the closing parenthesis
		lmk_str_push_char(str, ')');

		if(ast->children->length < 1) {
			__lmkPrintError(this->file, "A tuple must have a length that is greater than or equal to 1.", token->line, token->column, true);
		}

		// After pushing the closing parenthesis... do not forget that this is the raw form of the tuple.
		ast->raw = str;
		ast->typeClass->typeName = str;
		ast->typeClass->dataType = str;

		// Eat the closing parenthesis
		lmk_parser_eat(this, TokenRParen, "a right parenthesis ')' to close the body of this tuple literal");

		// Eat the 
		return ast;
	}

	// Parsing array literals now...
	else if(token->type == TokenLBracket) {
		// Next, we eat the opening parenthesis
		lmk_parser_eat(this, TokenLBracket, "an opening bracket '[' to define the start of this array literal");

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		// Now, to declare a tuple.
		LmkAst* ast = lmk_ast_init(LmkAstType_ArrayLiteral);
		ast->line = token->line;
		ast->column = token->column;
		ast->symbolType = LmkSymbolType_Literal;
		ast->id = str_clone("$raw<array>");
		ast->typeName = str_clone(lmk_getTypeName(this, str_clone("array")));
		ast->context = context;
		ast->children = lmk_vec_init(TypePointer);
		ast->children->mutable = true;

		LmkString* arrayType = str_clone("array<");
		LmkAst* type = null;

		// While this is not the end.
		while(token->type != TokenRBracket) {
			// Just add this into the tuple, whatever it is.
			// If this even happens...
			LmkAst* arrayItem = lmk_parser_parseExpression(this, context);

			if(is_undefined(arrayItem->id)) {
				arrayItem->id = str_clone("$arrayItem");
			}

			if(is_undefined(type)) {
				type = arrayItem->typeClass;
			}

			else if(str_equals(type->typeClass->id, "any") && !lmk_str_equals(type->typeClass->alias, arrayItem->typeClass->alias)) {
				type = lmk_getClassDeclaration(this, context, str_clone("any"));
			}

			// Move the token forward once more.
			token = lmk_parser_peek(this, 0);

			// If we find a comma...
			if(token->type == TokenComma) {
				// Eat the comma
				lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the body of an array literal.\n");

				// Move forward and push this to the list of parameters.
				token = lmk_parser_peek(this, 0);
			}

			// This is what we to the top.
			lmk_vec_push(ast->children, arrayItem);
		}

		// Eat the closing parenthesis
		lmk_parser_eat(this, TokenRBracket, "a right bracket ']' to close the body of this array literal");

		lmk_str_pushString(arrayType, type->dataType);
		lmk_str_push_char(arrayType, '>');

		// Assign this to our datatype.
		ast->dataType = arrayType;

		// Assign the type.
		// Save the state of the cursor then reset it.
		LmkAst* typeClass = lmk_getClassDeclaration(this, context,  str_clone("array"));
		LmkAst* template = lmk_createTemplateForType(type, null);
		template->raw = lmk_str_substring(arrayType, lmk_str_firstIndexOf(arrayType, str_clone("<")), -1);

		// Check this out.
		LmkAst* found = lmk_ast_getChildFrom(typeClass->context, arrayType);

		// Fair enough.
		if(is_undefined(found)) {
			typeClass = lmk_parser_substituteForTemplate(this, context, typeClass, template);
			lmk_str_pushString(typeClass->id, template->raw);
			lmk_str_pushString(typeClass->alias, template->raw);

			// This is fair enough.
			typeClass->context->children->mutable = true;
			lmk_ast_addChild(typeClass->context, typeClass);
			lmk_table_insert(__compiler->symbolTable, typeClass->alias, TypeString, (LmkMapValue) {.as_ref = typeClass->alias});
		}

		else {
			typeClass = found;
		}

		// Set the typeClass
		ast->typeClass = typeClass;

		// Eat the 
		return ast;
	}

	// Parsing Map literals now. 
	else if(token->type == TokenLBrace) {
		// Next, we eat the opening parenthesis
		lmk_parser_eat(this, TokenLBrace, "an opening curly brace '{' to define the start of this Map-type literal");

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		// Now, to declare a tuple.
		LmkAst* ast = lmk_ast_init(LmkAstType_MapLiteral);
		ast->line = token->line;
		ast->column = token->column;
		ast->symbolType = LmkSymbolType_Literal;
		ast->id = str_clone("$raw<Map>");
		ast->typeName = str_clone(lmk_getTypeName(this, str_clone("Map")));
		ast->dataType = ast->typeName;
		ast->context = context;
		ast->children = lmk_vec_init(TypePointer);
		ast->children->mutable = true;
		
		// The key type and value type.
		LmkAst* keyType = null;
		LmkAst* valueType = null;

		// While this is not the end.
		while(token->type != TokenRBrace) {
			LmkString* pairType = lmk_str_init(lmk_getTypeName(this, str_clone("KeyPair")), true);
			lmk_str_push_char(pairType, '<');

			// Just add this into the tuple, whatever it is.
			// If this even happens...
			LmkAst* mapKey = lmk_parser_parseExpression(this, context);

			if(is_undefined(mapKey->id)) {
				mapKey->id = str_clone("$keyPair_Key");
			}

			if(is_undefined(keyType)) {
				keyType = mapKey->typeClass;
			}

			else if(!str_equals(keyType->typeClass->id, "any") && !lmk_str_equals(keyType->typeClass->alias, mapKey->typeClass->alias)) {
				keyType = lmk_getClassDeclaration(this, context, str_clone("any"));
			}

			// Push this as the LHS of the pair type.
			lmk_str_pushString(pairType, mapKey->dataType);
			lmk_str_push(pairType, ", ");

			// Move the token forward once more.
			token = lmk_parser_peek(this, 0);

			// Eat the colon for this Map type
			lmk_parser_eat(this, TokenColon, "a colon that separates the key from the value of this key pair");

			// Just add this into the tuple, whatever it is.
			// If this even happens...
			LmkAst* mapValue = lmk_parser_parseExpression(this, context);

			if(is_undefined(mapValue->id)) {
				mapValue->id = str_clone("$keyPair_Value");
			}

			if(is_undefined(valueType)) {
				valueType = mapKey->typeClass;
			}

			else if(!str_equals(valueType->typeClass->id, "any") && !lmk_str_equals(valueType->typeClass->alias, mapValue->typeClass->alias)) {
				valueType = lmk_getClassDeclaration(this, context, str_clone("any"));
			}

			// Push this as the RHS of the pair type.
			lmk_str_pushString(pairType, mapValue->dataType);
			lmk_str_push_char(pairType, '>');

			// This is a keypair.
			LmkAst* keyPair = lmk_ast_init(LmkAstType_KeyPair);
			keyPair->line = token->line;
			keyPair->column = token->column;
			keyPair->dataType = pairType;
			keyPair->id = str_clone("$keyPair");
			keyPair->typeClass = lmk_implementTemplateForPair(this, context, token, keyType, valueType, "KeyPair");;
			keyPair->typeName = pairType;
			keyPair->dataType = pairType;

			// Move this forward by one step too.
			token = lmk_parser_peek(this, 0);

			// If we find a comma...
			if(token->type == TokenComma) {
				// Eat the comma
				lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the body of a Map-type literal.\n");

				// Move forward and push this to the list of parameters.
				token = lmk_parser_peek(this, 0);
			}

			// This is what we to the top.
			lmk_vec_push(ast->children, keyPair);
		}

		// Eat the closing parenthesis
		lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this Map-type literal");

		// This is good.
		ast->typeClass =  lmk_implementTemplateForPair(this, context, token, keyType, valueType, "Map");
		ast->dataType = ast->typeClass->dataType;

		// Eat the 
		return ast;	
	}

	else if(token->type == TokenAsync) {
		// First, eat the async keyword.
		lmk_parser_eat(this, TokenAsync, "???????");

		// Let us check what is next
		token = lmk_parser_peek(this, 0);

		int flag = 0;

		// This one....
		if(token->type == TokenMultiply) {
			lmk_parser_eat(this, TokenMultiply, "????");
			flag = LmkAstFlag_AsyncVoid;
		}

		else if(token->type == TokenPow) {
			lmk_parser_eat(this, TokenPow, "????");
			flag = LmkAstFlag_AsyncStream;
		}

		else {
			flag = LmkAstFlag_Async;
		}

		// Next, parse what comes after.
		LmkAst* function = lmk_parseFunctionAsValue(this, context);
		function->flags |= flag; // Make this asynchronous
		return function; // Return it afterwards.
	}

	else if(token->type == TokenFunction) {
		return lmk_parseFunctionAsValue(this, context);
	}

	else if(token->type == TokenThis) {
		if(standalone) {
			// First, eat the 'this' token.
			lmk_parser_eat(this, TokenThis, "??? THIS while parsing statement");

			// Do these next.
			LmkAst* parent = context->context;
			LmkAst* function = context;

			// While this is outside of it.
			while(parent->type != LmkAstType_ClassDefinition && parent->type != LmkAstType_AttributeDefinition &&  parent->type != LmkAstType_BaseDefinition) {
				// Advance first.
				function = parent; // Yeah, you are the parent.
				parent = parent->context;

				// If this is not defined...
				if (is_undefined(parent)) {
					__lmkPrintError(this->file, "The 'this' keyword is only valid when used inside a class or base body.", token->line, token->column, true);
				}
			}

			// This is fair enough...
			LmkAst* lhs = lmk_ast_getSymbolById(function, str_clone("this"));

			// If this does not contain a reference to this and this 
			if(is_undefined(lhs) || lhs->flags & LmkAstFlag_Static) {
				__lmkPrintError(this->file, "Found 'this' keyword inside a static function. Well... you can only use the 'this' keyword if you made it the first parameter when you were defining your class function — mutable or not.", token->line, token->column, true);
			}
		
			// We want to capture all object references too.
			lhs = lmk_parser_parseObjectReference(this, context, lhs);
			return lhs;
		}

		else {
			return lmk_parser_parseExpression(this, context);
		}
	}

	else if(token->type == TokenSuper) {
		// If this is standalone
		if (standalone) {
			// First, eat the 'Self' token.
			lmk_parser_eat(this, TokenSuper, "??? Base while parsing statement");

			// Do these next.
			LmkAst* parent = context->context;

			// While this is outside of it.
			while(parent->type != LmkAstType_ClassDefinition && parent->type != LmkAstType_BaseDefinition) {
				// Advance first.
				parent = parent->context;

				// If this is not defined...
				if (is_undefined(parent)) {
					__lmkPrintError(this->file, "The 'Self' keyword is only valid when used inside a class or base body.", token->line, token->column, true);
				}
			}

			if(is_undefined(parent->lhs)) {
				__lmkPrintError(this->file, "The `Base` keyword can only be used inside a base implementation.", token->line, token->column, true);
			}

			// Capture the static references
			return lmk_parser_parseStructuralReference(this, parent->lhs, parent->lhs);
		}

		else {
			return lmk_parser_parseExpression(this, context);
		}
	}

	else if(token->type == TokenSelf) {
		LmkToken* token = lmk_parser_peek(this, 1);

		if(token->type == TokenLParen) {
			if(standalone) {
				LmkAst* assignment = lmk_ast_init(LmkAstType_Statement);
				assignment->line = token->line;
				assignment->column = token->column;
				assignment->op = LmkAstOp_InlineAssign;
				assignment->id = str_clone("$updateThis");
				assignment->lhs = lmk_ast_getChildFrom(context, str_clone("this"));

				// This is fair enough.
				if(is_undefined(assignment->lhs)) {
					__lmkPrintError(this->file, "The `Self` constructor literal can only be used DIRECTLY in the body of a class. It is not allowed to reside inside a branch or anything like that.", token->line, token->column, true);
				}

				// Now... shift the left hand side.
				assignment->lhs = lmk_parseVariableWithHint(this, token, context, assignment->lhs);

				// This is also fair enough.
				assignment->rhs = lmk_parser_parseFunctionCall(this, context);

				// This is fair enough
				return assignment;
			}

			else {
				return lmk_parser_parseExpression(this, context);
			}
		}

		// If this is standalone
		if (standalone) {
			// First, eat the 'Self' token.
			lmk_parser_eat(this, TokenSelf, "??? Self while parsing statement");

			// Look at whatever is on top.
			token = lmk_parser_peek(this, 0);

			// Do these next.
			LmkAst* parent = context->context;

			// While this is outside of it.
			while(parent->type != LmkAstType_ClassDefinition && parent->type != LmkAstType_BaseDefinition) {
				// Advance first.
				parent = parent->context;

				// If this is not defined...
				if (is_undefined(parent)) {
					__lmkPrintError(this->file, "The 'Self' keyword is only valid when used inside a class or base body.", token->line, token->column, true);
				}
			}

			// Capture the static references
			return lmk_parser_parseStructuralReference(this, parent, parent);
		}

		else {
			return lmk_parser_parseExpression(this, context);
		}
	}

	else if(token->type == TokenIdentifier) {
		// Look ahead for what may come next. It is usually probably an opening parenthesis which would make it
		// a function call, or a '::' which would make it a static object reference or a '.' which would make it a
		// field object reference.
		LmkToken* lookAhead = lmk_parser_peek(this, 1);

		// If this is a constructor reference...
		if(lookAhead->type == TokenLesser) {
			// If this is 
			LmkAst* objective = lmk_parser_getSymbolById(this, context, token->value);

			// This is quit sad.
			if(is_undefined(objective)) {
				objective = lmk_parser_getSymbolByRaw(this, context, token->value);
			}

			if(is_undefined(objective)) {
				char buffer[512];
				sprintf(buffer, "Use of an undeclared type with the name '%s'. All class fields and variables must be declared at a given scope before their first use.\n", lmk_str_toCString(token->value));
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			// If this is undefined?, 
			if(objective->type == LmkAstType_ClassDefinition || objective->type == LmkAstType_FunctionDeclaration) {
				return lmk_parser_parseFunctionCall(this, context);			
			}

			else {
				goto $LastRetreat;
			}
		}

		else if(lookAhead->type == TokenLParen) {
			if(standalone) { // We only parse function calls as standalone values.
				return lmk_parser_parseFunctionCall(this, context);
			}

			else {
				return lmk_parser_parseExpression(this, context);
			}
		}

		// This is just a NORMAL identifier.
		else {
			$LastRetreat:// First, we check if it is a template.
			if(true){}
			LmkAst* template = lmk_getTemplateFromScope(context, token->value);
			
			// If it is a template...
			if(is_not_undefined(template)) {
				token = lmk_parser_eat(this, TokenIdentifier, "????");
				return template;
			}

			// First, we get the variable this identifier represents at this context.
			LmkAst* var = lmk_parser_getSymbolById(this, context, token->value);

			// If there is no such variable at this scope..
			if(is_undefined(var)) {
				char buffer[512];
				sprintf(buffer, "Use of an undeclared field or variable with the name '%s'. All class fields and variables must be declared at a given scope before their first use.\n", lmk_str_toCString(token->value));
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			// If this is a namespace alias...
			if(var->type == LmkAstType_Namespace) {
				// First, eat the identifier.
				token = lmk_parser_eat(this, TokenIdentifier, "???");
				
				// Parse the structural references and leave it at that.
				return lmk_parser_parseStructuralReference(this, context, var);
			}

			// If this is not a variable but some kind of type declaration...
			if(var->type == LmkAstType_ClassDefinition || var->type == LmkAstType_BaseDefinition || var->type == LmkAstType_EnumDeclaration) {
				LmkAst* type = lmk_parser_parseTypeForDeclaration(this, context);

				// Return the typeClass
				return type->typeClass;
			}

			// If we did find the identifier...
			LmkAst* ast = lmk_ast_init(LmkAstType_Identifier);
			ast->column = token->column;
			ast->line = token->line;
			ast->context = context;
			ast->alias = var->alias;
			ast->dataType = var->dataType;
			ast->dependencies = var->dependencies;
			ast->directive = var->directive;
			ast->flags = var->flags;
			ast->id = token->value;
			ast->mutable = var->mutable;
			ast->op = var->op;
			ast->scope = var->scope;
			ast->symbolType = var->symbolType;
			ast->typeClass = var->typeClass;
			ast->typeName = var->typeName;
			ast->attributes = var->attributes;
			ast->lhs = var;
			ast->rhs = var->rhs;

			if(standalone) {
				// First, eat the identifier.
				token = lmk_parser_eat(this, TokenIdentifier, "???");

				// Parse the subscript operator here...
				return lmk_parser_parseSubscriptOperator(this, context, lmk_parser_parseObjectReference(this, context, ast));
			}

			else {
				// Then return an expression.
				return lmk_parser_parseExpression(this, context);
			}
		}
	}

	else {
		char buffer[1024];
		sprintf(buffer, "Unexpected token '%s'. Expected an identifier, tuple literal, array literal, value function, boolean literal, integer literal, null literal, string literal, array offset, function call, and so on.", lmk_str_toCString(token->value));
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	return null;	
}
