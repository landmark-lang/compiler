#include <lmc/lexer.h>
#include <lmc/parser.h>
#include <lmk/console.h>
#include <lmk/fs.h>
#include <lmc/build.h>
#include <lmk/alloc_tracker.h>


void lmk_parser_terminateUnexpectedTokenInNamespace(char* path, LmkToken* token) {
	char buffer[4096];
	sprintf(buffer, "Unexpected token '%s' in a namespace body. Expected a function, class, base, attribute, or variable declaration; or an include type statement.", lmk_str_toCString(token->value));
	__lmkPrintError(path, buffer, token->line, token->column, true);
}

LmkParser* lmk_parser_init(Vec(LmkToken*)* tokens, char* entry, char* root, LmkPackageManifest* manifest) {
	LmkParser* parser = lmk_alloc_alloc(__arena, sizeof(LmkParser));
	parser->file = entry;
	parser->manifest = manifest;
	parser->root = root;
	parser->main = null; // This is null.
	parser->tokens = tokens;

	// Set up the import jobs
	parser->importJobs.disposableItems = true;
	parser->importJobs.mutable = true;
	parser->importJobs.single = sizeof(void*);
	parser->importJobs.size = 4;
	parser->importJobs.type = TypePointer;
	parser->importJobs.raw = lmk_alloc_alloc(__arena, 4 * sizeof(void*));

	// Set up the imports
	parser->imports =  lmk_vec_init(TypePointer);
	parser->imports->mutable = true;

	// Set up the token vector
	tokens->cursor = 0;
	tokens->mutable = false;

	// Return this parser
	return parser;
}

inline char* get_lmk_root(LmkParser* this) {
	LmkString* path = lmk_str_init(__executablePath, true);
	size_t ending = lmk_str_lastIndexOf(path, lmk_str_init("/bin/lmc", false));

	// This is our root.
	LmkString* root = lmk_str_substring(path, 0, ending);
	return lmk_str_toCString(root);
}

inline char* get_lib_path(LmkParser* this) {
	char* _root = get_lmk_root(this);
	LmkString* root =  lmk_str_init(_root, true);
	lmk_str_push(root, "/lib");
	return lmk_str_toCString(root);
}

inline char* get_std_path(LmkParser* this) {
	char* _root = get_lmk_root(this);
	LmkString* root =  lmk_str_init(_root, true);
	lmk_str_push(root, "/std");
	return lmk_str_toCString(root);
}

inline char* get_self_path(LmkParser* this) {
	return this->root;
}

LmkAst* lmk_parser_getImport(LmkParser* this, LmkString* name) {
	LmkAst* current = lmk_vec_next(this->imports);

	while(is_not_undefined(current)) {
		if(lmk_str_equals(name, current->alias) || lmk_str_equals(name, current->id)) {
			this->imports->cursor = 0; // This is the cursor
			return current;
		}

		current = lmk_vec_next(this->imports);
	}

	this->imports->cursor = 0; // Reset the cursor.
	return null;
}

boolean lmk_parser_hasImport(LmkParser* this, LmkString* name) {
	return is_not_undefined(lmk_parser_getImport(this, name));
}

boolean lmk_parser_addImport(LmkParser* this, LmkString* name, LmkAst* symbol) {
	// If this already has this
	if(lmk_parser_hasImport(this, name)) {
		return false;
	}

	// This is what we do to rectify everything.
	this->imports->cursor = 0; // Reset the import cursor.
	lmk_vec_push(this->imports, symbol);
	return true;
}

inline void lmk_parser_joinImports(LmkParser* this, LmkParser* other) {
	for(LmkAst* import = lmk_vec_next(other->imports); is_not_undefined(import); import = lmk_vec_next(other->imports)) {
		lmk_parser_addImport(this, import->id, import);
	}

	other->imports->cursor = 0;
}

/// @brief Used internally to check if an import job exists so we can prevent cyclic imports.
boolean lmk_parser_hasImportJob(LmkParser* this, LmkString* job) {
	LmkString* path = lmk_vec_next(&this->importJobs);

	// While there are still import jobs to read.
	while(is_not_undefined(path)) {
		if(lmk_str_equals(path, job)) {
			// Reset the cursor
			this->importJobs.cursor = 0;
			return true;
		}

		// Move forward with it.
		path = lmk_vec_next(&this->importJobs);
	}

	// Reset the cursor
	this->importJobs.cursor = 0;
	return false; // We failed.
}

int lmk_parser_addImportJob(LmkParser* this, LmkString* path) {
	lmk_vec_push(&this->importJobs, path);
	return this->importJobs.length - 1;
}

void lmk_parser_closeImportJob(LmkParser* this, int id) {
	char* item = lmk_vec_itemAt(&this->importJobs, id);

	if(is_undefined(item)) {
		__lmkPrintError(__FILE__, "Internal error. Attempted to close an import job that did not exist.", __LINE__, 0, true);
	}

	// Deallocate the memory associated with this guy.
	item = undefined;
	this->importJobs.raw[id] = undefined;
}

