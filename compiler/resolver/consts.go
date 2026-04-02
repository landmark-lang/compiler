package resolver

import "lmc/compiler/parser"

// This struct contains metadata about a type that is needed for emitting code. It is used by the
// resolver to store information about types that is needed for emitting code, and it is used by the
// emitter to determine where to put the emitted code and for error reporting.
type LmkTypeMetadata struct {
	// The name of the type. This is used for error reporting and for determining where to put
	// the emitted code.
	Alias string

	// The numeric ID of this type. This is used for type checking and for determining where
	// to put the emitted code.
	TypeID uint64

	// The runtime type alias of this type. This is used for determining where to put the emitted code
	// and for error reporting. This is actually contained inside of an LmkDataType as we need to be
	// able to optimize the general consumption of this. This would be mangled and emitted as part
	// of the type's definition, and then used for things like function signatures and struct definitions
	// that reference this type.
	RuntimeAlias string

	// The AST node that represents this type. This is used for error reporting and for determining
	// where to put the emitted code. This is actually contained inside of an LmkDataType as we
	// need to be able to optimize the general consumption of this.
	TypeNode *parser.LmkDataType
}

type LmkResolvedContext struct {
	Ast        *parser.LmkAst
	Functions  *parser.LmkAst
	Types      *parser.LmkAst
	Namespaces *parser.LmkAst
	Values     *parser.LmkAst
}

type LmkAstResolver struct {
	// The parser that is used for resolving types and symbols.
	Parser *parser.LmkParser

	// The current namespace that we are resolving. This is used for determining where to put the emitted
	// code and for error reporting.
	CurrentNamespace *parser.LmkAst

	// The current context that we are resolving. This is used for determining where to put the emitted
	// code and for error reporting.
	Contexts []*LmkResolvedContext

	// A map from type IDs to their metadata. This is used for determining where to put the emitted
	// code for types and for error reporting.
	TypeMetadataMap map[uint64]*LmkTypeMetadata

	// A map from type aliases to their metadata. This is used for determining where to put the emitted
	// code for types and for error reporting.
	TypeAliasMap map[string]*LmkTypeMetadata
}
