# Markdown module

This module contains the Markdown editor, document model, syntax parser,
rendering layer, and undo/redo support.

Full behaviour reference: [../../docs/markdown-parsing.md](../../docs/markdown-parsing.md).
Layout and ownership rules: [../../docs/architecture.md](../../docs/architecture.md).

## Directory structure

| Directory | Responsibility |
| --- | --- |
| `parsing/` | All Markdown parsing code: inline syntax parsing, document-level structure scanning, and parse-result data. |
| `rendering/` | Presentation of parsed metadata through Qt character/block formats and symbol visibility operations. |
| Root files | Editor integration, Qt document user data, editing commands, and pipeline orchestration. |

## Core files

| File | Responsibility |
| --- | --- |
| `mkedit.{h,cpp}` | `QTextEdit` subclass: key handling, block painting, context menu, mouse hit-testing, undo snapshot capture. |
| `mktextdocument.{h,cpp}` | `QTextDocument` subclass: owns rendered/raw documents, undo stack, and parse/render orchestration. |
| `parsing/markdownparser.{h,cpp}` | Plain-text Markdown syntax parsing; no Qt document or widget dependency. |
| `parsing/blockstructure.{h,cpp}` | Document-level recognition of fenced code blocks and GFM tables. |
| `parsing/formatdata.{h,cpp}` | Parse-result data: fragments, masks, link/image metadata, and source/rendered position mapping. |
| `rendering/markdownrenderer.{h,cpp}` | Rendering primitives; consumes parsed metadata and does not parse Markdown syntax. |
| `blockdata.{h,cpp}`, `tabledata.{h,cpp}`, `linedata.{h,cpp}` | Qt document user data for structural blocks and rows. |
| `blocksupport.h`, `blockrenderer.h` | Shared block range contract and validated QTextCursor range operations. |
| `editcommand.{h,cpp}`, `edittypes.h`, `selectrange.h` | Undo/redo commands and editing value types. |
| `formatcollection.h` | Character-format collection built for each render pass. |
| `markdownconnections.{h,cpp}` | Centralized editor/document signal connections. |
| `highlighter.{h,cpp}` | `QSyntaxHighlighter` for code blocks and search matches. |

Parser and renderer headers are included through their explicit `parsing/` and
`rendering/` paths.

## Pipeline and ownership

1. `BlockStructureScanner` identifies document-level structures such as code
   fences and GFM tables.
2. `MarkdownParser` reads plain text and writes syntax metadata to
   `FormatData`. It does not mutate a document.
3. `MkTextDocument` owns and attaches the resulting metadata.
4. `MarkdownRenderer` applies presentation to the Qt document using that
   metadata. It does not inspect or parse Markdown syntax.
5. The raw document remains the source of truth for saving.

The parser and renderer communicate through shared value data, not through
implementation dependencies. Avoid extra copies of block text or parse results
when extending this pipeline.

## Rules for changes

1. Keep all syntax recognition, block-structure scanning, and parse-result data
   in `parsing/`; keep visual formatting in `rendering/`.
2. The parser accepts plain block text and only marks characters; it never edits
   text or accesses a document.
3. The renderer must not include or call `MarkdownParser`.
4. Keep `FormatData::mask` sized to the source block length.
5. Never convert inclusive spans to `QTextCursor` positions outside
   `BlockRenderer`.
6. After rendering, `rawDocument` must still round-trip file content exactly.
   Inline images collapse to one object character, so use
   `FormatData::collapsedCharsBefore()` and `imageSpans()`.
7. Add a regression test for each valid case and its nearest invalid case.
8. Write all source-code comments in English.

## Tests

The parsing module has its own target, `MarkdownParsingTests`, which does not
construct a `QApplication`. The remaining suites live in `CatchTests`.

```sh
./build/CatchTests/MarkdownParsingTests "[MarkdownParser]"
./build/CatchTests/CatchTests "[MkTextDocument]"
./build/CatchTests/CatchTests "[MkEdit]"
./build/CatchTests/CatchTests "[Table]"
./build/CatchTests/CatchTests "[EditCommand]"
```
