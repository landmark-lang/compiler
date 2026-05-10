package emitter

import (
	"lmc/compiler/parser"
	"lmc/compiler/resolver"
)

func NewEmitter(parser *parser.LmkParser, resolver *resolver.LmkAstResolver) *LmkEmitter {
	// Because of how the parser works, the main namespace is always the last one in the list
	// of namespaces. This is because the parser pushes a new namespace onto the list of namespaces
	// only after it has finished parsing its contents, so the main namespace is the last one to be
	// pushed onto the list. This is a bit hacky, but it works for now and avoids the need for a
	// more complex system of tracking the current namespace during parsing. We may want to refactor
	// this in the future to be more elegant. Although, this is actually pretty elegant in its own
	// way, so maybe we should just leave it as is.
	main := parser.Namespaces[len(parser.Namespaces)-1]

	emitter := &LmkEmitter{
		IndentLevel:          0,
		CurrentFile:          "",
		StaticDataEmission:   new(LmkEmissionData),
		MainFunctionEmission: new(LmkEmissionData),
		MainNamespaceNode:    main,
		Resolver:             resolver,
	}

	return emitter
}

func newEmissionData() *LmkEmissionData {
	return &LmkEmissionData{
		HeaderContents: "",
		BodyContents:   "",
		Filename:       "",
	}
}
