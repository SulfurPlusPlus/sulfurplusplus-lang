# Memory Safety & Lifetime Specification

## Overview

Sulfur++ uses a **hybrid memory model**: the language spec describes a
generational tri-color mark-sweep GC, but the current implementation realizes
scope-based lifetimes through C++ `shared_ptr` reference counting (RAII).
This document reconciles the two views and specifies the rules developers
should follow.

---

## 1. Actual Runtime Model (Implementation)

### 1.1 Ownership via `shared_ptr`

All heap-allocated values in Sulfur++ are backed by C++
`std::shared_ptr` (see `include/value.hpp`).  The `Value` tagged-union holds
either a primitive (stored inline) or a `shared_ptr<Buffer>` /
`shared_ptr<List>` / `shared_ptr<Dict>` / `shared_ptr<ClassInstance>`.

When the **last** `shared_ptr` owning an object dies, the destructor chain
fires automatically — this is the de-facto garbage collector.

### 1.2 Scope-Environment Cleanup

Every block (`seq main() { ... }`, `if`, `while`, `for`, `defer`) creates a
new `Environment` (see `include/environment.hpp:12`).  The `Environment`
owns a map of `VarEntry { ValuePtr value; bool mutable_ }`.

When a block exits (normally or via exception):

1. **`defer` blocks run** in LIFO order (`interpreter.cpp:489-516`).
2. The `Environment`'s `shared_ptr` ref-count drops; when it reaches zero,
   all `VarEntry` values are released.
3. If a released `ValuePtr` holds the last reference to a heap object,
   that object's destructor fires.

```
seq main() {
    dyn data = [1, 2, 3];       // Environment.env → [list object]
}                               // block exits → Environment destroyed
                                //   → list object ref-count → 0
                                //   → list freed (no GC needed)
```

### 1.3 Class Instance Destructor Ordering

Class instances support ordered destructors via `~N>method` syntax
(`ast.hpp:234`, `interpreter.cpp:2506`):

```sfpp
class Sensor {
    fd;                       // file descriptor handle

    +1>init;                  // constructor order
    ~1>cleanup;               // destructor order (reverse)

    seq init() {
        this.fd = iot_gpio_init();
    }
    seq cleanup() {
        iot_gpio_close(this.fd);
    }
}
```

If no `~N>` order is declared, the interpreter falls back to calling
`cleanup`, `destroy`, or `destructor` methods in that order.

### 1.4 `defer` — Explicit Scope-Exit Cleanup

The `defer` keyword runs a block when the current scope exits, regardless
of how (normal return, early return, or exception):

```sfpp
seq processFile(path) {
    str f = fs.read(path);
    defer { fs.write(path + ".bak", f); }
    // ... processing that might throw ...
}  // defer fires here
```

---

## 2. Ownership Rules (Developer Guide)

### Rule 1: Primitives are copied, not shared
```
int a = 42;
int b = a;       // b is a copy — mutating b does not affect a
b = 100;         // a is still 42
```

### Rule 2: Collections & objects are shared by reference
```
dyn listA = [1, 2, 3];
dyn listB = listA;        // listB references the SAME list object
listB.push(4);
assert(listA.length() == 4, "listA affected by listB mutation");
```

### Rule 3: No manual `free`/`delete` (except `ptr` in `unsafe`)
- `list`, `dict`, `set`, class instances → automatic cleanup when last ref dies.
- `ptr<T>` raw pointers → only `delete` is allowed (inside `unsafe` block).
  The developer is responsible for avoiding double-free and leaks.

### Rule 4: `dyn` variables retain type `any`
```
dyn x = 42;               // type: any (not int_64)
x = "hello";              // OK — runtime type changes from int to str
x = [1, 2, 3];            // OK — runtime type changes to list
```
The semantic analyzer marks `dyn`-declared variables as `any` (see
`analyzer.cpp:125`).  Any assignment type-checks against `any`, which
`TypeChecker::checkAssignment` allows unconditionally
(`type_checker.cpp:101`).

### Rule 5: `defer` is scope-bound
Deferred blocks execute when the **lexical** scope exits.  They cannot
outlive the scope in which they were declared.

---

## 3. Spec vs Implementation Gap

| Spec chapter | Spec describes | Implementation provides | Notes |
|---|---|---|---|
| §306 | Generational tri-color mark-sweep GC | `shared_ptr` ref-counting + RAII | Spec is aspirational; current impl is leak-free for non-cyclic graphs |
| §307 | 16-byte object header | No header (C++ object layout) | `shared_ptr` control block serves as metadata |
| §308 | Nursery / Old Gen | No generational split | All objects are tracked equally |
| §310 | GC roots: stack + globals | Environment vars + globals | Semantics match |
| §315 | Weak references (`weak_ref<T>`) | Not implemented | Planned for GC integration |
| §320 | Finalizers (`~drop`) | `~N>method` + fallback `cleanup`/`destroy`/`destructor` | Partial — no finalizer queue |

### Recommendation
The `shared_ptr` model is sufficient for the vast majority of embedded and
scripting use cases.  For long-running server processes, a full GC (§306)
should be implemented to handle cyclic reference graphs (e.g., self-referential
dicts).  Until then, avoid creating reference cycles:

```sfpp
// ANTI-PATTERN: creates a reference cycle
class Node { next; prev; }
dyn a = new Node();
dyn b = new Node();
a.next = b;
b.prev = a;   // cycle — refcount never reaches 0
```

---

## 4. Memory Model Compliance Checklist

| Feature | Status |
|---|---|
| Primitives on stack | ✅ |
| Heap objects via `shared_ptr` | ✅ |
| Scope-based cleanup (RAII) | ✅ |
| `defer` blocks (LIFO on scope exit) | ✅ |
| Class destructor ordering (`~N>`) | ✅ |
| Cyclic reference detection | ❌ (planned GC) |
| Weak references | ❌ (planned GC) |
| Finalizer queue | ❌ (LIFO fallback only) |
