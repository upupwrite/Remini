#ifndef MARKDOWNTABLERENDERER_H
#define MARKDOWNTABLERENDERER_H

#include <QBrush>
#include <QPen>
#include <QTextBlock>
#include <QTextDocument>
#include <functional>

#include "markdowntablelayout.h"

class QPainter;
class TableData;

// Stateless table-grid painter. The editor supplies viewport state and the
// predicate that determines whether a source row is currently rendered.
class MarkdownTableRenderer final
{
public:
	using RowVisibility = std::function<bool(const QTextBlock&)>;

	// Paints from an immutable layout snapshot. The origin is in painter
	// coordinates; all row and cell geometry comes from the layout.
	static void paintLayout(QPainter* painter,
	                        const MarkdownTableLayout& layout,
	                        const QPointF& origin, int hoveredRow,
	                        const QPen& gridPen, const QBrush& hoverBrush);

	static void paintGrid(QPainter* painter, QTextDocument* document,
	                      const TableData* table, int scrollPosition,
	                      int hoveredRow, qreal tableWidth,
	                      const QPen& gridPen, const QBrush& hoverBrush,
	                      const RowVisibility& isRowRendered);
};

#endif  // MARKDOWNTABLERENDERER_H
