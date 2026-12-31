# Code layout and function ownership

Remini is split by responsibility. Keep a feature's implementation beside its
interface and avoid adding new application code to the repository root.

Related documents:

- [markdown-parsing.md](markdown-parsing.md) — how Markdown is parsed, masked,
  rendered, and synced back to the raw source.
- [build-and-packaging.md](build-and-packaging.md) — requirements, CMake
  options, Catch2 resolution, test commands, and release packaging.
- [keyboard-shortcuts.md](keyboard-shortcuts.md) — editor shortcuts and
  gestures.
- [cross-platform-development.md](cross-platform-development.md) — platform
  support matrix and cross-platform practices.

## Source layout

- `src/app/` — application entry point, main window, view orchestration, startup
  text, theme definitions, and application event filtering.
- `src/markdown/` — Markdown editor, document model, shared data, and pipeline
  orchestration.
  - `parsing/` — all Markdown parsing code: `MarkdownParser`,
    `BlockStructureScanner`, and `FormatData`. The text parser remains
    independent of Qt document/widget APIs; the structural scanner is the
    document-aware parsing stage.
  - `rendering/` — presentation. `MarkdownRenderer` consumes parsed metadata
    and applies Qt character/block formats; it must not parse Markdown syntax.
  - `mktextdocument.{h,cpp}` — owns rendered/raw documents and coordinates
    structure scanning, parsing, rendering, and source synchronization.
  - `mkedit.{h,cpp}` — editor interaction, keyboard handling, and selection.
  - `blockdata`, `tabledata`, `linedata` — Qt document user data.
  - `editcommand.{h,cpp}` — undo/redo commands backed by value snapshots.
  - `blocksupport.h` / `blockrenderer.h` — shared positional contract and
    validated QTextCursor range operations.
  - `markdownconnections.{h,cpp}` — centralized editor/document connections.
  - `highlighter.{h,cpp}` — syntax highlighting for code blocks and search.
- `src/app/theme.h` — `MarkdownPalette` and application style definitions.
- `src/navigation/` — file-tree model and navigation interactions.
- `src/search/` — background text/file search worker.
- `src/settings/` — settings dialog and settings-specific notes.
- `src/widgets/` — reusable dialogs and controls.
- `src/platform/` — operating-system integration, including global hotkeys.
- `resources/` — Qt resources and image assets.
- `CatchTests/` — automated tests: `MarkdownParsingTests` for the text-level parsing
  module (no QApplication) and `CatchTests` for document/editor GUI integration.

## Markdown pipeline boundaries

The parser and renderer are separate modules with a shared data contract:

- `BlockStructureScanner` recognizes document-level structures such as code
  fences and GFM tables.
- `MarkdownParser::parseBlock` recognizes inline/block syntax and writes
  fragments, replacements, and masks into caller-owned `FormatData`.
- `MarkdownRenderer` applies the visual representation of those fragments. It
  does not recognize syntax or depend on `MarkdownParser`.
- `MkTextDocument` owns the sequencing and document mutation. It decides
  when a block is parsed or rendered, tracks cursor/selection/hover state, and
  synchronizes the rendered document with the raw source.
- `BlockRenderer` validates block/document relationships, clamps inclusive
  character ranges, and converts them to the exclusive-end convention used by
  `QTextCursor`.
- `FormatData` is the boundary between parsing and rendering. Keep it focused
  on value data rather than parser or widget behavior.

The intended dependency direction is:

```text
MkEdit / MkTextDocument
        | orchestration
        +------> MarkdownParser ------+
        |                             |
        |                         FormatData
        |                             |
        +------> MarkdownRenderer <---+
        |
        +------> BlockStructureScanner
```

The renderer must never call the parser. `MarkdownParser` must not access
`QTextDocument`, `QTextBlock`, or widget APIs; only the document-aware
`BlockStructureScanner` inspects document blocks. This keeps inline syntax
tests independent of rendering and makes the rendering layer reusable.

## Undo / redo

- `EditSnapshot` is a plain-value snapshot captured by `MkEdit` before an
  edit is committed; `EditRestore` is the value returned after undo or redo.
- `EditCommand` depends on `MkTextDocument`, not on pointers into the editor.
- The undo stack lives in `MkTextDocument`.

## UI and navigation

- `MainWindow` owns top-level window behavior and application theme changes.
- `ViewsHandler` coordinates editor/navigation views and relays UI events.
- `NavigationProxyModel` handles filesystem-model filtering and file operations.
- `NavigationView` handles tree-view interaction and emits intent signals.

## Settings

- `SettingsKeys` defines hierarchical `QSettings` paths under
  `editor/`, `workspace/`, and `appearance/`.
- Application code must use these constants rather than duplicating key strings.
- Application-wide theme application remains owned by `MainWindow`.

## Guidelines for new code

1. Put all Markdown syntax parsing, document-structure recognition, and
   parse-result data in `src/markdown/parsing/`.
2. Put rendering-only implementation in `src/markdown/rendering/`.
3. Prefer names that describe results or side effects.
4. Keep parsing, range validation, document mutation, and UI orchestration
   separate.
5. Document non-obvious invariants and failure behavior.
6. Update CMake, tests, benchmarks, and documentation when moving files.
7. Write source-code comments in English.
