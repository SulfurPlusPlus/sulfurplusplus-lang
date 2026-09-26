# Plan: Embedded `/emulated/sfpp/` Resource System & Script-Driven `sfpp --init`

## Goal
Replace the hardcoded C++ init prompt sequence in `sfpp --init` with an executable Sulfur++ script embedded inside the binary. Introduce a virtual `/emulated/sfpp/` namespace so embedded resources are readable at runtime but do not exist on disk or in the project tree.

## Decisions
- **Embedding**: xxd-generated C arrays in a header (`embedded_resources.hpp`), included at compile time.
- **VFS path prefix**: `/emulated/sfpp/`
- **Scope**: Embedded resources are read-only. Import and file I/O resolve them before falling back to the real filesystem.
- **Init script**: `resources/emulated/sfpp/run-init.sfpp` drives the interactive project creation.

## Tasks

### 1. Add embedded resource build step
- Create `resources/emulated/sfpp/run-init.sfpp` with the interactive init logic.
- Update `CMakeLists.txt` to generate `embedded_resources.hpp` via `xxd` (or a small CMake script) from `resources/emulated/sfpp/**`.
- Include the generated header from a new or existing C++ translation unit so the arrays are linked into `sfpp`.

### 2. Add VFS to the interpreter
- In `include/interpreter.hpp`, add `std::unordered_map<std::string, std::string> virtualFiles_;` and a registration method `registerVirtualFile(path, content)`.
- In `src/core/interpreter.cpp`, initialize the map at startup with the embedded arrays from `embedded_resources.hpp`.

### 3. Hook import resolution to VFS
- In `execImport` (`src/core/interpreter.cpp`), before filesystem lookup, check if the resolved module path starts with `/emulated/sfpp/` and if it exists in `virtualFiles_`.
- If found, read the source from `virtualFiles_` and execute it directly (bypassing `std::ifstream`).

### 4. Hook file I/O to VFS
- Add an internal helper `readVirtualFile(path)` that returns the content if `path` is under `/emulated/sfpp/` and present in `virtualFiles_`, otherwise returns empty.
- Update `io_readfile` (and any other file-reading builtins that should see virtual files) to call this helper first.
- Update the main script runner (`runFile` / source loader) to resolve `/emulated/sfpp/...` paths through the VFS.

### 5. Rewrite init as a Sulfur++ script
- Remove the hardcoded C++ prompt block from `initProject()` in `src/tools/combust.cpp`.
- Instead, locate the embedded script `/emulated/sfpp/run-init.sfpp` and execute it via the interpreter:
  - Pass CLI args (default project name from `sfpp --init [name]`) as environment variables or a global.
  - The script reads user input via `std/io` builtins and prints the styled prompts.
  - On success, the script signals back to C++ what was chosen (e.g., write a JSON result to a known virtual path, or call a registered native callback).
- Keep C++ responsible for directory creation and file writing; the script only handles UI and config collection.

### 6. Validate
- Build `sfpp` and confirm the binary links without errors.
- Run `sfpp --init` and confirm the interactive flow works.
- From the REPL, confirm `import /emulated/sfpp/run-init.sfpp` works.
- Confirm `io_readfile("/emulated/sfpp/run-init.sfpp")` returns the embedded text.

## Risks
- xxd may not be available on all build hosts; add a fallback or CMake check.
- `import` currently assumes `.sfpp` extension and relative paths; absolute `/emulated/sfpp/...` paths need explicit support to avoid being rejected as non-relative.
- Passing complex config (target, flash settings, etc.) from script back to C++ requires a small protocol; JSON via a virtual temp path or a native callback are both viable.

## Out of Scope
- Packaging/distributing the binary with embedded stdlib (still copied to `std/` next to the binary).
- Hot-reloading embedded resources at runtime (they are compiled in).
