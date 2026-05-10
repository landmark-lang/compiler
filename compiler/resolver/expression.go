package resolver

import (
	"fmt"
	"lmc/compiler/parser"
	"lmc/config"
)

func (resolver *LmkAstResolver) ResolveExpression(ast *parser.LmkAst) {
	if ast == nil {
		return
	}

	if ast.Resolved {
		return
	}

	// If this is not an expression but an expression unit...
	if ast.Type != parser.AST_Expression {
		resolver.ResolveExpressionUnit(ast)
		return
	}

	resolver.ResolveBinaryExpression(ast)
	ast.Resolved = true
}

func (resolver *LmkAstResolver) ResolveExpressionUnit(ast *parser.LmkAst) {
	if ast == nil {
		return
	}

	switch ast.Type {
	case parser.AST_FunctionDeclaration:
		resolver.ResolveValueFunction(ast)
	case parser.AST_ObjectReference:
		resolver.ResolveObjectReference(ast)
	case parser.AST_StaticReference:
		resolver.ResolveStaticReference(ast)
	case parser.AST_VariableDeclaration:
		resolver.ResolveVariableDeclaration(ast)
	case parser.AST_Expression:
		resolver.ResolveExpression(ast)
	case parser.AST_TupleLiteral:
		resolver.ResolveTupleLiteral(ast)
	case parser.AST_ListLiteral:
		resolver.ResolveArrayLiteral(ast)
	case parser.AST_ObjectLiteral:
		resolver.ResolveObjectLiteral(ast)
	case parser.AST_ContextLiteral:
		// Nothing to resolve for now.
	case parser.AST_FunctionCall:
		resolver.ResolveFunctionCall(ast)
	case parser.AST_Identifier:
		resolver.ResolveIdentifier(ast)
	case parser.AST_StringLiteral:
		resolver.ResolveStringLiteral(ast)
	case parser.AST_FunctionArgument:
		arg := ast.AsIdentifier()
		if arg.Tagged != nil {
			resolver.ResolveExpression(arg.Tagged)
		} else {
			config.PrintCompilerError(ast.Source, "Unresolved function argument", int(ast.Line), int(ast.Column))
			return
		}

		arg.DataType = resolver.GetDataType(arg.Tagged)
	default:
		return
	}

	//? If this is a literal... we do nothing.
	if ast.SymbolType == parser.ASTSymbol_Literal {
		return
	}
}

func (resolver *LmkAstResolver) ResolveValueFunction(ast *parser.LmkAst) {
	if ast.Resolved {
		return
	}

	valueFn := ast
	namespace := resolver.GetNamespace(ast.Context)
	if namespace == nil {
		return
	}

	// Create a new unique identifier for this anonymous function.
	nsData := namespace.AsNamespace()
	id := fmt.Sprintf("fn$_%p", ast)
	valueFn.Id = id
	valueFn.Alias = id

	// Next, fix up the child of this function declaration.
	resolver.ResolveFunctionDeclaration(valueFn)

	// Then, let's create a new identifier that denotes this thing.
	ast.Type = parser.AST_Identifier
	ast.Value = &parser.LmkIdentifier{
		Tagged:   valueFn,
		DataType: resolver.GetDataType(valueFn),
	}
	ast.Id = id

	// Add this anonymous function to its parent namespace. So that it gets organized in context correctly.
	nsData.Children.Children = append(nsData.Children.Children, valueFn)
	ast.Resolved = true
}

