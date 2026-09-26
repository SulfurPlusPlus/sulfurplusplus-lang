todo:

- [x] FFI - C/C++ interop (libc dlopen, dlsym, call, malloc/free, mem read/write)
- [x] Async/await with stackful coroutines (ucontext)
- [x] Pipeline operator `|>`
- [x] Single version system (SFPP_VERSION_STRING)
- [x] Install/uninstall scripts for Linux/macOS/Windows (with PATH management)
- [x] CLI flags: --debug, --lang-constants, --tokens, --parse-only, --ast, --list-modules, --list-builtins
- [x] Object.freeze() / Object.seal() (like JavaScript)
- [x] Embedded support (Arduino/ESP32) - LLVM AOT to object files
- [x] Package manager (sfpp -i / --install / --uninstall / --list-packages / --sync)
- [x] Parser: support `->` return type notation in function signatures
- [x] Package manager: dependency resolution + lockfile (sfpp-lock.toml, --sync, auto-update sfpp-project.toml)
- [x] Scoped package structure (.sfpp/packages/<user>/<repo>/)
- [x] Import resolution: relative, project-local, std/, packages/, scoped user/repo
- [x] AOT: lower more language features (class/struct, closures, modules, FFI)
  - [x] Struct/class declarations (emitStructDecl, emitClassDecl)
  - [x] Lambda expressions (with proper parameter types)
  - [x] Member expressions (proper field name lookup via structFieldNames)
  - [x] New expressions (malloc allocation)
  - [x] Import statements (declareModuleFunctions with std module support)
  - [x] Index expressions (array/list indexing via GEP)
  - [x] Pipeline expressions (left |> right)
  - [x] Null coalescing expressions (left ?? right)
  - [x] List literals [a, b, c]
  - [x] Dict literals {"key": value}
  - [x] Address-of & dereference (&x / *x)
  - [x] Delete expressions (delete x)
  - [x] Await expressions (async/await)
  - [x] Interface declarations (opaque struct)
  - [x] Export/Expose/Overwrite statements
  - [x] Try/catch/finally exception handling (setjmp/longjmp)
  - [x] Throw statements
  - [x] Match statement (pattern matching)
  - [x] @jit annotation on FnDeclStmt (isJIT field)
  - [x] Common FFI declarations (dlopen, dlsym, malloc, free, etc.)
  - [x] getLLVMType extended for str/list/any/fn/matrix types
  - [x] emitDeclarations called before emitAllFunctions
  - [x] @jit-aware function filtering in forwardDeclareAll/emitAllFunctions
  - [x] FFI call expressions (dlopen/dlsym runtime binding for imported modules)
  - [x] Module import resolution for AOT (linking imported module symbols)
  - [x] AOT optimizations (dead code elimination, constant folding, inline)
  - [ ] Full closure support for lambda captures (captures from enclosing scope)
- [x] REPL history and completion (readline/editline)
- [x] Cross-compilation to real boards (ESP-IDF, AVR-GCC, flashing)

### Remaining work:
- [ ] Build verification (compile and test all changes)
- [ ] Test suite for AOT features
- [ ] User documentation for new features
- [ ] Linker scripts for ESP32/AVR embedded targets (esp32.ld)
- [ ] Startup code (crt0) for embedded targets
- [ ] Auto-detect serial port for flashing
- [ ] Full closure support for lambda captures

.-------.
|  o o  |  Sulfur Cube:
'-------'  Ready to compile your code!
thats the mascot, ik its bad
last ses: kilo -s ses_066341518ffegM353T6OdzxSGp
