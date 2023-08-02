#[derive(Debug)]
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
	/// open braces and closing braces that are outside the context of any operation. When this is the type of an
	/// AST and that AST is not a function, the directive is usually used to infer more detail about the block. Meaning
	/// for a for loop, this is the type of the block and the directive field would be set to for.
	Block = 3,

	/// This is a function's declaration. It is usually in the format `function (param0: typename) {/* Body */}`.
	/// Where body is a block of code. For the abstract syntax tree,the declaration and modifiers are the abstract
	/// syntax tree itself, the parameters are the left hand side, and the funcion body is the right hand side.
	/// 
	/// For the parameters... the right hand side is the typename and the value of each parameter would either be
	/// a Reference or VariableDeclaration
	FunctionDeclaration = 4,

	/// This is a function's call and it is what happens so that one function can run the executable body of code.
	FunctionCall  = 5,

	/// This is the type of abstract syntax tree that represents a `class` declaration and body.
	ClassDefinition = 6,

	/// This is the type of abstract syntax tree that represents an attribute's definition and declaration. 
	AttributeDefinition = 7,

	/// This is the type of abstract syntax tree that represents a `base`'s declaration and definition.
	BaseDefinition = 8,

	/// This is the topmost AST that contains all children ASTs for a single namespace. 
	Namespace = 9,

	/// This starts with the `$` operator and it is usually used to start a label. A label is used to either identify a loop
	/// or to mark a certain region in a function. For the latter use case, you would want to pair it up with the `jump`
	/// keyword which should technically be paired with a 
	Label = 10,

	/// This is a reference to some value that is unarily combined with this. It starts with the `@` operation which is a funny
	/// way of saying... `at there`.
	Reference = 11,

	/// This is an AST that annotes another one. It usually starts with a `#` and the name that follows MUST be a valid `attr`.
	/// Think of this kind of like how you handle the annotations you make on Landmark objects in Landmark.
	Annotation = 12,

	/// This is an AST that is a boolean literal.
	Boolean = 13,

	/// This is an AST that is an integer literal. In Landmark, there are only two types of integers: the `int` 64-bit and the `very_long`
	/// 128-bit integer.
	Integer = 14,

	/// This is a floating point literal.
	Float = 15,

	/// This is a string literal.
	String = 16,

	/// This is the null value. It is typically a value that can only be assigned to non-null types.
	Null = 17,



	/* Now this is time for the expressions */


	/// This is an identifier for some object. Kind of.
	Identifier = 18,

	/// This is either the implementation of a base for a class. You see, this is fair enough. It usually starts with the
	/// `use` keyword and is in the general pattern `use BaseClass for SomeClass`
	Implementation = 19,

	/// This is an AST that declares a variable. It is usually in the form `let (mut) (final) identifier (= SomeValue);`.
	/// For a variable declaration, the RHS is usually equals to the value it was assigned if it was initialized. If
	/// it however was not, the RHS would be none.
	/// 
	/// It is also worth noting that in a variable declaration, the value would be the AST that represents its data
	/// type. Just so you know.
	VariableDeclaration = 20,

	/// This AST represents a script body and it is usually in the format `script("<html>|<xml>|JSON|SQL|Something else.")` and it is worth noting that
	/// scripts are probably the wierdes value types we have in Landmark for a good reason though. You see, a script in rust is a certain kind of string
	/// that would be pushed forward by the server when it is running a given section of code. Kind of like an... automatic response.
	/// It is worth noting however that these things do not really 
	SymbolList = 21,

	/// This is an include statement that is used to import a namespace and use it to work in Landmark.
	Include = 22,

	/// This is an include statement that imports only specified stuff and their dependencies to the namespace that requires them.
	From = 23,

	/// This is a runnable's declaration.
	RunnableDeclaration = 24,

	/// This is a runnable's call.
	RunnableCall = 25,

	/// This is the definition of a given template which should look something like `<!(T is Something)>` or `<T>`  or `<T is Something | SomethingElse>` 
	TemplateDefinition = 26,

	/// This is basically the usage of an already defined template. It usually looks something like `<int>` or `<SomeClass>`
	TemplateUtilization = 27,

	/// Basically, anything in a class body that starts with the keyword `default`.
	Constructor = 29,

	/// This is an array literal which looks like...
	/// ```lmk
	/// let arr: array<int> = [1, 2, 3];
	/// ```
	ArrayLiteral = 30,

	/// This is the access of a given offset inside an array this looks like
	/// ```
	/// arr[0]; // Should show 0
	/// ```
	ArrayAccess = 31,

	/// This is the literal of a map or a map body. This can typically be represented like a JSON obect.
	/// ```
	/// let map = {
	/// 	"key": 1 // Value.
	/// };
	/// ``` 
	MapLiteral = 32,

	/// This is the access of a given object that resides inside of a field and it usually looks like 
	/// ```
	/// map["key"]; // Should show 1
	/// ```
	MapAccess = 33,

	/// This is an operation that involves the implementation of a base for a class or another base. It starts with
	/// `use` and generally looks like `use (something) for (something else)`.
	BaseImplementation = 34,

	/// This is the declaration of a tuple in Landmark.
	TupleLiteral = 35,

	/// This is the access of a tuple offset in Landmark.
	TupleAccess = 36,

	/// Is this the identifier for a type?
	TypeIdentifier = 37,

	/// This is an if block.
	If = 38,

	/// This is an else block.
	Else = 39,
}

