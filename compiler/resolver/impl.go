package resolver

import (
	"fmt"
	"lmc/compiler/parser"
	"lmc/config"
)

func NewResolver(parser *parser.LmkParser) *LmkAstResolver {
	resolver := &LmkAstResolver{
		Parser:          parser,
		Contexts:        make([]*LmkResolvedContext, 0),
		TypeMetadataMap: make(map[uint64]*LmkTypeMetadata),
		TypeAliasMap:    make(map[string]*LmkTypeMetadata),
	}

	return resolver
}

func (resolver *LmkAstResolver) PushContext(ast *parser.LmkAst) *LmkResolvedContext {
	context := &LmkResolvedContext{
		Ast:        ast,
		Functions:  parser.InitAST(parser.AST_Namespace, nil, nil, 0, 0),
		Types:      parser.InitAST(parser.AST_Namespace, nil, nil, 0, 0),
		Namespaces: parser.InitAST(parser.AST_Namespace, nil, nil, 0, 0),
		Values:     parser.InitAST(parser.AST_Namespace, nil, nil, 0, 0),
	}
	resolver.Contexts = append(resolver.Contexts, context)

	// Set the context on the AST.
	var ctx any = context
	ast.AsContext = &ctx

	return context
}

func (resolver *LmkAstResolver) PopContext() {
	if len(resolver.Contexts) > 0 {
		resolver.Contexts = resolver.Contexts[:len(resolver.Contexts)-1]
	}
}

func (resolver *LmkAstResolver) CurrentContext() *LmkResolvedContext {
	if len(resolver.Contexts) == 0 {
		return nil
	}
	return resolver.Contexts[len(resolver.Contexts)-1]
}

func (resolver *LmkAstResolver) ResolveNamespace(ast *parser.LmkAst) {
	// Initialize the context for this namespace.
	context := resolver.PushContext(ast)
	defer resolver.PopContext()

	oldNamespace := resolver.CurrentNamespace
	resolver.CurrentNamespace = ast
	namespace := ast.AsNamespace()

	for _, imported := range namespace.Imports {
		resolver.ResolveNamespace(imported)
	}

	if namespace.Children != nil {
		for _, item := range namespace.Children.Children {
			switch item.Type {
			case parser.AST_BaseDeclaration:
				{
					resolver.ResolveBase(item)
					context.Types.AsNamespace().Children.AddChild(item)
				}
			case parser.AST_ClassDeclaration:
				{
					resolver.ResolveClass(item)
					context.Types.AsNamespace().Children.AddChild(item)
				}
			case parser.AST_FunctionDeclaration:
				{
					resolver.ResolveFunctionDeclaration(item)
					context.Functions.AsNamespace().Children.AddChild(item)
				}
			case parser.AST_VariableDeclaration:
				{
					resolver.ResolveVariableDeclaration(item)
					context.Values.AsNamespace().Children.AddChild(item)
				}
			case parser.AST_AttributeDeclaration:
				{
					resolver.ResolveAttribute(item)
					context.Types.AsNamespace().Children.AddChild(item)
				}
			case parser.AST_EnumDeclaration:
				{
					resolver.ResolveEnum(item)
					context.Types.AsNamespace().Children.AddChild(item)
				}
			case parser.AST_Namespace:
				{
					resolver.ResolveNamespace(item)
					context.Types.AsNamespace().Children.AddChild(item)
				}
			}
		}
	}

	resolver.CurrentNamespace = oldNamespace
}

func (resolver *LmkAstResolver) ResolveAttribute(ast *parser.LmkAst) {
	classData := ast.AsClass()
	if classData.Children == nil {
		return
	}

	for _, child := range classData.Children.Children {
		if child.DoesTypeMatch(parser.AST_VariableDeclaration) {
			resolver.ResolveVariableDeclaration(child)
		}
	}
}

func (resolver *LmkAstResolver) ResolveEnum(ast *parser.LmkAst) {
	enumData := ast.AsEnum()
	if enumData.Children == nil {
		return
	}

	for _, child := range enumData.Children.Children {
		if child.DoesTypeMatch(parser.AST_EnumVariant) {
			variant := child.AsEnumVariant()
			if variant.DataType != nil {
				resolver.ResolveType(variant.DataType)
			}
			for _, param := range variant.Parameters {
				resolver.ResolveType(param)
			}
		}
	}
}

