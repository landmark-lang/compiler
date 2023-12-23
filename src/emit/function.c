#include <lmc/emit.h>
#include <lmc/console.h>
#include <strings.h>

static void lmk_emit_statementInFunction(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair, int* pIndent);

static inline void lmk_emit_lineIndentation(LmkASTOptimizer* this, LmkString* content, int previous) {
	int indents = previous;

	while(indents > 0) {
		lmk_str_push(content, "\t");
		indents--;
	}
}

static inline void lmk_emit_identifierExpression(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair, boolean noDeref) {
	LmkString* content = pair.content;
	LmkAst* type = lmk_getDataType(this, this->parser, ast);

	//? If this maps to a function declaration
	if(ast->value.asIdentifier->tagged->type == AST_FunctionDeclaration) {
		lmk_str_push_char(content, '&'); // Add the reference character
	}

	//? Fair enough.
	if(str_equals(ast->alias, "this") && !str_equals_any(type->id, (char*[]) { "any", "ByteArray"}, 2) && !noDeref) {
		lmk_str_push(content, "(*");
		lmk_str_pushString(content, lmk_emit_getIdentifier(ast->value.asIdentifier->tagged));
		lmk_str_push_char(content, ')');
	}

	else {
		lmk_str_pushString(content, lmk_emit_getIdentifier(ast->value.asIdentifier->tagged));
	}
}

static inline void lmk_emit_expressionStatement(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair) {
	LmkString* content = pair.content;

	// Fetch these ones.	
	LmkStatement* stmt = ast->value.asDirective;
	LmkAst* arg1 = stmt->arg1;

	//? If this is a return directive...
	if(stmt->dir == ASTDirective_Return) {
		lmk_str_push(content, "return ");
		lmk_emit_expression(this, arg1, pair);
		lmk_str_push(content, ";\n");
	}

	//? If this is a break statement...
	else if(stmt->dir == ASTDirective_Break) {
		lmk_str_push(content, "break;\n");
	}

	//? If this is a continue directive...
	else if(stmt->dir == ASTDirective_Continue) {
		lmk_str_push(content, "continue;\n");
	}
}

static inline void lmk_emit_controlStatement(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair, int* pIndentation) {
	// First, retrieve the content of this AST.
	LmkString* content = pair.content;
	LmkIf* conditional = ast->value.asIf;

	//? If this is a selective conditional statement.
	if(ast->type == AST_If || ast->type == AST_When) {
		lmk_str_push(content, "if(");
	}

	//? Then it can only be a while loop.
	else {
		lmk_str_push(content, "while(");
	}

	// Next, it is time to emit the conditional expression.
	lmk_emit_expression(this, conditional->condition, pair);

	// Next, the opening brace.
	lmk_str_push(content, ") {\n");

	// Increase the amount of indentation by 1.
	*pIndentation += 1;

	// Now for the contents of the conditional body of code...
	for(int i = 0; i < conditional->children->length; i++) {
		// Fetch the current bdy of code to execute.
		LmkAst* code = lmk_vec_itemAt(conditional->children, i);

		// Meh, just emit it as is.
		lmk_emit_lineIndentation(this, content, *pIndentation);
		lmk_emit_statementInFunction(this, code, pair, pIndentation);
	}

	//? If this is a when though...
	if(ast->type == AST_When) {
		lmk_emit_lineIndentation(this, content, *pIndentation);
		lmk_str_push(content, "lmk_exit(0xFEED);\n");
	}

	// Push the closing brace...
	*pIndentation -= 1;
	lmk_emit_lineIndentation(this, content, *pIndentation);
	lmk_str_push(content, "}\n\n");

	//? If this has an else branch...
	if(is_not_undefined(conditional->elseBranch)) {
		LmkAst* elseBranch = conditional->elseBranch;

		// This is fine.
		lmk_emit_lineIndentation(this, content, *pIndentation);
		lmk_str_push(content, "else {\n");

		// Increase the amount of indentation by 1.
		*pIndentation += 1;
		for(int i = 0; i < elseBranch->value.children->length; i++) {
			// Fetch the current bdy of code to execute.
			LmkAst* code = lmk_vec_itemAt(elseBranch->value.children, i);

			// Meh, just emit it as is.
			lmk_emit_lineIndentation(this, content, *pIndentation);
			lmk_emit_statementInFunction(this, code, pair, pIndentation);
		}

		*pIndentation -= 1;
		lmk_emit_lineIndentation(this, content, *pIndentation);
		lmk_str_push(content, "}\n\n");
	}
}