pub enum LmkAstOperands {
	/// This is used to mark abstract syntax trees that should really not perform any operations in their scope or
	/// cannot perform any 
	None = 0,

	/// This operation contains an inline assignment. If the operand is JUST this, then it is treated like it is 
	/// `=` operator.
	InlineAssign =  1 << 28,


	/* First, the region of methematical operations. */


	/// This is an addition operation...
	Addition = 1,

	/// This is a subtraction operation.
	Substract = 2,

	/// This is a division operation.
	Divide = 3,

	/// This is a divider and floor operation.
	DivideFloor = 4,

	/// This is a multiplication operation
	Multiply = 5,

	/// This is a modulus operation
	Modulo = 6,

	/// This is a raise to power operation
	RaiseToPower = 7,


	/* This is the region for comparation operations */


	/// Is the left hand side greater than the right hand side?
	Lesser = 10,

	/// Is the left hand side less than or equal to the right hand side?
	LesserOrEqual = 11,

	/// Is the left hand side greater than the right hand side?
	Greater = 12,

	/// Is the left hand side greater than or equal to the right hand side?
	GreaterOrEqual = 13,

	/// Do the two conditions at the left hand and right hand side need to be true?
	ConditionalAnd = 14,

	/// Does either of the two conditions on the left or right hand side need to be true?
	ConditionalOr = 15,

	/// Is the left hand side equivalent to the right hand side?
	Equals = 16,

	/// Is the left hand not equal to the right hand side?
	NotEquals = 17,


	/* Now it is time for bitwise expressions... */

	/// The unary not operation
	Not = 18,

	/// The bitwise and operation
	And = 19,

	/// The bitwise exclusive or operation.
	Xor = 20,

	/// The bitwise OR operation.
	Or = 21,

	/// The bitwise left shift operation
	LeftShift = 22,

	/// The bitwise right shift operation
	RightShift = 23,

	/// The bitwise right shift to zero operation
	RightShiftZero = 24,


	/* Now... for derived operations.... */

	/// This is the `=>` operation used for... a lot of things I guess in the language.
	FatArrow = 25,

	/// This is the `::` operator and it usually means we want to fetch something from static context.
	StaticReference = 26,

	/// This is the `.` operator and it usually means we want to retrieve an object field or method.
	ObjectReference = 27,

	/// This is the true part of ternary operation and is denoted by the `?` operation.
	TernaryTrue = 28,

	/// This is the false part of the ternary operation and is denoted by the ':' operator.
	TernaryFalse = 29,

	/// This is the operator used to check if a given field or function is defined in a given object. You see, this is
	/// equivalent to the JS `!` expression and is denoted be a prefixed '?'
	UnaryIsNull = 30, 

	/// This is the operator that is used to check if a given field or function is not null or it is defined in a given
	/// object and this is denoted with an expression prefixed with a `??`.
	UnaryNotNull = 31, 

