#include "markdowntablemodel.h"

#include <utility>

bool MarkdownTableModel::fromSource(const QStringList& sourceRows,
                                    const TableSourceTable& sourceTable,
                                    MarkdownTableModel* model)
{
	if (!model || !sourceTable.valid || sourceRows.size() != sourceTable.rows.size() ||
	    sourceTable.columnCount <= 0 ||
	    sourceTable.alignments.size() != sourceTable.columnCount ||
	    sourceRows.size() < 2)
		return false;

	MarkdownTableModel candidate;
	candidate.columnCount_ = sourceTable.columnCount;
	candidate.alignments_ = sourceTable.alignments;
	candidate.sourceRows_ = sourceRows;
	candidate.rows_.reserve(sourceRows.size());

	for (int rowIndex = 0; rowIndex < sourceRows.size(); ++rowIndex)
	{
		const QString& source = sourceRows.at(rowIndex);
		const TableSourceRow& mapped = sourceTable.rows.at(rowIndex);
		if (!mapped.valid || mapped.cells.size() != candidate.columnCount_)
			return false;

		Row row;
		row.kind = rowIndex == 0 ? RowKind::Header
		                         : (rowIndex == 1 ? RowKind::Delimiter
		                                          : RowKind::Body);
		row.source = source;
		row.cells.reserve(mapped.cells.size());

		for (const auto& range : mapped.cells)
		{
			if (range.first < 0 || range.second < range.first ||
			    range.second > source.size())
				return false;
			row.cells.append({source.mid(range.first, range.second - range.first),
			                  range});
		}
		candidate.rows_.append(std::move(row));
	}

	candidate.valid_ = true;
	*model = std::move(candidate);
	return true;
}

bool MarkdownTableModel::isValid() const { return valid_; }

int MarkdownTableModel::rowCount() const { return rows_.size(); }

int MarkdownTableModel::columnCount() const { return columnCount_; }

const MarkdownTableModel::Row* MarkdownTableModel::rowAt(int index) const
{
	return index >= 0 && index < rows_.size() ? &rows_.at(index) : nullptr;
}

int MarkdownTableModel::alignmentAt(int column) const
{
	return column >= 0 && column < alignments_.size()
	           ? alignments_.at(column)
	           : 0;
}

const QStringList& MarkdownTableModel::sourceRows() const
{
	return sourceRows_;
}