func (resolver *LmkAstResolver) ResolveBinaryExpression(ast *parser.LmkAst) {
	if ast.Resolved {
		return
	}

	expr := ast.AsExpression()

	// Handle unary expressions
	if expr.Operator == parser.ASTOp_UnaryNegate || expr.Operator == parser.ASTOp_Not {
		resolver.ResolveUnaryExpression(ast)
		return
	}

	//? If this is a typecast...
	if expr.Operator == parser.ASTOp_Typecast {
		resolver.ResolveTypecast(ast)
		return
	}

	if expr.Operator == parser.ASTOp_InstanceOf {
		resolver.ResolveInstanceOf(ast)
		return
	}

	//? If this expression is an inline assignment.
	if (expr.Operator & parser.ASTOp_InlineAssign) != 0 {
		// Optimize the left-hand side.
		resolver.ResolveExpressionUnit(expr.LeftHandSide)

		// Now... optimize the right-hand side.
		resolver.ResolveExpression(expr.RightHandSide)

		// Now... it's time to do what is required of us for this assignment type.
		resolver.ResolveAssignmentExpression(ast)
		return
	}

	//? If this is a subscript operation...
	if expr.Operator == parser.ASTOp_SubscriptGet {
		resolver.ResolveSubscriptGet(ast)
		return
	}

	//? if this is a subscript set operation.
	if expr.Operator == parser.ASTOp_SubscriptSet {
		resolver.ResolveSubscriptSet(ast)
		return
	}

	//? If this is an async expression.
	if expr.Operator == parser.ASTOp_Async {
		resolver.ResolveAsync(ast)
		return
	}

	//? Else if this is an async* expression
	if expr.Operator == parser.ASTOp_AsyncVoid {
		resolver.ResolveAsyncVoid(ast)
		return
	}

	//? If this is a mathematical or logical expression,
	// Optimize both sides of this expression.
	resolver.ResolveExpression(expr.LeftHandSide)
	resolver.ResolveExpression(expr.RightHandSide)

	//? If any side is an expression that cannot be assigned (void).
	if resolver.IsVoidType(resolver.GetDataType(expr.LeftHandSide)) {
		resolver.FailVoidType(expr.LeftHandSide)
	}

	if resolver.IsVoidType(resolver.GetDataType(expr.RightHandSide)) {
		resolver.FailVoidType(expr.RightHandSide)
	}

	//? If this is a logical operation...
	if resolver.IsLogicalOperation(expr.Operator) {
		resolver.ValidateLogicalExpression(ast)

		// If this did not fail... then this is now a boolean.
		// For now, setting a placeholder type "boolean"
		expr.DataType = ast.GetSourceNamespace().AsNamespace().LookupSymbol("boolean").ToEquivalentType()
	} else {
		//? If this is a mathematical operation...
		resolver.ValidateMathExpression(ast)

		// If this did not fail... then this is now an integer.
		// For now, setting a placeholder type "int32"
		expr.DataType = ast.GetSourceNamespace().AsNamespace().LookupSymbol("int32").ToEquivalentType()
	}

	// This has been resolved
	ast.Resolved = true
}

func (resolver *LmkAstResolver) ResolveUnaryExpression(ast *parser.LmkAst) {
	expr := ast.AsExpression()
	resolver.ResolveExpression(expr.LeftHandSide)
	// Typename remains same as LHS for unary negating, boolean for NOT.
	if expr.Operator == parser.ASTOp_Not {
		expr.DataType = ast.GetSourceNamespace().AsNamespace().LookupSymbol("boolean").ToEquivalentType()
	} else {
		expr.DataType = resolver.GetDataType(expr.LeftHandSide)
	}
}

func (resolver *LmkAstResolver) ResolveTypecast(ast *parser.LmkAst) {
	expr := ast.AsExpression()
	resolver.ResolveExpression(expr.LeftHandSide)
	expr.DataType = resolver.GetDataType(expr.RightHandSide)
}

func (resolver *LmkAstResolver) ResolveAssignmentExpression(ast *parser.LmkAst) {
	expr := ast.AsExpression()
	lhsType := resolver.GetDataType(expr.LeftHandSide)
	rhsType := resolver.GetDataType(expr.RightHandSide)

	if lhsType != nil && rhsType != nil {
		if lhsType.Typename != rhsType.Typename {
			resolver.ReportInvalidAssignment(ast, lhsType, rhsType)
		}
	}
	expr.DataType = lhsType
}

// ResolveSubscriptGet resolves a subscript get operation for accessing elements in an array or list within an AST node.
// TODO: This should actually review to see if the data type on the left-hand side implements the necessary base for this
// TODO| to work. Namely the IndexedCollection base.
func (resolver *LmkAstResolver) ResolveSubscriptGet(ast *parser.LmkAst) {
	expr := ast.AsExpression()
	resolver.ResolveExpression(expr.LeftHandSide)
	resolver.ResolveExpression(expr.RightHandSide)
	// Simplification: result type is same as element type of LHS (which should be an array/list)
	// In Landmark, we would look up the index in the tuple or list.
}

