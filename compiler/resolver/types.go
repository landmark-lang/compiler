package resolver

import (
	"fmt"
	"lmc/compiler/parser"
	"lmc/config"
)

func (resolver *LmkAstResolver) ResolveTypeAlias(typeAlias *parser.LmkTypeAlias) {
}

func (resolver *LmkAstResolver) ResolveFunctionalType(dataType *parser.LmkDataType) {
}

func (resolver *LmkAstResolver) ResolveConcreteType(dataType *parser.LmkDataType) {
}

func (resolver *LmkAstResolver) ResolveTupleType(dataType *parser.LmkDataType) {
}

func (resolver *LmkAstResolver) ResolveGenericType(dataType *parser.LmkDataType) {
}

func (resolver *LmkAstResolver) ResolveType(dataType *parser.LmkDataType) {
	fmt.Printf("(%s) TYPE --> %s\n", resolver.CurrentNamespace.Source, dataType.Typename)
	switch dataType.ValueType {
	case parser.ValueType_Functional:
		resolver.ResolveFunctionalType(dataType)
	case parser.ValueType_Concrete:
		resolver.ResolveConcreteType(dataType)
	case parser.ValueType_Tuple:
		resolver.ResolveTupleType(dataType)
	case parser.ValueType_Template:
		resolver.ResolveGenericType(dataType)
	default:
		config.PrintError(fmt.Sprintf("Unresolvable value type for datatype in %s: %d", resolver.CurrentNamespace.Source, dataType.ValueType))
	}
}
