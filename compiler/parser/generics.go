package parser

func (class *LmkClass) GetGenericTemplate() *LmkGenericTemplate {
	return class.GenericTemplate
}

func (lmkBase *LmkBase) GetGenericTemplate() *LmkGenericTemplate {
	return lmkBase.GenericTemplate
}

func (function *LmkFunction) GetGenericTemplate() *LmkGenericTemplate {
	return function.GenericTemplate
}

func (function *LmkFunctionCall) GetGenericTemplate() *LmkGenericTemplate {
	if function.FunctionIdentifier == nil {
		return nil
	}

	return function.FunctionIdentifier.Generics
}

func (dataType *LmkDataType) GetGenericTemplate() *LmkGenericTemplate {
	return dataType.Template
}

func (lmkListLiteral *LmkListLiteral) GetGenericTemplate() *LmkGenericTemplate {
	return lmkListLiteral.Constraint
}

func (typeAlias *LmkTypeAlias) GetGenericTemplate() *LmkGenericTemplate {
	return typeAlias.Alias.Template
}

func (enum *LmkEnum) GetGenericTemplate() *LmkGenericTemplate {
	return enum.GenericTemplate
}
