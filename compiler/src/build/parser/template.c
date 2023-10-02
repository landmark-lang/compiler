#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>
#include <lmk/alloc_tracker.h>

inline static LmkTemplate* lmk_template_init() {
	LmkTemplate* template = lmk_alloc_alloc(__arena, sizeof(LmkTemplate));
	template->disallow = false;
	template->filters = null;
	template->isDeclaration = false;
	template->list = lmk_vec_init(TypePointer);
	template->unsatisfiedEntries = 0;
	template->value = lmk_str_init(null, true);
	return template;
}

LmkTemplate* lmk_parser_parseTemplateDeclaration(LmkParser* this,  LmkAst* context) {
	// First, eat the '<' that opens up the token.
	lmk_parser_eat(this, TokenLesser, "the '<' token sto start the argument list for this template declaration");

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
		LmkAst* typeId = lmk_ast_init(AST_VariableDeclaration, context, token->line, token->column, context->source);
		typeId->id = token->value;
		typeId->alias = lmk_str_init("$$", true);

		// Increase the number of unsatisfied entries by 1.
		template->unsatisfiedEntries++;

		// Add the identifier to the end of this typeId.
		lmk_str_pushString(typeId->alias, token->value);
		lmk_str_pushString(template->value, typeId->alias);

		// This is fair enough.
		typeId->value.asVariable->typeClass = typeId;
		typeId->value.asVariable->type = ValueType_Template;
		typeId->value.asVariable->location = template->list->length;
		typeId->value.asVariable->typename = typeId->alias;

		// Look ahead one time.
		token = lmk_parser_peek(this, 0);

		// Next, we move forward.
		if(token->type == TokenLogicalNot || token->type == TokenLogicalEquals) {
			// Initialize the filters for this template type.
			template->filters = lmk_vec_init(TypePointer);
			template->disallow = token->type == TokenLogicalNot; // Is this a filter that does not allow for anything?

			// This is fair enough.
			lmk_parser_eat(this, token->type, __FILE__);
			lmk_parser_eat(this, TokenLParen, "left parenthesis '(' to indicate the beginning of the list of valid types for a template type substitution");

			// Advance this one more time.
			token = lmk_parser_peek(this, 0);

			// While we are not yet at the end of this list...
			while(token->type != TokenRParen) {
				// This seems fun to do.
				LmkAst* result = lmk_parser_parserTypeIdentifier(this, context); // Find the base class that has that name

				// Now, we look for the base that has this identifier.
				if(is_not_undefined(result)) {
					lmk_vec_push(template->filters, result);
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
	LmkTemplate* template = lmk_template_init();
	return template;
}

LmkAst* lmk_parser_substituteTypeTemplate(LmkParser* this, LmkAst* context, LmkAst* original, LmkTemplate* template) {
	return null;
}