	/// This is the operator that is used to execute a statement or expression if a nullable object dependency are not null. It is 
	/// denoted by the `?` operator after the nullable object.
	IfNonNull = 32, 

	/// This is the operator that is used to execute a statement when and object is not null. It is denoted by an `!` after the
	/// nullable object. Unlike the If-Non-Null operator, this WILL throw an error if the value is null.
	RequireNonNull = 33,

	/// This is the operator that is used as a shorthand for when a value is required when null. If the left hand side is null,
	/// it would return the right hand side.
	TernaryWhenNull = 34,

	/// This is the operator used to cast an object from one type to another. It is denoted with the `as` operator.
	Typecast = 35,

	/// This is used to check if the value on the left hand side is and instance of the type on the right hand side.
	InstanceOf = 36,

	/// This is used to check if the value on the left hand side has a type that implements the type on the right hand side.
	Uses = 37,
}

pub enum LmkAstScope {
	/// This is local to a function or a block.
	Local = 1,
	
	/// This is something that can only be used in the namespace itself. You are not allowed to touch it. 
	Internal = 1 << 2,

	/// This is something that is exported to the outside of the namespace. Even without manual importation.
	Declared = 1 << 3,

	/// This is something that can only be used and accessed inside of the `base`, `class`, or `attr` that declares
	/// it. 
	Exclusive = 1 << 10,

	/// This is something that can only be used and accessed inside of the `base`, `class`, or `attr` that declares
	/// it and any other classes, bases, or attributes that inherit from it. 
	Classified = 1 << 11,

	/// This is something that can be used and accessed by everyone. 
	Public = 1 << 12,
}

pub enum LmkAstFlags {
	/// This function or object can only be executed by the system. Nobody else.
	Su = 1 << 29,

	/// This is a mutable kini in some ways.
	Mutable = 1 << 28,

	/// The pointer this AST represents cannot be assigned to any other variable.
	Final = 1 << 27,

	/// This is an abstract implementation. Meaning, the functions bound to it can be dynamically
	/// bound.
	Dynamic = 1 << 26,

	/// This has been locked at this point in time.
	Locked = 1 << 25,

	/// This means that this implementation, class, base, function, etc is native to the virtual machine.
	Native = 1 << 24,

	/// This means that this is something declared in some library that is written in another — which is 
	/// more than likely — a native language. 
	External = 1 << 23,
}

/**
 This is the enum that contains all possible values for directives in Landmark ASTs. it is worth noting that
 if this is a conditional directive — like a for, while, or forever loop — the value of the AST is the condition
 of the directive.
 */
pub enum LmkAstDirectives {
	/// No directives have been used.
	None = 0,

	/// This is a statement that needs us to jump to some label and it is worth noting that this skips the execution of anything in-between them.
	Jump = 1,

	/// This is a for loop directive. Which means that this is a loop body that should
	/// execute while some certain iterator is still in range.
	For = 2,

	/// This is a loop that, you guessed it, runs forever until it is explicitly escaped.
	Forever = 3,

	/// This is used to break out of a loop. It MIGHT also have a label so we know what loop you're trying to break.
	Break = 4,

	/// This is used to continue a loop. It just returns control straight to the top of a loop and it is worth noting that this skips the execution of anything after it.
	Continue = 5,

	/// A `while` loop
	While = 6,

	/// A `return` statement. The `value` of a return AST is the __value__ it is supposed to return. 
	Return = 7,

	/// An `if` statement. The way the if statement abstraction works is that for every if branch, the right hand side is the
	/// `else` expression.
	If = 8,

	/// An `else` statement. The way the else statement works is that it must be the right hand side of an if expression otherwise, it
	/// shall not be parsed. We panic and scream for error.
	Else = 9,

