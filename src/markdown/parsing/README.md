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


## Table component boundary

The table component is being extracted incrementally:

- `tables/markdowntablemodel.{h,cpp}` builds a UI-independent snapshot from
  validated source rows and exact row-local cell ranges.
- `tables/markdowntablerenderer.{h,cpp}` owns table-grid and hover-row
  painting; `MkEdit` delegates that drawing and supplies viewport state.
- `tables/markdowntableserializer.{h,cpp}` serializes edited cell contents
  back to canonical GFM while preserving alignment and safely escaping pipes.
- `TableData` remains a compatibility adapter for existing inline formatting
  and source reveal until cell interaction, serialization, and undo/redo move
  into the component.

The model and renderer are implemented, but the full WYSIWYG editing component
is not yet complete. Markdown remains the single persisted source; do not add a
second persistent copy of table content.

## WYSIWYG table interaction (incremental rollout)

Table rows remain rendered while the pointer or text cursor moves through them. Hover feedback is a viewport paint operation and must not reveal Markdown pipes or change row geometry. The raw Markdown document remains the persistence source; TableData and validated row-local source ranges are metadata for editing and source synchronization.

The next architectural step is a dedicated table editing model and controller, not replacing the source document with HTML:

- Keep Markdown source as the single persisted representation.
- Parse a complete table into a table model (header, delimiter alignment, body rows, and cell source spans).
- Render the model through a stable table layout with per-column geometry, alignment, and row hit-testing.
- Edit a cell through a cell editor that owns a small inline Markdown document; commit the edited cell back through a source-aware serializer.
- Apply row/column operations as one undo command with a source snapshot and cursor anchor; never mutate delimiter syntax independently of the table.
- Preserve unknown or unsupported cell syntax verbatim. Fall back to the current native row editor when source spans are ambiguous.

The preferred long-term rendered editor is Qt's native QTextTable inside the existing QTextDocument. A QTableView overlay is reserved for a future large-table virtualization case because it would require separate focus, selection, clipboard, and undo integration. The first implementation continues to use the existing QTextDocument rows so cursor mapping, copy/paste, and undo/redo remain compatible. See docs/table-rendering-design.md for the full migration plan.

TODO(remini): replace tab-stop-based column layout with a table layout object that computes per-column widths and applies left/center/right alignment.
TODO(remini): add dedicated cell-level undo commands before enabling structural row/column insertion and deletion.
TODO(remini): add interaction tests for hover, cursor entry, selection, and source round-tripping before enabling a separate table widget.


### Strict MD4C source mapping

MD4C text callbacks are mapped sequentially at the current `QString` cursor. The adapter does not search forward for matching text or skip arbitrary delimiter characters. Span entry and exit callbacks must match the exact opening and closing delimiter runs; otherwise the entire MD4C candidate is discarded and the native backend handles the block. This intentionally sends entity normalization and other source transformations to the fallback path rather than guessing editor offsets.
