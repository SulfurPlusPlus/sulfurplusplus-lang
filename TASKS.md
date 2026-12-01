# Sulfur++ Development Task Tracker

## Overview
This document tracks the development status of Sulfur++.

**Last Updated:** 2026-12-01
**Target:** v2.0.0 (release freeze)
**Validation:** `cmake --build build` + `ctest --test-dir build --output-on-failure` → 41/41 pass (Linux; the native-compile test is Unix-only)

---

## ✅ Completed for v2

### Core Language
- Dynamic typing (`null`, `bool`, `int_64`, `float_64`, `complex_128`, `str`, `char`, `list`, `dict`, `set`, `fn`, `class`, `struct`, `ptr`)
- FFI / C interop (`dlopen`, `dlsym`, `call`, `malloc/free`, memory read/write)
- Async/await with stackful coroutines (`ucontext`) and `std/task`
- Pipeline operator `|>`, null coalescing `??`, address-of `&`, dereference `*`, `delete`
- Pattern matching (`match`) with literals, ranges, type guards, and wildcards
- Destructuring assignment (list and dict patterns)
- Try/catch/finally, throw, `defer`
- Object lifecycle: `seq init(...)` / `seq ClassName(...)` constructors, single inheritance + override, typed fields, struct literals, `+N>` / `~N>` hooks
- Python-like named arguments and default parameters
- Closure bodies shared via `shared_ptr` (fn/class/lambda bodies survive their declaring statement)

### Parser & Semantics
- Semantic analyzer, borrow checker (basic), resolver, type checker
- `->` return type notation
- Deprecation warning for the legacy `<<` stream syntax
- IR (`src/core/ir/`) lowering and `--emit-ir`

### Tooling
- `sfpp` CLI: `--debug`, `--watch`, `--compile`, `--jit`, `--emit-ir`, `--repl`, `--init`
- Introspection flags (`--tokens`, `--parse-only`, `--ast`, `--list-modules`, `--list-builtins`, `--lang-constants`) are accepted but not implemented yet
- REPL with readline history, completion, multi-line input, and auto-print
- `sfpm` package manager: manifest parsing, dependency resolution, lockfile, scoped packages
- `sulfur-lsp`: LSP 3.17 server (diagnostics, completion, hover, definition, document symbols) — see `docs/LSP.md`
- `sulfur-debug`: interactive debugger binary
- Embedded `/emulated/sfpp/` VFS + script-driven `sfpp --init`
- Native compilation pipeline (`sfpp --compile`) with rpath, covered by `tests/aot_test.sh`

### Build & Docs
- Cross-platform CMake build (Linux/macOS/Windows)
- Install/uninstall scripts with PATH management
- Stdlib: 28 modules (`std/*.sfpp`) mirrored to `src/stdlib/`
- Documentation set under `docs/` (language reference, stdlib, FFI, LSP, migration guide, classes, memory safety spec)

---

## ⚠️ Known Limitations in v2

These are documented and intentionally deferred; they do not block the v2 release.

| Area | Limitation |
|---|---|
| GC | `shared_ptr` ref-counting + RAII, not the generational GC described in spec §306. Reference cycles leak. See `docs/MEMORY_SAFETY_SPEC.md`. |
| `weak_ref<T>` | Not implemented (spec §315). |
| LLVM AOT | `src/llvm/` exists (IR builder, AOT, ESP32/AVR crt0 + linker scripts) but `USE_LLVM` is forced `OFF`; the backend is not wired to the CLI. |
| Embedded HAL | `iot_*` natives are desktop simulations; no real register-level ESP32/Arduino backend. |
| Serial flashing | `scripts/install-esptool.ps1` exists, but serial-port auto-detection/flashing is not implemented. |
| VS Code extension | Syntax highlighting only; no LSP client / `main` entry, so it does not launch `sulfur-lsp` yet. |
| `--compile` | Produces a local native binary that relies on the build tree: `libsulfur` and the standard library are located via rpath and baked-in search paths, so the binary is not portable to machines without them. |
| DWARF | No debug-symbol emission; use the interpreter/debugger instead of gdb/lldb source lines. |
| AOT closures | Lambda captures work in the interpreter; the (disabled) LLVM AOT path does not fully support captures. |

---

## 📋 Post-v2 Backlog

### High
1. Wire the LLVM AOT backend to the CLI (remove the forced `USE_LLVM=OFF`, add `--aot --target`).
2. Real embedded HAL backend (ESP32/AVR) and serial auto-detect/flashing.
3. Generational / cycle-collecting GC per spec §306.

### Medium
4. `weak_ref<T>` (§315).
5. VS Code LSP client (`vscode-languageclient` + server-path setting).
6. `--compile` portability: locate headers/library relative to the executable or install them.
7. DWARF debug symbols.

### Low
8. Code-size optimization for microcontrollers.
9. Exact source ranges/columns in AST for precise LSP spans.
10. Implement the accepted-but-inert CLI introspection flags (`--tokens`, `--parse-only`, `--ast`, `--list-modules`, `--list-builtins`, `--lang-constants`).

---

## 📝 Notes
- Legacy `Terminal.Out << ...` still works but emits `W_DEPRECATED`; prefer `Terminal.Out(...)`.
- `tests/aot_test.sh` validates the `--compile` pipeline, not LLVM AOT; it is registered as `native_compile_pipeline` in CTest on Unix.
- Version constants are unified in `include/version.hpp` (`2.0.0`).
