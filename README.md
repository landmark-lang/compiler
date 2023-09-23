# General 
Don't think of this as a regular ol' ReadMe file, think it like a Journal. This is an informative publication about the Landmark programming language and getting used to working with it. 

<aside name="home">
If you are reading this, I might want to assume you technically do not have the development environment. 

If that is truly the case, you can download the development environment from [here][repo].

[repo]: https://github.com/nemesys-llc/landmark-sdk

</aside>


# Hello, from Landmark
This is the you very first view of the Landmark language.

```lmk
// Your first Landmark program.
internal 
function main(env: mut Environment) {
	print("Hello world, from Landmark!");
}
```

As the line comment starting with `//` and the statement terminated with a semicolon `;` imply, Landmark's syntax was largely inherited from the C family.
I would not claim C has really great syntax but, I just took the parts of C that make the language easier to learn. Namely the rules around syntax. Because the most problems that come from C are type based. That is why in Landmark, we only have 7 primitive types: `byte`, `int`, `boolean`, `float`, `long`, `any`, and `string`. Well, that is if you choose to ignore arrays, maps, tuples, lifetimes, pointers, and nullables really.

# Landmark as a High-Level Language
> Right now Landmark is only an interpreted language, however, in the future, I hope to make a native flavour of the compiler that would be able to directly use the existing development environment while providing
> better execution speed and efficiency.

Well, I am not going to lie and then say the Language I wrote is concise and small. It's not. I tried to make it as useful and scalable as is efficiently possible and that ended up complicating things more so than I originally had desired. In my defense when you get to know Landmark, you might just end up finding the language intuitive, clean, and fun to use.
Okay, maybe not all of that is true but, I promise, Landmark is mostly clean and fun to use.

Scoping in Landmark is pretty much a mix of the better parts of scope coming from different languages like C++, Java, C, Rust, JavaScript, and so on.
Majorly, it feels like it is based on C++ because of the way namespaces are a thing in Landmark too. Worth noting though, Landmark, does not support extended namespaces like C++.
Landmark treats each file as a namespace and in order to make that idea work better, I tried to limit, heavily, the overall amount of code you'll need to write to get anything working.

However, as one might immediately notice, Landmark is a language that makes sure to pay HEAVY attention to concurrent
programming and it is the center of its design because I watched an interesting video one time talking about how 
most languages have standard library methods that are split into two categories: `synchronous` or *blue* and 
`asynchronous` or *red*. Landmark is designed in such a way that you CAN write synchronous code that uses asynchronous concepts without you really having to do much to do much but change the keyword you use to wait for a completion. More of that in a bit later down the line.

Landmark is mostly outlandish by design but it shares similar constructs with different programming languages like Rust, C/C++, and even JavaScript. So let's talk about those things first:

## Data types
After thinking long and hard enough, when designing Landmark, I chose static types over dynamic types. The reasons are simple: security and scalability. 
In Landmark, typing can be statically allocated because sometimes, it is a necessary endeavour. Notice how I said sometimes statically there? Yeah, because typing in Landmark is both static and dynamic -- to no surprise since I wasn't originally decisive enough to pick one over the other.
I'll talk more about that in a latter section though. The benefits of static typing I chose not to ignore, were security and efficiency of access and the benefits of dynamic typing I chose not to ignore... well... consult the Python and JavaScript documentations and see what they have to say about that.

> When declaring a variable in Landmark, you use the `let` keyword much like in Rust. The let keyword, also like in Rust, makes **immutable** variables by default. To make a mutable variable in Landmark, you would need to use the `mut` keyword which tells the compiler that the identifier marks a **mutable** and not an **immutable** variable. Another default behavior is that you can actually use the identifiers to point to other object references. Meaning the identifiers are not bound to a single object reference and can be used to point at other locations in memory. To override this behavior and bind the identifier to a single memory location, you'd want to use the `lock` directive or the `final` keyword. The `lock` directive would be explained in-depth at a much later section but for now I'd at least say that when a variable is locked, even if it was declared mutable, you are not allowed to perform any mutation on it. The `final` keyword works in a similar fashion except it doesn't make the region of memory itself immutable. Instead, it just tells the compiler that any change we are making should never swap the object reference directly — even if implicit copies might need to be created.

