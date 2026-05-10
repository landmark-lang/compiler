# Execution Plan for Reimplementing Resolver

This plan outlines the steps to reimplement the functions in `compiler/resolver` based on the old C implementation in `.old.compiler/src/optimize`.

## Phase 1: Preparation and Infrastructure
- [x] Ensure `LmkAstResolver` and related structs in `compiler/resolver/consts.go` have necessary fields to support the logic.

## Phase 2: Implementation (Mapped from C Source Files)

### `.old.compiler/src/optimize/general.c`
- [x] Implement/Update `NewResolver` (`impl.go`) logic based on `lmk_opt_init`.
- [x] Implement `LmkResolvedContext` initialization logic equivalent to `lmk_context_init`.
- [x] Implement generic template initialization equivalent to `lmk_template_init`.
- [x] Enhance `ResolveNamespace` (`impl.go`) to match `lmk_opt_optimizeNamespace` (handling class, attribute, base, enum, function, variable, and nested namespaces).
- [x] Implement `ResolveTupleType` (`types.go`) based on `lmk_getTupleType`.
- [x] Implement `ResolveArrayType` (helper) based on `lmk_getArrayType`.
- [x] Implement `GetTypename` (helper) based on `lmk_getTypename`.
- [x] Implement `GetDataType` (helper) based on `lmk_getDataType`.
- [x] Implement `GetValueType` (helper) based on `lmk_getValueType`.

### `.old.compiler/src/optimize/type.c`
- [x] Implement `ResolveAttribute` based on `lmk_opt_optimizeAttribute`.
- [x] Enhance `ResolveBase` (`base.go`) based on `lmk_opt_optimizeBase`.
- [x] Enhance `ResolveClass` (`class.go`) based on `lmk_opt_optimizeClass`.
- [x] Implement `ResolveEnum` based on `lmk_opt_optimizeEnum`.

### `.old.compiler/src/optimize/function.c`
- [x] Implement `ResolveReturn` based on `lmk_opt_optimizeReturn`.
- [x] Implement `ResolveStatement` (`statement.go`) based on `lmk_opt_optimizeStatement` (handling control structures, variables, directives).
- [x] Implement template initialization equivalent to `lmk_template_init` (specific to `function.c` context if different).
- [x] Implement `MatchFunctionInNamespace` helper based on `lmk_opt_matchFunctionInNamespace`.
- [x] Implement `SetDataType` (helper) based on `lmk_ast_setDataType`.
- [x] Implement `FixFunctionCall` (helper) based on `lmk_opt_fixFunctionCall`.
- [x] Implement `MatchPureFunction` (helper) based on `lmk_opt_matchPureFunction`.
- [x] Implement `MatchVariadicFunction` (helper) based on `lmk_opt_matchVariadicFunction`.
- [x] Implement `MatchConstructorFunction` (helper) based on `lmk_opt_matchConstructorFunction`.
- [x] Implement `ResolveFunctionCall` based on `lmk_opt_optimizeFunctionCall`.
- [x] Enhance `ResolveFunctionDeclaration` (`function.go`) based on `lmk_opt_optimizeFunction`.

### `.old.compiler/src/optimize/value.c` (Checklist for at least 25 entries)
- [x] Implement `ReportNullValue` (validation) based on `lmk_reportNullValue`.
- [x] Implement `ReportInvalidAssignment` (validation) based on `lmk_reportInvalidAssignment`.
- [x] Implement `IsVoidType` (helper) based on `lmk_isVoidType`.
- [x] Implement `FailVoidType` (error reporting) based on `lmk_failVoidType`.
- [x] Implement `IsLogicalOperation` (helper) based on `lmk_ast_isLogicalOperation`.
- [x] Implement `ResolveArrayLiteral` based on `lmk_opt_optimizeArrayLiteral`.
- [x] Implement `GetItemValueType` (helper) based on `lmk_opt_getItemValueType`.
- [x] Implement `IsValidTupleIndex` (helper) based on `lmk_opt_isValidTupleIndex`.
- [x] Implement `ResolveIdentifier` based on `lmk_opt_optimizeIdentifier`.
- [x] Implement `ResolveValueFunction` based on `lmk_opt_optimizeValueFunction`.
- [x] Implement `ResolveExpressionUnit` based on `lmk_opt_optimizeExpressionUnit`.
- [x] Implement `ResolveObjectReference` based on `lmk_opt_optimizeObjectReference`.
- [x] Implement `ResolveStaticReference` based on `lmk_opt_optimizeStaticReference`.
- [x] Implement `ResolveTupleLiteral` based on `lmk_opt_optimizeTupleLiteral`.
- [x] Implement `ResolveBinaryExpression` based on `lmk_opt_optimizeBinaryExpression`.
- [x] Implement `ResolveExpression` based on `lmk_opt_optimizeExpression`.
- [x] Implement `ResolveVariableDeclaration` based on `lmk_opt_optimizeVariableDeclaration`.
- [x] Implement `ResolveAssignmentExpression` based on `lmk_opt_optimizeAssignmentExpression`.
- [x] Implement `ResolveSubscriptGet` based on `lmk_opt_optimizeSubscriptGet`.
- [x] Implement `ResolveSubscriptSet` based on `lmk_opt_optimizeSubscriptSet`.
- [x] Implement `ResolveAsync` based on `lmk_opt_optimizeAsync`.
- [x] Implement `ResolveAsyncVoid` based on `lmk_opt_optimizeAsyncVoid`.
- [x] Implement `ValidateLogicalExpression` based on `lmk_opt_validateLogicalExpression`.
- [x] Implement `ValidateMathExpression` based on `lmk_opt_validateMathExpression`.
- [x] Implement `InstanceOf` resolution based on `lmk_opt_optimizeInstanceOf`.

## Phase 3: Final Verification and Cleanup
- [x] Ensure 1-to-1 capability mapping with the old C implementation.
- [x] Handle Landmark-specific structural and functional differences.
- [x] Perform manual verification and refactor code where necessary to maintain Go idioms.

## Phase 4: Preprocessing and Generics
- [x] Create `compiler/resolver/preprocessor.go` and implement `Preprocess` for all namespaces.
- [x] Move and enhance `ResolveBaseImplementation` logic into the preprocessing phase.
- [x] Integrate the `Preprocess` step into the `BuildPackage` flow in `compiler/build.go`.
- [x] Create `compiler/resolver/generics.go` as a stub for generic substitutions (with TODO for reliable implementation).
- [x] Ensure `ResolveBaseImplementation` correctly imports code from the implementation to the underlying class.
- [x] Update `ResolveNamespace` in `impl.go` to skip `AST_BaseImplementation` as it is now preprocessed.
