# Sulfur++ Roadmap

## Completed Features

### Core Language
- Dynamic typing with support for `null`, `bool`, `int_64`, `float_64`, `complex_128`, `str`, `char`, `list`, `dict`, `set`, `fn`, `class`, `struct`, `ptr`
- FFI - C/C++ interop (`libc` `dlopen`, `dlsym`, `call`, `malloc/free`, memory read/write)
- Async/await with stackful coroutines (`ucontext`)
- Pipeline operator `|>`
- Single version system (`SFPP_VERSION_STRING`)
- Object.freeze() / Object.seal() (JavaScript-like behavior)
- REPL history and completion (readline/editline)

### Parser & Language Features
- Parser support for `->` return type notation in function signatures
- Struct/class declarations
- Lambda expressions with proper parameter types
- Member expressions (field name lookup via `structFieldNames`)
- New expressions (malloc allocation)
- Index expressions (array/list indexing via GEP)
- Pipeline expressions (`left |> right`)
- Null coalescing expressions (`left ?? right`)
- List literals `[a, b, c]`
- Dict literals `{"key": value}`
- Address-of `&` and dereference `*x`
- Delete expressions (`delete x`)
- Await expressions (async/await)
- Interface declarations (opaque struct)
- Export/Expose/Overwrite statements
- Try/catch/finally exception handling (setjmp/longjmp)
- Throw statements
- Match statement (pattern matching)
- `@jit` annotation on `FnDeclStmt`
- Full import resolution: relative, project-local, std/, packages/, scoped user/repo

### AOT / LLVM Compilation
- AOT compilation lowering for all major language features
- Lambda expressions (with proper parameter types)
- Module import resolution for AOT (linking imported module symbols)
- AOT optimizations (dead code elimination, constant folding, inline)
- `getLLVMType` extended for `str`, `list`, `any`, `fn`, `matrix` types
- `emitDeclarations` called before `emitAllFunctions`
- `@jit`-aware function filtering in `forwardDeclareAll` / `emitAllFunctions`
- FFI call expressions (`dlopen`/`dlsym` runtime binding for imported modules)
- Embedded support (Arduino/ESP32) — LLVM AOT source + crt0/linker scripts in `src/llvm/` (backend disabled: `USE_LLVM=OFF`)
- Cross-compilation to real boards (ESP-IDF, AVR-GCC, flashing) — not wired to the CLI yet

### CLI & Tooling
- Install/uninstall scripts for Linux/macOS/Windows (with PATH management)
- CLI flags: `--debug`, `--lang-constants`, `--tokens`, `--parse-only`, `--ast`, `--list-modules`, `--list-builtins`
  - Note: only `--debug` is implemented so far; the introspection flags are accepted but currently no-ops.
- Package manager (`sfpp -i` / `--install` / `--uninstall` / `--list-packages` / `--sync`)
- Scoped package structure (`.sfpp/packages/<user>/<repo>/`)
- Package manager dependency resolution + lockfile (`sfpp-lock.toml`, `--sync`, auto-update `sfpp-project.toml`)

### Standard Library
- `std/io`: File system and terminal I/O
- `std/sys`: System hardware, network, and OS process management
- `std/builtin`: Core language builtins, time, and math utilities
- `std/collections`: Utilities for lists, dicts, and sets
- `std/math`: Advanced mathematical operations, complex constructors, `map`/`clamp`/`lerp`/`degrees`/`radians`
- `std/matrix`: Linear algebra engine
- `std/string`: String manipulation
- `std/json`: JSON parsing and serialization
- `std/time`: High-resolution timing, `sleep`/`sleepMs`/`Stopwatch`
- `std/hal`: Hardware Abstraction Layer — `GPIO`, `PinMode`, `State`, `I2C`, `SPI`, `UART`, `PWM` (simulated on host, real on embedded)
- `std/task`: Lightweight cooperative scheduler (`after`/`every`/`loop`/`clear`)
- `std/bit`: Bitwise / register toolkit (`and`/`or`/`xor`/`not`/`shiftLeft`/`shiftRight`/`mask`/`setBit`/`clearBit`/`testBit`)
- Language: Python-like named arguments + default parameters (`fn f(a, b = 10, c = 20)`, `f(b: 5, a: 1)`)

## Incomplete / Remaining Work

### Core Language
- Full closure support for lambda captures (captures from enclosing scope)

### Tooling & Infrastructure
- Build verification (compile and test all changes)
- Test suite for AOT features
- User documentation for new features

### Embedded Targets
- Linker scripts for ESP32/AVR embedded targets (`esp32.ld`)
- Startup code (`crt0`) for embedded targets
- Auto-detect serial port for flashing

## Proposed / Not yet scheduled

These are strategic differentiators for Sulfur++ (the "Python ease + C++ speed" pitch).
They are not part of the current std-library work.

### Hybrid Execution Mode (Interpreted + AOT)
- Dev/debug builds run Interpreted + JIT for an instant feedback loop (no build wait).
- Deploy builds compile to a small, standalone AOT native binary (LLVM/`@jit` / AOT path).

### Native Embedded Device REPL & Live-Reloading
- Because Sulfur++ is interpreted, push code to ESP32/Arduino over Serial/WiFi and hot-reload
  in milliseconds without re-flashing the firmware (vs. 10-30s full reflash in C++).

### Direct C++ Interop (Zero-Boilerplate)
- Let the interpreter read and call C++ functions / `.h` headers directly (no CTypes/Cython glue).

### Built-In Battery-Included Package Manager
- `sulfur install <package>` like `pip` / `npm`; resolves and links interpreted/JIT libraries
  without hand-written CMake/Makefiles.
