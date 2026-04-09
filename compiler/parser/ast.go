package parser

import (
	"fmt"
	"lmc/config"
)

type LmkAstType int
type LmkSymbolType int
type LmkValueType int
type LmkOp int
type LmkDirectiveType int

type ParentAST interface {
	GetChildren() *LmkBlock
}

type GenericsProvider interface {
	GetGenericTemplate() *LmkGenericTemplate
}

const (
	AST_Expression LmkAstType = iota

	// This is a 64-bit integer literal.
	AST_IntLiteral

	// This is a 128-bit integer literal.
	AST_LongLiteral

	// This is a string literal.
	AST_StringLiteral

	// This is a character literal
	AST_CharacterLiteral

	// This is a null literal.
	AST_NullLiteral

	// This is a boolean literal.
	AST_BooleanLiteral

	// This is a floating point literal.
	AST_FloatLiteral

	// This is a list literal.
	AST_ListLiteral

	// This is a tuple literal.
	AST_TupleLiteral

	// This is a context literal. This is a special type of literal that is used to denote the context of a given piece of code. It is typically used in error messages and other things that require the context of a piece of code to be known.
	AST_ContextLiteral

	// This is an object literal. It kinda looks like JSON but... weird.
	AST_ObjectLiteral

	// ?--Parsed
	// This is a type which comes from a generic template.
	AST_GenericType

	// ?--Parsed
	// This is a variable declaration. It can be at any scope so... it is usually a good idea to check
	// what scope it might reside.
	AST_VariableDeclaration

	// ?--Parsed
	// This is the declaration of a `base`. Technically it is the declaration of a `basic` type. Which
	// is in fact a skeletal type that does not feature any fields and only functions.
	AST_BaseDeclaration

	// ?--Parsed
	// This is the declaration of a `base`. Technically it is the declaration of a `basic` type. Which
	// is in fact a skeletal type that does not feature any fields and only functions.
	AST_BaseImplementation

	// ?--Parsed
	// This is the declaration of a `class` which in Landmark is basically a concrete type. Classes can
	// have properties and methods.
	AST_ClassDeclaration

	// ?--Parsed
	// This is the declaration of an `enum` which is basically an... enumeration of a list of objects
	// that do not exactly have any tagged values. What I mean by tagged values is that unlike in probably every
	// other language enum variants in Landmark cannot be assigned a concrete value. They are their own value.
	AST_EnumDeclaration

	// ?-- Parsed
	// This is the declaration of an enum variant. We have them as their own special type because
	// enum variants in Landmark are kind of like Rust's. They are functional and are meant to be
	// a means to replace union types.
	AST_EnumVariant

	// ?--Parsed
	// This is the declaration of a function. It is worth noting that functions in Landmark are kind of
	// scary because their identifiers are not simply their names — no no no — but their entire signature. This
	// implies that if you wish to use a function somewhere and it is declared as follows:
	// ```lmk
	// fn myFun(value: mut string);
	// ```
	// When you decide to use this function somewhere else you are not allowed to ever reference an identifier
	// that looks like myFun because it does not exist. Yeah it does not. The thing you can reference is `myFun(mut string)`.
	// Weird right?
	AST_FunctionDeclaration

	// An abstract syntax tree that represents a function call.
	AST_FunctionCall

	// ?--Parsed
	// An abstract syntax tree that represents a single namespace.
	AST_Namespace

	// An abstract syntax tree that represents the identifier of a variable declared within a scope.
	AST_Identifier

	// ?--Parsed
	// An abstract syntax tree that represents the declaration of an attribute.
	AST_AttributeDeclaration

	// ?--Parsed
	// An AST that denotes the annotation of a simple
	AST_Annotation

	// An AST that denotes an object reference. Basically some identifier and then a dot.
	AST_ObjectReference

	// An AST that denotes a reference to some value at a static access level. Basically some
	// identifier and then a '::'
	AST_StaticReference

	// This is an if block.
	AST_If

	// This is an else block.
	AST_Else

	// Now apart from the more common use case of a `when` control structure inside of a `test` block, there is a certainly peculiar use case that I find very strange.
	// You see, a when statement can abort the execution of a function at any point in time if a condition is met WITHOUT returning any value. Even if the the function
	// does not return a `null`. Interesting, right? If you mix that up with `jump` statements, and some `result_i<T is Type>` type, you have some hacky means of error
	// handling that would catch all errors in any iteration in a loop — that I would never recommend. There are a lot of better ways to handle errors that can be inferred
	// from the way Landmark does stuff. The best way to take advantage of this behavior is to create a closure inside of a function and then put the `when` structure
	// inside the closure. This closure should assert if the result is an error and then do something when it is.
	AST_When

	// A match block is a structure that allows for pattern matching on values. It is similar to a `switch` statement in
	// other languages, but with more powerful pattern matching capabilities.
	AST_MatchBlock

	// A `while` loop. This goes without saying.
	AST_While

	// A `forever` loop. In Landmark, this is a structure that was aptly named as such because unless it is broken out
	// of explicitly, it would go on forever (until the program is terminated).
	AST_Forever

	// A compile time alias is something that has been defined with the `define` directive at the namespace Level. It
	// is usually a shorthand for something else that would be cumbersome to write in its own regard.
	AST_CompileTime

	// An abstract syntax tree representing the argument of a function.
	AST_FunctionArgument

	//  ?--Parsed
	// This is an AST that represents a function as a type.
	AST_FunctionalType

	// ?--Parsed
	// This is an AST that represents a tuple as a type.
	AST_TupleType

	// This is an AST that represents a directive statement.
	AST_Directive

	// This is an AST that represents a type declaration
	AST_TypeAlias

	// This is an AST that represents a 1 level abstraction over a data type
	AST_TypeIdentifier
)

const (
	// ValueType_Functional This is something that names a type that is a function. Well... what I mean is that when you declare a
	// variable or constant that looks something like `let function: fn(string, int);` this guy is the one that goes
	// through the pain of keeping your value as is.
	ValueType_Functional = 20

	// ValueType_Concrete Landmark-y speak for this is an instance of a class so you can suck it.
	ValueType_Concrete = 40

	// ValueType_Tuple This is a tuple as a type. Basically it would look something like `tuple(int, string)`.
	ValueType_Tuple = 60

	// ValueType_Template This denotes a type that is the identifier for some placeholder type that would probably come
	// around later.
	ValueType_Template = 80

	// ValueType_TypeAlias This is a data type that represents a type alias. This means that it is a datatype that is a shorthand for another datatype.
	ValueType_TypeAlias = 100
)

const (
	// This symbol is an expression
	ASTSymbol_Expression = iota

	// This symbol is a literal.
	ASTSymbol_Literal

	// This symbol is an identifier.
	ASTSymbol_Identifier

	// This symbol is a field.
	ASTSymbol_Field

	// This is a function in a class.
	ASTSymbol_ClassFunction

	// This is a function.
	ASTSymbol_Function

	// This is a function parameter or argument.
	ASTSymbol_Parameter

	// This is an AST that represents a type identifier. This is only used during the first
	// pass of parsing. It is kind of our way of knowing that the AST denotes a type so that we can come
	// back later during the "type-assignment and binding" phase of compilation to lookup the correct type and replace
	// the reference with what is proper. Simply put, the name of a data type.
	ASTSymbol_TypeIdentifier
)