func (resolver *LmkAstResolver) ResolveGenericTemplate(template *parser.LmkGenericTemplate) {
	if template == nil {
		return
	}

	for _, entry := range template.GetList() {
		resolver.ResolveGenericType(entry)
	}
}

func (resolver *LmkAstResolver) GetDataType(ast *parser.LmkAst) *parser.LmkDataType {
	if ast == nil {
		return nil
	}

	switch ast.Type {
	case parser.AST_Identifier:
		return ast.AsIdentifier().DataType
	case parser.AST_Expression:
		return ast.AsExpression().DataType
	case parser.AST_FunctionDeclaration:
		return ast.AsFunction().ReturnType
	case parser.AST_VariableDeclaration:
		return ast.AsVariable().DataType
	case parser.AST_FunctionCall:
		return ast.AsFunctionCall().DataType
	case parser.AST_ObjectLiteral:
		return ast.AsObjectLiteral().DataType
	case parser.AST_ListLiteral:
		return ast.AsListLiteral().DataType
	}

	return nil
}

func (resolver *LmkAstResolver) GetValueType(ast *parser.LmkAst) parser.LmkValueType {
	dataType := resolver.GetDataType(ast)
	if dataType == nil {
		return parser.ValueType_Concrete
	}
	return dataType.ValueType
}

func (resolver *LmkAstResolver) IsVoidType(dataType *parser.LmkDataType) bool {
	if dataType == nil {
		return true
	}
	return dataType.Typename == "std::lmk::base::fn"
}

func (resolver *LmkAstResolver) FailVoidType(ast *parser.LmkAst) {
	config.PrintCompilerError(ast.Source, "Cannot use a void value in this context", int(ast.Line), int(ast.Column))
}

func (resolver *LmkAstResolver) ReportInvalidAssignment(ast *parser.LmkAst, expected *parser.LmkDataType, found *parser.LmkDataType) {
	config.PrintCompilerError(ast.Source, fmt.Sprintf("Invalid assignment. Expected a value of type '%s' but found '%s'.", expected.Typename, found.Typename), int(ast.Line), int(ast.Column))
}

func (resolver *LmkAstResolver) ReportNullValue(ast *parser.LmkAst) {
	config.PrintCompilerError(ast.Source, "Cannot use a null value in this context", int(ast.Line), int(ast.Column))
}

func (resolver *LmkAstResolver) IsLogicalOperation(op parser.LmkOp) bool {
	return op == parser.ASTOp_ConditionalAnd || op == parser.ASTOp_ConditionalOr ||
		op == parser.ASTOp_Equals || op == parser.ASTOp_NotEquals ||
		op == parser.ASTOp_Lesser || op == parser.ASTOp_Greater ||
		op == parser.ASTOp_LesserOrEqual || op == parser.ASTOp_GreaterOrEqual
}

func (resolver *LmkAstResolver) GetTypename(ast *parser.LmkAst) string {
	dataType := resolver.GetDataType(ast)
	if dataType == nil {
		return ""
	}
	return dataType.Typename
}

func (resolver *LmkAstResolver) SetDataType(ast *parser.LmkAst, dataType *parser.LmkDataType) {
	if ast == nil {
		return
	}
	switch ast.Type {
	case parser.AST_Expression:
		ast.AsExpression().DataType = dataType
	case parser.AST_Identifier:
		ast.AsIdentifier().DataType = dataType
	case parser.AST_FunctionCall:
		ast.AsFunctionCall().DataType = dataType
	case parser.AST_ObjectLiteral:
		ast.AsObjectLiteral().DataType = dataType
	case parser.AST_ListLiteral:
		ast.AsListLiteral().DataType = dataType
	}
}

func (resolver *LmkAstResolver) MatchFunctionInNamespace(ns *parser.LmkAst, id *parser.LmkFunctionID) *parser.LmkAst {
	namespace := ns.AsNamespace()
	if namespace.Children == nil {
		return nil
	}
	for _, child := range namespace.Children.Children {
		if child.Type == parser.AST_FunctionDeclaration {
			fn := child.AsFunction()
			if fn.Identifier.Uid == id.Uid {
				return child
			}
		}
	}
	return nil
}

func (resolver *LmkAstResolver) GetTypeByAlias(alias string) *LmkTypeMetadata {
	resolvedType := resolver.TypeAliasMap[alias]
	return resolvedType
}