> Getting into the fundamentals of the differences between using the `lock` directive and using the `final` keyword requires us to talk about variable aliasing in Landmark. In Landmark, you can create a variable and make multiple identifiers that point to the same variable. To do this, you would declare a variable of this type and you can skip on assigning it a value. Then you call the `update a to b` directive which would make `a` point to the same memory location as `b`. This means that any one of the modifiers can now change the value of the both of them. Many times the one use case of this behavior would be when we wish to create an alias that exposes some variable from a library which might change in any way BUT we don't want the user to be able to mutate said value. You give them something capable of getting the most recent state without calling any functions to retrieve the current state of the value. You could also use this as a **getter** in classes and objects to expose a private field as only readable. The `lock` directive can be surmised as a runtime equivalent of the final variable modifier with added benefits.

> To look at the precedence of these modifiers, you must always put the keyword `final` before `mut` when you plan on using them together because it really is a **constant object reference to a mutable memory location** and not a **mutable reference to a constant memory location**. I thought of making those two valid expressions meaning exactly what they play to be but that adds a strange nuance to it where you have to be careful of the order in which you put two keywords to get the behavior you are expecting because they would seem to behave identically when you reassign them but the cold reality is tha they do very different things. Again, I tried very hard to destroy undefined behavior because I feel like it should be abandoned as a relic of the past.

### Integers in Landmark
In Landmark, an integer is a whole number. Easy enough right? Well in Landmark we have 3 integer types: `byte`, `int` and `long`. You see, an `int` is a 64-bit number so meaning its maximum value looks something like _2⁶³ - 1_ or in
human readable format `9,223,372,036,854,775,807`. Err... for most use cases I'm fully aware that's pretty much, certainly, an unnecessary amount of zeroes. However, we have the `long` type too so let us not forget that too. Err...
the long type has 128 bits which means its maximum value is about _2¹²⁷ - 1_ which is pretty much `170,141,183,460,469,231,731,687,303,715,884,105,727`.

In my defense, there are edge cases where this is a practically appreciated effort. I promise, there really are. Like
heavy modelling, simulation, or some other analysis of number systems where you'd need really large integers. There is
one more reserved type keyword which is the `very_long` type and I plan to make that a... 512-bit number. Don't ask why. I just personally feel like there might be use cases where it is probably going to be of useful help.

The shortest integer type in Landmark is the `byte` type and it has a max value of _2⁷ - 1_. It exists as a building block that might make a lot of operations more efficient and make writing code for a lot more stuff easier and more practical. A byte has only 8 bits.

```lmk
let i: int = 32; // Some 64-bit integer
let l: long = 320; // Some 128-bit integer.
let b: byte = 2; // Some 8-bit integer.
```

### The `float` data type
In Landmark, there is only one floating-point data type. Namely, `float`. It is a double precision floating-point type so you are typically using 64-bits every time. There are 2 ways to declare floating-point literals in Landmark:
the `-3.2e-2` kind of look, and the `-0.032`.

There is a funny reserved keyword that represents a data type in Landmark and it is the `very_precise` type. I want it to be a 256-bit floating point number which really has no need to exist in my opinion but I would allow you guys to vote. Who knows, maybe someday, when reading this file, you'd laugh because it was already there by the time you'd be learning how to use the language.

```lmk
let fl: float = 0.32;
let mut mutableFl:float = 0.32;
```

>When declaring numbers in Landmark, if you prefix them with the `-` sign with no space in between, it is considered a
>negative literal. It is not a unary negation operation. This is intentional to push you to write cleaner syntax and use whitespace whenever necessary.