const (
	// No directives have been used.
	ASTDirective_None = iota

	// This is used to break out of a loop. It MIGHT also have a label so we know what loop you're trying to break.
	ASTDirective_Break

	// This is used to continue a loop. It just returns control straight to the top of a loop and it is worth noting that this skips the execution of anything after it.
	ASTDirective_Continue

	// A `return` statement. The `value` of a return AST is the __value__ it is supposed to return.
	ASTDirective_Return

	// This is a `defer` statement that was kind of borrowed from Golang. You see, this statement does not execute until the function that declares it has completed.
	// However, much like one would expect, it actually works both in functions and in routines. That way, the lines between asynchronous and synchronous programming
	// are blurred even more heavily in Landmark.
	ASTDirective_Defer
)

const (
	// This variable lives inside of the
	ASTScope_Local = (1 << 1)

	// This is something that is exported to the outside of the namespace. Even without manual importation.
	ASTScope_Declared = (1 << 2)

	// This is something that can only be used in the namespace itself. You are not allowed to touch it.
	ASTScope_Internal = (1 << 3)

	// This is something that can only be used and accessed inside of the `base`, `class`, or `attr` that declares
	// it.
	ASTScope_Exclusive = (1 << 4)

	// This is something that can only be used and accessed inside of the `base`, `class`, or `attr` that declares
	// it and any other classes, bases, or attributes that inherit from it.
	ASTScope_Classified = (1 << 5)

	// This is something that can be used and accessed by everyone.
	ASTScope_Public = (1 << 12)
)

const (
	// This represents an unsafe operation.
	ASTFlag_Unsafe = (1 << 29)

	// This is a mutable AST in some ways.
	ASTFlag_Mutable = (1 << 28)

	// The pointer this AST represents cannot be assigned to any other variable.
	ASTFlag_Final = (1 << 27)

	// This is a symbol in a class that exists in static context. Meaning, it is typically the same for all instances
	// and it is bound to the class.
	ASTFlag_Static = (1 << 26)

	// This has been locked at this point in time.
	ASTFlag_Locked = (1 << 25)

	// This is a way of moving a variable into a given scope. This is kind of like the borrow checker semantics
	// except you specify WHEN you actually want a value to be moved and not when you don't. I feel like this
	// is more convenient.
	ASTFlag_Reference = (1 << 24)

	// This means that this is something declared in some library that is written in another — which is
	// more than likely — a native language.
	ASTFlag_External = (1 << 23)

	// This means that this is something that should not get name spoofed. Essentially, it is something that the name
	// should be emitted as is.
	ASTFlag_Exported = (1 << 22)

	// This means that this AST should be evaluated at compile-time.
	ASTFlag_Comptime = (1 << 21)

	// A native class. This is used to understand how to emit the C code for a given class.
	ASTFlag_Native = (1 << 19)
)

const (
	// This is an addition operation...
	ASTOp_Addition = iota

	// This is a subtraction operation.
	ASTOp_Subtract

	// This is a division operation.
	ASTOp_Divide

	// This is a divider and floor operation.
	ASTOp_DivideFloor

	// This is a multiplication operation
	ASTOp_Multiply

	// This is a modulus operation
	ASTOp_Modulo

	// The unary negation operation
	ASTOp_UnaryNegate

	// Is the left hand side greater than the right hand side?
	ASTOp_Lesser

	// Is the left hand side less than or equal to the right hand side?
	ASTOp_LesserOrEqual

	// Is the left hand side greater than the right hand side?
	ASTOp_Greater

	// Is the left hand side greater than or equal to the right hand side?
	ASTOp_GreaterOrEqual

	// Do the two conditions at the left hand and right hand side need to be true?
	ASTOp_ConditionalAnd

	// Does either of the two conditions on the left or right hand side need to be true?
	ASTOp_ConditionalOr

	// Is the left hand side equivalent to the right hand side?
	ASTOp_Equals

	// Is the left hand not equal to the right hand side?
	ASTOp_NotEquals

	// The unary not operation
	ASTOp_Not

	// The bitwise and operation
	ASTOp_And

	// The bitwise exclusive or operation.
	ASTOp_Xor

	// The bitwise OR operation.
	ASTOp_Or

	// The bitwise left shift operation
	ASTOp_LeftShift

	// The bitwise right shift operation
	ASTOp_RightShift

	// This is the `is` keyword which is used to check if the type of a given variable during runtime is what
	// is expected of an operation.
	ASTOp_InstanceOf

	// This is the `as` keyword which is used to cast an object from a given type to another.
	ASTOp_Typecast

	// This is an operation that represents the '.' subscripting of a tuple item.
	ASTOp_TupleDereference

	// This operation represents an object reference.
	ASTOp_ObjectReference

	// This operation represents a static reference.
	ASTOp_StaticReference

	// This is a subscript operation. This might be something uncomplicated an not complex.
	ASTOp_SubscriptGet

	// This is a subscript set operation... a subscript operation followed by an assignment symbol.
	ASTOp_SubscriptSet

	// This is the sizeof(T) operator used to get the size of a data type.
	ASTOp_SizeOf

	// This is used to get the Type ID of a given type.
	ASTOp_TypeOf

	// This is used to get the typename of a given variable as a string.
	ASTOp_Typename

	// This is the async operator.
	ASTOp_Async

	// This is the async* operator.
	ASTOp_AsyncVoid

	//  An inline assignment. (=)
	ASTOp_InlineAssign = (1 << 28)

	// This is the operator that is used for a constructive assignment. :=
	ASTOp_AssignConstruct = ASTOp_InlineAssign | ASTOp_Equals

	// This is the operator that is used for additive assignment. +=
	ASTOp_AssignAdd = ASTOp_Addition | ASTOp_InlineAssign

	// This is the operator that is used for subtractive assignment. -=
	ASTOp_AssignSubtract = ASTOp_Subtract | ASTOp_InlineAssign

	// This is the operator that is used for a multiplicative assignment. *=
	ASTOp_AssignMultiply = ASTOp_Multiply | ASTOp_InlineAssign

	// This is the operator that is used for a remainder assignment. %=
	ASTOp_AssignRemainder = ASTOp_Modulo | ASTOp_InlineAssign

	// This is the operator that is used for a divisive assignment. /=
	ASTOp_AssignDivide = ASTOp_Divide | ASTOp_InlineAssign
)

// This is a structure representing the identifier of a function that has been declared in code.
type LmkFunctionID struct {
	// The ID of a function without the signature.
	Tag string

	// The signature of a function which is the type information in its parenthesis prefixed by an fn
	// meaning it usually looks something like... fn(mut string, int, byte) and if you think that looks familiar
	// well you are right, it does. It basically looks like the declaration of a function as a value.
	Signature string

	// The full name of this function. A mixture of the tag and signature sort of.
	Uid string

	// The template that might be bound with this function as its it.
	Generics *LmkGenericTemplate

	// The parameters of this function.
	Args []*LmkAst
}

