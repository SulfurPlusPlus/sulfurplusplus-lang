todo:

- [x] FFI - C/C++ interop (libc dlopen, dlsym, call, malloc/free, mem read/write)
- [x] Async/await with stackful coroutines (ucontext)
- [x] Pipeline operator `|>`
- [x] Single version system (SFPP_VERSION_STRING)
- [x] Install/uninstall scripts for Linux/macOS/Windows (with PATH management)
- [~] CLI flags: `--debug` implemented; `--lang-constants`, `--tokens`, `--parse-only`, `--ast`, `--list-modules`, `--list-builtins` are accepted but not implemented
- [x] Object.freeze() / Object.seal() (like JavaScript)
- [x] Embedded support (Arduino/ESP32) — LLVM AOT source + crt0/linker scripts in `src/llvm/` (backend disabled by default; not wired to the CLI yet)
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
  - [ ] Full closure support for lambda captures in the LLVM AOT path (interpreter closures work)
- [x] REPL history and completion (readline/editline)
- [~] Cross-compilation to real boards (ESP-IDF, AVR-GCC, flashing) — linker scripts/crt0 exist, CLI/flashing not wired

### Remaining work:
- [x] Build verification (build + `ctest`: 41/41 pass)
- [x] Test suite for the `--compile` pipeline (`tests/aot_test.sh`, registered in CTest as `native_compile_pipeline`)
- [x] User documentation for new features (`docs/LSP.md`, `docs/CLASSES.md`, `docs/MIGRATION_GUIDE.md`, etc.)
- [x] Linker scripts for ESP32/AVR embedded targets (`src/llvm/esp32.ld`, `src/llvm/avr.ld`)
- [x] Startup code (crt0) for embedded targets (`src/llvm/esp32_crt0.S`, `src/llvm/avr_crt0.S`)
- [ ] Wire the LLVM AOT backend to the CLI (`USE_LLVM` is forced OFF; no `--aot` flag)
- [ ] Auto-detect serial port for flashing

.-------.
|  o o  |  Sulfur Cube:
'-------'  Ready to compile your code!
thats the mascot, ik its bad
last ses: kilo -s ses_066341518ffegM353T6OdzxSGp
