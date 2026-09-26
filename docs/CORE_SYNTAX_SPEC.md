# Sulfur++ Core Syntax Specification (CORE_SYNTAX_SPEC.md)

**Specification Version:** 0.1-CORE  
**Status:** Frozen Core Syntax Specification & Lexical Foundation  
**Target:** Compiler Frontend (Lexer, Parser & AST Builder)

---

## 41. Lexical Syntax
* **Identifier**: `[a-zA-Z_][a-zA-Z0-9_]*`
* **Keyword**: Fixed reserved words (see Section 42).
* **Literals**: Integer (`10`), Float (`3.14`), String (`"text"`), Char (`'A'`), Bool (`true`/`false`), Null (`null`).
* **Operators & Delimiters**: `+`, `-`, `*`, `/`, `%`, `==`, `!=`, `<`, `>`, `<=`, `>=`, `&&`, `||`, `!`, `??`, `?:`, `|=>`, `->`, `=`, `+=`, `-=`, `*=`, `/=`, `(`, `)`, `{`, `}`, `[`, `]`, `:`, `;`, `,`, `.`.
* **Comments**: Single-line `//`, Multi-line `/* */`, Docstrings `///`.
* **Whitespace & Newline**: Spaces, tabs, and newline characters act as token boundaries.

---

## 42. Keywords
Official core keywords:
```text
dyn       seq       const         return    if        else    
for       while     break     continue  match     case      class     
struct    enum      interface trait     import    from      as        
export    public    private   protected static    async     await     
yield     try       catch     finally   throw     true      false     
null
```

---

## 43. Variable Declaration
* Immutables (`let`), Mutables (`var`), Constants (`const`).
* Explicit type annotation: `let name: String = "Sulfur"`
* Type inference: `let age = 20`

---

## 44. Function Grammar
```sfpp
seq add(a: Int, b: Int) -> Int {
    return a + b
}

seq greet(name: String = "User") {
}

seq sum(...numbers: Int) {
}
```

---

## 45. Expression Grammar
* Literals, identifiers, function calls, binary/unary expressions, assignments, conditional expressions, collection literals, lambda expressions.
```sfpp
dyn result = (10 + 20) * 2
```

---

## 46. Operator Precedence Table (Highest to Lowest)
1. `()` `[]` `.`
2. `**`
3. `!` `~` `-` (Unary)
4. `*` `/` `%`
5. `+` `-`
6. `<` `<=` `>` `>=`
7. `==` `!=`
8. `&&`
9. `||`
10. `??`
11. `?:`
12. `=` `+=` `-=` `*=` `/=`

---

## 47. Block Syntax
```sfpp
if condition {
    statement
}

seq main() {
    statement
}

class User {
    field: String
}
```

---

## 48. Collection Syntax
```sfpp
dyn numbers = [1, 2, 3, 4]
dyn user = { "name": "Lutfi", "age": 20 }
dyn point = (10, 20)
dyn values = {1, 2, 3}
```

---

## 49. Indexing & Property Access
```sfpp
numbers[0]
numbers[1:4]
user.name
user.greet()
```

---

## 50. Control Flow Grammar
```sfpp
if condition {
} else if condition {
} else {
}

for item in items {
}

for i in 0..10 {
}

while condition {
}
```

---

## 51. Match System
```sfpp
match value {
    case 1 {
    }
    case 2 {
    }
    case _ {
    }
}

match age {
    case x if x >= 18 {
    }
    case _ {
    }
}
```

---

## 52. Error Handling
```sfpp
try {
    risky_operation()
} catch error {
    print(error)
} finally {
    cleanup()
}

throw Error("Something went wrong")
```

---

## 53. Module System
```sfpp
module user

import math
from math import sqrt
import mathematics as math

export seq calculate() {
}
```

---

## 54. Class System
```sfpp
class User {
    name: String
    age: Int

    seq init(name: String, age: Int) {
        self.name = name
        self.age = age
    }

    seq greet() {
        print(self.name)
    }
}
```

---

## 55. Inheritance & Interfaces
```sfpp
class Admin extends User {
}

interface Printable {
    seq print()
}

class User implements Printable {
    seq print() {
    }
}
```

---

## 56. Struct & Enum
```sfpp
struct User {
    name: String
    age: Int
}

enum Status {
    Active
    Inactive
    Pending
}
```

---

## 57. Generics
```sfpp
seq identity<T>(value: T) -> T {
    return value
}

List<User> users
```

---

## 58. Async/Await
```sfpp
async seq fetch_data() -> Data {
    dyn data = await fetch()
    return data
}
```

---

## 59. Lambda Expressions
```sfpp
dyn add = seq(a, b) => a + b
dyn square = (x) => x * x
```

---

## 60. Generators & Yield
```sfpp
seq numbers() {
    yield 1
    yield 2
    yield 3
}
```

---

## 61. Decorators / Attributes
```sfpp
@deprecated
seq old_function() {
}

@test
seq test_add() {
}
```

---

## 62. Visibility Modifiers
```sfpp
public seq greet() {
}

private seq calculate() {
}

protected seq internal() {
}
```

---

## 63. Comments Syntax
```sfpp
// Single-line comment

/*
    Multi-line comment
*/

/// Documentation comment for functions/types.
```

---

## 64. Main Entry Point
Official entry point:
```sfpp
seq main() {
    print("Hello, Sulfur++")
}
```

---

## 65. Standard Built-ins
Minimal global built-ins:
`print()`, `input()`, `len()`, `range()`, `type()`, `str()`, `int()`, `float()`, `bool()`.

---

## 66. Program Structure
```
module
│
├── imports
├── constants
├── types
├── structs
├── enums
├── classes
├── functions
└── main()
```

---

## 67. Next Stage: EBNF Grammar v0.1 & Implementation Pipeline
With this core syntax finalized, the language transition follows:
`Syntax Specification → EBNF Grammar v0.1 → Lexer → Token → Parser → AST → Semantic Analyzer → Type Checker → Interpreter/Compiler → Runtime → Standard Library → CLI → Package Manager → Testing`.
