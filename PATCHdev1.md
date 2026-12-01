# PATCH dev1 — Embedded `/emulated/sfpp/` Resource System, `sfpp --init` Refactor & REPL Improvements

## Summary
Replaced the hardcoded C++ prompt sequence in `sfpp --init` with an executable Sulfur++ script (`/emulated/sfpp/run-init.sfpp`) embedded in the binary. The init script writes 6 config values to VFS; C++ reads them and creates the physical project files.

Also significantly improved the REPL:
- Auto-prints expression results (like Python/JS REPL)
- Multi-line input support with continuation prompts (`... `)
- Proper bracket/paren/brace tracking for multi-line statements
- Fixed use-after-free in function/class method bodies (FunctionValue now owns its body via shared_ptr)

## Changes

### New / Modified Files
- **`cmake/generate_embedded.cmake`** — rewritten generator producing valid C++ header (`sfpp::embedded::Resource` struct + `resource_table[]`) with absolute paths, byte arrays, and length constants. Fixed CMake syntax errors.
- **`CMakeLists.txt`** — added `embedded_resources` custom target, `sulfur` library dependency, and `generated/` include directory.
- **`include/interpreter.hpp`** — added VFS members (`virtualFiles_`, `embeddedVirtualFiles_`) and public API (`registerVirtualFile`, `readVirtualFile`, `writeVirtualFile`, `listVirtualFiles`); added `<optional>` include; declared `~Interpreter()`.
- **`src/core/interpreter.cpp`** — VFS implementation: constructor initializes from `sfpp::embedded::resource_table`; `isEmulatedSfppPath()` helper; `execImport` checks VFS before filesystem; `run()` skips `std::filesystem::absolute` for VFS paths; all IO builtins (`io_readfile`, `io_writefile`, `io_appendfile`, `io_fileexists`, `io_deletefile`, `io_readlines`, `io_writelines`, `io_listdir`, `io_isdir`, `io_isfile`, `io_mkdir`) route `/emulated/sfpp/` through VFS; added `Terminal.In` `readLine`/`read` dispatch for Dict with `__stream__ == "<Terminal.In>"`.
- **`src/core/interpreter.cpp`** — added `getExecutableDir()` (Linux `readlink /proc/self/exe`, Windows `GetModuleFileNameA`) and exe-relative `<exeDir>/std/` search path in `execImport` so `import std/io` resolves when running from arbitrary cwd.
- **`src/core/interpreter.cpp`** — added `evalREPLExpr` for REPL expression evaluation with ReturnSignal handling.
- **`include/ast.hpp`** — `StmtPtr` changed from `std::unique_ptr<Stmt>` to `std::shared_ptr<Stmt>`, so closures can share their body with the AST instead of stealing it.
- **`include/gc.hpp`** — added `clearRootTracer()`.
- **`src/core/interpreter.cpp`** — `Interpreter` destructor calls `gc_.clearRootTracer()` to prevent use-after-free at program exit (singleton GC destructor invoking dangling lambda).
- **`include/value.hpp`** — `FunctionValue::body` changed from `void*` to `std::shared_ptr<Stmt>`; added forward declaration for `Stmt`.
- **`resources/emulated/sfpp/run-init.sfpp`** — rewritten to use non-deprecated `Terminal.Out(...)` multi-arg API; prompts for 6 config values and writes them to VFS.
- **`src/tools/combust.cpp`** — `runInit()` executes embedded script, reads VFS config, creates physical project: `sulfur.toml`, `src/main.sfpp`, `tests/test_basic.sfpp`, `.gitignore`, `.sfpp.json`, optional `git init "<path>"`. Templates updated to `Terminal.Out(...)`.
- **`src/tools/combust.cpp`** — `runREPL()` rewritten: multi-line input with bracket tracking (string/char-literal and `//`-comment aware), continuation prompts, auto-print of last expression result, and semicolon is optional for a single-line entry.
- **`src/tools/sfpm.cpp`** — `initProject()` updated to match: same files + `.gitignore`/`.sfpp.json`, new `Terminal.Out(...)` API.
- **`src/core/interpreter.cpp`** — `io_writefile`/`io_appendfile` now perform real disk I/O for non-VFS paths (they previously always threw "Virtual filesystem only supports /emulated/sfpp/ paths").
- **`src/core/interpreter.cpp`** — `ffi_sizeof` accepts `int64`/`int64_t`/`long`, `uint*`, `uint64_t` (previously only `int`/`int32`/`int16`/`int8`/`float*`/`ptr`/`bool`).
- **`src/core/interpreter.cpp`** — `Terminal.Out(...)`/`Err(...)`/`Warn(...)` return `null` (they leaked the internal stream marker string as their value).
- **`src/core/interpreter.cpp`** — base64 encode/decode use an unsigned accumulator (was signed left-shift overflow, undefined behavior flagged by UBSan on real inputs).
- **`src/tools/compiler.cpp`** — `--compile` embeds an rpath for `libsulfur.so`, so the emitted binary actually runs instead of failing with "cannot open shared object file".
- **`tests/31_closure_lifetime.sfpp`** — new test: fn/class/lambda bodies outliving their declaring statement (block exit, loop re-execution, returned closure).
- **`include/ast.hpp`** — `FnDeclStmt` gained `isConstructor`/`ownerClass`; `ClassDeclStmt` gained `superClass` and `lifecycle`; new `LifecycleHook` and `StructLitExpr` nodes.
- **`src/core/parser.cpp`** — `parseClassDecl` rewritten: typed field declarations (`str name;`, `static int_64 N = 0;`) are now parsed before the bare-identifier branch (they were being misread as a field named `str`); `+N>method;` / `~N>method;` lifecycle hooks parsed into `ClassDeclStmt::lifecycle`; heritage list split into superclass + interfaces. `parseStaticDecl` accepts the `static` modifier. Struct literals (`Point { x: 10, y: 20 }`) parsed in `parsePostfix`, guarded on `ident :` so blocks are unaffected.
- **`src/core/interpreter.cpp`** — new `instantiateClass()` shared by `new C(...)` and `C(...)`: copies field defaults (including inherited ones) into the instance environment, resolves the constructor under the class name, and runs `+N>` hooks ascending. Constructor lookup uses `has()` rather than `hasLocal()` — the function lives in the class environment (the instance's parent), and the old `has()` version wrongly matched the class definition itself for classes without a constructor.
- **`src/core/interpreter.cpp`** — `seq init(...)` is registered as the constructor (under the class name) in addition to `seq ClassName(...)`; `callMethodNamed`/`evalCall`/`evalMember` now walk the inheritance chain so inherited methods work and can be overridden.
- **`include/environment.hpp`** — added `Environment::lookupLocal` (virtual) and `MethodScope`, so an inherited method resolves instance fields before its declaring class's field defaults.
- **`src/core/interpreter.cpp`** — destructor path runs `~N>` hooks descending, then `seq ~ClassName()`, and only falls back to `cleanup`/`destroy`/`destructor` when neither ran (previously `cleanup` was also invoked after `~Class`, causing a double cleanup).
- **`src/core/semantic/analyzer.cpp`**, **`src/core/ir/ast_lower.cpp`** — constructor spelling and class heritage accounted for in semantic analysis and IR lowering.
- **`src/core/value.cpp`**, **`include/value.hpp`** — `ClassDef` gained `base`, `ctorHooks`, `dtorHooks`; GC tracing follows the base link.
- **`docs/language_reference.md`**, **`docs/CLASSES.md`** — documented `seq init(...)`, inheritance, lifecycle hooks, and struct literals to match the implementation.
- **`tests/32_oop_init_inheritance.sfpp`** — new test: init/ClassName constructors, typed fields, constructor-less classes, inheritance + override + inherited `this`, interfaces, struct literals, lifecycle ordering, single destructor invocation.

### Bug Fixes
- Fixed `execImport` path doubling bug (`<exeDir>/std/std/io.sfpp` → `<exeDir>/std/io.sfpp`).
- Fixed stack-smashing crash at exit: GC singleton destructor called root-tracer lambda after stack-allocated `Interpreter` destruction.
- Fixed use-after-free in function/class method bodies: `FunctionValue` now holds a `shared_ptr` to its body.
- Fixed `seq` declarations inside a loop body only working on the first iteration (an earlier fix moved the body out of the AST, leaving the AST node empty on re-execution).
- Fixed `seq init(...)` never being called: instantiation looked for a method named after the class, so `init` was registered but unreachable.
- Fixed classes with no constructor failing with "'X' is not a method" — the constructor check walked parent scopes and matched the class definition itself.
- Fixed typed field declarations (`str name;`) being parsed as a field named `str`.
- Fixed `class Derived : Base` producing no inheritance: the heritage list was stored as interfaces and never resolved.
- Fixed `+N>`/`~N>` lifecycle declarations being silently skipped (the lexer helper existed but was never called).
- Fixed `cleanup` running on top of an explicit `~ClassName()` destructor (double cleanup).

## Validation
- `sfpp --init` (defaults, custom name, idempotency) — all pass, exit 0.
- Generated project runs: `Hello from sulfur_project!`
- REPL: expressions auto-print, multi-line functions/classes work, variables persist across lines, semicolons optional.
- `sfpm init` works correctly.
- `ctest`: 36/36 pass.
- Full `tests/` and `examples/` sweep rebuilt with `-fsanitize=address,undefined`: no ASan or UBSan reports.

## Scope
- VFS: only `/emulated/sfpp/` namespace; standard library (`std/`) runs outside VFS.
- Embedding: custom CMake script, no `xxd` dependency.
- Physical creation: C++ handles mkdir, file writing, `.git init` after reading config from VFS.
- REPL: semicolons optional per entry (the parser still requires them in files); last expression auto-printed.
- OOP: `seq init(...)` / `seq ClassName(...)` constructors, single inheritance with method override, typed and untyped field declarations, `static`-prefixed members, `+N>`/`~N>` lifecycle hooks, struct literals.
- Not implemented: multiple inheritance (the parser accepts a heritage list but only the first class entry is used as a base), access modifiers (`pub`/`private`/`protected` are documented but have no syntax or enforcement).