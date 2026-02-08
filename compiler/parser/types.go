package parser

import (
	"strings"
)

func initDataType(name string) *LmkDataType {
	dataType := new(LmkDataType)
	dataType.IsReferenceType = false
	dataType.Template = nil
	dataType.TypeData = nil
	dataType.ValueType = ValueType_Unknown
	dataType.Typename = ""
	dataType.Id = name
	return dataType
}

func (dataType *LmkDataType) String() string {
	if dataType.Typename != "" {
		return dataType.Typename
	}

	return dataType.Id
}

func (lmkParser *LmkParser) parseTypeUtilization(parent, context *LmkAst) *LmkAst {
	token := lmkParser.next()
	ast := InitAST(AST_TypeIdentifier, context, parent, token.Line, token.Column)
	dataType := lmkParser.parseTypeIdentifier(parent, context)
	ast.Id = dataType.Id
	ast.Alias = dataType.Typename
	ast.Value = dataType
	return ast
}

func (lmkParser *LmkParser) parseFunctionType(parent, context *LmkAst) *LmkDataType {
	token := lmkParser.eat(TokenFunction, "the `fn` keyword to denote a function type")
	lmkParser.eat(TokenLParen, "a left parenthesis to begin the parameter list of a function type")

	ast := InitAST(AST_FunctionalType, context, parent, token.Line, token.Column)
	fnType := ast.AsFunctionalType()

	aliasBuilder := strings.Builder{}
	dataType := initDataType("")
	dataType.ValueType = ValueType_Functional
	dataType.IsReferenceType = true
	aliasBuilder.WriteString("fn(")

	token = lmkParser.next()

	for token.TokenType != TokenRParen {
		flags := uint32(0)

		if token.TokenType == TokenMutable {
			flags |= ASTFlag_Mutable
			lmkParser.eat(TokenMutable, "the `mut` keyword to denote a mutable parameter in a function type")
			aliasBuilder.WriteString("mut ")
		}

		typeAst := lmkParser.parseTypeUtilization(parent, context)
		paramType := typeAst.AsTypeName()
		aliasBuilder.WriteString(paramType.String())
		typeAst.Flags |= flags

		token = lmkParser.next()

		if token.TokenType != TokenRParen {
			lmkParser.eat(TokenComma, "a comma to separate parameters in a function type")
			aliasBuilder.WriteString(", ")
			token = lmkParser.next()
		}

		fnType.Params = append(fnType.Params, typeAst)
	}

	aliasBuilder.WriteString(") => ")
	lmkParser.eat(TokenRParen, "a right parenthesis to end the parameter list of a function type")

	token = lmkParser.next()

	if token.TokenType == TokenArrow {
		lmkParser.eat(TokenArrow, "an arrow `=>` to denote the return type of a function type")
		returnType := lmkParser.parseTypeIdentifier(parent, context)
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

func (lmkParser *LmkParser) parseTupleType(parent, context *LmkAst) *LmkDataType {
	//? This is a tuple type.
	token := lmkParser.eat(TokenTuple, "the `tuple` keyword to denote a tuple type")
	lmkParser.eat(TokenLParen, "a left parenthesis to begin the element list of a tuple type")

	ast := InitAST(AST_TupleType, context, parent, token.Line, token.Column)
	tupleType := ast.AsBlock()

	aliasBuilder := strings.Builder{}
	dataType := initDataType("")
	dataType.ValueType = ValueType_Tuple
	dataType.IsReferenceType = true
	aliasBuilder.WriteString("tuple(")

	token = lmkParser.next()

	for token.TokenType != TokenRParen {
		typeAst := lmkParser.parseTypeUtilization(parent, context)
		elementType := typeAst.AsTypeName()
		aliasBuilder.WriteString(elementType.String())

		token = lmkParser.next()

		if token.TokenType != TokenRParen {
			lmkParser.eat(TokenComma, "a comma to separate elements in a tuple type")
			aliasBuilder.WriteString(", ")
			token = lmkParser.next()
		}

		tupleType.AddChild(typeAst)
	}

	aliasBuilder.WriteString(")")
	lmkParser.eat(TokenRParen, "a right parenthesis to end the element list of a tuple type")

	dataType.Typename = aliasBuilder.String()
	dataType.Id = dataType.String()
	dataType.TypeData = ast

	return dataType
}

func (lmkParser *LmkParser) parseTypeIdentifier(parent, context *LmkAst) *LmkDataType {
	token := lmkParser.next()

	//? How we go about doing it.
	var dataType *LmkDataType = nil

	//? If this is bound to the type of the enclosing class (post implementation)
	switch token.TokenType {
	case TokenSelf:
		dataType = initDataType(token.Value)
		dataType.ValueType = ValueType_Concrete
		lmkParser.eat(TokenSelf, "The `Self` keyword must be used in the context of a class or base.")
	case TokenFunction:
		dataType = lmkParser.parseFunctionType(parent, context)
	case TokenTuple:
		dataType = lmkParser.parseTupleType(parent, context)
	default:
		// This is a type identifier.
		dataType = initDataType(token.Value)
		dataType.ValueType = ValueType_Concrete
		lmkParser.eat(TokenIdentifier, "an identifier that denotes the name of a type")
		token = lmkParser.next()

		if token.TokenType == TokenLBracket {
			dataType.Template = lmkParser.parseGenerics(parent, context)
			dataType.Typename = dataType.String() + dataType.Template.String()
		}
	}

	// Return this as we have it.
	return dataType
}
