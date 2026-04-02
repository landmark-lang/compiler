package resolver

import "lmc/compiler/parser"

func (resolver *LmkAstResolver) ResolveExpression(ast *parser.LmkAst) {
	if ast == nil {
		return
	}

	switch ast.Type {
	case parser.AST_Expression:
		resolver.ResolveBinaryExpression(ast)
	case parser.AST_Identifier:
		resolver.ResolveIdentifier(ast)
	case parser.AST_FunctionCall:
		resolver.ResolveFunctionCall(ast)
	case parser.AST_ObjectReference:
		resolver.ResolveObjectReference(ast)
	case parser.AST_StaticReference:
		resolver.ResolveStaticReference(ast)
	case parser.AST_TupleLiteral:
		resolver.ResolveTupleLiteral(ast)
	case parser.AST_ListLiteral:
		resolver.ResolveArrayLiteral(ast)
	case parser.AST_ObjectLiteral:
		resolver.ResolveObjectLiteral(ast)
	case parser.AST_ContextLiteral:
		// Nothing to resolve for now.
	}
}

func (resolver *LmkAstResolver) ResolveBinaryExpression(ast *parser.LmkAst) {
	expr := ast.AsExpression()
	if expr.LeftHandSide != nil {
		resolver.ResolveExpression(expr.LeftHandSide)
	}
	if expr.RightHandSide != nil {
		resolver.ResolveExpression(expr.RightHandSide)
	}

	// Handle special operations
	if (expr.Operator & parser.ASTOp_InlineAssign) != 0 {
		resolver.ResolveAssignmentExpression(ast)
	}

	switch expr.Operator {
	case parser.ASTOp_SubscriptGet:
		resolver.ResolveSubscriptGet(ast)
	case parser.ASTOp_SubscriptSet:
		resolver.ResolveSubscriptSet(ast)
	case parser.ASTOp_InstanceOf:
		resolver.ResolveInstanceOf(ast)
	case parser.ASTOp_ConditionalAnd, parser.ASTOp_ConditionalOr:
		resolver.ValidateLogicalExpression(ast)
	case parser.ASTOp_Addition, parser.ASTOp_Subtract, parser.ASTOp_Multiply, parser.ASTOp_Divide, parser.ASTOp_Modulo:
		resolver.ValidateMathExpression(ast)
	}
}

func (resolver *LmkAstResolver) ResolveAssignmentExpression(ast *parser.LmkAst) {
}

func (resolver *LmkAstResolver) ResolveSubscriptGet(ast *parser.LmkAst) {
}

func (resolver *LmkAstResolver) ResolveSubscriptSet(ast *parser.LmkAst) {
}

func (resolver *LmkAstResolver) ResolveInstanceOf(ast *parser.LmkAst) {
}

func (resolver *LmkAstResolver) ValidateLogicalExpression(ast *parser.LmkAst) {
}

func (resolver *LmkAstResolver) ValidateMathExpression(ast *parser.LmkAst) {
}

func (resolver *LmkAstResolver) ResolveIdentifier(ast *parser.LmkAst) {
}

func (resolver *LmkAstResolver) ResolveObjectReference(ast *parser.LmkAst) {
	ref := ast.AsPropertyReference()
	if ref.Object != nil {
		resolver.ResolveExpression(ref.Object)
	}
	if ref.Value != nil {
		resolver.ResolveExpression(ref.Value)
	}
}

func (resolver *LmkAstResolver) ResolveStaticReference(ast *parser.LmkAst) {
	ref := ast.AsPropertyReference()
	if ref.Object != nil {
		resolver.ResolveExpression(ref.Object)
	}
	if ref.Value != nil {
		resolver.ResolveExpression(ref.Value)
	}
}

func (resolver *LmkAstResolver) ResolveTupleLiteral(ast *parser.LmkAst) {
	block := ast.AsBlock()
	if block != nil {
		for _, item := range block.Children {
			resolver.ResolveExpression(item)
		}
	}
}

func (resolver *LmkAstResolver) ResolveArrayLiteral(ast *parser.LmkAst) {
	literal := ast.AsListLiteral()
	for _, item := range literal.Elements {
		resolver.ResolveExpression(item)
	}
}

func (resolver *LmkAstResolver) ResolveObjectLiteral(ast *parser.LmkAst) {
	literal := ast.AsObjectLiteral()
	for _, item := range literal.Properties {
		resolver.ResolveExpression(item.Value)
	}
}
