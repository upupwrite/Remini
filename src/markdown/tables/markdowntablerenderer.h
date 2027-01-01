#ifndef MARKDOWNTABLERENDERER_H
#define MARKDOWNTABLERENDERER_H

#include <QBrush>
#include <QPen>
#include <QTextBlock>
#include <QTextDocument>
#include <functional>

class QPainter;
class TableData;

// Stateless table-grid painter. The editor supplies viewport state and the
// predicate that determines whether a source row is currently rendered.
class MarkdownTableRenderer final
{
public:
	using RowVisibility = std::function<bool(const QTextBlock&)>;

	static void paintGrid(QPainter* painter, QTextDocument* document,
	                      const TableData* table, int scrollPosition,
	                      int hoveredRow, qreal tableWidth,
	                      const QPen& gridPen, const QBrush& hoverBrush,
	                      const RowVisibility& isRowRendered);
};

#endif  // MARKDOWNTABLERENDERER_H
