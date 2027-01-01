#ifndef MD4CMARKDOWNPARSERBACKEND_H
#define MD4CMARKDOWNPARSERBACKEND_H

#include "markdownparserbackend.h"

// MD4C-backed inline parser. Block structures that require document context,
// source ranges that cannot be mapped safely, and unsupported syntax are
// delegated to the native backend without modifying MarkdownParser.
class Md4cMarkdownParserBackend final : public MarkdownParserBackend
{
public:
	FormatData* parseBlock(const QString& text,
	                       FormatData* existing = nullptr,
	                       bool tableRow = false,
	                       bool tableDelimiter = false) override;

private:
	NativeMarkdownParserBackend nativeFallback;
};

#endif  // MD4CMARKDOWNPARSERBACKEND_H