static inline void lmk_emit_foreverStatement(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair, int* pIndentation) {
	LmkString* content = pair.content;

	// This is fine.
	lmk_emit_lineIndentation(this, content, *pIndentation);
	lmk_str_push(content, "while(true) {\n");

	// Increase the amount of indentation by 1.
	*pIndentation += 1;
	for(int i = 0; i < ast->value.children->length; i++) {
		// Fetch the current bdy of code to execute.
		LmkAst* code = lmk_vec_itemAt(ast->value.children, i);

		// Meh, just emit it as is.
		lmk_emit_lineIndentation(this, content, *pIndentation);
		lmk_emit_statementInFunction(this, code, pair, pIndentation);
	}

	*pIndentation -= 1;
	lmk_emit_lineIndentation(this, content, *pIndentation);
	lmk_str_push(content, "}\n\n");
}

static inline void lmk_emit_statementInFunction(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair, int* pIndent) {
	LmkString* content = pair.content;

	//? If this is a variable declaration... let us begin to emit this boy.
	if(ast->type == AST_VariableDeclaration) {
		lmk_emit_variableDeclaration(this, ast, pair);
	}

	//? If this is a directive type statement...
	else if(ast->type == AST_Directive) {
		lmk_emit_expressionStatement(this, ast, pair);
	}

	//? If this is a conditional expression...
	else if(ast->type == AST_If || ast->type == AST_While || ast->type == AST_When) {
		lmk_emit_controlStatement(this, ast, pair, pIndent);
	}

	//? If this is a forever loop...
	else if(ast->type == AST_Forever) {
		lmk_emit_controlStatement(this, ast, pair, pIndent);
	}

	//? If this is an expression in itself...
	else {
		lmk_emit_expression(this, ast, pair);
		lmk_str_push(content, ";\n");
	}
}

