#include <catch2/catch_all.hpp>

#include "parsing/formatdata.h"
#include "parsing/markdownparser.h"
#include "parsing/markdownparserbackend.h"

namespace
{
bool hasFormat(const FormatData& data, FragmentData::FormatSymbol expected)
{
	for (auto it = const_cast<FormatData&>(data).formats_begin();
	     it != const_cast<FormatData&>(data).formats_end(); ++it)
	{
		if ((*it)->getStatus() == expected)
			return true;
	}
	return false;
}
}  // namespace

TEST_CASE("MarkdownParseService preserves native parser output",
          "[MarkdownParserBackend]")
{
	const QString tick(1, QLatin1Char(96));
	const QStringList sources = {
	    QStringLiteral("# Heading with **strong** text"),
	    QStringLiteral("A [link](https://example.com) and ~~deleted~~ text"),
	    QStringLiteral("An escaped \\*marker\\* and ") + tick +
	        QStringLiteral("inline code") + tick,
	    QStringLiteral("| left | right |"),
	};

	MarkdownParser nativeParser;
	MarkdownParseService service;

	for (const QString& source : sources)
	{
		FormatData nativeResult;
		FormatData backendResult;
		nativeParser.parseBlock(source, &nativeResult);
		service.parseBlock(source, &backendResult);

		INFO(source.toStdString());
		REQUIRE(nativeResult.getMask().size() == source.size());
		REQUIRE(backendResult.getMask().size() == source.size());
		REQUIRE(nativeResult.getMask().count(true) ==
		        backendResult.getMask().count(true));
		REQUIRE(hasFormat(nativeResult, FragmentData::BOLD) ==
		        hasFormat(backendResult, FragmentData::BOLD));
		REQUIRE(hasFormat(nativeResult, FragmentData::STRIKETHROUGH) ==
		        hasFormat(backendResult, FragmentData::STRIKETHROUGH));
		REQUIRE(hasFormat(nativeResult, FragmentData::CODE_SPAN) ==
		        hasFormat(backendResult, FragmentData::CODE_SPAN));
	}
}

TEST_CASE("MarkdownParseService falls back to native backend when null",
          "[MarkdownParserBackend]")
{
	MarkdownParseService service(std::unique_ptr<MarkdownParserBackend>());
	FormatData result;
	const QString source = QStringLiteral("**native fallback**");

	REQUIRE(service.parseBlock(source, &result) == &result);
	REQUIRE(result.getMask().size() == source.size());
	REQUIRE(hasFormat(result, FragmentData::BOLD));
}
