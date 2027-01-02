#ifndef MARKDOWNTABLEMODEL_H
#define MARKDOWNTABLEMODEL_H

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

#include "parsing/tablesourcemapper.h"

// A UI-independent snapshot of one Markdown table. Cell ranges are row-local
// UTF-16 QString offsets and refer to the unmodified source line.
class MarkdownTableModel final
{
public:
	enum class RowKind
	{
		Header,
		Delimiter,
		Body
	};

	struct Cell
	{
		QString text;
		QPair<int, int> sourceRange;
	};

	struct Row
	{
		RowKind kind = RowKind::Body;
		QString source;
		QVector<Cell> cells;
	};

	static bool fromSource(const QStringList& sourceRows,
	                       const TableSourceTable& sourceTable,
	                       MarkdownTableModel* model);

	bool isValid() const;
	int rowCount() const;
	int columnCount() const;
	const Row* rowAt(int index) const;
	int alignmentAt(int column) const;
	const QStringList& sourceRows() const;

private:
	bool valid_ = false;
	int columnCount_ = 0;
	QVector<int> alignments_;
	QVector<Row> rows_;
	QStringList sourceRows_;
};

#endif  // MARKDOWNTABLEMODEL_H