static inline void lmk_emit_typecastExpression(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair) {
	LmkString* content = pair.content;

	LmkExpression* expr = ast->value.asExpression;
	LmkAst* value = expr->lhs;
	LmkAst* valueType = lmk_getDataType(this, this->parser, value);
	LmkAst* type = expr->rhs;

	//? If the both sides are number types...
	if(lmk_isNumberType(valueType) && lmk_isNumberType(type)) {
		lmk_str_push(content, "((");
		lmk_str_pushString(content, lmk_emit_typeIdentifier(type));
		lmk_str_push_char(content, ')');
		lmk_emit_expression(this, value, pair);
		lmk_str_push_char(content, ')');
	}

	//? If the type we are casting from is the any type...
	else if(str_equals(valueType->id, "any")) {
		//? If the type on the other side is any or ByteArray
		if((type->flags & ASTFlag_Reference) != ASTFlag_Reference) {
			lmk_str_push(content, "*((");
			lmk_str_pushString(content, lmk_emit_typeIdentifier(type));
			lmk_str_push(content, "*)");

			//? If this is an identifier... 
			if(value->type == AST_Identifier) {
				//! Emit the identifier expression.
				lmk_emit_identifierExpression(this, value, pair, false);
			}

			//? You can emit this expression as it is.
			else {
				lmk_emit_expression(this, value, pair);
			}

			lmk_str_push_char(content, ')');
		}

		//? If this is something of the right type...
		else {
			lmk_str_push_char(content, '(');
			lmk_str_pushString(content, lmk_emit_typeIdentifier(type));
			lmk_str_push_char(content, ')');

			//? If this is an identifier... 
			if(value->type == AST_Identifier) {
				//! We only want to avoid dereferencing it when it points to 'this' instance.
				boolean noDeref = (type->flags & ASTFlag_Reference) == ASTFlag_Reference || str_equals(value->alias, "this");

				//? If we MUST tag a reference to this expression...
				if(!noDeref) {
					lmk_str_push_char(content, '&');
				}

				//! Emit the identifier expression.
				lmk_emit_identifierExpression(this, value, pair, noDeref);
			}

			//? You can emit this expression as it is.
			else {
				lmk_emit_expression(this, value, pair);
			}
		}
	}

	//? If the type we are casting to is the any type.
	else if(str_equals(type->id, "any")) {
		// This is fair.
		lmk_str_push(content, "(std_lmk_any)");

		//? If this is an identifier... 
		if(value->type == AST_Identifier) {
			//! We only want to avoid dereferencing it when it points to 'this' instance.
			boolean noDeref = (valueType->flags & ASTFlag_Reference) == ASTFlag_Reference || str_equals(value->alias, "this");

			//? If we MUST tag a reference to this expression...
			if(!noDeref) {
				lmk_str_push_char(content, '&');
			}

			//! Emit the identifier expression.
			lmk_emit_identifierExpression(this, value, pair, noDeref);
		}

		//? You can emit this expression as it is.
		else {
			lmk_emit_expression(this, value, pair);
		}
	}

	//? If this is a cast from one type to another...
	else {
		LmkFunctionId* id = lmk_fnId_init();
		id->tag = str_clone("from");
		id->signature = str_clone("fn(");
		lmk_str_pushString(id->signature, valueType->alias);
		lmk_str_push_char(id->signature, ')');

		// What we found.
		LmkAst* found =  lmk_emit_locateFunction(this, type, id);

		//? If what we found is not an exported function or does not have the type boolean.
		if(is_undefined(found)) {
			char buffer[512];
			snprintf(
				buffer, 512, "Invalid type cast. The type on the left hand side '%s' cannot be transformed to the type '%s' on the right hand side. Worth noting, it is not allowed to cast to functional types. Consider implementing the `From<%s>` for the type '%s'.",
				lmk_str_toCString(valueType->alias),
				lmk_str_toCString(type->alias),
				lmk_str_toCString(valueType->alias),
				lmk_str_toCString(type->alias)
			);
			__lmkPrintError(value->source, buffer, value->line, value->column, true);
		}

		//? If this is what we found kind of...
		lmk_str_pushString(content, lmk_emit_getIdentifier(found));
		lmk_str_push_char(content, '(');
		lmk_emit_expression(this, value, pair);
		lmk_str_push_char(content, ')');
	}
}

static inline void lmk_emit_typeComparisonOperation(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair) {
	LmkString* content = pair.content;

	// This is fair.
	LmkExpression* expr = ast->value.asExpression;
	LmkAst* value = expr->lhs;
	LmkAst* valueType = lmk_getDataType(this, this->parser, value);
	LmkAst* type = expr->rhs;

	//? If this is an identifier.
	if(ast->type == AST_Identifier) {
		// Push the alias.
		lmk_str_pushString(content, value->alias);

		//* If this is something like a reference bruh...
		if(str_equals(value->alias, "this") || valueType->flags & ASTFlag_Reference) {
			lmk_str_push(content, "->");
		}

		// If this is not a reference type...
		else {
			lmk_str_push_char(content, '.');
		}

		// This is fair.
		lmk_str_push(content, "$type");
	}

	else {
		// Emit the right hand side.
		lmk_emit_expression(this, value, pair);

		//? If this is a reference type...
		if(valueType->flags & ASTFlag_Reference) {
			lmk_str_push(content, "->");
		}

		// If this is not a reference type...
		else {
			lmk_str_push_char(content, '.');
		}

		// This is fair.
		lmk_str_push(content, "$type");
	}

	// Now the right hand side.
	lmk_str_push(content, " == ");

	// Get the type code.
	int64_t typeCode = lmk_emit_typeId(type);

	// Push the string as value to the place for us.
	lmk_str_pushString(content, str_fromInt(typeCode, 10));
}

