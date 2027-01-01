#include "markdowntableserializer.h"

#include <utility>

namespace
{
bool escapeCellPipes(const QString& source, QString* escaped)
{
	if (!escaped || source.contains(QLatin1Char('\n')) ||
	    source.contains(QLatin1Char('\r')))
		return false;

	QString result;
	result.reserve(source.size());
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
			const int slashCount = next - index;
			result += QString(slashCount, QLatin1Char('\\'));
			if (next < source.size() && source.at(next) == QLatin1Char('|'))
			{
				if ((slashCount & 1) == 0 && codeDelimiterLength == 0)
					result.append(QLatin1Char('\\'));
				result.append(QLatin1Char('|'));
				index = next + 1;
			}
			else
			{
				index = next;
			}
			continue;
		}

		if (character == QLatin1Char('`'))
		{
			int runLength = 1;
			while (index + runLength < source.size() &&
			       source.at(index + runLength) == QLatin1Char('`'))
				++runLength;
			if (codeDelimiterLength == 0)
				codeDelimiterLength = runLength;
			else if (codeDelimiterLength == runLength)
				codeDelimiterLength = 0;
			result += QString(runLength, QLatin1Char('`'));
			index += runLength;
			continue;
		}

		if (character == QLatin1Char('|') && codeDelimiterLength == 0)
			result.append(QLatin1Char('\\'));
		result.append(character);
		++index;
	}

	if (codeDelimiterLength != 0)
		return false;
	*escaped = std::move(result);
	return true;
}

QString alignmentMarker(int alignment)
{
	switch (alignment)
	{
	case 1:
		return QStringLiteral(":---");
	case 2:
		return QStringLiteral(":---:");
	case 3:
		return QStringLiteral("---:");
	default:
		return QStringLiteral("---");
	}
}

QString makeRow(const QVector<QString>& cells)
{
	QString line = QStringLiteral("|");
	for (const QString& cell : cells)
		line += QStringLiteral(" ") + cell + QStringLiteral(" |");
	return line;
}
}  // namespace

bool MarkdownTableSerializer::serialize(
    const MarkdownTableModel& model,
    const QVector<QVector<QString>>& contentRows, QString* markdown)
{
	if (!markdown || !model.isValid() || model.rowCount() < 2 ||
	    model.columnCount() <= 0 ||
	    contentRows.size() != model.rowCount() - 1)
		return false;

	QVector<QString> delimiter;
	delimiter.reserve(model.columnCount());
	for (int column = 0; column < model.columnCount(); ++column)
		delimiter.append(alignmentMarker(model.alignmentAt(column)));

	QStringList outputRows;
	outputRows.reserve(model.rowCount());

	for (int row = 0; row < contentRows.size(); ++row)
	{
		const QVector<QString>& cells = contentRows.at(row);
		if (cells.size() != model.columnCount())
			return false;

		QVector<QString> escapedCells;
		escapedCells.reserve(cells.size());
		for (const QString& cell : cells)
		{
			QString escaped;
			if (!escapeCellPipes(cell, &escaped))
				return false;
			escapedCells.append(std::move(escaped));
		}
		outputRows.append(makeRow(escapedCells));
		if (row == 0)
			outputRows.append(makeRow(delimiter));
	}

	*markdown = outputRows.join(QLatin1Char('\n'));
	return true;
}
