# General 
Don't think of this as a regular ol' ReadMe file, think it like a Journal. This is an informative publication about the Landmark programming language and getting used to working with it. 

<aside name="home">
If you are reading this, I might want to assume you technically do not have the development environment. 

If that is truly the case, you can download the development environment from [here][repo].

[repo]: https://github.com/nemesys-llc/mileage-os

</aside>


# Hello, from Landmark
This is the you very first view of the Landmark language.

```lmk
// Your first Landmark program.
internal function main(args: array<string>, env: Environment) {
	print("Hello world, from Landmark!");
}
```

As the line comment starting with `//` and the statement terminated with a semicolon `;` imply, Landmark's syntax was largely inherited from the C family.
I would not claim C has really great syntax but, I just took the parts of C that make the language easier to learn. Namely the rules around syntax. Because the most problems that come from C are type based. That is why in Landmark, we only have 8 primitive types: byte, int, very_long, float, char, string, boolean, and any.
Well, when you exclude arrays. Now, I know that sounds like a lot but, bare with me, its really not. You'll see why later on when we actually talk about variables and typing.

# Landmark as a High-Level Language
> Right now Landmark is only an interpreted language, however, in the future, I hope to make a native flavour of the compiler that would be able to directly use the existing development environment while providing
> better execution speed and efficiency.

Well, I am not going to lie and then say the Language I wrote is concise and small. It's not. I tried to make it as useful and scalable as is efficiently possible and that ended up complicating things more so than I originally had desired. In my defense when you get to know Landmark, you might just end up finding the language intuitive, clean, and fun to use.
Okay, maybe not all of that is true but, I promise, Landmark is mostly clean and fun to use.

Scoping in Landmark is pretty much a mix of the better parts of scope coming from different languages like C++, Java, C, Python, and so on.
Majorly, it feels like it is based on C++ because of the way namespaces are a thing in Landmark too. Worth noting though, Landmark, does not support extended namespaces like C++.
What I mean here is that Landmark treats each file as a namespace and in order to reinforce that idea, I tried to limit, heavily, the overall amount of code you'll need to write to get anything working.

Landmark shares some things with C/C++, so let's talk about those things first:

## Data types
After thinking long and hard enough, when designing Landmark, I chose static types over dynamic types. The reasons are simple: security and scalability. 
In Landmark, typing can be statically allocated because sometimes, it is a necessary endeavour. Notice how I said statically there? Yeah, because typing in Landmark is both static and dynamic -- to no surprise since I wasn't originally decisive enough to pick one over the other.
I'll talk more about that in a latter section though. The benefits of static typing I chose not to ignore, were security and efficiency of access.
Security in the sense that members of a given class that need to have a specific type should stay that way as having that type. I thought about using a modifier like the `locked` used in classes combined with type hinting to achieve this but that would introduce more complexity to the learning curve which is admittedly already complex enough. 

### Integers in Landmark
In Landmark, an integer is a whole number. Easy enough right? Well in Landmark we have 3 integer types: `byte`, `int`, and `uint`. The `byte` integer type has a range from 0 to 255 (or -128 to 127). The `int` type has a wider size with a range of about 2⁶³ to 2⁶³ - 1. The `uint` type has the widest range of values — 0 to 2⁶⁴ - 1. 

```lmk
b: byte = 32; // Some byte
i: int = 320; // Some integer.
vl: uint = 3200000000000; // Some really... long... positive integer.
```

### The `float` data type
In Landmark, there is only one floating-point data type. Namely, `float`. I left it like this because I wanted to make sure there was less to learn.
There are 3 ways to declare a floating point number in Landmark: the scientific standard notation `1.2e-3`, the fixed notation `0.0012`, and the... other notation `.0012`.



### Stringify it in Landmark: the `string` type
In Landmark, strings are UTF-16 encoded. Which means each character takes double the amount of memory that it should usually take. Weird. Why did I tell you that?
Anyway, there is a good reason for this: speed and efficiency. As opposed to using UTF-8 encoding which might take more time but offer better memory management,
Landmark uses characters that we already know are 16-bits wide so there is no need to crack down internally trying to decode UTF-8 characters before printing them.
To fix the problems that arise from things like that, I have created a different type of string in the standard
library which although is not primitive, solves this problem of "wasted" memory because of UTF-16 encoding.
It is the `ByteString` type which is included by default anyways.
Like its very... intuitive name describes, it is a string made up of Landmark bytes where each character has an 8-bit width.


In Landmark, there is only one kind of string literal which by implication means it must be flexible enough to keep up with the times.
A single string can span multiple lines in Landmark and this implies that they are raw by implication which means that the values are as written. Of course, if you do not need that, just add a back slash `\` before any new line character. 
Like most other languages, in Landmark strings are enclosed in double quotes which looks like:
```lmk
str: string = "Literally what you see
would span multiple lines\n";
str2: string = "Literally what you see\
would span only one line\n";

print(str);
print(str2);
```

### The `boolean` data type
Say, you're making a weather app and the first thing that comes to mind is you want to tell the user
to carry a raincoat, umbrella, or poncho when the skies are clouded with a chance of rain. He only needs to carry his umbrella out with him `if` there is a chance it would rain.
Since a 100% of the time when you want to write something useful you would be involved in scenarios like that, the same way the universe was made up from Yin and Yang in Feng Shui, a useful program is made up from decisions and logic.
God bless the soul of George Boole. The man who made modern computing possible with his invention of Boolean Algebra. Hence, the reason this true or false values are named `boolean` in Landmark. In Landmark, there are literal boolean values which are `true` and `false` instead of abstracting it with some integer-type.
```lmk
b: boolean = true; 		// falsely false
b2: boolean  = false; 	// truly false. 
```

### Objects in Landmark
An object in Landmark is an instance of some class. I would refrain from talking much about objects till I have discussed classes.
However, to initialize an object, you need to allocate it to a corresponding initializer for the said class which would be some kind of constructor.
If no such initialization is made, we use the default constructor of said class.
```lmk
class SomeClass {
	str: string;