static inline void lmk_emit_tupleLiteral(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair) {
	LmkString* content = pair.content;

	// First, get the tuple type.
	LmkAst* type = lmk_getDataType(this, this->parser, ast);

	// Next, emit the tuple type.
	lmk_emit_tupleType(this, pair, type);

	// First, push the parenthesis and then the type
	lmk_str_push_char(content, '(');
	lmk_str_pushString(content, lmk_emit_typeIdentifier(type));
	lmk_str_push_char(content, ')');
	
	// Emit the guarding left brace.
	lmk_str_push_char(content, '{');

	// Fetch the list of children
	Vec(LmkAst*)* children = ast->value.children;

	//? Iterate on each child in this place
	for(int i = 0 ; i < children->length; i++) {
		// Get this child.
		LmkAst* item = lmk_vec_itemAt(children, i);

		// For each of the children... we create an identifier.
		lmk_str_push(content, ".$");
		lmk_str_pushString(content, str_fromInt(i, 10));
		lmk_str_push(content, " = ");

		// After that, emit the pair.
		lmk_emit_expression(this, item, pair);

		// Now we can push the right things here.
		if((i + 1) < children->length) {
			lmk_str_push(content, ", ");
		}
	}

	// Emit the guarding right brace.
	lmk_str_push_char(content, '}');
}

static inline void lmk_emit_arrayLiteral(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair) {
	LmkString* content = pair.content;
	LmkVector* children = ast->value.children;
	LmkAst* vectorType = lmk_getDataType(this, this->parser, ast);
	LmkAst* itemType = lmk_getDataType(this, this->parser, lmk_vec_itemAt(children, 0));

	// Create the function ID.
	LmkFunctionId* id = lmk_fnId_init();
	id->tag = str_clone("__new_vector");
	id->signature = str_clone("fn(std::lmk::base::any, std::lmk::base::int32)");

	// Find the constructor...
	LmkAst* vCtor = lmk_emit_locateFunction(this, vectorType, id);

	//? If we did not find this constructor...
	if(is_undefined(vCtor)) {
		__lmkPrintError(ast->source, "Cannot emit this array literal because it is missing the implementation of the required __new_vector(std::lmk::base::any, std::lmk::base:int32) function.", ast->line, ast->column, true);
	}

	//? First, emit the identifier of this method.
	lmk_str_pushString(content, lmk_emit_getIdentifier(vCtor));
	lmk_str_push(content, "((");
	lmk_str_pushString(content, lmk_emit_typeIdentifier(itemType));
	lmk_str_push(content, "[]) { ");

	// This is fair.
	for(int i = 0; i < children->length; i++) {
		// Emit this expression
		LmkAst* item = lmk_vec_itemAt(children, i);

		// Emit this thing immediately.
		lmk_emit_expression(this, item, pair);

		//? If this is not the end...
		if(i + 1 < children->length) {
			lmk_str_push(content, ", ");
		}
	}

	// Close up the literal
	lmk_str_push(content, " }, ");

	// Push the length of this array
	lmk_str_pushString(content, str_fromInt(children->length, 10));

	// Finally, close this up.
	lmk_str_push_char(content, ')');
}

