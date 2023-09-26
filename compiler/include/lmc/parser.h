#ifndef LandmarkInternal_Compiler_Parser
#define LandmarkInternal_Compiler_Parser

#include <lmk/types.h>
#include <lmc/token.h>
#include <lmc/manifest.h>
#include <lmc/ast.h>

#define str_clone(x) 			lmk_str_init(x, false)

typedef struct __LMK__MODIFIERS {
	uint32_t scope;
	uint32_t flags;
}	__LmkModifiers;

typedef struct __LMK_Parser {
	/// The list of tokens inside of this 
	Vec(LmkToken*)* tokens;

	/// The namespaces that this 
	Vec(LmkAst*)* imports;

	/// The Landmark Abstract Syntax tree that denotes the main namespace. 
	LmkAst* main;

	/// The absolute path to the file that this parser is currently occupied with.
	char* file;

	/// The root directory of the project this parser is building.
	char* root;

	/// The Landmark manifest associated with the entire namespace importation.
	LmkPackageManifest* manifest;

	/// The currently running import jobs
	Vec(char*) importJobs;
}	LmkParser;

/**
 * @since 0.0.1
 * @brief This is a function used to create a parser from a token vector and the path of the main namespace of the
 * project in question.
 *
 * @param tokens The token vector that make up the main namespace
 * @param entry The relative path of the main namespace for the package to parse in question.
 * @param root The path that denotes the root directory for the entire package this parser is building in question.
 * @param manifest The manifest of the package in that given directory.
 *
 * @return A new parser that should typically be for the root of a package.
 * @note This is designed to build starting from the entry point of any application. It is required that you do not
 * use this to parse individual Landmark scripts or you might experience unintended behaviour.
 */
LmkParser* lmk_parser_init(Vec(LmkToken*)* tokens, char* entry, char* root, LmkPackageManifest* manifest);

/**
 * @since 0.0.1
 * @brief This is a function that is used to parse the token vector inside of a parser into an Abstract Syntax Tree
 * that would always represent a namespace.
 * 
 * @param this The parser to work with
 * @param id The identifier of the namespace
 *
 * @return An AST that denotes the root namespace of the parser.
 */
LmkAst* lmk_parser_parse(LmkParser* this, LmkString* id);

/**
 * @since 0.0.1
 * @brief A function used to eat the topmost token in a parser's stream from a context where a token type is already
 * expected or known. Which  is typically the case I guess.
 */
LmkToken* lmk_parser_eat(LmkParser* this, TokenType expected, const char* errorMessage);

/**
 * @since 0.0.1
 * @brief A function used to read the token in a parser ahead by a fixed number. It is usually meant to be used in a
 * context where we do not know exactly what it is but we have certain logical assumptions or expectations.
 */
LmkToken* lmk_parser_peek(LmkParser* this, size_t ahead);

uint32_t get_matching_operator(TokenType token_type);

boolean lmk_is_modifier_for_symbol(LmkToken* token);

/// This is a function used to check if a given operator is in fact an arithmetic operator.
boolean lmk_is_arithmetic_operator(LmkToken* token);

/// @brief  
boolean lmk_is_bitwise_operator(LmkToken* token);

/**
 This is used to check if a given operator denotes a logical operator.
*/
boolean lmk_is_logical_operator(LmkToken* token);

/**
 This is used to check if a given operator denotes a binary or unary operator.
*/
boolean lmk_is_operator(LmkToken* token);


__LmkModifiers lmk_getModifiersInNamespace(LmkParser* this, boolean throws);


__LmkModifiers lmk_getModifiersInClass(LmkParser* this);


boolean lmk_is_assignment_operator(LmkToken* token);


char* lmk_getTypeName(LmkParser* this, LmkString* value);


char* lmk_getTypenameFromToken(LmkParser* this, LmkToken* token);


void lmk_setAliasFromContext(LmkParser* this, LmkAst* context, LmkAst* symbol);

void lmk_parser_parseEndOfStatement(LmkParser* this);

/**
 * @since 0.0.1
 * @brief This is a function used to retrieve a symbol at the global scale using its unique identifier.
 */
LmkAst* lmk_parser_getSymbolById(LmkParser* this, LmkAst* ns, LmkString* name);

/**
 * @since 0.0.1
 * @brief This is a function used to retrieve a symbol at the global scale using its raw value.
 */
LmkAst* lmk_parser_getSymbolByRaw(LmkParser* this, LmkAst* ns, LmkString* name);

/**
 * @since 0.0.1
 * @brief A function used to parse composite statements in Landmark source code.
 */
LmkAst* lmk_parser_parseStatement(LmkParser* this, LmkAst* context, boolean standalone);

/**
 * @since 0.0.1
 * @brief Initializes a tuple type.
 */
LmkAst* lmk_initializeTupleType(LmkParser* this, LmkAst* context, LmkToken* token);

/**
 * @since 0.0.1
 * @brief Used to eat the trailing semicolon at the tail of a statement.
 */
