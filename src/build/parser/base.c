#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>

static inline
LmkModifiers lmk_parser_eatModifiers(LmkParser* this) {
	LmkToken* token = lmk_parser_peek(this, 0);
	uint32_t flags = 0;
	uint32_t scope = 0;

	// Eat this guy right up.
	forever {
		// First, check out namespace level access-level specifiers
		if(token->type == TokenScopeNamespace) {
			// If the scope has already been set.
			if(scope & ASTScope_Internal || scope & ASTScope_Declared) {
				__lmkPrintError(this->file, "Duplicate use of access level modifier at the namespace context.", token->line, token->column, true);
			}

			// Since we have not found anything yet...
			if(str_equals(token->value, "internal")) {
				scope |= ASTScope_Internal;
			}

			else {
				scope |= ASTScope_Declared;
			}
		}

		// If this is the unsafe tokens.
		else if(token->type == TokenUnsafe) {
			if(flags & ASTFlag_Unsafe) {
				__lmkPrintError(this->file, "As convenient as an unsafe unsafe symbol would sound, well, it does not exist... yet. 👀", token->line, token->column, true);
			}

			flags |= ASTFlag_Unsafe;
		}

		// If this is the foreign token.
		else if(token->type == TokenExternal) {
			if(flags & ASTFlag_External) {
				__lmkPrintError(this->file, "As convenient as an foreign foreign symbol would sound, well, it does not exist... yet. 👀", token->line, token->column, true);
			}

			flags |= ASTFlag_External;
		}

		else if(token->type == TokenScopeClass) {
			if(scope & ASTScope_Exclusive || scope & ASTScope_Classified || scope & ASTScope_Public) {
				__lmkPrintError(this->file, "Duplicate use of access level modifier at the type context.", token->line, token->column, true);
			}

			if(str_equals(token->value, "public")) {
				scope |= ASTScope_Public;
			}

			else if(str_equals(token->value, "exclusive")) {
				scope |= ASTScope_Exclusive;
			}

			else {
				scope |= ASTScope_Classified;
			}
		}

		// Destroy the loop
		else {
			// End the loop.
			break;
		}

		//* If you made it this far, eat the token.
		lmk_parser_eat(this, token->type, "???");
		token = lmk_parser_peek(this, 0);
	}

	//? If this had no class-level access specifiers.
	if(!(scope & ASTScope_Exclusive || scope & ASTScope_Classified || scope & ASTScope_Public)) {
		scope |= ASTScope_Exclusive;
	}

	//* Return the modifiers.
	return (LmkModifiers) {
		.flags = flags,
		.scope = scope,
	};
}

static inline
LmkAst* lmk_parser_parseImplementationBody(LmkParser* this, LmkAst* context, LmkAst* class) {
	return lmk_parser_parseClassBody(this, context, class);
}

