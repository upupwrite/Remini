#include "markdowntablelayout.h"

#include <QFontMetricsF>
#include <QTextLayout>
#include <QTextOption>

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
bool isFiniteNonNegative(qreal value)
{
    return std::isfinite(static_cast<double>(value)) && value >= 0.0;
}
}

bool MarkdownTableLayout::rebuild(const MarkdownTableModel& model,
                                  const QFont& font,
                                  const Options& options)
{
    if (!model.isValid() || model.columnCount() <= 0 ||
        !isFiniteNonNegative(options.horizontalPadding) ||
        !isFiniteNonNegative(options.verticalPadding) ||
        !isFiniteNonNegative(options.viewportWidth) ||
        !isFiniteNonNegative(options.minimumColumnWidth) ||
        !isFiniteNonNegative(options.maximumColumnWidth) ||
        options.minimumColumnWidth <= 0.0 ||
        (options.maximumColumnWidth > 0.0 &&
         options.maximumColumnWidth < options.minimumColumnWidth))
        return false;

    const QFontMetricsF metrics(font);
    const qreal baseRowHeight = metrics.height() + options.verticalPadding * 2.0;
    if (!std::isfinite(static_cast<double>(baseRowHeight)) ||
        baseRowHeight <= 0.0)
        return false;

    QVector<qreal> widths(model.columnCount(), options.minimumColumnWidth);
    QVector<qreal> columnOffsets(model.columnCount() + 1, 0.0);
    QVector<qreal> heights;
    QVector<int> rows;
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
            if (!isFiniteNonNegative(textWidth))
                return false;
            qreal preferred = textWidth + options.horizontalPadding * 2.0;
            if (options.maximumColumnWidth > 0.0)
                preferred = qMin(preferred, options.maximumColumnWidth);
            if (!isFiniteNonNegative(preferred))
                return false;
            widths[column] = qMax(widths.at(column), preferred);
        }
        rows.append(rowIndex);
    }

    if (rows.isEmpty())
        return false;

    // Shrink only the space above each column's minimum width. Scaling the
    // complete width and clamping afterwards can exceed the viewport when one
    // wide column forces several narrow columns below their minimum.
    qreal preferredTotal = 0.0;
    qreal minimumTotal = 0.0;
    for (qreal width : widths)
    {
        preferredTotal += width;
        minimumTotal += options.minimumColumnWidth;
    }
    if (!isFiniteNonNegative(preferredTotal) ||
        !isFiniteNonNegative(minimumTotal))
        return false;

    if (options.viewportWidth > 0.0 && preferredTotal > options.viewportWidth)
    {
        if (minimumTotal >= options.viewportWidth)
        {
            widths.fill(options.minimumColumnWidth);
        }
        else
        {
            const qreal availableExtra = options.viewportWidth - minimumTotal;
            const qreal preferredExtra = preferredTotal - minimumTotal;
            if (!isFiniteNonNegative(availableExtra) ||
                !isFiniteNonNegative(preferredExtra) || preferredExtra <= 0.0)
                return false;

            const qreal scale = availableExtra / preferredExtra;
            for (qreal& width : widths)
            {
                const qreal extra = qMax<qreal>(
                    0.0, width - options.minimumColumnWidth);
                width = options.minimumColumnWidth + extra * scale;
            }
        }
    }

    for (int column = 0; column < widths.size(); ++column)
    {
        const qreal nextOffset = columnOffsets.at(column) + widths.at(column);
        if (!isFiniteNonNegative(nextOffset))
            return false;
        columnOffsets[column + 1] = nextOffset;
    }

    for (int layoutRow = 0; layoutRow < rows.size(); ++layoutRow)
    {
        const auto* row = model.rowAt(rows.at(layoutRow));
        qreal rowHeight = baseRowHeight;
        if (options.wrapText)
        {
            for (int column = 0; column < model.columnCount(); ++column)
            {
                const qreal textWidth =
                    qMax<qreal>(1.0, widths.at(column) -
                                         options.horizontalPadding * 2.0);
                QTextLayout textLayout(row->cells.at(column).text, font);
                QTextOption textOption;
                textOption.setWrapMode(
                    QTextOption::WrapAtWordBoundaryOrAnywhere);
                textLayout.setTextOption(textOption);

                qreal textHeight = 0.0;
                textLayout.beginLayout();
                while (true)
                {
                    QTextLine line = textLayout.createLine();
                    if (!line.isValid())
                        break;
                    line.setLineWidth(textWidth);
                    textHeight += line.height();
                    if (!isFiniteNonNegative(textHeight))
                    {
                        textLayout.endLayout();
                        return false;
                    }
                }
                textLayout.endLayout();

                rowHeight = qMax(rowHeight, textHeight +
                                                 options.verticalPadding * 2.0);
            }
        }
        if (!isFiniteNonNegative(rowHeight) || rowHeight <= 0.0)
            return false;
        heights.append(rowHeight);
    }

    QVector<qreal> rowTops;
    rowTops.reserve(heights.size() + 1);
    rowTops.append(0.0);
    for (qreal rowHeight : heights)
    {
        const qreal nextTop = rowTops.constLast() + rowHeight;
        if (!isFiniteNonNegative(nextTop))
            return false;
        rowTops.append(nextTop);
    }

    // Commit the new snapshot only after every dimension has been validated.
    columnCount_ = model.columnCount();
    columnWidths_ = std::move(widths);
    columnOffsets_ = std::move(columnOffsets);
    rowTops_ = std::move(rowTops);
    rowHeights_ = std::move(heights);
    rowIndices_ = std::move(rows);
    width_ = columnOffsets_.constLast();
    height_ = rowTops_.constLast();
    valid_ = true;
    return true;
}

