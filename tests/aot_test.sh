#!/usr/bin/env bash
# Native compilation test for Sulfur++.
#
# This validates the `sfpp --compile` pipeline: the source is embedded into a
# small C++ wrapper, built against libsulfur, and the resulting binary is run.
#
# NOTE: this is NOT the optional LLVM AOT backend (`-DUSE_LLVM=ON`, src/llvm/).
# That backend is currently disabled/not wired to the CLI, so it is not tested
# here. Keep this script in sync with the `--compile` implementation in
# src/tools/compiler.cpp.
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SFPP="${SFPP:-$ROOT/build/sfpp}"

if [ ! -x "$SFPP" ]; then
    echo "error: sfpp binary not found at $SFPP" >&2
    echo "       build first: cmake --build build" >&2
    exit 2
fi

PASS=0
FAIL=0
WORKDIR="$(mktemp -d)"
trap 'rm -rf "$WORKDIR"' EXIT

run_test() {
    local name="$1"
    local src="$2"
    local expected="$3"
    local srcfile="$WORKDIR/$name.sfpp"
    local bin="$WORKDIR/$name.bin"
    local log="$WORKDIR/$name.log"

    printf '%s\n' "$src" > "$srcfile"

    # --compile resolves include/ and build/ relative to the current directory,
    # so it must run from the repository root.
    if ! (cd "$ROOT" && "$SFPP" --compile "$srcfile" -o "$bin" >"$log" 2>&1); then
        echo "[FAIL] $name (compilation)"
        sed 's/^/    /' "$log"
        FAIL=$((FAIL + 1))
        return
    fi

    if [ ! -x "$bin" ]; then
        echo "[FAIL] $name (no binary produced)"
        FAIL=$((FAIL + 1))
        return
    fi

    local output
    output="$("$bin" 2>&1)"
    if [ "$output" = "$expected" ]; then
        echo "[PASS] $name"
        PASS=$((PASS + 1))
    else
        echo "[FAIL] $name"
        echo "  expected: $expected"
        echo "  actual:   $output"
        FAIL=$((FAIL + 1))
    fi
}

echo "=== Sulfur++ native compilation tests ==="
echo "binary: $SFPP"
echo ""

run_test "hello" 'Terminal.Out("hello aot");' 'hello aot'
run_test "stdlib_import" 'import std/io as io; io.Terminal.Out("std import");' 'std import'
run_test "functions" 'seq add(a, b) { return a + b; } Terminal.Out(add(20, 22));' '42'
run_test "struct_literal" 'struct Point { x: int; y: int; } dyn p = Point { x: 1, y: 2 }; Terminal.Out(p.x + p.y);' '3'
run_test "lambda" 'dyn f = seq(x) { return x + 1; }; Terminal.Out(f(41));' '42'
run_test "collections" 'dyn xs = [1, 2, 3]; dyn m = {"a": 4}; Terminal.Out(xs[0] + m["a"]);' '5'
run_test "match" 'dyn x = 2; match (x) { 1 => { Terminal.Out("one"); } _ => { Terminal.Out("other"); } }' 'other'
run_test "try_catch" 'try { throw "boom"; } catch (e) { Terminal.Out("caught"); }' 'caught'

echo ""
echo "Results: $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ]
