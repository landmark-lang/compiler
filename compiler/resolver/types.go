package resolver

import (
	"crypto/sha256"
	"fmt"
	"lmc/compiler/parser"
	"lmc/config"
)

var typeID uint64 = 0

func (resolver *LmkAstResolver) GetRuntimeAlias(alias, prefix string) string {
	sha256.New().Write([]byte(alias))
	return fmt.Sprintf("%s_%x", prefix, sha256.Sum256([]byte(alias)))
}

func (resolver *LmkAstResolver) GetTypeMetadataByAlias(alias string) *LmkTypeMetadata {
	metadata, ok := resolver.TypeAliasMap[alias]

	if !ok {
		for id, mapping := range resolver.TypeAliasMap {
			if mapping.Alias == alias || id == alias {
				return mapping
			}
		}
		return nil
	}

	return metadata
}

func (resolver *LmkAstResolver) AddTypeMetadata(alias, id string, dataType *parser.LmkDataType) {
	typeID += 1

	if dataType.TypeData == nil {
		config.PrintError(fmt.Sprintf("Type data is nil for type %s", alias))
		return
	}

	prefix := "type"
	ast := dataType.TypeData

	if ast.IsClassType() {
		prefix = "class$type"
	} else if ast.IsOfType(parser.AST_TupleType) {
		prefix = "tuple$type"
	} else if ast.IsOfType(parser.AST_FunctionalType) {
		prefix = "fn$type"
	} else if ast.IsOfType(parser.AST_GenericType) {
		prefix = "template$type"
	} else if ast.IsOfType(parser.AST_TypeAlias) {
		prefix = "alias$type"
	}

	resolver.TypeAliasMap[id] = &LmkTypeMetadata{
		Alias:        alias,
		TypeID:       typeID,
		RuntimeAlias: resolver.GetRuntimeAlias(alias, prefix),
		TypeNode:     dataType,
	}
}

func (resolver *LmkAstResolver) ResolveTypeIdentifier(typeIdentifier *parser.LmkAst) {
	if typeIdentifier == nil {
		return
	}

	if !typeIdentifier.IsOfType(parser.AST_TypeIdentifier) {
		config.PrintCompilerError(typeIdentifier.Source, fmt.Sprintf("Invalid type identifier: %s", typeIdentifier.Id), int(typeIdentifier.Line), int(typeIdentifier.Column))
		return
	}

	resolver.ResolveType(typeIdentifier.AsTypeName())
}

func (resolver *LmkAstResolver) ResolveTypeAlias(typeAlias *parser.LmkTypeAlias) {
	if typeAlias.Mapping == nil {
		config.PrintError(fmt.Sprintf("Type alias %s has no mapping", typeAlias.Alias))
		return
	}

	if typeAlias.Alias == nil {
		config.PrintError(fmt.Sprintf("Type alias %s has no alias", typeAlias.Mapping))
		return
	}

	resolver.ResolveType(typeAlias.Alias)
	resolver.ResolveType(typeAlias.Mapping)
}

func (resolver *LmkAstResolver) ResolveFunctionalType(dataType *parser.LmkDataType) {
	if dataType.TypeData != nil {
		fnType := dataType.TypeData.AsFunctionalType()
		if fnType != nil {
			for _, dataType := range fnType.Params {
				resolver.ResolveTypeIdentifier(dataType)
			}

			if fnType.ReturnType != nil {
				resolver.ResolveType(fnType.ReturnType)
			}
		}
	}
}