LmkAst* lmk_parser_parseTemplateUtilization(LmkParser* this, LmkAst* context) {
	lmk_parser_eat(this, TokenLesser, "???? Lesser than in template utilization ????");

	// Look to the next token
	LmkToken* token = lmk_parser_peek(this, 0);

	LmkAst* templateGroup = lmk_ast_init(LmkAstType_TemplateDefinition);
	templateGroup->line = token->line;
	templateGroup->column = token->column;
	templateGroup->mutable = true;
	templateGroup->children = lmk_vec_init(TypePointer);
	templateGroup->children->mutable = true;
	templateGroup->id = str_clone("$templateGroup");
	templateGroup->unsatisfiedTemplates = 0;

	// This is the ID of the substitution to put into consideration.
	LmkString* uniqueID = lmk_str_init("<", true);

	// While this is not the end of the template type declaration
	while(token->type != TokenGreater) {
		// Parse this statement..
		LmkAst* template;
		
		// Fair enough
		if(token->type == TokenTypename) {
			// Fair enough we can just do this.
			lmk_parser_eat(this, TokenTypename, "?? typename token inside template declaration");
			token = lmk_parser_eat(this, TokenIdentifier, "an identifier for this template type");

			// Moving forward.
			template = lmk_ast_init(LmkAstType_TypeIdentifier);
			template->line = token->line;
			template->column = token->column;
			template->id = token->value;

			template->typeName = lmk_str_init("$$", true);
			lmk_str_pushString(template->typeName, token->value);
			template->dataType = template->typeName;
			template->typeClass = template;

			// Push this to the unique ID of this template.
			lmk_str_pushString(uniqueID, template->typeName);

			// One more unsatisfied template.
			templateGroup->unsatisfiedTemplates++;
		}

		else {
			template = lmk_parser_parseTypeForDeclaration(this, context);
			lmk_str_pushString(uniqueID, template->dataType);
			templateGroup->mutable = false;
		}

		// If we can proceed.
		lmk_ast_addChild(templateGroup, template);
		token = lmk_parser_peek(this, 0); // Look towards what comes next.

		// If this is a comma
		if(token->type != TokenGreater) {
			lmk_str_push(uniqueID, ", ");
			lmk_parser_eat(this, TokenComma, "a comma to split apart the arguments in this template");
			token = lmk_parser_peek(this, 0); // Move forward so we can parse this correctly
		}
	}

	// First eat the greater than symbol
 	lmk_parser_eat(this, TokenGreater, "???? Greater than in template utilization ????");
	lmk_str_push_char(uniqueID, '>');
	templateGroup->raw = uniqueID;

	// Return this template group
	return templateGroup; // This is the template you are to use.
}

