# PATCH dev1 — Embedded `/emulated/sfpp/` Resource System & `sfpp --init` Refactor

## Summary
Replaced the hardcoded C++ prompt sequence in `sfpp --init` with an executable Sulfur++ script (`/emulated/sfpp/run-init.sfpp`) embedded in the binary. The init script writes 6 config values to VFS; C++ reads them and creates the physical project files.

## Changes

### New / Modified Files
- **`cmake/generate_embedded.cmake`** — rewritten generator producing valid C++ header (`sfpp::embedded::Resource` struct + `resource_table[]`) with absolute paths, byte arrays, and length constants. Fixed CMake syntax errors.
- **`CMakeLists.txt`** — added `embedded_resources` custom target, `sulfur` library dependency, and `generated/` include directory.
- **`include/interpreter.hpp`** — added VFS members (`virtualFiles_`, `embeddedVirtualFiles_`) and public API (`registerVirtualFile`, `readVirtualFile`, `writeVirtualFile`, `listVirtualFiles`); added `<optional>` include; declared `~Interpreter()`.
- **`src/core/interpreter.cpp`** — VFS implementation: constructor initializes from `sfpp::embedded::resource_table`; `isEmulatedSfppPath()` helper; `execImport` checks VFS before filesystem; `run()` skips `std::filesystem::absolute` for VFS paths; all IO builtins (`io_readfile`, `io_writefile`, `io_appendfile`, `io_fileexists`, `io_deletefile`, `io_readlines`, `io_writelines`, `io_listdir`, `io_isdir`, `io_isfile`, `io_mkdir`) route `/emulated/sfpp/` through VFS; added `Terminal.In` `readLine`/`read` dispatch for Dict with `__stream__ == "<Terminal.In>"`.
- **`src/core/interpreter.cpp`** — added `getExecutableDir()` (Linux `readlink /proc/self/exe`, Windows `GetModuleFileNameA`) and exe-relative `<exeDir>/std/` search path in `execImport` so `import std/io` resolves when running from arbitrary cwd.
- **`include/gc.hpp`** — added `clearRootTracer()`.
- **`src/core/interpreter.cpp`** — `Interpreter` destructor calls `gc_.clearRootTracer()` to prevent use-after-free at program exit (singleton GC destructor invoking dangling lambda).
- **`resources/emulated/sfpp/run-init.sfpp`** — rewritten to use non-deprecated `Terminal.Out(...)` multi-arg API; prompts for 6 config values and writes them to VFS.
- **`src/tools/combust.cpp`** — `runInit()` executes embedded script, reads VFS config, creates physical project: `sulfur.toml`, `src/main.sfpp`, `tests/test_basic.sfpp`, `.gitignore`, `.sfpp.json`, optional `git init "<path>"`. Templates updated to `Terminal.Out(...)`.
- **`src/tools/sfpm.cpp`** — `initProject()` updated to match: same files + `.gitignore`/`.sfpp.json`, new `Terminal.Out(...)` API.

### Bug Fixes
- Fixed `execImport` path doubling bug (`<exeDir>/std/std/io.sfpp` → `<exeDir>/std/io.sfpp`).
- Fixed stack-smashing crash at exit: GC singleton destructor called root-tracer lambda after stack-allocated `Interpreter` destruction.

## Validation
- `sfpp --init` (defaults, custom name, idempotency) — all pass, exit 0.
- Generated project runs: `Hello from sulfur_project!`
- 33/36 test scripts pass; 3 pre-existing failures unrelated to this work.

## Scope
- VFS: only `/emulated/sfpp/` namespace; standard library (`std/`) runs outside VFS.
- Embedding: custom CMake script, no `xxd` dependency.
- Physical creation: C++ handles mkdir, file writing, `.git init` after reading config from VFS.