// ResolveConcreteType Resolves a concrete type by looking it up in the current namespace and handling special cases
// like 'Self'. It also handles generic templates.
func (resolver *LmkAstResolver) ResolveConcreteType(dataType *parser.LmkDataType) {
	enclosingClass, _, currentCtx := resolver.tryResolveWithGenericTemplate(dataType)

	if dataType.TypeData != nil || currentCtx == nil {
		return
	}

	if dataType.Id == "Self" {
		if enclosingClass == nil {
			config.PrintCompilerError(currentCtx.Ast.Source, "Unexpected 'Self' type reference outside of an enclosing class", dataType.Line, dataType.Column)
			return
		}

		if enclosingClass.ResolvedType == parser.AST_BaseImplementation {
			resolver.ResolveBaseImplementation(enclosingClass)
			enclosingClass = enclosingClass.AsBaseImplementation().Class.TypeData
		}

		//? okay then.
		dataType.TypeData = enclosingClass
		dataType.Typename = enclosingClass.Alias
		dataType.IsReferenceType = enclosingClass.IsReferenceType()
		return
	}

	namespace := currentCtx.Ast.GetSourceNamespace()
	typeData := namespace.AsNamespace().LookupSymbol(dataType.Id)

	if typeData == nil {
		config.PrintCompilerError(namespace.Source, fmt.Sprintf("Type %s not found in namespace %s", dataType.Id, namespace.Alias), dataType.Line, dataType.Column)
		return
	}

	if typeData.ResolvedType == parser.AST_BaseImplementation {
		resolver.ResolveBaseImplementation(typeData)
		return
	}

	if dataType.Template == nil && typeData.GetGenericTemplate() != nil {
		dataType.Template = typeData.GetGenericTemplate()
	}

	if dataType.Template != nil {
		typeData = resolver.SubstituteTypeTemplate(typeData, dataType.Template, dataType)
	}

	if typeData.Alias == "" {
		config.PrintError(fmt.Sprintf("Type %d does not contain a type alias", typeData.ResolvedType))
		return
	}

	dataType.TypeData = typeData
	dataType.Typename = typeData.Alias
	dataType.IsReferenceType = typeData.IsReferenceType()
	dataType.ValueType = parser.ValueType_Concrete
}

func (resolver *LmkAstResolver) tryResolveWithGenericTemplate(dataType *parser.LmkDataType) (enclosingClass *parser.LmkAst, enclosingFunction *parser.LmkAst, currentCtx *parser.LmkResolvedContext) {
	currentCtx = resolver.CurrentContext()
	var genericTemplate *parser.LmkGenericTemplate

	if currentCtx == nil {
		config.PrintError(fmt.Sprintf("No current context for type %s", dataType.Id))
		return
	}

	currentAst := currentCtx.Ast
	triedFunction := false

	if currentAst == nil {
		config.PrintError(fmt.Sprintf("No current ast for type %s", dataType.Id))
		return
	}

	//? Get the value
	enclosingFunction = currentAst.GetMatchingSymbol(func(ast *parser.LmkAst) bool { return ast.IsOfType(parser.AST_FunctionDeclaration) })

	//? If there is an enclosing function, we need to check if it is a generic implementation.
	if enclosingFunction != nil {
		genericTemplate = enclosingFunction.AsFunction().GenericTemplate

		//? If there is a generic template, we need to try with it.
		if genericTemplate != nil {
			triedFunction = true
			goto ResolveWithTemplate
		}
	}

	//? Try with the enclosing class.
TryWithClass:
	triedFunction = false
	enclosingClass = currentAst.GetMatchingSymbol(func(ast *parser.LmkAst) bool { return ast.IsClassType() })

	//? If we have a class, we need to check if it is a base implementation.
	if enclosingClass != nil {
		switch enclosingClass.ResolvedType {
		case parser.AST_ClassDeclaration:
			genericTemplate = enclosingClass.AsClass().GenericTemplate
		case parser.AST_EnumDeclaration:
			genericTemplate = enclosingClass.AsEnum().GenericTemplate
		case parser.AST_BaseDeclaration:
			genericTemplate = enclosingClass.AsBase().GenericTemplate
		case parser.AST_BaseImplementation:
			genericTemplate = enclosingClass.AsBaseImplementation().Class.Template
		default:
			config.PrintError(fmt.Sprintf("Unknown class type %d for enclosing class %s", enclosingClass.ResolvedType, enclosingClass.Id))
			return
		}
	}

ResolveWithTemplate:
	if genericTemplate != nil {
		args := genericTemplate.GetList()

		if len(args) == 0 && enclosingClass != nil {
			config.PrintError(fmt.Sprintf("Generic template of enclosing class %s is empty.", enclosingClass.Id))
			return
		}

		for _, arg := range args {
			if arg.ValueType != parser.ValueType_Template {
				resolver.ResolveType(arg)
			}

			if arg.Id == dataType.Id {
				typeData := arg.TypeData
				dataType.Line = int(typeData.Line)
				dataType.Column = int(typeData.Column)
				dataType.TypeData = typeData
				dataType.Typename = arg.Typename
				dataType.IsReferenceType = typeData.IsReferenceType()
				dataType.ValueType = arg.ValueType
				return
			} else if arg.Id == "?" {
				config.PrintError(fmt.Sprintf("Generic template of enclosing class %s is empty", arg.Id))
			}
		}

		//? If our last attempt was trying with a function...
		if triedFunction {
			goto TryWithClass
		}

		return
	}

	return
}

