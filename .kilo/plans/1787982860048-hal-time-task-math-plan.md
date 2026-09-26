# Sulfur++ std Library: HAL, Time/Task, Math/Bit + Python-like named args

## Context
Sulfur++ is an interpreted (+JIT/LLVM) language. Its standard library lives as `.sfpp` files in
**two mirrored locations that MUST stay identical**:
- `std/<m>.sfpp` (repo root) — loaded first when `combust` runs from the source dir
  (`src/core/interpreter.cpp:916-948`).
- `src/stdlib/<m>.sfpp` — copied to `build/std/` by CMake POST_BUILD
  (`CMakeLists.txt:133-138`); used when `combust` runs from the build dir.

Std modules call C++ via `expose "native" as alias;` (every name MUST be a `defNative`, else
`E_NATIVE_404` at `interpreter.cpp:1048`) or `unsafe { native(...) }`. The existing `iot_gpio_*`
natives (`interpreter.cpp:3938`) are **host simulations** (record state in maps; no real
hardware), ready to be replaced by the embedded backend.

## User directive (this revision)
"Buat syntax-nya tidak susah untuk developer; syntax mirip Python." → Adopt **Python-like
named-argument calls + default parameters** so the HAL API matches the brief verbatim
(`hal.I2C(bus_id: 0)`, `writeRegister(address: 0x68, reg: 0x3B, data: 0x01)`). The language is
already broadly Pythonic (dynamic typing, `var`/`let`, `fn`, `class`, optional semicolons); the
missing piece is named/default args, implemented as a new language task **T0** below.

## Verified language constraints (drive the design)
- Bitwise operators that EXIST: `&` (BIT_AND), `|` (BIT_OR), `~` (TILDE, unary not).
- `<<` is the **stream-output operator** (`LSHIFT_OUT`, e.g. `Terminal.Out << x`); `>>` is
  `RSHIFT_IN` (input). Neither is arithmetic shift. There is **no** `^` XOR operator.
  ⇒ `std/bit` uses `&`/`|`/`~` + integer-power multiply/divide; xor = `(a|b) & ~(a&b)`.
- Dict dot-access works (`interpreter.cpp:2151`) ⇒ module-level dict "enums" (`hal.PinMode.Output`)
  are valid (confirmed by `Terminal.Out` / `resp.status` usage).
- Current call args are positional only (`parser.cpp:898,922,1013`); params have no defaults
  (`parser.cpp:144`). These change in T0.

## Goals
- **T0** Python-like named arguments + default parameters (language feature).
- **T1** Host-simulation natives for I2C/SPI/UART/PWM (mirror `iot_gpio_*`).
- **T2** Deepen `std/hal` (GPIO, PinMode, State, I2C/SPI/UART) — Python-like call syntax.
- **T3** Extend `std/time` (sleepMs/sleep/sleepMicros/sleepSeconds + Stopwatch).
- **T4** New `std/task` cooperative scheduler (reuse `std/events`).
- **T5** Extend `std/math` (map/clamp/lerp/degrees/radians).
- **T6** New `std/bit` (shiftLeft/shiftRight/mask/and/or/xor/not/setBit/clearBit/testBit).
- **T7** Docs & examples (use named-arg syntax in snippets).

## Out of scope (document only)
Hybrid AOT, embedded REPL/live-reload, zero-boilerplate C++ interop, package manager (→ `roadmap.md`).

---

### T0 — Python-like named args + default parameters (language feature)
Affected files: `include/ast.hpp`, `include/value.hpp` (`FunctionValue`), `include/resolver.hpp`,
`src/core/parser.cpp`, `src/core/interpreter.cpp`, `include/ir/ast_lower.hpp` (tolerance only).

1. **AST** (`include/ast.hpp`, `include/value.hpp`):
   - Add a `Param` struct: `{ std::string name; std::string type; ExprPtr defaultVal = nullptr; }`.
     Replace `std::vector<std::pair<std::string,std::string>> params` with
     `std::vector<Param> params` in `FnDecl`, `LambdaExpr`, and `FunctionValue`.
   - Extend `CallExpr`: add `std::vector<std::pair<std::string, ExprPtr>> namedArgs;` (keep
     `std::vector<ExprPtr> args` for positionals). Extend `NewExpr` similarly.

2. **Parser** (`src/core/parser.cpp`):
   - `parseParamList`: after `name : type`, allow optional `= parseExpr()` default; store in `Param`.
   - The 3 call-arg sites (method `~898`, plain `~922`, `new` `~1013`) and `LambdaExpr`: when an
     argument is `IDENT` followed by `COLON` (top-level of the arg, not a dict/type context),
     parse as a named arg → push to `namedArgs`. Enforce Python rule: positional args must precede
     named (error if positional follows a named arg). The format-string `:` at `parser.cpp:1112`
     is unrelated — leave it.

