# Markdown parsing

This directory contains the Markdown parsing pipeline and its parse-result
types.

- `markdownparser.{h,cpp}` handles inline and block-level syntax recognition
  from plain text, including headings, emphasis, links, images, and table rows.
- `blockstructure.{h,cpp}` identifies document-level Markdown structures
  such as fenced code blocks and GFM tables.
- `formatdata.{h,cpp}` stores the parsed fragments, source-character mask,
  link/image metadata, and coordinate information consumed by rendering.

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
