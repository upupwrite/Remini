#ifndef MARKDOWNPARSERBACKEND_H
#define MARKDOWNPARSERBACKEND_H

#include <memory>

#include <QString>

#include "markdownparser.h"

class FormatData;

// Backend contract for converting one source block into Remini formatting
// metadata. Backends must preserve QString-based source coordinates.
class MarkdownParserBackend
{
public:
	virtual ~MarkdownParserBackend() = default;

	virtual FormatData* parseBlock(const QString& text,
	                               FormatData* existing = nullptr,
	                               bool tableRow = false,
	                               bool tableDelimiter = false,
	                       const QVector<QPair<int, int>>* tableCellRanges = nullptr) = 0;
};

// Adapter around the existing parser. This keeps the current implementation
// unchanged while making the backend boundary explicit.
class NativeMarkdownParserBackend final : public MarkdownParserBackend
{
public:
	FormatData* parseBlock(const QString& text,
	                       FormatData* existing = nullptr,
	                       bool tableRow = false,
	                       bool tableDelimiter = false,
	                       const QVector<QPair<int, int>>* tableCellRanges = nullptr) override;

private:
	MarkdownParser parser;
};

// Entry point used by the document layer. Backend selection can be added here
// after alternative backends satisfy the editor's source-range contract.
class MarkdownParseService final
{
public:
	MarkdownParseService();
	explicit MarkdownParseService(
	    std::unique_ptr<MarkdownParserBackend> backend);

	FormatData* parseBlock(const QString& text,
	                       FormatData* existing = nullptr,
	                       bool tableRow = false,
	                       bool tableDelimiter = false,
	                       const QVector<QPair<int, int>>* tableCellRanges = nullptr);

private:
	std::unique_ptr<MarkdownParserBackend> backend;
};

#endif  // MARKDOWNPARSERBACKEND_H
