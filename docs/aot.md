# Sulfur++ AOT Compilation Features

## Overview

Sulfur++ supports Ahead-of-Time (AOT) compilation to native object files via LLVM. Use the `--aot` flag with `sfpp` to compile Sulfur++ source code to native code.

```bash
sfpp --aot --target host src/main.sfpp -o build/main.o
```

## Supported Targets

| Target | Triple | CPU | Notes |
|--------|--------|-----|-------|
| `host` | native | generic | Default, compiles for your local machine |
| `esp32` | `xtensa-esp32-elf` | esp32 | Requires ESP-IDF toolchain |
| `esp32s2` | `xtensa-esp32s2-elf` | esp32s2 | Requires ESP-IDF toolchain |
| `esp32s3` | `xtensa-esp32s3-elf` | esp32s3 | Requires ESP-IDF toolchain |
| `avr` | `avr-unknown-unknown` | atmega328p | Requires AVR-GCC toolchain |

## CLI Options

```
-a, --aot              Ahead-of-Time compile to native object file (.o)
--target <name>        AOT target: host, esp32, avr (default: host)
--flash                Flash binary to connected board (requires --port)
--port <device>        Serial port for flashing, e.g. /dev/ttyUSB0
-o <output>            Specify output file path
-O [0-3]               Set optimization level (default: 2)
```

## Installation

### esptool.py (ESP32 flashing)

**Linux/macOS:**
```bash
# Using pip
pip3 install --user esptool

# Or using Homebrew (macOS)
brew install esptool
```

**Windows:**
```powershell
pip install esptool
```

### avrdude (AVR/Arduino flashing)

**Linux (Debian/Ubuntu):**
```bash
sudo apt install avrdude avr-libc avr-gcc
```

**Linux (Fedora/RHEL):**
```bash
sudo dnf install avrdude avr-libc avr-gcc
```

**macOS:**
```bash
brew install avrdude
```

**Windows:**
```powershell
# Using Chocolatey
choco install avrdude

# Or using winget
winget install avrdude
```

## Supported Language Features

### Struct and Class Declarations

```sulfur
struct Point {
    x: int;
    y: int;
}

class Animal {
    name: str;
    speak() -> int;
}
```

Structs and classes are lowered to LLVM struct types. Field access uses GEP (GetElementPointer) instructions.

### Lambda Expressions

```sulfur
seq main() -> int {
    dyn add = seq(x: int, y: int) -> int { return x + y; };    return add(2, 3);
}
```

Lambdas are lowered to standalone functions with unique names. Non-capturing lambdas work fully in AOT mode.

### Lambda Captures

```sulfur
seq main() -> int {
    int base = 10;    dyn add = |base| seq(x: int) -> int { return base + x; };    return add(5);
}
```

Captured variables are stored in a closure struct and passed as the first parameter to the lambda function.

### Member Access

```sulfur
struct Point {
    x: int;
    y: int;
}

seq main() -> int {
    dyn p = Point { x: 1, y: 2 };    return p.x;
}
```

Member access is lowered to `getelementptr` instructions with proper field index lookup.

### New Expressions

```sulfur
seq main() -> int {
    dyn p = Point();    return 0;
}
```

`new` expressions allocate memory via `malloc`.

### Import Statements

```sulfur
import std/math
import std/string
import std/io

seq main() -> int {
    return abs(-42);
}
```

Imported module functions are declared as external functions. The linker resolves them at link time.

### FFI (Foreign Function Interface)

Common FFI functions are pre-declared:

| Function | Signature | Description |
|----------|-----------|-------------|
| `dlopen` | `(str, int) -> ptr` | Open shared library |
| `dlsym` | `(ptr, str) -> ptr` | Look up symbol |
| `dlclose` | `(ptr) -> int` | Close shared library |
| `malloc` | `(int_64) -> ptr` | Allocate memory |
| `free` | `(ptr) -> void` | Free memory |
| `memcpy` | `(ptr, ptr, int_64) -> ptr` | Copy memory |
| `memset` | `(ptr, int, int_64) -> ptr` | Set memory |
| `strlen` | `(str) -> int_64` | String length |
| `_putchar` | `(int) -> int` | Embedded output |
| `puts` | `(str) -> int` | Embedded output |

### @jit Annotation

```sulfur
@jit seq compute() -> int {
    return 42;
}
```

The `@jit` annotation marks a function for AOT compilation. Only `@jit`-annotated functions are lowered to LLVM IR in AOT mode.

### Exception Handling

```sulfur
seq main() -> int {
    try {
        risky_operation();
    } catch (e) {
        return 0;
    }
}
```

Exception handling uses `setjmp`/`longjmp` for stack unwinding.

### Pattern Matching

```sulfur
seq main() -> int {
    int x = 1;    match x {
        1 => return 10,
        2 => return 20,
        _ => return 30
    }
}
```

Pattern matching is lowered to conditional branches with PHI nodes.

### Pipeline Operator

```sulfur
seq main() -> int {
    return 41 |> add_one;
}

seq add_one(x: int) -> int {
    return x + 1;
}
```

The pipeline operator `|>` passes the left value as the first argument to the right-hand function.

### Null Coalescing

```sulfur
seq main() -> int {
    int x = 0;    return x ?? 42;
}
```

The null coalescing operator `??` returns the right-hand value if the left-hand value is null (0).

## Embedded Targets

### ESP32

Requires ESP-IDF toolchain:

```bash
source /path/to/esp-idf/export.sh
sfpp --aot --target esp32 src/main.sfpp -o build/main
```

### AVR (Arduino)

Requires AVR-GCC toolchain:

```bash
sudo apt install avr-gcc avr-libc avrdude
sfpp --aot --target avr src/main.sfpp -o build/main
```

### Flashing

```bash
sfpp --aot --target esp32 --flash --port /dev/ttyUSB0 src/main.sfpp
sfpp --aot --target avr --flash --port /dev/ttyUSB0 src/main.sfpp
```

## Limitations

1. **Lambda captures** - Basic closure struct creation is implemented, but runtime closure creation at call sites needs further work.
2. **FFI call expressions** - Functions are declared, but runtime `dlopen`/`dlsym` binding is handled by the linker.
3. **Module import resolution** - Symbol resolution happens at link time, not compile time.
4. **String/dict types** - Complex types like `str`, `list`, `dict` are lowered to `i8*` (opaque pointers) in AOT mode.

## Examples

### Simple AOT Program

```sulfur
struct Point {
    x: int;
    y: int;
}

@jit seq main() -> int {
    dyn p = Point { x: 10, y: 20 };    dyn sum = p.x + p.y;    return sum;
}
```

Compile:
```bash
sfpp --aot --target host main.sfpp -o main.o
```

Link with C runtime:
```bash
clang main.o -o main
./main
```
