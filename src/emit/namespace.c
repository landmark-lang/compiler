#include <lmc/emit.h>
#include <lmc/console.h>
#include <lmc/build.h>

#include <lmk/fs.h>

static inline void lmk_emit_namespaceTypes(LmkASTOptimizer* this, LmkAstContext* context, LmkEmissionPair pair) {
	// Retrieve the 3 properties of a pair.
	LmkString* header = pair.header;
	LmkString* content = pair.content;
	LmkString* filename = pair.filename;

	// Retrieve the scope of our focus...
	Vec(LmkAstContext*)* children = context->types;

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
			
			if(is_not_undefined(pair.header)) {
				lmk_str_pushString(header, returned.header);
			}

			if(is_not_undefined(pair.content)) {
				lmk_str_pushString(content, returned.content);
			}
		}

		//? If this is a class declaration...
		else if(child->raw->type == AST_ClassDeclaration) {
			LmkEmissionPair returned = lmk_emit_class(this, child);
			
			if(is_not_undefined(pair.header)) {
				lmk_str_pushString(header, returned.header);
			}

			if(is_not_undefined(pair.content)) {
				lmk_str_pushString(content, returned.content);
			}
		}

		//? If this is an enum declaration...
		else if(child->raw->type == AST_EnumDeclaration) {
			LmkEmissionPair returned = lmk_emit_base(this, child);
			
			if(is_not_undefined(pair.header)) {
				lmk_str_pushString(header, returned.header);
			}

			if(is_not_undefined(pair.content)) {
				lmk_str_pushString(content, returned.content);
			}
		}

		//! Report this problem
		else {
			__lmkPrintError(child->raw->source, "Unexpected entity inside a namespace type.\n", child->raw->line, child->raw->column, true);
		}
	}	
}

static inline void lmk_emit_namespaceGlobals(LmkASTOptimizer* this, LmkAstContext* context, LmkEmissionPair pair) {
	// Retrieve the 3 properties of a pair.
	LmkString* header = pair.header;
	LmkString* content = pair.content;
	LmkString* filename = pair.filename;

	//? Retrieve the global variables...
	Vec(LmkAst*)* globals = context->values;

	//? Let us... make magic happen.
	for(int i = 0; i < globals->length; i++) {
		// Get the next global variable...
		LmkAst* global = lmk_vec_itemAt(globals, i);

		// 
	}
}

static inline void lmk_emit_namespaceFunctions(LmkASTOptimizer* this, LmkAstContext* context, LmkEmissionPair pair) {
	// Retrieve the 3 properties of a pair.
	LmkString* header = pair.header;
	LmkString* content = pair.content;
	LmkString* filename = pair.filename;

	// This is fair enough.
}

LmkEmissionPair lmk_emit_namespace(LmkASTOptimizer* this, LmkAstContext* context) {
	//* Create the results to send back
	LmkString* header = lmk_str_init(null, true);
	LmkString* content = lmk_str_init(null, true);
	LmkString* filename = lmk_emit_getIdentifier(context->raw);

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
		lmk_str_push(header, "#include <lmk/const.lmk.h>\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_any")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_base.lmk.h\"\n");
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
	else if(str_equals(filename, "std_lmk_list")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_collection.lmk.h\"\n");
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
	else if(str_equals(filename, "std_memory")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_result.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_sys_env")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_memory.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_map_base")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_sys_env.lmk.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_task_runnable")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_map_base.lmk.h\"\n");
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

	// Now, it is time to start the REAL emission of code, bro.
	lmk_emit_namespaceTypes(
		this,
		context, (LmkEmissionPair) { 
			.header = header,
			.content = content,
			.filename = filename
		}
	); // First, emit the types.

	lmk_emit_namespaceGlobals(
		this,
		context, (LmkEmissionPair) { 
			.header = header,
			.content = content,
			.filename = filename
		}
	); // Second, emit the global variables.

	lmk_emit_namespaceFunctions(
		this,
		context, (LmkEmissionPair) { 
			.header = header,
			.content = content,
			.filename = filename
		}
	); // Third, emit the functions.

	//* After everything, close the if guard.
	lmk_str_push(header, "#endif //__");
	lmk_str_pushString(header, filename);
	lmk_str_push_char(header, '\n');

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

	//* Create the header files and populate them with content.
	lmk_makeFile(headerFile, header);
	lmk_makeFile(mainFile, content);

	// Return the emission pair we have created.
	return (LmkEmissionPair) {
		.header = header,
		.content = content,
		.filename = filename
	};
}