	default {
		str = "Default Value";
	}

	default(str);
}

obj1: SomeClass; // str is "Default Value"
obj2: SomeClass = SomeClass("Changed"); // str is "Changed!"
```

### The ```any``` type
In Landmark, to flag a variable as dynamically typed, use the typename `any`. Like its name implies it can store literally anything except functions.
In Landmark functions are not treated as a data type but a means. They are treated like routines or procedures which means that they are methods to manipulate data as needed and nothing more than that.
```lmk
// With the any type, you can do just about anything.
a: any = 3;
a = '\u3344';
a = "Wow, this is weird.";
a = SomeClass();
a = 3.142;
```

## Functions
Like I said in the previous section, in Landmark, functions are not treated as a data type but a method, procedure or routine 
to format and use data as needed. This introduces weird and albeit interesting attributes to Landmark. One of those 
is the way functions are treated. In Landmark, although functions are treated as routines, we do not yet have support for 
subroutines. If you want that behavior, you would need to create two functions separately and then call them inside themselves
as each other. Since functions are routines, they **must** not return any value even when they have a type hint indicating
they do return a value. When I say these functions must not return a value I do not mean you shouldn't return a value from functions ever.
I just mean that you would not normally receive an error or warning in this kind of scenario except you tell the compiler
to nag like an old lady and check for pedantic errors. The syntax of a function body in Landmark looks like:

```lmk
function doSomething(args: any[]) : string {
	if(any.toString() is "Weird") {
		return "Weirdo!";
	}

	// You do not have to do anything else.
}
```
Like most other languages, when you pass a value to another function in Landmark, you're passing only its value to stack.
This takes us to the next topic in Landmark.


## References and Pointers
In Landmark, you can keep object references although I highly do not recommend it. It might end up increasing the complexity of your code.
However, unlike C/C++ pointers, these references do not name a type, they represent a flag of sorts. And are typically only useful when you want to pass a value to a function.

I was thinking of implementing it as a global kind of modifier and not just something that exists in the parameters of a function. The global mirror of such behavior is that each time
you pass the variable to a function, it would pass by reference and not by value. I would listen to the crowd first and then if they want it, I'll add it to the next version. That's fair
enough, right? 

Coming back to references in Landmark, they typically have the same effect as a pass by reference in C++ or passing a pointer,
to a function in C. To pass the reference to a given variable, 
when defining the function, you add the ref qualifier before the name of the parameter. The reference qualifier in Landmark is the `@` symbol. I find it easy to remember because it's like
saying asking where it's at, or something like that. Observe the two functions below:
```lmk
/**
* This only changes the value of name in the scope of this 
*function and is only effective in the body of this function. 
*/
function changeName(name: string, new: string) {
	name = new; 
}