bool MarkdownTableLayout::rebuild(const MarkdownTableModel& model,
                                  const QFont& font,
                                  qreal horizontalPadding,
                                  qreal verticalPadding)
{
    Options options;
    options.horizontalPadding = horizontalPadding;
    options.verticalPadding = verticalPadding;
    return rebuild(model, font, options);
}

bool MarkdownTableLayout::isValid() const { return valid_; }

qreal MarkdownTableLayout::width() const { return valid_ ? width_ : 0.0; }

qreal MarkdownTableLayout::height() const { return valid_ ? height_ : 0.0; }

int MarkdownTableLayout::rowCount() const
{
    return valid_ ? rowIndices_.size() : 0;
}

int MarkdownTableLayout::columnCount() const
{
    return valid_ ? columnCount_ : 0;
}

int MarkdownTableLayout::modelRowAt(int layoutRow) const
{
    return valid_ && layoutRow >= 0 && layoutRow < rowIndices_.size()
               ? rowIndices_.at(layoutRow)
               : -1;
}

int MarkdownTableLayout::layoutRowAt(qreal y) const
{
    if (!valid_ || !std::isfinite(static_cast<double>(y)) ||
        y < 0.0 || y >= height_)
        return -1;

    const auto rowEnd = std::upper_bound(rowTops_.cbegin(), rowTops_.cend(), y);
    if (rowEnd == rowTops_.cbegin() || rowEnd == rowTops_.cend())
        return -1;
    return static_cast<int>(rowEnd - rowTops_.cbegin()) - 1;
}

QRectF MarkdownTableLayout::rowRect(int modelRow) const
{
    if (!valid_ || width_ <= 0.0)
        return QRectF();

    const auto row = std::lower_bound(rowIndices_.cbegin(), rowIndices_.cend(),
                                     modelRow);
    if (row == rowIndices_.cend() || *row != modelRow)
        return QRectF();

    const int layoutRow = static_cast<int>(row - rowIndices_.cbegin());
    return QRectF(0.0, rowTops_.at(layoutRow), width_,
                  rowHeights_.at(layoutRow));
}

QRectF MarkdownTableLayout::layoutRowRect(int layoutRow) const
{
    if (!valid_ || layoutRow < 0 || layoutRow >= rowIndices_.size())
        return QRectF();

    return QRectF(0.0, rowTops_.at(layoutRow), width_,
                  rowHeights_.at(layoutRow));
}

qreal MarkdownTableLayout::columnBoundary(int boundary) const
{
    if (!valid_ || boundary < 0 || boundary > columnCount_)
        return 0.0;
    return columnOffsets_.at(boundary);
}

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
