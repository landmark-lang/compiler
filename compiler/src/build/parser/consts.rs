pub enum AstType {
	/// Any unused abstract syntax tree that neither represents a value nor operation.
	Unused = 0,

	/// Any abstract syntax tree that represents an expressive statement. For instance, it could be:
	/// `a + b`, `!a`, `a == b`, `a | b`, `a.value ** 2`, and so on. Basically it is any boolean, arithmetic, or
	/// algebraic expression.
	Expression = 1,

	/// This is any given syntax tree that represents a collection of 2 or more expressions. It can be considered
	/// that this translates to 1 line of code. 
	Statement = 2,

	/// This is a syntax tree that is a group or collection of related statements. It is usually delimited by 
	/// open braces and closing braces that are outside the context of any operation.
	Block = 3,

	/// This is a function's declaration. It is usually in the format `function (param0: typename) {/* Body */}`.
	/// Where body is a block of code. For the abstract syntax tree,the declaration and modifiers are on the left
	/// hand side and the funcion body is on the right hand side.
	FunctionDeclaration = 4,

	/// This is a function's call and it is what happens so that one function can run the executable body of code.
	FunctionCall  = 5,

	/// This is the type of abstract syntax tree that represents a `class`, `base`, `dynamic` class, and `dynamic`
	/// objects.  
	ClassDefinition = 6,

	/// This is the topmost AST that contains all children ASTs for a single namespace. 
	Namespace = 7
}

pub enum LmkAstOperands {
	/// This is used to mark abstract syntax trees that should really not perform any operations in their scope or
	/// cannot perform any 
	None,
}

pub enum LmkAstScope {
	Private = 1 << 1,
	Internal = 1 << 2,
	Declared = 1 << 3,

	Exclusive = 1 << 10,
	Classified = 1 << 11,
	Public = 1 << 12
}

pub enum LmkAstFlags {
	Constant = 1 << 30,
	Final = 1 << 28,
	Dynamci = 1 << 26,
}

pub struct LmkAst {
	ast_type: AstType,
}