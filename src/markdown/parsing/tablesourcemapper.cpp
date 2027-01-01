#include "tablesourcemapper.h"

#include <QStringList>

namespace
{
int delimiterRunLength(const QString& source, int position, QChar delimiter)
{
	int length = 0;
	while (position + length < source.size() &&
	       source.at(position + length) == delimiter)
		++length;
	return length;
}

QPair<int, int> trimRange(const QString& source, int start, int end)
{
	while (start < end && source.at(start).isSpace())
		++start;
	while (end > start && source.at(end - 1).isSpace())
		--end;
	return qMakePair(start, end);
}
}  // namespace

TableSourceRow TableSourceMapper::mapRow(const QString& source)
{
	TableSourceRow result;
	if (source.isEmpty())
		return result;

	QVector<int> separators;
	int codeDelimiterLength = 0;

	for (int index = 0; index < source.size();)
	{
		const QChar character = source.at(index);
		if (character == QLatin1Char('\\'))
		{
			int next = index;
			while (next < source.size() &&
			       source.at(next) == QLatin1Char('\\'))
				++next;
			if (next < source.size() && source.at(next) == QLatin1Char('|') &&
			    ((next - index) & 1) != 0)
			{
				index = next + 1;
				continue;
			}
			index = next;
			continue;
		}

		if (character == QLatin1Char('`'))
		{
			const int runLength =
			    delimiterRunLength(source, index, QLatin1Char('`'));
			if (codeDelimiterLength == 0)
				codeDelimiterLength = runLength;
			else if (codeDelimiterLength == runLength)
				codeDelimiterLength = 0;
			index += runLength;
			continue;
		}

		if (character == QLatin1Char('|') && codeDelimiterLength == 0)
			separators.append(index);
		++index;
	}

	// An unmatched code delimiter makes the row ambiguous. The caller must
	// retain the native table path rather than guessing cell boundaries.
	if (codeDelimiterLength != 0 || separators.isEmpty())
		return result;

	int firstContent = 0;
	while (firstContent < source.size() && source.at(firstContent).isSpace())
		++firstContent;
	int lastContent = source.size() - 1;
	while (lastContent >= firstContent && source.at(lastContent).isSpace())
		--lastContent;

	int rowStart = 0;
	int rowEnd = source.size();
	if (separators.first() == firstContent)
		rowStart = separators.first() + 1;
	if (separators.last() == lastContent)
		rowEnd = separators.last();

	int cellStart = rowStart;
	for (int separator : separators)
	{
		if (separator < rowStart || separator >= rowEnd)
			continue;
		result.cells.append(trimRange(source, cellStart, separator));
		cellStart = separator + 1;
	}
	result.cells.append(trimRange(source, cellStart, rowEnd));
	result.valid = !result.cells.isEmpty();
	return result;
}

TableSourceTable TableSourceMapper::mapTable(const QString& source)
{
	TableSourceTable result;
	if (source.isEmpty())
		return result;

	QStringList lines = source.split(QLatin1Char('\\n'));
	if (source.endsWith(QLatin1Char('\\n')) && !lines.isEmpty())
		lines.removeLast();
	if (lines.size() < 2)
		return result;

	for (QString& line : lines)
	{
		if (line.endsWith(QLatin1Char('\\r')))
			line.chop(1);
		if (line.trimmed().isEmpty())
			return TableSourceTable{};
		TableSourceRow row = mapRow(line);
		if (!row.valid)
			return TableSourceTable{};
		if (result.columnCount == 0)
			result.columnCount = row.cells.size();
		else if (row.cells.size() != result.columnCount)
			return TableSourceTable{};
		result.rows.append(row);
	}

	// The second row is the GFM delimiter row. Keep its alignment in a small
	// backend-neutral representation so MD4C can validate it independently.
	const QString& delimiterLine = lines.at(1);
	const TableSourceRow& delimiterRow = result.rows.at(1);
	for (const auto& range : delimiterRow.cells)
	{
		QString marker = delimiterLine.mid(range.first, range.second - range.first);
		const bool left = marker.startsWith(QLatin1Char(':'));
		const bool right = marker.endsWith(QLatin1Char(':'));
		if (left)
			marker.remove(0, 1);
		if (right && !marker.isEmpty())
			marker.chop(1);
		if (marker.isEmpty())
			return TableSourceTable{};
		for (QChar character : marker)
		{
			if (character != QLatin1Char('-'))
				return TableSourceTable{};
		}
		const int alignment = left && right ? 2 : (left ? 1 : (right ? 3 : 0));
		result.alignments.append(alignment);
	}

	result.valid = result.alignments.size() == result.columnCount;
	return result;
}
