#include <lmc/emit.h>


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
		lmk_str_push(header, "#include <lmk/const.h>\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_any")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_base.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_integer")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_any.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_decimal")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_integer.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_boolean")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_decimal.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_null")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_boolean.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_iterable")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_null.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_collection")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_iterable.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_list")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_collection.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_char")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_list.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_strings")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_char.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_reflect")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_strings.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_lmk_result")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_reflect.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_memory")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_lmk_result.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_sys_env")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_memory.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_map_base")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_sys_env.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_task_runnable")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_map_base.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_task_event")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_task_runnable.h\"\n");
	}

	//? If this is neither one of the basic things or the namespace itself....
	else if(str_equals(filename, "std_io_console")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_task_event.h\"\n");
	}

	//? If this is the standard library inclusion....
	else if(str_equals(filename, "std_std")) {
		//* Include the base namespace from this one.
		lmk_str_push(header, "#include \"std_io_console.h\"\n");
	}

	//? Since this is something for some other part of everything.
	else {
		//* Include the standard library for everything.
		lmk_str_push(header, "#include \"std_std.h\"\n");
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
			lmk_str_push(id, ".h");

			// Next, import this one.
			lmk_str_push(header, "#include \"");
			lmk_str_pushString(header, id);
			lmk_str_push(header, "\"\n");
		}
	}

	//! Add spacing to make everything look neat.
	lmk_str_push(header, "\n\n");

	//* After everything, close the if guard.
	lmk_str_push(header, "#endif __");
	lmk_str_pushString(header, filename);
	lmk_str_push_char(header, '\n');

	// Log this for now.
	printf("\nThe header for \"%s\"\n%s\n", filename->raw, header->raw);

	// Return the emission pair we have created.
	return (LmkEmissionPair) {
		.header = header,
		.content = content,
		.filename = filename
	};
}