	/// A `test` dircetive. This is quite the peculiar one because it actually works such that the value of the AST is the expression
	/// to validate and the children are each when directive. However, there's a strange behaviour one would notice about this thing 
	/// that has its origins in the way the when keyword works. You see, a test-when control structure looks like
	/// 
	/// ```lmk
	/// include std::math::Random;
	///
	/// let m = Random::int(0, 20);
	/// 
	/// test m {
	///     when == 20 { // You can call a class operator.
	///			println("So... a perfect score... eh? How foolishly lucky....");
	///     }
	///
	///     when > 10 { // You can call a class operator.
	///         println("Yeah, it's greater than 10");
	///     }
	///
	/// 	when > 5 { // You can call a class operator.
	///			println("So it is greater than 5?");
	///     }
	/// 
	/// 	when isNegative { // You can call a class method here.
	///			println("Absolutely impossible. The language has broken.");
	/// 	}    
	///
	///     when 0 {
	///     	println("What are the odds?");
	///     }
	///	
	/// 	println("So it is not 20, not greater than 10, and not greater than 5 but greater than 0? Meaning it's like... somewhere in between 1 and 4, right?");
	/// }
	/// ```
	/// 
	/// You might have notices that the other branches live inside of when blocks but there is an outlier. That outlier is treated like the default branch in a 
	/// switch-case control structure and the `_ =>` catch all clause in a Rust pattern matching control structure. You see, the reason is obviouslt because it just 
	/// falls through to that statement.
	Test = 10,

	/// Now apart from the more common use case of a `when` control structure inside of a `test` block, there is a certainly peculiar use case that I find very strange.
	/// You see, a when statement can abort the execution of a function at any point in time if a condition is met WITHOUT returning any value. Even if the the function
	/// does not return a `null`. Interesting, right? If you mix that up with `jump` statements, and some `result_i<T is Type>` type, you have some hacky means of error
	/// handling that would catch all errors in any iteration in a loop — that I would never recommend. There are a lot of better ways to handle errors that can be infered
	/// from the way Landmark does stuff. The best way to take advantage of this behaviour is to create a closure inside of a function and then put the `when` structure
	/// inside the closure. This closure should assert if the result is an error and then do something when it is. 
	When = 11,

	/// This is an `await` statement. This can ONLY be called from another `runnable` (an asynchronous function) and is typically used only when you wish to wait for the
	/// result of a runnable call to be completed before you move forward. This typically means you just wait until the result is returned before you actually do something.
	Await = 12,

	/// This is a `block` statement. You see, this is what functions call when they want to wait for a runnable to complete before they progress in execution. It is kind of
	/// their own version of an `await` statement. I did not use the same name so I can paint a very clear mental image on what is really gonig on. It doesn't run the process
	/// of another thread in the background. Nope. it's far from it. What happens is akin to giving control of the function's context to the runnable that it is blocking for.
	Block = 13,

	/// This is a `defer` statement that was kind of borrowed from Golang. You see, this statement does not execute until the function that declares it has completed. However,
	/// much like one would expect, it actually works both in functions and in routines. That way, the lines between asynchronous and synchrnous programming are blurred even
	/// more heavily in Landmark.
	Defer = 14,

	/// This is a `delete` directive which is used to directly delete an in-place reference of a given variable. It also calls the descrutor implementation if it has any. It
	/// would delete a given reference to a variable if that reference is an alias and if it a direct reference, it deletes it altogether. So... try to avoid calling this one
	/// the direct reference to a variable when you desire it to be a shared resource between different runnables and/or accross packages. 
	Delete = 15,

	/// This is the `update` directive and it is used to change the memory location that a given identifier is associated with. This should NEVER be used on a variable that has
	/// been initialized if the value it was initialized has not been destroyed using some other alias. The correct way to use this is to create an alias to hand out to other
	/// threads or packages that want to use a public variable.
	///
	/// ```lmk
	/// internal final
	/// let _instance = LibraryModule();
	///
	/// internal
	/// let instance = null;
	///
	/// class LibraryModule {	
	/// 	internal default();
	/// 
	/// 	public static self getInstance() {
	/// 		if ??instance {
	/// 			update instance to _instance; // Make instance an alias of _instance.
	///				lock instance; // Lock the alias so that it is final, and only readable.
	/// 		}
	/// 
	/// 		// Yeah, now return the locked reference. Neru hi hi hi.
	///			return instance;
	/// 	}
	/// }
	/// ```
	Update = 16,

