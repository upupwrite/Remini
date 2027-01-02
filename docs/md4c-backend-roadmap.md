# MD4C Parser Backend Integration Roadmap

## Goal

Introduce MD4C as the primary semantic parser for supported Markdown syntax,
while keeping Remini's editor-specific source mapping and rendering pipeline
independent. The native parser remains an isolated compatibility fallback for
syntax whose source ranges cannot yet be mapped safely.

This is an incremental migration plan. Each implementation phase should be
reviewable and testable on its own.

## Current architecture constraints

- `MarkdownParser::parseBlock()` parses one source block into `FormatData`.
  The document layer owns block classification and incremental updates.
- `BlockStructureScanner` separately detects multi-block structures such as
  fenced code blocks and pipe tables.
- `MarkdownRenderer` consumes Remini's formatting metadata; it is not an HTML
  renderer.
- The raw Markdown document is the source of truth. Hiding/showing syntax,
  image replacement, cursor restoration, and undo/redo depend on source ranges
  remaining exact.
- Editor helpers such as table detection, fence detection, and blockquote
  continuation are also used outside parsing. They must not accidentally become
  dependent on whichever backend is selected.

## Design rules

1. Keep parsing and rendering separate. MD4C must not render HTML as an
   intermediate representation.
2. Preserve the current block-incremental editing path. A full-document-only
   parser API is not an acceptable replacement for `parseBlock()`.
3. Keep editor syntax helpers separate from backend selection.
4. Keep the native backend isolated as a direct compatibility fallback. Do not
   force native parsing through an allocating generic syntax tree.
5. Treat source positions as an explicit capability. Never silently mix UTF-8
   byte offsets with Qt `QString` indices.
6. Do not add a whole-document UTF-8-to-UTF-16 offset map. If an MD4C event
   cannot provide a source range required by an editor operation, retain the
   native implementation for that operation or reject that capability.
7. Keep MD4C optional at build time so the default build does not require a
   network fetch or an installed third-party package.
8. Preserve source text exactly. Parsing must not rewrite the raw document.

## Proposed phases

### Phase 0 — Contract and baseline (this PR)

- Record the current parser/document/renderer boundaries.
- Define compatibility requirements and the rollout gates.
- Capture the existing parser benchmark and test commands before changing
  parser behaviour.
- No runtime behaviour or default dependency changes in this phase.

**Exit criteria:** the backend contract, source-position policy, and staged
migration are agreed before parser code is moved.

### Phase 1 — Backend interface and native adapter

**Status: validated.** The Linux Debug/Release and Qt C++ CI workflows passed
for the Phase 1 backend-interface commit.

- Introduce a small backend contract for parsing a source block and returning
  Remini-owned parse results.
- Wrap the existing parser as the native backend without changing its parsing
  algorithms or output.
- Keep `MarkdownParser` compatibility entry points as a facade during the
  migration, or update all call sites in one controlled change.
- Keep `BlockStructureScanner` and editor-only syntax helpers independent
  unless a later phase explicitly changes their ownership.
- Add tests proving native-backend output is identical to the current parser
  for the existing parser test corpus.

**Exit criteria:** all existing tests pass and native output is unchanged. The
new parity tests compare the complete source mask and representative format
categories; CI/build results must confirm this gate.

### Phase 2 — MD4C backend and isolated source adapter

**Status: initial implementation committed; CI validation pending.**

- Prefer an installed MD4C >= 0.5.0 package. Older releases contain known
  CommonMark/GFM parsing bugs fixed upstream.
- Provide an explicit `REMINI_FETCH_MD4C=ON` option pinned to v0.6.0; normal
  builds remain offline-capable and use the native backend when no suitable
  package is available.
- Keep all MD4C headers, flags, and callbacks inside the dedicated MD4C backend
  translation unit; do not add MD4C dependencies to `MarkdownParser`.
- Use MD4C as the active backend when available for ATX headings and common
  inline emphasis, strong, strikethrough, and code-span parsing.
- Map callback text to source positions within the current block's `QString`.
  If mapping is ambiguous, discard the partial MD4C result and fall back to the
  native parser for that block. Check the UTF-8 input length before converting
  it to MD4C's `MD_SIZE`; oversized input must take the native fallback path.
- Differentially test repeated text, CJK/supplementary-plane characters,
  entities, nested emphasis, and unsupported link/image/autolink constructs
  against the native parser's complete masks and format ranges.
- Keep links, images, non-ATX heading structures, block structures, tables, and
  existing-result updates on the native path until their source-range contracts are covered.
- Do not generate HTML or construct a heavyweight DOM tree.

**Exit criteria:** MD4C-backed inline formatting passes parity tests and the
native fallback remains exact for unsupported syntax.

### Phase 3 — Expand MD4C feature coverage and source compatibility

**Status: in progress.** Task-list delegation was rolled back after Linux
Release integration tests exposed regressions in checkbox rendering, cursor
mapping, and undo/redo. Task lists now use the native parser until their full
editor contract is migrated.

- Keep all GFM task-list items on the native parser until the checkbox
  metadata contract covers rendering, cursor movement, raw-source updates,
  and undo/redo. A parser-level marker offset is not sufficient evidence that
  the editor can safely consume the result.