static inline LmkString* lmk_emit_objectReference(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair) {
	// Create the value of the string.
	LmkString* value = lmk_str_init(null, true);

	// This is fair.
	LmkExpression* ref = ast->value.asExpression;
	LmkAst* lhs = ref->lhs;
	LmkAst* rhs = ref->rhs;

	// The data type of the left hand side.
	LmkAst* lhsDataType = lmk_getDataType(this, this->parser, lhs);

	// The emission we would use.
	LmkEmissionPair used = (LmkEmissionPair){ .content = value, .header = pair.header, .filename = pair.content};

	//* Second, if this is a function call on the right hand side.
	if(rhs->type == AST_FunctionCall) {
		LmkFunctionCall* fnCall = rhs->value.asFunctionCall;	
		LmkAst* function = fnCall->parent;

		//? If this is actually a function.
		if(function->type == AST_FunctionDeclaration) {
			//? First, emit the function identifier.
			lmk_str_pushString(value, lmk_emit_getIdentifier(function));
			lmk_str_push_char(value, '(');

			// Get the type of the left hand side.
			LmkAst* lhsType = lmk_getDataType(this, this->parser, lhs);

			//? If this is an identifier that you must emit...
			if(lhs->type == AST_Identifier) {
				//! We only want to avoid dereferencing it when it points to 'this' instance.
				boolean noDeref = str_equals(lhs->alias, "this");

				//? If we MUST tag a reference to this expression and it is not a reference type.
				if(!noDeref && (lhsType->flags & ASTFlag_Reference) != ASTFlag_Reference) {
					lmk_str_push_char(value, '&');
				}

				//! Emit the identifier expression.
				lmk_emit_identifierExpression(this, lhs, used, noDeref);
			}

			else {
				//* Next, we push the instance objects.
				if(!str_equals_any(lhsType->id, (char*[]){ "any", "ByteArray" }, 2)) {
					lmk_str_push_char(value, '&');
				}

				// Emit the expression.
				lmk_emit_expression(this, lhs, used);
			}

			//? If this is not the end of things...
			if(fnCall->params->length > 0) {
				lmk_str_push(value, ", ");
			}

			//* Finally, the arguments are pushed.
			for(int i = 0; i < fnCall->params->length; i++) {
				LmkAst* args = lmk_vec_itemAt(fnCall->params, i);

				//? If args is not undefined, advance it.
				if(is_not_undefined(args)) {				
					if(args->flags & ASTFlag_Reference) {
						lmk_str_push_char(value, '&');
					}

					args = args->value.asArgument;

					// This is nice.
					lmk_emit_expression(this, args, used);
				}

				//? If this still has more parameters to pay attention too...
				if(i + 1 < fnCall->params->length) {
					lmk_str_push(value, ", ");
				}
			}

			//? Emit the closing 
			lmk_str_push_char(value, ')');
		}

		else {
			//* First, emit the value of the left hand side.
			lmk_str_pushString(value, lhs->alias);

			//* If this is something like a reference bruh...
			if(str_equals(lhs->alias, "this") || lhsDataType->flags & ASTFlag_Reference) {
				lmk_str_push(value, "->");
			}

			// If this is not a reference type...
			else {
				lmk_str_push_char(value, '.');
			}

			// Emit the right hand side.
			lmk_emit_expression(this, rhs, used);
		}
	}

	//* Possibly, second, if this is an identifier...
	else if(rhs->type == AST_Identifier) {
		//* First, emit the value of the left hand side.
		lmk_str_pushString(value, lhs->alias);

		//* If this is something like a reference bruh...
		if(str_equals(lhs->alias, "this") || lhsDataType->flags & ASTFlag_Reference) {
			lmk_str_push(value, "->");
		}

		// If this is not a reference type...
		else {
			lmk_str_push_char(value, '.');
		}

		// Emit the right hand side.
		lmk_emit_expression(this, rhs, used);
	}

	//* If this is another object reference.
	else if(rhs->type == AST_ObjectReference) {
		//* First, emit the value of the left hand side.
		lmk_str_pushString(value, lhs->alias);

		//* If this is something like a reference bruh...
		if(str_equals(lhs->alias, "this") || lhsDataType->flags & ASTFlag_Reference) {
			lmk_str_push(value, "->");
		}

		// If this is not a reference type...
		else {
			lmk_str_push_char(value, '.');
		}

		// Assign the initial value of the new RHS.
		LmkAst* reLhs = null;
		LmkAst* reRhs = rhs;
		LmkOp reOp = ast->value.asExpression->op;

		//? While there are still more object references to consume...
		do {
			// Move the left hand side forward.
			reLhs = reRhs->value.asExpression->lhs;

			//* First, emit the value of the left hand side.
			if(reOp == ASTOp_TupleDereference) 
				lmk_str_push_char(value, '$');
			lmk_str_pushString(value, reLhs->alias);

			//* Fetching the data type.
			lhsDataType = lmk_getDataType(this, this->parser, reLhs);

			// Move the expression operation forward.
			reOp = reRhs->value.asExpression->op;

			// Move the right hand side forward.
			reRhs = reRhs->value.asExpression->rhs;

			//* If this is something like a reference bruh...
			if(reRhs->type != AST_FunctionCall) {
				if((str_equals(reLhs->alias, "this") || lhsDataType->flags & ASTFlag_Reference)) 
					lmk_str_push(value, "->");
				else
					lmk_str_push_char(value, '.'); 
			}
		}	while(reRhs->type == AST_ObjectReference);

		//? If the right hand side is an identifier...
		if(reRhs->type == AST_Identifier) {
			if(reOp == ASTOp_TupleDereference) 
				lmk_str_push_char(value, '$');
			lmk_str_pushString(value, reRhs->alias); // Push the identifier.
		}

		//? Else, it is a function.
		else {
			// Keep the value inside here for a bit.
			LmkString* newValue = value;

			// Now, update the variable value.
			value = lmk_str_init(null, true);
			used.content = value;

			// Set up for the function call.
			LmkFunctionCall* fnCall = reRhs->value.asFunctionCall;	
			LmkAst* function = fnCall->parent;

			// This is fair enough.
			if(is_undefined(function)) {
				exit(11);
			}

			//? If this is a procedure function...
			if(function->type == AST_FunctionDeclaration) {
				//? First, emit the function identifier.
				lmk_str_pushString(value, lmk_emit_getIdentifier(function));
				lmk_str_push_char(value, '(');

				// Get the type of the left hand side.
				LmkAst* lhsType = lmk_getDataType(this, this->parser, reLhs);

				//* Next, we push the instance objects.
				if((lhsType->flags & ASTFlag_Reference) != ASTFlag_Reference) {
					lmk_str_push_char(value, '&');
				}

				// Emit the expression.
				lmk_str_pushString(value, newValue);

				//* Finally, the arguments are pushed.
				for(int i = 0; i < fnCall->params->length; i++) {
					LmkAst* args = lmk_vec_itemAt(fnCall->params, i);

					// if this does not exist...
					if(is_undefined(args)) {
						break;
					}

					//? If this still has more parameters to pay attention too...
					if(i < fnCall->params->length) {
						lmk_str_push(value, ", ");
					}

					//? If args is not undefined, advance it.
					if(is_not_undefined(args)) {				
						if(args->flags & ASTFlag_Reference) {
							lmk_str_push_char(value, '&');
						}

						args = args->value.asArgument;

						// This is nice.
						lmk_emit_expression(this, args, used);
					}
				}

				//? Emit the closing 
				lmk_str_push_char(value, ')');
			}

			//? If this is a value function.
			else {
				// First, push this to where you need it to be.
				lmk_str_pushString(value, newValue);

				//* The type of the left hand side.
				LmkAst* lhsType = lmk_getDataType(this, this->parser, reLhs);

				//* If this is something like a reference bruh...
				if(str_equals(reLhs->alias, "this") || lhsType->flags & ASTFlag_Reference) {
					lmk_str_push(value, "->");
				}

				// If this is not a reference type...
				else {
					lmk_str_push_char(value, '.');
				}

				// Emit the right hand side.
				lmk_emit_expression(this, reRhs, used);
			}
		}
	}

	// Return the value of this object reference.
	return value;
}