	/// This is a `lock` directive. A lock permanently directive associates an identifier to its memory location, fixes the value of the memory location,
	/// and makes it such that a variable cannot be cleaned up even when it goes out of scope. It is essentially `locked` in the state it was in.
	Lock = 17,

	/// This is an `unlock` directive. It is used to open up the state of a variable which was previously locked using the `lock` keyword. This wouldn't make
	/// make a variable that was not declared as `mut`able _mutable_. That would be a sham and security risk. It only works on something that was explicitly locked
	/// with the `lock` keyword. 
	Unlock = 18,
}

pub struct LmkAst {
	/// The type of this symbol from a generalized perspective.
	pub symbol_type: u32,

	/// The exact line number that this abstract syntax tree comes from.
	pub line: usize,

	/// The exact column in said line that this abstract syntax tree comes from.
	pub column: usize,

	/// The name fully qualified type of this symbol. Should look something like `std::types::iterable::iterable_i___string`
	/// I don't know who has the strength to be drawing that mentally but good luck.
	pub data_type: String,

	/// Does this abstract syntax tree represent a mutable symbol/object?
	pub mutable: bool,

	/// The type of this Abstract Syntax Tree
	pub ast_type: u32,

	/// The identifier of this abstract syntax tree.
	pub id: Box<String>,

	/// The flags bound to this abstract syntax tree.
	pub flags: u32,

	/// The namespace, and class level scope of this abstract syntax tree.
	pub scope: u32,

	/// The operation performed by this abstract syntax tree.
	pub op: u32, 

	/// The directive performed with this abstract syntax tree.
	pub directive: u32,

	/// A reference to the AST that made this one. This is usually kept to know where to navigate to if a symbol cannot be found in this
	/// scope. Think of it like a failsafe.
	pub parent:  Option<Box<LmkAst>>,

	/// A the children of this abstract syntax tree and it is worth noting that this is typically only useful when the abstract syntax tree
	/// is a block of code. Otherwise, it is meaningless.
	pub children: Option<Vec<Box<LmkAst>>>,

	/// This is the value of this AST. This is typically only used by unary operations, arithmetic operations, method
	/// declarations, control structures, and so on. For control structures and method declarations, this is always going
	/// to be the `parametric`. Meaning, for function declarations this is where the parameters go and for control structures
	/// this is where the conditions go.
	pub value: Option<Box<LmkAst>>,

	/// This is the left hand side of the abstract syntax tree. For control structures, and method declarations,
	/// the LHS is the block or single statement that makes up the entire body of code.
	pub lhs: Option<Box<LmkAst>>,

	/// This is the right hand side of the abstract syntax tree. For method declarations, this is the class that
	/// represents the return type.
	pub rhs: Option<Box<LmkAst>>,

	/// This is the context this AST belongs to. You see, this must ALWAYS be a function or namespace and it is used to know when loops
	/// are our of line.
	pub context: Option<Box<LmkAst>>,

	/// The symbols that this 
	pub dependencies: Option<Vec<Box<LmkAst>>>,

	/// The raw value of this abstract syntax tree. Useful mostly for strings, and other literals because this is where
	/// we keep their true values. However, for most things else, this is where their true names are stored. True names
	/// in the sense that we mean the names after the variable has been correctly identified in its context.
	/// 
	/// This would usually look something like `landmark-test::main:i` where i was the name of some variable declared
	/// inside the package `landmark-test` and the namespace `main.lmk`
	pub raw: Option<String>
}

impl LmkAst {
	pub fn get_symbol(&self, name: &str) -> Option<Box<LmkAst>> {
		if self.children.is_none() {
			return None;
		}

		let symbols = self.children.clone().unwrap();

		let size = symbols.len();
		let mut i = 0;

		while i < size  {
			let single = symbols[i].clone();
			if *single.id == name {
				return Some(single);
			}
			i += 1;
		}
		
		None
	}

