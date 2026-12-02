# Markdown parsing

This directory contains Markdown syntax analysis only.

- `markdownparser.h` declares the parser API and syntax-expression value types.
- `markdownparser.cpp` scans plain block text and produces caller-owned
  `FormatData` metadata.

The parser must not depend on `QTextBlock`, `QTextDocument`, widget classes,
or rendering helpers. It may use shared Markdown value types from the parent
module. Keep source offsets and masks in the original QString coordinate
system; do not introduce an intermediate UTF-8/UTF-16 position map.

Comments in this module must be written in English.