void lmk_emit_expressionUnit(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair) {
	LmkString* content = pair.content;

	//? If this is an identifier...
	if(ast->type == AST_Identifier) {
		// Fetch the typename.
		lmk_emit_identifierExpression(this, ast, pair, false);
	}

	//? If this is a type name...
	else if(
		ast->type == AST_BaseDeclaration ||
		ast->type == AST_ClassDeclaration ||
		ast->type == AST_EnumDeclaration ||
		ast->type == AST_FunctionalType ||
		ast->type == AST_TupleType
	) {
		lmk_str_pushString(content, lmk_emit_typeIdentifier(ast));
	}

	//? If this is a literal.
	else if(
		ast->type == AST_IntLiteral || ast->type == AST_LongLiteral || 
		ast->type == AST_NullLiteral || ast->type == AST_FloatLiteral ||
		ast->type == AST_StringLiteral || ast->type == AST_BooleanLiteral
	) {
		if(ast->type == AST_StringLiteral) {
			lmk_str_push(content, "lmk_str_new(\"");
		}

		lmk_str_pushString(content, ast->alias);

		if(ast->type == AST_StringLiteral) {
			lmk_str_push(content, "\", ");
			lmk_str_pushString(content, str_fromInt(ast->alias->length, 10));
			lmk_str_push_char(content, ')');
		}
	}

	//? If this is a function call...
	else if(ast->type == AST_FunctionCall) {
		LmkFunctionCall* fnCall = ast->value.asFunctionCall;
		LmkAst* function = fnCall->parent;

		//? First, emit the function identifier.
		lmk_str_pushString(content, lmk_emit_getIdentifier(function));
		lmk_str_push_char(content, '(');

		//? If this is a constructor...
		if(function->symbolType == ASTSymbol_Constructor) {
			LmkAst* parentFunction = lmk_ast_getParentFunction(ast);
			
			//? Now, let us check inside of the 
			if(fnCall->id->constructor && parentFunction->symbolType == ASTSymbol_Constructor) {
				lmk_str_push(content, "this");
			}

			//? This is fair enough.
			else {
				lmk_str_push(content, "null");
			}

			//? If this still has more parameters to pay attention too...
			if(fnCall->params->length > 0) {
				lmk_str_push(content, ", ");
			}
		}

		for(int i = 0; i < fnCall->params->length; i++) {
			LmkAst* args = lmk_vec_itemAt(fnCall->params, i);

			//? If args is not undefined, advance it.
			if(is_not_undefined(args)) {
				if(args->flags & ASTFlag_Reference) {
					lmk_str_push_char(content, '&');
				}

				args = args->value.asArgument;

				// Emit this expression.
				lmk_emit_expression(this, args, pair);
			}

			//? If this still has more parameters to pay attention too...
			if(i + 1 < fnCall->params->length) {
				lmk_str_push(content, ", ");
			}
		}

		//? Emit the closing 
		lmk_str_push_char(content, ')');
	}

	//? If this is a static reference...
	else if(ast->type == AST_StaticReference) {
		LmkExpression* ref = ast->value.asExpression; 
		LmkAst* rhs = ref->rhs;
		lmk_emit_expression(this, rhs, pair);
	}

	//? If this is an object reference...
	else if(ast->type == AST_ObjectReference) {
		LmkString* value = lmk_emit_objectReference(this, ast, pair);
		lmk_str_pushString(content, value);
	}

	//? If this is a tuple literal...
	else if(ast->type == AST_TupleLiteral) {
		lmk_emit_tupleLiteral(this, ast, pair);
	}

	//? If this is an array literal.
	else if(ast->type == AST_ArrayLiteral) {
		lmk_emit_arrayLiteral(this, ast, pair);
	}

	//? If this is something else....
	else {}
}

