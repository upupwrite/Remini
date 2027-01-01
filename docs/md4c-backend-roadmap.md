# MD4C Parser Backend Integration Roadmap

## Goal

Introduce MD4C as an optional Markdown parser backend without replacing Remini's
editor-specific parsing and rendering pipeline in one change. The native parser
remains the default until the MD4C backend passes the compatibility and
performance gates described below.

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
4. Keep the native backend as the default and as a direct fast path. Do not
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

**Status: implemented in the Phase 1 follow-up commit; build/test execution is
still required before considering the phase validated.**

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

### Phase 2 — MD4C dependency and callback adapter

- Add MD4C as an optional dependency, using a reproducible version/tag.
- Prefer an installed package when available; provide an explicit opt-in
  fallback for fetching/building the dependency. Normal builds must remain
  offline-capable.
- Implement an MD4C callback adapter that collects semantic block/span/text
  events into a compact Remini-owned result.
- Do not generate HTML and do not construct a heavyweight DOM tree.
- Validate callback lifetime, nesting, UTF-8 input requirements, error
  handling, and extension flags.

**Exit criteria:** MD4C can parse isolated fixtures and report stable semantic
events without being used by the editor.

### Phase 3 — Source-range and feature compatibility

- Verify which MD4C callbacks expose source positions and their exact units and
  boundary semantics against the pinned MD4C header and implementation.
- Add explicit range-validity metadata; do not fabricate exact marker ranges
  from semantic events.
- Compare support for headings, emphasis, links, images, code spans, escapes,
  strikethrough, tables, blockquotes, and fenced code blocks.
- Keep native parsing for editor operations whose required source ranges cannot
  be supplied safely by MD4C.
- Add Unicode fixtures including supplementary-plane characters, combining
  marks, CJK text, and mixed ASCII/Unicode delimiters.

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
- Keep the native backend as the default initially.
- Make the selected backend visible in diagnostics and benchmark output.
- Allow fallback to native parsing when a requested MD4C capability is
  unavailable; never silently return incomplete formatting metadata.

**Exit criteria:** users can select MD4C safely, and switching backends does not
change raw Markdown or editing semantics.

## Initial feature policy

MD4C is initially an alternative semantic parser, not a wholesale replacement
for every editor scanner. In particular, table layout, multi-block ownership,
image restoration, cursor mapping, and edit commands remain Remini-owned until
dedicated compatibility tests prove otherwise.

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
