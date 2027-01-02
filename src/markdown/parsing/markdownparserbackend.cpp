#include "markdownparserbackend.h"

#include <utility>

#include "formatdata.h"
#include "md4cmarkdownparserbackend.h"

FormatData* NativeMarkdownParserBackend::parseBlock(
    const QString& text, FormatData* existing, bool tableRow,
    bool tableDelimiter,
    const QVector<QPair<int, int>>* tableCellRanges)
{
	return parser.parseBlock(text, existing, tableRow, tableDelimiter,
	                         tableCellRanges);
}

MarkdownParseService::MarkdownParseService()
#ifdef REMINI_HAS_MD4C
    : MarkdownParseService(std::make_unique<Md4cMarkdownParserBackend>())
#else
    : MarkdownParseService(std::make_unique<NativeMarkdownParserBackend>())
#endif
{
}

MarkdownParseService::MarkdownParseService(
    std::unique_ptr<MarkdownParserBackend> backend)
    : backend(std::move(backend))
{
	if (!this->backend)
		this->backend = std::make_unique<NativeMarkdownParserBackend>();
}

FormatData* MarkdownParseService::parseBlock(
    const QString& text, FormatData* existing, bool tableRow,
    bool tableDelimiter,
    const QVector<QPair<int, int>>* tableCellRanges)
{
	return backend->parseBlock(text, existing, tableRow, tableDelimiter,
	                           tableCellRanges);
}
