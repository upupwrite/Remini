# Markdown parsing and rendering

This document describes how Remini turns Markdown source into the rendered text
you see in the editor, how editing operations are derived from that parse, and
how the original source is preserved for saving.

It is the reference for anyone changing syntax support. For the module layout
see [architecture.md](architecture.md); for build and test setup see
[build-and-packaging.md](build-and-packaging.md). For reproducible parser
performance measurements, see [the benchmark guide](../benchmarks/README.md).

---

## 1. Design goals

Remini is an editor, not a preview pane. Three constraints shape the whole
design:

1. **The document you edit is the rendered document.** There is no split view.
   Formatting markers (`**`, `#`, `` ` ``, …) are *deleted* from the visible
   text of every block that is not being edited.
2. **The original source must survive.** Deleting markers is destructive, so
   the untouched Markdown lives in a second, hidden `QTextDocument`
   (`rawDocument`).
3. **The block under the cursor shows its source.** When the cursor enters a
   block, that block is rebuilt from the raw source so the user can edit real
   Markdown characters.

Everything else — fragment lists, the hidden-character mask, hit-test maps, and
validated table metadata — is bookkeeping that makes those three rules work.

> **Implementation status (2027-01-02):** the parser backend boundary and the
> isolated MD4C adapter are merged. MD4C currently handles a conservative inline
> and heading subset; unsupported or ambiguous source mappings fall back to the
> native parser. Complete-table MD4C validation is active, but native table
> parsing, rendering, editing, and source synchronization remain authoritative.
> The pure-text table renderer now measures pixel geometry and applies supported
> column alignments. The independent table model, layout, serializer, renderer,
> and navigation policy exist incrementally, but a fully integrated WYSIWYG
> table editor is not complete.

---

## 2. Two documents, one source of truth

| Document | Type | Contains | Purpose |
| --- | --- | --- | --- |
| Rendered document | `MkTextDocument` (a `QTextDocument`) | Formatted, marker-free text | What the user sees and edits |
| Raw document | `QTextDocument` member `MkTextDocument::rawDocument` | Verbatim Markdown | What gets written to disk |

`rawDocument` is the **source of truth** for the file content.
`MkTextDocument::rawText()` and `rawBlockText(blockNo)` expose it to the editor
without handing out the whole document.

Ownership:

```
MkEdit (QTextEdit)
  └── MkTextDocument (QTextDocument)
        ├── rawDocument (QTextDocument)
        ├── undoStack (QUndoStack of EditCommand)
        └── parser (MarkdownParser instance)
```

Rendering helpers (`MarkdownRenderer`, `BlockRenderer`) are stateless and take
the document or block they operate on.

---

## 3. Pipeline at a glance

```
                        setPlainText(source)
                                 │
                 ┌───────────────┴────────────────┐
                 │                                │
        rendered = source                 rawDocument = source
                 │
        identifyUserData()  ── per block ──► attach user data
                 │
    ┌────────────┴─────────────┬──────────────────────┐
    │                          │                      │
 fenced code fence      horizontal rule          everything else
 (`^ {0,3}```.*$`)         (`^---$`)                  │
    │                          │             MarkdownParser::parseBlock
 BlockData                LineData                   │
                                              FormatData (fragments + mask)
                                                       │
                                        cursor leaves the block
                                                       │
                                    MarkdownRenderer: apply formats,
                                    delete masked characters
                                                       │
                                              marker-free rendered text
```

Two entry points decide *which* block gets re-rendered:

| Call | When | Scope |
| --- | --- | --- |
| `applyAllMkDataHandle(blockNo)` | Structure-changing edits (Enter, paste, multi-line delete) | Re-parse every block's user data, then re-render all of them |
| `removeAllMkDataHandle(blockNo)` | Before a structural edit | Rebuilds the rendered document from the raw source, then re-classifies every block so Enter can continue a table/quote/list |
| `applyMkSingleBlockHandle(blockNo)` | Single-block text edits | Re-parse and re-render one block |
| `cursorPosChangedHandle(range)` | Cursor/selection moved | Hide the blocks the cursor left, show the block(s) it entered |

---

## 4. Data model

### 4.1 Per-block user data

Every `QTextBlock` in the rendered document carries exactly one
`QTextBlockUserData` subclass:

| User data | Meaning | Set by |
| --- | --- | --- |
| `BlockData` | Part of a fenced code block (`start`, `content`, `end`), plus the fence's first/last block numbers and hidden state | `identifyUserData` |
| `LineData` | A horizontal rule (`---`) | `identifyUserData` |
| `FormatData` | Any block containing inline/block Markdown fragments | `MarkdownParser::parseBlock` |
| `TableData` | One row of a GFM pipe table. Derives from `FormatData`, so all
  fragment/mask machinery still applies, and adds row kind, column count,
  alignments, shared tab stops and the table's block range | `identifyUserData` |

A block with **no** user data has nothing to format (plain text) and is simply
reset to default styling.

Inspection helpers on `MkTextDocument`:

```cpp
for (auto it = doc.checkMarkPosBegin(); it != doc.checkMarkPosEnd(); ++it)   // (block, pos)
for (auto it = doc.linkPosBegin();     it != doc.linkPosEnd();     ++it)     // (block, start, end, title)
```

Both lists are (re)built during rendering and are used for mouse hit-testing.

### 4.2 `FragmentData` and the format symbols

A `FormatData` owns a list of `FragmentData`, each describing **one span of the
source line** and **what it means**:

```cpp
class FragmentData : public BlockSupport
{
public:
    enum FormatSymbol
    {
        BOLD, ITALIC, STRIKETHROUGH,
        CHECK_START, CHECKED_END, UNCHECKED_END,
        HEADING1, HEADING2, HEADING3, HEADING4, HEADING5, HEADING6,
        LINK_TITLE, LINK_URL,
        CODE_SPAN,
        IMAGE,
        BLOCKQUOTE,
    };
};
```

`BlockSupport` only provides `getStart()` / `getEnd()`. Spans use **inclusive**
character offsets within the block. The conversion to `QTextCursor`'s
exclusive-end convention happens in `BlockRenderer::selectRange()` and nowhere
else.

### 4.3 The hidden-character mask

The most important structure is `FormatData::mask`, a `QBitArray` whose size is
exactly the source block length. A set bit means *"this source character is
invisible when the block is rendered"*.

```
source:   *  *  b  o  l  d  *  *
mask:     1  1  0  0  0  0  1  1
rendered: b  o  l  d
```

Because the mask is indexed by **source** offset, it also answers the reverse
question: *given a rendered cursor position, where is it in the source?*

```cpp
int FormatData::getCalculatedCursorPos(int posInBlock);   // rendered → source
```

The parser only *marks* characters. It never mutates text. Deletion happens
later, in the renderer, so a parse can be repeated at any time from the raw
block.

Per-symbol mask rules (from `FormatData::addFormat`):

| Symbol | Fragment span | Masked characters |
| --- | --- | --- |
| `**` / `__` | `start+2 … end` | opening run and closing run |
| `*` / `_` | `start+1 … end` | opening char and closing char |
| `~~` | `start+2 … end` | opening run and closing run |
| `# … ` heading | whole marker prefix | leading spaces, hashes, following spaces |
| closing `###` | — | `addMaskRange(hideStart, size-1)` |
| `- [x]` / `- [ ]` | `start … end` | the 5-character bracket group |
| `[title]` | the title text | `[` and `]` |
| `](<url>)` | — | the entire URL part |
| `` `code` `` | the code text | the backtick runs |
| blockquote `>` | whole block | leading spaces and all markers |
| image `![alt](url)` | whole expression | none — the expression is replaced by one object character |
| escape `\*` | — | the backslash only |
| autolink `<https://…>` | the URL text | the angle brackets |
| plain link `](url)` | — | the whole `(url)` part |

### 4.4 Link and image metadata

`FormatData` keeps side tables so the renderer and the raw-sync code can recover
payloads that are not visible in the text:

| Map | Key | Value |
| --- | --- | --- |
| `linkUrlMap` / `linkTitleMap` | title start offset | URL / title of `[title](<url>)` |
| `linkMapHidden` / `linkTitleMapHidden` | rendered title offset | same, for hit-testing |
| `imageUrlMap` / `imageAltTextMap` | expression start offset | destination and alt text |

### 4.5 Blockquote depth

`FormatData::blockQuoteDepth` stores how many `>` markers the line had, so the
renderer can indent nested quotes:

```cpp
blockFormat.setLeftMargin(18 * quoteDepth);
```

---

## 5. Parsing order inside one block

`MarkdownParser::parseBlock(text, ...)` runs a fixed sequence on plain block text. Order
matters, because later stages must know about earlier ones:

1. **Blockquote marker** — `blockQuoteMarkerEnd()` consumes up to three leading
   spaces plus one or more `>` markers (each optionally followed by one space)
   and registers the fragment. Result: nesting depth and mask range.
2. **ATX heading** — `insertHeadingData()` handles `#` … `######`, and also
   consumes the optional closing hash sequence.
3. **Inline code spans** — `parseInlineCodeSpans()` runs *before* everything
   else so that `` `**not bold**` `` stays literal. It returns the content
   ranges it claimed; those ranges become the first protected ranges.
4. **Backslash escapes** — `maskEscapedCharacters()` hides the marker backslash
   and protects the escaped character.
5. **Plain links** — `parsePlainLinks()` resolves `[title](url)`. Only the
   brackets and the destination are protected, so emphasis inside the title
   still works.
6. **Autolinks** — `parseAutoLinks()` resolves `<scheme://…>`.
7. **Emphasis** — `parseEmphasis()` runs a CommonMark delimiter stack, skipping
   every protected range collected so far.
8. **Links (angle form) and checkboxes** — a single left-to-right scan
   (`composeSymbolCombination`) looks at 3-character windows for
   `- [`, `x] `, ` ] `, `](<`, `(<`, `>)` and at single characters for `[`,
   `]`, `(`, `)`, `<`, `>`. Protected ranges are jumped over wholesale.
9. **Images** — `parseImages()` scans the whole line and skips matches that
   start inside a code span from step 3.
10. **Hidden fragments** — `addHiddenFormat()` is called for link titles and for
    checkbox glyph positions, converting source offsets to *rendered* offsets
    (mask bits and collapsed images are both subtracted).

> Fragments are appended in source order except for images, which are rendered
> in reverse (see §8.2).

`FormatData` is attached to the block when it has fragments **or** when the mask
hides at least one character — a line such as `\*x\*` needs masking without any
fragment.

### 5.1 Parser backend selection and source mapping

Document-facing block parsing goes through `MarkdownParseService`, which
selects an implementation of `MarkdownParserBackend`:

- `NativeMarkdownParserBackend` adapts the existing `MarkdownParser`
  implementation and remains the compatibility/fallback path.
- `Md4cMarkdownParserBackend` adapts MD4C callbacks without exposing MD4C
  headers or callback types to the document, renderer, or public parser API.
- `MarkdownParseService` owns backend selection and returns the same
  `FormatData` contract consumed by the existing rendering pipeline.

MD4C is selected when MD4C >= 0.5.0 is available through pkg-config, or when
the explicit `REMINI_FETCH_MD4C=ON` option fetches the pinned v0.6.0 source.
Normal builds do not fetch MD4C automatically. If MD4C is unavailable, the
native backend is selected.

**Current delegation boundary**

| Syntax / operation | Current owner | Reason / fallback |
| --- | --- | --- |
| ATX headings | MD4C when source ranges validate | Native fallback on ambiguous mapping |
| Emphasis and strong | MD4C when source ranges validate | Native fallback on ambiguous mapping |
| GFM strikethrough | MD4C when source ranges validate | Native fallback on ambiguous mapping |
| Inline code spans | MD4C when delimiter and source mapping validate | Native fallback on ambiguous delimiter runs |
| Task-list items | Native parser | Checkbox rendering, click, cursor, and undo/redo contract is not yet delegated |
| Links and images | Native parser | Exact source-expression and payload mapping is not yet delegated |
| Inline formatting inside tables | Native parser | Table-cell mapping is validation metadata, not a rendering migration |
| Complete GFM table structure | MD4C validation plus `TableSourceMapper` | Native table pipeline still renders and edits rows |
| Fences, blockquote continuation, editor syntax helpers | Native/document structural path | These are editor-facing operations, not delegated inline parsing |

MD4C text callbacks are mapped sequentially against the original `QString`
source. The adapter does not search ahead for matching text or skip arbitrary
delimiter characters. Opening and closing delimiter callbacks must match the
exact source runs. If a callback sequence, normalized text, entity, or
delimiter cannot be mapped with confidence, the MD4C candidate is discardedtransactionally and the native backend handles the block.

There is deliberately no HTML intermediate representation and no
document-wide UTF-8-to-UTF-16 mapping table. Source ranges remain in the
original `QString` coordinate system. See
[`src/markdown/parsing/README.md`](../src/markdown/parsing/README.md) for the
module contract and [the MD4C rollout roadmap](md4c-backend-roadmap.md) for
backend milestones.

---

## 6. Block-level constructs

### 6.1 Fenced code blocks

Detection is a single regular expression applied to the whole line:

```cpp
regexCodeBlock.setPattern(QStringLiteral("^ {0,3}```.*$"));
```

Behaviour:

- Up to three leading spaces are allowed (CommonMark).
- A fence anywhere else in prose (`` inline ``` ``) does **not** open a block.
- Any text after the opening backticks (an info string) is ignored.
- Every block between two fences gets `BlockData` with status `content`; the
  first and last get `start` / `end`.
- All blocks in the run share the same `startBlock` / `endBlock` numbers so the
  renderer can style the group as a unit.

Rendered appearance (`MarkdownRenderer::showHideCodeBlock` +
`setCodeBlockMargin`):

| Block | Treatment |
| --- | --- |
| start fence | fence line hidden, `left/right = fontSize * 7/4`, `top = fontSize` |
| content | `left = fontSize * 10/3`, `right = fontSize` |
| end fence | fence line hidden, `bottom = fontSize` |

`MkEdit::paintEvent()` draws a rounded rectangle behind the whole group using
`BlockData::getStatus()`, which is why code blocks look like cards.

### 6.2 Horizontal rule

`LineData` is attached to a block matching `^---$`. Rendering hides the text
(`hideSymbols(block, "---")`), and `MkEdit::paintEvent()` draws the rule line.
Verified: `---` renders to an empty line with a drawn separator.

### 6.3 Blockquotes

`MarkdownParser::blockQuoteMarkerEnd()` implements the marker grammar:

```
up to 3 spaces  ( '>'  [ ' ' ] )+
```

Consequences:

| Source | Rendered | Depth |
| --- | --- | --- |
| `> quoted text` | `quoted text` | 1 |
| `>no space` | `no space` | 1 |
| `   > indented` | `indented` | 1 |
| `>> nested` | `nested` | 2 |
| `> > nested` | `nested` | 2 |
| `    > code` | unchanged | 0 (four spaces start a code block) |

Styling: italic, foreground `#65727C`, background `rgba(90,120,150,20)`, and a
left margin of `18 * depth`.

`MarkdownParser::blockQuotePrefix()` returns the exact marker prefix of a line
(`"> "`, `">> "`, `"   > > "`, …). The editor uses it to continue the quote on
Enter — see §11.1.

### 6.4 ATX headings

`insertHeadingData()` accepts `#` through `######` with:

- up to three leading spaces,
- mandatory whitespace (or end of line) after the hashes,
- an optional closing sequence (`## title ##`) that is hidden, but only when it
  is preceded by whitespace.

The heading fragment's span is extended by the renderer to the end of the block
(`end = block.length() - 1`), so the whole line is styled.

Styles (relative to the base font size):

| Level | Size | Weight | Colour | Top / bottom margin |
| --- | --- | --- | --- | --- |
| H1 | `1.65 ×` | ExtraBold | `#315F91` | 12 / 8 |
| H2 | `1.42 ×` | Bold | `#3C6F9F` | 10 / 7 |
| H3 | `1.28 ×` | DemiBold | `#477DA5` | 8 / 6 |
| H4 | `1.28 ×` | DemiBold | `#477DA5` | 6 / 4 |
| H5 | `1.16 ×` | DemiBold | `#4F7188` | 5 / 3 |
| H6 | `1.00 ×` | DemiBold, italic | `#65727C` | 4 / 2 |

Setext headings (`Title` followed by `===` or `---`) are **not** supported:
`---` is a horizontal rule, and `===` is plain text.

### 6.5 Lists and checkboxes (rendering)

Rendering is fragment-based, not list-model based:

| Source | Rendered | Notes |
| --- | --- | --- |
| `- item` | `- item` | bullets are plain text; only Enter-continuation is special |
| `1. item` | `1. item` | same |
| `- [ ] task` | `☐ task` | unchecked box |
| `- [x] task` | `☑ task` | checked box |
| `- [ ] - [ ] ` | `☐☐` | two independent boxes |

The 5-character bracket group `- [x]` / `- [ ]` is masked, and the character
that follows it is replaced by `☑` / `☐` through a *hidden* fragment. Hidden
fragments are stored in rendered coordinates so clicking the glyph can find the
matching source checkbox.

### 6.6 Inline images

`MarkdownParser::parseImages()` is a hand-written scanner (not a regex) that
supports:

- `![alt](path)` — plain destination,
- `![alt](<path with spaces>)` — angle-bracket destination,
- balanced parentheses inside a plain destination,
- an optional `"title"` / `'title'` after the destination,
- backslash escapes (`\!`, `\]`, …) and nested `[...]` in the alt text.

Images are skipped when they start inside an inline code span. The rendered form
is a real `QTextImageFormat` object, so the visible character count changes
(see §8.3).

### 6.7 GFM pipe tables

Tables are a **multi-block** construct, so they follow the same pattern as
fenced code blocks: detection happens in `MkTextDocument::identifyUserData()`,
and each participating block gets a block-level user-data object.

```
| name | qty |     <- TableData::Header
| :--- | --: |     <- TableData::Delimiter  (collapsed to a separator line)
| tea  | 2   |     <- TableData::Body
```

**Detection** (`MarkdownParser::detectTable`):

1. The current block must contain an unescaped `|` (`isTableRow`).
2. The **next** block must be a delimiter row (`isTableDelimiterRow`): every
   cell must consist of hyphens with optional leading/trailing colons.
3. Header and delimiter must declare the **same number of cells**.
4. Following blocks belong to the table while they contain an unescaped `|`;
   the first blank or non-row block ends it.

If any rule fails there is no table: `a | b` followed by `c | d` stays plain
text, and a mismatched delimiter row makes both blocks plain text.

**Per-row data** (`TableData`, `src/markdown/tabledata.h`):

| Field | Meaning |
| --- | --- |
| `RowKind` | `Header`, `Delimiter`, or `Body` |
| `columnCount` | cells declared by the header |
| `alignments` | `Qt::AlignLeft` / `AlignHCenter` / `AlignRight` from the delimiter row |
| `columnWidths` | widest cell text per column, in characters |
| `tabStops` | shared pixel offsets, computed by `MkTextDocument::tableTabStops` |
| `tableStartBlock` / `tableEndBlock` | span of the whole table |

**Rendering**

The pipes are hidden and replaced — one-for-one — by a tab character
(`FormatData::addCharacterReplacement`), and the spaces the user typed around
them are masked. Because the replacement is exactly one character, the
mask/source length invariant still holds and the hide loop needs no special
case beyond "replace instead of delete".

All rows share one table-level pixel layout, so cell text starts at the same
column geometry even though the rows are separate blocks. The header
`TableData` lazily measures cell text with `QFontMetricsF`, caches per-column
pixel widths and prefix x positions, and derives alignment-aware tab anchors
from that cache. The cache is keyed by the document font and invalidated when
the table range, column count, or measured source layout changes:

```
source:     | name | qty |          rendered:  	name	qty	
            | --- | --- |                     (collapsed to a 2 px strip)
            | tea  | 2   |                     	tea	2	
```

`MarkdownRenderer::applyTableRowFormat` applies the per-column left, centre,
or right tab type, zero left/right margins, a 2 px fixed line height for the
delimiter row, and bold weight on the header row. The pure-text row path still
uses one-character pipe-to-tab replacements; it does not embed a widget or
replace the raw Markdown model.

`MarkdownTableRenderer` owns table-grid and hover-row painting, with `MkEdit`
acting as the viewport adapter. The current grid geometry is taken from the
same cached pixel column positions used to derive tab anchors, rather than
reconstructing it from character counts or a separate tab-stop list.

The pipe inside a code span is **not** converted, because the table masking step
skips protected ranges: `` | `x|y` | `` keeps its literal pipe.

Only the brackets are replaced in the rendered view; `rawDocument` always keeps
the original pipes, so saving and reopening round-trips exactly.

**Editing (same model as fenced code blocks)**

| Gesture | Behaviour |
| --- | --- |
| Caret enters a row | That row is rebuilt from its raw source, so every cell can be edited directly |
| Caret leaves the row | The row is rendered back into columns |
| Mouse hovers a row | The row is revealed for as long as the pointer stays inside the table (`tableHover = 1`), or the whole table is revealed (`tableHover = 2`) |
| Click inside a row | The caret is placed at the clicked cell: the position is mapped from rendered to source offsets |
| `Enter` in a row | Inserts an empty row with the same column count (`\|   \|   \|`), caret in the first cell |
| `Ctrl+Enter` | Leaves the table with a plain paragraph break |
| Right-click → *Copy Block / Table* | Copies the whole table source, including the pipes |

Selection is handled by the same "visible block" pass: every selected block
shows its Markdown source, so copying a selection yields pipes, not tabs.

Re-parsing a single row reuses the existing table layout
(`TableData::cloneLayout()`), so column widths and tab stops stay stable while
typing. Revealing a row never moves the caret: `cursorVisibleBlocks` records the
blocks that are visible because of the caret/selection, and only those remap the
caret position after a re-render.

**Hover mode setting**

`QSettings` key `tableHover`: `0` = off, `1` = current row (default), `2` = whole
table. It is exposed in the settings dialog (*Table Hover*) and as a checkable
context-menu item. Pointer hover is a paint operation and does not reveal pipe
syntax; the active text cursor can still reveal the source row for the existing
editing path. `MkEdit::updateHoveredTableRow` uses hysteresis to avoid
oscillation when the visible row's geometry changes.

**Grid life cycle**

`MkEdit::paintTable` draws the grid **row by row** and skips rows that currently
show their source, so cell borders disappear the moment a row is revealed and
reappear when it is rendered again. The header separator sits on the collapsed
delimiter row.

**Current limitations and migration boundary**

- Alignment is applied through Qt tab types for rows with the expected leading
  tab anchor. A table without a leading outer pipe has no leading tab at which
  Qt can position the first column's centre/right-aligned text; a future
  custom text-layout path may be needed for that edge case.
- The active row still switches to its raw Markdown source for editing, so its
  width can differ from the rendered row. Hover painting itself does not
  reveal source syntax.
- The independent `MarkdownTableModel`, `MarkdownTableLayout`,
  `MarkdownTableSerializer`, and `MarkdownTableInteraction` are incremental
  components, not yet the live editing surface. The independent layout supports
  intrinsic and viewport-constrained geometry/wrapping, but it is not yet the
  source of truth for the current QTextDocument row renderer.
- `MarkdownTableInteraction` has a tested Tab/Shift+Tab policy, but that
  policy is not yet wired into `MkEdit` keyboard handling.
- Model-to-source synchronization, cell-level editing, clipboard semantics,
  logical cell cursor anchors, and atomic table-specific undo/redo integration
  are not complete. `TableData` remains the compatibility adapter.
- Nested tables and tables inside blockquotes are not supported.

---

## 7. Inline constructs

### 7.1 Inline code spans

`` `code` `` uses a backtick run of length *n*; the closing run must have the
same length. Backticks are masked and the content gets a fragment with the
sentinel symbol `CODE_SPAN_SYMBOL`:

```cpp
#define CODE_SPAN_SYMBOL "__remini_internal_inline_code_span__"
```

The sentinel is only used to route the fragment through `addFormat()`; it never
has to match user text. A run starting the line with three or more backticks is
treated as a code fence, not a code span.

Rendered style: fixed-pitch `Monospace`, no marker characters. Emphasis inside a
code span is ignored — verified: `` `a*b*` `` → `a*b*`.

### 7.2 Emphasis and strong emphasis

`parseEmphasis()` implements the CommonMark delimiter-stack algorithm:

1. Tokenise the block into runs of `*`, `_`, `~`.
2. Compute `canOpen` / `canClose` per run using the left/right flanking rules,
   with the extra intraword restriction for `_` (so `a_b_c` is left alone).
3. Walk forward; when a closer finds a matching opener on the stack, consume
   `min(remaining)` characters, preferring 2 (`**`, strong) over 1 (`*`,
   emphasis).
4. Apply the "multiple of 3" rule for `*` and `_` only.

Runs fully inside a protected inline-code range are skipped.

Verified results:
| Source | Rendered |
| --- | --- |
| `**bold**` | `bold` |
| `*italic*` | `italic` |
| `__bold__` / `_italic_` | `bold` / `italic` |
| `***both***` | `both` (bold + italic) |
| `**a *b* c**` | `a b c` (nested) |
| `a_b_c` | `a_b_c` (no intraword emphasis) |

### 7.3 Strikethrough

`~~text~~` follows GFM: at least two tildes are required and the multiple-of-3
rule does not apply. A single `~` stays literal (verified: `~x~` → `~x~`).

### 7.4 Links

Remini uses an explicit angle-bracket link form:

```
[title](<destination>)
```

This is deliberate: it lets destinations contain spaces and parentheses without
ambiguity (`[microsoft](<file:///C:\Program Files (x86)\Microsoft>)`).

| Source | Rendered |
| --- | --- |
| `[youtube](<www.youtube.com>)` | `youtube` |
| `[](<www.google.com>)` | *(empty)* |
| `[t](https://example.com)` | `t` (plain-parenthesis form) |
| `[my t](a/b.html)` | `my t` |

Two forms are supported:

- **Angle-bracket form** `[title](<destination>)` — handled by the marker scan.
  The only form that allows spaces in the destination without escaping, and the
  form produced when pasting a URL.
- **Plain form** `[title](destination)` — handled by `parsePlainLinks()` before
  the marker scan. Nested parentheses are balanced (`[x](a(b))`). A trailing
  `"title"` / `'title'` is stripped from the destination instead of opening a
  malformed URL.

Emphasis and checkboxes inside the title still work (`[**b**](u)` → `b`),
because only the brackets and the destination are protected from the scanners.

Rendered style: underlined, coloured `rgb(50,118,254)`. Clicking the title opens
the URL with `QDesktopServices::openUrl` (`pushLinkHandle`).

### 7.5 Autolinks

`<https://example.com/x>` renders as `https://example.com/x`: the angle brackets
are hidden and the URL text becomes the clickable title
(`FormatData::addAutoLinkFormat`). A destination is accepted only when it
contains `://` or starts with `mailto:`; `<not a link>` is left alone.

### 7.6 Backslash escapes

A backslash before a punctuation character hides the backslash and prevents the
character from acting as a marker
(`MarkdownParser::maskEscapedCharacters`).

| Source | Rendered |
| --- | --- |
| `\*not italic\*` | `*not italic*` |
| `\[t\](u)` | `[t](u)` (not a link) |
| `\!\[a\](p.png)` | `![a](p.png)` (not an image) |
| `\\*x*` | `\` then emphasised `x` |
| `` \`code` `` | `` `code` `` (no code span) |
| `\# text` | `# text` (no heading) |
| `\---` | `---` (no horizontal rule) |
| `\> text` | `> text` (no quote) |

Escaped characters are added to the protected ranges, so every scanner
(emphasis, link markers, code spans) skips them. Heading, blockquote, and
horizontal-rule detection fail naturally because the leading backslash breaks
their line-start patterns.

### 7.7 Checkboxes

Handled by the 3-character window scan: `- [` opens, `x] ` / ` ] ` closes. The
group must be exactly five characters wide. See §6.5 for the rendered result and
§10.3 for the raw-document update when a box is toggled.

---

## 8. Hiding and showing symbols

### 8.1 Hiding (block lost the cursor)

`MkTextDocument::hideMKSymbolsFromPreviousSelectedBlocks()`:

1. Decide which frame the block is in. Inline images collapse a multi-character
   expression into one object character, so the text is either the untouched
   source line (`length == mask.size()`) or a line where images are already
   collapsed (`length == mask.size() - totalCollapsedChars()`). Anything else
   means the block does not match the parse and is left alone.
2. Apply every fragment except `IMAGE` through
   `MarkdownRenderer::applyMkFormat()` — but only if `FormatData::isFormatted()`
   is `false` (avoid double formatting). Images are deferred to step 4 because
   inserting them first would invalidate the source offsets.
3. Delete masked characters **backwards from the end of the block**, mapping
   each source offset to its current text offset. Working backwards keeps
   earlier offsets valid.
4. If images were not collapsed yet, insert them right-to-left
   (`MarkdownRenderer::insertImages`), then replace checkbox characters and
   register click targets (`applyCheckBoxLinkEffect`).
5. Mark the data hidden so the operation is not repeated.

### 8.2 Showing (block gained the cursor)

`MkTextDocument::showMKSymbolsFromCurrentSelectedBlocks()`:

1. Reset character/block formats (`MarkdownRenderer::resetTextBlockFormat`).
2. Replace the block's text with the **raw** line
   (`rawDocument.findBlockByNumber(n).text()`), restoring all markers.
3. Re-parse the block (`parser.parseBlock`) — the old `FormatData` is
   discarded and rebuilt.
4. Apply text fragments (everything except `IMAGE`) in source order.
5. Apply `IMAGE` fragments **in reverse order**, so replacing one expression
   cannot shift the offsets of an earlier one.
6. If the block was hidden before, remap the cursor with
   `FormatData::getCalculatedCursorPos()` so the caret keeps its logical place.

### 8.3 Images collapse to one character

An inline image replaces its whole Markdown expression with a single object
character (`U+FFFC`). Every offset after it therefore shifts left by
`expressionLength - 1`. Two helpers keep the bookkeeping consistent:

| Helper | Meaning |
| --- | --- |
| `FormatData::collapsedCharsBefore(pos)` | characters that images before `pos` removed |
| `FormatData::totalCollapsedChars()` | total shrink of the rendered line |
| `FormatData::imageSpans()` | inclusive source spans of every image |

They are used by

- the hide path (§8.1), to accept both the source frame and the collapsed
  frame and to delete the right characters,
- `addHiddenFormat()`, so checkbox/link hit areas after an image still line up,
- `getCalculatedCursorPos()`, so the caret survives a hide/show round-trip, and
- `pushCheckBoxHandle()`, so clicking a checkbox after an image rewrites the
  correct slice of the raw line.

Verified behaviour:

```
source:   **bold** ![a](x.png)
rendered: bold ￼              ← markers hidden, image rendered
raw:      **bold** ![a](x.png) ← untouched
```

### 8.4 Disabling Markdown

`setMarkdownHandle(false)` (menu: *Disable Markdown*) clears the hide/show sets
and re-renders everything from source, so the user sees plain Markdown.
`revealAllMkSymbols()` (Ctrl+A while Markdown is on) temporarily reveals the
markers so a full-document copy contains the original syntax.

---

## 9. Rendering: symbol → text format

`MarkdownRenderer::applyMkFormat()` is the only place that maps a
`FragmentData::FormatSymbol` to a `QTextCharFormat` / `QTextBlockFormat`:

| Symbol | Text format | Block format |
| --- | --- | --- |
| `BOLD` | ExtraBold weight | — |
| `ITALIC` | italic | — |
| `STRIKETHROUGH` | strike-out | — |
| `HEADING1..6` | size/weight/colour from §6.4 | top/bottom margins from §6.4 |
| `LINK_TITLE` | underline + link colour | — |
| `CODE_SPAN` | fixed-pitch monospace | — |
| `BLOCKQUOTE` | italic + `#65727C` | left margin `18 × depth`, background tint |
| `IMAGE` | inserts a `QTextImageFormat` with alt text as tooltip | — |
| `CHECKED_END` / `UNCHECKED_END` | — (handled as hidden fragments) | — |

`FormatCollection` (built per render pass with the current font size) owns the
`QTextCharFormat` objects, so zooming the editor rescales headings.

---

## 10. Raw-document synchronisation

### 10.1 Whole document

```cpp
MkTextDocument::saveRawDocumentHandler();
```

Copies the rendered plain text into `rawDocument`. Only safe when the rendered
text still equals the source, i.e. for structural edits that re-render
everything. Used for multi-block edits, paste, Enter, and structural deletes.

### 10.2 Single block

```cpp
MkTextDocument::saveSingleRawBlockHandler(int blockNo);
```

Used when the user edits one block. Rendered text cannot be written back
verbatim (markers were deleted), so the new text is *merged* into the previous
source line. The only construct that needs real reconstruction is an image:
`restoreImageMarkdown()` walks the rendered block, and for every
`ObjectReplacementCharacter` finds the original Markdown expression by matching
destination **and** alt text, then re-inserts it in place.

```
raw before:      Before ![a cat](images/cat.png) after
user edits:      Before a cat after        (image survives as ￼)
raw after sync:  Before ![a cat](images/cat.png) after
```

Matching is by `(url, alt)` rather than by position so that deleting one of
several images does not shift the remaining expressions onto the wrong source
snippet.

### 10.3 Toggling a checkbox

`pushCheckBoxHandle(position)`:

1. Maps the rendered click offset to a source offset by counting mask bits.
2. Rewrites `- [x]` ⇄ `- [ ]` in the raw line.
3. Updates the fragment status and swaps the glyph in the rendered text.
4. Writes the raw line back.

---

## 11. Editing behaviour derived from the parse

### 11.1 Enter and Ctrl+Enter

`MkEdit::keyPressEvent` emits

```cpp
enterKeyPressed(blockNumber, newCursorPos, continueQuote);
```

with `continueQuote == !(modifiers & Qt::CTRL)`. `MkTextDocument::numberListDetect`
then inspects the **previous** line:

| Previous line | Enter inserts |
| --- | --- |
| `> quote` | the same quote prefix, e.g. `> ` |
| `> > nested` | `> > ` (depth preserved) |
| `3. item` | the next number, e.g. `4. ` |
| `- item` | `- ` |
| `- [ ] task` | `- [ ]  ` |
| `- - [ ] task` | `- - [ ]  ` |
| anything else | nothing (plain newline) |

**Ctrl+Enter** bypasses this entirely: `MkEdit::keyPressEvent` inserts a bare
paragraph break and returns early, so a blockquote, list, or checkbox is *not*
continued. Use it to escape a quote or list.

### 11.2 Tab

`Tab` at the start of a word expands a keyword via `autoInsertSymbolHandle`:

| Typed | Replaced with |
| --- | --- |
| `check`, `ch` | `- [x]  ` |
| `uncheck`, `uch` | `- [ ]  ` |
| `link`, `lk` | `[](<>)` with the caret inside the title |
| anything else | four spaces |

### 11.3 Backtick

Typing ``` ``` ``` completes a fence: the editor inserts a closing fence and a
new block, leaving the caret inside the code block (`autoCompleteCodeBlock`).

### 11.4 Paste

`insertFromMimeData` special-cases two shapes of pasted text:

| Pasted text | Inserted |
| --- | --- |
| `http(s)://…`, `ftp://…`, `file://…` | `[](<url>)` with caret in the title |
| `C:\path\to\file` | `[](<file:///C:\path\to\file>)` |
| text containing ``` | inserted verbatim as a code block |

Pasting inside a fenced code block skips link rewriting.

### 11.5 Mouse interaction

`MkEdit::isMouseOnCheckBox()` consults the hit-test lists built during rendering:

- `checkMarkPositions` — `(block, renderedOffset)` of every checkbox glyph;
- `linkPositions` — `(block, start, end, title)` of every link title.

The cursor becomes a pointing hand over those rectangles; clicking a checkbox
toggles it, clicking a link opens it.

---

## 12. Undo / redo integration

An edit is classified into an `EditType` before it is applied:
| `EditType` | Meaning | Undo restores |
| --- | --- | --- |
| `singleEdit` | One block changed | That block's raw text |
| `multiEdit` | Several blocks changed (Enter, paste, Ctrl+D) | Whole raw document |
| `multiDelete` | Multi-block deletion | Whole raw document |
| `checkbox` | Checkbox toggle | Whole raw document |
| `enterPressed` | Reserved for Enter-driven structural edits | Whole raw document |

`MkEdit` captures an `EditSnapshot` (plain values: type, old text, block, scroll
position, selection) and emits `undoStackPushSignal(snapshot)`. `MkTextDocument`
pushes an `EditCommand` onto its `QUndoStack`; the command depends only on the
document.

Undo/redo return an `EditRestore` by value (`success`, `editType`,
`selectRange`), which the editor uses to restore the caret and scroll position.
`EditCommand::redo()` skips the first invocation because
`QUndoStack::push()` already calls it.

Because a rendered block may contain images, `singleEdit` redo stores the raw
block text when the rendered text contains `QChar::ObjectReplacementCharacter`.

---

## 13. Supported syntax matrix

This matrix describes **observable editor behaviour**, not just whether a parser
recognises a token. “Supported” means the syntax is parsed and its documented
rendering or interaction works in the current editor. Backend ownership is
listed separately so MD4C validation is not mistaken for a rendering feature.

| Construct | Accepted form / example | Editor support | Behaviour and limitations |
| --- | --- | --- | --- |
| ATX heading | `# Heading` through `###### Heading` | Full | Up to three leading spaces; optional closing hashes are hidden when preceded by whitespace. |
| Setext heading | `Title` followed by `===` or `---` | None | Not implemented; `---` is treated as a horizontal rule. |
| Bold | `**text**`, `__text__` | Full | Rendered as bold. |
| Italic | `*text*`, `_text_` | Partial | Supported by the native inline parser; delimiter behaviour is not a complete CommonMark implementation (notably intraword underscore cases). |
| Bold and italic | `***text***` | Partial | Common combinations are recognised; do not interpret this as full CommonMark delimiter-stack conformance. |
| Strikethrough | `~~text~~` | Full for documented GFM cases | Requires at least two tildes; a single-tilde pair remains literal. |
| Inline code | `\`code\`` | Full for supported single-line spans | Content is protected from other inline scanners; multiline code spans are not supported. |
| Fenced code block | triple-backtick fence | Partial | Multi-block fence rendering is supported; info strings are ignored and syntax highlighting is not provided by this Markdown parser. |
| Blockquote | `> text`, `>> nested` | Partial | Nested prefixes and Enter continuation are supported; lazy continuation across following unmarked paragraphs is not. |
| Horizontal rule | `---` | Full for this form | The text is hidden and a separator is painted. Other CommonMark thematic-break spellings are not claimed here. |
| Unordered list | `- item` | Partial | Remains plain text; Enter continuation is supported. |
| Ordered list | `1. item` | Partial | Remains plain text; Enter increments the number. |
| Task list | `- [ ] task`, `- [x] task` | Full for documented forms | Renders clickable unchecked/checked glyphs; this is editor-specific checkbox handling, not a general list model. |
| Link, angle destination | `[title](<destination>)` | Full | Supports spaces in the destination; generated when pasting a URL. |
| Link, plain destination | `[title](destination)` | Partial | Balanced parentheses are supported. Destination parsing is narrower than full CommonMark link-destination parsing. |
| Link title | `[title](url "label")` | Partial | Quoted title text is stripped from the destination but is not retained as a tooltip. |
| Autolink | `<https://example.com>`, `<mailto:a@b.test>` | Partial | Angle brackets are hidden and the text is clickable; accepted schemes are limited to destinations containing `://` or starting with `mailto:`. |
| Image | `![alt](path)`, `![alt](<path with spaces>)` | Partial | Rendered as a text-document image object when the resource is locally resolvable. Remote resources are not fetched. |
| Image title | `![alt](path "title")` | Partial | Title syntax is accepted but the title is not displayed or retained as image metadata. |
| Inline HTML | `<b>text</b>` | None | Shown literally; no HTML interpretation. |
| GFM pipe table | Header row plus delimiter row and body rows | Partial | Rendered as pure-text rows with pixel-based column geometry, supported alignment, grid/hover painting, and source-row editing. Independent cell editing and complete table operations are not integrated. |
| Backslash escapes | Escaped punctuation such as `\\*`, `\\[`, `\\!`, `\\>` | Partial | The backslash is hidden for scanner delimiters. This is not a claim of complete CommonMark escape handling; for example, `\\#` is not a general heading escape. |
| Emoji shortcodes | `:smile:` | None | Not converted to emoji. |

### Parser backend ownership

The backend column below is intentionally separate from the editor-support
rating above. MD4C recognition or validation does not by itself imply a new
rendering or editing capability.

| Syntax / operation | Current parser path | Scope |
| --- | --- | --- |
| ATX headings | MD4C when callback text and source ranges validate; otherwise native fallback | Parsing candidate only; existing format/render pipeline remains in use. |
| Emphasis and strong | MD4C when source mapping validates; otherwise native fallback | Conservative inline delegation. |
| GFM strikethrough | MD4C when source mapping validates; otherwise native fallback | Conservative inline delegation. |
| Inline code spans | MD4C when delimiter and source mapping validate; otherwise native fallback | Ambiguous delimiter runs fall back. |
| Task lists, links, images | Native parser | Editor metadata and source-preservation contracts remain native. |
| Inline formatting inside table cells | Native parser | Table cell rendering and editing remain on the native path. |
| Complete GFM table structure | MD4C validation plus `TableSourceMapper` | Native table pipeline remains authoritative for rendering and editing. |
| Fences, blockquote continuation, editor syntax helpers | Native/document structural path | Editor-facing structural behaviour is not delegated to MD4C. |


---

## 14. Extension guide

### 14.1 Adding an inline construct

1. Add a value to `FragmentData::FormatSymbol` (`formatdata.h`).
2. Detect it in `MarkdownParser::parseBlock` (usually a new helper) and
   call `formatData->addFormat(start, end, symbol)` or, if the masking pattern
   is unusual, `addMaskRange()` plus a dedicated `addFormat` branch.
3. Map the symbol to a format in `MarkdownRenderer::applyMkFormat`.
4. If the construct must be clickable, store its payload in a side map in
   `FormatData` and register a hit-test entry in
   `MarkdownRenderer::applyCheckBoxLinkEffect` or a new function.
5. If the construct is destroyed by rendering (like images), teach
   `restoreImageMarkdown`-style logic in `MkTextDocument` how to rebuild the
   source text on save.
6. Add tests (see §16).

### 14.2 Adding a block construct

1. Decide whether it is *line-scoped* (fits `FormatData`) or *multi-line*
   (needs its own `QTextBlockUserData` like `BlockData`).
2. For multi-line constructs, detect it in `MkTextDocument::identifyUserData()`
   and give every participating block the shared range information.
3. Add styling/masking in `MarkdownRenderer`.
4. Extend `MkEdit::paintEvent()` if the construct needs decoration behind the
   text (the code-block card and horizontal rule are drawn there).
5. Extend `MkTextDocument::numberListDetect` if Enter should continue it.

### 14.3 Checklist for any syntax change

- [ ] Parser marks characters; it never edits text.
- [ ] `mask.size()` still equals the source block length.
- [ ] Rendered text for a block *without* the construct is unchanged.
- [ ] Cursor remapping after show/hide is still correct
      (`getCalculatedCursorPos`).
- [ ] The raw document still round-trips: `setPlainText(src)` →
      render → `rawText() == src`.
- [ ] Tests cover valid input **and** nearby invalid input (e.g. `>not a quote`
      used to be rejected; `[t](u)` is still rejected).

---

## 15. Known limitations

1. **Remote images are not fetched.** Only resources `QTextDocument` can resolve
   locally (filesystem paths, `file://`, registered resources) render. An
   `http(s)` destination needs an asynchronous resource provider and failure
   handling; nothing is downloaded today.
2. **No lazy blockquote continuation.** A `>` line followed by a plain line is
   two separate blocks; the second is not treated as part of the quote.
3. **No setext headings, inline HTML, or emoji.** A `title` followed by `===` is
   plain text, and `---` is a horizontal rule.
4. **Link title attributes** (`[t](url "title")`) are stripped from the
   destination but the quoted text is discarded rather than stored as a tooltip.
5. **Parsing is line-scoped.** Emphasis, links, code spans, and images cannot
   span two blocks. Blockquotes and fenced code blocks are the only constructs
   handled across blocks, and only because they are detected at block level.
6. **Lists render as plain text.** Bullets and numbers are not drawn specially;
   only Enter-continuation differs from plain paragraphs.
7. **The pure-text table renderer has an outer-pipe alignment edge case.**
   Left, centre, and right alignment are applied using Qt tab types, but a row
   without a leading outer pipe has no initial tab anchor for the first
   column's centre/right alignment.
8. **The independent table components are not yet the live editing surface.**
   Model/layout/serializer/renderer/navigation policy code is present, but cell
   editing, keyboard integration, clipboard operations, source synchronization,
   and complete undo/redo integration remain follow-up work.
9. **MD4C delegation is intentionally partial.** Links, images, task lists,
   ambiguous delimiter cases, and table-cell inline formatting remain on the
   native path until their exact source and editor interaction contracts can be
   validated.

---

## 16. Theming rendered Markdown

Rendered colours are baked into `QTextCharFormat` objects, so they cannot be
expressed in the widget style sheet. They live in `MarkdownPalette`
(`src/app/theme.h`), one instance per theme:

```cpp
struct MarkdownPalette {
    QColor surface, text, muted, border, accent;
    QColor codeSpan, codeCard, codeCardBorder;
    QColor quoteText, quoteBackground;
    QColor tableGrid, tableHeader, tableHeaderText, tableRowAlternate;
    QColor horizontalRule, hoverRow;
    QColor heading[6];
};
```

Flow:

```
MainWindow::applyThemeByName(name)
  ├── QApplication::setStyle(...)      // widget style
  ├── setStyleSheet(theme.qss)         // widget colours + syntax properties
  └── ViewsHandler::applyMarkdownPalette(theme.palette)
        └── MkEdit::setMarkdownPalette(palette)
              ├── tableGridPen / hoverRowBrush  (painter)
              └── MkTextDocument::setMarkdownPalette(palette)
                    └── FormatCollection(fontSize, palette)
```

`FormatCollection` maps the palette to the heading, link, inline-code and quote
formats, so switching the theme only requires a re-render
(`MkEdit::setMarkdownPalette` calls `applyAllMkDataHandle`).

---

## 17. Test map

Tests live in `CatchTests/` and are the executable specification of this
document.

| Target / file | Covers |
| --- | --- |
| `MarkdownParsingTests` / `markdownparser_tests.cpp` | Text-level parsing module in isolation: inline constructs, escapes, code spans, links, tables, masks (no `QApplication`) |
| `mktextdocument_tests.cpp` | Document integration: headings, emphasis, code spans, links, checkboxes, blockquotes, images, tables, raw round-trip, mask maths |
| `MkEdit_Tests.cpp` | Editing: key handling, Enter/Ctrl+Enter (quote/list/table continuation), Tab, paste, undo/redo, caret placement, checkbox clicks |
| `editcommand_tests.cpp` | `EditCommand` in isolation (no editor widget) |
| `NavigationView_Tests.cpp` | File tree behaviour |
| `RecentFilesDialog_Tests.cpp` | Recent-files dialog |

Useful filters:

```sh
# parser module in isolation (no display server needed)
./build/CatchTests/MarkdownParsingTests "[MarkdownParser]"

# document-level parsing/rendering integration
./build/CatchTests/CatchTests "[MkTextDocument]"

# editing behaviour
./build/CatchTests/CatchTests "[MkEdit]"

# tables
./build/CatchTests/CatchTests "[Table]"

# hover reveal
./build/CatchTests/CatchTests "[Hover]"

# theme palette
./build/CatchTests/CatchTests "[Theme]"

# one case by name
./build/CatchTests/CatchTests "MkTextDocument blockquote*"
```

When adding a test for a new construct, prefer asserting the **rendered** text
(`doc.begin().text()`) *and* the raw round-trip
(`doc.getRawDocument()->toPlainText()`), because the two can diverge (that is
exactly what §8.3 describes).