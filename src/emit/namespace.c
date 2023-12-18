#include <lmc/emit.h>
#include <lmc/console.h>
#include <lmc/build.h>

#include <lmk/fs.h>

LmkString* statics = null;

static inline void lmk_emit_namespaceTypes(LmkASTOptimizer* this, LmkAstContext* context, LmkEmissionPair pair) {
	// Retrieve the 3 properties of a pair.
	LmkString* header = pair.header;
	LmkString* content = pair.content;
	LmkString* extra = lmk_str_init(null, true);

	// Retrieve the scope of our focus...
	Vec(LmkAstContext*)* children = context->types;

	// This is fair.
	if(context->types->length > 0) {
		lmk_str_push(header, "// Forward declaration of types and global variables to just play safe\n");
	}

	//? For each child here...
	for(int i = 0; i < children->length; i++) {
		LmkAstContext* child = lmk_vec_itemAt(children, i);

		if(child->raw->type == AST_Namespace) {
			lmk_emit_namespace(this, child);
		}

		//? If this is an attribute declaration...
		else if(child->raw->type == AST_AttributeDeclaration) {}

		//? If this is a base declaration...
		else if(child->raw->type == AST_BaseDeclaration) {
			LmkEmissionPair returned = lmk_emit_base(this, child);

			if(is_not_undefined(returned.header)) {
				lmk_str_pushString(header, returned.header);
			}

			if(is_not_undefined(returned.content)) {
				lmk_str_pushString(content, returned.content);
			}

			if(is_not_undefined(returned.filename)) {
				lmk_str_pushString(extra, returned.filename);
			}
		}

		//? If this is a class declaration...
		else if(child->raw->type == AST_ClassDeclaration) {
			LmkEmissionPair returned = lmk_emit_class(this, child);

			if(is_not_undefined(returned.header)) {
				lmk_str_pushString(header, returned.header);
			}

			if(is_not_undefined(returned.content)) {
				lmk_str_pushString(content, returned.content);
			}

			if(is_not_undefined(returned.filename)) {
				lmk_str_pushString(extra, returned.filename);
			}
		}

		//? If this is an enum declaration...
		else if(child->raw->type == AST_EnumDeclaration) {
			LmkEmissionPair returned = lmk_emit_enum(this, child);

			if(is_not_undefined(returned.header)) {
				lmk_str_pushString(header, returned.header);
			}

			if(is_not_undefined(returned.content)) {
				lmk_str_pushString(content, returned.content);
			}

			if(is_not_undefined(returned.filename)) {
				lmk_str_pushString(extra, returned.filename);
			}
		}

		//! Report this problem
		else {
			__lmkPrintError(child->raw->source, "Unexpected entity inside a namespace type.\n", child->raw->line, child->raw->column, true);
		}
	}

	// Say this again...
	if(context->types->length > 0) {
		lmk_str_push(header, "\n\n// Definition types to play safe with any file that might include this header\n");
		lmk_str_pushString(header, extra);
	}
}

