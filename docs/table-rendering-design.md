# WYSIWYG Markdown Table Rendering Design

## Implementation status

The first component extraction is in place:

- `MarkdownTableModel` is a UI-independent snapshot built from validated
  source rows and row-local cell ranges. It preserves row kinds, cell text,
  source ranges, and delimiter alignment.
- `MarkdownTableRenderer` owns table-grid and hover-row painting. `MkEdit`
  now delegates grid painting and supplies viewport state plus the row
  visibility predicate.
- `MarkdownTableSerializer` converts edited cell content to canonical GFM
  source, escapes pipes outside inline code, preserves column alignment, and
  rejects multiline or ambiguous code-span content instead of guessing.
- `MarkdownTableInteraction` contains the UI-independent cell-navigation
  policy. It skips the delimiter row, handles forward/backward movement, and
  reports when forward navigation needs a new body row. It is currently a
  tested policy component; `MkEdit` does not yet route Tab through it.
- The existing `TableData` remains a compatibility adapter for the current
  document-block formatting pipeline. The model is not yet the editor's
  persistent state and the renderer does not yet own cell text layout.

Still pending before switching to a fully independent WYSIWYG table editor:
cell focus integration, model-to-source synchronization, atomic table undo/redo,
clipboard operations, and integration of a native Qt table editing surface.
The navigation policy is implemented and unit-tested, but it is not yet wired
into the widget's keyboard event path. These are intentionally not claimed as
complete.

## Goals

- Keep the Markdown source as the only persisted representation.
- Show a stable, formatted table when the pointer enters it and while a cell is being edited.
- Do not reveal pipe syntax, delimiter rows, or alignment markers during ordinary table interaction.
- Preserve inline Markdown formatting, selection, IME input, copy/paste, cursor restoration, and the custom undo/redo stack.
- Avoid HTML as an intermediate representation and avoid a document-wide UTF-8/UTF-16 offset map.

## Assessment of the reference project

The companion upupwrite/table repository is a useful prototype for separating a pipe table into a structured value: headers, column alignments, and body rows. That data-oriented boundary is worth keeping.

It is not a UI/editor implementation. Its current parser is a small standard-library parser and should not be copied as the production parser: it does not expose Qt-native source spans, does not provide an editor model or rendering lifecycle, and its row splitting is not sufficient for Remini's code-span and source-position requirements. Remini should retain MD4C for whole-table semantic validation and TableSourceMapper for exact row-local QString cell ranges.

## Recommended architecture

Use Qt's native QTextTable as the *rendered editing surface* inside the existing QTextDocument. Do not use QTableView as the primary editor and do not replace the raw Markdown with HTML.

The application already has two document roles:

1. rawDocument: original Markdown used for saving and source round-tripping;
2. QTextDocument: editable, formatted view shown by QTextEdit.

A QTextTable fits the second role well: Qt provides cell hit-testing, native text selection, keyboard navigation, IME, layout, borders, column widths, and per-cell alignment. A QTableView overlay would require a second editing widget, focus/selection hand-off, custom clipboard behavior, and a separate undo integration layer. It remains an option only if very large tables later require model/view virtualization.

### Components

- TableSourceMapper: parses source rows and returns row-local cell spans. It remains the source-position authority.
- Md4cMarkdownParserBackend: validates complete table semantics and alignment. It does not render cells.
- MarkdownTableModel: value object containing header cells, body cells, alignment, source row indices, and cell spans. It must not depend on widgets.
- MarkdownTableRenderer: creates a QTextTable in the rendered QTextDocument and applies table/cell formats.
- MarkdownTableSerializer: serializes the edited QTextTable back to GFM while preserving escaped pipes and unsupported source fragments where possible.
- MarkdownTableEditCommand: stores before/after table source snapshots and a logical cell/character anchor for the custom undo/redo stack.

The parser/model/renderer/serializer remain separate. The QTextTable is a view/editing representation, never the saved source of truth.

## Interaction model

- Hovering a table only paints hover feedback; it never changes Markdown visibility or table geometry.
- Moving the actual text cursor into a table row can reveal that row for the existing source-based edit path; pointer hover alone does not reveal pipe syntax.
- A cell is edited as ordinary text in the existing QTextEdit. Inline Markdown formatting is represented by QTextCharFormat in the cell.
- Structural operations (insert/delete row or column) are explicit table commands. They update the model, QTextTable, source serializer, and undo snapshot as one transaction.
- Clicking outside the table returns to ordinary Markdown block behavior.
- An explicit source-mode command may reveal the raw Markdown table for users who want to edit syntax directly.

## Source and cursor mapping

Do not calculate one global UTF-8-to-UTF-16 map. Keep mappings local to each source row and cell:

- Each cell stores its source row and end-exclusive QString range.
- A logical editor anchor is (table id, row, column, cell-local UTF-16 position).
- Conversion to a source position happens only for the affected cell/row using its current source span.
- After a cell edit, serialize that cell and recompute only its row's ranges. If the row becomes ambiguous, invalidate its ranges and fall back to native source parsing for that table.
- For cells with syntax the serializer does not understand, retain the original source fragment until the user edits that cell. Never silently normalize unrelated cells.

## Incremental rollout

### Phase A — stable visual interaction (incremental)

Keep the existing row-based QTextDocument representation. Pointer hover paints feedback in the viewport without changing layout or revealing pipe syntax. Cursor entry still uses the existing source-based row editing path, so the active row may reveal its Markdown. This is a compatibility stage, not the final WYSIWYG interaction model.

### Phase B — table model and layout

