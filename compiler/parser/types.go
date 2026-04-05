package parser

import (
	"lmc/config"
	"strings"
)

type LmkResolvedContext struct {
	Ast        *LmkAst
	Functions  []*LmkAst
	Types      []*LmkAst
	Namespaces []*LmkAst
	Values     []*LmkAst
}

func (rc *LmkResolvedContext) AddFunction(fn *LmkAst) {
	rc.Functions = append(rc.Functions, fn)
}

func (rc *LmkResolvedContext) AddType(fn *LmkAst) {
	rc.Types = append(rc.Types, fn)
}

func (rc *LmkResolvedContext) AddNamespace(fn *LmkAst) {
	rc.Namespaces = append(rc.Namespaces, fn)
}

func (rc *LmkResolvedContext) AddValue(fn *LmkAst) {
	rc.Values = append(rc.Values, fn)
}

func initDataType(name string, line, column int) *LmkDataType {
	dataType := new(LmkDataType)
	dataType.IsReferenceType = false
	dataType.Template = nil
	dataType.TypeData = nil
	dataType.Line = line
	dataType.Column = column
	dataType.ValueType = ValueType_Concrete
	dataType.Typename = ""
	dataType.Id = name
	return dataType
}

func (ast *LmkAst) ToEquivalentType() *LmkDataType {
	if ast == nil {
		return nil
	}

	if ast.IsOfType(AST_TypeAlias) {
		return ast.AsTypeAlias().Mapping
	}

	if ast.IsClassType() {
		dataType := initDataType(ast.Id, int(ast.Line), int(ast.Column))
		dataType.Typename = ast.Alias
		dataType.TypeData = ast
		return dataType
	}

	config.PrintCompilerError(ast.Source, "Unhandled type generation case.", int(ast.Line), int(ast.Column))
	return nil
}

func (dataType *LmkDataType) String() string {
	if dataType.Typename != "" {
		return dataType.Typename
	}

	return dataType.Id
}

func (parser *LmkParser) parseTypeUtilization(parent, context *LmkAst) *LmkAst {
	token := parser.next()
	ast := InitAST(AST_TypeIdentifier, context, parent, token.Line, token.Column)
	dataType := parser.parseTypeIdentifier(parent, context)
	ast.Id = dataType.Id
	ast.Alias = dataType.Typename
	ast.Value = dataType
	return ast
}

func (parser *LmkParser) parseFunctionType(parent, context *LmkAst) *LmkDataType {
	token := parser.eat(TokenFunction, "the `fn` keyword to denote a function type")
	parser.eat(TokenLParen, "a left parenthesis to begin the parameter list of a function type")

	ast := InitAST(AST_FunctionalType, context, parent, token.Line, token.Column)
	fnType := ast.AsFunctionalType()

	aliasBuilder := strings.Builder{}
	dataType := initDataType("", int(ast.Line), int(ast.Column))
	dataType.ValueType = ValueType_Functional
	dataType.IsReferenceType = true
	aliasBuilder.WriteString("fn(")

	token = parser.next()

	for token.TokenType != TokenRParen {
		flags := uint32(0)

		if token.TokenType == TokenMutable {
			flags |= ASTFlag_Mutable
			parser.eat(TokenMutable, "the `mut` keyword to denote a mutable parameter in a function type")
			aliasBuilder.WriteString("mut ")
		}

		typeAst := parser.parseTypeUtilization(parent, context)
		paramType := typeAst.AsTypeName()
		aliasBuilder.WriteString(paramType.String())
		typeAst.Flags |= flags

		token = parser.next()

		if token.TokenType != TokenRParen {
			parser.eat(TokenComma, "a comma to separate parameters in a function type")
			aliasBuilder.WriteString(", ")
			token = parser.next()
		}

		fnType.Params = append(fnType.Params, typeAst)
	}

	aliasBuilder.WriteString(") => ")
	parser.eat(TokenRParen, "a right parenthesis to end the parameter list of a function type")

	token = parser.next()

	if token.TokenType == TokenArrow {
		parser.eat(TokenArrow, "an arrow `=>` to denote the return type of a function type")
		returnType := parser.parseTypeIdentifier(parent, context)
		fnType.ReturnType = returnType
		aliasBuilder.WriteString(returnType.String())
	} else {
		fnType.ReturnType = nil
		aliasBuilder.WriteString("null")
	}

	dataType.Typename = aliasBuilder.String()
	dataType.Id = dataType.String()
	dataType.TypeData = ast

	return dataType
}