LmkAst* lmk_parser_parseBaseDeclaration(LmkParser* this, LmkAst* context) {
	// First, eat the class token.
	lmk_parser_eat(this, TokenBase, "the `base` token to signify the start of the declaration of a base");

	// Second, declare the AST.
	LmkToken* token = lmk_parser_eat(this, TokenIdentifier, "a valid identifier that denotes the name of this base that is being declared");

	// Now... this is fine.
	LmkAst* ast = lmk_ast_init(AST_BaseDeclaration, context, context, token->line, token->column);
	ast->id = lmk_str_cloneString(token->value);
	lmk_parser_setAliasFromContext(this, context, ast); // Set the alias of this class.

	// Now... let us check this identifier to see if it is a reserved word and this declaration was not made inside the base namespace.
	if(!lmk_ast_isValidId(ast->id)) {
		if(!lmk_str_equals(context->alias, lmk_ast_expectedLocation(ast->id))) {
			char buffer[512];
			snprintf(buffer, 512, "Illegal identifier. The identifier '%s' is reserved for a Landmark type or base and is not allowed for use by a user-level app or library.", token->value->raw);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
			return null;
		}

		// Since this is kind of valid...
		ast->flags |= ASTFlag_Native; // This is now native.
	}

	//* The tag of this class is the value we see next.
	ast->value.asBase->tag = token->value;

	// This is fair enough.
	// Look to what is next...
	token = lmk_parser_peek(this, 0);

	//* If this is a template type...
	if(token->type == TokenLesser) {
		ast->value.asBase->template = lmk_parser_parseTemplateDeclaration(this, context);
		token = lmk_parser_peek(this, 0); // GO ahead one more time
	}

	// Next, parse the body of this base.
	if(token->type == TokenSemicolon) {
		lmk_parser_eat(this, TokenSemicolon, "Huh... could not eat the semicolon when declaring a base. How strange.");
	}

	// Then we expect to see an opening brace
	else {
		// First eat the opening brace...
		lmk_parser_eat(this, TokenLBrace, "a left curly brace '{' to mark the start of the body of this base");
		token = lmk_parser_peek(this, 0); // Advance like this.

		// While this is not at the end
		while(token->type != TokenRBrace) {
			LmkAst* statement = lmk_parser_parseBaseBody(this, ast); // First, parse this statement

			// Add this statement to this guy.
			lmk_ast_addChild(ast, statement);

			// Then... look ahead.
			token = lmk_parser_peek(this, 0);
		}

		// After everything eat the closing curly brace
		lmk_parser_eat(this, TokenRBrace, "a right curly brace '}' to mark the end of the body of this base declaration");
	}

	// Next, return the AST.
	return ast;
}

LmkAst* lmk_parser_parseBaseBody(LmkParser* this, LmkAst* context) {
	LmkModifiers modifiers = lmk_parser_eatModifiers(this);
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast = null;

	if(token->type == TokenAnnotation) {
		Vec(LmkAst*)* attributes = lmk_parser_parseAttributeReference(this, context);
		ast = lmk_parser_parseBaseBody(this, context);
		ast->attributes = attributes;
	}

	else {
		ast = lmk_parser_parseFunctionDeclaration(this, context->type == AST_Namespace ? context : context->context, context);
	}

	// Now, add the necessary information.
	ast->flags |= modifiers.flags;
	ast->scope |= modifiers.scope;

	return ast;
}

