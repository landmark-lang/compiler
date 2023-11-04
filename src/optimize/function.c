#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/optimize.h>

static inline void lmk_opt_optimizeDirective(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {

}

static inline void lmk_opt_optimizeStatement(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	//? If this is a conditional control structure...
	if(ast->type == AST_If || ast->type == AST_When || ast->type == AST_While) {
		// Fetch the conditional expression.
		LmkIf* conditional = ast->value.asIf;

		// Optimize the condition first.
		lmk_opt_optimizeExpression(this, parser, conditional->condition);

		// These are our children.
		for(int i = 0; i < conditional->children->length; i++) {
			// Get the single expression in here.
			LmkAst* child = lmk_vec_itemAt(conditional->children, i);

			// After that, we optimize it.
			lmk_opt_optimizeStatement(this, parser, child);
		}

		// If this has an else branch...
		if(is_not_undefined(conditional->elseBranch)) {
			lmk_opt_optimizeStatement(this, parser, conditional->elseBranch);
		}
	}

	//? If this is an unconditional control structure...
	else if(ast->type == AST_Else || ast->type == AST_When || ast->type == AST_Forever || ast->type == AST_While) {
		// These are our children.
		for(int i = 0; i < ast->value.children->length; i++) {
			// Get the single expression in here.
			LmkAst* child = lmk_vec_itemAt(ast->value.children, i);

			// After that, we optimize it.
			lmk_opt_optimizeStatement(this, parser, child);
		}
	}

	//? If this is a variable declaration..
	else if(ast->type == AST_VariableDeclaration) {
		lmk_opt_optimizeVariableDeclaration(this, parser, ast);
	}

	//? If this is a directive...
	else if(ast->type == AST_Directive) {
		lmk_opt_optimizeDirective(this, parser, ast);
	}

	//? If this is something else, just optimize it as an expression. The function would do the rest.
	else {
		lmk_opt_optimizeExpression(this, parser, ast);
	}
}

void lmk_opt_fixFunctionCall(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	LmkFunctionCall* fnCall = ast->value.asFunctionCall;
	LmkFunctionId* fnId = fnCall->id;
	Vec(LmkAst*)* args = fnId->params;

	// First, create a new signature.
	fnId->signature = lmk_str_init("fn(", true);

	// Next, we iterate on every argument inside the function call.
	for(int i = 0; i < args->length; i++) {
		// Get this argument.
		LmkAst* argument = lmk_vec_itemAt(args, i);

		//? If this is an identifier, at the first position, and it is THIS...
		if(argument->value.asArgument->type == AST_Identifier && i == 0 &&str_equals(argument->value.asArgument->alias, "this")) {
			continue; // Skip it.
		}

		// If this is mutable...
		if((argument->flags & ASTFlag_Mutable) == ASTFlag_Mutable) {
			lmk_str_push(fnId->signature, "mut ");
		}

		// Fix the argument.
		lmk_opt_optimizeExpression(this, parser, argument);

		// Append the typename of this expression to our signature.
		lmk_str_pushString(fnId->signature, lmk_getTypename(this, parser, argument));

		//? If we are not at the end of the arguments, append a comma
		if(i != args->length - 1) {
			lmk_str_push(fnId->signature, ", ");
		}
	}

	// Push the final closing parenthesis.
	lmk_str_push_char(fnId->signature, ')');
}

LmkAst* lmk_opt_matchPureFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast, LmkFunctionId* id) {
	// Let's get this function out.
	LmkFunction* fn = ast->value.asFunction;
	LmkAst* found = null;

	//? If one of them has a template yet the other does not....
	if(is_not_undefined(id->template) && is_undefined(fn->template)) {
		return null;
	}

	//? If this function is generic...
	if(is_not_undefined(fn->template)) {

		//? If this is not what we were looking for...
		if(is_undefined(id->template)) {
			return null;
		}

		//* Let's try looking for this one.
		LmkString* lookingFor = lmk_str_init(null, true);
		lmk_str_pushString(lookingFor, id->tag);
		lmk_str_pushString(lookingFor, id->template->value);

		//* Let's check out what we are looking for.
		found = lmk_ast_getChild(ast->context, lookingFor, false);

		//* If this is not undefined...
		if(is_not_undefined(found)) {
			return found;
		}

		//* Else, let's try generic substitution.
		found = lmk_parser_substituteTypeTemplate(parser, ast->context, ast, id->template);

		//* This is the new function.
		fn = found->value.asFunction;

		//? If the signatures of these functions do not match...
		if(!lmk_str_equals(fn->signature, id->signature)) {
			return null;
		}
	}

	//? If this is not a generic function...
	else {
		//? If the signatures of these functions do not match...
		if(!lmk_str_equals(fn->signature, id->signature)) {
			return null;
		}

		//? So they match, you can return this then.
		found = ast;
	}

	// Return whatever we have found.
	return found;
}

LmkAst* lmk_opt_matchVariadicFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast, LmkFunctionId* id) {
	// First, we check the type.
	LmkAst* type = lmk_getDataType(this, parser, ast);

	// This is fair.
	if(is_undefined(type) || type->resolvedType != AST_FunctionalType) {
		return null;
	}

	// Let's do this.
	if(!lmk_str_equals(id->signature, type->alias)) {
		return null;
	}

	//? So they match, you can return this then.
	return ast;
}

LmkAst* lmk_opt_matchConstructorFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast, LmkFunctionId* id) {
	//* First, we check this one out.
	LmkAst* class = ast;

	//? If this is a generic class...
	if(is_not_undefined(class->value.asClass->template)) {
		LmkString* lookingFor = lmk_str_init(null, true);
		lmk_str_pushString(lookingFor, class->id);
		lmk_str_pushString(lookingFor, id->template->value);

		// Now... we try to find this in the context of the original AST...
		class = lmk_ast_getChild(class->context, lookingFor, false);

		// If this was not found...
		if(is_undefined(class))
			// Let's look for it elsewhere.
			class = lmk_parser_substituteTypeTemplate(parser, ast->context, ast, id->template);
	}

	// Since what we received was the class...
	LmkClass* theClass = class->value.asClass;

	// Let's get the children of the said class.
	Vec(LmkAst*)* children = theClass->children;

	//* Now... we build the name of the constructor.
	LmkString* value = lmk_str_init("$ctor_", true);
	lmk_str_pushString(value, theClass->tag);

	//? If we find anything that matches this identifier...
	for(int i = 0; i < children->length; i++) {
		// The current child of this class we are looking at.
		LmkAst* child = lmk_vec_itemAt(children, i);

		// If this is not a function declaration, move along!!!
		if(child->type != AST_FunctionDeclaration) {
			continue;
		}

		// Extract the function here...
		LmkFunction* fn = child->value.asFunction;

		//? If this matches the constructor we are looking for...
		if(lmk_str_equals(child->id, value) && lmk_str_equals(fn->signature, id->signature)) {
			return child;
		}
	}

	//* Since we found nothing, return null.
	return null;
}

void lmk_opt_optimizeFunctionCall(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {

}

LmkAst* lmk_opt_optimizeFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	LmkFunction* function = ast->value.asFunction;

	//? For each item in this function.
	for(int i = 0; i < function->children->length; i++) {
		//* The current item.
		LmkAst* item = lmk_vec_itemAt(function->children, i);

		//* Optimize this statement.
		lmk_opt_optimizeStatement(this, parser, item);
	}

	// Still return the AST since it is technically what we are optimizing for.
	return ast;
}