# Migration Guide: Stream Operator (`<<`) to Function-Call Syntax

## Overview

The `<<` stream output operator and `>>` stream input operator have been **deprecated** in favor of a simpler, more consistent function-call syntax. This guide explains why the change was made and how to migrate your code.

---

## Why the Change?

| Reason | Description |
|--------|-------------|
| **Consistency** | Function calls (`Terminal.Out("text")`) match the rest of the language's syntax, unlike the C++-style stream operators |
| **Simplicity** | No need to remember `Terminal.EOL` or chain multiple `<<` operators |
| **Precedence clarity** | Stream operators had confusing precedence (same as bitwise shift), causing subtle bugs |
| **Better error messages** | Function calls provide clearer type errors and stack traces |
| **Performance** | Direct function calls avoid the overhead of binary expression parsing/chaining |
| **Tooling support** | Easier for LSP, formatters, and static analyzers to understand |

---

## Syntax Comparison

### Basic Output

**Old (deprecated):**
```sfpp
io.Terminal.Out << "Hello, World!" << io.Terminal.EOL;
```

**New (recommended):**
```sfpp
Terminal.Out("Hello, World!");
```

### With Variables/Expressions

**Old (deprecated):**
```sfpp
io.Terminal.Out << "Value: " << x << " (type: " << typeOf(x) << ")" << io.Terminal.EOL;
```

**New (recommended):**
```sfpp
Terminal.Out("Value: " + x + " (type: " + typeOf(x) + ")");
```

### Error Output

**Old (deprecated):**
```sfpp
io.Terminal.Err << "Error: " << e << io.Terminal.EOL;
```

**New (recommended):**
```sfpp
Terminal.Err("Error: " + e);
```

### Warning Output

**Old (deprecated):**
```sfpp
io.Terminal.Warn << "Warning: deprecated API" << io.Terminal.EOL;
```

**New (recommended):**
```sfpp
Terminal.Warn("Warning: deprecated API");
```

### Chained Output (Multiple Arguments)

**Old (deprecated):**
```sfpp
io.Terminal.Out << "User: " << name << ", Age: " << age << ", Active: " << active << io.Terminal.EOL;
```

**New (recommended):**
```sfpp
Terminal.Out("User: " + name + ", Age: " + age + ", Active: " + active);
```

---

## Migration Patterns

### 1. Simple String Output
```sfpp
// Old
Terminal.Out << "Hello" << Terminal.EOL;
// New
Terminal.Out("Hello");
```

### 2. String + Variable
```sfpp
// Old
Terminal.Out << "Count: " << count << Terminal.EOL;
// New
Terminal.Out("Count: " + count);
```

### 3. Multiple Variables
```sfpp
// Old
Terminal.Out << a << " " << b << " " << c << Terminal.EOL;
// New
Terminal.Out(a + " " + b + " " + c);
```

### 4. Expressions
```sfpp
// Old
Terminal.Out << "Result: " << (a + b) * 2 << Terminal.EOL;
// New
Terminal.Out("Result: " + (a + b) * 2);
```

### 5. Using PS-Strings (Template Strings) - Recommended for Complex Output
```sfpp
// Old
Terminal.Out << "User " << name << " has " << items.len() << " items" << Terminal.EOL;
// New - PS-String (cleanest for complex interpolation)
Terminal.Out(ps"User {name} has {items.len()} items");
```

---

## Terminal Stream Mapping

| Old Syntax | New Syntax |
|------------|------------|
| `Terminal.Out << ... << Terminal.EOL` | `Terminal.Out("...")` |
| `Terminal.Err << ... << Terminal.EOL` | `Terminal.Err("...")` |
| `Terminal.Warn << ... << Terminal.EOL` | `Terminal.Warn("...")` |
| `Terminal.In` (input) | `Terminal.In()` or `input()` |

---

## Automatic Migration

### Using `sed` (Quick Fix)

```bash
# Simple replacements (run from project root)
sed -i 's/io\.Terminal\.Out << /Terminal.Out(/g' **/*.sfpp
sed -i 's/ << io\.Terminal\.EOL/)/g' **/*.sfpp
sed -i 's/ << Terminal\.EOL/)/g' **/*.sfpp
sed -i 's/io\.Terminal\.Err << /Terminal.Err(/g' **/*.sfpp
sed -i 's/io\.Terminal\.Warn << /Terminal.Warn(/g' **/*.sfpp
```

### Using a Python Script (More Robust)

Create `migrate_streams.py`:
```python
#!/usr/bin/env python3
import re
import sys
from pathlib import Path

def migrate_file(path):
    content = path.read_text()
    
    # Terminal.Out << "..." << Terminal.EOL  -> Terminal.Out("...")
    content = re.sub(
        r'Terminal\.Out\s*<<\s*([^;]+?)\s*<<\s*Terminal\.EOL\s*;',
        r'Terminal.Out(\1);',
        content
    )
    
    # Terminal.Err << "..." << Terminal.EOL  -> Terminal.Err("...")
    content = re.sub(
        r'Terminal\.Err\s*<<\s*([^;]+?)\s*<<\s*Terminal\.EOL\s*;',
        r'Terminal.Err(\1);',
        content
    )
    
    # Terminal.Warn << "..." << Terminal.EOL  -> Terminal.Warn("...")
    content = re.sub(
        r'Terminal\.Warn\s*<<\s*([^;]+?)\s*<<\s*Terminal\.EOL\s*;',
        r'Terminal.Warn(\1);',
        content
    )
    
    # Replace remaining << chains with + concatenation
    content = re.sub(
        r'Terminal\.(Out|Err|Warn)\s*<<\s*(.+?)\s*;',
        lambda m: f'Terminal.{m.group(1)}({m.group(2).replace(" << ", " + ")})',
        content
    )
    
    path.write_text(content)

if __name__ == "__main__":
    for sfpp_file in Path(".").rglob("*.sfpp"):
        if "test" not in str(sfpp_file) and "example" not in str(sfpp_file):
            migrate_file(sfpp_file)
            print(f"Migrated: {sfpp_file}")
```

Run it:
```bash
python3 migrate_streams.py
```

---

## Breaking Changes Checklist

- [ ] Replace all `Terminal.Out << ... << Terminal.EOL` with `Terminal.Out(...)`
- [ ] Replace all `Terminal.Err << ... << Terminal.EOL` with `Terminal.Err(...)`
- [ ] Replace all `Terminal.Warn << ... << Terminal.EOL` with `Terminal.Warn(...)`
- [ ] Replace `io.Terminal.Out` with `Terminal.Out` (drop `io.` prefix if using `import std/io as io`)
- [ ] Remove `Terminal.EOL` references (new syntax adds newline automatically)
- [ ] Update any alias definitions using the old syntax
- [ ] Run tests to verify behavior

---

## Timeline

| Version | Status |
|---------|--------|
| Current | `<<` works but shows deprecation warning |
| Next minor | `<<` shows stronger warning, may be disabled by flag |
| Next major | `<<` removed entirely |

---

## Need Help?

- Check the [Language Reference](language_reference.md#operators) for updated operator table
- See [Builtins Reference](builtins_reference.md#terminal) for Terminal API
- File an issue at: https://github.com/yourorg/sulfurplusplus-lang/issues