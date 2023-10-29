#include <lmc/parser.h>
#include <lmc/console.h>

void lmk_fix_conditional(LmkParser* this, LmkAst* ast) {
	/*
	//! If this is not a boolean expression...
	if(!lmk_isBoolean(control->condition)) {
		char buffer[1024];
		snprintf(buffer, 1024, "Expected a boolean expression because the validating expression of any if control structure must be a boolean. Instead of '%s', we found a '%s'.", "std::lmk::base::boolean", lmk_getTypename(control->condition)->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}
	*/
}

void lmk_fix_directiveStatement(LmkParser* this, LmkAst* ast) {
	/*LmkStatement* stmt = ast->value.asDirective;
	LmkAst* fun = lmk_parser_getParentFunction(this, ast);
	LmkFunction* function = fun->value.asFunction;
	LmkAst* value = stmt->arg1;
	LmkAst* dataType = lmk_getDataType(value);

	if(stmt->dir == ASTDirective_Return) {
		//* Fix this statement.
		

		//* If this function's type is not undefined.
		if(is_not_undefined(function->returnType)) {
			//! If this type is not coherent with what we expect...
			if(!lmk_str_equals(function->typename, dataType->alias)) {
				char buffer[512];
				snprintf(
					buffer, 512, 
					"The function '%s' cannot return a '%s' because the return type has already been bound as '%s'",
					is_undefined(fun->alias) ? "<?>" : fun->alias->raw, 
					is_undefined(dataType->alias) ? "<?>" : dataType->alias->raw,
					is_undefined(function->typename) ? "<?>" : function->typename->raw);
				__lmkPrintError(this->file, buffer, value->line, value->column, true);
			}
		}

		else {
			function->returnType = dataType;
			function->type = lmk_getValueType(value);
			function->typename = function->returnType->alias;
		}
	}*/
}

void lmk_fix_functionCall(LmkParser* this, LmkAst* ast) {
	/*
	// This is the class in question.
	LmkAst* old = foundClass;

	//? If we found a class in the first instance.
	if(is_not_undefined(old)) {
		foundClass = lmk_ast_getChild(foundClass->context, fnId->tag, false);
	}

	//? If we could not find the substituted class but there was a class in the first place.
	if(is_undefined(foundClass) && is_not_undefined(old)) {
		foundClass = lmk_parser_substituteTypeTemplate(this, context, old, fnId->template);
	}

	// First try to look for the function.
	LmkAst* function = lmk_parser_getSymbol(this, context, fnId->full);

	// If we found a class but no function...
	if(is_not_undefined(foundClass) && is_undefined(function)) {
		function = lmk_ast_getChild(foundClass, fnId->full, false);
	}

	// If this function is not defined.
	if(is_undefined(function)) {
		// Find the parent function.
		LmkAst* fParen = lmk_ast_getParentFunction(context);

		//? If this is undefined.
		if(is_not_undefined(fParen) && lmk_str_equals(fnId->full, fParen->id)) {
			function = fParen;
		}

		//? If this is probably a constructor...
		if(is_undefined(function) && is_not_undefined(foundClass) && foundClass->type == AST_ClassDeclaration) {
			// This should be the function.
			function = lmk_ast_getChild(foundClass, fnId->full, false);
		}

		//? If this is still undefined, then this is probably a variable that is a functional one.
		if(is_undefined(function)) {
			// Look for this.
			function = lmk_parser_getFunctionById(this, context, fnId);
		}
	}

	// If this function is undefined...
	if(is_undefined(function)) {
		char buffer[1024];
		snprintf(buffer, 1024, "We could not locate any function or constructor defined at this scope with the matching identifier '%s'", fnId->full->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Set the type information.
	fnCall->parent = function;
	fnCall->returnType = lmk_getDataType(function);
	fnCall->typename = lmk_getTypename(function);
	*/
}