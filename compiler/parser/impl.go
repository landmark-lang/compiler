package parser

func (lmkBase *LmkBase) GetChildren() *LmkBlock {
	return lmkBase.Children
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
	return ast.IsOfType(AST_ClassDeclaration) || ast.IsOfType(AST_BaseDeclaration) || ast.IsOfType(AST_EnumDeclaration) || ast.IsOfType(AST_BaseImplementation)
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

func (lmkListLiteral *LmkListLiteral) AddElement(ast *LmkAst) {
	if lmkListLiteral.Elements == nil {
		lmkListLiteral.Elements = []*LmkAst{}
	}

	lmkListLiteral.Elements = append(lmkListLiteral.Elements, ast)
	lmkListLiteral.Length = uint32(len(lmkListLiteral.Elements))
}

func (namespace *LmkNamespace) LookupSymbol(id string) *LmkAst {
	if id == "" {
		return nil
	}

	for _, typeDef := range namespace.Children.Children {
		if typeDef.Id == id {
			typeDef.References += 1
			return typeDef
		}
	}

	for _, importedNamespace := range namespace.Imports {
		rawNamespace := importedNamespace.AsNamespace()
		foundType := rawNamespace.LookupSymbol(id)

		if foundType != nil {
			return foundType
		}
	}

	return namespace.lookupByAlias(id)
}

func (namespace *LmkNamespace) lookupByAlias(alias string) *LmkAst {
	if alias == "" {
		return nil
	}

	for _, typeDef := range namespace.Children.Children {
		if typeDef.Alias == alias {
			typeDef.References += 1
			return typeDef
		}
	}

	for _, importedNamespace := range namespace.Imports {
		rawNamespace := importedNamespace.AsNamespace()
		foundType := rawNamespace.lookupByAlias(alias)

		if foundType != nil {
			return foundType
		}
	}

	return nil
}

// AddImplementedBase Helper function used to add a dependency to a class.
func (class *LmkClass) AddImplementedBase(dependency *LmkAst) {
	class.Dependencies = append(class.Dependencies, dependency)
}

// HasDependency Check if we have any dependency that matches the alias given.
func (class *LmkClass) HasDependency(alias string) bool {
	for _, dependency := range class.Dependencies {
		if dependency.Alias == alias {
			return true
		}
	}
	return false
}
