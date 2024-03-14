package parser

type LmkAstType int
type LmkSymbolType int

type LmkAst struct {
	Source       string
	Line         uint32
	Column       uint32
	Type         LmkAstType
	ResolvedType LmkAstType
	Flags        uint32
	Scope        uint32
	Emitted      bool
	AsContext    *any
	Alias        string
	Id           string
	Context      *LmkAst
	Parent       *LmkAst
	SymbolType   LmkSymbolType
	Value        *any
}

func InitAST(astType LmkAstType, context *LmkAst, parent *LmkAst, line uint32, column uint32) *LmkAst {
	ast := LmkAst{
		Type:         astType,
		Emitted:      false,
		ResolvedType: astType,
		Line:         line,
		Column:       column,
		Source:       context.Source,
		Parent:       parent,
		Context:      context,
		Flags:        0,
		Scope:        0,
		SymbolType:   0,
		AsContext:    nil,
	}

	// Now... we do the type sensitive things.
	switch astType {

	}

	return &ast
}
