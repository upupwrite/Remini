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
	if (!layout)
		return;

	// Prefer the document layout's block rect; QTextBlock::layout() may still
	// be null until the block has been fully laid out.
	const QRectF firstRect = layout->blockBoundingRect(first);
	const qreal left = firstRect.left();
	const qreal right = left + tableWidth;

	// Start near the first visible table row instead of walking every block
	// from the table header when a large table is scrolled far down.
	const QRectF clip = painter->clipBoundingRect();
	const qreal visibleDocumentY = clip.top() + scrollPosition;
	int low = first.blockNumber();
	int high = last.blockNumber();
	int firstVisibleNumber = last.blockNumber();
	while (low <= high)
	{
		const int middle = low + (high - low) / 2;
		const QTextBlock candidate = document->findBlockByNumber(middle);
		if (!candidate.isValid())
			break;
		if (layout->blockBoundingRect(candidate).bottom() >= visibleDocumentY)
		{
			firstVisibleNumber = middle;
			high = middle - 1;
		}
		else
		{
			low = middle + 1;
		}
	}
	QTextBlock firstVisible = document->findBlockByNumber(firstVisibleNumber);
	if (!firstVisible.isValid() ||
	    firstVisible.blockNumber() < first.blockNumber() ||
	    firstVisible.blockNumber() > last.blockNumber())
		firstVisible = first;

	// Include the preceding row so the first visible row's top boundary can
	// still be suppressed when both adjacent rows are rendered.
	QTextBlock start = firstVisible;
	if (start.blockNumber() > first.blockNumber())
		start = start.previous();

	painter->save();
	painter->setPen(gridPen);

	// Evaluate row visibility once and carry the result forward. The renderer
	// uses adjacent-row visibility to avoid duplicate shared borders; calling
	// the predicate independently for previous/current/next rows turns a
	// viewport paint into repeated model lookups.
	bool previousRendered =
	    start.blockNumber() > first.blockNumber() &&
	    isRowRendered(start.previous());
	bool currentRendered = isRowRendered(start);

	for (QTextBlock row = start;
	     row.isValid() && row.blockNumber() <= last.blockNumber();
	     row = row.next())
	{
		const QTextBlock next = row.next();
		const bool hasNext =
		    next.isValid() && next.blockNumber() <= last.blockNumber();
		const bool nextRendered = hasNext && isRowRendered(next);

		const QRectF bounding = layout->blockBoundingRect(row);
		const qreal top = bounding.top() - scrollPosition;
		const qreal bottom = bounding.bottom() - scrollPosition;

		// Block geometry is monotonic, so stop once rows are below the clip.
		if (top > clip.bottom())
			break;

		if (currentRendered && bottom >= clip.top())
		{
			if (row.blockNumber() == hoveredRow)
				painter->fillRect(QRectF(left, top, right - left, bottom - top),
				                  hoverBrush);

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

		previousRendered = currentRendered;
		currentRendered = nextRendered;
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
    const QRectF clip = painter->hasClipping()
                            ? painter->clipBoundingRect()
                            : QRectF(origin, QSizeF(layout.width(), layout.height()));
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
