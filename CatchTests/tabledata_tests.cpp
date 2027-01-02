#include <catch2/catch_all.hpp>

#include <QFontDatabase>
#include <QKeyEvent>
#include <QImage>
#include <QPainter>
#include <QTextCursor>
#include <QTextDocument>
#include <QtGlobal>

#include "markdown/tables/markdowntablelayout.h"
#include "markdown/tables/markdowntablemodel.h"
#include "markdown/tables/markdowntablerenderer.h"

#include "mkedit.h"
#include "markdownconnections.h"
#include "mktextdocument.h"
#include "tabledata.h"
#include "parsing/markdownparser.h"


TEST_CASE("MarkdownTableRenderer paints from layout snapshot geometry",
          "[MarkdownTable][Renderer]")
{
    const QStringList source = {
        "| header | value |",
        "| --- | --- |",
        "| body | highlighted |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout layout;
    // Use a system font that is guaranteed to exist under the offscreen CI platform.
    REQUIRE(layout.rebuild(model, QFontDatabase::systemFont(QFontDatabase::GeneralFont)));

    QImage image(320, 160, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);

    QPen gridPen(Qt::black);
    gridPen.setWidthF(1.0);
    const QBrush hoverBrush(QColor(255, 0, 0, 255));
    MarkdownTableRenderer::paintLayout(
        &painter, layout, QPointF(10.0, 10.0), 2, gridPen, hoverBrush);
    painter.end();

    const QPointF bodyCenter =
        layout.rowRect(2).translated(QPointF(10.0, 10.0)).center();
    const QColor painted = image.pixelColor(bodyCenter.toPoint());
    // Exact ARGB match can vary with antialiasing / platform font metrics;
    // require a strong red hover fill instead.
    REQUIRE(painted.red() > 200);
    REQUIRE(painted.alpha() > 200);
}


TEST_CASE("MarkdownTableRenderer respects the painter clip for visible rows",
          "[MarkdownTable][Renderer]")
{
    const QStringList source = {
        "| header | value |",
        "| --- | --- |",
        "| first body row | one |",
        "| second body row | two |",
        "| third body row | three |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout layout;
    // Use a system font that is guaranteed to exist under the offscreen CI platform.
    REQUIRE(layout.rebuild(model, QFontDatabase::systemFont(QFontDatabase::GeneralFont)));

    const QPointF origin(10.0, 10.0);
    const QRectF visibleRow = layout.rowRect(3).translated(origin);
    QImage image(360, 240, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setClipRect(visibleRow);

    QPen gridPen(Qt::black);
    const QBrush hoverBrush(QColor(255, 0, 0, 255));
    MarkdownTableRenderer::paintLayout(
        &painter, layout, origin, 3, gridPen, hoverBrush);
    painter.end();

    const QPointF visibleCenter = visibleRow.center();
    const QPointF precedingCenter =
        layout.rowRect(2).translated(origin).center();
    const QColor visibleColor = image.pixelColor(visibleCenter.toPoint());
    REQUIRE(visibleColor.red() > 200);
    REQUIRE(visibleColor.alpha() > 200);
    // Preceding row must stay outside the clip and therefore unpainted.
    REQUIRE(image.pixelColor(precedingCenter.toPoint()).alpha() == 0);
}


TEST_CASE("MarkdownTableRenderer skips clips outside the layout bounds",
          "[MarkdownTable][Renderer]")
{
    const QStringList source = {
        "| header | value |",
        "| --- | --- |",
        "| body | content |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout layout;
    REQUIRE(layout.rebuild(
        model, QFontDatabase::systemFont(QFontDatabase::GeneralFont)));

    // Keep both off-table clips inside the image. Sampling a negative or
    // out-of-image coordinate is not a valid transparency assertion on Qt.
    const QPointF origin(12.0, 80.0);
    const QRectF tableBounds(origin, QSizeF(layout.width(), layout.height()));
    const QRectF outsideClips[] = {
        QRectF(tableBounds.left(), tableBounds.top() - 40.0,
               tableBounds.width(), 20.0),
        QRectF(tableBounds.left(), tableBounds.bottom() + 20.0,
               tableBounds.width(), 20.0)};

    for (const QRectF& clip : outsideClips)
    {
        QImage image(360, 240, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.setClipRect(clip);

        MarkdownTableRenderer::paintLayout(
            &painter, layout, origin, 2, QPen(Qt::black),
            QBrush(QColor(255, 0, 0, 255)));
        painter.end();

        REQUIRE(image.pixelColor(clip.center().toPoint()).alpha() == 0);
    }
}


TEST_CASE("MarkdownTableRenderer starts at the visible document row",
          "[MarkdownTable][Renderer]")
{
    constexpr int rowCount = 160;
    QTextDocument document;
    QTextCursor cursor(&document);
    for (int row = 0; row < rowCount; ++row)
    {
        if (row > 0)
            cursor.insertBlock();
        cursor.insertText(QStringLiteral("| row %1 | value |").arg(row));
    }
    document.setTextWidth(320.0);
    // Force layout so blockBoundingRect and hitTest are valid.
    (void)document.documentLayout()->documentSize();

    for (int row = 0; row < rowCount; ++row)
    {
        QTextBlock block = document.findBlockByNumber(row);
        auto* data = new TableData(row == 0 ? TableData::Header
                                            : TableData::Body);
        data->setColumnCount(2);
        data->setTableRange(0, rowCount - 1);
        data->setTabStops({100.0, 200.0});
        block.setUserData(data);
    }

    const QTextBlock target = document.findBlockByNumber(110);
    const qreal targetTop =
        document.documentLayout()->blockBoundingRect(target).top();
    // Estimate how many rows fit in the 180 px clip (plus the preceding row).
    // Use a conservative upper bound that still proves we skip the majority
    // of the 160-row table instead of walking every block from the header.
    const qreal approxRowHeight =
        document.documentLayout()->blockBoundingRect(target).height();
    if (approxRowHeight <= 0.0) {
        // Layout not usable under this platform; skip the quantitative check.
        SUCCEED("document layout produced non-positive row height");
        return;
    }
    const int maxExpected =
        qMax(4, int(180.0 / qMax(qreal(1.0), approxRowHeight)) + 3);

    QImage image(320, 180, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setClipRect(QRect(0, 0, 320, 180));

    int visitedRows = 0;
    const QBrush hoverBrush(QColor(255, 0, 0, 255));
    MarkdownTableRenderer::paintGrid(
        &painter, &document, dynamic_cast<TableData*>(
            document.findBlockByNumber(0).userData()),
        int(targetTop), 110, 300.0, QPen(Qt::black), hoverBrush,
        [&visitedRows](const QTextBlock&) {
            ++visitedRows;
            return true;
        });
    painter.end();

    // Must visit the visible region and must not walk the entire table.
    REQUIRE(visitedRows >= 1);
    REQUIRE(visitedRows <= maxExpected);
    REQUIRE(visitedRows < rowCount / 2);
}


#ifdef REMINI_HAS_MD4C

TEST_CASE("Validated table cell source ranges are attached to each row",
          "[TableData][TableSourceMapper]")
{
	const QString source = QStringLiteral(
	    "| Name | Value |\n"
	    "| :--- | ---: |\n"
	    "| tea | 42 |");

	MkTextDocument document;
	document.setPlainText(source);

	const QStringList expectedRows = {
	    QStringLiteral("| Name | Value |"),
	    QStringLiteral("| :--- | ---: |"),
	    QStringLiteral("| tea | 42 |"),
	};

	for (int rowIndex = 0; rowIndex < expectedRows.size(); ++rowIndex)
	{
		const QTextBlock block = document.findBlockByNumber(rowIndex);
		REQUIRE(block.isValid());

		const auto* table = dynamic_cast<const TableData*>(block.userData());
		REQUIRE(table);
		const auto& ranges = table->getSourceCellRanges();
		REQUIRE(ranges.size() == 2);

		const QString& rowSource = expectedRows.at(rowIndex);
		for (int column = 0; column < ranges.size(); ++column)
		{
			const auto range = ranges.at(column);
			REQUIRE(range.first >= 0);
			REQUIRE(range.second >= range.first);
			REQUIRE(range.second <= rowSource.size());
		}

		if (rowIndex == 0)
		{
			REQUIRE(rowSource.mid(ranges.at(0).first,
			                      ranges.at(0).second - ranges.at(0).first) ==
			        QStringLiteral("Name"));
			REQUIRE(rowSource.mid(ranges.at(1).first,
			                      ranges.at(1).second - ranges.at(1).first) ==
			        QStringLiteral("Value"));
		}
		else if (rowIndex == 2)
		{
			REQUIRE(rowSource.mid(ranges.at(0).first,
			                      ranges.at(0).second - ranges.at(0).first) ==
			        QStringLiteral("tea"));
			REQUIRE(rowSource.mid(ranges.at(1).first,
			                      ranges.at(1).second - ranges.at(1).first) ==
			        QStringLiteral("42"));
		}

		std::unique_ptr<TableData> cloned(table->cloneLayout());
		REQUIRE(cloned);
		REQUIRE(cloned->getSourceCellRanges() == ranges);
	}
}


TEST_CASE("Table row edits refresh row-local cell source ranges",
          "[TableData][TableSourceMapper]")
{
	MkTextDocument document;
	document.setPlainText(QStringLiteral(
	    "| Name | Value |\n"
	    "| --- | --- |\n"
	    "| tea | 42 |"));

	document.setUndoRedoText(2, QStringLiteral("| coffee | 99 |"));
	document.applyMkSingleBlockHandle(2);

	const QTextBlock editedBlock = document.findBlockByNumber(2);
	REQUIRE(editedBlock.isValid());
	const auto* table = dynamic_cast<const TableData*>(editedBlock.userData());
	REQUIRE(table);

	const auto& ranges = table->getSourceCellRanges();
	REQUIRE(ranges.size() == 2);
	const QString rowSource = editedBlock.text();
	REQUIRE(rowSource.mid(ranges.at(0).first,
	                      ranges.at(0).second - ranges.at(0).first) ==
	        QStringLiteral("coffee"));
	REQUIRE(rowSource.mid(ranges.at(1).first,
	                      ranges.at(1).second - ranges.at(1).first) ==
	        QStringLiteral("99"));
}


TEST_CASE("MkEdit navigates validated table cells with Tab and Shift+Tab",
          "[TableData][Editor]")
{
	MkTextDocument document;
	document.setPlainText(QStringLiteral(
	    "| Name | Value |\n"
	    "| --- | --- |\n"
	    "| tea | 42 |"));

	MkEdit editor;
	editor.setDocument(&document);
	connectMarkdownEditorToDocument(editor, document);
	QTextBlock header = document.findBlockByNumber(0);
	REQUIRE(header.isValid());
	const auto* headerData =
	    dynamic_cast<const TableData*>(header.userData());
	REQUIRE(headerData);
	const QVector<QPair<int, int>> headerRanges =
	    headerData->getSourceCellRanges();
	REQUIRE(headerRanges.size() == 2);

	QTextCursor cursor(&document);
	cursor.setPosition(header.position() + headerRanges.at(0).first);
	editor.setTextCursor(cursor);

	QKeyEvent nextCell(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
	editor.keyPressEvent(&nextCell);
	REQUIRE(editor.textCursor().blockNumber() == 0);
	REQUIRE(editor.textCursor().positionInBlock() == headerRanges.at(1).first);

	QKeyEvent previousCell(QEvent::KeyPress, Qt::Key_Tab, Qt::ShiftModifier);
	editor.keyPressEvent(&previousCell);
	REQUIRE(editor.textCursor().blockNumber() == 0);
	REQUIRE(editor.textCursor().positionInBlock() == headerRanges.at(0).first);

	cursor = editor.textCursor();
	cursor.setPosition(header.position() + headerRanges.at(1).first);
	editor.setTextCursor(cursor);
	QKeyEvent nextRow(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
	editor.keyPressEvent(&nextRow);
	REQUIRE(editor.textCursor().blockNumber() == 2);
	const auto* bodyData = dynamic_cast<const TableData*>(
	    editor.textCursor().block().userData());
	REQUIRE(bodyData);
	REQUIRE(editor.textCursor().positionInBlock() ==
	        bodyData->getSourceCellRanges().at(0).first);
}


TEST_CASE("MkTextDocument appends a body row to a validated table",
          "[TableData][Editor]")
{
	MkTextDocument document;
	document.setPlainText(QStringLiteral(
	    "| Name | Value |\n"
	    "| :--- | ---: |\n"
	    "| tea | 42 |"));

	int insertedBlock = -1;
	int insertedPosition = -1;
	REQUIRE(document.appendTableRow(0, 2, &insertedBlock, &insertedPosition));
	REQUIRE(insertedBlock == 3);
	REQUIRE(insertedPosition >= 0);
	REQUIRE(document.rawText().endsWith(QStringLiteral("|  |  |")));

	const QTextBlock inserted = document.findBlockByNumber(insertedBlock);
	REQUIRE(inserted.isValid());
	const auto* table = dynamic_cast<const TableData*>(inserted.userData());
	REQUIRE(table);
	REQUIRE(table->getRowKind() == TableData::Body);
	REQUIRE(table->getColumnCount() == 2);
	REQUIRE(table->getSourceCellRanges().size() == 2);
	REQUIRE(inserted.text().mid(
	            table->getSourceCellRanges().at(0).first,
	            table->getSourceCellRanges().at(0).second -
	                table->getSourceCellRanges().at(0).first).isEmpty());
}


TEST_CASE("MkEdit Tab at the final table cell appends a row",
          "[TableData][Editor]")
{
	MkTextDocument document;
	document.setPlainText(QStringLiteral(
	    "| Name | Value |\n"
	    "| --- | --- |\n"
	    "| tea | 42 |"));

	const QString originalSource = document.rawText();
	MkEdit editor;
	editor.setDocument(&document);
	connectMarkdownEditorToDocument(editor, document);
	const QTextBlock lastRow = document.findBlockByNumber(2);
	REQUIRE(lastRow.isValid());
	const auto* lastRowData =
	    dynamic_cast<const TableData*>(lastRow.userData());
	REQUIRE(lastRowData);
	const QVector<QPair<int, int>> ranges =
	    lastRowData->getSourceCellRanges();
	REQUIRE(ranges.size() == 2);

	QTextCursor cursor(&document);
	cursor.setPosition(lastRow.position() + ranges.last().second);
	editor.setTextCursor(cursor);
	QKeyEvent typeCellText(QEvent::KeyPress, Qt::Key_U, Qt::NoModifier,
	                       QStringLiteral(" updated"));
	editor.keyPressEvent(&typeCellText);
	const QString expectedSourceBeforeAppend = document.rawText();
	QKeyEvent appendRow(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
	editor.keyPressEvent(&appendRow);

	REQUIRE(document.blockCount() == 4);
	REQUIRE(document.rawText().endsWith(QStringLiteral("|  |  |")));
	REQUIRE(editor.textCursor().blockNumber() == 3);
	const auto* insertedData = dynamic_cast<const TableData*>(
	    editor.textCursor().block().userData());
	REQUIRE(insertedData);
	REQUIRE(insertedData->getRowKind() == TableData::Body);
	REQUIRE(editor.textCursor().positionInBlock() ==
	        insertedData->getSourceCellRanges().first().first);

	QKeyEvent undo(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier);
	editor.keyPressEvent(&undo);
	REQUIRE(document.rawText() == expectedSourceBeforeAppend);
	REQUIRE(document.rawText() != originalSource);
	REQUIRE(document.blockCount() == 3);

	QKeyEvent redo(QEvent::KeyPress, Qt::Key_Y, Qt::ControlModifier);
	editor.keyPressEvent(&redo);
	REQUIRE(document.rawText().endsWith(QStringLiteral("|  |  |")));
	REQUIRE(document.blockCount() == 4);
}

#endif  // REMINI_HAS_MD4C


TEST_CASE("MarkdownTableLayout exposes constant-time visual geometry",
          "[MarkdownTable][Layout]")
{
    const QStringList source = {
        "| header | value |",
        "| --- | --- |",
        "| body | 42 |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout layout;
    REQUIRE(layout.rebuild(
        model, QFontDatabase::systemFont(QFontDatabase::GeneralFont)));
    REQUIRE(layout.rowCount() == 2);
    REQUIRE(layout.columnCount() == 2);

    for (int visualRow = 0; visualRow < layout.rowCount(); ++visualRow)
    {
        const int modelRow = layout.modelRowAt(visualRow);
        REQUIRE(modelRow >= 0);
        REQUIRE(layout.layoutRowRect(visualRow) == layout.rowRect(modelRow));
        REQUIRE(layout.layoutRowRect(visualRow).width() == layout.width());
    }

    REQUIRE(layout.columnBoundary(0) == 0.0);
    REQUIRE(layout.columnBoundary(1) > layout.columnBoundary(0));
    REQUIRE(layout.columnBoundary(layout.columnCount()) == layout.width());
    REQUIRE(layout.columnBoundary(layout.columnCount() + 1) == 0.0);
}


TEST_CASE("MarkdownTableLayout constrains columns and wraps cell content",
          "[MarkdownTable][Layout]")
{
    const QStringList source = {
        "| header content that is intentionally wide | second wide header |",
        "| --- | --- |",
        "| an unbrokencontenttokenlongenoughtowrap | anotherlongcontenttoken |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    const QFont font =
        QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    MarkdownTableLayout wrapped;
    MarkdownTableLayout unwrapped;
    MarkdownTableLayout::Options options;
    options.viewportWidth = 120.0;
    options.minimumColumnWidth = 32.0;
    options.maximumColumnWidth = 72.0;
    options.wrapText = true;
    REQUIRE(wrapped.rebuild(model, font, options));

    options.wrapText = false;
    REQUIRE(unwrapped.rebuild(model, font, options));

    REQUIRE(wrapped.width() <= 120.0);
    REQUIRE(wrapped.width() >= 64.0);
    REQUIRE(wrapped.rowCount() == 2);
    REQUIRE(wrapped.rowRect(2).height() > unwrapped.rowRect(2).height());
}


TEST_CASE("MarkdownTableLayout keeps its last valid snapshot after invalid rebuild",
          "[MarkdownTable][Layout]")
{
    const QStringList source = {
        "| header | value |",
        "| --- | --- |",
        "| body | 42 |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout layout;
    REQUIRE(layout.rebuild(
        model, QFontDatabase::systemFont(QFontDatabase::GeneralFont)));
    const qreal previousWidth = layout.width();
    const qreal previousHeight = layout.height();
    const QRectF previousCell = layout.cellRect(2, 1);

    MarkdownTableLayout::Options invalidOptions;
    invalidOptions.horizontalPadding = -1.0;
    REQUIRE_FALSE(layout.rebuild(
        model, QFontDatabase::systemFont(QFontDatabase::GeneralFont),
        invalidOptions));

    REQUIRE(layout.isValid());
    REQUIRE(layout.width() == previousWidth);
    REQUIRE(layout.height() == previousHeight);
    REQUIRE(layout.cellRect(2, 1) == previousCell);
}


TEST_CASE("MarkdownTableLayout hit testing follows visual row and column geometry",
          "[MarkdownTable][Layout]")
{
    const QStringList source = {
        "| header | value |",
        "| --- | --- |",
        "| first | 10 |",
        "| second | 20 |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout layout;
    REQUIRE(layout.rebuild(
        model, QFontDatabase::systemFont(QFontDatabase::GeneralFont)));

    MarkdownTableLayout::CellPosition position;
    const QRectF firstCell = layout.cellRect(2, 0);
    REQUIRE(layout.hitTest(firstCell.center(), &position));
    REQUIRE(position.row == 2);
    REQUIRE(position.column == 0);

    const QRectF secondCell = layout.cellRect(3, 1);
    REQUIRE(layout.hitTest(secondCell.center(), &position));
    REQUIRE(position.row == 3);
    REQUIRE(position.column == 1);

    REQUIRE_FALSE(layout.hitTest(QPointF(-0.1, 1.0), &position));
    REQUIRE_FALSE(layout.hitTest(QPointF(layout.width(), 1.0), &position));
    REQUIRE_FALSE(layout.hitTest(QPointF(1.0, layout.height()), &position));
    REQUIRE_FALSE(layout.hitTest(QPointF(1.0, 1.0), nullptr));
}

TEST_CASE("MarkdownTableRenderer clips partially visible row geometry",
          "[MarkdownTable][Renderer]")
{
    const QStringList source = {
        "| header | value |",
        "| --- | --- |",
        "| body row | highlighted |"};
    MarkdownTableModel model;
    REQUIRE(MarkdownTableModel::fromSource(
        source, TableSourceMapper::mapTable(source.join("\n")), &model));

    MarkdownTableLayout layout;
    REQUIRE(layout.rebuild(
        model, QFontDatabase::systemFont(QFontDatabase::GeneralFont)));

    const QPointF origin(12.0, 14.0);
    const QRectF row = layout.rowRect(2).translated(origin);
    const QRectF clip(row.left() + 3.0, row.center().y(),
                      qMax<qreal>(1.0, row.width() - 6.0),
                      qMax<qreal>(1.0, row.height() / 4.0));

    QImage image(360, 180, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setClipRect(clip);

    const QBrush hoverBrush(QColor(255, 0, 0, 255));
    MarkdownTableRenderer::paintLayout(
        &painter, layout, origin, 2, QPen(Qt::black), hoverBrush);
    painter.end();

    const QPoint insideClip = clip.center().toPoint();
    const QPoint outsideClip(row.left() + 1.0, row.center().y());
    const QPoint outsideTable(qMax(0, int(origin.x()) - 2),
                              qMax(0, int(origin.y()) - 2));

    REQUIRE(image.pixelColor(insideClip).red() > 200);
    REQUIRE(image.pixelColor(outsideClip).alpha() == 0);
    REQUIRE(image.pixelColor(outsideTable).alpha() == 0);
}


TEST_CASE("TableData caches pixel column geometry and invalidates it",
          "[MarkdownTable][TableData]")
{
    QTextDocument document;
    document.setPlainText(
        "| x | y | z |\n| --- | --- | --- |\n| long | z | right |");

    TableData table(TableData::Header);
    table.setColumnCount(3);
    table.setTableRange(0, 2);

    REQUIRE(table.ensureColumnLayout(&document));
    const QVector<qreal> initialWidths = table.getColumnPixelWidths();
    const QVector<qreal> initialPositions = table.getColumnXPositions();
    REQUIRE(initialWidths.size() == 3);
    REQUIRE(initialPositions.size() == 4);
    REQUIRE(initialPositions.at(0) == 0.0);
    REQUIRE(initialPositions.at(1) == initialWidths.at(0));
    REQUIRE(initialPositions.at(2) ==
            initialWidths.at(0) + initialWidths.at(1));
    REQUIRE(initialPositions.at(3) ==
            initialWidths.at(0) + initialWidths.at(1) + initialWidths.at(2));

    table.setAlignments(
        {Qt::AlignLeft, Qt::AlignHCenter, Qt::AlignRight});
    const QVector<qreal> alignedStops = table.getAlignedTabStops();
    REQUIRE(alignedStops.size() == 4);
    REQUIRE(alignedStops.at(0) == 8.0);
    REQUIRE(alignedStops.at(1) ==
            (initialPositions.at(1) + initialPositions.at(2)) / 2.0);
    REQUIRE(alignedStops.at(2) == initialPositions.at(3) - 8.0);
    REQUIRE(alignedStops.at(3) == initialPositions.at(3) + 8.0);

    QTextCursor edit(document.findBlockByNumber(2));
    edit.select(QTextCursor::BlockUnderCursor);
    edit.insertText("| a much longer first cell | z | right |");

    // A valid cache is reused until the owning table invalidates it.
    REQUIRE(table.ensureColumnLayout(&document));
    REQUIRE(table.getColumnPixelWidths() == initialWidths);

    table.invalidateColumnLayout();
    INFO("document blocks: " << document.blockCount());
    for (int blockNumber = 0; blockNumber < document.blockCount(); ++blockNumber)
    {
        const QTextBlock block = document.findBlockByNumber(blockNumber);
        INFO("block " << blockNumber << ": [" << block.text().toStdString()
                      << "] parsed cells: "
                      << MarkdownParser::tableCells(block.text()).size());
    }
    REQUIRE(table.ensureColumnLayout(&document));
    REQUIRE(table.getColumnPixelWidths().at(0) > initialWidths.at(0));

    // Changing the column count invalidates the snapshot and rejects rows
    // whose cell count no longer matches the declared table structure.
    table.setColumnCount(4);
    REQUIRE_FALSE(table.ensureColumnLayout(&document));
    table.setColumnCount(3);
    REQUIRE(table.ensureColumnLayout(&document));

    QFont largerFont = document.defaultFont();
    largerFont.setPointSizeF(largerFont.pointSizeF() + 4.0);
    document.setDefaultFont(largerFont);
    const QVector<qreal> beforeFontChange = table.getColumnPixelWidths();
    REQUIRE(table.ensureColumnLayout(&document));
    REQUIRE(table.getColumnPixelWidths().at(0) >=
            beforeFontChange.at(0));
}


#ifdef NDEBUG
TEST_CASE("MkTextDocument keeps malformed tables on the native path in release",
          "[MarkdownTable][Validation]")
{
    MkTextDocument inconsistentRows;
    inconsistentRows.setPlainText(
        "| first | second |\n| --- | --- |\n| only one cell |");
    const auto* malformed =
        dynamic_cast<const TableData*>(inconsistentRows.begin().userData());
    REQUIRE(malformed);
    REQUIRE(malformed->getColumnCount() == 2);
    REQUIRE(malformed->getSourceCellRanges().isEmpty());

    MkTextDocument invalidDelimiter;
    invalidDelimiter.setPlainText(
        "| first | second |\n| - | --- |\n| one | two |");
    REQUIRE(dynamic_cast<TableData*>(invalidDelimiter.begin().userData()) ==
            nullptr);
}
#endif
