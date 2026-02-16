package parser

func (class *LmkBase) GetChildren() *LmkBlock {
	return class.Children
}

func (impl *LmkBaseImplementation) GetChildren() *LmkBlock {
	return impl.Children
}

func (block *LmkBlock) GetChildren() *LmkBlock {
	return block
}

func (class *LmkClass) GetChildren() *LmkBlock {
	return class.Children
}

func (conditional *LmkConditional) GetChildren() *LmkBlock {
	return conditional.Children
}

func (enum *LmkEnum) GetChildren() *LmkBlock {
	return enum.Children
}

func (function *LmkFunction) GetChildren() *LmkBlock {
	return function.Children
}

func (namespace *LmkNamespace) GetChildren() *LmkBlock {
	return namespace.Children
}

func (variant *LmkEnumVariant) AddParameter(param *LmkDataType) {
	variant.Parameters = append(variant.Parameters, param)
}

func (ast *LmkAst) IsClassType() bool {
	return ast.isOfType(AST_ClassDeclaration) || ast.isOfType(AST_BaseDeclaration) || ast.isOfType(AST_EnumDeclaration) || ast.isOfType(AST_BaseImplementation)
}

func (ast *LmkObjectLiteral) AddProperty(name string, value *LmkAst) {
	if ast.Properties == nil {
		ast.Properties = make([]LmkObjectProperty, 0, 2)
	}

	ast.Properties = append(ast.Properties, LmkObjectProperty{
		Name:  name,
		Value: value,
	})
}

func (array *LmkListLiteral) AddElement(ast *LmkAst) {
	if array.Elements == nil {
		array.Elements = []*LmkAst{}
	}

	array.Elements = append(array.Elements, ast)
	array.Length = uint32(len(array.Elements))
}

func (namespace *LmkNamespace) LookUpTypeById(id string) *LmkAst {
	for _, typeDef := range namespace.Children.Children {
		if typeDef.Id == id {
			typeDef.References += 1
			return typeDef
		}
	}

	for _, importedNamespace := range namespace.Imports {
		rawNamespace := importedNamespace.AsNamespace()
		foundType := rawNamespace.LookUpTypeById(id)

		if foundType != nil {
			return foundType
		}
	}

	return nil
}