// This is a structure that represents a generic template useful for
type LmkGenericTemplate struct {
	// The list of entries inside this template.
	list []*LmkDataType

	// The number of entries in this template that are not satisfied.
	unsatisfiedEntries uint32

	// The string representation of this template's raw form. Useful when trying to match template data to a template's utilization
	value string

	// The list of ALL ASTS that implement this generic template. This is useful for when we need to check if a given AST
	// satisfies this generic template. Or, when we want to emit code for all of the ASTs that implement this generic template.
	implementations []*LmkAst
}

// This is a structure that represents a type alias. This is basically a way of saying "this type is just a shorthand for this other type".
// It is useful for when you want to have a more convenient way of writing a type that is cumbersome to write in its own regard.
type LmkTypeAlias struct {
	Alias   *LmkDataType
	Mapping *LmkDataType
}

type LmkDataType struct {
	// The AST that actually represents this data type. Useful for retrieving information like its scope, and other things.
	TypeData *LmkAst

	// The fully qualified name for this data type. It should include
	Typename string

	// The ID of this data type. The very simplified name of the data type.
	Id string

	// The address of this data type.
	Line, Column int

	// What category of data type is the type that this represents?
	ValueType LmkValueType

	// The template that this data type holds. Useful for bases, and classes. Contains the parsed template
	// utilization and is how we go about resolving and substituting generics.
	Template *LmkGenericTemplate

	// Is this a reference type? Used internally to optimize some cases and assert the possibilities of certain
	// syntactical maneuvers
	IsReferenceType bool
}

type LmkVariable struct {
	// The data type of this variable.
	DataType *LmkDataType

	// The initial value of this variable.
	InitialValue *LmkAst
}

// A structure that represents the way identifiers are understood by the parser at compile time.
type LmkIdentifier struct {
	// The data type of the AST that this thing has tagged. In situations where this is inside a type identifier, this stores structured
	DataType *LmkDataType

	// The AST that this identifier is tagging.
	Tagged *LmkAst
}

type LmkFunctionalType struct {
	// The signature of this functional type.
	Signature string

	// The parameters of this functional type.
	Params []*LmkAst

	// The flags of this functional type.
	Flags uint32

	// The type that the any value with this type should return as a function.
	ReturnType *LmkDataType
}

// A structure that represents the way generic types are handles and presented at compile time.
type LmkGenericType struct {
	// For the list of possibilities we kept as a value, should we allow, or disallow?
	Disallow bool

	// The list of entires that can be considered filters for this Template. The generic constraints for it
	// technically speaking.
	Constraint *LmkDataType
}

// A structure that represents a match body
type LmkMatchBody struct {
	IsExpression bool
	Conditional  *LmkAst
	Entries      map[*LmkAst]*LmkBlock
}

// A structure that represents how blocks of code are represented and handled at compile time.
type LmkBlock struct {
	// These are the children in this block of code.
	Children []*LmkAst
}

// LmkListLiteral A structure that represents a list literal in Landmark.
type LmkListLiteral struct {
	// The data type of this list literal.
	DataType *LmkDataType

	// The elements in this list literal.
	Elements []*LmkAst

	// The number of elements in this list literal.
	Length uint32

	// The type constraint of this list. Kind of is a generic template because it
	// makes the thing a little more beautiful, and it is technically template utilization.
	Constraint *LmkGenericTemplate
}

// A structure that represents a function in Landmark at compile-time.
type LmkFunction struct {
	// This is the ID of the function when taken away from its signature.
	Identifier *LmkFunctionID

	// This keeps track of the number of variables local to this function.
	Locals uint32

	//  This is the type of value that this function returns as.
	ReturnType *LmkDataType

	//  This is the template on this function.
	GenericTemplate *LmkGenericTemplate

	// This is the block of code that represents the body of this function.
	Children *LmkBlock
}

// A structure that represents a conditional control structure at compile time in Landmark.
type LmkConditional struct {
	// This is the condition for this control structure. It should typically be an AST that denotes a boolean expression.
	Condition *LmkAst

	// The block of code that represents the children of this control structure.
	Children *LmkBlock

	// The next branch of this conditional control structure. If this is an `if` statement,
	Branch *LmkAst

	// The label of this conditional control structure. Would be used to handle continuing or breaking from loops.
	Label string
}

type LmkObjectProperty struct {
	// The name of the property...
	Name string

	// It's value.
	Value *LmkAst
}

// LmkObjectLiteral A structure that represents an object literal in Landmark at compile time.
type LmkObjectLiteral struct {
	// The data type of this object literal.
	DataType *LmkDataType

	// This is a structure representing a keypair for a property and its value in an object literal.
	Properties []LmkObjectProperty
}

// LmkFunctionCall A structure that represents a function invocation in Landmark at compile-time.
type LmkFunctionCall struct {
	// The function that this function calls tagged.
	Tagged *LmkAst

	// The ID of the function that we have parsed for this function call.
	FunctionIdentifier *LmkFunctionID

	// The data type of this function call.
	DataType *LmkDataType
}

// LmkPropertyReference A structure representing the runtime representation of a static or object property reference at compile-time.
type LmkPropertyReference struct {
	// The AST that represents the object that we are referencing a property of. This is going to be nil for static references when we have not started the optimization process for the ASTs
	Object *LmkAst

	// The AST that we found which best describes this child. Typically, this would point to abstract things like
	// namespaces, fields, variables, and so on. This is going to be nil for object references when we have not
	// started the optimization process for the ASTs
	Value *LmkAst

	/// The data type of this property reference. This is useful for optimization and for type checking.
	DataType *LmkDataType
}

// LmkBase A structure that represents a base in Landmark at compile time.
type LmkBase struct {
	// The unique identifier of this base.
	Identifier string

	// The template for this base if it is a generic base.
	GenericTemplate *LmkGenericTemplate

	// The children of this base. Should typically be functions.
	Children *LmkBlock
}

// A structure that represents a class in Landmark at compile time.
type LmkClass struct {
	// The unique identifier of this class in Landmark.
	Identifier string

	// This is where we store the base class that is being implemented inside of a base implementation body so we can reference it
	// when need be. If this is nil, it means that there is no base that is currently being implemented.
	ImplementedBase *LmkAst

	// The template for this base if it is a generic class.
	GenericTemplate *LmkGenericTemplate

	// The children of this class.
	Children *LmkBlock

	// The number of fields inside of this class.
	Fields uint32

	// This is the original class of this class. This is typically there just because of generic substitutions
	Original *LmkAst

	// The bases that were used to compose this class when it was being created.
	Dependencies []*LmkAst
}

// This is a structure that represents an enum in Landmark at compile time.
type LmkEnum struct {
	// The number of variants in this enumeration.
	Variants uint32

	// The generic template for this enum if it is a generic enum.
	GenericTemplate *LmkGenericTemplate

	// These are the variants inside of the enum that were declared in its scope.
	Children *LmkBlock
}

