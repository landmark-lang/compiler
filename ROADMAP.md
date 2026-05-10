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
3. A special note for the emitter is that each function in Landmark is asynchronous so there is a special structure in landmark that represents a function that is used after C compilation to encode each function.

It contains information about the result type, the modifiers applied to the function, and so on. Contrary to your expectation, because each function is async doesn't mean they all try to behave synchronously. On the contrary, they require you to explicitly say when you want them to act as such. Similar to the async await paradigm.

Every function in Landmark is a `Task<ReturnType>` and every task in landmark is greedy like `Promise<ReturnType>` in JavaScript. At compile-time, these tasks are created with the lifetime of their caller which means the lifetime deallocator should be intelligent enough to know whether all tasks allocated from it have been deallocated so it can clean those up. An elegant way to do this would be to use reference counting since in the deallocation code for each task, when the count of tasks on the lifetime reaches zero, we can safely say it has truly been cleared and is safe for deletion.

This would mean that a Landmark runtime is required to provide a function that would execute a task with a variable list of arguments AND return it's eventual result to the caller.

The first parameter in that function is obviously the reference to the function to execute and the second parameter is a reference local-lifetime allocated `ClosureData` object. A closure data object as its name implies is Landmark's own way of emulating the behaviour of closures. It is essentially a fixed sized stack that stores all variables local to a value function (closure) before it's definition. Hence, functions that are in the scope of its execution. To use these functions on the other end, these values are popped from the stack in the reverse order they were pushed to it.

The third parameter is a `this` pointer in the case of class methods. Used to hold a pointer to the current instance of the class we are working with. After that is an 8-bit number that represents the number of arguments the function can take. Everything after that, is a variable list of arguments the "task executor" uses to pass the corresponding arguments.

To ensure that there is no unexpected mishap when executing a class function due to possible stack corruption, before executing it, the `this` pointer is copied to the local lifetime of the caller and then the resulting mutations are copied into the stack afterwards to make sure what is on stack at that point in time is exactly what we expected to be there after we return from the method.

There would probably need to be an extra parameter that would contain information about the call-site in debug mode at least. That way, it is possible to report the cause of an error when walking through the call-stack trace to inform the consumer of the cause of any problems.

# Runtime

1. Add the necessary intrinsic support for arrays and pointers.
2. Add the necessary intrinsic support for strings, and other primitive types.
3. Add I/O support for implementing the native functions in the runtime
   - Support for Console I/O
   - Support for File I/O
   - Support for Network I/O
4. Add all the bells and whistles of Landmark concurrency (which is an unequivocal pain, might I add).
5. The landmark runtime would treat each enum variant as a unique type. Hence, each enum variant is compiled down to a struct and they have their own unique `type-codes` generated by the compiler. These type-codes are the Landmark optimization that makes it possible to pattern match types.
6. The landmark runtime would support raised exceptions in control flow scenarios where it just makes the most sense to handle exceptions in such a manner since it creates a neater set of expectations. How it works under the hood is that the runtime exposes three functions: the `try` , `catch` and `raise` functions.

   The `catch` function takes 2 + n arguments. The first is a function as an argument and executes it with the parameter list after the second argument. The second argument is a function which attempts to handle the exception. It should return if it is true that the handle has handled the exception. Internally, the runtime maintains a queue of exceptions handlers configured on a given thread which makes it possible for any function to `raise` an exception. We use each exception handler in the thread until we come across an exception handler that returns true.

   The `raise` function takes one parameter and that is any object that implements the `Exception` base. The exception base declared properties that all exceptions must have like an `errorCode`, a `message`, a `name`, and a `report`. The `message` is typically something you would want to forward to the end user and the `report` is typically something you would want to give to the implementor of the API or another developer. Should contain a better overview of what actually went wrong.
    
    There's a second way to handle errors though with the addition of the `try` function. This is a special kind of exception handler that receives any raised exceptions and brings them outward as a value. It returns an enum type named `Result<T, E is(Throwable)>` and functions identically to Rust's equivalent type. Where it can be a `Result::Okay(T)` or `Result::Error(E)`.

     The reason we provide two ways to handle errors or exceptions is because of flexibility. There are certain situations where it would make more sense to use one method over another since they both easily achieve the same result. 

     However, all this changes is where you handle any errors. Errors as values means you want to handle the error at call-site and error as catchable means you want to handle the error specially somewhere else to abstract details away from the user possibly.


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

   It is not trivial to note that Landmark would also have support for concurrent data structures where each data structure would be optimised to guarantee atomicity of operations using an isolation mechanism. This too would be implemented at the standard library level.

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
15. An optional type. This `Optional<type T>` type would work pretty much exactly like the Rust equivalent type. It would leverage the algebraic enums in Landmark to give the user pretty much the expected behavior.
16. It is worth noting that the `any` type under the hood is a number that is CPU pointer bits wide. The reason is so it can effectively represent any kind of data. Numeric and reference types would be represented using the actual memory space of the any type and object types would be represented using heap references.
    To facilitate support for this, dealing with `any` specificallt requires the use of two functions: `toAny<type T !=(any)>(T)` and `fromAny(any)`. Under the hood, they do all of the type checking to make sure that the type of the variable in fact matches the cast you are doing.
    Also, the `toAny` function would copy a "persistent" value of the given variable to the static lifetime for temporary safe keeping IF it is a scalar value. This is to ensure that the value is not lost somewhere in transition. The `fromAny` function then deallocates the memory that was used by the reference for safekeeping before returning the value using a reference of some sort.

# Frameworks and Libraries

1. For web development
   - Build the Landmark variant of [DeepEnd™](https://github.com/into-the-deep/the-deep-end.git). That was the goal anyway and I just used the Dart version as an MVP or a proof of concept.
   - Build an email client that works like PHPMailer or Nodemailer. I'd probably call it... **_Landmark Mailer_**? We do not really need any fancy names for that one.
   - Build the Landmark variant of **_DeepEnd Onyx™_**. The painfully written front-end development framework that ships next to no JavaScript to the client. Interesting, right?
   - After all of that, now, for the big joke, why don't we make a CMS in Landmark? 🫠 Although, if nobody sees a reason to, I wouldn't. This time though, the themes are written with **_Onyx ⓒ_** and the plugins are written in well... Landmark.
2. For ML development
   - Build boilerplate code for modern transformers, and stuff like that and then make it a community project. I ain't writing none of that stuff. I don't understand it.
3. For app development
   - Punish myself by extending **_DeepEnd Onyx™_** such that it would be able to create cross-platform native apps too by compiling the Views and Controllers to native code.🫠