void lmk_parser_parseEndOfStatement(LmkParser* this);

/**
 * @since 0.0.1
 * @brief This is used to parse binary operations in their necessary order of precedence.
 */
LmkAst* lmk_parser_parseExpression(LmkParser* this, LmkAst* context);


/**
 * @since 0.0.1
 * @brief This is used to create function call ASTs that map to operators declared using syntactic sugar. THIS
 * DOES NOT PARSE! It only creates the ASTs and would leave it to the caller to populate/modify the ASTs as is
 * required. 
 */
LmkAst* lmk_parserUtil_createOperatorCall(LmkParser* this, LmkAst* context);

/**
 * @since 0.0.1
 * @brief This is used to make a return statement using the information we have collected.
 */
LmkAst* lmk_parser_makeReturnStatement(LmkParser* this, LmkAst* context, LmkAst* ast);


/**
 * @since 0.0.1
 * @brief This is used to make a directive statement.
 */
LmkAst* lmk_parser_makeDirectiveStatement(LmkParser* this, LmkAst* context, int type, LmkAst* lhs, LmkAst* rhs);

/**
 * @since 0.0.1
 * @brief This is typically used to parse an identifier for a variable.
 */
LmkAst* lmk_parseVariableWithHint(LmkParser* this, LmkToken* token, LmkAst* context, LmkAst* var);

/**
 * @brief This is used to create a function call that maps to an inline allocation
 */
LmkAst* lmk_parser_parseInlineAllocator(LmkParser* this, LmkAst* context, LmkAst* lhs);

/**
 * @since 0.0.1
 * @brief This is used to parse the subscript operator after we come across it. This operation requires that
 * the left hand side of the expression be known before you embark on it.
 */
LmkAst* lmk_parser_parseSubscriptOperator(LmkParser* this, LmkAst* context, LmkAst* lhs);

/**
 * @since 0.0.1
 * @brief This is used to parse the type of the return value or annotated value of a function or variable
 * respectively. Basically, this function exists to parse whatever version of a type name after the colon would
 * be present after a colon.
 */
LmkAst* lmk_parser_parseTypeForDeclaration(LmkParser* this, LmkAst* context);

/**
 * @since 0.0.1
 * @brief This is used to parse the declaration of a variable in a given context. It should return an abstract
 * syntax tree that represents the variable that was parsed at THAT given context.
 *
 * @note When this is in the context of a class, it is expected that you parse the variable declaration as a field.
 */
LmkAst* lmk_parseVariableDeclaration(LmkParser* this, LmkAst* context);

/**
 * @since 0.0.1
 * @brief This is used to parse the declaration of a function in a given context and this should not be mixed with
 * the kind of function declaration that happens when you assign the value of a variable to a function. This is much
 * different from that and is generally when properly declaring a function at a given scope.
 * 
 * @example ```lmk
 * __declared
 * function someProcedure(blah: Blah): Blah {
 * 		// That does something.
 * }
 * ```
 *
 * @note When this is in the context of a class, it is expected that you parse the variable declaration as a field.
 */
LmkAst* lmk_parseFunctionDeclaration(LmkParser* this, LmkAst* context);

/**
 * @since 0.0.1
 * @brief This is used to parse the declaration of some function as the value of a given variable. This is one of the
 * many things that makes higher order functions possible in Landmark.
 * 
 * For instance, this is possible and a good example of where this concept is most probably used.
 * ```lmk
 * let eventListener: function(Event) = function(event: Event) {
 * 		// Do something else
 * }
 * 
 * let otherListener: async function(Event) = async function(event: Event) {
 * 		// Do something
 * }
 * ```
 */
LmkAst* lmk_parseFunctionAsValue(LmkParser* this, LmkAst* context);

/**
 * @since 0.0.1
 * @brief This is used to parse the declaration of a variable or something else where a function is its
 * type. It might look awkward in practice but it just makes for better functional programming support. I suppose.
 */
LmkAst* lmk_parseFunctionAsType(LmkParser* this, LmkAst* context);

/**
 * @since 0.0.1
 * @brief This is used to retrieve the abstract syntax tree that represents the body of a class and its declaration
 * or something like that. Basically.
 */
LmkAst* lmk_getClassDeclaration(LmkParser* this, LmkAst* context, LmkString* name);


/**
 * @since 0.0.1
 * @brief This is used to check if a class implements a base using its name.
 */
LmkAst* lmk_parser_classImplements(LmkAst* this, LmkString* name);

/**
 * @since 0.0.1
 * @brief This is used to parse the block of code that makes up the body of a function.
 */
LmkAst* lmk_parseStatementInFunction(LmkParser* this, LmkAst* function);

/**
 * @since 0.0.1
 * @brief This is used to parse the reference to some structural type. Or something.
 */
LmkAst* lmk_parser_parseStructuralReference(LmkParser* this, LmkAst* context, LmkAst* lhs);

/**
 * @since 0.0.1
 * @brief This is used to parse the reference to some field or class method.
 */
