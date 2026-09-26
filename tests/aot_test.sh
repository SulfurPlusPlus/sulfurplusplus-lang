#!/bin/bash
# AOT feature test suite for Sulfur++
set -e

echo "=== Sulfur++ AOT Test Suite ==="
echo ""

PASS=0
FAIL=0
WORKDIR=$(mktemp -d)
cd "$WORKDIR"

cp /home/sulfuricdoescode/Documents/projects/SulfurPlusPlus/build/sfpp ./sfpp

run_test() {
    local name="$1"
    local src="$2"
    local args="$3"
    local expected="$4"

    echo "[TEST] $name"
    echo "$src" > test.sfpp

    if ./sfpp $args test.sfpp > output.txt 2>&1; then
        if [ -z "$expected" ] || grep -q "$expected" output.txt; then
            echo "  PASS"
            ((PASS++))
        else
            echo "  FAIL: expected '$expected' in output"
            cat output.txt
            ((FAIL++))
        fi
    else
        echo "  FAIL: command failed"
        cat output.txt
        ((FAIL++))
    fi
    echo ""
}

echo "--- Basic AOT Compilation ---"
run_test "Host AOT compile" \
    "seq main() -> int { return 42; }" \
    "--aot --target host" \
    "Emitted native object"

run_test "AOT with struct" \
    "struct Point { x: int; y: int; } seq main() -> int { let p = Point { x: 1, y: 2 }; return p.x; }" \
    "--aot --target host" \
    "Emitted native object"

run_test "AOT with lambda" \
    "seq main() -> int { let f = seq(x: int) -> int { return x + 1; }; return f(41); }" \
    "--aot --target host" \
    "Emitted native object"

echo "--- Expression Types ---"
run_test "List literal" \
    "seq main() -> int { let a = [1, 2, 3]; return a[0]; }" \
    "--aot --target host" \
    "Emitted native object"

run_test "Dict literal" \
    "seq main() -> int { let d = {\"a\": 1}; return 1; }" \
    "--aot --target host" \
    "Emitted native object"

run_test "Address-of" \
    "seq main() -> int { let x = 10; let p = &x; return *p; }" \
    "--aot --target host" \
    "Emitted native object"

run_test "Pipeline operator" \
    "seq main() -> int { return 41 |> add1; } seq add1(x: int) -> int { return x + 1; }" \
    "--aot --target host" \
    "Emitted native object"

run_test "Null coalescing" \
    "seq main() -> int { let x = 0; return x ?? 42; }" \
    "--aot --target host" \
    "Emitted native object"

echo "--- Statement Types ---"
run_test "Try/catch" \
    "seq main() -> int { try { return 1; } catch (e) { return 0; } }" \
    "--aot --target host" \
    "Emitted native object"

run_test "Match statement" \
    "seq main() -> int { let x = 1; match x { 1 => return 10, _ => return 20 } }" \
    "--aot --target host" \
    "Emitted native object"

run_test "Interface declaration" \
    "interface Animal { speak(): int; } struct Dog { name: str; } seq main() -> int { return 0; }" \
    "--aot --target host" \
    "Emitted native object"

echo "--- @jit Annotation ---"
run_test "@jit function" \
    "@jit seq main() -> int { return 42; }" \
    "--aot --target host" \
    "Emitted native object"

run_test "Non-jit function skipped" \
    "seq helper() -> int { return 1; } @jit seq main() -> int { return 42; }" \
    "--aot --target host" \
    "Emitted native object"

echo "--- Import Statements ---"
run_test "Import std module" \
    "import std/math seq main() -> int { return 1; }" \
    "--aot --target host" \
    "Emitted native object"

echo "--- Cross-compilation Targets ---"
run_test "ESP32 target" \
    "seq main() -> int { return 42; }" \
    "--aot --target esp32" \
    "ESP32"

run_test "AVR target" \
    "seq main() -> int { return 42; }" \
    "--aot --target avr" \
    "AVR"

echo "==================================="
echo "Results: $PASS passed, $FAIL failed"
echo "==================================="

cd /
rm -rf "$WORKDIR"

exit $FAIL