LmkAst* lmk_parser_parseTypeForDeclaration(LmkParser* this, LmkAst* context) {	
	// Next, move forward by one token, again.
	LmkToken* token = lmk_parser_peek(this, 0);
	boolean grouped = false;

	if(token->type == TokenLParen) {
		grouped = true;
		lmk_parser_eat(this, TokenLParen, "???");
		token = lmk_parser_peek(this, 0);
	}

	// Make the abstract syntax tree.
	LmkAst* ast = lmk_ast_init(LmkAstType_TypeIdentifier);
	ast->line = token->line;
	ast->column = token->column;
	ast->id = lmk_str_cloneString(token->value);
	ast->context = context;

	// Assign the typename nonetheless
	LmkString* typeName = str_clone(lmk_getTypenameFromToken(this, token)); // This is the typename nonetheless
	LmkAst* typeClass = lmk_getClassDeclaration(this, context, token->value); // Get the class denoted by the type name.
	LmkString* dataType;

	if(token->type == TokenTuple) {
		LmkAst* tupleType = lmk_parseTupleAsType(this, context);
		typeClass = tupleType;
		typeName = tupleType->typeName;
		dataType = tupleType->dataType;
	}

	else if(token->type == TokenSelf) {
		LmkAst* class = lmk_getParentClass(this, context);
		lmk_parser_eat(this, TokenSelf, "the `Self` token while parsing a type");

		if(is_undefined(class)) {
			__lmkPrintError(this->file, "Invalid use of a keyword. The `Self` keyword can only be used in symbols that are declared inside the body of a class. The `Self` keyword is used to tell the compiler that you are referring the current class it is parsing as the type specifically where you wish to use it.", token->line, token->column, true);
		}

		// This is beautiful, right?
		typeClass = class;
		typeName = lmk_str_cloneString(class->alias);
		dataType = lmk_str_cloneString(typeName);
	}

	else if(token->type == TokenFunction) {
		LmkAst* lhs = lmk_parseFunctionAsType(this, context);
		typeClass = lhs;
		typeName = lhs->typeName;
		dataType = lhs->dataType;
	}

	else {
		LmkAst* template = lmk_getTemplateFromScope(context, token->value);

		// if this does not exist
		if(is_not_undefined(typeClass)) {
			// The datatype of this ast is the alias of this one.
			dataType = lmk_str_cloneString(typeClass->alias);
			typeName = lmk_str_cloneString(dataType);
		}

		else if(is_not_undefined(template)) {
			typeName = lmk_str_init("$$", true);
			lmk_str_pushString(typeName, template->id);
			dataType = typeName;
			ast->id = template->id;
			typeClass = template;
		}

		else {
			LmkToken* lookAhead = lmk_parser_peek(this, 1);
			
			// If this is a static reference.
			if(lookAhead->type == TokenStaticReference) {
				lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of a namespace alias as you specified in the import");
				lmk_parser_eat(this, TokenStaticReference, "?? static reference in here ??");

				// First, identify the namespace.
				LmkAst* namespace = lmk_parser_getSymbolById(this, context, token->value);

				// If what we expect to be a namespace is undefined or it is actually not even a namespace
				if(is_undefined(namespace) || namespace->type != LmkAstType_Namespace) {
					char buffer[1024];
					sprintf(buffer, "Unexpected identifier '%s'. There is no symbol defined in this context with that identifier that denotes a namespace.", lmk_str_toCString(token->value));
					__lmkPrintError(this->file, buffer, token->line, token->column, true);
				}

				// Now we peek to what comes next.
				token = lmk_parser_peek(this, 0);

				// Now... we locate the specific kini in this class.
				typeClass = lmk_ast_getChildFrom(namespace, token->value);

				// Tell them the namespace has no such member.
				if(is_undefined(typeClass)) {
					char buffer[1024];
					sprintf(buffer, "Unexpected identifier '%s'. There is no symbol defined in the context '%s' with that identifier that denotes a type.", lmk_str_toCString(token->value), namespace->alias->raw);
					__lmkPrintError(this->file, buffer, token->line, token->column, true);
				}

				// The data type is the alias of the retrieved type class
				dataType = lmk_str_cloneString(typeClass->alias);
				typeName = typeClass->alias;
			}

			else {
				dataType = typeName;
				char buffer[1024];
				sprintf(buffer, "Unexpected identifier '%s'. There is no symbol defined in this context with that identifier that denotes a type.", lmk_str_toCString(token->value));
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}
		}

		// This is fair enough.
		token = lmk_parser_eat(this, TokenIdentifier, "an identifier of a class that denotes a type");

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		// If this is a generic declaration...
		if(token->type == TokenLesser) {
			if(is_undefined(typeClass->template)) {
				char buffer[1024];
				sprintf(buffer, "The type '%s' is not a generic type and we found a template utilization here. If a class was not explicitly declared to have templates of its own, it cannot be used like as if it had any.", lmk_str_toCString(token->value));
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			LmkAst* template = lmk_parser_parseTemplateUtilization(this, context);	

			// Now let's count the number of templates therein
			if(template->children->length != typeClass->template->children->length) {
				char buffer[1024];
				sprintf(buffer, "Unexpected number of type templates. Expected '%ld' but got '%ld'", typeClass->template->children->length, template->children->length);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			if(template->mutable) {
				__lmkPrintError(this->file, "Invalid data type. Cannot understand this type because its template contains no substitutions", template->line, template->column, true);
			}

			// Now... add this to the template's typename and identifier.
			lmk_str_pushString(dataType, template->raw);
			lmk_str_pushString(ast->id, template->raw);

			// Look for this without going outside.
			LmkAst* found = lmk_ast_getChildFrom(typeClass->context, ast->id);

			if(is_undefined(found)) {
				typeClass = lmk_parser_substituteForTemplate(this, context, typeClass, template);
				typeClass->id = lmk_str_cloneString(ast->id);
				lmk_setAliasFromContext(this, typeClass->context, typeClass);
				typeClass->dataType = typeClass->alias;
				typeClass->typeName = typeClass->dataType;

				// After the final update, insert what was fixed into the symbol table.
				lmk_table_insert(__compiler->symbolTable, typeClass->alias, TypeString, (LmkMapValue) {.as_ref = typeClass->alias});
			}

			else {
				typeClass = found;
			}
		}
	}

	if(grouped) {
		lmk_parser_eat(this, TokenRParen, "a closing parenthesis to end this guarded type.");
	}

	// Make the changes
	ast->typeClass = typeClass;
	ast->typeName = typeName;
	ast->dataType = dataType;

	// Return this abstract syntax tree.
	return ast;
}

LmkAst* lmk_parseTupleAsType(LmkParser* this, LmkAst* context) {
	lmk_parser_eat(this, TokenTuple, "?? TUPLE as type ??");

	// Next, we eat the opening parenthesis
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis '(' to define the body of this tuple type");
	
	// The current token 
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkString* tupleType = lmk_str_init("tuple(", true);

	// The abstract syntax tree to initialize.
	LmkAst* ast = lmk_initializeTupleType(this, context, token);

	// Now... we advance. 
	while(token->type != TokenRParen) {
		// Just add this into the tuple, whatever it is.
		// If this even happens...
		LmkAst* tupleItem = lmk_parser_parseTypeForDeclaration(this, context);
		lmk_str_pushString(tupleType, tupleItem->dataType); // We use this opportunity to just do this
		lmk_ast_addChild(ast, tupleItem->typeClass);

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		// If we find a comma...
		if(token->type == TokenComma) {
			// Now to push something to this tuple's value.
			lmk_str_push(tupleType, ", ");

			// Eat the comma
			lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the body of a tuple literal.\n");

			// Move forward and push this to the list of parameters.
			token = lmk_parser_peek(this, 0);
		}

		// This is what we to the top.
		lmk_vec_push(ast->children, tupleItem);
	}

	// Eat the right parenthesis.
	lmk_parser_eat(this, TokenRParen, "??? Right Parenthesis in Tuple as Type ???");

	// Handle this at the end of it all.
	lmk_str_push_char(tupleType, ')');
	ast->typeName 	= tupleType;
	ast->dataType 	= tupleType;

	// Return this as is.
	return ast;
}

LmkAst* lmk_parser_parseInlineAllocator(LmkParser* this, LmkAst* context, LmkAst* lhs) {
	// This is fine
	LmkToken* token = lmk_parser_eat(this, TokenAssignConstruct, "the assign construct operator ':=' to quietly call the corresponding constructor");
	LmkAst* ast = lmk_parserUtil_createOperatorCall(this, context);
	ast->op = LmkAstOp_InlineAssign;

	// First... we put the syntax sugar.
	if(is_undefined(lhs->typeClass) || is_undefined(lmk_parser_classImplements(lhs->typeClass, str_clone("InlinedInitialize")))) {
		char buffer[1024];
		snprintf(buffer, 1024, "The type '%s' does not inherit from the base InlinedInitialize. This is required before any instance of a class is allowed to use the inlined initialization operator ':='", lhs->typeClass->alias->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}
	
	// The identifier of the function in question.
	LmkString* functionId = lmk_str_init("assignInline(", true);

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
		char buffer[1024];
		snprintf(buffer, 1024, "The class %s does not contain the required function %s in question", lhs->typeClass->alias->raw, functionId->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Now... we push the object to this first...
	lmk_ast_addChild(ast->lhs, lmk_parseVariableWithHint(this, token, context, lhs));

	// Now... we push the operand second
	lmk_ast_addChild(ast->lhs, rhs);

	// Now... it is time to do your work.
	ast->typeClass = function->typeClass;
	ast->typeName = function->typeName;
	ast->dataType = function->dataType;
	// ast->rhs = function;

	// Return this abstract syntax tree.
	return ast;
}

LmkAst* lmk_parseVariableDeclaration(LmkParser* this, LmkAst* context) {
	// First off, eat the variable declaration.
	lmk_parser_eat(this, TokenLet, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to parse let token.");

	// Now, for the next token in the token stream...
	LmkToken* token = lmk_parser_peek(this, 0); 

	// This is a variable declaration.
	LmkAst* ast = lmk_ast_init(LmkAstType_VariableDeclaration);
	ast->line = token->line;
	ast->column = token->column;

	// If the next token is a final modifier...
	if(token->type == TokenFinal) {
		lmk_parser_eat(this, TokenFinal, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to eat the `final` token.");
		ast->flags |= LmkAstFlag_Final; // This is now final.
		token = lmk_parser_peek(this, 0); // Look ahead again.
	}

	// If the next token is the mutable modifier.
	if(token->type == TokenMutable) {
		lmk_parser_eat(this, TokenMutable, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to eat the `mut` token.");
		ast->flags |= LmkAstFlag_Mutable; // This is now mutable.
		token = lmk_parser_peek(this, 0); // Look ahead again.
	}

	// Fair enough.
	token = lmk_parser_eat(this, TokenIdentifier, "an identifier to accompany this let expression");
	ast->id = token->value; // Yeah, this is fair enough as our identifier.

	if(lmk_isDeclaredInScope(context, ast->id)) {
		lmk_terminateAlreadyDeclaredInScope(this, ast);
	}

	// The data type of this variable.
	LmkString* typeName = null;
	LmkString* dataType = null;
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

		LmkAst* type = lmk_parser_parseTypeForDeclaration(this, context);
		typeName = type->typeName;
		dataType = type->dataType;
		typeClass = type->typeClass;

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);
	}

	// Now to parse any right hand assignment expressions...
	if(token->type == TokenAssignEqual) {
		// Eat the assignment operator token.
		lmk_parser_eat(this, TokenAssignEqual, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to eat a '=' token.");

		// This is now an inline assignment operation.
		op = LmkAstOp_InlineAssign;

		// Move the token forward.
		token = lmk_parser_peek(this, 0);

		// This is what the rhs is.
		rhs = lmk_parser_parseExpression(this, context);

		// If this is null
		if(is_undefined(rhs)) {
			__lmkPrintError(this->file, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). RHS of assignment operation returned an undefined pointer.", token->line, token->column, true);
		}

		if(rhs->type == LmkAstType_TypeIdentifier) {
			__lmkPrintError(this->file, "The right hand side of an expression can never denote a type.", token->line, token->column, true);
		}

		// If this is an identifier for something else.
		if(rhs->type == LmkAstType_Identifier) {
			rhs = rhs->lhs; // Reference the original variable directly.
		}

		// Now, if this already has an assigned data type...
		if(is_not_undefined(typeClass)) {
			goto bailout;
		}

		// If this is an expression.
		dataType = rhs->dataType;
		typeName = rhs->typeName;
		typeClass = rhs->typeClass;
	}

	else if(token->type == TokenAssignConstruct) {
		// This is now an inline assignment operation.
		op = LmkAstOp_InlineAssign;

		// Move the token forward.
		token = lmk_parser_peek(this, 0);

		// This is what the rhs is.
		ast->typeClass = typeClass;
		rhs = lmk_parser_parseInlineAllocator(this, context, ast);
	}

	// Now, before returning...
	bailout:lmk_setAliasFromContext(this, context, ast);

	// Assign the data type, typename, operator, and type class to the abstract syntax tree.
	ast->dataType = dataType;
	ast->op = op;
	ast->context = context;
	ast->typeName = typeName;
	ast->typeClass = typeClass;
	ast->rhs = rhs;
	ast->index = context->variables++; // We do this... again.

	if(is_not_undefined(rhs)) {
		ast->flags |= rhs->flags;
	}

	// Just make it general
	if(typeClass->type == LmkAstType_FunctionalType) {
		ast->raw = lmk_str_cloneString(ast->id);
	}

	// This is fair.
	lmk_table_insert(__compiler->symbolTable, ast->id, TypeString, (LmkMapValue) {.as_ref = ast->id});

	if(context->type == LmkAstType_Namespace) {
		lmk_table_insert(__compiler->symbolTable, ast->alias, TypeString, (LmkMapValue) {.as_ref = ast->alias});
	}

	// Now, you can return the abstract syntax tree.
	lmk_parser_parseEndOfStatement(this);
	return ast;
}

LmkAst* lmk_parser_includeFromStd(LmkParser* this, LmkString* given) {
	char* std = get_std_path(this);
	LmkString* copy = lmk_str_init_sized(given->raw, true, given->length);

	// Yeah, this is fair enough.
	if(!lmk_dirExists(std)) {
		__lmkPrintError(std, "Could not find the standard library. This is a critical error hence compilation would be aborted.", 0, 0, true);
	}

	LmkString*path = lmk_str_init(std, true); 

	// Since the directory exists...
	lmk_str_replace(given, str_clone("std://"), str_clone("/")); // First take this away to move forward.
	lmk_str_push(given, ".lmk"); // Push the file path suffix to the err... path

	// Join the improved path to the given one.
	lmk_str_pushString(path, given); // Concatenate this to the path we would be using.

	// If this does not exist...
	char* rawPath = lmk_str_toCString(path);
	if(!lmk_fileExists(rawPath)) {
		LmkToken* token = this->tokens->raw[this->tokens->cursor - 1];
		char buffer[1024];
		sprintf(buffer, "Bad import. The specified import file (which is '%s') does not exist.", rawPath);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Since the file path exists...
	Vec(LmkToken*)* importTokens = lmk_lexer_tokenize(path); // First, tokenize the import stream

	// Next, save the old state of the parser.
	Vec(LmkToken*)* old_tokens = this->tokens;
	char* old_file = this->file;

	// Now, we build the new namespace.
	lmk_str_replace(copy, str_clone("://"), str_clone("::"));
	lmk_str_replace(copy, str_clone("/"), str_clone("::"));

	// Switch to our new stuff..
	this->file = rawPath;
	this->tokens = importTokens;

	// If we found nothing here.	
	LmkAst* ast = lmk_parser_getImport(this, copy);

	if(is_not_undefined(ast)) {
		// Reset the old stuff.
		this->file = old_file;
		this->tokens = old_tokens;

		// This is fine.
		return ast;
	}

	ast = lmk_parser_parse(this, copy);

	// Reset the old stuff.
	this->file = old_file;
	this->tokens = old_tokens;

	// Now, you can return this abstract syntax tree.
	return ast;
}

LmkAst* lmk_parser_includeFromSelf(LmkParser* this, LmkString* given) {
	char* root = this->root;
	LmkString* copy = lmk_str_init_sized(given->raw, true, given->length);

	// Yeah, this is fair enough.
	if(!lmk_dirExists(root)) {
		__lmkPrintError(root, "Could not locate project root. This is a critical error hence compilation would be aborted.", 0, 0, true);
	}

	LmkString* path = lmk_str_init(root, true);

	// Since the directory exists...
	lmk_str_replace(given, str_clone("self://"), str_clone("/")); // First take this away to move forward.
	lmk_str_push(given, ".lmk"); // Push the file path suffix to the err... path

	// Join the improved path to the given one.
	lmk_str_pushString(path, given); // Concatenate this to the path we would be using.

	// If this does not exist...
	char* rawPath = lmk_str_toCString(path);
	if(!lmk_fileExists(rawPath)) {
		LmkToken* token = this->tokens->raw[this->tokens->cursor - 1];
		char buffer[1024];
		sprintf(buffer, "Bad import. The specified import file (which is '%s') does not exist.", rawPath);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Since the file path exists...
	Vec(LmkToken*)* importTokens = lmk_lexer_tokenize(path); // First, tokenize the import stream

	// Next, save the old state of the parser.
	Vec(LmkToken*)* old_tokens = this->tokens;
	char* old_file = this->file;

	// Now, we build the new namespace.
	lmk_str_replace(copy, str_clone("self"), this->manifest->name);
	lmk_str_replace(copy, str_clone("://"), str_clone("::"));
	lmk_str_replace(copy, str_clone("/"), str_clone("::"));

	// Switch to our new stuff..
	this->file = rawPath;
	this->tokens = importTokens;

	// If we found nothing here.
	LmkAst* ast = lmk_parser_getImport(this, copy);

	if(is_not_undefined(ast)) {
		// Reset the old stuff.
		this->file = old_file;
		this->tokens = old_tokens;

		// This is fine.
		return ast;
	}

	ast = lmk_parser_parse(this, copy);

	// Reset the old stuff.
	this->file = old_file;
	this->tokens = old_tokens;

	// Now, you can return this abstract syntax tree.
	return ast;
}

LmkAst* lmk_parser_includeFromLibrary(LmkParser* this, LmkString* given) {
	char* buffer = lmk_alloc_alloc(__arena, 256 * sizeof(char));
	char* root = get_lib_path(this);
	LmkString* copy = lmk_str_init_sized(given->raw, true, given->length);

	// Yeah, this is fair enough.
	if(!lmk_dirExists(root)) {
		__lmkPrintError(root, "Could not find the directory of third party libraries. This is a critical error hence compilation is terminated.", 0, 0, true);
	}

	LmkString* path = lmk_str_init(root, true);

	// Since the directory exists...
	size_t index = lmk_str_firstIndexOf(given, str_clone("://"));
	LmkString* substring = lmk_str_substring(given, index + 3, given->length - index - 3); // First take this away to move forward.
	LmkString* dependency = lmk_str_substring(given, 0, index);
	lmk_str_push_char(path, '/');
	lmk_str_pushString(path, dependency);

	// Look into the dependency in our package and then pull it in.
	LmkPackageDependency* found = lmk_manifest_getDependency(this->manifest, dependency);

	// If this is undefined.
	if(is_undefined(found)) {
		LmkToken* token = this->tokens->raw[this->tokens->cursor - 1];
		sprintf(buffer, "Cannot find the named dependency '%s' declared inside of the manifest.", lmk_str_toCString(dependency));
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// This is fine too.
	lmk_str_push_char(path, '/');
	lmk_str_pushString(path, str_fromInt(found->versionCode, 10));

	// This is the library's root
	LmkString* libraryRoot = lmk_str_init_sized(path->raw, true, path->length);

	// This is the dependency manifest.
	LmkPackageManifest* dependencyManifest = lmk_manifest_parse(libraryRoot);

	// Now update this to suit our new needs.
	lmk_str_replace(libraryRoot, str_clone("/config.json"), str_clone("/src"));

	// Now append more stuff to the path buffer to, err... find the real file
	lmk_str_push(path, "/src/");
	lmk_str_pushString(path, substring); // Push the file path suffix to the err... path
	lmk_str_push(path, ".lmk"); // Yeah this should be right

	// If this does not exist...
	char* rawPath = lmk_str_toCString(path);
	if(!lmk_fileExists(rawPath)) {
		LmkToken* token = this->tokens->raw[this->tokens->cursor - 1];
		sprintf(buffer, "Bad import. The specified import file (which is '%s') does not exist.", rawPath);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Since the file path exists...
	Vec(LmkToken*)* importTokens = lmk_lexer_tokenize(path); // First, tokenize the import stream

	// Now, we build the new namespace.
	lmk_str_replace(copy, str_clone("://"), str_clone("::"));
	lmk_str_replace(copy, str_clone("/"), str_clone("::"));

	// Now, we parse
	LmkParser* parser = lmk_parser_init(importTokens, lmk_str_toCString(path), lmk_str_toCString(libraryRoot), dependencyManifest);
	parser->imports = this->imports;
	LmkAst* ast = lmk_parser_getImport(parser, copy);

	if(is_not_undefined(ast)) {
		// This is fine.
		return ast;
	}

	// Fair enough
	ast = lmk_parser_parse(parser, copy);

	// Now, you can return this abstract syntax tree.
	return ast;
}

void lmk_parser_parseIncludeStatement(LmkParser* this, LmkAst* context) {
	// First, eat the include token->
	lmk_parser_eat(this, TokenInclude, "??");

	// Next, we fetch the URI of the namespace to import.
	LmkToken* uri = lmk_parser_eat(this, TokenLiteralString, "a valid string that denotes a namespace URI");

	// After that, we create the path
	LmkString* path = uri->value;

	// This is the abstract syntax tree that represents the namespace we are importing.
	LmkAst* ast = null;

	// The identifier of the import job we are running
	int jobId = 0;

	if(str_equals(path, "self://main")) {
		__lmkPrintError(this->file, "Illegal import instruction. No namespace is authorized to import the main namespace.", uri->line, uri->column, true);
	}

	//? If there is an import job running for this particular dude
	if(lmk_parser_hasImportJob(this, path)) {
		__lmkPrintInternalWarning(lmk_str_toCString(path), "Found an infinitely recursive dependency. This means that this was imported while an import job was already runnning for it.");
	}

	else {
		jobId = lmk_parser_addImportJob(this, path);
	}

	// Okay, to move forward.
	if(lmk_str_startsWith(path, str_clone("std://"))) {
		ast = lmk_parser_includeFromStd(this, path);
	}

	else if(lmk_str_startsWith(path, str_clone("self://"))) {
		ast = lmk_parser_includeFromSelf(this, path);
	}

	else if(lmk_str_contains(path, str_clone("://"))){
		ast = lmk_parser_includeFromLibrary(this, path);
	}

	else {
		LmkToken* token = lmk_parser_peek(this, 0);
		__lmkPrintError(this->file, "Invalid import path.", token->line, token->column, true);
	}

	// Let's check if the next token is an as
	LmkToken* token = lmk_parser_peek(this, 0);

	// If this is a token as expression...
	if(token->type == TokenAs) {
		// Eat the as token->
		lmk_parser_eat(this, TokenAs, "??");

		// Fair enough, now eat the identifier.
		LmkToken* identifier = lmk_parser_eat(this, TokenIdentifier, "an identifier that would denote the alias for this namespace");

		if(lmk_parser_hasImport(this, ast->id)) {
			__lmkPrintInternalWarning(lmk_str_toCString(ast->id), "Skipping alias import because its parent namespace has already been fully imported in this context.");
			goto cleanup;
		}

		// Change the identifier of this import to something else.
		ast->id = identifier->value;
		ast->context = context;

		// If this was not added.
		if(!lmk_parser_addImport(this, identifier->value, ast)) {
			__lmkPrintInternalWarning(lmk_str_toCString(identifier->value), "Skipping alias import because the requested alias has already been used in this scope.");
			goto cleanup;
		}


		lmk_table_insert(__compiler->symbolTable, ast->id, TypeString, (LmkMapValue) {.as_ref = ast->id});
	}

	else {
		// Add this import to the 
		if(!lmk_parser_addImport(this, ast->id, ast)) {
			__lmkPrintInternalWarning(lmk_str_toCString(ast->id), "Skipping an import because it has been imported in this context.");
		}
	}

	// As part of clean up...
	cleanup:
	lmk_parser_closeImportJob(this, jobId);
	lmk_parser_parseEndOfStatement(this); // Throw away the semicolon as well.
}

void lmk_parser_parseSpecificIncludeStatement(LmkParser* this) {
	lmk_parser_eat(this, TokenFrom, "??");

	// Next, we fetch the URI of the namespace to import.
	LmkToken* uri = lmk_parser_eat(this, TokenLiteralString, "a valid string that denotes a namespace URI");

	// After that, we create the path
	LmkString* path = uri->value;

	// The identifier of the import job we are running
	int jobId = 0;

	// This is fair enough
	LmkAst* ast = null;

	//! If this is the main namespace...
	if(str_equals(path, "self://main")) {
		__lmkPrintError(this->file, "Illegal import instruction. No namespace is authorized to import the main namespace.", uri->line, uri->column, true);
	}

	//? If there is an import job running for this particular dude
	if(lmk_parser_hasImportJob(this, path)) {
		__lmkPrintInternalWarning(lmk_str_toCString(path), "Found an infinitely recursive dependency. This means that this was imported while an import job was already runnning for it.");
	}

	else {
		jobId = lmk_parser_addImportJob(this, path);
	}

	// Okay, to move forward.
	if(lmk_str_startsWith(path, str_clone("std://"))) {
		ast = lmk_parser_includeFromStd(this, path);
	}

	else if(lmk_str_startsWith(path, str_clone("self://"))) {
		ast = lmk_parser_includeFromSelf(this, path);
	}

	else if(lmk_str_contains(path, str_clone("://"))){
		ast = lmk_parser_includeFromLibrary(this, path);
	}

	else {
		LmkToken* token = lmk_parser_peek(this, 0);
		__lmkPrintError(this->file, "Invalid import path.", token->line, token->column, true);
	}

	// Next, eat the include keyword.
	lmk_parser_eat(this, TokenInclude, "the 'include' keyword");

	// This is fair enough...
	LmkToken* token = lmk_parser_eat(this, TokenLParen, "an opening parenthesis '(' to start the list of the symbols to import from the namespace");

	// While this is not a closing parenthesis
	while(token->type != TokenRParen) {
		// The symbol token precisely.
		LmkToken* symbolToken = lmk_parser_eat(this, TokenIdentifier, "an identifier denoting the name of a Symbol (a function, class, base, attribute, etc)");

		// The identifier of the symbol token
		LmkString* symbolIdentifier = symbolToken->value;

		// Look ahead by 1 to find what is next.
		token = lmk_parser_peek(this,  0);

		// If token is a left parenthesis... if this lad wants a function or something...
		if(token->type == TokenLParen) {
			// Push the opening parenthesis...
			lmk_str_push_char(symbolIdentifier, '(');

			// Eat the left parenthesis.
			lmk_parser_eat(this, TokenLParen, "???");

			// This should then look forward.
			token = lmk_parser_peek(this, 0);

			// While this is not the end of the argument list.
			while(token->type != TokenRParen) {
				LmkString* dataType = null;

				if(token->type == TokenMutable) {
					lmk_str_push(symbolIdentifier, "mut ");
					lmk_parser_eat(this, TokenMutable, "???");
					token = lmk_parser_peek(this, 0);
				}

				// This is fair enough
				LmkAst* type = lmk_parser_parseTypeForDeclaration(this, ast);
				dataType = type->dataType;

				// Push this to the identifier.
				lmk_str_pushString(symbolIdentifier, dataType);

				// Move forward
				token = lmk_parser_peek(this, 0);

				// If this is a semicolon
				if(token->type == TokenComma) {
					lmk_parser_eat(this, TokenComma, "???????????");
					lmk_str_push(symbolIdentifier, ", ");
					token = lmk_parser_peek(this, 0);
				}
			}

			lmk_parser_eat(this, TokenRParen, "a closing parenthesis ')' for the argument type list");
			lmk_str_push_char(symbolIdentifier, ')');

			// Look after that.
			token = lmk_parser_peek(this, 0);
		}

		// Locate the symbol inside the namespace that blows by ye name specified.
		LmkAst* symbol = lmk_ast_getSymbolById(ast, symbolIdentifier);

		// If there is no such symbol in the namespace...
		if(is_undefined(symbol)) {
			char buffer[1024];
			sprintf(buffer, "No such symbol in the namespace with the unique identifier '%s'\n", lmk_str_toCString(symbolIdentifier));
			__lmkPrintError(this->file, buffer, symbolToken->line, symbolToken->column, true);
		}

		if(symbol->scope & LmkAstScope_Internal) {
			char buffer[1024];
			sprintf(buffer, "The namespace '%s' has no static member named '%s'. This might be because the namespace either contains no such definitions or this member is private. Are you a Pervert? 👀", lmk_str_toCString(ast->context->alias), lmk_str_toCString(symbol->id));
			printf("Failed: '%c%c' && ('%s' === '%s') from  %s\n",
				symbol->scope & LmkAstScope_Internal ? 'i' : symbol->scope & LmkAstScope_Declared ? 'd' : '?',
				symbol->scope & LmkAstScope_Public ? 'p' : symbol->scope & LmkAstScope_Classified ? 'c' : symbol->scope & LmkAstScope_Exclusive? 'e' : '?',
				lmk_str_toCString(symbol->context->alias), "<anonymous>", lmk_str_toCString(symbol->alias)
			);
			LmkToken* token = lmk_parser_peek(this, 0);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		// Doing this
		symbol->importedDirectly = true;

		// Since the symbol exists...
		if(!lmk_parser_addImport(this, symbol->id, symbol)) {
			__lmkPrintInternalWarning(lmk_str_toCString(symbol->id), "Skipping an import because the parent has already been imported in this context.");
		}

		// Move to the next token
		token = lmk_parser_peek(this, 0);

		// If the next token is not a closing parenthesis... it can only be a comma.
		if(token->type != TokenRParen) {
			lmk_parser_eat(this, TokenComma, "a comma to separate the symbols you are importing from the namespace");
			token = lmk_parser_peek(this, 0); // Yeah, now we look ahead.
		}
	}

	// As part of clean up...
	lmk_parser_eat(this, TokenRParen, "a closing parenthesis ')' to terminate the list of the symbols to import from the namespace");
	lmk_parser_closeImportJob(this, jobId);
	lmk_parser_parseEndOfStatement(this); // Throw away the semicolon as well.
}

LmkAst* lmk_parser_makeDirectiveStatement(LmkParser* this, LmkAst* context, int type, LmkAst* lhs, LmkAst* rhs) {
	LmkToken* token = lmk_parser_peek(this, -1);
	LmkAst* stmt = lmk_ast_init(LmkAstType_Statement);
	stmt->line = token->line;
	stmt->column = token->column;
	stmt->mutable = false;
	stmt->context =  context;
	stmt->symbolType = LmkSymbolType_Expression;
	stmt->op = 0;
	stmt->id = str_clone("$directiveStmt");
	stmt->directive = type;
	stmt->lhs = lhs;
	stmt->rhs = rhs;
	return stmt;
}

LmkAst* lmk_parser_makeReturnStatement(LmkParser* this, LmkAst* context, LmkAst* ast) {
	LmkToken* token = lmk_parser_peek(this, -1);
	LmkAst* returnExpr = lmk_ast_init(LmkAstType_Statement);
	returnExpr->line = token->line;
	returnExpr->column = token->column;
	returnExpr->mutable = false;
	returnExpr->context = context;
	returnExpr->symbolType = LmkSymbolType_Expression;
	returnExpr->op = 0;
	returnExpr->id = str_clone("$returnExpr");
	returnExpr->directive = LmkAstDirective_Return;
	returnExpr->rhs = ast;
	return returnExpr;
}

LmkAst* lmk_parser_parseStatementInNamespace(LmkParser* this, LmkAst* namespace) {
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast;

	if(token->type == TokenFunction) {
		ast = lmk_parseFunctionDeclaration(this, namespace);
	}

	else if(token->type == TokenLet) {
		ast = lmk_parseVariableDeclaration(this, namespace);
	}

	else if(token->type == TokenAnnotation) {
		Vec(LmkAst*)* attributes = lmk_parser_parseAttributes(this, namespace);
		ast = lmk_parser_parseStatementInNamespace(this, namespace);
		ast->attributes = attributes;
	}

	else if(token->type == TokenAttribute) {
		ast = lmk_parser_parseAttributeDeclaration(this, namespace);
	}
 
	else if(token->type == TokenBase) {
		ast = lmk_parser_parseBaseDeclaration(this, namespace);
	}

	else if(token->type == TokenClass) {
		ast = lmk_parser_parseClassDeclaration(this, namespace);
	}

	else if(token->type == TokenEnum) {
		ast = lmk_parser_parseEnumDeclaration(this, namespace);
	}

	else if(token->type == TokenUse) {
		ast = lmk_parser_parseBaseImplementation(this, namespace);
	}

	else if(lmk_is_modifier_for_symbol(token)) {
		// First, get the modifiers.
		__LmkModifiers mods = lmk_getModifiersInNamespace(this, true);

		// Now...
		ast = lmk_parser_parseStatementInNamespace(this, namespace);

		if(is_undefined(ast)) {
			__lmkPrintError(this->file, "ERROR in lmk_parser_parseStatementInNamespace(LmkParser *, LmkAst *). Failed to apply modifiers to a symbol because the symbol returned was undefined.", token->line, token->column, true);
		}

		if ((mods.flags & LmkAstFlag_Async || mods.flags & LmkAstFlag_AsyncStream || mods.flags & LmkAstFlag_AsyncVoid) && ast->type != LmkAstType_FunctionDeclaration) {
			__lmkPrintError(this->file, "Attempted to modify something that is not a function with the 'async' keyword.", token->line, token->column, true);
		}

		// Now... add the modifiers for this.
		ast->flags |= mods.flags;
		ast->scope |= mods.scope;
	}

	else {
		lmk_parser_terminateUnexpectedTokenInNamespace(this->file, token);
		ast = null;
	}

	if(!(ast->scope & LmkAstScope_Declared) && !(ast->scope & LmkAstScope_Internal)) {
		ast->scope |= LmkAstScope_Declared; // It shall default to declared.
	}

	// If it is in a namespace, it has to be static.
	ast->flags |= LmkAstFlag_Static;

	return ast;
}

LmkAst* lmk_parser_parse(LmkParser* this, LmkString* id) {
	LmkAst* ast = lmk_ast_init(LmkAstType_Namespace);
	ast->id = id;
	ast->scope = LmkAstScope_Internal;
	ast->flags = LmkAstFlag_Static;
	ast->alias = lmk_str_cloneString(id);
	ast->dataType = str_clone("$std::internal::__namespace_i");
	ast->typeName = ast->dataType;

	// Insert the alias, of this namespace bruh...
	lmk_table_insert(__compiler->symbolTable, ast->alias, TypeString, (LmkMapValue) {.as_ref = ast->alias});

	// Set up the children vector.
	ast->children = lmk_vec_init(TypePointer);
	ast->children->mutable = true; // This needs to be mutable.

	// For the next token.
	LmkToken* token = lmk_parser_peek(this, 0);

	// If this does not have a bound namespace...
	if(is_undefined(this->main)) {
		this->main = ast;
	}

	// While this is not the end of the file...
	while(token->type != TokenEof) {
		if(token->type == TokenInclude) {
			lmk_parser_parseIncludeStatement(this, ast);
		}

		else if(token->type == TokenFrom) {
			lmk_parser_parseSpecificIncludeStatement(this);
		}

		else {
			LmkAst* result = lmk_parser_parseStatementInNamespace(this, ast);

			if(is_undefined(result)) {
				__lmkPrintError(__FILE__, "Internal error. A parse result for the lmk_parser_parseStatementInNamespace(LmkParser*) function returned an undefined pointer.", token->line, token->column, true);
			}

			// If this is not a base implementation, spit it out.
			if(result->type != LmkAstType_BaseImplementation) {
				// Append this to the namespace as a child
				lmk_ast_addChild(ast, result);
			}
		}

		// Advance.
		token = lmk_parser_peek(this, 0);
	}

	// Eat the trailing EOF token->
	lmk_parser_eat(this, TokenEof, "end of the file");
	ast->children->mutable = false; // This is no longer mutable.
	ast->children->cursor = 0;

	// Return the abstract syntax tree.
	return ast;	
}
