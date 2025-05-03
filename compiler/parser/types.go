package parser

func initDataType(name string) *LmkDataType {
	dataType := new(LmkDataType)
	dataType.IsReferenceType = false
	dataType.Template = nil
	dataType.TypeData = nil
	dataType.ValueType = ValueType_Unknown
	dataType.Typename = ""
	dataType.Id = name
	return dataType
}

func (lmkParser *LmkParser) parseTypeIdentifier() *LmkDataType {
	token := lmkParser.next()

	//? How we go about doing it.
	var dataType *LmkDataType = nil

	//? If this is bound to the type of the enclosing class (post implementation)
	if token.TokenType == TokenSelf {
		dataType = initDataType(token.Value)
		dataType.ValueType = ValueType_Concrete
		lmkParser.eat(TokenSelf, "The `Self` keyword must be used in the context of a class or base.")
		return dataType // Does not wait for anything else.
	} else if token.TokenType == TokenFunction {
		// Parse a functional type.
	} else if token.TokenType == TokenTuple {
		// Parse a tuple.
	} else {
		// This is a type identifier.
		dataType = initDataType(token.Value)
		dataType.ValueType = ValueType_Concrete
		lmkParser.eat(TokenIdentifier, "an identifier that denotes the name of a type")
	}

	// TODO: In the future, we need to parse template utilizations.

	// Return this as we have it.
	return dataType
}
