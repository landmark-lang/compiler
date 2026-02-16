package emitter

import "lmc/compiler/parser"

// This file contains the data structures used for emitting code from Landmark. It is separate
// from resolve.go because it is used by both the emitter and the resolver, and we want to
// avoid circular dependencies.
type LmkEmissionData struct {
	// The code put into the header  because of this emission. This is used for things
	// like function declarations and struct definitions.
	HeaderContents string

	// The code put into the body file because of this emission. This is used for things like
	// function implementations and other executable code.
	BodyContents string

	// The filename of the file being emitted. This is used for error reporting and for
	// determining where to put the emitted code.
	Filename string
}

// This struct contains metadata about a type that is needed for emitting code. It is used by the
// resolver to store information about types that is needed for emitting code, and it is used by the
// emitter to determine where to put the emitted code and for error reporting.
type TypeMetadata struct {
	// The name of the type. This is used for error reporting and for determining where to put
	// the emitted code.
	Alias string

	// The numeric ID of this type. This is used for type checking and for determining where
	// to put the emitted code.
	TypeID uint64

	// The AST node that represents this type. This is used for error reporting and for determining
	// where to put the emitted code. This is actually contained inside of an LmkDataType as we
	// need to be able to optimize the general consumption of this.
	TypeNode *parser.LmkDataType
}

// This is the main emitter struct. It is responsible for taking the resolved AST and emitting
// the corresponding code. It contains the state needed for emitting, such as the current
// indentation level and the current file being emitted.
type LmkEmitter struct {
	// The current indentation level. This is used for formatting the emitted code.
	IndentLevel int

	// The current file being emitted. This is used for error reporting and for determining where
	// to put the emitted code.
	CurrentFile string

	// A map from type IDs to their metadata. This is used for determining where to put the emitted
	// code for types and for error reporting.
	TypeMetadataMap map[uint64]*TypeMetadata

	// A map from type aliases to their metadata. This is used for determining where to put the emitted
	// code for types and for error reporting.
	TypeAliasMap map[string]*TypeMetadata

	// The emission information for the static data. This is where we initialize all things like global
	// variables, enum variants, and so on.
	StaticDataEmission *LmkEmissionData

	// The emission information for the main function. This is where we put the code for the main function.
	MainFunctionEmission *LmkEmissionData
}