static inline void lmk_emit_namespaceGlobals(LmkASTOptimizer* this, LmkAstContext* context, LmkEmissionPair pair) {
	// Retrieve the 3 properties of a pair.
	LmkString* header = pair.header;
	LmkString* content = pair.content;

	//? Retrieve the global variables...
	Vec(LmkAst*)* globals = context->values;

	//? Let us... make magic happen.
	for(int i = 0; i < globals->length; i++) {
		// Get the next global variable...
		LmkAst* global = lmk_vec_itemAt(globals, i);
		LmkVariable* var = global->value.asValue;

		// Let's emit the first part of this which is the return type.
		LmkAst* globalType = lmk_getDataType(this, this->parser, global);

		//? If this is a tuple type... we NEED to declare the type of this tuple ahead of time.
		if(globalType->type == AST_TupleType) {
			// Emit the tuple type declaration
			lmk_emit_tupleType(this, pair, globalType);
		}

		//? If this is a functional type... we NEED to declare the type first.
		else if(globalType->type == AST_FunctionalType) {
			// Emit the functional type declaration. 
			lmk_emit_functionalType(this, pair, globalType);
		}

		// Emit extern variable declaration to the header.
		lmk_str_push(header, "extern ");
		lmk_str_pushString(header, lmk_emit_typeIdentifier(globalType));
		lmk_str_push_char(header, ' ');
		lmk_str_pushString(header, lmk_emit_getIdentifier(global));
		lmk_str_push(header, ";\n");

		// Emit the variable declaration in the content itself.
		lmk_str_pushString(content, lmk_emit_typeIdentifier(globalType));
		lmk_str_push_char(content, ' ');
		lmk_str_pushString(content, lmk_emit_getIdentifier(global));
		lmk_str_push(content, ";\n");

		//? If this has an initial value, emit it forward.
		if(is_not_undefined(var->initialValue)) {
			lmk_str_push(statics, "\t");
			lmk_str_pushString(statics, lmk_emit_getIdentifier(global));
			lmk_str_push(statics, " = ");
			lmk_emit_expression(this, var->initialValue, (LmkEmissionPair) {
				.content = statics,
				.header = header,
				.filename = null
			});
			lmk_str_push(statics, ";\n");
		}

		else {
			// Push this then
			lmk_str_push(statics, "\t");
			lmk_str_pushString(statics, lmk_emit_getIdentifier(global));
			lmk_str_push(statics, " = (");
			lmk_str_pushString(statics, lmk_emit_typeIdentifier(globalType));
			lmk_str_push(statics, ") {0};\n");
		}
	}
}

static inline void lmk_emit_namespaceFunctions(LmkASTOptimizer* this, LmkAstContext* context, LmkEmissionPair pair) {
	// Retrieve the 3 properties of a pair.
	LmkString* header = pair.header;
	LmkString* content = pair.content;

	//? Retrieve the functions that exist at global scope..
	Vec(LmkAst*)* functions = context->functions;

	//? Let us... make magic happen.
	for(int i = 0; i < functions->length; i++) {
		// Get the next global function...
		LmkAst* function = lmk_vec_itemAt(functions, i);
		LmkFunction* fn = function->value.asFunction;

		// Get the function itself.
		LmkAst* type = lmk_getDataType(this, this->parser, function);

		//? If this is a tuple type... we NEED to declare the type of this tuple ahead of time.
		if(type->type == AST_TupleType) {
			// Emit the tuple type declaration
			lmk_emit_tupleType(this, pair, type);
		}

		//? If this is a functional type... we NEED to declare the type first.
		else if(type->type == AST_FunctionalType) {
			// Emit the functional type declaration. 
			lmk_emit_functionalType(this, pair, type);
		}

		//* First, identify the declaration.
		LmkString* declaration = lmk_str_init("\n", true);

		//? If this is an anonymous function....
		if((function->scope & ASTScope_Local) == ASTScope_Local) {
			// Switch it up to the return type of the functional type.
			type = fn->returnType->value.asFunctionalType->returnType;
		}

		//? If this is a foreign function....
		if((function->flags & ASTFlag_External) == ASTFlag_External) {
			lmk_str_push(declaration, "extern ");
		}

		lmk_str_pushString(declaration, lmk_emit_typeIdentifier(type));
		lmk_str_push_char(declaration, ' ');
		lmk_str_pushString(declaration, lmk_emit_getIdentifier(function));
		lmk_str_push(declaration, "(");

		// Now, it is time to push the parameters bros.
		for(int j = 0; j < fn->params->length; j++) {
			// For each parameter bro...
			LmkAst* param = lmk_vec_itemAt(fn->params, j);
			LmkAst* paramType = lmk_getDataType(this, this->parser, param);

			//? If this is a tuple type... we NEED to declare the type of this tuple ahead of time.
			if(paramType->type == AST_TupleType) {
				// Emit the tuple type declaration
				lmk_emit_tupleType(this, pair, paramType);
			}

			//? If this is a functional type... we NEED to declare the type first.
			else if(paramType->type == AST_FunctionalType) {
				// Emit the functional type declaration. 
				lmk_emit_functionalType(this, pair, paramType);
			}

			// Next, emit the parameters type
			lmk_str_pushString(declaration, lmk_emit_typeIdentifier(paramType));

			//? If this is a reference type that is not a char* or void*...
			if(
				(paramType->flags & ASTFlag_Reference) == ASTFlag_Reference &&
				!str_equals_any(paramType->id, (char*[]) { "any", "ByteArray"}, 2)
			) {
				lmk_str_push_char(declaration, '*');
			}

			// This is fair enough.
			lmk_str_push_char(declaration, ' ');
			lmk_str_pushString(declaration, lmk_emit_getIdentifier(param));

			//? If this is not the end...
			if(j + 1 < fn->params->length) {
				lmk_str_push(declaration, ", "); // Throw in a comma.
			}
		}

		// If this is a foreign function...
		if((function->flags & ASTFlag_External) != ASTFlag_External) {
			//* Now, we can define the definition.
			LmkString* definition = lmk_str_cloneString(declaration);

			// We just close this off.
			lmk_str_push(declaration, ");\n");

			//! To the definition, emit the opening brace and the newline.
			lmk_str_push(definition, ") {\n");

			//? If this does not return a value...
			if(!str_equals(function->id, "main") && str_equals(type->id, "fn")) {
				lmk_str_push(definition, "\t$new_Lifetime;\n");
			}

			//* Emit the body of the function.
			lmk_emit_functionBody(this, function, (LmkEmissionPair){ 
				.content = definition,
				.header = declaration,
				.filename = null
			});

			//? If this does not return a value...
			if(!str_equals(function->id, "main") && str_equals(type->id, "fn")) {
				lmk_str_push(definition, "\t$destroy_Lifetime;\n");
			}

			//! To the definition, emit the closing brace.
			lmk_str_push(definition, "}\n");

			//* We push the declaration to the header.
			lmk_str_pushString(content, definition);
		}

		else {
			// We just close this off.
			lmk_str_push(declaration, ");\n");
		}

		//* We push the definition to the content...
		lmk_str_pushString(header, declaration);
	}
}

