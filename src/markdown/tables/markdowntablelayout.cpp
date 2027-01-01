#include "markdowntablelayout.h"

#include <QFontMetricsF>

#include <utility>

bool MarkdownTableLayout::rebuild(const MarkdownTableModel& model,
                                  const QFont& font,
                                  qreal horizontalPadding,
                                  qreal verticalPadding)
{
    if (!model.isValid() || model.columnCount() <= 0 ||
        horizontalPadding < 0.0 || verticalPadding < 0.0)
        return false;

    const QFontMetricsF metrics(font);
    QVector<qreal> widths(model.columnCount(), 0.0);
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
            widths[column] = qMax(widths.at(column), textWidth);
        }
        rows.append(rowIndex);
        tops.append(0.0);
        heights.append(metrics.height() + verticalPadding * 2.0);
    }

    if (rows.isEmpty())
        return false;

    qreal totalWidth = 0.0;
    for (qreal& columnWidth : widths)
    {
        columnWidth = qMax<qreal>(32.0, columnWidth + horizontalPadding * 2.0);
        totalWidth += columnWidth;
    }

    qreal currentTop = 0.0;
    for (int index = 0; index < tops.size(); ++index)
    {
        tops[index] = currentTop;
        currentTop += heights.at(index);
    }

    columnCount_ = model.columnCount();
    columnWidths_ = std::move(widths);
    rowTops_ = std::move(tops);
    rowHeights_ = std::move(heights);
    rowIndices_ = std::move(rows);
    width_ = totalWidth;
    height_ = currentTop;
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

    const int layoutRow = rowIndices_.indexOf(modelRow);
    if (layoutRow < 0)
        return QRectF();

    qreal left = 0.0;
    for (int index = 0; index < column; ++index)
        left += columnWidths_.at(index);

    return QRectF(left, rowTops_.at(layoutRow), columnWidths_.at(column),
                  rowHeights_.at(layoutRow));
}

bool MarkdownTableLayout::hitTest(const QPointF& point,
                                  CellPosition* position) const
{
    if (!valid_ || !position || point.x() < 0.0 || point.y() < 0.0 ||
        point.x() >= width_ || point.y() >= height_)
        return false;

    int layoutRow = -1;
    for (int index = 0; index < rowTops_.size(); ++index)
    {
        if (point.y() >= rowTops_.at(index) &&
            point.y() < rowTops_.at(index) + rowHeights_.at(index))
        {
            layoutRow = index;
            break;
        }
    }
    if (layoutRow < 0)
        return false;

    qreal left = 0.0;
    for (int column = 0; column < columnWidths_.size(); ++column)
    {
        const qreal right = left + columnWidths_.at(column);
        if (point.x() >= left && point.x() < right)
        {
            position->row = rowIndices_.at(layoutRow);
            position->column = column;
            return true;
        }
        left = right;
    }
    return false;
}
