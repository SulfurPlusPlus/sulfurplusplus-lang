# Sulfur++ (sfpp) System Context & Architecture Specification

> Canonical reference for Sulfur++ compiler, interpreter, and standard library.
> Last updated: 2026-08-31

---

## 1. Core Executable & Project Name

| Artifact | Name | Description |
|---|---|---|
| **Primary Binary** | `sfpp` | Sulfur++ Execution Engine (REPL, script runner, bytecode compiler) |
| **Package Manager** | `sfpm` | Invokes `sfpp` commands for init/run/test/build/fmt/lint/install |
| **Project Config** | `sulfur.toml` | TOML manifest (package metadata, dependencies, build config, toolchain) |

---

## 2. Variable & Function Syntax Rules

### Functions / Sequences
```
seq functionName(type param, type param2) -> returnType {
    body
}
```
- MUST use `seq` keyword.
- `fn`, `function` are **strictly DEPRECATED** and not accepted by the lexer.

### Variable Declarations
```
-- Static (type-annotated, compiler-checked):
int count = 10;
str name = "Sulfur";
list nums = [1, 2, 3];
Pin p = new Pin(13);

-- Dynamic (runtime type, allows shifting):
dyn flexible = 42;
flexible = "now a string";
flexible = [10, 20, 30];
```
- Keywords `let`, `var`, `auto` are **strictly REMOVED**.
- All variables are mutable by default (no `mut` or `const` needed/available).

### Grammar (EBNF summary)
```
variable_declaration ::= ( type | "dyn" ) IDENTIFIER [ "=" expression ] ";" ;
function_declaration ::= "seq" IDENTIFIER "(" [ parameters ] ")" [ "->" type ] block ;
```

---

## 3. Storage & I/O Modules

### std/fs — Physical File System (CRUID pattern)
Operations backed by native `io_*` builtins.

| Function | Signature | Description |
|---|---|---|
| `fs.read(path)` | `str` | Read file contents |
| `fs.write(path, content)` | `null` | Overwrite file |
| `fs.append(path, content)` | `null` | Append to file |
| `fs.exists(path)` | `bool` | Check existence |
| `fs.deleteFile(path)` | `null` | Remove file |
| `fs.readLines(path)` | `list<str>` | Read file into lines |
| `fs.writeLines(path, lines)` | `null` | Write lines to file |
| `fs.cwd()` | `str` | Current working directory |
| `fs.listDir(path)` | `list<str>` | List directory entries |
| `fs.isDir(path)` | `bool` | Check if directory |
| `fs.isDirectory(path)` | `bool` | Alias for isDir |
| `fs.isFile(path)` | `bool` | Check if file |
| `fs.mkdir(path)` | `null` | Create directory |

### std/vfs — Virtual File System (RAM-backed)
In-memory sandboxed filesystem for embedded targets (zero flash wear).

| Function | Signature | Description |
|---|---|---|
| `vfs.write(path, content)` | `null` | Write to virtual store |
| `vfs.read(path)` | `str` | Read from virtual store (falls back to `fs.read` if not cached) |
| `vfs.exists(path)` | `bool` | Check virtual store or real FS |
| `vfs.deleteFile(path)` | `null` | Remove from virtual store only |
| `vfs.list(prefix)` | `list<str>` | List virtual paths (null prefix = all) |
| `vfs.export()` | `null` | Flush all virtual entries to real FS via `fs.write`, then clear store |

> **Note**: `vfs.export()` was renamed from `flush()` during Wave 2 implementation. The internal method is named `flush` but exported as `export` per the spec.

---

## 4. Hardware Abstraction & C++ Interop

### std/hal — Hardware Abstraction Layer
Board-independent API for GPIO, I2C, SPI, UART, PWM. On dev PC, protocol
backends are simulated; on embedded targets, provides real register-level impl.

