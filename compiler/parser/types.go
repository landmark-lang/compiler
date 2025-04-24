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
	token := lmkParser.eat(TokenIdentifier, "an identifier that denotes the name of a type")
	dataType := initDataType(token.Value)
	dataType.ValueType = ValueType_Concrete

	// TODO: In the future, we need to parse template utilizations.

	// Return this as we have it.
	return dataType
}