// This is a structure that represents an expression.
type LmkExpression struct {
	// This is the left hand side of an expression. For unary expressions, this is the operand of the expression.
	LeftHandSide *LmkAst

	// This is the right hand side of this expression.
	RightHandSide *LmkAst

	// This is the operator for this expression.
	Operator LmkOp

	// This is the data type of this expression.
	DataType *LmkDataType
}

// This is a structure that represents a directive statement.
type LmkDirective struct {
	// The first argument for this directive
	Arg1 *LmkAst

	// The second argument for this directive.
	Arg2 *LmkAst

	// The directive for this directive.
	Type LmkDirectiveType
}

// This is a structure that represents the implementation of a base inside of class.
type LmkBaseImplementation struct {
	// The class that Base is currently being implemented on. The class to modify with this
	// implementation of a base.
	Class *LmkDataType

	// The base that should be implemented in this class in question.
	Base *LmkDataType

	// The body of code inside of this base implementation.
	Children *LmkBlock

	// Has this base implementation been computed?
	Computed bool
}

// This is a structure that represents a single enum variant inside of a class.
type LmkEnumVariant struct {
	DataType *LmkDataType

	// This is the block of code that represents the body of this function.
	Parameters []*LmkDataType
}

// This is a structure that represents a namespace.
type LmkNamespace struct {
	// These are the children inside this namespace.
	Children *LmkBlock

	// These are the list of imported namespaces inside this namespace.
	Imports []*LmkAst

	// This is the number of globals inside this namespace.
	Globals uint32

	// Has this been preprocessed?
	Preprocessed bool
}

// A structure that represents an abstract syntax tree at compile time.
type LmkAst struct {
	// This is the absolute path to the file that contains this AST.
	Source string

	// This is the line of code this AST was declared in.
	Line uint32

	// This is the column in the line of code that this AST was declared in.
	Column uint32

	// This is the immediate type of this AST.
	Type LmkAstType

	// This is the fully resolved type of this AST. Useful when trying to match properties.
	ResolvedType LmkAstType

	// These are the flags that were bound to this AST. This is particularly useful because it makes a lot of things easier. In a sense.
	Flags uint32

	// This is the scope configuration for this AST. Its access specifiers particularly.
	Scope uint32

	// Has this AST been emitted yet?
	Emitted bool

	// This AST as a context. This is only really important at the point where an AST is optimized.
	AsContext *LmkResolvedContext

	// The fully qualified name for this AST.
	Alias string

	// The identifier of this AST.
	Id string

	// The namespace that this AST was declared inside of.
	Context *LmkAst

	// The AST that is the direct parent of this one. Should typically be a block, kind of.
	Parent *LmkAst

	// The type of symbol that this AST is.
	SymbolType LmkSymbolType

	// This is the value of this AST. It can be anything but internally MUST be a valid AST value structure.
	Value any

	// Has this been resolved?
	Resolved bool

	// The number of references made to this AST. We use this for optimization and to highlight unused variables, classes, and structures.
	References uint32

	// The attributes of this AST. This is typically used to store the attributes of a class, base, or function.
	Attributes []*LmkAst
}

// Helper function used to check if an AST is using a legal identifier
func IsLegalIdentifier(id string) bool {
	switch id {
	case // First the numeric types.
		"byte",
		"int",
		"complex",
		"int16",
		"int32",
		"int64",
		"int128",
		"float32",
		"float64",
		"float128",
		"uint",
		"uint16",
		"uint32",
		"uint64",
		"uint128",

		// Second, the reference types.
		"boolean",
		"any",
		"string",
		"HashTable",
		"KeyPair",
		"tuple",
		"fn",
		"List",

		// Third, the Box types.
		"Ref",
		"Context",

		// Fourth, the Async Tasks abstractions
		"Stream",
		"Promise",
		"Thread",
		"Event",

		// Fifth, the reflection oriented things
		"LmkSymbol",
		"ByteArray",
		"LmkSymbolType",

		// Sixth, the standard behavior implementations
		"From",
		"Into",
		"Assignable",
		"Box",
		"Collection",
		"IndexedCollection",
		"Iterable",
		"Sliceable",
		"Droppable",
		"ReferenceType",
		"NumberType",
		"Negatable",
		"Comparable",
		"Evaluatable",

		// Seventh, the error handling types and control flow types.
		"Error",
		"Result",
		"ErrorKind",
		"Never",
		"Optional",

		// Last, the standard functions.
		"main",
		"onPanic",
		"awaitThread":
		return false
	default:
		return true
	}
}

// Helper function used to check if an AST denotes a number type.
func (ast *LmkAst) IsNumberType() bool {
	switch ast.Id {
	case "byte", "int", "complex", "int16", "int32", "int64", "int128", "float32", "float64", "float128", "uint", "uint16", "uint32", "uint64", "uint128":
		return true
	default:
		return false
	}
}

// Helper function used to set the alias of a given entity using a specific namespace as the context.
func (ast *LmkAst) setAlias(context *LmkAst) {
	// If this is of a class-like type.
	isClassType := context.IsOfType(AST_ClassDeclaration) || context.IsOfType(AST_BaseDeclaration) || context.IsOfType(AST_EnumDeclaration)

	// If this is of a class type and this is not static
	if isClassType && (ast.Flags&ASTFlag_Static) == 0 {
		ast.Alias = context.Alias + "."
	} else if isClassType || context.IsOfType(AST_Namespace) {
		ast.Alias = context.Alias + "::"
	} else {
		ast.Alias = "@"
	}

	// This is fine.
	ast.Alias += ast.Id
}

// GetGlobalVariableUntil Helper function used to retrieve a global variable declaration from a given namespace. And
// optionally, its imports.
func (ast *LmkAst) GetGlobalVariableUntil(name string, checkParents bool) *LmkAst {
	namespace := ast.AsNamespace()
	for _, child := range namespace.Children.Children {
		if child.Id == name && child.IsOfType(AST_VariableDeclaration) {
			return child
		}
	}

	if checkParents && len(namespace.Imports) != 0 {
		for _, imp := range namespace.Imports {
			if found := imp.GetGlobalVariableUntil(name, checkParents); found != nil {
				return found
			}
		}
	}

	return nil
}

func (ast *LmkAst) GetChildren() *LmkBlock {
	if astChildren, hasChildren := ast.Value.(ParentAST); hasChildren {
		children := astChildren.GetChildren()

		if children != nil {
			return children
		}
	}

	return nil
}

func (ast *LmkAst) GetGenericTemplate() *LmkGenericTemplate {
	if generics, hasGenerics := ast.Value.(GenericsProvider); hasGenerics {
		children := generics.GetGenericTemplate()

		if children != nil {
			return children
		}
	}

	return nil
}