### Stringify it in Landmark: the `string` type
Internally, the characters that make up a string are not 64-bit numbers, they're either 8, 16, or 32 bits because all 
strings are internally encoded with the UTF-8 standard for efficient use of space. For handling whitespace in strings though, there is news that is good to some. In Landmark, strings are allowed to span multiple lines and because you might want different behaviors when they do, there are 2 kinds of string literals: *pretty* and *raw*. A pretty string literal is enclosed in single quotes `'` and would transform any stretch of whitespace characters to a single space character. Kind of like what happens to the text inside HTML tags. The *raw* string literals, you guessed it, are enclosed in double quotes `"`  and save the value as is. Meaning, if there are tabs, there shall be tabs in its value. If there is a newline, there shall be newlines in its value — you get the idea.

```lmk
let str1: string = '
	This is perfectly legal in Landmark
	and it would seem to just stretch in one line.
	That...
	is...
	fair.
';

let str2: string = "
	This is perfectly legal in Landmark
	and it would seem to just stretch in one line.
	That...
	is...
	fair.
";

printLine(str1);
printLine(str2);
```

### The `boolean` data type
Say, you're making a weather app and the first thing that comes to mind is you want to tell the user
to carry a raincoat, umbrella, or poncho when the skies are clouded with a chance of rain. He only needs to carry his umbrella out with him `if` there is a chance it would rain.
Since a 100% of the time when you want to write something useful you would be involved in scenarios like that, the same way the universe was made up from Yin and Yang in Feng Shui, a useful program is made up from decisions and logic.
God bless the soul of George Boole. The man who made modern computing possible with his invention of Boolean Algebra. Hence, the reason this true or false values are named `boolean` in Landmark. In Landmark, there are literal boolean values which are `true` and `false` instead of abstracting it with some integer-type 👀.

```lmk
let b: boolean = true; 		// falsely false
let b2: boolean  = false; 	// truly false. 
```

### Objects in Landmark
An object in Landmark is an instance of some class. I would refrain from talking much about objects till I have discussed classes. However, to initialize an object, you need to allocate it to a corresponding initializer for the said class which would be some kind of constructor. If no such initialization is made, we use the default constructor of said class.
```lmk
class SomeClass {
	str: string;

	default() {
		this.str = "Default Value";
	}

	default(str);
}

obj1: SomeClass; // str is "Default Value"
obj2: SomeClass = SomeClass("Changed"); // str is "Changed!"
```

### The ```any``` type
In Landmark, to flag a variable as dynamically typed, use the typename `any`. Like its name implies it can store literally anything except methods. In Landmark methods are not treated as a data type but a means. They are treated like routines or procedures which means that they are, as their name implies, methods to manipulate data as needed and nothing more than that.

```lmk
// With the any type, you can do just about anything.
let a: any = 3;
a = ();
a = "Wow, this is weird.";
a = SomeClass();
a = 3.142;
```

As one can already tell, the any type does give room to write code that may lead to undefined behavior because its usage generally really implies that in Landmark, there are sometimes you need to check the type of variable before you use it. This should be done with the `is` operator. That is one of the reasons it exists anyway.

## Functions
In Landmark, there is next to no difference between `async` functions and regular functions in how you use them. There are however 3 different concurrent programming models in Landmark: event-driven concurrency, computation-bound concurrency, and data-driven concurrency. These 3 models are denoted with the `async**`, `async*`, and `async` respectively. The `async**` modifies your function return type `T` to return a `Stream<T>`. The `async*` modifier does not allow your function return any value no matter the data type. The `async` modifies your function return type `T` to return a `Runnable<T>`. The reason I said _**modify your function return type**_ is that a concurrent function no matter the, return type, is not expected to specify the model that the Landmark runtime uses to run it. Take note of the example below.

```lmk
async
fn doSomething(): int {

}

async
fn doSomethingElse(): Runnable<int> {

}
```
// This is fair enough
The data type of the function `doSomething()` would be `Runnable<int>` while for do something else, it would be `Runnable<Runnable<int>>`. Not like you would expect coming from basically any programming language save for Go since in Landmark, adding the `block` before any concurrent function call reduces it to a synchronized function call. Your functions are only asynchronous when you want them to be. The only time time this does not apply would be to `async**` concurrent functions since they are `Stream`s which are effectively an _**event-driven model**_.