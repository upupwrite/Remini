#include "markdowntablerenderer.h"

#include <QAbstractTextDocumentLayout>
#include <QPainter>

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
