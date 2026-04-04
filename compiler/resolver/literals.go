package resolver

import (
	"lmc/compiler/parser"
	"lmc/config"
)

func (resolver *LmkAstResolver) ResolveStringLiteral(literal *parser.LmkAst) {
	foundOne := resolver.GetTypeMetadataByAlias("std::lmk::base::string")
	var strDataType *parser.LmkDataType

	if foundOne == nil {
		strClass := literal.GetSourceNamespace().AsNamespace().LookUpTypeById("string")

		if strClass == nil {
			config.PrintCompilerError(literal.Source, "Cannot find string class. Incomplete stdlib definition.", int(literal.Line), int(literal.Column))
			return
		}

		strDataType = strClass.ToEquivalentType()
		resolver.AddTypeMetadata(strClass.Alias, strDataType)
	} else {
		strDataType = foundOne.TypeNode
	}

	resolver.SetDataType(literal, strDataType)
}
