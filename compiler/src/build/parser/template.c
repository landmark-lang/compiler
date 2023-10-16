#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>
#include <lmk/alloc_tracker.h>

static inline void lmk_terminateDuplicateUseInScope(LmkTemplate* this, LmkAst* ast) {
	char buffer[1024];
	snprintf(buffer, 1024, "Duplicate use of the identifier '%s' for a generic type in the same template.", ast->id->raw);
	__lmkPrintError(ast->source, buffer, ast->line, ast->column, true);	
}

inline static LmkTemplate* lmk_template_init() {
	LmkTemplate* template = lmk_alloc_alloc(__arena, sizeof(LmkTemplate));
	template->isDeclaration = true;
	template->list = lmk_vec_init(TypePointer);
	template->unsatisfiedEntries = 0;
	template->value = lmk_str_init(null, true);
	return template;
}

inline static void lmk_template_addChild(LmkTemplate* this, LmkAst* ast) {
	LmkVector* children = this->list;

	// For each child in this namespace.
	for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
		if(is_undefined(child->id)) {
			// If this has no identifier, skip it.
			continue;
		}

		if(lmk_str_equals(child->id, ast->id)) {
			lmk_terminateDuplicateUseInScope(this, ast);
		}
	}

	// Else, we just push it.
	lmk_vec_push(children, ast);
}

LmkAst* lmk_parser_getGenericType(LmkParser* this, LmkAst* context, LmkString* id) {
	if(
		(context->type != AST_BaseDeclaration && context->type != AST_ClassDeclaration && context->type != AST_FunctionDeclaration) ||
		(context->type == AST_BaseDeclaration && is_undefined(context->value.asBase->template)) ||
		(context->type == AST_ClassDeclaration && is_undefined(context->value.asClass->template)) ||
		(context->type == AST_FunctionDeclaration && is_undefined(context->value.asFunction->template))
	) {
		return null;
	}

	// This is fair enough.
	LmkTemplate* template;

	//* We get the template.
	if(context->type == AST_BaseDeclaration) {
		template = context->value.asBase->template;
	}

	else if(context->type == AST_ClassDeclaration) {
		template = context->value.asClass->template;
	}

	else {
		template = context->value.asFunction->template;
	}

	// Check each child in the template.
	for(LmkAst* child = lmk_vec_next(template->list); is_not_undefined(child); child = lmk_vec_next(template->list)) {
		if(lmk_str_equals(child->id, id)) {
			template->list->cursor = 0;
			return child;
		}
	}

	// This is fair enough.
	return null;
}

LmkTemplate* lmk_parser_parseTemplateDeclaration(LmkParser* this,  LmkAst* context) {
	// First, eat the '<' that opens up the token.
	lmk_parser_eat(this, TokenLesser, "the '<' token to start the argument list for this template declaration");

	// Next, it is time to start building the template.	
	LmkTemplate* template = lmk_template_init();
	lmk_str_push_char(template->value, '<'); // Append the angular start of this to this place template's value.

	// This is fine.
	LmkToken* token = lmk_parser_peek(this, 0);

	// While this is not the end of this.
	while(token->type != TokenGreater) {
		// First, eat the type token.
		lmk_parser_eat(this, TokenTypename, "the `type` keyword to start the declaration of this current template parameter");

		// Next, eat the identifier.
		token = lmk_parser_eat(this, TokenIdentifier, "an identifier for this generic type in the template");

		// This is fair enough.
		LmkAst* typeId = lmk_ast_init(AST_GenericType, context, token->line, token->column, context->source);
		typeId->id = token->value;
		typeId->alias = lmk_str_init("$$", true);

		// Increase the number of unsatisfied entries by 1.
		template->unsatisfiedEntries++;

		// Add the identifier to the end of this typeId.
		lmk_str_pushString(typeId->alias, token->value);
		lmk_str_pushString(template->value, typeId->alias);

		// Look ahead one time.
		token = lmk_parser_peek(this, 0);

		// Next, we move forward.
		if(token->type == TokenLogicalNot || token->type == TokenLogicalEquals) {
			// Initialize the filters for this template type.
			typeId->value.asGenericType->filters = lmk_vec_init(TypePointer);
			typeId->value.asGenericType->disallow = token->type == TokenLogicalNot; // Is this a filter that does not allow for anything?

			// This is fair enough.
			lmk_parser_eat(this, token->type, __FILE__);
			lmk_parser_eat(this, TokenLParen, "left parenthesis '(' to indicate the beginning of the list of valid types for a template type substitution");

			// Advance this one more time.
			token = lmk_parser_peek(this, 0);

			// While we are not yet at the end of this list...
			while(token->type != TokenRParen) {
				// This seems fun to do.
				LmkAst* result = lmk_parser_parseTypeIdentifier(this, context); // Find the base class that has that name

				// Now, we look for the base that has this identifier.
				if(is_not_undefined(result)) {
					lmk_vec_push(typeId->value.asGenericType->filters, result);
				}

				// Look away at the end of this.
				token = lmk_parser_peek(this, 0);

				// If this should be a comma
				if(token->type != TokenRParen) {
					// Then it should be a comma
					lmk_parser_eat(this, TokenComma, "a comma ',' to separate the list of arguments for a generic filter.");

					// Look forward then.
					token = lmk_parser_peek(this, 0);
				}
			}

			// We do this.
			lmk_parser_eat(this, TokenRParen, "failed to eat the right parenthesis " __FILE__);

			// Look ahead.
			token = lmk_parser_peek(this, 0);
		}

		// Push this template to the template list.
		lmk_template_addChild(template, typeId);

		// Next, we move forward.
		if(token->type != TokenGreater) {
			// Then it should be a comma
			lmk_parser_eat(this, TokenComma, "a comma ',' to separate the list of arguments for a generic template");

			// Push a comma
			lmk_str_push(template->value, ", "); // Append the angular start of this to this place template's value.

			// Look forward then.
			token = lmk_parser_peek(this, 0);
		}
	}

	// Move forward
	lmk_parser_eat(this, TokenGreater, "the '>' token to close this list of template parameters");
	lmk_str_push_char(template->value, '>'); // Append the angular start of this to this place template's value.

	// Return the template.
	return template;
}

