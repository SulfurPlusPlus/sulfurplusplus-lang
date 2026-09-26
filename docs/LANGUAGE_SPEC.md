# Sulfur++ Official Language Specification (LANGUAGE_SPEC.md)

**Specification Version:** 1.0.0-OFFICIAL  
**Status:** Core Structural Specification  
**Philosophy:** *"Write Easy, Perform Fast"* — High-performance modern language for systems, data science, and developer toolchains.  
**Formal Grammar:** [**`docs/GRAMMAR.ebnf`**](file:///c:/Users/muham/OneDrive/Documents/NANXIAN/sulfurplusplus-lang/docs/GRAMMAR.ebnf) (EBNF Grammar v0.1)  
**Core Syntax Specification:** [**`docs/CORE_SYNTAX_SPEC.md`**](file:///c:/Users/muham/OneDrive/Documents/NANXIAN/sulfurplusplus-lang/docs/CORE_SYNTAX_SPEC.md) (Sections 41 - 67)  
**Full Lexer Specification:** [**`docs/LEXER_FULL_SPEC.md`**](file:///c:/Users/muham/OneDrive/Documents/NANXIAN/sulfurplusplus-lang/docs/LEXER_FULL_SPEC.md) (Sections 114 - 145)  
**Full AST Specification:** [**`docs/AST_FULL_SPEC.md`**](file:///c:/Users/muham/OneDrive/Documents/NANXIAN/sulfurplusplus-lang/docs/AST_FULL_SPEC.md) (Sections 146 - 185)  
**Full Parser Specification:** [**`docs/PARSER_FULL_SPEC.md`**](file:///c:/Users/muham/OneDrive/Documents/NANXIAN/sulfurplusplus-lang/docs/PARSER_FULL_SPEC.md) (Sections 186 - 228)  
**Semantic Analyzer Specification:** [**`docs/SEMANTIC_ANALYZER_SPEC.md`**](file:///c:/Users/muham/OneDrive/Documents/NANXIAN/sulfurplusplus-lang/docs/SEMANTIC_ANALYZER_SPEC.md) (Sections 229 - 242)

---

## 1. Basic Syntax
Indentation, comments, statements, expressions, identifiers, keywords, and literals.
```sfpp
// Single-line comment
/* Multi-line comment */

seq main() {
    print("Hello, Sulfur++");
}
```

## 2. Variables & Constants
Variable declarations, assignment, multiple assignments, constants, type annotations, and destructuring.
```sfpp
variable name: String = "Sulfur";
Int age = 20;Int counter = 0;const MAX_LIMIT: Int = 1000;

dyn (a, b) = (1, 2);
```

## 3. Data Types
Primitives, collections, enums, structs, objects, null, and byte arrays.
```sfpp
Int i = 42;Float f = 3.14;Bool b = true;String s = "Text";Null n = null;```

## 4. Operators
Arithmetic, assignment, comparison, logical, bitwise, inc/dec, membership, identity, range, null-coalescing, ternary.
```sfpp
dyn sum = a + b;dyn isValid = (age >= 18) && (status == true);dyn val = name ?? "Default";dyn result = isAdult ? "Yes" : "No";```

## 5. Control Flow
`if`, `else if`, `else`, `match`, `case`, conditional expressions.
```sfpp
if name == "Sulfur" {
    print("Hello");
} else if name == "Rust" {
    print("Fast");
} else {
    print("Welcome");
}
```

## 6. Loops
`for`, `while`, infinite loop, `break`, `continue`, `loop`.
```sfpp
for item in items {
    print(item);
}

while count < 10 {
    count += 1;
}
```

## 7. Functions
Declarations, parameters, arguments, returns, default params, named args, variadic, lambdas, recursion, generic functions.
```sfpp
seq add(a: Int, b: Int) -> Int {
    return a + b;
}

seq greet(name: String = "World") {
    print("Hello " + name);
}
```

## 8. Comprehensions
List, set, map comprehensions, generator expressions.
```sfpp
list squares = [x * x for x in items];dict evens = {x for x in items if x % 2 == 0};```

## 9. Strings
Literals, multiline, raw strings, interpolation, formatting, string operations.
```sfpp
str text = "Hello ${name}";dyn rawPath = r"C:\Sulfur\bin";let multi = """
Line 1
Line 2
""";
```

## 10. Collections
Array, list, tuple, set, map, stack, queue, iterators, generators.
```sfpp
List<Int> listData = [1, 2, 3];Map<String, Int> mapData = {"math": 90};Set<String> setData = {"A", "B"};```

## 11. Error & Exception Handling
`try`, `catch`, `finally`, `throw`, `raise`, custom exceptions, assertions, error types.
```sfpp
try {
    dyn file = open("data.txt");} catch error {
    print(error);
} finally {
    close();
}
```

## 12. Modules
`import`, `from`, `as`, module declarations, package declarations, exports, re-exports.
```sfpp
import std.io;
import std.math as math;
from std.http import Client;
```

## 13. Object-Oriented Programming
Classes, objects, constructors, destructors, properties, methods, inheritance, interfaces, polymorphism, traits.
```sfpp
class User {
    name: String;

    init(name: String) {
        self.name = name;
    }

    seq greet() {
        print("Hello " + self.name);
    }
}
```

## 14. Struct & Data Modeling
Struct fields, methods, constructors, immutable/mutable structs, data classes.
```sfpp
struct Point {
    x: Float;
    y: Float;
}

dyn p = Point { x: 10.0, y: 20.0 };```

## 15. Generics
Generic types, generic functions, type parameters, constraints, generic collections.
```sfpp
seq identity<T>(value: T) -> T {
    return value;
}
```

## 16. Type System
Static typing, dynamic typing, type inference, type aliases, union types, optional types.
```sfpp
type UserId = Int;
String name = null;
```

## 17. Scope
Global, local, function, block, module scope, closures, `global`, `nonlocal`.
```sfpp
seq outer() -> seq {
    int x = 10;    return || { return x + 1; };
}
```

## 18. Decorators / Attributes
Function decorators, class decorators, attribute annotations, metadata.
```sfpp
@inline
seq fastAdd(a: Int, b: Int) -> Int {
    return a + b;
}
```

## 19. Context Management
`with`, resource management, context managers, automatic cleanup.
```sfpp
with open("data.txt") as f {
    dyn content = f.read();}
```

## 20. Iterators & Generators
Iterator, generator, `yield`, `yield from`, lazy evaluation.
```sfpp
seq generator() {
    yield 1;
    yield 2;
}
```

## 21. Async Programming
`async`, `await`, async functions, async iterators, async generators, tasks, futures.
```sfpp
async seq fetchData(url: String) -> String {
    dyn res = await http.get(url);    return res;
}
```

## 22. Concurrency
Threading, processes, async tasks, channels, locks, mutex, semaphore.
```sfpp
spawn {
    process();
}
```

## 23. File & I/O
File open, read, write, append, binary I/O, stdin, stdout, stderr.
```sfpp
dyn content = io.readFile("config.json");io.stdout.write("Done\n");
```

## 24. Pattern Matching
`match`, `case`, wildcards, guards, destructuring patterns, type patterns.
```sfpp
match val {
    case 1 => print("One"),
    case 2 => print("Two"),
    case _ => print("Other")
}
```

## 25. Functional Programming
Lambda, map, filter, reduce, fold, zip, enumerate, higher-order functions.
```sfpp
dyn evens = filter(|x| x % 2 == 0, items);```

## 26. Memory Management
References, ownership, borrowing, garbage collection, smart pointers, manual memory management (`unsafe`).
```sfpp
unsafe {
    dyn p = alloc<Int>();    free(p);
}
```

## 27. Metaprogramming
Reflection, introspection, dynamic attributes, macros, code generation, runtime execution.
```sfpp
dyn hasField = hasattr(obj, "name");```

## 28. Attributes & Properties
Object attributes, static attributes, computed properties, getters, setters, visibility modifiers (`pub`, `private`).
```sfpp
pub class Account {
    pub name: String;
    private balance: Float;
}
```

## 29. Standard Library
Math, string, collections, filesystem, networking, HTTP, JSON, regex, date/time, cryptography, processes.
```sfpp
import std.math;
import std.json;
```

## 30. Package Management
Package declaration, dependency resolution, versioning, lockfile (`sfpp-lock.toml`), package registry.
```sfpp
// sfpp-project.toml
name = "myapp"
version = "1.0.0"
```

## 31. CLI
Command-line arguments, environment variables, exit codes, CLI parser, subcommands.
```sfpp
dyn args = sys.args();```

## 32. Testing
Unit testing, integration testing, assertions, test fixtures, mocking, benchmarking.
```sfpp
@test
seq testAdd() {
    assert(add(2, 3) == 5);
}
```

## 33. Documentation
Docstrings, API documentation, type documentation.
```sfpp
/// Computes the sum of two integers.
seq add(a: Int, b: Int) -> Int { return a + b; }
```

## 34. Compiler / Interpreter Features
Lexer, parser, AST, semantic analysis, type checker, IR, optimizer, code generator, runtime.
```
Source -> Lexer -> Parser -> AST -> Resolver -> LLVM IR -> Binary
```

## 35. Tooling
Formatter, linter, Language Server (LSP), REPL, debugger, package manager, build system.
```sfpp
combust script.sfpp --debug
```

## 36. Advanced Language Features
Closures, generators, coroutines, traits, interfaces, operator overloading, macros, compile-time evaluation.
```sfpp
comptime {
    const BUILD_TAG = "v1.0.0";
}
```

## 37. Security Features
Memory safety, type safety, sandboxing, secure random, cryptographic APIs, permission model, unsafe boundary.
```sfpp
unsafe {
    // Isolated raw pointer operations
}
```

## 38. Interoperability
C/C++ FFI, Rust FFI, Python interop, WebAssembly, native libraries.
```sfpp
extern "C" {
    seq printf(fmt: String, ...) -> Int;
}
```

## 39. Runtime
Runtime environment, memory manager, exception runtime, async runtime, thread runtime, module loader.
```sfpp
// Sulfur++ Engine Runtime Init
```

## 40. Language Specification
Lexical grammar, token spec, EBNF grammar, operator precedence, type system spec, runtime semantics, memory model.
```
Single Source of Truth: docs/GRAMMAR.ebnf
```