- Keep links and images on the native path for now. MD4C provides destinations
  and titles as attributes, but not a direct source span for the complete
  Markdown expression; image replacement and link cursor mapping require exact
  source ranges.
- Next, add a dedicated inline source-expression mapper for links and images,
  with nested brackets/parentheses, escapes, titles, and Unicode coverage.
- Keep block-level constructs that need document context (tables, fenced code,
  multi-line blockquotes) in the document scanner until their ownership
  contracts are explicitly migrated.

#### Table migration policy

Pipe tables remain document-level structures; they must not be parsed one line
at a time by MD4C. The first implementation step now adds `TableSourceMapper`,
which maps complete tables to exact per-row QString cell ranges and
alignment metadata, rejecting unmatched inline-code delimiter runs and
inconsistent row widths. `BlockStructureScanner` now passes each complete
source table to the isolated MD4C validator. MD4C's table column/row counts and
cell alignments are compared with the source mapper. The validation flag and
row-local cell ranges are retained on `BlockStructure` for the next migration
step. This is validation only: table rendering and cell formatting continue
to use Remini's native pipeline.

1. Keep `BlockStructureScanner` responsible for finding the complete table
   range (header, delimiter, and body rows) and for excluding table-like text
   inside fenced code blocks.
2. Pass the complete raw table source to MD4C with GFM table support enabled.
   Use its table/row/cell events to validate semantic structure, header/body
   roles, column count, and alignment.
3. Use the new dedicated `TableSourceMapper` over the original `QString`
   rows. It identifies cell boundaries using unescaped pipes outside matching
   code spans, handles optional outer pipes and cell whitespace, and returns
   exact per-row/per-cell source ranges plus delimiter-row alignments. It does
   not build a document-wide encoding offset map. The scanner now stores the
   MD4C validation result on the discovered table structure.
4. Initially keep inline formatting inside cells on the existing native
   per-cell path. MD4C table events should not be used to guess inline source
   ranges. Migrate inline cell syntax only after the inline source mapper has
   explicit coverage.
5. Compare MD4C's semantic cell counts and alignments with the source mapper
   and existing Remini table metadata. If any row is malformed, has an
   ambiguous boundary, or disagrees with MD4C, reject the MD4C validation
   result and use the existing native table pipeline. The current scanner
   records validation only; it does not yet feed MD4C metadata into rendering.
   Never mix partial table metadata from two backends.
6. Preserve the existing renderer contract: original Markdown remains the
   source of truth; rendered tabs, hidden delimiter rows, column widths,
   alignment, cursor mapping, and table editing/undo behaviour remain owned by
   Remini.

Required fixtures include escaped pipes, pipes inside inline code, optional
outer pipes, uneven rows, empty cells, alignment markers, entities, CJK and
supplementary-plane text, CRLF input, malformed delimiters, and table-looking
text inside fenced code.

**Exit criteria:** every feature delegated to MD4C has a tested, documented
source-range contract and round-trips the original source exactly.

### Phase 4 — Differential tests and performance evaluation

- Run the same corpus through native and MD4C backends.
- Compare semantic output, source ranges where available, and editor-visible
  behaviour.
- Add malformed and high-pressure inputs to detect pathological behaviour.
- Benchmark parse time and allocations separately from Qt rendering and
  document mutation.
- Report results by workload; do not claim an overall speedup based on a single
  synthetic document.

**Exit criteria:** no correctness regressions, no cursor/undo/image/table
regressions, and benchmark results are documented.

### Phase 5 — Backend selection and rollout

- Add a backend selection setting only after both backends satisfy the
  compatibility contract.
- Prefer MD4C for syntax whose semantic events and source ranges are validated.
- Keep native fallback available for editor-specific or unsupported syntax.
- Make the selected backend visible in diagnostics and benchmark output.
- Allow fallback to native parsing when a requested MD4C capability is
  unavailable; never silently return incomplete formatting metadata.

**Exit criteria:** users can select MD4C safely, and switching backends does not
change raw Markdown or editing semantics.

## Initial feature policy

MD4C is the preferred semantic parser for supported syntax, not a wholesale
replacement for every editor scanner. In particular, table layout, multi-block
ownership, image restoration, cursor mapping, and edit commands remain
Remini-owned until dedicated compatibility tests prove otherwise.

## Validation checklist

- [ ] Existing Markdown parser tests pass unchanged.
- [ ] Document integration tests pass.
- [ ] Raw source round-trip is exact.
- [ ] Cursor positions survive reveal/hide and backend changes.
- [ ] Image insertion/restoration and undo/redo remain correct.
- [ ] Table editing and fenced-code editing remain correct.
- [ ] Unicode source positions are tested without a whole-document conversion
      map.
- [ ] Default builds do not fetch or require MD4C.
- [ ] Optional MD4C builds work on supported Qt5/Qt6 platforms.
- [ ] Native-vs-MD4C benchmarks include normal, large, malformed, and
      high-pressure inputs.

## Upstream references

- MD4C: https://github.com/mity/md4c
- MD4C API and build notes: https://github.com/mity/md4c/blob/master/README.md