LmkTemplate* lmk_parser_parseTemplateUtilization(LmkParser* this,  LmkAst* context) {
	// First, eat the '<' that opens up the token.
	lmk_parser_eat(this, TokenLesser, "the '<' token to start the argument list for this template utilization");

	// Next, it is time to start building the template.	
	LmkTemplate* template = lmk_template_init();
	template->isDeclaration = false;
	lmk_str_push_char(template->value, '<'); // Append the angular start of this to this place template's value.

	// This is fine.
	LmkToken* token = lmk_parser_peek(this, 0);

	// While this is not the end of this.
	while(token->type != TokenGreater) {
		// First, eat the type token.
		if(token->type == TokenTypename) {
			lmk_parser_eat(this, TokenTypename, "the `type` keyword to start the declaration of this current generic type");

			// Next, eat the identifier.
			token = lmk_parser_eat(this, TokenIdentifier, "an identifier for this generic type in the template");

			// This is fair enough.
			LmkAst* typeId = lmk_ast_init(AST_GenericType, context, token->line, token->column, context->source);
			typeId->id = token->value;
			typeId->alias = lmk_str_init("$$", true);

			// Increase the number of unsatisfied entries by 1.
			template->unsatisfiedEntries++;

			// Add the identifier to the end of this typeId.
			lmk_str_pushString(typeId->alias, token->value);
			lmk_str_pushString(template->value, typeId->alias);

			// Push this template to the template list.
			lmk_template_addChild(template, typeId);
		}

		else {
			// Next, parse the type identifier
			LmkAst* typeId = lmk_parser_parseTypeIdentifier(this, context);

			// If this is undefined...
			if(is_undefined(typeId)) {
				char buffer[1024];
				snprintf(buffer, 1024, "The name '%s' does not denote the name of any type.", token->value->raw);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			// Add the identifier to the end of this typeId.
			lmk_str_pushString(typeId->alias, token->value);
			lmk_str_pushString(template->value, typeId->alias);

			// Push this template to the template list.
			lmk_template_addChild(template, typeId);
		}

		// Look ahead one time.
		token = lmk_parser_peek(this, 0);

		// Next, we move forward.
		if(token->type != TokenGreater) {
			// Then it should be a comma
			lmk_parser_eat(this, TokenComma, "a comma ',' to separate the list of arguments for a generic substitution");

			// Push a comma
			lmk_str_push(template->value, ", "); // Append the angular start of this to this place template's value.

			// Look forward then.
			token = lmk_parser_peek(this, 0);
		}
	}

	// Move forward
	lmk_parser_eat(this, TokenGreater, "the '>' token to close this list of template arguments");
	lmk_str_push_char(template->value, '>'); // Append the angular start of this to this place template's value.

	// Return the template.
	return template;
}

LmkAst* lmk_parser_substituteTypeTemplate(LmkParser* this, LmkAst* context, LmkAst* original, LmkTemplate* template) {
	return null;
}