Introduce MarkdownTableModel and a layout object that owns column widths, row heights, alignments, padding, and hit-testing. Replace tab-stop assumptions incrementally. Keep current QTextBlock rows until the layout tests pass.

### Phase C — QTextTable rendering

Render complete validated tables as QTextTable objects in the view document. Keep rawDocument unchanged. Add source-row/cell metadata to the table and cells using Qt user data / QTextFormat properties. Preserve inline formatting by populating cells with QTextCursor and QTextCharFormat, not HTML.

### Phase D — source serializer and editing commands

Serialize cell edits to GFM and synchronize only the affected table in rawDocument. Add one atomic custom undo command per cell or structural table operation. Restore the logical cell anchor after edits and undo/redo.

### Phase E — remove legacy row layout

Only after round-trip, cursor, clipboard, and undo tests pass should the tab-stop-based row renderer be removed. Keep a compatibility fallback for tables with ambiguous source mapping.

## Required tests

- Parse/render/serialize round-trip for escaped pipes, pipes inside code spans, optional outer pipes, empty cells, uneven rows, alignment, entities, CJK, supplementary-plane characters, and CRLF.
- Inline formatting in cells: emphasis, strong, strikethrough, code, links, and images.
- Mouse hover and cursor entry never reveal Markdown source or change row geometry.
- Keyboard navigation, selection across cells, copy/paste, IME composition, and drag selection.
- Cell text edits and structural row/column edits round-trip to valid GFM.
- Undo/redo restores source, rendered cells, selection, and logical cell anchor.
- Font/zoom/resize changes recompute layout without modifying source.
- Malformed or ambiguous tables preserve their original source and use the native fallback.

## Explicit TODOs / non-goals for the first rollout

- TODO: connect MarkdownTableInteraction to the widget's Tab / Shift+Tab event path after cell source-to-view cursor mapping is available.
- TODO: connect the independent layout object to the table renderer and add viewport-aware wrapping.
- TODO: implement QTextTable rendering and per-cell QTextCharFormat population.
- TODO: implement a source-preserving cell serializer before enabling QTextTable editing.
- TODO: implement atomic table edit commands and logical cell anchors.
- TODO: keep merged cells and multi-paragraph cells out of scope; GFM pipe tables do not define them.
- TODO: do not remove the native row renderer until the full test matrix passes.


### Atomic table edit history bridge

`MkTextDocument::pushTableEditUndo()` now provides the transaction boundary for
future table-cell editing. A table component captures the complete raw Markdown
before editing, applies the serialized replacement to the document, and commits
the before-snapshot through this method. The existing document-owned
`QUndoStack` remains the only undo history; no parallel table stack is created.
The command captures the already-applied raw source as its redo snapshot, so one
table operation is undone or redone as one full-source transaction.

This is an integration seam, not a completed WYSIWYG editor. The caller must
still provide a valid logical cursor anchor and must only call the method after
the source replacement has been applied successfully. Cell-to-document cursor
mapping, selection, clipboard operations, and live `QTextTable` editing remain
separate follow-up work.


### Phase B — independent geometry model (started)

`MarkdownTableLayout` is now a UI-independent geometry component. It measures
column widths from cell text and the supplied font, computes row heights, skips
the structural delimiter row, and exposes cell rectangles plus point-to-cell
hit testing. It keeps the original model row indices so geometry never changes
the source-row identity.

Column and row prefix coordinates are precomputed during rebuild. Cell rectangle lookup uses binary search for the source-row index and constant-time column offsets; hit testing uses binary search over both prefix arrays. Rebuild validates finite, non-negative padding and finite measured dimensions before committing the new snapshot, so a rejected rebuild leaves the previous valid layout intact.

The current layout deliberately measures intrinsic, unwrapped content and does not impose a viewport width. Text wrapping, minimum/maximum widths, horizontal overflow policy, and resize behaviour remain future work. The layout is not yet connected to `MkEdit`; the current renderer remains unchanged. Focused tests cover delimiter-row omission, shared cell boundaries, row boundaries, outside points, null hit-test output, and non-finite padding.


### Phase B — viewport constraints and wrapping

The independent layout now accepts an options snapshot for viewport width,
minimum and maximum column widths, cell padding, and wrapping policy. Preferred
column widths are measured from the font metrics and capped by the configured
maximum. When the preferred total exceeds the viewport, columns shrink
proportionally but never below their minimum width; if the viewport is narrower
than the sum of minimum widths, the layout intentionally overflows horizontally
rather than collapsing cells.

With wrapping enabled, each visible row height is computed from the widest
wrapped cell using Qt font metrics. Disabling wrapping retains a single-line
row height. This remains a geometry-only component: the renderer has not yet
been connected to these constraints, and painting/selection still use the
existing document path. Tests cover wrapped versus unwrapped row heights and
the minimum-width overflow policy.


### Wrapping edge cases

The layout uses Qt's word-wrap and anywhere-wrap flags together so long
unbroken tokens (for example, long identifiers or URLs) do not force a cell to
paint outside its measured width. This is a geometry policy only; the current
QTextDocument-backed editor still owns visible text layout. The independent
layout must not be wired into grid painting alone, because doing so before the
text renderer adopts the same cell geometry would create a mismatch between
painted text and hit-test boundaries.

### Renderer integration gate

Before replacing the current table-grid path, the renderer must consume one
shared layout snapshot for both text and grid painting. The adapter must retain
source-row identity, map cell rectangles back to original source ranges, and
cover CJK, emoji, explicit newlines, and long unbroken tokens. A grid-only
migration is explicitly rejected because it would make the visual and
interactive geometry disagree.
