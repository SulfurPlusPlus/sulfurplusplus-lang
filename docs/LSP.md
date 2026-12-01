# Sulfur++ Language Server (`sulfur-lsp`)

`sulfur-lsp` is a self-contained Language Server Protocol (LSP 3.17) server for
the Sulfur++ language, implemented in `src/tools/lsp.cpp`. It speaks JSON-RPC
2.0 over the standard LSP stdio transport.

## Launching

```
build/sulfur-lsp
```

The server reads framed messages from **stdin** and writes framed messages to
**stdout**. Nothing other than protocol traffic is ever written to stdout, so it
is safe to attach any LSP client.

The VS Code extension in `vscode-extension/` does **not** currently launch this
binary (see *Client status* below).

## Transport & framing

* Headers are read line-by-line (LF or CRLF) until a blank line.
* `Content-Length` gives the exact body size in bytes; the body is then read
  verbatim (UTF-8 JSON). Unknown headers are tolerated and ignored.
* EOF on stdin terminates the server cleanly (no busy loop, no deadlock).

## Protocol behaviour

* Every response echoes the request `id` **exactly**, preserving its JSON type
  (numeric ids stay numeric, string ids stay quoted). This is why the built-in
  JSON layer keeps the original textual form of numbers.
* Messages without an `id` are notifications and **never** produce a response.
* Unknown request methods reply with JSON-RPC error `-32601`; unknown
  *notifications* are silently ignored.
* `$/cancelRequest` and other `$/…` messages are ignored.

Handled methods:

| Method | Kind | Result |
| --- | --- | --- |
| `initialize` | request | capabilities + `serverInfo` |
| `initialized` | notification | — |
| `shutdown` | request | `null`; further requests get error `-32600` |
| `exit` | notification | process exits (`0` if shutdown was seen, else `1`) |
| `textDocument/didOpen` | notification | publishes diagnostics |
| `textDocument/didChange` | notification | applies edits, publishes diagnostics |
| `textDocument/didClose` | notification | drops document, publishes empty diagnostics |
| `textDocument/completion` | request | `CompletionList` |
| `textDocument/hover` | request | `Hover` or `null` |
| `textDocument/definition` | request | `Location` or `null` |
| `textDocument/documentSymbol` | request | `DocumentSymbol[]` |

## Capabilities

```jsonc
{
  "textDocumentSync": { "openClose": true, "change": 2 },
  "completionProvider": { "triggerCharacters": [".", ":", "?"], "resolveProvider": false },
  "hoverProvider": true,
  "definitionProvider": true,
  "documentSymbolProvider": true
}
```

## Text sync & position encoding

* Sync kind is **Incremental** (`change: 2`). `didChange` applies each
  `contentChanges` entry in order. A change **with** a `range` is a
  range-based edit; a change **without** a `range` replaces the whole document
  (valid per spec for both sync modes).
* **Position encoding: UTF-16 code units** (the LSP default). The `character`
  field of an LSP position counts UTF-16 code units on that line, *not* bytes
  and *not* Unicode code points. The server converts positions to byte offsets
  (and back) accordingly, never splitting a surrogate pair. For pure-ASCII
  source this is identical to a character/byte offset.
* Documents are stored per `uri`; text is always replaced or spliced in place,
  so no stale text is ever kept.

## Diagnostics

On `didOpen` and `didChange` the server runs the lexer, parser and
`SemanticAnalyzer` for the document and publishes `textDocument/publishDiagnostics`.
A fresh (possibly empty) array is always published so stale diagnostics clear.

* Lexer / parser errors (`LexError`, `ParseError`) and semantic errors raised
  as exceptions (`SemanticError`, `TypeError`) become diagnostics using the
  exception's `line`/`col`.
* Diagnostics collected by `SemanticAnalyzer::getDiagnostics()` are translated
  too.
* Ranges are 0-based. `severity` is `1` for errors, `2` for warnings, `3` for
  notes; the diagnostic code is passed through as the `code` field; `source` is
  `sulfur-lsp`.

## Features

* **completion** — returns a `CompletionList`. The static keyword/type/snippet
  list is used by default. When the caret sits immediately after `Receiver.`
  and `Receiver` resolves to a class or struct declared in the document, that
  type's members are offered instead.
* **hover** — resolves the identifier under the cursor via the per-document
  symbol index and returns a markdown code block with its signature/kind (and
  declared type when known). Returns JSON `null` when the cursor is not on a
  known symbol.
* **definition** — resolves the identifier under the cursor to its declaration
  and returns a single `Location`, or `null` if unresolved.
* **documentSymbol** — walks the AST and returns `Function` / `Class` / `Struct`
  / `Interface` / `Variable` / `Module` symbols; class members are returned as
  child symbols.

## Known limitations

* AST nodes (`include/ast.hpp`) carry only a **start line** and no columns and
  no end positions. Consequently:
  * symbol `range.end` is derived heuristically (the deepest line reachable in
    that subtree); it is a best-effort span, not an exact closing brace.
  * hover `range` / definition `range` use the token name length starting at
    column 0 of the declaration line.
* The symbol index is built from the AST (top-level declarations plus class and
  struct members) and does not model full lexical scoping, so a name shadowed in
  an inner scope still resolves to the outer/last definition.
* `Receiver.` completion only resolves receivers that are themselves class or
  struct **type names**; resolving a variable's runtime class is not attempted
  and falls back to the full list.

## Client status (`vscode-extension/`)

`package.json` declares the extension as providing "syntax highlighting, LSP
integration, and debugging support", but the extension directory contains only
`package.json`, `language-configuration.json`, `snippets.json`, a TextMate
grammar and an icon. There is **no `main` entry point, no client source, and no
`contributes.configuration` setting for a server path/arguments**, and nothing
references `sulfur-lsp`. As shipped, the extension therefore does **not** spawn
`sulfur-lsp`. Wiring the client (or a `vscode-languageclient` client plus a
server-path setting) is outside this change.