3. **Interpreter** (`src/core/interpreter.cpp`):
   - `evalCall`: evaluate positional `args` as today; evaluate `namedArgs` (name → value). Pass both
     to `callFunction`/`callMethod`.
   - `callFunction`/`callMethod` binding (currently `interpreter.cpp:1972-1975` / `2035-2038`):
     build the final positional vector: (a) fill positionals in order; (b) apply named args by
     `param.name`; (c) for still-unassigned params with `defaultVal != null`, evaluate `defaultVal`
     in `callEnv` (closure has module globals / `self`+`this` for methods); (d) error with a clear
     message on missing required arg, unknown named arg, or duplicate binding.
   - **Natives**: HAL `iot_*` natives are invoked positionally from the modules, so leave native
     calls positional. Only Sulfur++ functions/methods/constructors accept named args.
   - **JIT guard**: keep LLVM fast-path only for simple positional calls where all required params
     are satisfied positionally (no named args, no defaults consumed). When named args or defaults
     are involved, use the tree-walking interpreter (skip `tryCompileJIT`). Leaves IR lowering
     untouched and correct.
   - `include/resolver.hpp` / `resolver.cpp`: if `resolveCall` validates arity, relax it to permit
     named/defaulted calls (verify during implementation).
   - `include/ir/ast_lower.hpp` `lowerCall`: it may still receive a `CallExpr` with `namedArgs`;
     make it tolerant (assert/ignore namedArgs, since those calls skip JIT). Ensure it still compiles.

4. **Validation for T0**: `tests/11_named_args.sfpp`:
   - `fn f(a, b = 10, c = 20) { return [a, b, c]; }`
   - `f(1)` → `[1,10,20]`; `f(1, c: 99)` → `[1,10,99]`; `f(b: 5, a: 1)` → `[1,5,20]`
   - `f()` throws "missing required argument 'a'"; `f(z: 1)` throws "unknown argument 'z'";
     `f(1, 2, a: 3)` throws "positional after named" / duplicate.

---

### T1 — Host-simulation natives (`src/core/interpreter.cpp`, near `iot_gpio_*`:3938)
Register with `defNative`, guard arg counts like `iot_gpio_*`, store bus/register state in
`std::unordered_map` members. Host = record + synthetic data (silent; allow `trace()`):
- `iot_i2c_init(busId, sda, scl)`→bool; `iot_i2c_write_register(busId,addr,reg,data)`→bool (cache in reg map);
  `iot_i2c_read_register(busId,addr,reg)`→int (from cache else 0); `iot_i2c_write(busId,addr,bytes)`→bool;
  `iot_i2c_read(busId,addr,len)`→list
- `iot_spi_init(busId,sck,mosi,miso)`→bool; `iot_spi_transfer(busId,data)`→int (loopback last byte)
- `iot_uart_init(busId,baud)`→bool; `iot_uart_write(busId,str)`→bool; `iot_uart_read(busId,len)`→str
- `iot_pwm_init(pin,freq)`→bool; `iot_pwm_write(pin,duty)`→bool (bonus; matches "PWM")

### T2 — Rewrite `std/hal.sfpp` (AND identical `src/stdlib/hal.sfpp`), Python-like API
```sfpp
export this as std/hal;
expose "iot_gpio_mode" as gpioMode; expose "iot_gpio_write" as gpioWrite; expose "iot_gpio_read" as gpioRead;
expose "iot_i2c_init" as i2cInit; expose "iot_i2c_write_register" as i2cWriteRegister;
expose "iot_i2c_read_register" as i2cReadRegister; expose "iot_i2c_write" as i2cWrite; expose "iot_i2c_read" as i2cRead;
expose "iot_spi_init" as spiInit; expose "iot_spi_transfer" as spiTransfer;
expose "iot_uart_init" as uartInit; expose "iot_uart_write" as uartWrite; expose "iot_uart_read" as uartRead;
expose "iot_pwm_init" as pwmInit; expose "iot_pwm_write" as pwmWrite;

let PinMode = { Input: 0, Output: 1, InputPullup: 2 };
let State   = { Low: 0, High: 1 };

class Pin {
  pinNumber; mode_;
  fn init(pin) { this.pinNumber = pin; this.mode_ = PinMode.Input; }
  fn mode(m) { gpioMode(this.pinNumber, m); this.mode_ = m; return this; }
  fn write(state) { gpioWrite(this.pinNumber, state); }
  fn read() { return gpioRead(this.pinNumber); }
  fn toggle() { gpioWrite(this.pinNumber, State.High - gpioRead(this.pinNumber)); }
}
fn GPIO(pin, mode = PinMode.Output) {
  var p = new Pin(pin);
  if (mode != null) p.mode(mode);
  return p;
}
class I2CBus {
  busId;
  fn init(busId = 0) { this.busId = busId; i2cInit(busId, -1, -1); }
  fn writeRegister(address, reg, data) { i2cWriteRegister(this.busId, address, reg, data); }
  fn readRegister(address, reg) { return i2cReadRegister(this.busId, address, reg); }
  fn write(address, data) { i2cWrite(this.busId, address, data); }
  fn read(address, len) { return i2cRead(this.busId, address, len); }
}
fn I2C(bus_id = 0) { return new I2CBus(bus_id); }
// SPIBus.transfer(busId, data) and UARTBus.write/read(busId, ...) defined analogously.
```
Keep `createPin` as a deprecated alias. Snippet from the brief now valid:
`var led = hal.GPIO(13, hal.PinMode.Output); led.write(hal.State.High);`
`var bus = hal.I2C(bus_id: 0); bus.writeRegister(address: 0x68, reg: 0x3B, data: 0x01);`