/**
* This changes the value of whatever was passed to the function
* in the first place itself. So, it is advised to not use this
* when a constant can be passed as that is inefficient. Use it 
* when it is definitely a variable and typically an object so
* that using it actually matters.
*/
function changeName2(@name: string, new: string) {
	name = new; 
}
```

If you remember how pointers worked in C and C++, you could directly change the object a pointer is referencing by modifying its dereferenced value.
In order to avoid complicating stuff in Landmark, I used a different route and created a new directive keyword inspired by SQL syntax -- `update`.
The most efficient version of the function above would be

```lmk
function changeName2(@name: string, new: string) {
	// Change what the reference is pointing at to the new value.
	update name to new; 
}
```
The two syntaxes of code achieve the same thing with 2 different means: the former changes the value of the referenced variable
while the latter modifies the reference itself.


## Memory management
In Landmark there are two ways to manage memory: by yourself and you waiting for the VM's Garbage Collector to sweep through the heap and de-allocate all objects still uselessly lingering in memory.
There are certain times you need to tell the virtual machine that an object cannot be deleted and should remain until you release it.
To achieve that, you use the `lock` directive which locks an object to prevent it from getting deleted. To allow the object to be deleted once more, use the `unlock` keyword. 
This in turn, allows for a more direct and hands on memory management strategy to be implemented since the user is in control of how each object is treated.
It is advised that you only lock objects when you need to use them as the entire process of locking variables in itself is problematic if applied incorrectly.
I think that itself is even the reason no language does this as well.


Apart from the way you `lock`, and `unlock` variables in Landmark to manage their state of utility, Landmark also offers a lot more in terms of controlling the way memory is managed. 
You can directly delete any object using the `del` keyword as long as it is not a static object. Finally, you can invoke the
garbage collector yourself using the `clear_gc` keyword. When you combine all of these together, the result is something as beautiful and peculiar as the program below.
```lmk
// Let's see if we can waste  more memory, shall we?
internal function main(args: array<string>, env: Environment) {
	arr: any[]; // A dynamic array.
	i: any = 0;

	try {
		// This would literally go on forever if left unchecked
		forever { 
			arr[i++] = args[0];
		}
	}

	catch(error: OutOfMemory) {
		// Delete all the elements in the range
		for(any a in arr.range(0, i / 2))) {
			del a;
		}

		clear_gc;
		print(e.getReason());
	}
}
```
The code above just initializes a dynamic array and loads content into it until memory is exhausted. Then when memory is 
exhausted, we proceed to delete each element till we get to the center of the array. After that, in hopes to receive more memory from the VM,
we apparently invoke the garbage collector. Of course, if you can avoid things like this in real life, please do. However, it must be nice to know that Landmark has got you
covered in the niche scenarios where you need to crunch obscene amounts of data that is immediately disposable.


## Arrays in Landmark
In Landmark there are 3 types of arrays: `array`, `array_2d`, and `array_3d`. These array types have different applications and, if their name did not give it away, their difference is their dimensions. 

* The `array` type in Landmark represents a uni-dimensional array. That's a made up word for an array of objects of like type. That means, that an array
 would contain an iterable set of objects of the same type specified in the creation. 


* The `array_2d` type in Landmark represents a bi-dimensional array. That's also a made up word and it means it is an array of an array of elements. Hmmm...
and array of arrays. A 2D array contains an iterable set of arrays of a given type you specified in its creation.

* The `array_3d` type in Landmark represents a tri-dimensional array. Again, a made up word and it means it is an array of arrays that are arrays of 
objects of a given type. Tsk, I tried to make that last sentence as easy to understand as is possible and it still came out sounding like a tongue twister.
Weird. Any `array_3d` instance in Landmark is expected to contain in iterable set of `array_2d` types of the type used to declare them. 


All array types in Landmark are implemented as template classes which in turn makes them look easier on the eyes. As I would have it, the implementation in practice looks like follows.

```lmk
internal function main(args: array<string>, env: Environment) {
	a2d_array: array_2d<any>;
	a3d_array: array_3d<any>;

	a3d_array[0] = a2d_array; // Very valid.
	a2d_array[1] = {
		{1, 1}, {2, 2}, {-90, 14}
	}; // Very valid.

	// Unfortunately valid.
	a3d_array[2] = {
			{
				{"Hmm", 22}, {11, 23}, {'1'}, {void}
			},

			{
				{true, 11, 128.5e10, "String it!", void},
				{0},
				{args[0]},
			}
		};

	// Also, very valid.
	a2d_array[0] = args;

	something: any = a3d_array[0, 1, 3];
}
```
As you probably noticed above, in Landmark, array literals look like way they do in all C based languages. They are enclosed in braces and all the elements in the array are separated by commas. However, accessing data
in a multidimensional array works a little bit differently as I am sure you've probably noticed. In most other programming languages, to assign the equivalent data value to something, you would have done something like this
snippet of Java code



```java
Object something = a3d_array[0][1][3];
```

***NOTE***: _The `0` means we want to select first 2D array element inside the 3D array's set of 2D arrays. The `1`  means we want to select the second uni-dimensional array inside the 2D array that `0` selected.
 The `3` means we want to select the 3rd element inside that array which would return an object and not a data set._


# Getting started with Landmark
Now that we've talked about the subtleties of Landmark, let's start looking at it from the angle of usability. In Landmark, the executable units of code are called namespaces. 
Each namespace must be a valid Landmark file containing Landmark compilable code with the file extension __*lmk*__.
The syntax to import these libraries is largely inspired by languages like C and Java. To include one namespace into anothe rin Landmark you do something like

```lmk
include std "collections/dict/maps.lmk" as collections;
include std "collections/sets.lmk" with collections;

include std "text/regex.lmk" as utils;
include std "util/html/parser.lmk" with utils;
```

You might have probably guessed it but importing another namespace is treated rather strangely. In Landmark, you are typically advised to `include` some namespace `as` something else.
Which in turn would make your compiler assign a given identifier to that namespace inside your source file. That identifier used there is telling the compiler that any reference to that name is a `namespace` **by grouping**. If you notice, there is 
something rather strange looking going on there too with the `with` operator. Well, why they are called grouped namespaces is because you can sum up multiple namespaces into some collective
group. This typically would give the feeling and experience of having all those multiple different files inside one library however that is just the abstracted experience. If you notice,
all the imports were initiated with an `std`. Honestly, it could have been different but, C++ inspired that. In Landmark, in order to avoid undesirable overriding, when you want to
specifically import from the standard library given to you, you **must** add a `std` prefix to tell the compiler to look inside the standard library for the definition of the symbols you need.

If you think that was complicated, *scoffs* you ain't seen nothing yet. In Landmark, unlike most other interpreted programming languages that have not much support going for them in terms of
dynamic libraries written in like code, Landmark has support for dynamic libraries written in Landmark! It's no surprise. Landmark was built to be useful and practical: if you excuse its weird-ish syntax sometimes *whistles awkwardly* -- let's move on.

Still on the topic of namespaces, a Landmark **namespace** , or file -- not the __namespaces by grouping__, can contain as much functions, classes, and attributes as one would need but when the Heavens made multitudes it established laws so there must
be order. With such flexibility there must be an equally rigid access control system so balance can exist, right? Well, if you though so then you're right. Just like there's little in the
world so we can understand the virtues of plenty, Landmark gives you freedom but cages.

A namespace has scope in itself and each symbol declared inside a namespace can have 4 possible levels of access across
namespaces: `__declared`, `internal`, `library`, and `namespace`.

*	`namespace`: this is the default scope inside Landmark and unlike the others, it does not have a modifier. If you want a symbol to have this level of access, you just leave it unmodified.
This access level does not exactly hide the symbol per sè, it just does not allow the compiler to read it without explicit references. What that means is that unless you reference it from
its namespace directly, you would not be able to find the symbol. To illustrate let me make an illustration below:

```lmk
leonidas: int = 300;

function goToWar() : int {
	return leonidas;
}
```

Now suppose those two symbols were declared in a file names `hello.lmk` which would be imported to another file `user.lmk` using the following snippet of Landmark code:

```lmk
include "hello.lmk" as hello;

function pleaseChoosePeace() {
	goToWar();
}

