# Markdown parsing

This directory contains the Markdown parsing pipeline and its parse-result
types.

- `markdownparser.{h,cpp}` contains the native compatibility parser and
  editor syntax helpers for headings, links, images, and table rows.
- `markdownparserbackend.{h,cpp}` defines the backend contract, native
  adapter, and document-facing parse service.
- `md4cmarkdownparserbackend.{h,cpp}` contains the isolated MD4C callback
  adapter and its conservative source-range bridge.
- `tablesourcemapper.{h,cpp}` maps complete raw tables to exact per-row
  QString cell ranges and delimiter-row alignments, rejecting ambiguous
  inline-code delimiters and inconsistent column counts.
- `blockstructure.{h,cpp}` identifies document-level Markdown structures
  such as fenced code blocks and GFM tables.
- `formatdata.{h,cpp}` stores the parsed fragments, source-character mask,
  link/image metadata, and coordinate information consumed by rendering.

The document layer uses `MarkdownParseService` for block parsing. When MD4C >= 0.5.0 is available through pkg-config, or when
`REMINI_FETCH_MD4C=ON` fetches the pinned v0.6.0 source, the service selects
`Md4cMarkdownParserBackend`. Otherwise it selects the native backend. Normal
builds do not fetch dependencies. The MD4C adapter currently owns ATX heading and common inline emphasis, strong,
strikethrough, and code-span parsing when its callback text can be mapped
unambiguously to the source `QString`. Task-list items deliberately fall back to the native parser because the
editor's checkbox metadata has additional rendering, cursor, and undo/redo
contracts that MD4C's task marker alone does not satisfy.
Ambiguous delimiter runs, links, images, all task-list items, inline table
cell formatting, existing result objects, and any failed mapping fall back to
the native backend for that block. `BlockStructureScanner` now passes each
complete table source to the isolated MD4C validator. The validator compares
MD4C column/row counts and per-cell alignments with the source mapper; its
result and exact per-row cell ranges are retained on
`BlockStructure::md4cValidated` / `BlockStructure::sourceTable`. The ranges are
row-local QString offsets; rendering and cell formatting still use Remini's
native table pipeline.

Editor syntax helpers such as fence detection, table detection, and blockquote
continuation remain on `MarkdownParser`; they are not backend-specific parsing
operations and must not depend on the selected backend. MD4C-specific types and
callbacks must remain confined to `md4cmarkdownparserbackend.cpp`.

`MarkdownParser` remains a text-only parser and must not depend on
`QTextBlock`, `QTextDocument`, or widget classes. `BlockStructureScanner`
is the document-aware structural parsing stage and may inspect a
`QTextDocument`. Keep visual formatting and document mutation outside this
directory.

The parser and renderer communicate through `FormatData`; this shared value
contract does not create an implementation dependency from parsing to
rendering. Keep source offsets and masks in the original QString coordinate
system. Do not introduce an intermediate UTF-8/UTF-16 position map.

The module's tests live in `CatchTests/markdownparser_tests.cpp` and build as
the dedicated `MarkdownParsingTests` executable. That target does not link Qt
Widgets or construct a `QApplication`, so parser tests can run headless and
independently of the GUI suite.

Comments in this module must be written in English.
