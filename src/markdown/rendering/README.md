# Markdown rendering

This directory contains the presentation layer for parsed Markdown metadata.

- `markdownrenderer.h` declares rendering operations and formatting helpers.
- `markdownrenderer.cpp` applies character and block formats and manages
  rendered symbol visibility.

The renderer consumes parser-produced value data but must not invoke the parser
or inspect Markdown syntax. Document lifecycle, cursor state, raw-source
synchronization, and UI orchestration remain in `MkTextDocument` and
`MkEdit`.

Comments in this module must be written in English.
