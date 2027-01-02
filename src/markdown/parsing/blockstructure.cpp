#include "blockstructure.h"

#include "md4cmarkdownparserbackend.h"

#include <QtGlobal>

#include "blockdata.h"
#include "formatdata.h"
#include "linedata.h"
#include "markdownparser.h"

namespace
{

bool detectTable(const QTextDocument& document, int blockNumber,
                 BlockStructure& structure)
{
	const QTextBlock header = document.findBlockByNumber(blockNumber);
	if (!header.isValid() || !MarkdownParser::isTableRow(header.text()))
		return false;

	const QTextBlock delimiter = header.next();
	if (!delimiter.isValid() ||
	    !MarkdownParser::isTableDelimiterRow(delimiter.text()))
		return false;

	const QStringList headerCells = MarkdownParser::tableCells(header.text());
	const QStringList delimiterCells =
	    MarkdownParser::tableCells(delimiter.text());
	const QVector<Qt::Alignment> alignments =
	    MarkdownParser::tableAlignments(delimiter.text());

	// Keep malformed structures out of the renderer. Q_ASSERT documents the
	// parser invariant in debug builds; the explicit branch remains the
	// release-build safety boundary.
	const bool validHeaderAndDelimiter =
	    !headerCells.isEmpty() &&
	    headerCells.size() == delimiterCells.size() &&
	    alignments.size() == headerCells.size();
	if (!validHeaderAndDelimiter)
		return false;

	structure.kind = BlockStructure::Kind::Table;
	structure.firstBlock = header.blockNumber();
	structure.columnCount = headerCells.size();
	structure.alignments = alignments;
	structure.columnWidths = QVector<int>(structure.columnCount, 0);

	auto trackWidths = [&structure](const QStringList& cells)
	{
		const int count = qMin(cells.size(), structure.columnCount);
		for (int i = 0; i < count; ++i)
			structure.columnWidths[i] =
			    qMax(structure.columnWidths.at(i), cells.at(i).size());
	};
	trackWidths(headerCells);

	int lastBlock = delimiter.blockNumber();
	for (QTextBlock row = delimiter.next(); row.isValid(); row = row.next())
	{
		if (!MarkdownParser::isTableRow(row.text()))
			break;

		const QStringList cells = MarkdownParser::tableCells(row.text());
		lastBlock = row.blockNumber();
		if (cells.size() != structure.columnCount)
		{
			// Keep malformed source on the native editor path. Its complete
			// structure is retained for safe fallback rendering, but it must
			// never be accepted by the MD4C table mapper.
			structure.md4cValidated = false;
			continue;
		}
		trackWidths(cells);
	}

	structure.lastBlock = lastBlock;

	if (structure.columnWidths.size() == structure.columnCount)
	{
		QStringList rawRows;
		for (int rowBlock = structure.firstBlock; rowBlock <= structure.lastBlock;
		     ++rowBlock)
		{
			rawRows.append(document.findBlockByNumber(rowBlock).text());
		}
		structure.md4cValidated = Md4cMarkdownParserBackend::validateTable(
		    rawRows.join(QLatin1Char('\n')), &structure.sourceTable);
	}

	Q_ASSERT(structure.columnCount > 0);
	Q_ASSERT(structure.alignments.size() == structure.columnCount);
	Q_ASSERT(structure.columnWidths.size() == structure.columnCount);

	return true;
}

}  // namespace

BlockStructureScanner::BlockStructureScanner(const QTextDocument& document)
    : document(document)
{
}

QVector<BlockStructure> BlockStructureScanner::scan() const
{
	QVector<BlockStructure> structures;

	const int lastBlockNo = document.blockCount() - 1;
	bool insideFence = false;
	BlockStructure fence;

	for (int blockNo = 0; blockNo <= lastBlockNo; ++blockNo)
	{
		const QTextBlock block = document.findBlockByNumber(blockNo);
		if (!block.isValid())
			continue;

		const QString text = block.text();

		if (MarkdownParser::isFenceLine(text))
		{
			if (!insideFence)
			{
				insideFence = true;
				fence = BlockStructure{};
				fence.kind = BlockStructure::Kind::CodeFence;
				fence.firstBlock = blockNo;
			}
			else
			{
				insideFence = false;
				fence.lastBlock = blockNo;
				structures.append(fence);
			}
			continue;
		}

		if (insideFence)
			continue;

		BlockStructure structure;
		if (!detectTable(document, blockNo, structure))
			continue;

		structures.append(structure);
		blockNo = structure.lastBlock;
	}

	// An unterminated fence is not a structure: it must stay visible while the
	// user is still typing it (the editor inserts the closing fence eagerly in
	// autoCompleteCodeBlock, so a lone fence is genuinely incomplete input).
	return structures;
}

bool isBlockRendered(const QTextBlock& block)
{
	QTextBlockUserData* data = block.userData();
	if (!data)
		return false;

	if (auto* blockData = dynamic_cast<BlockData*>(data))
		return blockData->isHidden();
	if (auto* lineData = dynamic_cast<LineData*>(data))
		return lineData->isHidden();
	if (auto* formatData = dynamic_cast<FormatData*>(data))
		return formatData->isHidden();

	return false;
}