function whyNotViolence() {
	hello.goToWar();
}
```
The first function `pleaseChoosePeace()` would result in a compile-time error. The reason is simple, the compiler did not find any function like `goToWar()` at the global scope when it
searched. Weird because its there right? Well, that is the fate of the scope-less symbols in Landmark -- they are isolated on a cold Christmas night in some dark alleyway eating stale bread
and rotting fish until Santa calls their parents to pay attention to them.
Now, because he lacks the naivete his brother, first function `pleaseChoosePeace()` possesses, the second one `whyNotViolence()` would compile perfectly fine without a hitch because their 
parents remember he is their own. Long story short, it does not fail to compile because `hello.goToWar()` names a function. A valid one in fact.



* `__declared`: Tsk, now __THIS__ presents a familiar sensation. To spare you the details, any symbol declared with this modifier would be visible directly outside the namespace
even without specifying your source. What this means in this scenario:

```lmk
leonidas: int = 300;

__declared function goToWar() : int {
	return leonidas;
}
```

Neither of the brothers would be forgotten or scolded because of their naivete since both functions would definitely compile 
without a hitch. Actually, instead their parents might look at the 
supposedly smarter older brother with confusion as to why he is bothering to remind for ownership in the first place and print 
some informative text telling him its unnecessary.

* `internal`: When a symbol has this modifier, it is at the fundamental level, unusable outside its parent namespace. There
is no amount of referencing that you do that would make it work. It's just impossible. Muda muda muda muda muda muda muda muda muda muda muda muda da!!!!!!!
And I say this, ___striking an unnecessarily dramatic pose___, you would find nothing to absolutely gain nothing from it. Instead, the compiler would rant on and on about how that thing you
want to use does not exist even though you know it does but the compiler has feelings and a heart so it won't explicitly ask
you "You want to use this symbol? _scoff_ are you qualified?" Instead it just arrogantly denies the existence of that symbol.
Beautiful, innit? If you understood my rant in the last few sentences properly, you would understand that this new scenario:
```lmk
ro leonidas: int = 300;

internal function goToWar() : int {
	return leonidas;
}
```
would lead both brothers to heavy handed criticism from their parents and the parents would probably end up denying them of 
food for the next 5-90 seconds that they would take to see the error in their ways.

*	`library`: You see eh, this last namespace-level scope, is the most useless in an app. It serves no real purpose in an app but when you are writing a library, its glory shines so brightly, 
it cannot be contained _says me striking another embarrassingly dramatic pose_. When writing a library there are some things you want to be global to the library but inaccessible to the 
apps that depend on it. Well, this is your golden ticket. I gave you _Za Warudo_ and you took it _poses so irrationally yet again_. 

	Seriously now, I can't explain how useful this keyword is until you are
stuck in a niche scenario where you would otherwise have to restructure the entire hierarchy of the project if it were another language. 
I can't show you a practical example because there aren't any dynamic libraries written in Landmark yet.

There are other access levels in Landmark, but I would not talk about them until we get to classes where they actually matter.

The same way you use the `include` keyword to import content from one namespace in Landmark, you use the `import` keyword to include a dynamic library with a given identifier. Take he example  shown below:
	```lmk
	import "com.microsoft.directx" as dx;
	```

## Compiling a program
When you want to compile a Landmark program, unlike most others, you pass a directory to the compiler. Not a file. The directory is expected to contain 2 things:

1.	A valid `main.lmk` namespace.
2.	A valid `config.eos` file.



### The `main.lmk` file
This is the Landmark namespace which contains a valid `main(string, Environment)` function. This function of course does not return a value so it does not need a type hint.
There is a particular scheme every `main` function should follow and it is show below using a simple Hello World program:

```lmk
internal function main(args: array<string>, env: Environment) {
	print("Hello World!");
}
```

To explain the intricacies of this function's declaration, we first look at the modifier ahead of it. The `internal` modifier. This is only logical because we do not expect you to ever invoke your
main function directly and it needs to be protected from the rest of the program. Hence, it is only visible within the `main.lmk` namespace. I think it is now justified, right? Well, I hope it 
is. The name of this function must be `main` in the way I wrote it. Identifiers are very case-sensitive in Landmark so if you write
this differently anyway, it really would not work.

The string array `args: array<string>` is the variable that keeps the command line arguments. Now the first entry in this array, 
or the one at offset `0`, is the name of your app. Yeah, just the name. Deal with it. From the first offset forward (array index `1`), it would be the arguments used to launch your program.
After knowing that, I guess it is time to write some flags, innit?

Moving forward, you probably see something very irregular, the `env` variable that is an object of some class called `Environment`. I do not really know if any other programming language does this but we include a reference to an object 
containing all the information about your working environment. It contains information like your active directory, your PID, the host OS, and probably anything else I think is necessary to
add. If you want information about the exact contents of that class, you can probably just check it out in the documentation of the class when I start writing the standard library. 
I can however surely tell you it would allow you to change the current working directory of your program, and also read the current working directory as well. I am also thinking of 
making it able to read and other environmental variables. That would be nice. 

_I do not know if I said this earlier already but it is worth noting that in Landmark, we do not expect any executable code in the body of a namespace. You can create variables which would be
used as its attributes, sure, but you can't write any executable code outside of a function. The reason was tidiness. This means 
that all of the code I have shown so far that was not in a function, would only work inside a function so you can feel free to make the accompanying functions and play around with 
testing them. You can do as you please._


### The `config.eos` file
This is a very simply formatted file containing the dependency information for your app. The file format is very simple and easy to use.
You start by writing the name of the developers of the dynamic library you want to include which would be trailed by the name 
of the library. Now, suppose you want to include some library made by say Microsoft® or Google®, what you would write inside this
file would look like this:
```lmk
com.microsoft:directx > 10.0
com.google.android:jdk = 1.0
```
The line that tells the compiler you require a DirectX™ version greater than 10.0 at runtime. When you then are compiling this
app, the compiler would ignore whatever comes from these direct libraries as long as they do not violate syntax laws. Then when
you are running the app for the first time, we connect to the internet to try to download the unmet dependencies after 
getting your permission of course. When that is done, we restart the app and let it run normally.

**NOTE**: _This system only applies to Libraries written in Landmark or exposed via a Landmark interface. It does not apply to native Libraries or libraries written in other languages._

## Control flow in Landmark
In Landmark, we have **conditional expressions** pretty much like any practical programming language does and a host of them at that.


### Selective control
Now, selective control options exist in Landmark and these are the control keywords that choose an action based on a condition 
specified to make this choice. Landmark has enough of these little boys and we would be looking at them individually shortly.


* The infamous `if` expression exists in Landmark and in the same form it does in all other languages. Like in all other 
languages that support it, it may be accompanied by an `else if` or `else` expression. The syntax in Landmark is shown below.
```lmk
if(a) {
	// Do something here if A is true
}

