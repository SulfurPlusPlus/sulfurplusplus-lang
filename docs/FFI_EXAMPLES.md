# FFI Examples in Sulfur++ (sfpp)

This document shows concrete examples of how the FFI (Foreign Function
Interface) is used in Sulfur++, from both the C++ side (the engine) and
the `.sfpp` side (user code and stdlib).

---

## 1. C++ Side — FFI Engine Implementation

The FFI engine lives in `src/core/interpreter.cpp`. The core entry points
are registered as native builtins (which the stdlib can later look up via
`ffi.builtin()`).

### 1.1 `ffi_dlopen` — Load a shared library

```cpp
// src/core/interpreter.cpp:4088-4097
defNative("ffi_dlopen", [](std::vector<ValuePtr> args) -> ValuePtr {
  if (args.empty()) throw RuntimeError("ffi_dlopen requires a library path");
  std::string path = args[0]->toString();
  void* handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!handle) {
    std::string err = dlerror();
    throw RuntimeError("ffi_dlopen failed: " + err);
  }
  return makeRawPtr(handle);   // wrap void* as PtrValue
});
```

**What it does**: `dlopen()` the `.so`/`.dll`, returns an opaque
`PtrValue` that holds the raw `void*` handle.

### 1.2 `ffi_dlsym` — Resolve a symbol

```cpp
// src/core/interpreter.cpp:4099-4109
defNative("ffi_dlsym", [](std::vector<ValuePtr> args) -> ValuePtr {
  if (args.size() < 2) throw RuntimeError("ffi_dlsym requires handle and symbol name");
  if (!args[0]->isPtr()) throw RuntimeError("ffi_dlsym: first arg must be a library handle");
  void* handle = args[0]->asPtr()->rawPtr;
  std::string symbol = args[1]->toString();
  dlerror(); // clear
  void* sym = dlsym(handle, symbol.c_str());
  char* err = dlerror();
  if (err) throw RuntimeError("ffi_dlsym: symbol '" + symbol + "' not found: " + std::string(err));
  return makeRawPtr(sym);
});
```

**What it does**: `dlsym()` to resolve a function pointer by name. The
handle must be a `PtrValue` (from `ffi_dlopen` or another `ffi_dlsym`).

### 1.3 `ffi_call` — Invoke a C function

This is the big one. It dispatches to overloads based on the return type
and number of arguments (up to 6 args, because the implementation uses
`reinterpret_cast` of specific function-pointer types).

```cpp
// src/core/interpreter.cpp:4121-4220
defNative("ffi_call", [](std::vector<ValuePtr> args) -> ValuePtr {
  if (args.size() < 3) throw RuntimeError("ffi_call requires fn_ptr, args_list, ret_type");
  if (!args[0]->isPtr()) throw RuntimeError("ffi_call: first arg must be a function pointer");
  void* fnPtr = args[0]->asPtr()->rawPtr;
  if (!fnPtr) throw RuntimeError("ffi_call: null function pointer");

  auto argList = args[1]->asList();
  std::string retType = args[2]->toString();

  // Convert Sulfur++ args to raw C values
  std::vector<int64_t> intArgs;
  std::vector<double> floatArgs;
  std::vector<std::string> strStore;       // keep strings alive during the call
  std::vector<const char*> cStrArgs;

  for (auto& a : argList->elements) {
    if (a.isInt()) {
      intArgs.push_back(a.asInt());
      cStrArgs.push_back(nullptr);
    } else if (a.isFloat()) {
      intArgs.push_back(0);                // placeholder
      floatArgs.push_back(a.asFloat());
      cStrArgs.push_back(nullptr);
    } else if (a.isStr()) {
      strStore.push_back(a.asStr());
      intArgs.push_back((int64_t)(uintptr_t)strStore.back().c_str());
      cStrArgs.push_back(strStore.back().c_str());
    } else if (a.isNull()) {
      intArgs.push_back(0);
      cStrArgs.push_back(nullptr);
    } else if (a.isPtr()) {
      intArgs.push_back((int64_t)(uintptr_t)a.asPtr()->rawPtr);
      cStrArgs.push_back(nullptr);
    } else {
      intArgs.push_back(0);
      cStrArgs.push_back(nullptr);
    }
  }

  size_t nArgs = argList->elements.size();

  // void return
  if (retType == "void") {
    switch (nArgs) {
      case 0: { auto f = reinterpret_cast<void(*)()>(fnPtr); f(); break; }
      case 1: { auto f = reinterpret_cast<void(*)(int64_t)>(fnPtr); f(intArgs[0]); break; }
      case 2: { auto f = reinterpret_cast<void(*)(int64_t,int64_t)>(fnPtr);
                f(intArgs[0], intArgs[1]); break; }
      // ... up to 6 args ...
      default: throw RuntimeError("ffi_call: too many arguments (max 6 for void)");
    }
    return makeNull();
  }
  // int return
  else if (retType == "int") {
    int64_t result = 0;
    switch (nArgs) {
      case 0: { auto f = reinterpret_cast<int64_t(*)()>(fnPtr); result = f(); break; }
      // ... etc ...
    }
    return makeInt(result);
  }
  // float, ptr, str return types follow the same pattern ...
});
```

