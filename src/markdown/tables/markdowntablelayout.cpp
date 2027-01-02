#include "markdowntablelayout.h"

#include <QFontMetricsF>

#include <algorithm>
#include <cmath>
#include <utility>

bool MarkdownTableLayout::rebuild(const MarkdownTableModel& model,
                                  const QFont& font,
                                  qreal horizontalPadding,
                                  qreal verticalPadding)
{
    const auto isFiniteNonNegative = [](qreal value) {
        return std::isfinite(static_cast<double>(value)) && value >= 0.0;
    };

    if (!model.isValid() || model.columnCount() <= 0 ||
        !isFiniteNonNegative(horizontalPadding) ||
        !isFiniteNonNegative(verticalPadding))
        return false;

    const QFontMetricsF metrics(font);
    const qreal rowHeight = metrics.height() + verticalPadding * 2.0;
    if (!std::isfinite(static_cast<double>(rowHeight)) || rowHeight <= 0.0)
        return false;

    QVector<qreal> widths(model.columnCount(), 0.0);
    QVector<qreal> columnOffsets(model.columnCount() + 1, 0.0);
    QVector<qreal> tops;
    QVector<qreal> heights;
    QVector<int> rows;
    tops.reserve(model.rowCount());
    heights.reserve(model.rowCount());
    rows.reserve(model.rowCount());

    for (int rowIndex = 0; rowIndex < model.rowCount(); ++rowIndex)
    {
        const auto* row = model.rowAt(rowIndex);
        if (!row || row->cells.size() != model.columnCount())
            return false;
        if (row->kind == MarkdownTableModel::RowKind::Delimiter)
            continue;

        for (int column = 0; column < model.columnCount(); ++column)
        {
            const qreal textWidth =
                metrics.horizontalAdvance(row->cells.at(column).text);
            if (!std::isfinite(static_cast<double>(textWidth)) ||
                textWidth < 0.0)
                return false;
            widths[column] = qMax(widths.at(column), textWidth);
        }
        rows.append(rowIndex);
        heights.append(rowHeight);
    }

    if (rows.isEmpty())
        return false;

    for (int column = 0; column < widths.size(); ++column)
    {
        const qreal columnWidth =
            qMax<qreal>(32.0, widths.at(column) + horizontalPadding * 2.0);
        const qreal nextOffset = columnOffsets.at(column) + columnWidth;
        if (!std::isfinite(static_cast<double>(columnWidth)) ||
            !std::isfinite(static_cast<double>(nextOffset)))
            return false;
        widths[column] = columnWidth;
        columnOffsets[column + 1] = nextOffset;
    }

    tops.reserve(rows.size() + 1);
    tops.append(0.0);
    for (int index = 0; index < rows.size(); ++index)
    {
        const qreal nextTop = tops.constLast() + heights.at(index);
        if (!std::isfinite(static_cast<double>(nextTop)))
            return false;
        tops.append(nextTop);
    }

    // Commit the new snapshot only after every dimension has been validated.
    columnCount_ = model.columnCount();
    columnWidths_ = std::move(widths);
    columnOffsets_ = std::move(columnOffsets);
    rowTops_ = std::move(tops);
    rowHeights_ = std::move(heights);
    rowIndices_ = std::move(rows);
    width_ = columnOffsets_.constLast();
    height_ = rowTops_.constLast();
    valid_ = true;
    return true;
}

bool MarkdownTableLayout::isValid() const { return valid_; }

qreal MarkdownTableLayout::width() const { return valid_ ? width_ : 0.0; }

qreal MarkdownTableLayout::height() const { return valid_ ? height_ : 0.0; }

QRectF MarkdownTableLayout::cellRect(int modelRow, int column) const
{
    if (!valid_ || column < 0 || column >= columnCount_)
        return QRectF();

    const auto row = std::lower_bound(rowIndices_.cbegin(), rowIndices_.cend(),
                                     modelRow);
    if (row == rowIndices_.cend() || *row != modelRow)
        return QRectF();

    const int layoutRow = static_cast<int>(row - rowIndices_.cbegin());
    return QRectF(columnOffsets_.at(column), rowTops_.at(layoutRow),
                  columnWidths_.at(column), rowHeights_.at(layoutRow));
}

bool MarkdownTableLayout::hitTest(const QPointF& point,
                                  CellPosition* position) const
{
    if (!valid_ || !position || point.x() < 0.0 || point.y() < 0.0 ||
        point.x() >= width_ || point.y() >= height_)
        return false;

    const auto rowEnd = std::upper_bound(rowTops_.cbegin(), rowTops_.cend(),
                                         point.y());
    if (rowEnd == rowTops_.cbegin() || rowEnd == rowTops_.cend())
        return false;
    const int layoutRow =
        static_cast<int>(rowEnd - rowTops_.cbegin()) - 1;

    const auto columnEnd =
        std::upper_bound(columnOffsets_.cbegin(), columnOffsets_.cend(),
                         point.x());
    if (columnEnd == columnOffsets_.cbegin() ||
        columnEnd == columnOffsets_.cend())
        return false;
    const int column =
        static_cast<int>(columnEnd - columnOffsets_.cbegin()) - 1;

    position->row = rowIndices_.at(layoutRow);
    position->column = column;
    return true;
}
