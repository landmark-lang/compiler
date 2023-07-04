# Lexer
~~Can Lex all tokens~~

# Parser
1. ~~Parse Numbers~~
2. ~~Parse Identifiers~~
3. ~~Parse String Literals~~
4. Parse Character Literals
5. ~~Parse Null Literal~~
6. Parse Array Literals
7. ~~Parse Boolean Literals~~
8. ~~Parse Function Declarations~~
9. ~~Parse Function Calls~~
10. Parse Function Bodies Correctly
11. Parse Class Declarations
12. Parse Wrapper Declarations.
13. Parse Import statements correctly
14. ~~Parse Include statements correctly~~
15. Parse Class Bodies Correctly
16. ~~Parse Class Properties References (.)~~
17. ~~Parse Class Attributes~~
18. Parse Selective Conditional Statements
19. Parse Iterative Conditional Statements
20. Parse References to Objects by Context
	- Parse References to objects local to a function. 
	- Parse References to objects in another class.
		- I would need to be able to walk into the inheritance tree of a class for this to work.
	- Parse References to objects in another namespace.
	- Parse References to symbol table correctly.
	- Parse references to a jump label correctly.
21. Parse Error Handling Try-Catch exceptions.
22. Generate an accurate jump table.
	- Use the XOR operation to generate unique offsets for the Test-When Expression to ensure a valid jump table is generated.
23. Parse an entire application correctly.
24. Parse an entire library correctly.


# Emitter
1. Render a Perfect Symbol Table.
2. Render a Perfect Jump Table.
3. Render a Class Perfectly.
4. Render a Function Perfectly.
5. Render a Namespace Perfectly
6. Add Support for Rendering a Compile in Debug Mode
7. Render a Whole Application Correctly.
8. Build a whole project correctly.
	- Build a whole app correctly.
	- Build a whole library correctly.
9. Print the correct error every time.

# Interpreter
1. Parse a Namespace Correctly.
2. Add support for Landmark based dynamic Libraries.
3. Add I/O support for implementing the native functions in the VM.
	- Support for Console I/O
	- Support for File I/O
	- Support for Network I/O
4. Add Multi-Thread support for better parallelism and concurrency.
5. Add 


# Linter
1. Parse LandmarkDoc comments
2. Generate ASTs for Landmark Doc comments.
3. Generate Markdown files using the ASTs.

# Standard Library.
1. Create a stable codebase for the `wrapper` type `class`es that represent primitive types in Landmark.
2. Implement all useful data structures in Landmark.
	- Sets
	- Lists
	- Queues
	- Stacks
	- Dequeues
	- Sets
	- HashMaps
	- HashTables
	- BucketLists
	- Trees
	- Graphs
3. Add Support for Regular Expressions
4. Implement the File I/O interface in Landmark.
5. Implement the Network I/O interface in Landmark.
6. Add useful utility software
	- JSON Parser
	- XML Parser
	- HTML Parser
	- A Tokenizer
	- A Parser
7. Add mathematics based libraries:
	- Add Trigonometric Functions
	- Add logarithmic Functions
	- Add Differential Functions
	- Add Integral Functions
	- Add some kind of Mathematics expression parser.
8. Add scientific functions and data structures:
	- Tailored to machine Learning
	- Tailored to simulation and rendering.


# Test of Time
Use Landmark to build a Server like Django or Node.js