**What it does**:
1. Marshals Sulfur++ values to raw C types (int64_t, double, const char*).
2. Casts the function pointer to the right signature based on `nArgs` and
   `retType`.
3. Calls the function and wraps the result back into a Sulfur++ `ValuePtr`.

### 1.4 `ffi_builtin` — Look up a native builtin by name

```cpp
// src/core/interpreter.cpp:4285-4294
defNative("ffi_builtin", [this](std::vector<ValuePtr> args) -> ValuePtr {
  if (args.empty()) throw RuntimeError("ffi.builtin expects a name argument");
  std::string name = args[0]->toString();
  if (!builtinsRegistry_.isDict()) throw RuntimeError("Builtins registry not available");
  auto dict = builtinsRegistry_.asDict();
  if (!dict->has(name)) {
    throw RuntimeError("Unknown builtin: " + name);
  }
  return dict->get(name);
});
```

**What it does**: This is the *bridge* between stdlib and the engine.
The interpreter keeps a dict of all `defNative`-registered builtins under
`builtinsRegistry_`. Stdlib modules can ask for any builtin by name and
get back a `FunctionValue` they can call like a normal function.

### 1.5 `ffi_mem_read`, `ffi_mem_write` — Raw memory access

```cpp
// src/core/interpreter.cpp:4225-4256 (excerpt)
defNative("ffi_mem_read", [](std::vector<ValuePtr> args) -> ValuePtr {
  if (args.size() < 2) throw RuntimeError("ffi_mem_read requires ptr and offset");
  if (!args[0]->isPtr()) throw RuntimeError("ffi_mem_read: first arg must be a pointer");
  int64_t* p = reinterpret_cast<int64_t*>((uintptr_t)args[0]->asPtr()->rawPtr + args[1]->asInt());
  return makeInt(*p);
});

defNative("ffi_mem_write", [](std::vector<ValuePtr> args) -> ValuePtr {
  if (args.size() < 3) throw RuntimeError("ffi_mem_write requires ptr, offset, value");
  if (!args[0]->isPtr()) throw RuntimeError("ffi_mem_write: first arg must be a pointer");
  int64_t* p = reinterpret_cast<int64_t*>((uintptr_t)args[0]->asPtr()->rawPtr + args[1]->asInt());
  *p = args[2]->asInt();
  return makeNull();
});

defNative("ffi_str_read", [](std::vector<ValuePtr> args) -> ValuePtr {
  if (args.empty()) throw RuntimeError("ffi_str_read requires a pointer");
  if (!args[0]->isPtr()) throw RuntimeError("ffi_str_read: arg must be a pointer");
  return makeStr(reinterpret_cast<const char*>(args[0]->asPtr()->rawPtr));
});
```

**What it does**: Treats a `PtrValue` as an integer offset and
reads/writes an `int64_t` at that location, or reads a C-style
null-terminated string.

### 1.6 `ffi_sizeof` — Compile-time C-type sizes