func (ast *LmkAst) GetMatchingSymbol(predicate func(*LmkAst) bool) *LmkAst {
	//? If this is not defined
	if ast == nil {
		return nil
	}

	//? First, we check if this AST matches the predicate.
	if predicate(ast) {
		return ast
	}

	//? If this has no parent...
	if ast.Parent == nil {
		return nil
	}

	//? If the parent is a namespace...
	if ast.Parent.IsOfType(AST_Namespace) {
		namespace := ast.Parent.AsNamespace()
		children := namespace.GetChildren()
		for _, child := range children.Children {
			if predicate(child) {
				return child
			}
		}

		if len(namespace.Imports) != 0 {
			for _, imp := range namespace.Imports {
				if found := imp.GetMatchingSymbol(predicate); found != nil {
					return found
				}
			}
		}
	}

	// Okay then
	return ast.Parent.GetMatchingSymbol(predicate)
}

// GetGlobalVariable Helper function used to retrieve a global variable declaration from a given namespace. Does not attempt to check imports.
func (ast *LmkAst) GetGlobalVariable(name string) *LmkAst {
	return ast.GetGlobalVariableUntil(name, false)
}

// GetValueInScope Helper function used to retrieve a value from a given context if we find it in this
// scope. Does not attempt to check parents.
func (ast *LmkAst) GetValueInScope(predicate func(*LmkAst) bool) *LmkAst {
	return ast.GetValueInScopeUntil(predicate, false)
}

// GetValueInScopeUntil Helper function used to retrieve a value from a given context if we find it in this
// scope. Returns the first ast that matches a predicate. It can also check parents if needed
func (ast *LmkAst) GetValueInScopeUntil(predicate func(*LmkAst) bool, checkParents bool) *LmkAst {
	// If this is not defined
	if ast == nil {
		return nil
	}

	// First, we check if this AST matches the predicate.
	if predicate(ast) {
		return ast
	}

	// Then, we check if any of the children of this AST match the predicate.
	if astChildren, hasChildren := ast.Value.(ParentAST); hasChildren {
		children := astChildren.GetChildren()

		if children != nil {
			for _, child := range children.Children {
				if predicate(child) {
					return child
				}
			}
		}
	}

	// Then, we check if any of the parents of this AST match the predicate.
	if ast.Parent != nil && checkParents {
		found := ast.Parent.GetValueInScopeUntil(predicate, checkParents)

		if found != nil && found.Scope&ASTScope_Public == 0 {
			return ast.Parent.Parent.GetValueInScopeUntil(predicate, checkParents)
		}

		return found
	}

	return nil
}

// IsParentType A helper function used to check if an AST is of a parent type. This is useful for when we want to check
// if an AST has children or not.
func (ast *LmkAst) IsParentType() bool {
	_, hasChildren := ast.Value.(ParentAST)
	return hasChildren
}

// IsGenericsProvider
func (ast *LmkAst) IsGenericsProvider() bool {
	_, hasGenerics := ast.Value.(GenericsProvider)
	return hasGenerics
}

// GetParentWithChildren A helper function used to retrieve the parent of an AST if it has children.
func (ast *LmkAst) GetParentWithChildren() *LmkAst {
	if ast.Parent == nil {
		return nil
	}

	if ast.Parent.IsParentType() {
		return ast.Parent
	}

	return ast.Parent.GetParentWithChildren()
}

// IsObjectType A helper function used to check if an AST is of an object type.
func (ast *LmkAst) IsObjectType() bool {
	return ast.Type == AST_ClassDeclaration && !ast.IsNumberType() &&
		(ast.Id == "any" || ast.Id == "Context" || ast.Id == "boolean" || ast.Id == "fn" || ast.Id == "ByteArray")
}

func (ast *LmkAst) IsReferenceType() bool {
	return ast.Type == AST_ClassDeclaration && (ast.Id == "any" || ast.Id == "Ref" || ast.Id == "ByteArray")
}

func (fnId *LmkFunctionID) addArg(ast *LmkAst) {
	fnId.Args = append(fnId.Args, ast)
}

// GetExpectedLocation A helper function used to return the expected location of any data type or class. Usually, this is used for classes that are a part of the Landmark
// runtime or standard library.
func (ast *LmkAst) GetExpectedLocation() string {
	switch ast.Id {
	// First, for the fundamental interfaces.
	case "From", "Into", "Assignable", "Box", "Droppable", "ReferenceType", "NumberType",
		"Negatable", "Comparable", "Evaluatable":
		return "std::lmk::base"

	// Second, the integer types.
	case "int16", "int32", "int64", "int128", "uint16", "uint32", "uint64", "uint128":
		return "std::lmk::integer"

	// Third, the floating point types.
	case "float32", "float64", "float128":
		return "std::lmk::float"

	// Fourth, for complex numbers
	case "complex":
		return "std::lmk::complex"

	// Fifth, if it is for collections and their traits
	case "Collection", "IndexedCollection", "Sliceable", "Sortable", "Reducible":
		return "std::lmk::collection"

	// Sixth, for the core types.
	case "tuple", "boolean", "fn", "Never", "byte", "int", "uint":
		return "std::lmk::core"

	// Seventh, for the core type
	case "any":
		return "std::lmk::any"

	// Eighth, for the string type
	case "string":
		return "std::lmk::string"

	// Ninth, for the collection types.
	case "KeyPair":
		return "std::collection::map"
	case "HashTable":
		return "std::collection::dictionary"
	case "List", "Vector":
		return "std::collection::linear"

	// Tenth, for the memory types.
	case "ByteArray", "Ref":
		return "std::lmk::memory"

	// Eleventh, for the context types.
	case "Context":
		return "std::lmk::context"

	// Twelfth, for the reflection types.
	case
		"LmkSymbol",
		"LmkSymbolType":
		return "std::lmk::reflect"

	// Second, for the iterators and iterables
	case "Iterable", "Iterator":
		return "std::lmk::iterable"

	// Third, if it is for results, errors, or error kinds
	case "Error", "Result", "ErrorKind", "Optional":
		return "std::lmk::result"

	// Fourth, the Async Tasks abstractions
	case "Stream":
		return "std::async::stream"
	case "Promise":
		return "std::async::task"
	case "Thread":
		return "std::async::thread"
	case "Event":
		return "std::async::event"

	// Seventh, if it is for core functions...
	case "onPanic", "awaitThread", "main":
		lmkParser, _ := config.ProgramParser.(*LmkParser)
		return lmkParser.Manifest.Name + "::main"

	// Then we have no expectations.
	default:
		return "?????"
	}
}

// Helper function used to terminate if an identifier has been used in the same scope.
func (ast *LmkAst) TerminateDuplicateUsedInScope(other *LmkAst) {
	//? If these are both function declarations, and have identical signature, that's when we fall through.
	if ast.Type == AST_FunctionDeclaration && !(other.Type == AST_FunctionDeclaration && ast.AsFunction().Identifier.Signature == other.AsFunction().Identifier.Signature) {
		return
	}

	// Show the duplicate usage in scope error.
	config.PrintCompilerError(ast.Source, fmt.Sprintf("Duplicate use of the identifier '%s' in the same scope. If this is a function, this means that you have already created a function in this scope with the exact signature.", ast.Id), int(ast.Line), int(ast.Column))
}

// A helper function used to assert if an AST matches the type required of it.
func (ast *LmkAst) IsOfType(expectedType LmkAstType) bool {
	if ast == nil {
		return false
	}
	return ast.Type == expectedType || ast.ResolvedType == expectedType
}