### T3 — Extend `std/time.sfpp` (AND `src/stdlib/time.sfpp`)
Wrap existing natives `delay`/`delayMilliseconds`/`delayMicroseconds`/`now`:
`sleepMs(ms)`, `sleep(us)`, `sleepMicros(us)`, `sleepSeconds(s)`. Keep/document `Stopwatch`.

### T4 — New `std/task.sfpp` (AND `src/stdlib/task.sfpp`)
Thin public wrapper over `std/events` (single source of truth, no real threads):
`import std/events; fn after(ms,fn){events.setTimeout(ms,fn);} fn every(ms,fn){events.setInterval(ms,fn);}`
`fn loop(){events.run();} fn clear(){events.tasks=[];}`. Document as cooperative/single-threaded.

### T5 — Extend `std/math.sfpp` (AND `src/stdlib/math.sfpp`)
Pure-Sulfur++: `map(v,inMin,inMax,outMin,outMax)`, `clamp(v,lo,hi)`, `lerp(a,b,t)`, `degrees(r)`,
`radians(d)`, `constrain` (= `clamp`).

### T6 — New `std/bit.sfpp` (AND `src/stdlib/bit.sfpp`)
Pure Sulfur++, only `&`/`|`/`~` + integer-power helper (NO `<<`, NO `^`):
```sfpp
export this as std/bit;
fn iPow(base, exp) { var r = 1; for (i = 0; i < exp; i = i + 1) r = r * base; return r; }
fn and(a,b){return a & b;} fn or(a,b){return a | b;} fn not(a){return ~a;}
fn xor(a,b){return (a | b) & ~(a & b);}
fn shiftLeft(a,n){return a * iPow(2,n);} fn shiftRight(a,n){return a / iPow(2,n);}
fn mask(a,m){return a & m;} fn setBit(a,i){return a | iPow(2,i);}
fn clearBit(a,i){return a & ~iPow(2,i);} fn testBit(a,i){return (a & iPow(2,i)) != 0;}
```
Assert `bit.mask(0xFF,0x0F) == 0x0F` and `bit.xor(0b1100,0b1010) == 0b0110` in a test.

### T7 — Docs & examples
- `examples/06_hal_iot.sfpp`: `hal.GPIO(13, hal.PinMode.Output)` + `time.sleepMs`, read
  `hal.I2C(bus_id: 0).readRegister(address: 0x68, reg: 0x3B)`, schedule via `std/task`.
- `examples/07_math_bit.sfpp`: `math.map` sensor range + `bit.mask`/`shiftLeft`/`xor`.
- `README.md` std table: `std/hal`, `std/time`, `std/task`, `std/math`, `std/bit` with the
  named-arg API; note I2C/SPI/UART are simulated on host, real on embedded.
- Append the 4 roadmap ideas to `roadmap.md` as "Proposed / Not yet scheduled".

## Validation (all)
- `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build`
- `build/combust examples/06_hal_iot.sfpp` and `examples/07_math_bit.sfpp` — run, no `E_NATIVE_404`,
  print expected values.
- `tests/11_named_args.sfpp` (T0) passes; add `tests/10_hal_task_bit.sfpp` (or extend
  `tests/07_stdlib.sfpp`) asserting `hal.GPIO(13, hal.PinMode.Output).write(hal.State.High)` runs,
  `math.map(512,0,1023,0,100)==50`, `bit.mask(0xFF,0x0F)==0x0F`,
  `bit.xor(0b1100,0b1010)==0b0110`, `bit.shiftLeft(1,4)==16`, `task.after(...)`+`task.loop()` fires.
- `ctest --test-dir build --output-on-failure` stays green.

## Critical reminders for the implementer
- Edit BOTH `std/<m>.sfpp` and `src/stdlib/<m>.sfpp` for every changed/new module (keep identical).
- Every `expose "x"` must map to a `defNative("x", …)` added in T1.
- Never use `<<`/`>>`/`^` for arithmetic; use `std/bit` helpers / `&`/`|`/`~`.
- Named/default args (T0) apply to Sulfur++ functions/methods/constructors; natives stay positional.
- JIT fast-path only for simple positional calls (no named/default); else tree-walking.