```cpp
// src/core/interpreter.cpp:4268-4280
defNative("ffi_sizeof", [](std::vector<ValuePtr> args) -> ValuePtr {
  if (args.empty()) throw RuntimeError("ffi_sizeof requires a type name");
  std::string type = args[0]->toString();
  if (type == "int" || type == "int64")     return makeInt(sizeof(int64_t));
  if (type == "int32")                       return makeInt(sizeof(int32_t));
  if (type == "int16")                       return makeInt(sizeof(int16_t));
  if (type == "int8"  || type == "char")     return makeInt(sizeof(int8_t));
  if (type == "uint64")                      return makeInt(sizeof(uint64_t));
  if (type == "uint32")                      return makeInt(sizeof(uint32_t));
  if (type == "uint16")                      return makeInt(sizeof(uint16_t));
  if (type == "uint8")                       return makeInt(sizeof(uint8_t));
  if (type == "float")                       return makeInt(sizeof(float));
  if (type == "double")                      return makeInt(sizeof(double));
  if (type == "ptr" || type == "pointer")    return makeInt(sizeof(void*));
  if (type == "bool")                        return makeInt(sizeof(bool));
  throw RuntimeError("ffi_sizeof: unknown type '" + type + "'");
});
```

### 1.7 The `PtrValue` raw-pointer wrapper

```cpp
// include/value.hpp:72-76
struct PtrValue {
  ValuePtr* target;     // for safe pointers (track -> operator)
  void* rawPtr = nullptr; // for FFI: holds dlopen handles, dlsym fn ptrs
};

// include/value.hpp:178-183
inline ValuePtr makeRawPtr(void* ptr) {
  auto pv = std::make_shared<PtrValue>();
  pv->target = nullptr;
  pv->rawPtr = ptr;
  return Value(pv);
}
```

This is the bridge: every FFI call either produces or consumes a
`PtrValue` that holds a raw C pointer. The `rawPtr` field is the only
place where the interpreter touches a C-side handle.

---

## 2. SFPP Side — `std/ffi` Module

The stdlib module `std/ffi` wraps the raw C++ engine in a clean
Sulfur++ API.

### 2.1 The `Library` class

```sfpp
// std/ffi.sfpp
export this as std/ffi;

class Library {
    handle;

    seq Library(h) {
        this.handle = h;
    }

    seq sym(name) {
        return ffi_dlsym(this.handle, name);
    }

    seq call(name, args, retType) {
        dyn func = ffi_dlsym(this.handle, name);
        return ffi_call(func, args, retType);
    }

    seq close() {
        ffi_dlclose(this.handle);
    }
}

seq load(path) {
    dyn handle = ffi_dlopen(path);
    return new Library(handle);
}

// Load a shared library by C header name.
seq loadHeader(headerPath) {
    dyn name = headerPath;
    if (name.endsWith(".h")) {
        name = name.slice(0, name.length() - 2);
    }
    dyn candidates = [
        "lib" + name + ".so",
        name + ".so",
        "./lib" + name + ".so",
        "./" + name + ".so"
    ];
    dyn i = 0;
    while (i < candidates.length()) {
        try {
            return load(candidates[i]);
        } catch (e) {
            // try next
        }
        i = i + 1;
    }
    throw "Could not load library for header: " + headerPath;
}
```

**Pattern**: `Library` is a thin wrapper that turns `void*` handles
returned by `ffi_dlopen`/`ffi_dlsym` into a callable object. Every FFI
operation in stdlib modules flows through this class.

### 2.2 `ffi.builtin` — Look up a native builtin

```sfpp
// std/ffi.sfpp
seq builtin(name) {
    return ffi_builtin(name);
}
```

This calls the C++ `ffi_builtin` native, which returns a `FunctionValue`
pointing at the engine's `defNative` closure. Stdlib modules can then
call it like a normal function.

### 2.3 Typed wrappers

```sfpp
// std/ffi.sfpp
seq callInt(func, args) {
    return ffi_call(func, args, "int");
}

seq callFloat(func, args) {
    return ffi_call(func, args, "float");
}

seq callVoid(func, args) {
    return ffi_call(func, args, "void");
}

seq callStr(func, args) {
    return ffi_call(func, args, "str");
}

seq callRaw(func, args) {
    return ffi_call(func, args, "ptr");
}

seq memRead(address, offset) {
    return ffi_mem_read(address, offset);
}

seq memWrite(address, offset, value) {
    ffi_mem_write(address, offset, value);
}

seq strRead(address) {
    return ffi_str_read(address);
}

seq strWrite(address, offset, value) {
    ffi_str_write(address, offset, value);
}

seq sizeof(typeName) {
    return ffi_sizeof(typeName);
}
```

