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
	lmk_str_push(header, "#pragma once\n");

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

	//? Since this is something for some other part of everything.
	else {
		//* Include the standard library for everything.
		lmk_str_push(header, "#include \"std_std.h\"\n");
	}

	//* After everything, close the if guard.
	lmk_str_push(header, "#endif __");
	lmk_str_pushString(header, filename);
	lmk_str_push_char(header, '\n');

	// Return the emission pair we have created.
	return (LmkEmissionPair) {
		.header = header,
		.content = content,
		.filename = filename
	};
}
