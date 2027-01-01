#ifndef TABLESOURCEMAPPER_H
#define TABLESOURCEMAPPER_H

#include <QPair>
#include <QString>
#include <QVector>

// Exact cell ranges in the original QString coordinate system.
// End positions are exclusive; empty cells have start == end.
struct TableSourceRow
{
	QVector<QPair<int, int>> cells;
	bool valid = false;
};

struct TableSourceTable
{
	QVector<TableSourceRow> rows;
	QVector<int> alignments;
	int columnCount = 0;
	bool valid = false;
};

// Maps raw GFM table source without rewriting it. Pipes inside escaped text
// or matching inline-code spans are not cell separators.
class TableSourceMapper final
{
public:
	static TableSourceRow mapRow(const QString& source);
	static TableSourceTable mapTable(const QString& source);
};

#endif  // TABLESOURCEMAPPER_H