Each `call*` function passes the right `retType` string to the C++
`ffi_call`, which uses the matching dispatch arm.

---

## 3. SFPP Side — Real Stdlib Examples Using FFI

### 3.1 `std/libc.sfpp` — Calling C standard library

```sfpp
// std/libc.sfpp
export this as std/libc;
import std/ffi as ffi;

seq _loadLibc() {
    dyn candidates = [
        "libc.so.6",
        "libc.so",
        "/lib/x86_64-linux-gnu/libc.so.6",
        "libSystem.dylib",
        "msvcrt.dll"
    ];
    dyn i = 0;
    while (i < candidates.length()) {
        try {
            return ffi.load(candidates[i]);
        } catch (e) {
            // try next
        }
        i = i + 1;
    }
    throw "Cannot load C library";
}

dyn _libc = _loadLibc();     // module-level: load once at import time

seq getenv(name) {
    return ffi.callStr(_libc.sym("getenv"), [name]);
}

seq system(cmd) {
    return ffi.callInt(_libc.sym("system"), [cmd]);
}

seq exit(code) {
    ffi.callVoid(_libc.sym("exit"), [code]);
}

seq strlen(s) {
    return ffi.callInt(_libc.sym("strlen"), [s]);
}

seq malloc(size) {
    return ffi.callRaw(_libc.sym("malloc"), [size]);
}

seq free(p) {
    ffi.callVoid(_libc.sym("free"), [p]);
}
```

**Pattern**:
1. Load `libc.so.6` once, store in a module-level `dyn _libc`.
2. For each function, look up its symbol with `lib.sym("name")`, then
   call it with the right return type wrapper.
3. Strings pass through as `const char*` automatically (the C++ engine
   marshals them in `ffi_call`).

### 3.2 `std/ctype.sfpp` — Character classification via libc

```sfpp
// std/ctype.sfpp
export this as std/ctype;
import std/ffi as ffi;
import std/libc;
import std/builtin as builtin;

dyn _ctype = libc._libc;     // reuse the already-loaded libc handle

seq isalpha(c) {
    return ffi.callInt(_ctype.sym("isalpha"), [builtin.ord(c)]) != 0;
}

seq isdigit(c) {
    return ffi.callInt(_ctype.sym("isdigit"), [builtin.ord(c)]) != 0;
}

seq toUpper(c) {
    return builtin.chr(ffi.callInt(_ctype.sym("toupper"), [builtin.ord(c)]));
}

seq toLower(c) {
    return builtin.chr(ffi.callInt(_ctype.sym("tolower"), [builtin.ord(c)]));
}
```

**Pattern**: `libc._libc` is the `Library` object loaded by
`std/libc.sfpp`. `std/ctype` reuses it without re-`dlopen`-ing. Then
each function is one FFI call.

### 3.3 `std/fs.sfpp` — Builtin lookup via `ffi.builtin`

```sfpp
// std/fs.sfpp
export this as std/fs;
import std/ffi;

seq _b(name) {
    return ffi.builtin(name);
}

seq read(path) {
    return _b("io_readfile")(path);
}

seq write(path, content) {
    _b("io_writefile")(path, content);
}

seq listDir(path) {
    return _b("io_listdir")(path);
}

seq isDir(path) {
    return _b("io_isdir")(path);
}

seq mkdir(path) {
    _b("io_mkdir")(path);
}
```

**Pattern**: The `_b` helper hides the `ffi.builtin(name)` call. Each
stdlib function is a one-liner that calls the engine's native builtin
through the bridge. The C++ side has the actual `io_readfile` definition
in `interpreter.cpp` (registered via `defNative`).

### 3.4 `std/hal.sfpp` — GPIO/I2C/SPI/UART via FFI

