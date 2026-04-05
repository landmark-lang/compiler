package resolver

import (
	"fmt"
	"lmc/compiler/parser"
	"lmc/config"
	"sync"
)

func NewResolver(lmkParser *parser.LmkParser) *LmkAstResolver {
	resolver := &LmkAstResolver{
		mu:              sync.RWMutex{},
		Parser:          lmkParser,
		Contexts:        make([]*parser.LmkResolvedContext, 0),
		TypeMetadataMap: make(map[uint64]*LmkTypeMetadata),
		TypeAliasMap:    make(map[string]*LmkTypeMetadata),
	}

	return resolver
}

func (resolver *LmkAstResolver) GetTypeByName(name string) *parser.LmkAst {
	currentCtx := resolver.CurrentContext()

	if currentCtx != nil {
		namespace := currentCtx.Ast.GetSourceNamespace()
		return namespace.AsNamespace().LookupSymbol(name)
	}

	return nil
}

func (resolver *LmkAstResolver) PushContext(ast *parser.LmkAst) *parser.LmkResolvedContext {
	resolver.mu.Lock()
	defer resolver.mu.Unlock()

	astContext := &parser.LmkResolvedContext{
		Ast:        ast,
		Functions:  make([]*parser.LmkAst, 0, 4),
		Types:      make([]*parser.LmkAst, 0, 4),
		Namespaces: make([]*parser.LmkAst, 0, 4),
		Values:     make([]*parser.LmkAst, 0, 4),
	}
	resolver.Contexts = append(resolver.Contexts, astContext)

	// Set the context on the AST.
	ast.AsContext = astContext

	return astContext
}

func (resolver *LmkAstResolver) PopContext() {
	resolver.mu.Lock()
	defer resolver.mu.Unlock()

	if len(resolver.Contexts) > 0 {
		resolver.Contexts = resolver.Contexts[:len(resolver.Contexts)-1]
	}
}

func (resolver *LmkAstResolver) CurrentContext() *parser.LmkResolvedContext {
	resolver.mu.RLock()
	defer resolver.mu.RUnlock()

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
					context.AddType(item)
				}
			case parser.AST_ClassDeclaration:
				{
					resolver.ResolveClass(item)
					context.AddType(item)
				}
			case parser.AST_FunctionDeclaration:
				{
					resolver.ResolveFunctionDeclaration(item)
					context.AddFunction(item)
				}
			case parser.AST_VariableDeclaration:
				{
					resolver.ResolveVariableDeclaration(item)
					context.AddValue(item)
				}
			case parser.AST_AttributeDeclaration:
				{
					resolver.ResolveAttribute(item)
					context.AddType(item)
				}
			case parser.AST_EnumDeclaration:
				{
					resolver.ResolveEnum(item)
					context.AddType(item)
				}
			case parser.AST_Namespace:
				{
					resolver.ResolveNamespace(item)
					context.AddNamespace(item)
				}
			case parser.AST_BaseImplementation:
				{
					// Already handled by preprocessing phase in preprocessor.go
				}
			default:
				config.PrintCompilerError(item.Source, fmt.Sprintf("Unexpected item of type '%s' in namespace", item.Alias), int(item.Line), int(item.Column))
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
	case parser.AST_Identifier, parser.AST_FunctionArgument:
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
	case parser.AST_StringLiteral:
		return ast.GetSourceNamespace().AsNamespace().LookupSymbol("string").ToEquivalentType()
	case parser.AST_IntLiteral:
		return ast.GetSourceNamespace().AsNamespace().LookupSymbol("int").ToEquivalentType()
	case parser.AST_BooleanLiteral:
		return ast.GetSourceNamespace().AsNamespace().LookupSymbol("boolean").ToEquivalentType()
	case parser.AST_ContextLiteral:
		return ast.GetSourceNamespace().AsNamespace().LookupSymbol("Context").ToEquivalentType()
	case parser.AST_CharacterLiteral:
		return ast.GetSourceNamespace().AsNamespace().LookupSymbol("byte").ToEquivalentType()
	case parser.AST_FloatLiteral:
		return ast.GetSourceNamespace().AsNamespace().LookupSymbol("float").ToEquivalentType()
	case parser.AST_LongLiteral:
		return ast.GetSourceNamespace().AsNamespace().LookupSymbol("int128").ToEquivalentType()
	case parser.AST_NullLiteral:
		return ast.GetSourceNamespace().AsNamespace().LookupSymbol("any").ToEquivalentType()
	case parser.AST_TypeIdentifier:
		dataType := ast.AsTypeName()
		resolver.ResolveType(dataType)
		return dataType
	default:
		config.PrintCompilerError(ast.Source, fmt.Sprintf("Unexpected AST type '%d'", ast.ResolvedType), int(ast.Line), int(ast.Column))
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