func (ast *LmkAst) DoesTypeMatch(expectedType LmkAstType) bool {
	return ast.Type == expectedType
}

// A helper function used to check if an AST denotes a type that is in fact a proper function argument.
func (ast *LmkAst) isInvalidFunctionArgument() bool {
	return (ast.ResolvedType != AST_VariableDeclaration && ast.ResolvedType != AST_Identifier && ast.ResolvedType != AST_FunctionCall && ast.ResolvedType != AST_FunctionDeclaration && ast.SymbolType != ASTSymbol_Literal && ast.ResolvedType != AST_Expression) || ast.ResolvedType == AST_NullLiteral
}

// A helper function used to terminate the compiler when what we found is not find the type we expect to.
func (ast *LmkAst) assertType(expectedType LmkAstType) {
	if !ast.IsOfType(expectedType) {
		config.PrintError(fmt.Sprintf("[%s (%d, %d)] Unexpected data type code. Expected '%d' but got '%d'.", ast.Source, ast.Line, ast.Column, expectedType, ast.ResolvedType))
	}
}

// A helper function used to terminate the compiler when what we found does not have the symbol type we expect it to.
func (ast *LmkAst) assertSymbolType(expectedType LmkSymbolType) {
	if ast.SymbolType&expectedType == 0 {
		config.PrintError(fmt.Sprintf("[%s (%d, %d)] Unexpected data symbol type code. Expected '%d' but got '%d'.", ast.Source, ast.Line, ast.Column, expectedType, ast.ResolvedType))
	}
}

