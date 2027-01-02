#include "markdowntablerenderer.h"

#include <QAbstractTextDocumentLayout>
#include <QPainter>

#include <limits>

#include "tabledata.h"

void MarkdownTableRenderer::paintGrid(
    QPainter* painter, QTextDocument* document, const TableData* table,
    int scrollPosition, int hoveredRow, qreal tableWidth, const QPen& gridPen,
    const QBrush& hoverBrush, const RowVisibility& isRowRendered)
{
	if (!painter || !document || !table || !isRowRendered)
		return;

	const QVector<qreal>& stops = table->getTabStops();
	if (stops.isEmpty())
		return;

	const QTextBlock first =
	    document->findBlockByNumber(table->getTableStartBlock());
	const QTextBlock last =
	    document->findBlockByNumber(table->getTableEndBlock());
	if (!first.isValid() || !last.isValid())
		return;

	QAbstractTextDocumentLayout* layout = document->documentLayout();
	const qreal left = first.layout()->position().x();
	const qreal right = left + tableWidth;

	painter->save();
	painter->setPen(gridPen);

	for (QTextBlock row = first;
	     row.isValid() && row.blockNumber() <= last.blockNumber();
	     row = row.next())
	{
		if (!isRowRendered(row))
			continue;

		const QRectF bounding = layout->blockBoundingRect(row);
		const qreal top = bounding.top() - scrollPosition;
		const qreal bottom = bounding.bottom() - scrollPosition;

		// QTextEdit supplies a viewport painter. Avoid processing table rows
		// outside its clip, while retaining document-layout geometry for rows
		// that are actually visible. The block order is monotonic in y, so once
		// the first row starts below the clip there is nothing more to paint.
		const QRectF clip = painter->clipBoundingRect();
		if (bottom < clip.top())
			continue;
		if (top > clip.bottom())
			break;

		if (row.blockNumber() == hoveredRow)
			painter->fillRect(QRectF(left, top, right - left, bottom - top),
			                  hoverBrush);

		const bool previousRendered =
		    row.blockNumber() > first.blockNumber() &&
		    isRowRendered(row.previous());
		const QTextBlock next = row.next();
		const bool nextRendered =
		    next.isValid() && next.blockNumber() <= last.blockNumber() &&
		    isRowRendered(next);

		if (!previousRendered)
			painter->drawLine(QPointF(left, top), QPointF(right, top));
		if (!nextRendered)
			painter->drawLine(QPointF(left, bottom), QPointF(right, bottom));

		for (const qreal stop : stops)
		{
			const qreal x = left + stop;
			painter->drawLine(QPointF(x, top), QPointF(x, bottom));
		}
	}

	painter->restore();
}

void MarkdownTableRenderer::paintLayout(
    QPainter* painter, const MarkdownTableLayout& layout,
    const QPointF& origin, int hoveredRow, const QPen& gridPen,
    const QBrush& hoverBrush)
{
    if (!painter || !layout.isValid() || layout.rowCount() <= 0 ||
        layout.columnCount() <= 0)
        return;

    // Restrict work to rows intersecting the painter's current clip.
    const QRectF clip = painter->clipBoundingRect();
    const qreal localTop = qMax<qreal>(0.0, clip.top() - origin.y());
    const qreal localBottom =
        qMin(layout.height(), clip.bottom() - origin.y());
    if (localBottom <= localTop)
        return;

    const int firstLayoutRow = layout.layoutRowAt(localTop);
    const int lastLayoutRow =
        layout.layoutRowAt(qMax(localTop, std::nextafter(localBottom,
                           -std::numeric_limits<qreal>::infinity())));
    if (firstLayoutRow < 0 || lastLayoutRow < firstLayoutRow)
        return;

    painter->save();
    painter->setPen(gridPen);

    const int firstModelRow = layout.modelRowAt(firstLayoutRow);
    const int lastModelRow = layout.modelRowAt(lastLayoutRow);
    const QRectF firstRow = layout.rowRect(firstModelRow);
    const QRectF lastRow = layout.rowRect(lastModelRow);
    const qreal top = origin.y() + firstRow.top();
    const qreal bottom = origin.y() + lastRow.bottom();

    for (int layoutRow = firstLayoutRow; layoutRow <= lastLayoutRow;
         ++layoutRow)
    {
        const int modelRow = layout.modelRowAt(layoutRow);
        const QRectF row = layout.rowRect(modelRow);
        const QRectF translated = row.translated(origin);
        if (modelRow == hoveredRow)
            painter->fillRect(translated, hoverBrush);

        // Draw each horizontal boundary once rather than once per adjacent row.
        painter->drawLine(translated.topLeft(), translated.topRight());
    }
    painter->drawLine(QPointF(origin.x(), bottom),
                      QPointF(origin.x() + layout.width(), bottom));

    for (int column = 0; column <= layout.columnCount(); ++column)
    {
        const qreal x = origin.x() +
            (column == layout.columnCount()
                 ? layout.width()
                 : layout.cellRect(firstModelRow, column).left());
        painter->drawLine(QPointF(x, top), QPointF(x, bottom));
    }

    painter->restore();
}