LmkAst* lmk_parser_parseObjectReference(LmkParser* this, LmkAst* context, LmkAst* lhs);


/**
 * @since 0.0.1
 * @brief This function is used to parse a function call.
 */
LmkAst* lmk_parser_parseFunctionCall(LmkParser* this, LmkAst* context);


/**
 * @since 0.0.1
 * @brief Used to parse tuple types to facilitate returning tuples. Something like that. Noting how useful this
 * concept is.
 */
LmkAst* lmk_parseTupleAsType(LmkParser* this, LmkAst* context);

/**
 * @since 0.0.1
 * @brief This is used to parse the attributes bound to a class, base, variable, field, function, or function 
 * parameter.
 */
Vec(LmkAst*)* lmk_parser_parseAttributes(LmkParser* this, LmkAst* context);

/**
 * @since 0.0.1
 * @brief This is used to parse the declaration of a template for a template type. It does not understand any
 * specificity or nuances that the specific template type requires. If there is any such template type, you are
 * required to handle further processing. On your own.
 */
LmkAst* lmk_parser_parseTemplateDeclaration(LmkParser* this, LmkAst* context);


/**
 * @since 0.0.1
 * @brief This is used to parse the declaration of a base which is kind of like a Java `interface` or a Rust 
 * `trait`. They might have a body or have no bodies. A base with no body is called a `behavioral` trait and one
 * with a body is called a `deterministic` trait.
 */
LmkAst* lmk_parser_parseBaseDeclaration(LmkParser* this, LmkAst* context);


/**
 * @since 0.0.1
 * @brief This function is used to parse the declaration of a base in Landmark.
 */
LmkAst* lmk_parser_parseBaseImplementation(LmkParser* this, LmkAst* context);


/**
 * @since 0.0.1
 * @brief This is used to parse the declaration of a class which is kind of like a Java `class` mixed with a 
 * Rust `struct`. They might have a body or have no bodies. A `class` without a body would always spawn an
 * undefined value.
 */
LmkAst* lmk_parser_parseClassDeclaration(LmkParser* this, LmkAst* context);

/**
 * @since 0.0.1
 * @brief This is a helper function used to parse a statement in a class. 
 */
LmkAst* lmk_parseStatementInClass(LmkParser* this, LmkAst* context);

/**
 * @since 0.0.1
 * @brief This is used to parse includes that come from the standard library. Useful for bootstrapping the 
 * runtime and all necessary parts of code to any app/library before it is compiled.
 */
LmkAst* lmk_parser_includeFromStd(LmkParser* this, LmkString* str);

/**
 * @since 0.0.1
 * @brief This is used to parse the declaration of a field in a class.
 */
LmkAst* lmk_parser_parseFieldDeclaration(LmkParser* this, LmkAst* context);

/**
 * @since 0.0.1
 * @brief This checks if a given variable has been declared in a given scope.
 */
boolean lmk_isDeclaredInScope(LmkAst* context, LmkString* id);

/**
 * @since 0.0.1
 * @brief This terminates with the error message that the symbol has already been declared in this scope.
 */
void lmk_terminateAlreadyDeclaredInScope(LmkParser* this, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief This is used to retrieve a template parameter from a given scope. We use this to recursively check if a
 * template has been used
 */
LmkAst* lmk_getTemplateFromScope(LmkAst* context, LmkString* id);

/**
 * @since 0.0.1
 * @brief This is used to parse the substitution of a single element in a template.
 */
LmkAst* lmk_parser_parseTemplateSubstitution(LmkAst* context, LmkString* name, LmkAst* substitution);

/**
 * @since 0.0.1
 * @brief This is used to parse the declaration of a generic template when known values have been substituted
 * in place of the unknown values.
 */
LmkAst* lmk_parser_parseTemplateUtilization(LmkParser* this, LmkAst* context);

/**
 * @brief This is used to substitute values inside a template using the information we already have about it... kind of.
 * It modified the templates we identify in @p originalSymbol to their matching replacements (by indices) in @p template.
 */
LmkAst* lmk_parser_substituteForTemplate(LmkParser* this, LmkAst* context, LmkAst* originalSymbol, LmkAst* template);

/**
 * @since 0.0.1
 * @brief This is used to retrieve the closest absolute parent of an AST — be it an attribute, base, class, enum,
 * or a namespace.
 */
LmkAst* lmk_parser_getParentOrNamespace(LmkParser* this, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief Look for the parent namespace of a given enum.
 */
LmkAst* lmk_getParentNamespace(LmkParser* this, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief Look for the parent attribute, base, class or enum of a given abstract syntax tree.
 */
LmkAst* lmk_getParentClass(LmkParser* this, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief This is a helper function used to parse the declaration of an enum.
 */
LmkAst* lmk_parser_parseEnumDeclaration(LmkParser* this, LmkAst* context);

/**
 * @since 0.0.1
 * @brief This is a helper function used to parse the declaration of an attribute.
 */
LmkAst* lmk_parser_parseAttributeDeclaration(LmkParser* this, LmkAst* context);
#endif