// Optionally... 
else if(b) { // If a is false but b is true
	// Do something different.
}

else { // If neither a nor b is true
	// Do something else.
}
```

* The not so famous branched `switch-case` statement also appears in Landmark but it does so differently. It appears as the `test-when` statement. The reason we added this was for flexibility so this is very possible

```lmk
test(a) {
	when(1) {
		print ("A is unity");
	}

	when(2) {
		print ("A is a pair");
	}

	when(3) {
		print("A can manage, it's just a trio.");
	}

	when(4, 5, 6, 7, 8, 9, 10) {
		print("Okay, in my defense I know some bands that are ye large.");
	}

	printf(".... Why so many people?");
}
```

I was thinking of a way to make it work and it dawned on me that the most efficient way would probably be to make the `when` branches take lists of arguments, right? It is also tidier to 
read than than the usual **case** labels provided in most other languages. At least, I want to believe that. In a bid to make  it more straightforward to use, if you notice, outside all of the when expressions, we have the last print statement.
Yeah, that basically translates to the **default** branch most other languages allow you to create. Except in Landmark, I chose to paint you a  picture of how it works. After all when its not within our expectations, its *outside* of them, right?
Sadly, for now though, we only have support for integer and character constants in Landmark when using the `test-when` expression. I hope to add support for strings in the future but it is neither as easy nor practical to compile into a program as 
it sounds.

### Iterative control
In Landmark, we also have those nice iterative control mechanisms that make a language more practical to use in the real world. 
Like in all other languages loops appear, in Landmark, the body of the loop would be repeated until the condition specified 
becomes false. Let's look at these looping mechanisms one after another.

- The `while` loop. In Landmark, like all other languages in the C family, we feature the while loop. You see, the while loop repeats its body *while* its declared condition remains truly 
true. Basically, it keeps asking for the last donut in the box until you say it can't have it or you eat it. Eating the donut in this illustration is using a `break` statement which works
in Landmark pretty much the same way it does in any other Language in the C family. Let's show a little example of a while loop below

	```lmk
	internal function main(args: array<string>, env: Environment) {
		i: int = 10;

		print("It's going down!\n");

		while(i != 0) {
			print(i-- + ", ");
		}

		print("BOOM!");
	}
	```
	This loop would run `while 10 > i ≥ 0`. Easy enough, right?


- The `for` loop. In Landmark, we have a for loop as well because since I added a `while` loop, why not throw in a `for` as well,
am I right? Well, like most other languages, our for loop consists of 3 segments which I decided to name the initializing statement, the conditional statement, and the effective 
statement all three separated from each other using semicolons.

	How it works:
	1. The _initializer statement_ in Landmark takes a **single** variable and assigns the value you specified to the given variable.
	2. Then the _conditional statement_ checks the initial value of the variable as specified. If it passes the _conditional statement_, we proceed to executing the body.
	3. After executing the body of the loop, we execute the _effective statement_ to change the value of of the variable from the _initializer statement_.
	4. After changing the value, we repeat steps ii through iii again while waiting for the current value of the variable to fail this condition.

	
	Consider the simple terminal emulator app shown below:
	```lmk
	internal function evaluateCommand(cmd: string) {
		// Do something with this.
	}

	internal function main(args: array<string>, env: Environment) {
		for(cmd: string; cmd != "exit"; cmd = read("$ ")) {
			if(not cmd.empty()) {
				evaluateCommand(cmd);
			}
		}
	}
	```
	Well, if you have worked with a shell like Command Prompt™ on Microsoft's Windows OS, ZSH on Linux distros, or Bash on some Linux distros, you should like to know, I presume,
	that this is what they do at the fundamental level.

- The `foreach` loop in Landmark works practically the same way it does in all other languages. It takes a selective argument which would work with a **set** or **collection** of some sort. 
	The syntax is as follows:
	```lmk
	internal function compileAll(files: array<string>) {
		// Compile the files as needed.
	}

	internal function main(args: array<string>, env: Environment) {
		files: array<string>; // Initialize an empty dynamic array.

		foreach(arg: string in args) {
			if(arg is "--help") {
				print("Help:\n\nRTFM.");
				exit(0);
			}

			// So you did not ask for help indeed. Man is impressed.
			else if(arg is "-c") {
				start: int = args.getIterator().pos();
				args.getIterator().advance();

				if(not args.getIterator().hasNext()) {
					tellError("No files were passed for us to compile");
					exit(1);
				}

				for(; start < args.size() and not args[start].startsWith('-'); start++) {
					files.push(args[start]);
				}
			}
		}
	}
	```

	This is probably looking a little bit far-fetched but if you look closer, it describes how a compiler parses its arguments. 

	Now, to explain relevantly what the `foreach` loop does here.

	1. It checks the args array if it has any elements. If it does, it passes the first element in that array to the body of the block to work with. 
	2. When the body has finished executing, we go back to the top of the for loop which checks if the array has any elements left. If it does not, break, if it does we pass the next element to the body of the block.
	3. Repeat step ii over and over again until there is nothing left in the args array to parse.

	__NOTE__: _not all data types are compatible with the_ `foreach` _iterator in Landmark. If that were the case, it would have been nothing short of cultic sorcery. To add support for this iterator to a given data type, it must_ `inherit` _from the_ `iterable_i` _base class and_ `override` _its_ 
	`getIterator()` _method. Now the advised way to do this would be to create an object of the_ `iterator_i` _as an_ `exclusive` _field inside the class you 
	want to have_ `foreach` _compatibility, and then you use other fields in the class to move this iterator back and forth as is most logical and efficient to you for the data type you 
	want to add support to._ 

	All that makes it sound like a hassle, doesn't it? Meh... I would not exactly blame you for thinking that way. Until you realize its remarkably easy as long as you get the
	basics of Landmark down as a language.

- The `forever` loop. Now, this one really does not have to exist but I though to myself "Hey, since you want to add a lot of technically unnecessary stuff, why don't you throw in a loop that goes on forever?" 
Then, you know what, I actually did that. I added a technically semantically pointless loop that has only one task: spin on and on unless you're told to stop. Oh and unlike every other loop in Landmark, it takes no arguments because it really does not need to when you think about it logically.
The only practical application I can give of a use of this loop is as follows:
	```lmk
	internal function waitLock(Thread thread) {
		forever {
			if(thread.getStatus() != Thread->STATUS_ASLEEP) {
				break;
			}

			print("*Yawns* what did I miss?");
		}
	}

	internal function main(args: array<string>, env: Environment) {
		thread: Thread = Thread("JobberMan");
		thread.routine = Routine() {
			// Something.
		};

		// Sleep for 7 seconds.
		thread.sleep(7000);
		waitLock(thread);
	}
	```
	Well, ICEL, I too know how pointless and inefficient spawning a new thread just to print a message is that is why I added a `Routine` to the thread to at least  ease some guilt away
	from my heart because that's bad in practice. A new thread should only be spawned to do something lengthy and asynchronous so nobody should ever do that.

### The `goto` keyword
Well, I thought to myself about how useful this keyword really was to me in C and C++ and then I realized, I needed to add it to the Landmark list of keywords because sometimes you just need 
to be able to jump to a given line of code in the body of your function to do something efficiently. Well, when you're stuck in those cringe scenarios, this keyword is there for you and 
pretty much like in C/C++ and any other language with a `goto` keyword, you use this to jump to an executable line of code which you must have marked with a label. In landmark to make a 
label you use the label operator "`:=`". The name of that label must come before the label operator and whatever is after it must be a valid statement.
Unlike C/C++, the goto keyword only allows you to jump to a label you make inside the same function you are using it. Anything different and that would introduce a different flavoured 
security risk. Kind of.

A use case of the goto keyword is given below:
```lmk
internal function parseNumber(str: string) : number_i {
	boolean isFloat =  str.at(0) == '.';
	value: number_i;

	// Iterate starting from the first character in the string.
	foreach(char c in str) {
		if(isFloat) {
			goto __as_float;
		}

		// If the next character is not a digit...
		if(not char->isDigit(c)) {
			goto __as_float;
		}

		// Do something
	}

	__as_float:=
	// Parse as a float.
	if(str.getIterator().current() != '.') {
		tellError(string->format("Unexpected character '{0}' in a number literal.\n"));
		exit(1);
	}

	return value;
}

