# Sulfur++ Package Format & sfpm Manifest Specification

## File: `sulfur.toml`

The `sulfur.toml` file is the canonical manifest for Sulfur++ projects and
packages.  It is TOML v1.0.0 format, placed at the project root.

---

## 1. Minimal Example

```toml
[package]
name = "my-project"
version = "0.1.0"
edition = "2026"

[dependencies]
asep_http = "1.0"
asep_json = { git = "https://github.com/asep/json.sfpp", tag = "v0.5.1" }
```

---

## 2. Field Reference

### `[package]` (required)

| Field | Type | Required | Description |
|---|---|---|---|
| `name` | string | yes | Package identifier (alphanumeric + `-` + `_`, max 64 chars) |
| `version` | string | yes | Semantic version (`MAJOR.MINOR.PATCH` or `MAJOR.MINOR.PATCH-prerelease`) |
| `edition` | string | no | Language edition; current: `"2026"` |
| `description` | string | no | One-line summary |
| `license` | string | no | SPDX license identifier (e.g. `"MIT"`, `"Apache-2.0"`) |
| `authors` | array | no | List of `Name <email>` strings |
| `repository` | string | no | Git remote URL |
| `homepage` | string | no | Project URL |

### `[dependencies]` (optional)

Dependencies use the **Asep naming convention**: `author_package` maps to
`@asep/package.sfpp`.

| Format | Example | Resolution |
|---|---|---|
| Version spec | `asep_json = "0.5"` | Registry lookup, semver `^0.5.0` |
| Git URL | `asep_json = { git = "https://github.com/asep/json.sfpp" }` | Clone default branch |
| Git URL + tag | `asep_json = { git = "url", tag = "v0.5.1" }` | Checkout specific tag |
| Git URL + rev | `asep_json = { git = "url", rev = "a1b2c3d" }` | Checkout specific commit |
| Path | `asep_json = { path = "../json" }` | Local directory (offline) |
| Registry | `asep_json = { registry = "asep" }` | Default registry lookup |

### `[build]` (optional)

| Field | Type | Default | Description |
|---|---|---|---|
| `entry` | string | `"src/main.sfpp"` | Entry point file |
| `target` | string | `"native"` | `"native"`, `"bytecode"`, or `"wasm"` |
| `opt-level` | int | `0` | Optimization level (0-3) |
| `unsafe` | bool | `false` | Allow `unsafe` blocks |

### `[toolchain]` (optional)

| Field | Type | Description |
|---|---|---|
| `sfpp` | string | Required interpreter version (e.g. `"1.0.3"`) |

### `[dev-dependencies]` (optional)

Same format as `[dependencies]`, only available during `sfpm test`.

---

## 3. Directory Layout (Created by `sfpm init`)

```
my-project/
├── sulfur.toml          ← package manifest
├── src/
│   └── main.sfpp        ← entry point (from [build].entry)
└── tests/               ← test scripts auto-discovered by `sfpm test`
```

---

## 4. Registry Protocol

Packages are resolved from the **Asep Registry** at
`https://asep.dev/registry`.

URL pattern: `https://asep.dev/registry/packages/@<author>/<name>.sfpp`

Response format: JSON manifest
```json
{
  "name": "@asep/json",
  "description": "JSON parse/stringify for Sulfur++",
  "versions": {
    "0.5.0": { "url": "https://registry.asep.dev/packages/asep/json/0.5.0/sfpp.tar.gz" },
    "0.5.1": { "url": "https://registry.asep.dev/packages/asep/json/0.5.1/sfpp.tar.gz" }
  }
}
```

Dependencies are cached in `~/.sfpm/registry/` using
`@<author>/<name>/<version>/` paths.

---

## 5. sfpm Commands

| Command | Behavior |
|---|---|
| `sfpm init <name>` | Create new project with `sulfur.toml`, `src/main.sfpp`, `tests/` |
| `sfpm run [file.sfpp]` | Run entry point or script via `sfpp` interpreter |
| `sfpm test` | Run all files in `tests/` via `sfpp`, report pass/fail |
| `sfpm bench` | Run `benchmarks/run_benchmarks.sfpp` |
| `sfpm fmt [file/dir]` | Format `.sfpp` files via the `Formatter` class |
| `sfpm lint [file/dir]` | Run `Linter` on `.sfpp` files, report warnings |
| `sfpm install [pkg]` | Resolve + download dependencies to `~/.sfpm/registry/` |
| `sfpm build` | Compile to standalone native executable |
| `sfpm version` | Show version info |
| `sfpm help` | Show usage |

---

## 6. Dependency Resolution Algorithm

```
1. Read sulfur.toml → extract [dependencies]
2. For each dep:
   a. If "path" → use local path directly
   b. If "git" → clone/fetch at tag/rev
   c. If version spec → query registry JSON
   d. Cache in ~/.sfpm/registry/@author/name/version/
3. Create symlink or copy src/ → project's vendor/ dir
4. Update import resolution: @asep/pkg resolves to vendor/@asep/pkg.sfpp
```

---

## 7. Example: Full Manifest

```toml
[package]
name = "sensor-dashboard"
version = "0.3.0"
edition = "2026"
description = "IoT sensor dashboard with HAL integration"
license = "MIT"
authors = ["Jane Doe <jane@example.com>"]
repository = "https://github.com/jane/sensor-dashboard"

[dependencies]
asep_http = "1.2"
asep_json = { git = "https://github.com/asep/json.sfpp", tag = "v0.5.1" }
asep_cli = { path = "../asep-cli" }

[dev-dependencies]
asep_test = "0.1"

[build]
entry = "src/main.sfpp"
target = "native"
opt-level = 2
unsafe = true

[toolchain]
sfpp = "1.0.3"
```
