#include <catch2/catch_test_macros.hpp>

#include "markdown/tables/markdowntablemodel.h"
#include "markdown/tables/markdowntableserializer.h"

TEST_CASE("MarkdownTableModel preserves source cell ranges and alignment",
          "[MarkdownTable][Model]")
{
	const QStringList source = {
	    "| 名稱 | code |",
	    "| :--- | ---: |",
	    "| 茶 🍵 | `a|b` |",
	    "| | value |"};
	const TableSourceTable mapped = TableSourceMapper::mapTable(source.join('\n'));

	MarkdownTableModel model;
	REQUIRE(MarkdownTableModel::fromSource(source, mapped, &model));
	REQUIRE(model.isValid());
	REQUIRE(model.rowCount() == 4);
	REQUIRE(model.columnCount() == 2);
	REQUIRE(model.alignmentAt(0) == 1);
	REQUIRE(model.alignmentAt(1) == 3);

	const auto* header = model.rowAt(0);
	REQUIRE(header != nullptr);
	REQUIRE(header->kind == MarkdownTableModel::RowKind::Header);
	REQUIRE(header->cells.at(0).text == "名稱");
	REQUIRE(header->cells.at(1).text == "code");

	const auto* body = model.rowAt(2);
	REQUIRE(body != nullptr);
	REQUIRE(body->cells.at(0).text == "茶 🍵");
	REQUIRE(body->cells.at(1).text == "`a|b`");
	REQUIRE(body->source.mid(body->cells.at(1).sourceRange.first,
	                         body->cells.at(1).sourceRange.second -
	                             body->cells.at(1).sourceRange.first) ==
	        "`a|b`");

	const auto* emptyCellRow = model.rowAt(3);
	REQUIRE(emptyCellRow != nullptr);
	REQUIRE(emptyCellRow->cells.at(0).text.isEmpty());
	REQUIRE(emptyCellRow->cells.at(0).sourceRange.first ==
	        emptyCellRow->cells.at(0).sourceRange.second);
}

TEST_CASE("MarkdownTableModel rejects inconsistent or invalid source",
          "[MarkdownTable][Model]")
{
	const TableSourceTable mapped =
	    TableSourceMapper::mapTable("| a | b |\n| --- | --- |\n| 1 | 2 |");
	MarkdownTableModel model;
	REQUIRE_FALSE(MarkdownTableModel::fromSource(
	    {"| a | b |", "| --- | --- |"}, mapped, &model));
	REQUIRE_FALSE(MarkdownTableModel::fromSource(
	    {"| a | b |", "| --- | --- |", "| 1 | 2 |"},
	    TableSourceTable{}, &model));
	REQUIRE_FALSE(model.isValid());
}

TEST_CASE("MarkdownTableSerializer escapes pipes and preserves alignment",
          "[MarkdownTable][Serializer]")
{
	const QStringList source = {
	    "| old | code |",
	    "| :--- | ---: |",
	    "| value | `x|y` |"};
	MarkdownTableModel model;
	REQUIRE(MarkdownTableModel::fromSource(
	    source, TableSourceMapper::mapTable(source.join('\n')), &model));

	QString markdown;
	REQUIRE(MarkdownTableSerializer::serialize(
	    model, {{"new|value", "`p|q`"}, {"", "tail"}}, &markdown));
	REQUIRE(markdown ==
	        "| new\\|value | `p|q` |\n| :--- | ---: |\n|  | tail |");
}

TEST_CASE("MarkdownTableSerializer rejects ambiguous cell content",
          "[MarkdownTable][Serializer]")
{
	const QStringList source = {"| a |", "| --- |", "| b |"};
	MarkdownTableModel model;
	REQUIRE(MarkdownTableModel::fromSource(
	    source, TableSourceMapper::mapTable(source.join('\n')), &model));

	QString markdown = "unchanged";
	REQUIRE_FALSE(MarkdownTableSerializer::serialize(
	    model, {{"unclosed ` code"}, {"ok"}}, &markdown));
	REQUIRE(markdown == "unchanged");
	REQUIRE_FALSE(MarkdownTableSerializer::serialize(
	    model, {{"multi\nline"}, {"ok"}}, &markdown));
}
