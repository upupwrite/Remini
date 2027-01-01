#ifndef MD4CMARKDOWNPARSERBACKEND_H
#define MD4CMARKDOWNPARSERBACKEND_H

#include "markdownparserbackend.h"
#include "tablesourcemapper.h"

// MD4C-backed inline parser. Block structures that require document context,
// source ranges that cannot be mapped safely, and unsupported syntax are
// delegated to the native backend without modifying MarkdownParser.
class Md4cMarkdownParserBackend final : public MarkdownParserBackend
{
public:
	// Validates one complete raw GFM table without creating renderer metadata.
	// The mapped ranges always refer to the original QString source.
	static bool validateTable(const QString& source,
	                          TableSourceTable* mappedTable = nullptr);

	FormatData* parseBlock(const QString& text,
	                       FormatData* existing = nullptr,
	                       bool tableRow = false,
	                       bool tableDelimiter = false,
	                       const QVector<QPair<int, int>>* tableCellRanges = nullptr) override;

private:
	NativeMarkdownParserBackend nativeFallback;
};

#endif  // MD4CMARKDOWNPARSERBACKEND_H
