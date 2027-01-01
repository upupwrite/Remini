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

// Maps one raw GFM table row without rewriting its source. Pipes inside
// escaped text or matching inline-code spans are not cell separators.
class TableSourceMapper final
{
public:
	static TableSourceRow mapRow(const QString& source);
};

#endif  // TABLESOURCEMAPPER_H