// A helper function used to retrieve the value of an AST as a variable. Would throw a compile time error if it does not find a variable as the value of the
// AST.
func (ast *LmkAst) AsVariable() *LmkVariable {
	// First, ensure it is of the right type.
	ast.assertType(AST_VariableDeclaration)

	// What we found by its type.
	found, ok := ast.Value.(*LmkVariable)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as an identifier. Would throw a compile time error if it does not find an identifier as the value of
// the AST. This could also be used to retrieve the raw value of a function argument. VERY useful when storing function arguments for later reuse.
func (ast *LmkAst) AsIdentifier() *LmkIdentifier {
	// First, ensure it is of the right type.
	if !(ast.IsOfType(AST_Identifier) || ast.IsOfType(AST_FunctionArgument)) {
		config.PrintError(fmt.Sprintf("[%s (%d, %d)] Unexpected data type code. Expected '%d' but got '%d'.", ast.Source, ast.Line, ast.Column, AST_Identifier, ast.ResolvedType))
	}

	// What we found by its type.
	found, ok := ast.Value.(*LmkIdentifier)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as an enum variant type.
func (ast *LmkAst) AsEnumVariant() *LmkEnumVariant {
	ast.assertType(AST_EnumVariant)

	found, ok := ast.Value.(*LmkEnumVariant)

	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	return found
}

// A helper function used to retrieve the value of an AST as a functional type. Would throw a compile time error if it does not find a functional type
// as the value of the AST.
func (ast *LmkAst) AsFunctionalType() *LmkFunctionalType {
	// First, ensure it is of the right type.
	ast.assertType(AST_FunctionalType)

	// What we found by its type.
	found, ok := ast.Value.(*LmkFunctionalType)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a type alias. Would throw a compile time error if it does not find a type alias
// as the value of the AST.
func (ast *LmkAst) AsTypeAlias() *LmkTypeAlias {
	// First, ensure it is of the right type.
	ast.assertType(AST_TypeAlias)

	// What we found by its type.
	found, ok := ast.Value.(*LmkTypeAlias)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a generic type. Would throw a compile time error if it does not find a generic type
// as the value of the AST.
func (ast *LmkAst) AsGenericType() *LmkGenericType {
	// First, ensure it is of the right type.
	ast.assertType(AST_GenericType)

	// What we found by its type.
	found, ok := ast.Value.(*LmkGenericType)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

func (ast *LmkAst) GetSourceNamespace() *LmkAst {
	if ast.IsOfType(AST_Namespace) {
		return ast
	}

	return ast.Context
}

// A helper function used to retrieve the value of an AST as a block of code. Would throw a compile time error if it does not find a block of code
// as the value of the AST. This does not need to be a block of code. Most times, it just typically is a list of ASTs.
func (ast *LmkAst) AsBlock() *LmkBlock {
	// First, ensure it is of the right type.
	if !(ast.IsOfType(AST_TupleType) || ast.IsOfType(AST_TupleLiteral)) {
		config.PrintError(fmt.Sprintf("[%s (%d, %d)] Unexpected data type code. Expected '%d' but got '%d'.", ast.Source, ast.Line, ast.Column, AST_TupleType, ast.ResolvedType))
	}

	// What we found by its type.
	found, ok := ast.Value.(*LmkBlock)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a list literal. Would throw a compile time error if it does not find a list literal
func (ast *LmkAst) AsListLiteral() *LmkListLiteral {
	// First, ensure it is of the right type.
	ast.assertType(AST_ListLiteral)

	// What we found by its type.
	found, ok := ast.Value.(*LmkListLiteral)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a function declaration. Would throw a compile time error if it does not find a functional declaration
// as the value of the AST.
func (ast *LmkAst) AsFunction() *LmkFunction {
	// First, ensure it is of the right type.
	ast.assertType(AST_FunctionDeclaration)

	// What we found by its type.
	found, ok := ast.Value.(*LmkFunction)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a conditional control structure. Would throw a compile time error if it does not find a
// conditional control structure as the value of the AST. It is usually something like a
func (ast *LmkAst) AsConditional() *LmkConditional {
	// First, ensure it is of the right type.
	if !(ast.IsOfType(AST_If) || ast.IsOfType(AST_Else) || ast.IsOfType(AST_Forever) || ast.IsOfType(AST_While) || ast.IsOfType(AST_When)) {
		config.PrintError(fmt.Sprintf("[%s (%d, %d)] Unexpected data type code. Expected '%d' but got '%d'.", ast.Source, ast.Line, ast.Column, AST_If, ast.ResolvedType))
	}

	// What we found by its type.
	found, ok := ast.Value.(*LmkConditional)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a function call. Would throw a compile time error if it does not find a function call
// as the value of the AST.
func (ast *LmkAst) AsFunctionCall() *LmkFunctionCall {
	// First, ensure it is of the right type.
	if !(ast.IsOfType(AST_FunctionCall) || ast.IsOfType(AST_Annotation)) {
		config.PrintError(fmt.Sprintf("[%s (%d, %d)] Unexpected data type code. Expected '%d' but got '%d'.", ast.Source, ast.Line, ast.Column, AST_If, ast.ResolvedType))
	}

	// What we found by its type.
	found, ok := ast.Value.(*LmkFunctionCall)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a base declaration. Would throw a compile time error if it does not find a  base declaration
// as the value of the AST.
func (ast *LmkAst) AsBase() *LmkBase {
	// First, ensure it is of the right type.
	ast.assertType(AST_BaseDeclaration)

	// What we found by its type.
	found, ok := ast.Value.(*LmkBase)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a class declaration. Would throw a compile time error if it does not find a class declaration
// as the value of the AST.
func (ast *LmkAst) AsClass() *LmkClass {
	// First, ensure it is of the right type.
	ast.assertType(AST_ClassDeclaration)

	// What we found by its type.
	found, ok := ast.Value.(*LmkClass)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a functional type. Would throw a compile time error if it does not find a functional type
// as the value of the AST.
func (ast *LmkAst) AsEnum() *LmkEnum {
	// First, ensure it is of the right type.
	ast.assertType(AST_EnumDeclaration)

	// What we found by its type.
	found, ok := ast.Value.(*LmkEnum)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as an expression. Would throw a compile time error if it does not find an expression
// as the value of the AST.
func (ast *LmkAst) AsExpression() *LmkExpression {
	// First, ensure it is of the right type.
	ast.assertType(AST_Expression)

	// What we found by its type.
	found, ok := ast.Value.(*LmkExpression)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as an expression. Would throw a compile time error if it does not find an expression
// as the value of the AST.
func (ast *LmkAst) AsBaseImplementation() *LmkBaseImplementation {
	// First, ensure it is of the right type.
	ast.assertType(AST_BaseImplementation)

	// What we found by its type.
	found, ok := ast.Value.(*LmkBaseImplementation)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a static or object property reference. Would throw a compile time error if it does
// not find a property reference as the value of the AST.
func (ast *LmkAst) AsPropertyReference() *LmkPropertyReference {
	// First, ensure it is of the right type.
	if !(ast.IsOfType(AST_ObjectReference) || ast.IsOfType(AST_StaticReference)) {
		config.PrintError(fmt.Sprintf("[%s (%d, %d)] Unexpected data type code. Expected '%d' but got '%d'.", ast.Source, ast.Line, ast.Column, AST_ObjectReference, ast.ResolvedType))
	}

	// What we found by its type.
	found, ok := ast.Value.(*LmkPropertyReference)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a type name. Would throw a compile time error if it does not find a type name as the value of the AST.
func (ast *LmkAst) AsTypeName() *LmkDataType {
	// First, ensure it is of the right type.
	if !(ast.IsOfType(AST_TypeIdentifier) || ast.IsOfType(AST_TypeAlias) && ast.SymbolType&ASTSymbol_TypeIdentifier != 0) {
		config.PrintError(fmt.Sprintf("[%s (%d, %d)] Unexpected data type code. Expected '%d' (type alias) or  '%d' (type identifier) but got '%d'.", ast.Source, ast.Line, ast.Column, AST_TypeAlias, AST_TypeIdentifier, ast.ResolvedType))
	}

	// What we found by its type.
	found, ok := ast.Value.(*LmkDataType)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a functional type. Would throw a compile time error if it does not find a functional type
// as the value of the AST.
func (ast *LmkAst) AsDirective() *LmkDirective {
	// First, ensure it is of the right type.
	ast.assertType(AST_Directive)

	// What we found by its type.
	found, ok := ast.Value.(*LmkDirective)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a functional type. Would throw a compile time error if it does not find a functional type
// as the value of the AST.
func (ast *LmkAst) AsNamespace() *LmkNamespace {
	// First, ensure it is of the right type.
	ast.assertType(AST_Namespace)

	// What we found by its type.
	found, ok := ast.Value.(*LmkNamespace)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a literal type. Note that this would return a string so some extra parsing operations
// might be very well needed.
func (ast *LmkAst) AsLiteral() string {
	// First, ensure it is of the right type.
	if !(ast.IsOfType(AST_BooleanLiteral) || ast.IsOfType(AST_FloatLiteral) || ast.IsOfType(AST_IntLiteral) ||
		ast.IsOfType(AST_LongLiteral) || ast.IsOfType(AST_NullLiteral) || ast.IsOfType(AST_StringLiteral) || ast.IsOfType(AST_CharacterLiteral)) {
		config.PrintError(fmt.Sprintf("[%s (%d, %d)] Unexpected data type code. Expected '%d' but got '%d'.", ast.Source, ast.Line, ast.Column, AST_StringLiteral, ast.ResolvedType))
	}

	// What we found by its type.
	found, ok := ast.Value.(string)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

func (ast *LmkAst) AsMatchBlock() *LmkMatchBody {
	ast.assertType(AST_MatchBlock)

	// What we found by its type.
	found, ok := ast.Value.(*LmkMatchBody)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t when we expected %t", ast.Value))
	}

	//? This is now valid
	return found
}

// A helper function used to retrieve the value of an AST as a functional type. Would throw a compile time error if it does not find a functional type
// as the value of the AST.
func (ast *LmkAst) AsObjectLiteral() *LmkObjectLiteral {
	// First, ensure it is of the right type.
	ast.assertType(AST_ObjectLiteral)

	// What we found by its type.
	found, ok := ast.Value.(*LmkObjectLiteral)

	// Next, we need to check if this was an okay cast.
	if !ok {
		config.PrintError(fmt.Sprintf("Unexpected internal error found %t", ast.Value))
	}

	//? This is now valid
	return found
}

// Helper function used to create a new Landmark block.
func InitBlock() *LmkBlock {
	// Create
	block := new(LmkBlock)

	// Modify
	block.Children = make([]*LmkAst, 0, 1)

	// Return
	return block
}

// AddChild Helper function used to add a child to a block.
func (block *LmkBlock) AddChild(ast *LmkAst) {
	block.Children = append(block.Children, ast)
}

// Helper function used to recursively perform an action on each parent and ancestor of an AST.
// This function would return the AST for which the given predicate returns true. If it does not find any, it would return nil.
func (ast *LmkAst) ForEachParent(predicate func(*LmkAst) bool, action func(*LmkAst)) *LmkAst {
	// If this is nil, we return nil.
	if ast == nil {
		return nil
	}

	//? If this satisfies the predicate, we perform the action and return this.
	if predicate(ast) {
		if action != nil {
			action(ast)
		}
		return ast
	}

	//? Otherwise, we continue traversing up the tree.
	return ast.Parent.ForEachParent(predicate, action)
}

// A helper function used to find the first parent and ancestor of an AST that satisfies a given
// predicate. This is just a wrapper around ForEachParent.
func (ast *LmkAst) FindParent(predicate func(*LmkAst) bool) *LmkAst {
	return ast.ForEachParent(predicate, nil)
}

// A helper function used to find the first parent and ancestor of an AST that is of a given type.
// This is just a wrapper around FindParent.
func (ast *LmkAst) FindParentWithType(astType LmkAstType) *LmkAst {
	return ast.FindParent(func(parent *LmkAst) bool {
		return parent.IsOfType(astType)
	})
}

func (ast *LmkAst) FindByID(id string) *LmkAst {
	if ast.Id == id {
		return ast
	}

	if ast.Parent != nil {
		return ast.Parent.FindByID(id)
	}

	return nil
}

// Helper function used to remove the receiver of a function just to make life easier for us.
func (namespace *LmkNamespace) getImport(name string) *LmkAst {
	for i := 0; i < len(namespace.Imports); i += 1 {
		current := namespace.Imports[i]

		//? If this can work, return it.
		if current != nil && current.Alias == name {
			return current
		}
	}

	return nil
}

// Helper function used to initialize a new AST. This is compact and can be used to initialize an AST of any and every type.
func InitAST(astType LmkAstType, context *LmkAst, parent *LmkAst, line uint32, column uint32) *LmkAst {
	// Allocate.
	ast := new(LmkAst)

	// Modify
	ast.Type = astType
	ast.Emitted = false
	ast.ResolvedType = astType
	ast.Line = line
	ast.Resolved = false
	ast.Column = column

	//? If this is fine...
	if context != nil {
		ast.Source = context.Source
	}

	ast.Parent = parent
	ast.Context = context
	ast.Flags = 0
	ast.Scope = 0
	ast.SymbolType = 0
	ast.AsContext = nil
	ast.Value = nil
	ast.References = 0

	// Now... we do the type sensitive things.
	switch astType {

	// For function call type things...
	case AST_Annotation, AST_FunctionCall:
		{
			value := new(LmkFunctionCall)
			value.DataType = nil
			value.FunctionIdentifier = nil
			value.Tagged = nil

			// Bind this.
			ast.Value = value
		}

		// For enum variants
	case AST_EnumVariant:
		{
			value := new(LmkEnumVariant)
			value.Parameters = []*LmkDataType{}
			ast.Value = value
		}

	// For expressions
	case AST_Expression:
		{
			value := new(LmkExpression)
			value.LeftHandSide = nil
			value.DataType = nil
			value.RightHandSide = nil
			value.Operator = -1

			// Bind this.
			ast.Value = value
		}

	// For property references.
	case AST_StaticReference, AST_ObjectReference:
		{
			value := new(LmkPropertyReference)
			value.Value = nil
			value.DataType = nil
			value.Object = nil

			// Bind this.
			ast.Value = value
		}

	// For simplified literal types
	case AST_BooleanLiteral, AST_FloatLiteral, AST_IntLiteral,
		AST_LongLiteral, AST_NullLiteral, AST_StringLiteral,
		AST_CharacterLiteral, AST_ContextLiteral:
		{
			ast.SymbolType = ASTSymbol_Literal
			ast.Value = ""
		}

	// For type identifiers.
	case AST_TypeIdentifier:
		{
			ast.SymbolType = ASTSymbol_TypeIdentifier
			ast.Value = nil
		}
	case AST_TypeAlias:
		{
			ast.SymbolType = ASTSymbol_TypeIdentifier
			ast.Value = new(LmkTypeAlias)
		}

	// For object literals.
	case AST_ObjectLiteral:
		{
			value := new(LmkObjectLiteral)
			value.DataType = nil
			value.Properties = nil

			// Bind this
			ast.Value = value
			ast.SymbolType = ASTSymbol_Literal
		}

	// For variable declarations.
	case AST_VariableDeclaration:
		{
			value := new(LmkVariable)
			value.DataType = nil
			value.InitialValue = nil

			// Bind this
			ast.Value = value
		}

	// For generic types
	case AST_GenericType:
		{
			value := new(LmkGenericType)
			value.Disallow = false
			value.Constraint = nil

			// Bind this
			ast.Value = value
		}

	// For function declarations...
	case AST_FunctionDeclaration:
		{
			fnId := new(LmkFunctionID)
			fnId.Args = make([]*LmkAst, 0, 4)

			value := new(LmkFunction)
			value.ReturnType = nil
			value.Children = nil
			value.GenericTemplate = nil
			value.Identifier = fnId
			value.Locals = 0

			// Bind this
			ast.Value = value
		}

	// For base declarations
	case AST_BaseDeclaration:
		{
			value := new(LmkBase)
			value.Children = nil
			value.GenericTemplate = nil
			value.Identifier = ""

			// Bind this
			ast.Value = value
		}

	// For base implementation.
	case AST_BaseImplementation:
		{
			value := new(LmkBaseImplementation)
			value.Base = nil
			value.Class = nil
			value.Children = nil
			value.Computed = false

			// Bind this
			ast.Value = value
		}

	// For class declarations
	case AST_ClassDeclaration:
		{
			value := new(LmkClass)
			value.Children = nil
			value.Dependencies = make([]*LmkAst, 0, 1)
			value.Fields = 0
			value.GenericTemplate = nil
			value.Identifier = ""
			value.ImplementedBase = nil
			value.Original = ast

			// Bind this
			ast.Value = value
		}

	// For functional types
	case AST_FunctionalType:
		{
			value := new(LmkFunctionalType)
			value.Flags = 0
			value.Params = make([]*LmkAst, 0, 1)
			value.ReturnType = nil
			value.Signature = "fn"

			// Bind this
			ast.Value = value
		}

	// For match blocks.
	case AST_MatchBlock:
		{
			value := new(LmkMatchBody)
			value.Entries = make(map[*LmkAst]*LmkBlock)
			value.Conditional = nil

			ast.SymbolType = ASTSymbol_Literal
			ast.Value = value
		}

	// For conditional control structures.
	case AST_If, AST_Else, AST_When, AST_While, AST_Forever:
		{
			value := new(LmkConditional)
			value.Branch = nil
			value.Children = nil
			value.Condition = nil
			value.Label = fmt.Sprintf("%p", ast)

			// Bind this
			ast.Value = value
		}

	// For composite declarations
	case AST_TupleLiteral, AST_TupleType:
		{
			ast.Value = InitBlock()
		}

		// For array literals
	case AST_ListLiteral:
		{
			value := new(LmkListLiteral)
			value.Elements = make([]*LmkAst, 0, 1)
			value.Constraint = nil
			value.Length = 1
			value.DataType = nil

			// Bind this
			ast.Value = value
		}

	// For enum declarations
	case AST_EnumDeclaration:
		{
			value := new(LmkEnum)
			value.Children = nil
			value.Variants = 0

			// Bind this
			ast.Value = value
		}

	// For namespace declarations
	case AST_Namespace:
		{
			value := new(LmkNamespace)
			value.Children = InitBlock()
			value.Globals = 0
			value.Imports = make([]*LmkAst, 0, 1)

			// Bind this
			ast.Value = value
		}

	// For directive declarations
	case AST_Directive:
		{
			value := new(LmkDirective)
			value.Arg1 = nil
			value.Arg2 = nil
			value.Type = ASTDirective_None

			// Bind this
			ast.Value = value
		}

	// For identifiers and function arguments
	case AST_Identifier, AST_FunctionArgument:
		{
			value := new(LmkIdentifier)
			value.DataType = nil
			value.Tagged = nil

			// Bind this
			ast.Value = value
		}

	// For other cases
	default:
		config.PrintCompilerError(ast.Source, fmt.Sprintf("Unknown AST type with ID '%d'. Please recall to cross check this with the latest released version of the codebase for this version.", ast.Type), int(line), int(column))
	}

	// Return.
	return ast
}
