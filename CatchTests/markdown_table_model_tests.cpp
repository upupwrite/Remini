#include <catch2/catch_test_macros.hpp>

#include <limits>
#include <QImage>
#include <QPainter>

#include "markdown/tables/markdowntablemodel.h"
#include "markdown/tables/markdowntableinteraction.h"
#include "markdown/tables/markdowntablelayout.h"
#include "markdown/tables/markdowntableserializer.h"
#include "markdown/tables/markdowntablerenderer.h"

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

TEST_CASE("MarkdownTableSerializer supports adding body rows",
          "[MarkdownTable][Serializer]")
{
	const QStringList source = {
	    "| name | value |",
	    "| :--- | ---: |",
	    "| tea | 42 |"};
	MarkdownTableModel model;
	REQUIRE(MarkdownTableModel::fromSource(
	    source, TableSourceMapper::mapTable(source.join('\n')), &model));

	QString markdown;
	REQUIRE(MarkdownTableSerializer::serialize(
	    model, {{"tea", "42"}, {"coffee", ""}}, &markdown));
	REQUIRE(markdown ==
	        "| tea | 42 |\n| :--- | ---: |\n| coffee |  |");
}

TEST_CASE("MarkdownTableInteraction navigates cells and skips delimiter row",
          "[MarkdownTable][Interaction]")
{
    const QStringList source = {
        "| a | b |",
        "| --- | --- |",
        "| 1 | 2 |",
        "| 3 | 4 |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableInteraction::MoveResult result;
    REQUIRE(MarkdownTableInteraction::move(model, {0, 0}, false, &result));
    REQUIRE(result.position.row == 0);
    REQUIRE(result.position.column == 1);
    REQUIRE_FALSE(result.appendBodyRow);

    REQUIRE(MarkdownTableInteraction::move(model, {0, 1}, false, &result));
    REQUIRE(result.position.row == 2);
    REQUIRE(result.position.column == 0);
    REQUIRE_FALSE(result.appendBodyRow);

    REQUIRE(MarkdownTableInteraction::move(model, {2, 0}, true, &result));
    REQUIRE(result.position.row == 0);
    REQUIRE(result.position.column == 1);

    REQUIRE(MarkdownTableInteraction::move(model, {3, 1}, false, &result));
    REQUIRE(result.position.row == 4);
    REQUIRE(result.position.column == 0);
    REQUIRE(result.appendBodyRow);
}

TEST_CASE("MarkdownTableInteraction requests first body row and rejects invalid moves",
          "[MarkdownTable][Interaction]")
{
    const QStringList source = {"| a | b |", "| --- | --- |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableInteraction::MoveResult result;
    REQUIRE(MarkdownTableInteraction::move(model, {0, 1}, false, &result));
    REQUIRE(result.position.row == 2);
    REQUIRE(result.appendBodyRow);

    REQUIRE_FALSE(MarkdownTableInteraction::move(model, {0, 0}, true, &result));
    REQUIRE_FALSE(MarkdownTableInteraction::move(model, {1, 0}, false, &result));
    REQUIRE_FALSE(MarkdownTableInteraction::move(model, {-1, 0}, false, &result));
}

TEST_CASE("MarkdownTableLayout computes cell geometry and hit testing",
          "[MarkdownTable][Layout]")
{
    const QStringList source = {
        "| name | value |",
        "| --- | ---: |",
        "| short | a longer value |",
        "| x | y |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout layout;
    REQUIRE(layout.rebuild(model, QFont("Sans Serif", 12)));
    REQUIRE(layout.isValid());
    REQUIRE(layout.width() > 0.0);
    REQUIRE(layout.height() > 0.0);
    REQUIRE(layout.rowCount() == 3);
    REQUIRE(layout.columnCount() == 2);
    REQUIRE(layout.modelRowAt(0) == 0);
    REQUIRE(layout.modelRowAt(1) == 2);
    REQUIRE(layout.modelRowAt(2) == 3);
    REQUIRE(layout.modelRowAt(-1) == -1);
    REQUIRE(layout.modelRowAt(3) == -1);
    REQUIRE(layout.layoutRowAt(-0.1) == -1);
    REQUIRE(layout.layoutRowAt(0.0) == 0);
    REQUIRE(layout.layoutRowAt(layout.cellRect(2, 0).top()) == 1);
    REQUIRE(layout.layoutRowAt(layout.height()) == -1);
    REQUIRE(layout.rowRect(1).isNull());
    REQUIRE(layout.rowRect(2).height() > 0.0);

    const QRectF headerCell = layout.cellRect(0, 0);
    const QRectF bodyCell = layout.cellRect(2, 1);
    REQUIRE(headerCell.isValid());
    REQUIRE(bodyCell.isValid());
    REQUIRE(bodyCell.left() > headerCell.left());
    REQUIRE(layout.cellRect(1, 0).isNull());

    MarkdownTableLayout::CellPosition position;
    const QPointF bodyCellCenter = bodyCell.center();
    REQUIRE(layout.hitTest(bodyCellCenter, &position));
    REQUIRE(position.row == 2);
    REQUIRE(position.column == 1);
    REQUIRE_FALSE(layout.hitTest(QPointF(-1.0, 0.0), &position));
    REQUIRE_FALSE(layout.hitTest(QPointF(layout.width(), 0.0), &position));
}

TEST_CASE("MarkdownTableLayout rejects invalid input without replacing layout",
          "[MarkdownTable][Layout]")
{
    const QStringList source = {"| a |", "| --- |", "| b |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout layout;
    REQUIRE(layout.rebuild(model, QFont()));
    const qreal previousWidth = layout.width();
    REQUIRE_FALSE(layout.rebuild(MarkdownTableModel{}, QFont()));
    REQUIRE(layout.isValid());
    REQUIRE(layout.width() == previousWidth);
}


TEST_CASE("MarkdownTableLayout uses stable prefix boundaries for hit testing",
          "[MarkdownTable][Layout]")
{
    const QStringList source = {
        "| short | a much wider second column |",
        "| --- | --- |",
        "| 茶 🍵 | value |",
        "| x | y |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout layout;
    REQUIRE(layout.rebuild(model, QFont("Sans Serif", 12), 5.0, 3.0));

    const QRectF first = layout.cellRect(0, 0);
    const QRectF second = layout.cellRect(0, 1);
    REQUIRE(first.right() == second.left());
    REQUIRE(second.right() == layout.width());

    MarkdownTableLayout::CellPosition position;
    REQUIRE(layout.hitTest(QPointF(second.left(), second.center().y()),
                           &position));
    REQUIRE(position.row == 0);
    REQUIRE(position.column == 1);

    const QRectF nextRow = layout.cellRect(2, 0);
    REQUIRE(layout.hitTest(QPointF(0.0, nextRow.top()), &position));
    REQUIRE(position.row == 2);
    REQUIRE(position.column == 0);

    REQUIRE_FALSE(layout.hitTest(QPointF(0.0, layout.height()), &position));
    REQUIRE_FALSE(layout.hitTest(QPointF(layout.width(), 0.0), &position));
    REQUIRE_FALSE(layout.hitTest(QPointF(1.0, 1.0), nullptr));
}

TEST_CASE("MarkdownTableLayout rejects non-finite padding transactionally",
          "[MarkdownTable][Layout]")
{
    const QStringList source = {"| a |", "| --- |", "| b |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout layout;
    REQUIRE(layout.rebuild(model, QFont()));
    const qreal previousWidth = layout.width();
    const qreal previousHeight = layout.height();
    const qreal invalidPadding = std::numeric_limits<qreal>::quiet_NaN();

    REQUIRE_FALSE(layout.rebuild(model, QFont(), invalidPadding, 4.0));
    REQUIRE_FALSE(layout.rebuild(model, QFont(), 8.0, invalidPadding));
    REQUIRE(layout.isValid());
    REQUIRE(layout.width() == previousWidth);
    REQUIRE(layout.height() == previousHeight);
}


TEST_CASE("MarkdownTableLayout wraps long cell text within viewport constraints",
          "[MarkdownTable][Layout]")
{
    const QStringList source = {
        "| item | description |",
        "| --- | --- |",
        "| tea | A long description with several words that should wrap onto multiple lines |",
        "| coffee | short |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout::Options options;
    options.horizontalPadding = 6.0;
    options.verticalPadding = 3.0;
    options.viewportWidth = 220.0;
    options.minimumColumnWidth = 48.0;
    options.maximumColumnWidth = 180.0;
    options.wrapText = true;

    MarkdownTableLayout wrapped;
    REQUIRE(wrapped.rebuild(model, QFont("Sans Serif", 12), options));
    REQUIRE(wrapped.width() <= 220.0);
    REQUIRE(wrapped.cellRect(2, 1).height() >
            wrapped.cellRect(3, 1).height());

    options.wrapText = false;
    MarkdownTableLayout unwrapped;
    REQUIRE(unwrapped.rebuild(model, QFont("Sans Serif", 12), options));
    REQUIRE(unwrapped.cellRect(2, 1).height() ==
            unwrapped.cellRect(3, 1).height());
}

TEST_CASE("MarkdownTableLayout preserves minimum widths when viewport is narrow",
          "[MarkdownTable][Layout]")
{
    const QStringList source = {
        "| left | right |",
        "| --- | --- |",
        "| a | b |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout::Options options;
    options.viewportWidth = 40.0;
    options.minimumColumnWidth = 36.0;
    options.maximumColumnWidth = 100.0;

    MarkdownTableLayout layout;
    REQUIRE(layout.rebuild(model, QFont(), options));
    REQUIRE(layout.width() >= 72.0);
    REQUIRE(layout.cellRect(0, 1).left() >= 36.0);
}


TEST_CASE("MarkdownTableLayout wraps unbroken tokens instead of overflowing cells",
          "[MarkdownTable][Layout]")
{
    const QStringList source = {
        "| value |",
        "| --- |",
        "| ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout::Options options;
    options.minimumColumnWidth = 64.0;
    options.maximumColumnWidth = 96.0;
    options.viewportWidth = 96.0;
    options.wrapText = true;

    MarkdownTableLayout wrapped;
    REQUIRE(wrapped.rebuild(model, QFont("Sans Serif", 12), options));
    options.wrapText = false;
    MarkdownTableLayout unwrapped;
    REQUIRE(unwrapped.rebuild(model, QFont("Sans Serif", 12), options));
    REQUIRE(wrapped.cellRect(2, 0).height() >
            unwrapped.cellRect(2, 0).height());
}

TEST_CASE("MarkdownTableLayout distributes viewport width without violating minimums",
          "[MarkdownTable][Layout]")
{
    const QStringList source = {
        "| dominant | small | tiny |",
        "| --- | --- | --- |",
        "| a very long cell value that determines the natural width | x | y |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout::Options options;
    options.viewportWidth = 120.0;
    options.minimumColumnWidth = 32.0;
    options.maximumColumnWidth = 480.0;

    MarkdownTableLayout layout;
    REQUIRE(layout.rebuild(model, QFont("Sans Serif", 12), options));
    REQUIRE(layout.width() <= options.viewportWidth + 0.001);
    for (int column = 0; column < model.columnCount(); ++column)
        REQUIRE(layout.cellRect(0, column).width() >=
                options.minimumColumnWidth);
}


TEST_CASE("Table source mapping rejects inconsistent rows and invalid delimiters",
          "[MarkdownTable][Model]")
{
    const TableSourceTable inconsistent = TableSourceMapper::mapTable(
        "| a | b |\n| --- | --- |\n| only one cell |");
    REQUIRE_FALSE(inconsistent.valid);

    const TableSourceTable shortDelimiter = TableSourceMapper::mapTable(
        "| a | b |\n| - | --- |\n| 1 | 2 |");
    REQUIRE_FALSE(shortDelimiter.valid);

    const TableSourceTable valid = TableSourceMapper::mapTable(
        "| a | b |\n| :--- | ---: |\n| 1 | 2 |");
    REQUIRE(valid.valid);
    REQUIRE(valid.columnCount == 2);
    REQUIRE(valid.alignments.size() == 2);
}
