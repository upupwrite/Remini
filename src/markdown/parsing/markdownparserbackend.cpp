#include "markdownparserbackend.h"

#include <utility>

#include "formatdata.h"

FormatData* NativeMarkdownParserBackend::parseBlock(
    const QString& text, FormatData* existing, bool tableRow,
    bool tableDelimiter)
{
	return parser.parseBlock(text, existing, tableRow, tableDelimiter);
}

MarkdownParseService::MarkdownParseService()
    : MarkdownParseService(std::make_unique<NativeMarkdownParserBackend>())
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
    bool tableDelimiter)
{
	return backend->parseBlock(text, existing, tableRow, tableDelimiter);
}
