#include "tabledata.h"

#include <QFontMetricsF>
#include <QTextBlock>
#include <QTextDocument>

#include <cmath>
#include <utility>

#include "parsing/markdownparser.h"

TableData::TableData(RowKind kind)
    : FormatData(),
      rowKind(kind),
      columnCount(0),
      tableStartBlock(-1),
      tableEndBlock(-1)
{
}

TableData::RowKind TableData::getRowKind() const { return rowKind; }

void TableData::setRowKind(RowKind kind) { rowKind = kind; }

void TableData::setColumnCount(int count)
{
	if (columnCount == count)
		return;
	columnCount = count;
	invalidateColumnLayout();
}

int TableData::getColumnCount() const { return columnCount; }

void TableData::setAlignments(const QVector<Qt::Alignment>& alignments)
{
	this->alignments = alignments;
}

Qt::Alignment TableData::getAlignment(int column) const
{
	if (column < 0 || column >= alignments.size())
		return Qt::AlignLeft;
	return alignments.at(column);
}

void TableData::setTabStops(const QVector<qreal>& stops) { tabStops = stops; }

const QVector<qreal>& TableData::getTabStops() const { return tabStops; }

void TableData::setColumnWidths(const QVector<int>& widths)
{
	columnWidths = widths;
	invalidateColumnLayout();
}


const QVector<int>& TableData::getColumnWidths() const { return columnWidths; }

bool TableData::ensureColumnLayout(const QTextDocument* document) const
{
	if (!document || columnCount <= 0)
		return false;

	const QFont font = document->defaultFont();
	if (columnLayoutValid && cachedLayoutFont == font &&
	    columnPixelWidths.size() == columnCount &&
	    columnXPositions.size() == columnCount + 1)
		return true;

	QVector<qreal> widths(columnCount, 32.0);
	const QFontMetricsF metrics(font);
	for (int blockNumber = tableStartBlock;
	     blockNumber <= tableEndBlock; ++blockNumber)
	{
		const QTextBlock block = document->findBlockByNumber(blockNumber);
		if (!block.isValid())
			return false;
		if (blockNumber == tableStartBlock + 1)
			continue;

		const QString rowText = block.text();
		// MarkdownParser::tableCells understands escaped pipes and matched
		// inline-code spans. Prefer it for source text; rendered rows instead
		// contain tab separators and are handled by the compatibility path.
		QStringList cells = MarkdownParser::tableCells(rowText);
		if (cells.size() != columnCount)
		{
			// QTextDocument may expose a rendered row with tab separators, while
			// source rows use pipes. Try the rendered representation first.
			cells = rowText.split(QLatin1Char('\t'));
			if (!cells.isEmpty() && cells.first().trimmed().isEmpty())
				cells.removeFirst();
			if (!cells.isEmpty() && cells.last().trimmed().isEmpty())
				cells.removeLast();
			for (QString& cell : cells)
				cell = cell.trimmed();
		}

		// A block can be in a transient edited state while QTextDocument is
		// updating its contents. Re-parse a pipe-delimited row before rejecting
		// the layout; this keeps the cache resilient without accepting a
		// genuinely inconsistent column count.
		if (cells.size() != columnCount)
		{
			cells = rowText.split(QLatin1Char('|'));
			if (!cells.isEmpty() && cells.first().trimmed().isEmpty())
				cells.removeFirst();
			if (!cells.isEmpty() && cells.last().trimmed().isEmpty())
				cells.removeLast();
			for (QString& cell : cells)
				cell = cell.trimmed();
		}
		if (cells.size() != columnCount)
			return false;
		for (int column = 0; column < columnCount; ++column)
		{
			const qreal measured = metrics.horizontalAdvance(cells.at(column));
			if (!std::isfinite(static_cast<double>(measured)) || measured < 0.0)
				return false;
			widths[column] = qMax(widths.at(column), measured + 16.0);
		}
	}

	QVector<qreal> positions(columnCount + 1, 0.0);
	for (int column = 0; column < columnCount; ++column)
		positions[column + 1] = positions.at(column) + widths.at(column);

	columnPixelWidths = std::move(widths);
	columnXPositions = std::move(positions);
	cachedLayoutFont = font;
	columnLayoutValid = true;
	return true;
}

const QVector<qreal>& TableData::getColumnPixelWidths() const
{
	return columnPixelWidths;
}

const QVector<qreal>& TableData::getColumnXPositions() const
{
	return columnXPositions;
}

QVector<qreal> TableData::getAlignedTabStops() const
{
	if (columnPixelWidths.size() != columnCount ||
	    columnXPositions.size() != columnCount + 1)
		return {};

	QVector<qreal> stops;
	stops.reserve(columnCount + 1);
	constexpr qreal cellPadding = 8.0;
	for (int column = 0; column < columnCount; ++column)
	{
		const qreal left = columnXPositions.at(column);
		const qreal right = columnXPositions.at(column + 1);
		const Qt::Alignment alignment = getAlignment(column);
		if (alignment.testFlag(Qt::AlignRight))
			stops.append(right - cellPadding);
		else if (alignment.testFlag(Qt::AlignHCenter))
			stops.append((left + right) / 2.0);
		else
			stops.append(left + cellPadding);
	}

	// A trailing stop consumes the optional final pipe without affecting any
	// cell's alignment.
	stops.append(columnXPositions.constLast() + cellPadding);
	return stops;
}

void TableData::invalidateColumnLayout()
{
	columnLayoutValid = false;
	columnPixelWidths.clear();
	columnXPositions.clear();
}

void TableData::setSourceCellRanges(
    const QVector<QPair<int, int>>& ranges)
{
	sourceCellRanges = ranges;
}

const QVector<QPair<int, int>>& TableData::getSourceCellRanges() const
{
	return sourceCellRanges;
}

TableData* TableData::cloneLayout() const
{
	auto* copy = new TableData(rowKind);
	copy->setColumnCount(columnCount);
	copy->setAlignments(alignments);
	copy->setColumnWidths(columnWidths);
	copy->setSourceCellRanges(sourceCellRanges);
	copy->setTabStops(tabStops);
	copy->setTableRange(tableStartBlock, tableEndBlock);
	return copy;
}

void TableData::setTableRange(int startBlock, int endBlock)
{
	if (tableStartBlock == startBlock && tableEndBlock == endBlock)
		return;
	tableStartBlock = startBlock;
	tableEndBlock = endBlock;
	invalidateColumnLayout();
}

int TableData::getTableStartBlock() const { return tableStartBlock; }

int TableData::getTableEndBlock() const { return tableEndBlock; }
