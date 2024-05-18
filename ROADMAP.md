# Lexer
~~Can Lex all tokens~~

# Parser
1. Parse numbers
2. Parse string literals
3. Parse null literals
4. Parse boolean literals
5. Parse identifiers
6. Parse object literals
7. Parse array literals
8. Parse function declarations
9. Parse function calls
10. Parse function bodies correctly
11. Parse class declarations.
12. Parse attribute declarations.
13. Parse base declarations correctly.
14. ~~Parse include statements correctly.~~
15. Parse function as value declarations correctly
16. Parse class properties references (.)
17. Parse static (class, namespaces, enum, or base) properties references (::)
18. Parse selective conditional statements (if-else, when)
19. Parse iterative conditional statements (forever, while)
20. Parse references to objects by context
	- Parse References to objects local to a function.
	- Parse References to objects in another class.
		- I would need to be able to walk into the implementation list of a class for this to work.
	- Parse references to objects in another namespace.
21. Parse attribute references correctly.
22. Parse enum references correctly.
23. Parse all directives
	- The `return` directive
	- The `break` directive
	- The `continue` directive
24. Parse an entire application correctly.
25. Parse an entire library correctly.
26. Parse `comptime` statements correctly. _(low priority)_


# Emitter
1. Emit valid C target code for an app.
2. Emit valid C target code for a library.

# Runtime
1. Add the necessary intrinsic support for arrays and pointers.
2. Add the necessary intrinsic support for strings, and other primitive types.
3. Add I/O support for implementing the native functions in the runtime
	- Support for Console I/O
	- Support for File I/O
	- Support for Network I/O
4. Add all the bells and whistles of Landmark concurrency (which is an unequivocal pain, might I add).


# Linter
1. Parse Markdown style documentation comments
2. Generate ASTs for Landmark Doc comments.
3. Generate Markdown files using the ASTs.
4. Interpret the flow of ASTs in the language server to have better understanding of the language's nuances.

# Standard Library.
1. Create a stable codebase for the type `class`es that represent primitive types in Landmark.
2. Implement all useful data structures in Landmark.
	- Sets
	- Lists
	- Queues
	- Stacks
	- Dequeues
	- HashSets
	- HashTrees
	- HashTables
	- BucketLists (Basically, lists where each entry is a linked list)
	- BinaryTrees
	- Graphs
3. Add support for regular expressions (basically just direct connection to the native runtime)
4. Implement the File, Network, and Console I/O interfaces in Landmark.
5. Add cryptography code to the standard library.
	- Checksums first
	- Encryptions second
	- Hashes third
	- Modern hashes (things like bcrypt)
6. Add useful utility software
	- JSON Parser
	- XML Parser
	- BSON Parser
	- A Tokenizer
	- An Regular Expression Parser
	- HTML Parser
7. Add mathematics based libraries:
	- Add trigonometric, logarithmic, exponential, and other mathematical functions
	- Add an abstraction for complex numbers
	- Add some kind of mathematics expression compiler. And, after the compiler is gotten up to some usable level:
		- Add support for solving problems with the template mathematical expressions.
		- Add support for deriving the subject of a problem by figuring out what was substituted for and what was not and then solving for it accordingly.
		- Add support for deriving the differential of the compiled expression.
		- Add support for deriving the integral of the compiled expression.
8. Add an ORM for easier interoperability with relational databases like MySQL, and PostgreSQL. _(probably)_
9. Add the handlebars template engine the standard library.
10. Create a UUID function and add it to the standard library.
11. Implement the:
	- `Box` native type so that boxed types which just add their own behavior on top of the already existing behavior of the class can be made.
	- `Ref<type T>` native type to add a more native feel to programming. Note that this is a box type and interacting with it would feel identical to interacting with the value inside of it.
	- `Mutex<type T>` native type so that parallelization at runtime becomes possible. This would also imply that we would need to create a Thread structure of some sort. For
	that, we'd probably create the `Runnable<type T>` type. Which is basically a thread that as an entry point, consumes one argument that MUST be a `Mutex<type T>`. From the get-go, we coerce thread-safety.
	- memory related functions like copying, moving, and stuff like that.
12. Add the `EventNotifier<type T>`, and `EventListener` classes where the `EventNotifier<type T>` class would work such that it is basically a wrapper type that would notify its listeners when the value assigned to it changes. This is a handy replacement for the `Runnable<type T>` for doing things concurrently. Hopefully, I am smart enough to build primitives that make this not a pain to work with.
13. A foreign function interface for interoperability with (other) compiled languages that are not C.
14. Some interfaces that make working with asynchronous models much easier. Kind of like Runnable Pools, Runnable Groups, Runnable Queues, and so on. Proably also concurrent data structures that guarantee thread-safe operations. Or, better even, just make all our data structures thread safe.

# Frameworks and Libraries
1. For web development
	- Build the Landmark variant of [DeepEnd™](https://github.com/into-the-deep/the-deep-end.git). That was the goal anyway and I just used the Dart version as an MVP or a proof of concept.
	- Build an email client that works like PHPMailer or Nodemailer. I'd probably call it... ***Landmark Mailer***? We do not really need any fancy names for that one.
	- Build the Landmark variant of ***DeepEnd Onyx™***. The painfully written front-end development framework that ships next to no JavaScript to the client. Interesting, right?
	- After all of that, now, for the big joke, why don't we make a CMS in Landmark? 🫠 Although, if nobody sees a reason to, I wouldn't. This time though, the themes are written with ***Onyx ⓒ*** and the plugins are written in well... Landmark.
2. For ML development
	- Build boilerplate code for modern transformers, and stuff like that and then make it a community project. I ain't writing none of that stuff. I don't understand it.
3. For app development
	- Punish myself by extending ***DeepEnd Onyx™*** such that it would be able to create cross-platform native apps too by compiling the Views and Controllers to native code.🫠
