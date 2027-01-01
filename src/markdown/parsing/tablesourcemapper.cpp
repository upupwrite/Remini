#include "tablesourcemapper.h"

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

bool isEscaped(const QString& source, int position)
{
	int backslashes = 0;
	for (int index = position - 1;
	     index >= 0 && source.at(index) == QLatin1Char('\\'); --index)
		++backslashes;
	return (backslashes & 1) != 0;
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

	int rowStart = 0;
	int rowEnd = source.size();
	if (!separators.isEmpty() && separators.first() == 0)
		rowStart = 1;
	if (!separators.isEmpty() && separators.last() == source.size() - 1)
		rowEnd = source.size() - 1;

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