	pub fn to_string(&self) -> String {
		let mut value = format!("<{}::{} type_id='{}'>", self.id, self.ast_type, self.data_type);

		// For functions, methods and closures.
		if self.lhs.is_some() {
			let current = self.lhs.clone().unwrap();
			value.push_str(&format!("\n{}", current.to_string()));
			value.push_str(&format!("\n</{}::{}>", self.id, self.ast_type));
		}

		else if self.children.is_some() {
			let children = self.children.clone().unwrap();
			let size = children.len();
			let mut index = 0;

			while index < size {
				let current = children[index].clone();
				value.push_str(&format!("\n{}", current.to_string()));
				index += 1;
			}

			value.push_str(&format!("\n</{}::{}>", self.id, self.ast_type));
		}
		return value;
	}

	pub fn add_child(&mut self, ast: Box<LmkAst>) {
		if self.children.is_some() {
			self.children.as_mut().unwrap().push(ast);
		}
	}

	pub fn new(ast_type: AstType) -> Self {
		LmkAst {
			symbol_type: LmkSymbolType::None.to_u32(),
			data_type: String::default(),
			id: Box::from(String::default()),
			mutable: false,
			ast_type: ast_type.to_u32(),
			flags: 0,
			scope: 0,
			op: LmkAstOperands::None.to_u32(),
			directive: LmkAstDirectives::None.to_u32(),
			parent: None,
			children: None,
			value: None,
			lhs: None,
			rhs: None,
			context: None,
			raw: None,
			line: 0,
			column: 0,
			dependencies: None,
		}
	}

	pub fn is_unary_operation(&self) -> bool {
		self.op == LmkAstOperands::UnaryIsNull.to_u32() || self.op == LmkAstOperands::UnaryNotNull.to_u32() ||
		self.op == LmkAstOperands::Not.to_u32()
	}

	/// This is a function used to check if a given operator is in fact an arithmetic operator.
	pub fn is_arithmetic_operator(&self) -> bool {
		self.op == LmkAstOperands::Addition.to_u32() || self.op == LmkAstOperands::Substract.to_u32() ||
		self.op == LmkAstOperands::Divide.to_u32() || self.op == LmkAstOperands::DivideFloor.to_u32() ||
		self.op == LmkAstOperands::Multiply.to_u32() || self.op == LmkAstOperands::RaiseToPower.to_u32() ||
		self.op == LmkAstOperands::Modulo.to_u32()
	}

	/// This is a function used to check if this AST denotes a bitwise operator.
	pub fn is_bitwise_operator(&self) -> bool {
		self.op == LmkAstOperands::And.to_u32() || self.op == LmkAstOperands::LeftShift.to_u32() ||
		self.op == LmkAstOperands::Xor.to_u32() || self.op == LmkAstOperands::RightShift.to_u32() ||
		self.op == LmkAstOperands::RightShiftZero.to_u32() || self.op == LmkAstOperands::Or.to_u32() ||
		self.op == LmkAstOperands::Not.to_u32()
	}

	/// This is a function used to check if this AST denotes a logical operation.
	pub fn is_logical_operator(&self) -> bool {
		self.op == LmkAstOperands::ConditionalAnd.to_u32() || self.op == LmkAstOperands::Greater.to_u32() ||
		self.op == LmkAstOperands::GreaterOrEqual.to_u32() || self.op == LmkAstOperands::Lesser.to_u32() || 
		self.op == LmkAstOperands::LesserOrEqual.to_u32() || self.op == LmkAstOperands::NotEquals.to_u32() ||
		self.op == LmkAstOperands::Equals.to_u32() || self.op == LmkAstOperands::ConditionalOr.to_u32() ||
		self.op == LmkAstOperands::InstanceOf.to_u32() || self.op == LmkAstOperands::Uses.to_u32() ||
		self.op == LmkAstOperands::Not.to_u32()
	}

	/// This is a function used to check if this AST denotes an inline assignment.
	pub fn is_inline_assignment(&self) -> bool {
		self.op & LmkAstOperands::InlineAssign.to_u32() != 0
	}

	/// This is a function used to check if this ast denotes any kind of operation.
	pub fn is_operator(&self) -> bool {
		self.op != LmkAstOperands::None.to_u32()
	}

	pub fn is_directive(&self) -> bool {
		self.directive != LmkAstDirectives::None.to_u32()
	}
}