func (resolver *LmkAstResolver) ResolveFromGenericTemplate(dataType *parser.LmkDataType) {
	enclosingClass, enclosingFunction, _ := resolver.tryResolveWithGenericTemplate(dataType)

	if enclosingClass == nil && enclosingFunction == nil {
		config.PrintError(fmt.Sprintf("No enclosing class or function found for type %s. Cannot resolve from generic template.", dataType.Id))
	}
}

func (resolver *LmkAstResolver) ResolveTupleType(dataType *parser.LmkDataType) {
	if dataType.TypeData != nil {
		tupleType := dataType.TypeData.AsFunctionalType()
		if tupleType != nil {
			for _, param := range tupleType.Params {
				resolver.ResolveVariableDeclaration(param)
			}
		}
	}
}

func (resolver *LmkAstResolver) ResolveGenericType(dataType *parser.LmkDataType) {
	if dataType.TypeData != nil && dataType.TypeData.Type == parser.AST_GenericType {
		gt := dataType.TypeData.AsGenericType()
		if gt.Constraint != nil {
			resolver.ResolveType(gt.Constraint)
		}
	}
}

func (resolver *LmkAstResolver) ResolveType(dataType *parser.LmkDataType) {
	id := dataType.Typename
	if dataType.Typename == "" {
		id = dataType.Id
	}
	config.PrintDebug("(%s) TYPE --> %s", resolver.CurrentNamespace.Source, id)

	switch dataType.ValueType {
	case parser.ValueType_Functional:
		resolver.ResolveFunctionalType(dataType)
	case parser.ValueType_Tuple:
		resolver.ResolveTupleType(dataType)
	case parser.ValueType_Concrete:
		foundType := dataType.TypeData
		if foundMeta := resolver.GetTypeMetadataByAlias(id); foundType == nil && foundMeta != nil {
			foundDataType := foundMeta.TypeNode
			foundType = foundDataType.TypeData

			dataType.TypeData = foundType
			dataType.Typename = foundDataType.Typename
			dataType.IsReferenceType = foundDataType.IsReferenceType
			dataType.ValueType = foundDataType.ValueType
		}

		if foundType != nil {
			config.PrintDebug("(%s) TYPE DATA --> %s", resolver.CurrentNamespace.Source, foundType.Alias)
			return
		}
		resolver.ResolveConcreteType(dataType)
	case parser.ValueType_Template:
		foundType := dataType.TypeData
		if foundMeta := resolver.GetTypeMetadataByAlias(id); foundType == nil && foundMeta != nil {
			foundDataType := foundMeta.TypeNode
			foundType = foundDataType.TypeData

			dataType.TypeData = foundType
			dataType.Typename = foundDataType.Typename
			dataType.IsReferenceType = foundDataType.IsReferenceType
			dataType.ValueType = foundDataType.ValueType
		}

		if foundType != nil {
			config.PrintDebug("(%s) TYPE DATA --> %s", resolver.CurrentNamespace.Source, id)
			return
		}
		resolver.ResolveFromGenericTemplate(dataType)
	default:
		config.PrintError(fmt.Sprintf("Unresolvable value type for datatype in %s: %d", resolver.CurrentNamespace.Source, dataType.ValueType))
	}

	if dataType.TypeData != nil && id != "Self" {
		if dataType.ValueType == parser.ValueType_Template {
			id = dataType.Typename
		}
		resolver.AddTypeMetadata(dataType.TypeData.Alias, id, dataType)
	}
}
