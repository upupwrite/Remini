#include <algorithm>
#include <tuple>

#include <catch2/catch_all.hpp>

#include "parsing/blockstructure.h"
#include "parsing/formatdata.h"
#include "parsing/markdownparser.h"
#include "parsing/markdownparserbackend.h"
#include "parsing/md4cmarkdownparserbackend.h"
#include "parsing/tablesourcemapper.h"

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
	MarkdownParseService service{
	    std::make_unique<NativeMarkdownParserBackend>()};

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

TEST_CASE("TableSourceMapper preserves exact cell source ranges",
          "[TableSourceMapper][MarkdownParserBackend]")
{
	const QString source =
	    QStringLiteral("| left | `a|b` | escaped \\| pipe |  |");
	const TableSourceRow mapped = TableSourceMapper::mapRow(source);

	REQUIRE(mapped.valid);
	REQUIRE(mapped.cells.size() == 4);
	REQUIRE(source.mid(mapped.cells.at(0).first,
	                   mapped.cells.at(0).second - mapped.cells.at(0).first) ==
	        QStringLiteral("left"));
	REQUIRE(source.mid(mapped.cells.at(1).first,
	                   mapped.cells.at(1).second - mapped.cells.at(1).first) ==
	        QStringLiteral("`a|b`"));
	REQUIRE(source.mid(mapped.cells.at(2).first,
	                   mapped.cells.at(2).second - mapped.cells.at(2).first) ==
	        QStringLiteral("escaped \\| pipe"));
	REQUIRE(mapped.cells.at(3).first == mapped.cells.at(3).second);
}

TEST_CASE("TableSourceMapper rejects ambiguous inline code delimiters",
          "[TableSourceMapper][MarkdownParserBackend]")
{
	const TableSourceRow mapped =
	    TableSourceMapper::mapRow(QStringLiteral("| text | `unclosed |"));
	REQUIRE_FALSE(mapped.valid);
	REQUIRE(mapped.cells.isEmpty());
}

TEST_CASE("TableSourceMapper supports CJK and supplementary-plane text",
          "[TableSourceMapper][MarkdownParserBackend]")
{
	const QString source = QString::fromUtf8("| 東京 | 😀 | end |");
	const TableSourceRow mapped = TableSourceMapper::mapRow(source);

	REQUIRE(mapped.valid);
	REQUIRE(mapped.cells.size() == 3);
	REQUIRE(source.mid(mapped.cells.at(0).first,
	                   mapped.cells.at(0).second - mapped.cells.at(0).first) ==
	        QStringLiteral("東京"));
	REQUIRE(source.mid(mapped.cells.at(1).first,
	                   mapped.cells.at(1).second - mapped.cells.at(1).first) ==
	        QString::fromUtf8("😀"));
}

TEST_CASE("TableSourceMapper maps a complete CRLF table",
          "[TableSourceMapper][MarkdownParserBackend]")
{
	const QString source = QString::fromUtf8(
	    "| Name | Value | Note |\r\n"
	    "| :--- | :---: | ---: |\r\n"
	    "| 東京 | `x|y` | escaped \\| pipe |\r\n"
	    "| 😀 | 42 | end |\r\n");
	const TableSourceTable mapped = TableSourceMapper::mapTable(source);

	REQUIRE(mapped.valid);
	REQUIRE(mapped.columnCount == 3);
	REQUIRE(mapped.rows.size() == 4);
	REQUIRE((mapped.alignments == QVector<int>{1, 2, 3}));
	const auto cell = mapped.rows.at(2).cells.at(1);
	const QString sourceRow =
	    QString::fromUtf8("| 東京 | `x|y` | escaped \\| pipe |");
	REQUIRE(sourceRow.mid(cell.first, cell.second - cell.first) ==
	        QStringLiteral("`x|y`"));
}

TEST_CASE("TableSourceMapper rejects inconsistent table widths",
          "[TableSourceMapper][MarkdownParserBackend]")
{
	const TableSourceTable mapped = TableSourceMapper::mapTable(
	    QStringLiteral("| A | B |\n| --- | --- |\n| only one cell |"));
	REQUIRE_FALSE(mapped.valid);
	REQUIRE(mapped.rows.isEmpty());
}

#ifdef REMINI_HAS_MD4C
TEST_CASE("MD4C validates complete table semantics and source ranges",
          "[MarkdownParserBackend][MD4C][Table]")
{
	const QString source = QString::fromUtf8(
	    "| Name | Value | Note |\r\n"
	    "| :--- | :---: | ---: |\r\n"
	    "| 東京 | `x|y` | escaped \\| pipe |\r\n"
	    "| 😀 | 42 | end |\r\n");

	TableSourceTable mapped;
	REQUIRE(Md4cMarkdownParserBackend::validateTable(source, &mapped));
	REQUIRE(mapped.valid);
	REQUIRE(mapped.columnCount == 3);
	REQUIRE(mapped.rows.size() == 4);
	REQUIRE((mapped.alignments == QVector<int>{1, 2, 3}));
}

TEST_CASE("MD4C rejects non-table and ambiguous table source",
          "[MarkdownParserBackend][MD4C][Table]")
{
	REQUIRE_FALSE(Md4cMarkdownParserBackend::validateTable(
	    QStringLiteral("This is not a table.")));
	REQUIRE_FALSE(Md4cMarkdownParserBackend::validateTable(
	    QStringLiteral("| A | B |\n| --- | --- |\n| `broken | value |")));
}
#endif