func (resolver *LmkAstResolver) ResolveSubscriptSet(ast *parser.LmkAst) {
	expr := ast.AsExpression()
	resolver.ResolveExpression(expr.LeftHandSide)
	resolver.ResolveExpression(expr.RightHandSide)
	// RHS is the value being set.
}

func (resolver *LmkAstResolver) ResolveInstanceOf(ast *parser.LmkAst) {
	expr := ast.AsExpression()
	resolver.ResolveExpression(expr.LeftHandSide)
	expr.DataType = ast.GetSourceNamespace().AsNamespace().LookupSymbol("boolean").ToEquivalentType()
}

func (resolver *LmkAstResolver) ValidateLogicalExpression(ast *parser.LmkAst) {
	// Ensure both sides are booleans (or compatible)
}

func (resolver *LmkAstResolver) ValidateMathExpression(ast *parser.LmkAst) {
	// Ensure both sides are numeric (or compatible)
}

func (resolver *LmkAstResolver) ResolveIdentifier(ast *parser.LmkAst) {
	found := resolver.GetChild(ast.GetParentWithChildren(), ast.Id, true)
	if found != nil {
		resolver.ResolveExpression(found)

		idData := ast.AsIdentifier()
		idData.Tagged = found
		idData.DataType = resolver.GetDataType(found)
		return
	}

	config.PrintCompilerError(ast.Source, fmt.Sprintf("Unresolved identifier '%s'", ast.Id), int(ast.Line), int(ast.Column))
}

func (resolver *LmkAstResolver) ResolveObjectReference(ast *parser.LmkAst) {
	ref := ast.AsPropertyReference()

	if ref.Value == nil || ref.Object == nil {
		config.PrintCompilerError(ast.Source, "Invalid object reference", int(ast.Line), int(ast.Column))
		return
	}

	//? Resolve the both sides of it.
	resolver.ResolveExpression(ref.Object)
	objType := resolver.GetDataType(ref.Object)

	if objType == nil {
		config.PrintCompilerError(ast.Source, fmt.Sprintf("Unresolved object type for '%s'", ref.Object.Id), int(ast.Line), int(ast.Column))
		return
	}

	// After resolving object, we should look up the value in the object's type context.
	found := resolver.GetChild(objType.TypeData, ref.Value.Id, false)

	//? No such symbol error.
	if found == nil {
		config.PrintCompilerError(ast.Source, fmt.Sprintf("Unresolved property '%s' in object '%s' of type '%s'", ref.Value.Id, ref.Object.Id, objType.TypeData.Alias), int(ast.Line), int(ast.Column))
		return
	}

	//? We found it.
	ref.Value = found
	ref.DataType = resolver.GetDataType(found)
}

func (resolver *LmkAstResolver) ResolveStaticReference(ast *parser.LmkAst) {
	ref := ast.AsPropertyReference()
	// Static reference: Object is likely a type identifier.
	if ref.Object != nil {
		resolver.ResolveExpression(ref.Object)
	}

	if ref.Object != nil {
		objType := resolver.GetDataType(ref.Object)
		if objType != nil && objType.TypeData != nil {
			found := resolver.GetChild(objType.TypeData, ref.Value.Id, false)
			if found != nil {
				ref.Value = found
				ref.DataType = resolver.GetDataType(found)
				return
			}
		}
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

func (resolver *LmkAstResolver) ResolveAsync(ast *parser.LmkAst) {
	expr := ast.AsExpression()
	resolver.ResolveExpression(expr.LeftHandSide)
	// Return type is Task[T] where T is LHS type
	expr.DataType = ast.GetSourceNamespace().AsNamespace().LookupSymbol("Task").ToEquivalentType()
}

func (resolver *LmkAstResolver) ResolveAsyncVoid(ast *parser.LmkAst) {
	expr := ast.AsExpression()
	resolver.ResolveExpression(expr.LeftHandSide)
	expr.DataType = ast.GetSourceNamespace().AsNamespace().LookupSymbol("Task").ToEquivalentType()
}
