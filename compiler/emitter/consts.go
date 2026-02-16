package emitter

import (
	"lmc/compiler/parser"
	"lmc/compiler/resolver"
)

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

// This is the main emitter struct. It is responsible for taking the resolved AST and emitting
// the corresponding code. It contains the state needed for emitting, such as the current
// indentation level and the current file being emitted.
type LmkEmitter struct {
	// The current indentation level. This is used for formatting the emitted code.
	IndentLevel int

	// The current file being emitted. This is used for error reporting and for determining where
	// to put the emitted code.
	CurrentFile string

	// The emission information for the static data. This is where we initialize all things like global
	// variables, enum variants, and so on.
	StaticDataEmission *LmkEmissionData

	// The emission information for the main function. This is where we put the code for the main function.
	MainFunctionEmission *LmkEmissionData

	// The resolver that was used to resolve the ASTs. This is used for looking up types and functions
	// during emission.
	Resolver *resolver.LmkAstResolver

	// The AST node that represents the main namespace. We use it at the entry-point of the emitter to
	// determine where to put the emitted code for the main function and for error reporting.
	MainNamespaceNode *parser.LmkAst
}