void lmk_emit_expression(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair) {
	if(ast->type != AST_Expression) {
		lmk_emit_expressionUnit(this, ast, pair);
		return;
	}

	LmkString* content = pair.content;

	// Retrieve this expression.
	LmkExpression* expr = ast->value.asExpression;

	//? If this is a not operation...
	if(expr->op == ASTOp_Not) {
		lmk_str_push_char(content, '!');
	}

	//? If this is a unary negation operation...
	else if(expr->op == ASTOp_UnaryNegate) {
		lmk_str_push_char(content, '-');
	}

	//? If this is a sizeof(t) expression...
	else if(expr->op == ASTOp_SizeOf) {
		lmk_str_push(content, "sizeof(");
		lmk_str_pushString(content, lmk_emit_typeIdentifier(expr->lhs));
		lmk_str_push_char(content, ')');
		return;
	}

	//? If this is a typeof(t) expression...
	else if(expr->op == ASTOp_TypeOf) {
		int64_t typeCode = lmk_emit_typeId(expr->lhs);
		lmk_str_pushString(content, str_fromInt(typeCode, 10));
		return;
	}

	//? This is the typename we are looking for.
	else if(expr->op == ASTOp_Typename) {
		lmk_str_push(content, "lmk_str_new(\"");
		lmk_str_pushString(content, expr->lhs->alias);
		lmk_str_push(content, "\", ");
		lmk_str_pushString(content, str_fromInt(expr->lhs->alias->length, 10));
		lmk_str_push_char(content, ')');
		return;
	}

	//? If this is an async operation...
	else if(expr->op == ASTOp_Async) {
		return;
	}

	//? If this is a typecast expression...
	else if(expr->op == ASTOp_Typecast) {
		lmk_emit_typecastExpression(this, ast, pair);
		return;
	}

	//? If this is a type comparison operation
	else if(expr->op == ASTOp_InstanceOf) {
		lmk_emit_typeComparisonOperation(this, ast, pair);
		return;
	}

	//? First, emit the opening parenthesis for he right grouping behavior, if this is not an assignment.
	if(expr->op != ASTOp_InlineAssign)
		lmk_str_push_char(content,  '(');

	//? If the left hand side is not null...
	if(is_not_undefined(expr->lhs)) {
		lmk_emit_expression(this, expr->lhs, pair);
	}

	//? Now... we check the operator here.
	switch(expr->op) {
		case ASTOp_UnaryNegate:
		case ASTOp_Not:
		case ASTOp_Async: 
		case ASTOp_SizeOf: break;

		case ASTOp_Addition: {
			lmk_str_push(content, " + ");
		}	break;

		case ASTOp_And: {
			lmk_str_push(content, " & ");
		}	break;

		case ASTOp_ConditionalAnd: {
			lmk_str_push(content, " && ");
		}	break;

		case ASTOp_ConditionalOr: {
			lmk_str_push(content, " || ");
		}	break;

		case ASTOp_Divide: {
			lmk_str_push(content, " / ");
		}	break;

		case ASTOp_DivideFloor: {
			lmk_str_push(content, " / ");
		}	break;

		case ASTOp_Equals: {
			lmk_str_push(content, " == ");
		}	break;

		case ASTOp_Greater: {
			lmk_str_push(content, " > ");
		}	break;

		case ASTOp_GreaterOrEqual: {
			lmk_str_push(content, " >= ");
		}	break;

		case ASTOp_InlineAssign: {
			lmk_str_push(content, " = ");
		}	break;

		case ASTOp_LeftShift: {
			lmk_str_push(content, " << ");
		}	break;

		case ASTOp_Lesser: {
			lmk_str_push(content, " < ");
		}	break;

		case ASTOp_LesserOrEqual: {
			lmk_str_push(content, " <= ");
		}	break;

		case ASTOp_Modulo: {
			lmk_str_push(content, " % ");
		}	break;

		case ASTOp_Multiply: {
			lmk_str_push(content, " * ");
		}	break;

		case ASTOp_NotEquals: {
			lmk_str_push(content, " != ");
		}	break;

		case ASTOp_Or: {
			lmk_str_push(content, " | ");
		}	break;

		case ASTOp_RightShift: {
			lmk_str_push(content, " >> ");
		}	break;

		case ASTOp_Subtract: {
			lmk_str_push(content, " - ");
		}	break;

		default: {
			printf("Cause: %d\n", expr->op);
			__lmkPrintError(ast->source, "Unexpected operation", ast->line, ast->column, true);
		}	break;
	}

	//? If the right hand side is not null...
	if(is_not_undefined(expr->rhs)) {
		lmk_emit_expression(this, expr->rhs, pair);
	}

	//? Last, emit the closing parenthesis for the right grouping behavior.
	if(expr->op != ASTOp_InlineAssign)
		lmk_str_push_char(content,  ')');
}

void lmk_emit_functionBody(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair) {
	LmkString* content = pair.content;
	int indentation = 1;

	LmkFunction* fn = ast->value.asFunction;
	Vec(LmkAst*)* children = fn->children;

	// Iterate on each child of this AST.
	for(int i = 0; i < children->length; i++) {
		LmkAst* child = lmk_vec_itemAt(children, i);

		// First, emit the indentation.
		lmk_emit_lineIndentation(this, content, indentation);

		// Emit this statment in function.
		lmk_emit_statementInFunction(this, child, pair, &indentation);
	}
}