void lmk_parser_parseBaseImplementation(LmkParser* this, LmkAst* context) {
	lmk_parser_eat(this, TokenImplement, "expected `impl` from " __FILE__ " and we did not find it to eat");

	// First name we would eat would be the base name.
	LmkToken* token = lmk_parser_peek(this, 0);

	// This is fun.
	LmkAst* base = lmk_parser_parseTypeIdentifier(this, context, context);

	// If this is undefined or it is not a base.
	if(is_undefined(base) || base->resolvedType != AST_BaseDeclaration) {
		char buffer[512];
		sprintf(buffer, "Unexpected identifier '%s'. That symbol name does not denote a base therefore it cannot be utilized in a impl-for block.", token->value->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// This is fair enough.
	lmk_parser_eat(this, TokenFor, "the 'on' token to separate ");

	// Look ahead, again.
	token = lmk_parser_peek(this, 0);

	// So, next, we eat the class.
	LmkAst* class = lmk_parser_parseTypeIdentifier(this, context, context);

	// This is interesting.
	if(is_undefined(class) || class->resolvedType != AST_ClassDeclaration) {
		char buffer[512];
		sprintf(buffer, "Unexpected identifier '%s'. That symbol name does not denote a base therefore it cannot be utilized in a impl-for block.", token->value->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// If this has a generic template and the generic templates do not have the same number of unsatisfied entries.
	if(is_not_undefined(class->value.asClass->template) 
		 && class->value.asClass->template->unsatisfiedEntries != class->value.asBase->template->unsatisfiedEntries
		 && class->value.asClass->template->unsatisfiedEntries != 0) {
		char buffer[512];
		snprintf(buffer, 512, "The base '%s' does not have the name number of unsatisfied template types with the class '%s' in this base implementation (found %u but expected %u). When handling generic types,  not only must the base must have the same number of unsatisfied generic types with the class but it is also required that the names of the generic types in the base match that used when declaring the class as applicable.", base->alias->raw, class->alias->raw, base->value.asBase->template->unsatisfiedEntries, class->value.asClass->template->unsatisfiedEntries);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);		
	}

	//! If this has already been imported.
	if(lmk_parser_classImplements(class, base->alias)) {
		char buffer[512];
		snprintf(buffer, 512, "Found duplicate implementation of a base. The class '%s' has already implemented the base '%s'.", class->alias->raw, base->alias->raw);
		__lmkPrintError(this->file, buffer, token->line,  token->column, true);
	}

	//! Next, we check if the base is the 'Box' type.
	if(str_equals(base->alias, "std::lmk::base::Box") 
		&& (is_undefined(class->value.asClass->template) || class->value.asClass->template->list->length != 1)) {
		__lmkPrintError(this->file, "No class is allowed to inherit from the 'std::lmk::base::Box' type if it is not a generic class that has just 1 overridable type.", token->line, token->column, true);
	}

	//* We bind the base so that everything just proceeds to make sense if any functions try to access members of the base.
	LmkAst* previousBase = class->value.asClass->base;
	class->value.asClass->base = base;

	// Look at what we have on top.
	token = lmk_parser_peek(this, 0);

	if(token->type == TokenSemicolon) {
		lmk_parser_eat(this, TokenSemicolon, "a ';' to denote the end of this import statement. This is an internal error from " __FILE__ ". Report this immediately.");
	}

	else {
		lmk_parser_eat(this, TokenLBrace, "a left curly brace '{' to mark the start of the body of this base implementation.");
		token = lmk_parser_peek(this, 0); // Advance like this.

		// While this is not at the end
		while(token->type != TokenRBrace) {
			LmkAst* statement = lmk_parser_parseImplementationBody(this, context, class); // First, parse this statement

			// Add this statement to this guy.
			lmk_ast_addChild(class, statement);

			// Then... look ahead.
			token = lmk_parser_peek(this, 0);
		}

		// After everything... we iterate on each child inside the base to confirm if it was implemented.
		LmkAst* basic = lmk_vec_next(base->value.asBase->functions);

		// While there is still something left to eat...
		while(is_not_undefined(basic)) {
			// If the class did not implement this particular one...
			if(is_undefined(lmk_ast_getChild(class, basic->id, false))) {
				// If no body was made for this base
				if(is_undefined(basic->value.asFunction->children) || basic->value.asFunction->children->length == 0) {
					char buffer[2048];
					sprintf(buffer, "The function '%s' does not have a default implementation in the base '%s'. Therefore, it MUST be overriden.", lmk_str_toCString(basic->id), lmk_str_toCString(base->alias));
					__lmkPrintError(this->file, buffer, basic->line, basic->column, true);
				}

				// Clone this AST first!
				basic = lmk_ast_clone(basic);

				// Let's inspect it as a function.
				LmkFunction* baseFn = basic->value.asFunction;
				LmkAst* param0 = lmk_vec_itemAt(baseFn->params, 0);

				//? If the identifier of the first parameter is a 'this'
				if(is_not_undefined(param0) && str_equals(param0->id, "this")) {
					param0->value.asValue->typeClass = class;
					param0->value.asValue->type = ValueType_Concrete;
					param0->value.asValue->typename = lmk_str_cloneString(class->alias);
				}

				// After cloning the AST... 
				lmk_ast_addChild(class, basic);
			}

			// Advance...
			basic = lmk_vec_next(base->value.asBase->functions);
		}

		// This is fair enough.
		lmk_parser_eat(this, TokenRBrace, "a right curly brace '{' to mark the end of the body of this base implementation.");
	}

	//! Unbind the base so that we do not make a very strange bug possible.
	class->value.asClass->base = previousBase; 

	// This is perfect.
	lmk_parser_addDependencyToClass(this, class, base);
}