```sfpp
// std/hal.sfpp
export this as std/hal;
import std/ffi;

seq _b(name) {
    return ffi.builtin(name);
}

dyn PinMode = {"Input": 0, "Output": 1, "InputPullup": 2};
dyn State   = {"Low": 0, "High": 1};

class Pin {
    pinNumber;
    mode_;

    seq Pin(pin) {
        this.pinNumber = pin;
        this.mode_ = PinMode.Input;
    }

    seq mode(m = PinMode.Output) {
        _b("iot_gpio_mode")(this.pinNumber, m);
        this.mode_ = m;
        return this;
    }

    seq write(state) {
        _b("iot_gpio_write")(this.pinNumber, state);
    }

    seq read() {
        return _b("iot_gpio_read")(this.pinNumber);
    }
}

seq GPIO(pin, mode = PinMode.Output) {
    dyn p = new Pin(pin);
    if (mode != null) {
        p.mode(mode);
    }
    return p;
}
```

**Pattern**: Same `_b(name)` helper. The actual hardware I/O happens in
the C++ engine, which on a desktop simulates the calls and on an ESP32
maps them to real register writes.

### 3.5 `std/ffi` in user code — Calling an arbitrary .so

```sfpp
// user_program.sfpp
import std/ffi;

seq main() -> int {
    // Load the math library
    dyn libm = ffi.load("libm.so.6");

    // Resolve and call C pow(2.0, 10.0)
    dyn powFn = libm.sym("pow");
    dyn result = ffi.callFloat(powFn, [2.0, 10.0]);
    Terminal.Out("pow(2, 10) = " + result);   // 1024.0

    // Or resolve + call in one step
    dyn sinFn = libm.sym("sin");
    Terminal.Out("sin(0) = " + ffi.callFloat(sinFn, [0.0]));   // 0.0

    // Close when done
    libm.close();
    return 0;
}
```

### 3.6 `std/libc` in user code — High-level wrappers

```sfpp
// user_program.sfpp
import std/libc;

seq main() -> int {
    // Environment variable
    dyn path = libc.getenv("PATH");
    Terminal.Out("PATH length: " + libc.strlen(path));

    // Run a shell command
    dyn ret = libc.system("echo 'hello from libc'");
    Terminal.Out("system() returned: " + ret);

    // Low-level malloc/free
    dyn buf = libc.malloc(1024);
    ffi.memWrite(buf, 0, 65);   // 'A' = 65
    Terminal.Out("byte 0: " + ffi.memRead(buf, 0));   // 65
    libc.free(buf);

    return 0;
}
```

---

## 4. Architectural Summary

```
+-----------------------+       +----------------------+
|  USER .sfpp CODE      |       |  std/*.sfpp modules  |
|  (your app)           |       |  (libc, fs, hal,     |
|                       |       |   crypto, regex...)  |
+-----------+-----------+       +-----------+----------+
            |                              |
            | import std/libc              | ffi.load("libc.so.6")
            | libc.getenv("PATH")          | ffi.callInt(libc.sym("getenv"), [...])
            |                              |
            v                              v
+-----------------------+       +----------------------+
|     std/ffi.sfpp      |       |  C++ interpreter     |
|                       |       |  (defNative closure) |
|  Library class        |  <--- |  ffi_dlopen/dlsym/   |
|  ffi.builtin(name)    |       |  ffi_call/ffi_builtin|
|  ffi.call*()          |       |  ffi_mem_read/write  |
+-----------+-----------+       +-----------+----------+
            |                              |
            v                              v
+-----------------------+       +----------------------+
|  Value system         |       |  OS / C libraries    |
|  PtrValue { void* }   |  <--> |  (libc.so.6, libm,   |
|  FunctionValue (C++   |       |   user .so, hardware)|
|   closure)            |       |                      |
+-----------------------+       +----------------------+
```

**Key insight**: There is **one single bridge** — `ffi_builtin` looks up
a name in `builtinsRegistry_` and returns a callable. Stdlib modules
call `ffi.builtin("io_readfile")` and immediately get a usable function
value. The actual implementation lives in the C++ engine, and the only
place where C pointers cross the boundary is inside `PtrValue.rawPtr`.

That's why no stdlib module needs an `expose` keyword anymore — the
`ffi.builtin()` lookup *is* the entire bridge.