impl PartialEq for LmkAst {
    fn eq(&self, other: &Self) -> bool {
        self.symbol_type == other.symbol_type && self.data_type == other.data_type && self.mutable == other.mutable && self.ast_type == other.ast_type && self.id == other.id && self.flags == other.flags && self.scope == other.scope && self.op == other.op && self.directive == other.directive && self.parent == other.parent && self.children == other.children && self.value == other.value && self.lhs == other.lhs && self.rhs == other.rhs && self.context == other.context && self.dependencies == other.dependencies
    }
}


pub enum LmkSymbolType {
	/// This symbol is a namespace
	Namespace 	= 0,

	/// This symbol is a closure. Basically, a function inside a function.
	Closure 	= 1,

	/// This symbol is a class.
	Class		= 2,

	/// This symbol is a method.
	Method 		= 3,

	/// This is an attribute declaration.
	Attribute	= 4,

	/// This is a base declaration.
	Base		= 5,

	/// A list of symbols separated by a comma
	List 		= 6,

	/// This is a literal
	Literal 	= 7,

	/// This is a variable identifier
	Identifier	= 8,

	/// This is a mathematical expression.
	Expression	= 9,

	/// THis has nothing inside of it.
	None 		= 999, 
}

impl Clone for LmkAst {
    fn clone(&self) -> Self {
        Self {
			symbol_type: self.symbol_type.clone(),
			data_type: self.data_type.clone(),
			mutable: self.mutable.clone(),
			ast_type: self.ast_type.clone(),
			id: self.id.clone(),
			flags: self.flags.clone(),
			scope: self.scope.clone(),
			op: self.op.clone(),
			directive: self.directive.clone(),
			parent: self.parent.clone(),
			children: self.children.clone(),
			value: self.value.clone(),
			lhs: self.lhs.clone(),
			rhs: self.rhs.clone(),
			context: self.context.clone(),
			dependencies: self.dependencies.clone(),
			raw: self.raw.clone(),
			line: self.line.clone(),
			column: self.column.clone()
		}
    }
}

impl LmkAstFlags {
	pub fn to_u32(self) -> u32{
		return self as u32;
	}
}

impl LmkAstScope {
	pub fn to_u32(self) -> u32{
		return self as u32;
	}
}

impl LmkAstOperands {
	pub fn to_u32(self) -> u32{
		return self as u32;
	}
}

impl LmkSymbolType {
	pub fn to_u32(self) -> u32{
		return self as u32;
	}
}

impl LmkAstDirectives {
	pub fn to_u32(self) -> u32{
		return self as u32;
	}
}

impl AstType {
	pub fn to_u32(self) -> u32{
		return self as u32;
	}
}

impl From<u32> for AstType {
    fn from(value: u32) -> Self {
        match value {
            1 => Self::Expression,
            2 => Self::Statement,
            3 => Self::Block,
            4 => Self::FunctionDeclaration,
            5 => Self::FunctionCall,
        	6 => Self::ClassDefinition,
            7 => Self::AttributeDefinition,
            8 => Self::BaseDefinition,
            9 => Self::Namespace,
            10 => Self::Label,
            11 => Self::Reference,
            12 => Self::Annotation,
            13 => Self::Boolean,
            14 => Self::Integer,
            15 => Self::Float,
            16 => Self::String,
            17 => Self::Null,
            18 => Self::Identifier,
            19 => Self::Implementation,
            20 => Self::VariableDeclaration,
            21 => Self::SymbolList,
            22 => Self::Include,
            23 => Self::From,
            24 => Self::RunnableDeclaration,
            25 => Self::RunnableCall,
            26 => Self::TemplateDefinition,
            27 => Self::TemplateUtilization,
            29 => Self::Constructor,
            30 => Self::ArrayLiteral,
            31 => Self::ArrayAccess,
            32 => Self::MapLiteral,
            33 => Self::MapAccess,
            34 => Self::BaseImplementation,
            35 => Self::TupleLiteral,
            36 => Self::TupleAccess,
            37 => Self::TypeIdentifier,
            _ => Self::Unused,
        }
    }
}