internal function main(args: array<string>, env: Environment) {
	// A simple function that parses a string as a number
	foreach(string arg in args) {
		if(arg is "--literal" or arg is "-L") {
			literal: string = args.getIterator().next();		
			num: number_i = parseNumber(literal);
			print(string->format("Let me guess, what you typed + 8 is {0}", {num + 8}));
			break;
		}
	}
}
```
Above is a very weird way to use it however, I just showed you that so you get the way to use it. In real life, you are not expected to use a `goto` statement this way.

## Variables in Landmark
Since we have already looked at the types in Landmark, before looking at classes, it is necessary to look at variables. In Landmark, when you want to declare a variable, 
you specify the identifier first, follow that up with a colon and then its type. Something like `var: int = 0;`. That previous Landmark statement declares an integer with the name `var` and initializes it with a value of `0`. The real reason 
I wanted to talk about variables in Landmark is that in Landmark you can also declare a constant in a way pretty equivalent to the **const**ant expressions in most C family languages. However here, in Landmark, we use the `ro` keyword which is short for **read-only**. Which means that if you do something like this:
```lmk
ro i: int = 31;

internal function main(args: array<string>, env: Environment) {
	// This would fail to compile because you are trying to overwrite the value of a
	// read-only variable.
	i = 11;
}
```
In Landmark, there is a **null literal** which can be assigned to a variable of any type and its value is `void`. I used such a weird name to remind you that it is empty. It holds no value, has no meaning, and is pretty much an empty shell in 
itself. If you try to do anything with a NULL object, you would be greeted with an `IllegalDereferenceError`. Which is fancy shmancy talk for, "Oi, that cup is empty innit? So why the 'ell are you trying to drink from it when you should be pouring me a cup into it?" The Landmark compiler has a really bad attitude, right? I wonder 
who he got it from.


## Classes in Landmark
In Landmark we support not only structural programming but OOP. The reason is that my philosophy is that a perfect multipurpose programming language should mix the best 
traits of these paradigms and try to eliminate their flaws. I tried to do that with Landmark so let's wait and see when I develop the a native bridge that would convert the intermediate code the compiler generates to machine code. Then we'll 
know how practical Landmark really is. 

Moving forward, in case you don't know, OOP is the paradigm of programming that gives more priority to content that the means. It uses fundamental units called objects combined with a "Top to Bottom" approach when logically designing a program. 
Technically, all variables in Landmark are treated like objects and there a simple reason for this. Most times in real life a OOP approach when done correctly does a more efficient and scalable job. However, there are some scenarios in which structural programming would trump even harder. For that reason, it is still 
possible to write structurally oriented programs in Landmark. Now, in this chapter we are talking about classes in Landmark so I'll try to stay on track. 

In Landmark, when deciding our OOP approach I decided to be different in a lot more ways than one but I think it is better to start by talking about the things that 
stayed the same. 

### Constructors in Landmark
In Landmark, when declaring a constructor, you use the `default` keyword and the inspiration behind that was very simple. Unlike most languages, in Landmark when you declare a variable without initializing it to a value, it would still be 
initialized with the **default** constructor. So I thought to myself, why not call all the constructors in the class `default`? The ending result was as is seen down there:
```lmk
class HelloWriter {
	greeting: string;

