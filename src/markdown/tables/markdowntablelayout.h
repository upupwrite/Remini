#ifndef MARKDOWNTABLELAYOUT_H
#define MARKDOWNTABLELAYOUT_H

#include <QFont>
#include <QPointF>
#include <QRectF>
#include <QVector>

#include "markdowntablemodel.h"

// Computes table geometry without depending on a widget or QTextDocument.
// Model row indices are retained; the structural delimiter row has no geometry.
class MarkdownTableLayout final
{
public:
    struct CellPosition
    {
        int row = -1;
        int column = -1;
    };

    struct Options
    {
        qreal horizontalPadding = 8.0;
        qreal verticalPadding = 4.0;
        // Zero disables the corresponding constraint.
        qreal viewportWidth = 0.0;
        qreal minimumColumnWidth = 32.0;
        qreal maximumColumnWidth = 480.0;
        bool wrapText = true;
    };

    bool rebuild(const MarkdownTableModel& model, const QFont& font,
                 const Options& options);
    bool rebuild(const MarkdownTableModel& model, const QFont& font,
                 qreal horizontalPadding = 8.0,
                 qreal verticalPadding = 4.0);

    bool isValid() const;
    qreal width() const;
    qreal height() const;
    int rowCount() const;
    int columnCount() const;
    int modelRowAt(int layoutRow) const;
    // Returns the visual row containing y, or -1 when y is outside the table.
    int layoutRowAt(qreal y) const;
    QRectF rowRect(int modelRow) const;
    // O(1) geometry access for callers iterating visual rows and columns.
    QRectF layoutRowRect(int layoutRow) const;
    qreal columnBoundary(int boundary) const;
    QRectF cellRect(int modelRow, int column) const;
    bool hitTest(const QPointF& point, CellPosition* position) const;

private:
    bool valid_ = false;
    int columnCount_ = 0;
    QVector<qreal> columnWidths_;
    // Prefix sums make cell lookup and hit testing logarithmic in table size.
    QVector<qreal> columnOffsets_;
    QVector<qreal> rowTops_;
    QVector<qreal> rowHeights_;
    QVector<int> rowIndices_;
    qreal width_ = 0.0;
    qreal height_ = 0.0;
};

#endif  // MARKDOWNTABLELAYOUT_H