LmkEmissionPair lmk_emit_namespace(LmkASTOptimizer* this, LmkAstContext* context) {
	//* Create the results to send back
	LmkString* header = lmk_str_init(null, true);
	LmkString* content = lmk_str_init(null, true);
	LmkString* filename = lmk_emit_getIdentifier(context->raw);
	boolean isBase = false;

	//! First emit the notices....
	lmk_str_push(content, "/*\n* This file was generated by version 0.0.1 of the Landmark compiler. DO NOT EDIT!!!\n*/\n");
	lmk_str_push(header, "/*\n* This file was generated by version 0.0.1 of the Landmark compiler. DO NOT EDIT!!!\n*/\n");


	//! Create the import guards...
	lmk_str_push(header, "#ifndef __");
	lmk_str_pushString(header, filename);
	lmk_str_push_char(header, '\n');
	lmk_str_push(header, "#define __");
	lmk_str_pushString(header, filename);
	lmk_str_push_char(header, '\n');

	//! Next, we push the pragma once thing.
	lmk_str_push(header, "\n#pragma once\n\n");

	//? If this is the base namespace...
	if(str_equals(filename, "std_lmk_base")) {
		lmk_str_push(header, "#include <lmk/const.h>\n");
		std_lmk_base.content = content;
		std_lmk_base.header = header;
		std_lmk_base.filename = filename;
		isBase = true;
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_memory")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_base.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_any")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_memory.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_integer")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_any.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_decimal")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_integer.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_boolean")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_decimal.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_null")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_boolean.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_iterable")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_null.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_collection")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_iterable.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_vector")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_collection.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_list")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_vector.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_char")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_list.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_strings")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_char.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_reflect")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_strings.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_result")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_reflect.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_sys_env")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_result.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_map_base")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_sys_env.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_task_runnable")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_collection_map_base.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_task_event")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_task_runnable.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_io_console")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_task_event.lmk.h\"\n");
	}

	//? If this is the standard library inclusion....
	else if(str_equals(filename, "std_std")) {} // Skip this guy out...

	//? Since this is something for some other part of everything.
	else {
		//* Include the standard library for everything.
		lmk_str_push(header, "#include \"std_std.lmk.h\"\n");
	}

	// Retrieve the original namespace...
	LmkNamespace* namespace = context->raw->value.asNamespace;

	//? If this namespace has any imports...
	if(is_not_undefined(namespace->imports)) {
		// After getting the baseline imports... it is time to import the unique things to the namespace in question.
		for(int i = 0; i < namespace->imports->length; i++) {
			// Fetch this one.
			LmkAst* ast = lmk_vec_itemAt(namespace->imports, i);

			if(is_undefined(ast)) {
				continue;
			}

			// Get the identifier of this AST.
			LmkString* id = lmk_emit_getIdentifier(ast);
			lmk_str_push(id, ".lmk.h");

			// Next, import this one.
			lmk_str_push(header, "#include \"");
			lmk_str_pushString(header, id);
			lmk_str_push(header, "\"\n");
		}
	}

	//! Add spacing to make everything look neat.
	lmk_str_push(header, "\n\n");

	//! Now... for the content body.
	lmk_str_push(content, "\n#include \"");
	lmk_str_pushString(content, filename);
	lmk_str_push(content, ".lmk.h\"\n\n");

	// Now, it is time to start the REAL emission of code, bro.
	lmk_emit_namespaceTypes(
		this,
		context, (LmkEmissionPair) { 
			.header = header,
			.content = content,
			.filename = null
		}
	); // First, emit the types.

	lmk_emit_namespaceGlobals(
		this,
		context, (LmkEmissionPair) { 
			.header = header,
			.content = content,
			.filename = null
		}
	); // Second, emit the global variables.

	lmk_emit_namespaceFunctions(
		this,
		context, (LmkEmissionPair) { 
			.header = header,
			.content = content,
			.filename = null
		}
	); // Third, emit the functions.

	if(!isBase) {
		//* After everything, close the if guard inside the header.
		lmk_str_push(header, "\n\n#endif //__");
		lmk_str_pushString(header, filename);
		lmk_str_push(header, "\n\n");
	}

	//* Just add more trailing whitespace to the content.
	lmk_str_push_char(content, '\n');

	// Create the files for writing the header and body of code.
	LmkString* headerFile = lmk_str_cloneString(__compiler->workingDirectory);	
	LmkString* mainFile = lmk_str_cloneString(__compiler->workingDirectory);

	// Add the /dist directory to this output sha.
	lmk_str_push(headerFile, "/dist/");
	lmk_str_push(mainFile, "/dist/");

	// If the dist directory does not exist...
	if(!lmk_dirExists(headerFile->raw)) {
		lmk_makeDirectory(headerFile->raw, 0777);
	}

	// This is fair enough too.
	lmk_str_pushString(headerFile, filename);
	lmk_str_pushString(mainFile, filename);

	// Add the relevant file extensions...
	lmk_str_push(headerFile, ".lmk.h");
	lmk_str_push(mainFile, ".lmk.c");

	if(!isBase) {
		//* Create the header files and populate them with content.
		lmk_makeFile(headerFile, header);
		lmk_makeFile(mainFile, content);
	}

	else {
		std_lmk_base_content = mainFile;
		std_lmk_base_header = headerFile;
	}

	// Concatenate this to the list of target files followed by a space.
	lmk_vec_push(__compiler->targetFiles, mainFile->raw);

	// Return the emission pair we have created.
	return (LmkEmissionPair) {
		.header = header,
		.content = content,
		.filename = filename
	};
}