#### Native Functions (exposed)
| Function | Parameters | Description |
|---|---|---|
| `iot_gpio_mode(pin, mode)` | pin: int, mode: int | Set GPIO pin mode |
| `iot_gpio_write(pin, val)` | pin: int, val: int | Write GPIO pin |
| `iot_gpio_read(pin)` | pin: int | Read GPIO pin |
| `iot_i2c_init(bus, sda, scl)` | bus: int, sda: int, scl: int | Init I2C bus |
| `iot_i2c_write_register(...)` | — | I2C register write |
| `iot_i2c_read_register(...)` | — | I2C register read |
| `iot_i2c_write(...)` | — | I2C bulk write |
| `iot_i2c_read(...)` | — | I2C bulk read |
| `iot_spi_init(bus, mosi, miso, sck, cs)` | — | Init SPI bus |
| `iot_spi_transfer(bus, data)` | — | SPI transfer |
| `iot_uart_init(bus, baud)` | — | Init UART |
| `iot_uart_write(...)` | — | UART write |
| `iot_uart_read(...)` | — | UART read |
| `iot_pwm_init(pin, freq)` | — | Init PWM |
| `iot_pwm_write(pin, duty)` | — | Write PWM duty cycle |

#### Classes & Factory Functions
- `Pin` class — GPIO pin management with chaining
- `I2CBus` class — I2C bus interface
- `SPIBus` class — SPI bus interface
- `UARTBus` class — UART interface
- `PWM` class — PWM control
- Factory functions: `hal.GPIO(pin, mode)`, `hal.I2C(bus_id)`, `hal.SPI(bus_id)`, `hal.UART(bus_id, baud)`, `hal.PWM_out(pin, freq)`
- Enum dicts: `hal.PinMode`, `hal.State`, `hal.Protocol`

### std/ffi — Foreign Function Interface
Native C/C++ binding via LibClang & LLVM JIT. Imports `.h`/`.hpp` headers,
loads binary symbols (`.so`, `.dll`, `.a`).

| Function | Description |
|---|---|
| `ffi.load(path)` | Load shared library, returns `Library` object |
| `ffi.loadHeader(headerPath)` | Load by C header name, tries common lib naming |
| `Library.sym(name)` | Resolve symbol name |
| `Library.call(name, args, retType)` | Call function with typed args |
| `Library.close()` | Close library handle |
| `ffi.callInt(func, args)` | Call returning int |
| `ffi.callFloat(func, args)` | Call returning float |
| `ffi.callVoid(func, args)` | Call returning void |
| `ffi.callStr(func, args)` | Call returning str |
| `ffi.callRaw(func, args)` | Call returning raw ptr |
| `ffi.memRead(address, offset)` | Read memory |
| `ffi.memWrite(address, offset, value)` | Write memory |
| `ffi.strRead(address)` | Read C string |
| `ffi.strWrite(address, offset, value)` | Write C string |
| `ffi.sizeof(typeName)` | Get size of C type |

---

## 5. Memory Model & Lifetime

### Ownership Model
- **No GC** — uses C++ `shared_ptr` reference counting (RAII)
- Scope-based cleanup: `Environment` destruction triggers `shared_ptr` ref-count drop
- `defer` blocks run in LIFO order on scope exit (normal or exception)
- Class destructors via `~N>method` ordering, fallback to `cleanup`/`destroy`/`destructor`

### Lifetime Rules
1. Primitives (`int`, `str`, `bool`, `float`) copied on assign
2. Collections (`list`, `dict`, `set`) and class instances shared by reference
3. `dyn` variables retain `any` type — can change types at runtime
4. `ptr<T>` requires `unsafe` block for `delete`
5. `defer` blocks execute at lexical scope exit

### Roadmap
| Feature | Status |
|---|---|
| Parser & AST (static/dynamic types) | ✅ Complete |
| `sulfur.toml` parser in sfpm | ✅ Complete |
| Borrow checker in semantic analyzer | ✅ Basic implementation |
| GC implementation (§306) | ❌ Pending (uses `shared_ptr` ref-counting) |
| `weak_ref<T>` | ❌ Pending |
| Destructuring assignment | ✅ Complete |

---

## AI Prompt Directive

> When generating, refactoring, or analyzing Sulfur++ (`.sfpp`) code:
> ALWAYS enforce static `<type> name = expr;` or `dyn name = expr;` for variables.
> Use `seq` for functions.
> Assume the runtime binary is `sfpp` (not `combust`).
> Utilize standard modules: `std/fs`, `std/vfs`, `std/hal`, `std/ffi`.
> Do NOT use legacy `let`, `var`, `auto`, `fn`, or `combust`.
