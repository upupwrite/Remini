#include <algorithm>
#include <tuple>

#include <catch2/catch_all.hpp>

#include "parsing/formatdata.h"
#include "parsing/markdownparser.h"
#include "parsing/markdownparserbackend.h"
#include "parsing/md4cmarkdownparserbackend.h"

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

QVector<std::tuple<int, int, int>> formatRanges(const FormatData& data)
{
	QVector<std::tuple<int, int, int>> ranges;
	for (auto it = const_cast<FormatData&>(data).formats_begin();
	     it != const_cast<FormatData&>(data).formats_end(); ++it)
	{
		ranges.append(std::make_tuple(static_cast<int>((*it)->getStatus()),
		                              (*it)->getStart(), (*it)->getEnd()));
	}
	std::sort(ranges.begin(), ranges.end());
	return ranges;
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
		REQUIRE(nativeResult.getMask() == backendResult.getMask());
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
	MarkdownParseService service{std::unique_ptr<MarkdownParserBackend>{}};
	FormatData result;
	const QString source = QStringLiteral("**native fallback**");

	REQUIRE(service.parseBlock(source, &result) == &result);
	REQUIRE(result.getMask().size() == source.size());
	REQUIRE(hasFormat(result, FragmentData::BOLD));
}

#ifdef REMINI_HAS_MD4C
TEST_CASE("MD4C backend owns common inline Markdown parsing",
          "[MarkdownParserBackend][MD4C]")
{
	const QString source =
	    QStringLiteral("**bold** and *italic* and ~~deleted~~ and `code`");
	Md4cMarkdownParserBackend backend;
	std::unique_ptr<FormatData> result(backend.parseBlock(source));

	REQUIRE(result);
	REQUIRE(result->getMask().size() == source.size());
	REQUIRE(hasFormat(*result, FragmentData::BOLD));
	REQUIRE(hasFormat(*result, FragmentData::ITALIC));
	REQUIRE(hasFormat(*result, FragmentData::STRIKETHROUGH));
	REQUIRE(hasFormat(*result, FragmentData::CODE_SPAN));

	MarkdownParser nativeParser;
	FormatData nativeResult;
	nativeParser.parseBlock(source, &nativeResult);
	REQUIRE(result->getMask() == nativeResult.getMask());
	REQUIRE(formatRanges(*result) == formatRanges(nativeResult));

	const QString headingSource = QStringLiteral("  ### 標題 ###");
	std::unique_ptr<FormatData> heading(backend.parseBlock(headingSource));
	REQUIRE(heading);
	REQUIRE(hasFormat(*heading, FragmentData::HEADING3));
	FormatData nativeHeading;
	nativeParser.parseBlock(headingSource, &nativeHeading);
	REQUIRE(heading->getMask() == nativeHeading.getMask());
	REQUIRE(formatRanges(*heading) == formatRanges(nativeHeading));

	const QStringList taskListSources = {
	    QStringLiteral("- [x] 完成的任務"),
	    QStringLiteral("- [ ] pending task"),
	};
	for (const QString& taskSource : taskListSources)
	{
		std::unique_ptr<FormatData> taskResult(backend.parseBlock(taskSource));
		FormatData nativeTaskResult;
		nativeParser.parseBlock(taskSource, &nativeTaskResult);

		REQUIRE(taskResult);
		REQUIRE(taskResult->getMask() == nativeTaskResult.getMask());
		REQUIRE(formatRanges(*taskResult) == formatRanges(nativeTaskResult));
		REQUIRE(hasFormat(*taskResult, taskSource.contains(QStringLiteral("[x]"))
		                                   ? FragmentData::CHECKED_END
		                                   : FragmentData::UNCHECKED_END));
	}

	const QString fallbackSource =
	    QStringLiteral("A [link](https://example.com) and ![image](image.png)");
	std::unique_ptr<FormatData> fallback(backend.parseBlock(fallbackSource));
	REQUIRE(fallback);
	FormatData nativeFallback;
	nativeParser.parseBlock(fallbackSource, &nativeFallback);
	REQUIRE(fallback->getMask() == nativeFallback.getMask());
	REQUIRE(formatRanges(*fallback) == formatRanges(nativeFallback));
}
#endif
