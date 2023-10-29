/*
LmkAst* type = lmk_getDataType(tuple);
	LmkToken* token = lmk_parser_eat(this, TokenTupleItem, "a tuple item that indicates the index of the element you wish to take from the tuple.");

	// This is a problem.
	if(tuple->type != AST_TupleType) {
		__lmkPrintError(tuple->source, "Cannot dereference as tuple item. The left hand side of this expression is not a tuple.", tuple->line, tuple->column, true);
	}

	// Next, get the index of this item
	int index = atoi(token->value->raw);

	// Let's check if this is out of bounds.
	if(index > type->value.children->length) {
		char buffer[1024];
		snprintf(buffer, 1024, "The index '%d' is out of bounds in this tuple. Expecting at most '%ld' but found '%d'.", index, type->value.children->length - 1, index);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Let's move along.
	return (LmkAst*)lmk_vec_itemAt(type->value.children, index);
*/