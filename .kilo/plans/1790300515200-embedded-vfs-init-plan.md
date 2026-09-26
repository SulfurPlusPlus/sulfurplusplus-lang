# Plan: Embedded `/emulated/sfpp/` Resource System & Script-Driven `sfpp --init`

## Goal
Replace the hardcoded C++ init prompt sequence in `sfpp --init` with an executable Sulfur++ script embedded inside the binary. Introduce a virtual `/emulated/sfpp/` namespace so embedded resources are readable at runtime but do not exist on disk or in the project tree.

## Context & Constraints
- **PRD Source**: `prd.md` and `prd2.md` specify the feature requirements
- **Existing Plan**: `.kilo/plans/1784991705831-embedded-vfs-init-plan.md` provides task breakdown
- **Scope**: 
  - VFS only applies to `/emulated/sfpp/` namespace
  - Standard library (`std/`) runs outside VFS
  - Physical file creation (mkdir, .git init) stays in C++
  - Script only handles interactive prompts and returns config via VFS

## Architecture Decisions
1. **Embedding**: xxd-generated C arrays in `embedded_resources.hpp` (CMake step)
2. **VFS Path Prefix**: `/emulated/sfpp/`
3. **Read-Only**: Embedded resources are immutable at runtime
4. **Init Script**: `resources/emulated/sfpp/run-init.sfpp` drives interactive project creation
5. **Data Return**: Script writes results to virtual paths (e.g., `/emulated/sfpp/init-name`), C++ reads them back

## Tasks

### 1. Add Embedded Resource Build Step
- **File**: `CMakeLists.txt` + `cmake/generate_embedded.cmake`
- **Action**: 
  - Ensure `cmake/generate_embedded.cmake` is invoked before `sfpp` target
  - Generate `embedded_resources.hpp` from `resources/emulated/sfpp/**`
  - Include generated header in a source file linked into `sfpp` (e.g., `src/tools/combust.cpp` or new `src/core/embedded_resources.cpp`)

### 2. Add VFS to Interpreter Core
- **Files**: `include/interpreter.hpp`, `src/core/interpreter.cpp`
- **Action**:
  - Add `std::unordered_map<std::string, std::string> virtualFiles_;` member
  - Add `void registerVirtualFile(const std::string& path, const std::string& content);`
  - Add `std::optional<std::string> readVirtualFile(const std::string& path);` helper
  - Initialize VFS in `Interpreter` constructor with embedded arrays from `embedded_resources.hpp`
  - Path format: `/emulated/sfpp/run-init.sfpp` → key in map

### 3. Hook Import Resolution to VFS
- **File**: `src/core/interpreter.cpp` (`execImport` function, ~line 1043)
- **Action**:
  - Before filesystem lookup, check if `s.pkg` starts with `/emulated/sfpp/`
  - If yes, check `virtualFiles_` for the path
  - If found, read source from VFS, parse, and execute directly (bypass `std::ifstream`)
  - Return early with module exports

### 4. Hook File I/O Builtins to VFS
- **File**: `src/core/interpreter.cpp` (builtin registration, ~line 3916)
- **Action**:
  - Modify `io_readfile` to check VFS first for `/emulated/sfpp/` paths
  - If found in VFS, return content directly (no filesystem access)
  - Other I/O builtins (`io_fileexists`, `io_readlines`, etc.) should also respect VFS for consistency
  - Write operations (`io_writefile`, `io_appendfile`) on `/emulated/sfpp/` should either no-op or throw (read-only)

### 5. Rewrite Init as Sulfur++ Script
- **Files**: `src/tools/combust.cpp`, `resources/emulated/sfpp/run-init.sfpp`
- **Action**:
  - Add `--init` flag parsing in `main()` (currently missing)
  - When `--init` is detected:
    - Create `Interpreter` instance
    - Inject builtins
    - Run `/emulated/sfpp/run-init.sfpp` via VFS
    - Read back virtual files: `/emulated/sfpp/init-name`, `init-dir`, `init-target`, `init-flash`, `init-opt`, `init-git`
    - Use C++ to create directory, initialize git, write project files
  - Remove any hardcoded C++ prompt logic (if exists)
  - Script already exists at `resources/emulated/sfpp/run-init.sfpp` - verify it works

### 6. Validate & Test
- Build `sfpp` and confirm binary links without errors
- Run `sfpp --init` and confirm interactive flow works
- From REPL, confirm `import /emulated/sfpp/run-init.sfpp` works
- Confirm `io_readfile("/emulated/sfpp/run-init.sfpp")` returns embedded text
- Test that `std/` imports still work normally (not affected by VFS)

## Risks & Mitigations
| Risk | Mitigation |
|------|------------|
| `xxd` not available on all build hosts | Add CMake check; fallback to custom C++ generator if missing |
| `import` rejects absolute `/emulated/sfpp/...` paths | Modify `execImport` to accept absolute paths starting with `/emulated/sfpp/` |
| Passing config from script to C++ | Use virtual file protocol: script writes JSON/values to known VFS paths, C++ reads back |
| `io_writefile` on VFS paths | Throw clear error: "Virtual filesystem is read-only" |

## Out of Scope
- Packaging/distributing binary with embedded stdlib (still copied to `std/` next to binary)
- Hot-reloading embedded resources at runtime
- Writing to VFS from script (read-only by design)

## Validation Checklist
- [ ] `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build` succeeds
- [ ] `build/sfpp --init` runs interactive prompt flow
- [ ] `build/sfpp -c "import /emulated/sfpp/run-init.sfpp"` works
- [ ] `build/sfpp -c "io.readFile('/emulated/sfpp/run-init.sfpp')"` prints script content
- [ ] `std/io` import and file I/O on real filesystem still works
- [ ] All existing tests pass (`ctest --test-dir build --output-on-failure`)

## Implementation Order
1. CMake embedding step (Task 1) - foundation
2. VFS in Interpreter (Task 2) - core infrastructure
3. Import hook (Task 3) - enable script execution
4. I/O hook (Task 4) - enable script file operations
5. `--init` CLI + C++ integration (Task 5) - user-facing feature
6. Validation (Task 6)