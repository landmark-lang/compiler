package resolver

import (
	"fmt"
	"lmc/compiler/parser"
	"lmc/config"
)

func (resolver *LmkAstResolver) ResolveFunctionDeclaration(ast *parser.LmkAst) {
	if ast.Resolved {
		return
	}

	// Initialize the context for this function.
	resolver.PushContext(ast)
	defer resolver.PopContext()

	fnData := ast.AsFunction()

	// If this has a generic template...
	if fnData.GenericTemplate != nil {
		resolver.ResolveGenericTemplate(fnData.GenericTemplate)
	}

	// Resolve the return type of this function.
	if fnData.ReturnType != nil {
		resolver.ResolveType(fnData.ReturnType)
	}

	//? Now, we build the function signature.
	fnId := fnData.Identifier
	if fnId == nil {
		return
	}

	// First, create a new signature.
	fnId.Tag = ast.Id
	fnId.Signature = "fn("

	// Next, we iterate on every argument inside the function call.
	for i, arg := range fnId.Args {
		// If this is mutable...
		if (arg.Flags & parser.ASTFlag_Mutable) != 0 {
			fnId.Signature += "mut "
		}

		// Fix the argument.
		resolver.ResolveVariableDeclaration(arg)

		// Get its data type
		dataType := resolver.GetDataType(arg)
		if dataType != nil {
			fnId.Signature += dataType.Typename
		} else {
			fnId.Signature += "unknown"
		}

		//? If we are not at the end of the arguments, append a comma
		if i != len(fnId.Args)-1 {
			fnId.Signature += ", "
		}
	}

	// Push the final closing parenthesis.
	fnId.Signature += ")"

	if config.DebugMode {
		config.PrintWarning(fmt.Sprintf("Resolving function '%s' with signature '%s' and args count %d with return type \"%s\"", fnId.Tag, fnId.Signature, len(fnId.Args), fnData.ReturnType.Typename))
	}

	//? If this is a foreign function, we leave.
	if ast.Flags&parser.ASTFlag_External != 0 {
		return
	}

	// Resolve the body of this function.
	if fnData.Children != nil {
		for _, item := range fnData.Children.Children {
			resolver.ResolveStatement(item)
		}
	}

	ast.Resolved = true
}

func (resolver *LmkAstResolver) FixFunctionCall(ast *parser.LmkAst) {
	callData := ast.AsFunctionCall()
	fnId := callData.FunctionIdentifier
	if fnId == nil {
		return
	}

	// First, create a new signature.
	fnId.Signature = "fn("

	// Next, we iterate on every argument inside the function call.
	for i, arg := range fnId.Args {
		// If this is mutable...
		mutable, reference := false, false
		if (arg.Flags & parser.ASTFlag_Mutable) != 0 {
			mutable = true
		}

		if (arg.Flags & parser.ASTFlag_Reference) != 0 {
			reference = true
		}

		// Fix the argument.
		resolver.ResolveExpression(arg)

		// Get its data type
		dataType := resolver.GetDataType(arg)
		if dataType != nil {
			if reference {
				dataType.Typename = "&" + dataType.Typename
			}

			if mutable {
				dataType.Typename = "mut " + dataType.Typename
			}

			fnId.Signature += dataType.Typename
		} else {
			fnId.Signature += "unknown"
		}

		//? If we are not at the end of the arguments, append a comma
		if i != len(fnId.Args)-1 {
			fnId.Signature += ", "
		}
	}

	// Push the final closing parenthesis.
	fnId.Signature += ")"
}

func (resolver *LmkAstResolver) ResolveFunctionCall(ast *parser.LmkAst) {
	if ast.Resolved {
		return
	}

	// First, fix the function call.
	resolver.FixFunctionCall(ast)

	callData := ast.AsFunctionCall()
	fnId := callData.FunctionIdentifier
	if fnId == nil {
		return
	}

	// Try looking for this in its current scope...
	usedParent := ast.Parent
	for usedParent != nil &&
		usedParent.Type != parser.AST_Identifier &&
		usedParent.Type != parser.AST_FunctionDeclaration &&
		usedParent.Type != parser.AST_If &&
		usedParent.Type != parser.AST_While &&
		usedParent.Type != parser.AST_Else &&
		usedParent.Type != parser.AST_When &&
		usedParent.Type != parser.AST_Forever {
		usedParent = usedParent.Parent
	}

	found := resolver.GetChild(usedParent, fnId.Tag, true)

	if found != nil {
		older := found

		// This is fine.
		matched := resolver.MatchPureFunction(older, fnId)
		if matched != nil {
			callData.Tagged = matched
			fn := matched.AsFunction()
			callData.DataType = fn.ReturnType
			ast.Resolved = true
			return
		}

		// Look for it as a variadic function.
		matched = resolver.MatchVariadicFunction(older, fnId)
		if matched != nil {
			dataType := resolver.GetDataType(matched)
			if dataType != nil && dataType.TypeData != nil {
				fnType := dataType.TypeData.Value.(*parser.LmkFunctionalType)
				callData.Tagged = matched
				callData.DataType = fnType.ReturnType
				fnId.Signature = fnType.Signature
				ast.Resolved = true
				return
			}
		}
	}

	// The namespaces in this parser...
	// In Go implementation, we search in CurrentContext and its parents if needed?
	// The C implementation iterates over ALL namespaces in the parser.
	// For now, let's use our MatchFunctionInNamespace on the current namespace and built-ins.

	context := resolver.CurrentContext()
	if context != nil {
		matched := resolver.MatchFunctionInNamespace(context.Ast.GetSourceNamespace(), fnId)
		if matched != nil {
			callData.Tagged = matched
			if matched.Type == parser.AST_VariableDeclaration || (matched.Scope&parser.ASTScope_Local) != 0 {
				dataType := resolver.GetDataType(matched)
				if dataType != nil && dataType.TypeData != nil {
					fnType := dataType.TypeData.Value.(*parser.LmkFunctionalType)
					callData.DataType = fnType.ReturnType
					fnId.Signature = fnType.Signature
				}
			} else {
				fn := matched.AsFunction()
				callData.DataType = fn.ReturnType
				//callData.Typename = fn.ReturnType.Typename // In C it uses returnType->alias
			}
			ast.Resolved = true
			return
		}
	}

	// Report error if not found
	config.PrintCompilerError(ast.Source, fmt.Sprintf("Unresolved function call '%s %s'", fnId.Tag, fnId.Signature), int(ast.Line), int(ast.Column))
}