func (resolver *LmkAstResolver) GetItemValueType(dataType *parser.LmkDataType) parser.LmkValueType {
	if dataType == nil {
		return 0
	}

	if dataType.TypeData != nil {
		switch dataType.TypeData.ResolvedType {
		case parser.AST_TupleType:
			return parser.ValueType_Tuple
		case parser.AST_GenericType:
			return parser.ValueType_Template
		case parser.AST_FunctionalType:
			return parser.ValueType_Functional
		case parser.AST_TypeAlias:
			return parser.ValueType_TypeAlias
		default:
			return parser.ValueType_Concrete
		}
	}

	return parser.ValueType_Concrete
}

func (resolver *LmkAstResolver) IsValidTupleIndex(item string) bool {
	if item == "" {
		return false
	}

	for _, char := range item {
		if char < '0' || char > '9' {
			return false
		}
	}

	return true
}

func (resolver *LmkAstResolver) GetNamespace(ast *parser.LmkAst) *parser.LmkAst {
	current := ast
	for current != nil && current.Type != parser.AST_Namespace {
		current = current.Parent
	}
	return current
}

func (resolver *LmkAstResolver) GetParentFunction(ast *parser.LmkAst) *parser.LmkAst {
	current := ast
	for current != nil && current.Type != parser.AST_FunctionDeclaration {
		current = current.Parent
	}
	return current
}

func (resolver *LmkAstResolver) GetChild(parent *parser.LmkAst, id string, recursive bool) *parser.LmkAst {
	if parent == nil {
		return nil
	}

	var children []*parser.LmkAst
	switch parent.Type {
	case parser.AST_Namespace:
		ns := parent.AsNamespace()
		if ns.Children != nil {
			children = ns.Children.Children
		}
	case parser.AST_BaseDeclaration:
		base := parent.AsBase()
		if base.Children != nil {
			children = base.Children.Children
		}
	case parser.AST_ClassDeclaration:
		class := parent.AsClass()
		if class.Children != nil {
			children = class.Children.Children
		}
	case parser.AST_EnumDeclaration:
		enum := parent.AsEnum()
		if enum.Children != nil {
			children = enum.Children.Children
		}
	case parser.AST_FunctionDeclaration:
		fn := parent.AsFunction()
		if fn.Children != nil {
			children = fn.Children.Children
		}
		// Also look at function parameters
		for _, param := range fn.Identifier.Args {
			if param.Id == id {
				return param
			}
		}
	case parser.AST_If, parser.AST_While:
		cond := parent.AsConditional()
		if cond.Children != nil {
			children = cond.Children.Children
		}

	case parser.AST_BaseImplementation:
		impl := parent.AsBaseImplementation()
		if impl.Children != nil {
			children = impl.Children.Children
		}

	default:
		config.PrintCompilerError(parent.Source, fmt.Sprintf("Unexpected parent type '%d'", parent.Type), int(parent.Line), int(parent.Column))
		return nil
	}

	for _, child := range children {
		if child.Id == id {
			return child
		}
	}

	if recursive && parent.Parent != nil {
		return resolver.GetChild(parent.Parent, id, recursive)
	}

	return nil
}