	default() => void; // Initialize this to null by default.

	default(greeting) { // This sets the value of greeting to whatever you pass here.
		print(greeting + "\n");
	}

	function getGreeting() : string => greeting;
}
```
In Landmark, when you want to create a **setter** function inside to set a value to one of its fields, all you really need to do is pass the name without any types. It can 
be put anywhere, even in the compiler. However, in Landmark, all fields must be declared at the top of the class. It is illegal to declare fields in-between function declarations or at the very bottom of the class. That in itself looks very strange, don't you think? 

Likewise, when you want to return the value of a given field, you use the arrow function `=>` operator. For now, this is the only thing the arrow function operator is good for. I hope to add more functionality later on like the 
**Lambda expressions** in Java ≥ 8. The constructor by the name default with the parameter `greeting` is a setter constructor that sets the value of the `greeting`
field for the object being initialized and then prints it. If you do not want to use this different semantic, you can still choose to use method bodies and the `this` operator the same way you would in Java or C++ for example. In the above snippet of Landmark code, we can replace the `default(greeting)` constructor with a
	
	```lmk
	default(greeting: string) {
		this.greeting = greeting;
		print(greeting + "\n");
	}
	```
And it would still serve the same end. In Landmark to initialize an object with the default constructor, which is the one with no parameters, you just specify the name and type. However, if you want to use another one, you would need to specify the 
name, type, and arguments for that constructor. To show this difference:
```lmk
_writer: HelloWriter; // This would call the default initializer for HelloWriter

// This calls the other constructor in the HelloWriter class.
__writer: HelloWriter = HelloWriter("Hello from a Landmark Class!");
```

### Scoping in classes

In Landmark, there are 3 levels of scope in a class: `public`, `exclusive`, and `classified`.

- The `public` scope in Landmark means that the object is directly visible from all classes outside of it. When you specify this level of access to a field or function in a class, it means that the object or function would be directly visible outside the class. To give an example:

	```lmk
	__declared class HelloWriter {
		greeting: string;

		public default() => void;

		public default(greeting) {
			print(greeting);
		}

		public function greet() {
			print(greeting + "\n");
		}
	}
	```
	
	First, because of the `__declared` modifier added to the `HelloWriter` class, it automatically becomes something directly accessible from whatever namespace 
	which requires it even without importing with a name. Second, because we used the `public` modifier in its constructors, they would be exposed to all namespaces and their functions or classes as long as they include the namespace 
	HelloWriter comes from.

- The `classified` access level in a Landmark class is the direct equivalent of the **protected** access level a lot of other languages use. That means any field or class function marked as classified is only directly visible to the class that 
declared it and any other class that inherits from it. No namespace, and not even the one which created it can break this rule. In Landmark, there are 2 kinds of inheritance: fundamental inheritance and utility inheritance. For a class to be 
able to view anything its **super** class marked as `classified`, it must inherit fundamentally. I would talk more about this when I am talking about inheritance in Landmark.

- The `exclusive` access level in a Landmark class is the direct equivalent of the `private` access level a lot of other languages host. It means that no class or namespace, not even a fundamental subclass, is allowed to directly use the field or 
function declared as exclusive. Not even the namespace in which the class was created.

To consider the example below
```lmk
__declared class HelloWriter {
	exclusive greeting: string;
	classified greetType: string;

	public default() => void;

	public default(greeting) {
		greetType = "Regular";
	}

	public default(greeting, greetType);

	public function greet() {
		print(greeting + "\n");
	}

	public function getGreetingType() : string => greetType;
}

internal function main(args: array<string>, env: Environment) {
	writer: HelloWriter = HelloWriter("Hello World!");
	writer.greet(); // Prints Hello World!
	
	writer.getGreetingType(); // Would return Regular
	writer.greetType; // Would result in a compilation error just because its classified.
}
```

### So what's it with `attr`s?
Landmark takes a rather interesting approach to implementing static fields because it doesn't treat them like fields or class-static objects as with other languages. It treats them like shared attributes of the class and instances of the class. Yeah, 
it really IS as weird as it sounds in practice. However, once you get the hang of it, you'd wonder why it wasn't done sooner with other languages. But before moving forward, to access an attribute you use the `->` operator. Suppose you have a class as defined below:
```lmk
class SomeClass {
	exclusive attr size: int;

	default() {
		size = 0;
	}

	attr function growSize() {
		size++;
	}

	public function getSize() : int => size;
}

s1: SomeClass;

print(s1.getSize()); // Size would be 0.