func (parser *LmkParser) parseTupleType(parent, context *LmkAst) *LmkDataType {
	//? This is a tuple type.
	token := parser.eat(TokenTuple, "the `tuple` keyword to denote a tuple type")
	parser.eat(TokenLParen, "a left parenthesis to begin the element list of a tuple type")

	ast := InitAST(AST_TupleType, context, parent, token.Line, token.Column)
	tupleType := ast.AsBlock()

	aliasBuilder := strings.Builder{}
	dataType := initDataType("", int(ast.Line), int(ast.Column))
	dataType.ValueType = ValueType_Tuple
	dataType.IsReferenceType = true
	aliasBuilder.WriteString("tuple(")

	token = parser.next()

	for token.TokenType != TokenRParen {
		typeAst := parser.parseTypeUtilization(parent, context)
		elementType := typeAst.AsTypeName()
		aliasBuilder.WriteString(elementType.String())

		token = parser.next()

		if token.TokenType != TokenRParen {
			parser.eat(TokenComma, "a comma to separate elements in a tuple type")
			aliasBuilder.WriteString(", ")
			token = parser.next()
		}

		tupleType.AddChild(typeAst)
	}

	aliasBuilder.WriteString(")")
	parser.eat(TokenRParen, "a right parenthesis to end the element list of a tuple type")

	dataType.Typename = aliasBuilder.String()
	dataType.Id = dataType.String()
	dataType.TypeData = ast

	return dataType
}

func (parser *LmkParser) parseTypeIdentifier(parent, context *LmkAst) *LmkDataType {
	token := parser.next()

	//? How we go about doing it.
	var dataType *LmkDataType = nil

	//? If this is bound to the type of the enclosing class (post implementation)
	switch token.TokenType {
	case TokenSelf:
		dataType = initDataType(token.Value, int(token.Line), int(token.Column))
		dataType.ValueType = ValueType_Concrete
		parser.eat(TokenSelf, "The `Self` keyword must be used in the context of a class or base.")
	case TokenFunction:
		dataType = parser.parseFunctionType(parent, context)
	case TokenTuple:
		dataType = parser.parseTupleType(parent, context)
	default:
		// This is a type identifier.
		dataType = initDataType(token.Value, int(token.Line), int(token.Column))
		dataType.ValueType = ValueType_Concrete
		parser.eat(TokenIdentifier, "an identifier that denotes the name of a type")
		token = parser.next()

		if token.TokenType == TokenLBracket {
			dataType.Template = parser.parseGenerics(parent, context)
			dataType.Typename = dataType.String() + dataType.Template.String()
		}
	}

	// Return this as we have it.
	return dataType
}

func (parser *LmkParser) parseTypeAlias(context *LmkAst) *LmkAst {
	token := parser.next()
	ast := InitAST(AST_TypeAlias, context, context, token.Line, token.Column)
	parser.eat(TokenTypeDeclaration, "the 'type' keyword to start the declaration of this type alias")

	typeAlias := ast.AsTypeAlias()
	typeAlias.Alias = parser.parseTypeIdentifier(context, context)

	//? Eat the equal sign and move forward.
	parser.eat(TokenAssignEqual, "an equals sign `=` to separate the alias from the type it aliases")
	typeAlias.Mapping = parser.parseTypeIdentifier(context, context)
	parser.parseEndOfStatement()

	//? Eat the consumable tokens.
	return ast
}