func (resolver *LmkAstResolver) MatchPureFunction(ast *parser.LmkAst, id *parser.LmkFunctionID) *parser.LmkAst {
	if !ast.IsOfType(parser.AST_FunctionDeclaration) {
		return nil
	}

	//? Resolve the function declaration first.
	resolver.ResolveFunctionDeclaration(ast)

	//? now, go ahead.
	fn := ast.AsFunction()
	var found *parser.LmkAst

	if id.Generics != nil && fn.GenericTemplate == nil {
		return nil
	}

	if fn.GenericTemplate != nil {
		if id.Generics == nil {
			return nil
		}

		// Looking for a specialized version
		lookingFor := id.Tag + id.Generics.String()
		// Search in current context
		context := resolver.CurrentContext()
		if context != nil {
			// Find child by ID in the function namespace
			for _, child := range context.Functions {
				if child.Id == lookingFor {
					return child
				}
			}
		}

		// Substitution logic would go here if not found, but it might be complex.
		// For now, let's stick to matching signatures.
		if fn.Identifier.Signature == id.Signature {
			return ast
		}

		if config.DebugMode {
			config.PrintWarning(fmt.Sprintf("Looking for \"%s\" but found \"%s\" from %s", lookingFor, fn.Identifier.Signature, ast.Id))
		}
	} else {
		if fn.Identifier.Signature == id.Signature {
			return ast
		}

		if config.DebugMode {
			config.PrintWarning(fmt.Sprintf("Looking for \"%s\" but found \"%s\" from %s", id.Signature, fn.Identifier.Signature, ast.Id))
		}
	}

	return found
}

func (resolver *LmkAstResolver) MatchVariadicFunction(ast *parser.LmkAst, id *parser.LmkFunctionID) *parser.LmkAst {
	if ast.Type != parser.AST_VariableDeclaration && ast.Type != parser.AST_Identifier {
		return nil
	}

	dataType := resolver.GetDataType(ast)
	if dataType == nil || dataType.TypeData == nil || dataType.TypeData.ResolvedType != parser.AST_FunctionalType {
		return nil
	}

	fnType := dataType.TypeData.Value.(*parser.LmkFunctionalType)
	if id.Signature != dataType.Typename && id.Signature != fnType.Signature {
		return nil
	}

	return ast
}

func (resolver *LmkAstResolver) SetDataType(ast *parser.LmkAst, dataType *parser.LmkDataType) {
	if ast == nil {
		return
	}

	if dataType.Typename == "" {
		dataType.Typename = dataType.TypeData.Alias
	}

	switch ast.Type {
	case parser.AST_Expression:
		ast.AsExpression().DataType = dataType
	case parser.AST_Identifier, parser.AST_FunctionArgument:
		ast.AsIdentifier().DataType = dataType
	case parser.AST_FunctionCall:
		ast.AsFunctionCall().DataType = dataType
	case parser.AST_ObjectLiteral:
		ast.AsObjectLiteral().DataType = dataType
	case parser.AST_ListLiteral:
		ast.AsListLiteral().DataType = dataType
	case parser.AST_StringLiteral, parser.AST_IntLiteral, parser.AST_FloatLiteral, parser.AST_CharacterLiteral:
		return
	default:
		config.PrintCompilerError(ast.Source, fmt.Sprintf("Cannot set data type on AST node of type '%d'", ast.Type), int(ast.Line), int(ast.Column))
	}
}

func (resolver *LmkAstResolver) MatchFunctionInNamespace(ns *parser.LmkAst, id *parser.LmkFunctionID) *parser.LmkAst {
	namespace := ns.AsNamespace()
	if namespace.Children == nil {
		return nil
	}
	for _, child := range namespace.Children.Children {
		if child.Type == parser.AST_FunctionDeclaration && child.Id == id.Tag {
			found := resolver.MatchPureFunction(child, id)
			if found != nil {
				return found
			}
		} else if child.Type == parser.AST_VariableDeclaration && child.Id == id.Tag {
			found := resolver.MatchVariadicFunction(child, id)
			if found != nil {
				return found
			}
		}
	}
	return nil
}

func (resolver *LmkAstResolver) GetTypeByAlias(alias string) *LmkTypeMetadata {
	resolvedType := resolver.TypeAliasMap[alias]
	return resolvedType
}
