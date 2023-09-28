# Lexer
~~Can Lex all tokens~~

# Parser
1. Parse Numbers
2. Parse String Literals
3. Parse Null Literals
4. Parse Boolean Literals
5. Parse Identifiers
6. Parse dictionary and map literals.
7. Parse array Literals
8. Parse Function Declarations
9. Parse Function Calls
10. Parse function bodies correctly
11. Parse class declarations.
12. Parse attribute declarations.
13. Parse base declarations correctly.
14. Parse include statements correctly.
15. Parse function as value declarations correctly
16. Parse class properties references (.)
17. Parse static (class, namespaces, enum, or base) properties references (::) 
18. Parse selective conditional statements (if-else, when)
19. Parse iterative conditional statements (forever, while)
20. Parse references to objects by context
	- Parse References to objects local to a function.
	- Parse References to objects in another class.
		- I would need to be able to walk into the implementation list of a class for this to work.~~
	- Parse references to objects in another namespace.
21. Parse references to a jump label correctly.
22. Parse attribute references correctly.
23. Parse enum references correctly.
24. Parse all directives 
	- The `return` directive
	- The `jump` directive
	- The `lock` directive
	- The `unlock` directive
	- The `take` directive
	- The `delete` directive
	- The `test` directive
	- The `block` directive
	- The `update` directive
	- The `break` directive
	- The `continue` directive
25. Parse an entire application correctly.
26. Parse an entire library correctly.


# Emitter
1. Render a perfect symbol table.
2. Render a perfect jump table.
3. Render a class perfectly.
4. Render a function perfectly.
5. Render a namespace perfectly
6. Add support for rendering a compile in debug mode
7. Render a whole application correctly.
8. Build a whole project correctly.
	- Build a whole app correctly.
	- Build a whole library correctly.
9. Print the correct error every time.

# Interpreter
1. Parse a namespace correctly.
2. Add support for Landmark based dynamic libraries.
3. Add I/O support for implementing the native functions in the VM.
	- Support for Console I/O
	- Support for File I/O
	- Support for Network I/O
4. Add all the bells and whistles of Landmark concurrency.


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
8. Add an ORM for easier interoperability with relational databases like MySQL, and PostgreSQL.
9. Add the handlebars template engine the standard library.
10. Create a UUID function and add it to the standard library.
11. Implement the:
	- ~~`box_i<type T>` native type so that boxed types which just add their own behavior on top of the already existing behavior of the class can be made.~~
	- ~~`Pointer<type T>` native type to add a more native feel to programming. Note that this is a box type and interacting with it would feel identical to interacting with the value inside of it.~~
	- ~~`arena_i` native type hence adding arena allocation to the standard library for easier management of lifetimes. It is worth noting that the behavior of the `arena_i` is of higher priority than that of `lock`, `unlock`, and `Pointer`. Meaning, that if you have any pointers to an object that was allocated from an arena or any aliases created and managed with `lock` and `unlock`, they would still get cleaned up. Every time. There is no way or precedent to override this behavior because it is what is most logical and efficient.~~
	- memory related functions like copying, moving, and stuff like that.
12. Add the `Event<type T>`, and `EventListener` classes where the `Event<type T>` class would work such that it is basically a wrapper type that would notify the listener when the value assigned to it changes. The syntax would be simplistic and it would just exist as a nice alternative to the kind of parallelism that `async` functions offer.
13. A foreign function interface for interoperability with (other) compiled languages
14. Some interfaces that make working with async functions much easier. Kind of like Runnable Pools, Runnable Groups, Runnable Queues, and so on.

# Frameworks and Libraries
1. For web development
	- Build a backend framework exactly like Nest.js probably named ***SoftRock ⓒ*** with a `dist` that is minimal that would feel exactly like ExpressJS. This distribution would probably be called `base` or `min`.
	- Create a BaaS framework that works exactly like Firebase with the BSON parser native to Landmark with query practices that feel like that of MongoDB and utilization that feels like that of Firebase. The name of this would be ***FoundationDB ⓒ***. Meaning, you do not need to run a database server separately and can get the performance from your own backend. The scalability of this is a mystery that depends strongly on the underlying hardware. However, enough functions would be asynchronous or event driven where most logical to make it as efficient as we can design.
	- Build an email client that works like PHPMailer or Nodemailer. I'd probably call it... ***Landmark Mailer***? We do not really need any fancy names for that one.
	- Build a frontend framework that would feel like Astro and probably call it ***Onyx ⓒ*** just because of something inconsequential and funny. It would be XML however instead of HTML and then it would be separated into views an controllers completely. The views are written in XML and the controllers in Landmark. You see, then the compilation of this would be slightly less painful but painful nonetheless since you include the path to controllers of each view inside the view. It would need to be VERY properly architected so it doesn't feel like a sick joke to use. This takes away the freedom of being able to create custom widgets from scratch (which is basically a 2D or 3D canvas) and forces us to create as much widgets out of the box as is possible.
	- After all of that, now, for the big joke, why don't we make a CMS in Landmark? 🫠 Although, if nobody sees a reason to, I wouldn't. This time though, the themes are written with ***Onyx ⓒ*** and the plugins are written in well... Landmark.
2. For ML development
	- Build boilerplate code for modern transformers, and stuff like that and then make it a community project. I ain't writing none of that stuff. I don't understand it.
3. For app development
	- Punish myself by extending ***Onyx ⓒ*** such that it would be able to create cross-platform native apps too by compiling the Views and Controllers to native code.🫠

# For better efficiency
It is worth noting that these come right after all the standard library issues have been sorted out (save for the mathematical expression compiler) and the web development framework road map has been executed all the way to email client. This is because ***Onyx*** and the other things WOULD take time to make because they need to be good and are difficult to implement and abstract properly.

1. Build a static library in C for the Landmark native runtime and then ship it in the debug build just for those performance hogs (like me) that crave increased speed.
2. Build a compiler that transforms LMIA to assembly code and then links it up with the Landmark Native Runtime that we built in the previous section so we would be able to use all those fancy Landmark concepts at the lowest level too.