TEST_CASE("BlockStructureScanner validates complete tables with MD4C",
          "[BlockStructureScanner][MD4C][Table]")
{
	QTextDocument document;
	document.setPlainText(QString::fromUtf8(
	    "| Name | Value |\n"
	    "| :--- | ---: |\n"
	    "| 東京 | 42 |\n"));

	const QVector<BlockStructure> structures =
	    BlockStructureScanner(document).scan();
	REQUIRE(structures.size() == 1);
	REQUIRE(structures.first().kind == BlockStructure::Kind::Table);
#ifdef REMINI_HAS_MD4C
	REQUIRE(structures.first().md4cValidated);
	REQUIRE(structures.first().sourceTable.valid);
	REQUIRE(structures.first().sourceTable.columnCount == 2);
	REQUIRE(structures.first().sourceTable.rows.size() == 3);
#else
	REQUIRE_FALSE(structures.first().md4cValidated);
#endif
}

TEST_CASE("BlockStructureScanner keeps malformed tables on the native path",
          "[BlockStructureScanner][Table]")
{
	QTextDocument document;
	document.setPlainText(QStringLiteral(
	    "| A | B |\n"
	    "| --- | --- |\n"
	    "| only one cell |"));

	const QVector<BlockStructure> structures =
	    BlockStructureScanner(document).scan();
	REQUIRE(structures.size() == 1);
	REQUIRE(structures.first().kind == BlockStructure::Kind::Table);
	REQUIRE_FALSE(structures.first().md4cValidated);
	REQUIRE_FALSE(structures.first().sourceTable.valid);
}

TEST_CASE("BlockStructureScanner ignores table-like text inside fenced code",
          "[BlockStructureScanner][Table]")
{
	QTextDocument document;
	document.setPlainText(QStringLiteral(
	    "```markdown\n"
	    "| A | B |\n"
	    "| --- | --- |\n"
	    "```\n"));

	const QVector<BlockStructure> structures =
	    BlockStructureScanner(document).scan();
	REQUIRE(structures.size() == 1);
	REQUIRE(structures.first().kind == BlockStructure::Kind::CodeFence);
}


#ifdef REMINI_HAS_MD4C
TEST_CASE("MD4C backend preserves native source ranges across Unicode and entities",
          "[MarkdownParserBackend][MD4C][Regression]")
{
	const QStringList sources = {
	    QString::fromUtf8("**東京** and 😀 and **東京**"),
	    QStringLiteral("**A &amp; B** and &quot;quoted&quot; text"),
	    QStringLiteral("Nested **bold *italic* text** remains mapped"),
	    QStringLiteral("Repeated **same** text and **same** text"),
	};

	Md4cMarkdownParserBackend backend;
	MarkdownParser nativeParser;

	for (const QString& source : sources)
	{
		std::unique_ptr<FormatData> actual(backend.parseBlock(source));
		FormatData expected;
		nativeParser.parseBlock(source, &expected);

		INFO(source.toStdString());
		REQUIRE(actual);
		REQUIRE(actual->getMask().size() == source.size());
		REQUIRE(actual->getMask() == expected.getMask());
		REQUIRE(formatRanges(*actual) == formatRanges(expected));
	}
}

TEST_CASE("MD4C backend discards partial output for unsupported constructs",
          "[MarkdownParserBackend][MD4C][Regression]")
{
	const QStringList sources = {
	    QStringLiteral("[link](https://example.com) and **bold**"),
	    QStringLiteral("![image](image.png) and ~~deleted~~"),
	    QStringLiteral("<https://example.com> and *italic*"),
	};

	Md4cMarkdownParserBackend backend;
	MarkdownParser nativeParser;

	for (const QString& source : sources)
	{
		std::unique_ptr<FormatData> actual(backend.parseBlock(source));
		FormatData expected;
		nativeParser.parseBlock(source, &expected);

		INFO(source.toStdString());
		REQUIRE(actual);
		REQUIRE(actual->getMask() == expected.getMask());
		REQUIRE(formatRanges(*actual) == formatRanges(expected));
	}
}
#endif


#ifdef REMINI_HAS_MD4C
TEST_CASE("MD4C source mapping does not skip ordinary source characters",
          "[MarkdownParserBackend][MD4C][Regression]")
{
	const QStringList sources = {
	    QStringLiteral("prefix **bold** suffix"),
	    QStringLiteral("text *italic* and ~~deleted~~"),
	    QStringLiteral("### heading ###"),
	    QStringLiteral("**same** between **same**"),
	    QStringLiteral("***ambiguous delimiter run***"),
	    QStringLiteral("literal * and _ markers before **bold**"),
	    QStringLiteral("**bold** then `code` then ~~deleted~~"),
	    QStringLiteral("**outer *inner* tail**"),
	    QStringLiteral("**outer *inner***"),
	    QStringLiteral("**outer `code` tail**"),
	    QStringLiteral("before \\*escaped marker\\* and **strong**"),
	    QStringLiteral("___triple underscore___"),
	    QStringLiteral("~~deleted *with emphasis*~~"),
	    QStringLiteral("``code with ` inside``` and **bold**"),
	    QStringLiteral("**bold** followed by punctuation!"),
	    QStringLiteral("A <https://example.com> autolink then *italic*"),
	    QStringLiteral("> quoted **bold** text"),
	    QStringLiteral("- list item with ~~deletion~~"),
	};

	Md4cMarkdownParserBackend backend;
	MarkdownParser nativeParser;
	for (const QString& source : sources)
	{
		std::unique_ptr<FormatData> actual(backend.parseBlock(source));
		FormatData expected;
		nativeParser.parseBlock(source, &expected);

		INFO(source.toStdString());
		REQUIRE(actual);
		REQUIRE(actual->getMask() == expected.getMask());
		REQUIRE(formatRanges(*actual) == formatRanges(expected));
	}
}
#endif