// Grow the size of this thing a little bit
SomeClass->growSize();

// Size would print 1. So far nothing stands out from other programming languages. 
print(s1.getSize());

// Until this happens.
s1->growSize(); // This is still very valid.

// Prints 2. 
print(s1.getSize());
```
You see, in most programming languages I know, a class instance cannot access the static objects inside that class. However, in Landmark you wan. However, it does not work vice versa -- you cannot access fields of the class from the static
context of an attribute function. Fair enough, right? It would yet seem rather redundant because you could as well just access the static variable using the class name. However, the hidden bonus of treating static fields like class attributes of 
the class and its instances is what it implies during inheritance. I would not spoil it for you until then.

### Inheritance in Landmark
In Landmark, like I said earlier, there are 2 types of inheritance which are fundamental inheritance and utility inheritance. 


1. Fundamental inheritance in Landmark is the kind were all class methods, class fields, and class attributes are 
passed on to the inheritors for them to optionally override. If you remember from our previous section, an attribute in Landmark is a static property of a class be it `function` or object. In Landmark, any subclasses of a given class that 
fundamentally inherit from it would inherit all its `classified` and `public` attributes, fields, and methods except its constructors.

	To inherit from a class fundamentally, you use the `inherits` keyword. This keyword comes after the name of the class and before the name of the class you want to
	inherit from. In Landmark, a class can only inherit from one class at a time. Hence 
	the `inherits` keyword expects to see a single class' name. To reference members of the class you inherited from when you `override` them, you use the `that` 
	object reference.
	```lmk
	class BaseClass {
		classified attr lazy: string = "Tch";

		default() {
			printLine("From BaseClass");
		}

		classified function tch(): string {
			printLine(lazy);
		} 
	}

	class SomeClass inherits BaseClass {
		default() {
			printLine("From SomeClass");
			that(); // Call the constructor from the superclass
			that.tch(); // Calls the function from the superclass

			// Now call the function from this class
			tch();
		}

		override
		function tch() : string {
			print("Interesting");
		}
	}
	```

	In fundamental inheritance, when you attempt to access a property that is not found in the class you inherit from, we check the class that it inherits from. We do this on and on until we reach the `base` class where if it cannot be found, we say the 
	object has no such property. Let me give an illustration below because I know that sounded like mindless drivel:

	```lmk
	base class BaseClass {
		default() {
			print("Something was done.");
		}

		classified base function doSomething() {
			print("This would not happen.\n");
		}
	}

	class FirstClass inherits BaseClass {
		default() {
			print("This is what happens.\n");
		}
		
		override
		classified function doSomething() {
			print("Tch. It weynt and dawne somethaing eylse.\n");
		}
	}

	// This is also a very logical statement.
	class SomeClass inherits FirstClass {
		default() {
			base(); // would print "This is what happens"
			doSomething();  Would print "Tch. It went and done something else.\n"
		}
	}

	class AnotherClass inherits SomeClass {
		default() {
			base.doSomething(); // Would print Something was done because it requests the one from the base method directly.
		}
	}

	c1: AnotherClass; // would print Something was done.
	c1.doSomething(); // Would print Tch, it went and done something else.
	```

I would talk more about base classes later on though when we are looking at dynamic binding in Landmark though. For now, it is not yet a paramount focus.

2. Utility Inheritance in Landmark is a little bit different from fundamental inheritance. For starters, it uses the `uses` keyword which unlike the inherits keyword for fundamental inheritance, takes a list of classes as parameters. 
Utility inheritance in a Landmark program only provides access to the `classified` and `public` functions inside the classes it inherits from. This behavior was added because of lightweight and time-efficient inheritance which does not try to
dereference a train of classes to find something. In utility inheritance, if you try to reference a member of a class that is not there, it would ___only___ look at the classes you inherited from directly. No backtracking is done. It is also worth 
noting that whenever you want to reference a function from a class you use, you must use the `this` object reference because you are expected to override `all` functions that are flagged as `base` function.
Hence, for a class to be valid for inheritance as utility, it must be a base class. It is advised to make the class in question a *skeleton* class. A skeleton class is one which has no attributes, no fields, and nothing but _skeleton_ base functions, 
which if you guessed have no bodies, you guessed correctly. An example of a skeleton class is shown below:
	```lmk
	base class Skeleton {
		classified base function skeletalPrintF(format: string, args: array<any>) : int;
		classified base function skeletalPrintThing(thing: string);
	}
	```
	The reason you are advised to only inherit skeletal classes as utility is to minimize the overhead that is a result of having to `override` every single method inside.
	In the future, we might make it easier to declare a skeleton class by making a `skeleton` modifier or data type of some sort but for now, this remains like this and we trust you to use this type of inheritance as efficiently as
	possible.

	The funny thing about skeleton classes is that sometimes, they have no body. You see, the reason is simply because of reduced overhead -- since a skeleton class sometimes may need none. You just want it to serve as some kind of 
	reference type to all classes that may utilize it so a call to `instance_of` would return true. A program showing a valid utilization of a skeleton class is shown below:
	
	```lmk
	base class SkeletonClass {
		base function skeleton();
	}

	class Class {
		default() {
			print("Show me way, you no show. Nobody vex.")
		}
	}

	class SomeClass inherits Class uses(SkeletonClass) {
		override
		function skeleton() {
			print("Something");
		}
	}

	eh: SkeletonClass = SomeClass(); // A valid statement.
	eh.skeleton(); // Would print something. 
	```

### Accessing data in classes
That's 	all I really got to say about inheritance in Landmark classes. What if, you want no class to be able to inherit from the class? There is a way to do that in Landmark, the `locked` modifier. It takes a class as an argument at declaration and makes the affected class impossible to inherit from or utilize.

