#include "md4cmarkdownparserbackend.h"

#include <memory>
#include <limits>
#include <utility>

#include <QByteArray>
#include <QVector>

#include "formatdata.h"

#ifdef REMINI_HAS_MD4C
#include <md4c.h>

namespace
{

struct SpanFrame
{
	MD_SPANTYPE type = MD_SPAN_EM;
	int sourceStart = -1;
	int contentStart = -1;
	int contentEnd = -1;
};

struct TableValidationContext
{
	bool sawTable = false;
	bool unsupported = false;
	bool inHeader = false;
	bool inBody = false;
	unsigned columnCount = 0;
	unsigned headerRowCount = 0;
	unsigned bodyRowCount = 0;
	unsigned headerCellCount = 0;
	unsigned bodyCellCount = 0;
	QVector<int> alignments;
};

int enterTableBlock(MD_BLOCKTYPE type, void* detail, void* userData)
{
	auto& context = *static_cast<TableValidationContext*>(userData);
	switch (type)
	{
	case MD_BLOCK_DOC:
		return 0;
	case MD_BLOCK_TABLE:
	{
		if (context.sawTable || !detail)
		{
			context.unsupported = true;
			return 0;
		}
		const auto* table = static_cast<const MD_BLOCK_TABLE_DETAIL*>(detail);
		context.sawTable = true;
		context.columnCount = table->col_count;
		context.headerRowCount = table->head_row_count;
		context.bodyRowCount = table->body_row_count;
		return 0;
	}
	case MD_BLOCK_THEAD:
		context.inHeader = true;
		return 0;
	case MD_BLOCK_TBODY:
		context.inBody = true;
		return 0;
	case MD_BLOCK_TR:
		return 0;
	case MD_BLOCK_TH:
	case MD_BLOCK_TD:
	{
		if (!detail)
		{
			context.unsupported = true;
			return 0;
		}
		const auto* cell = static_cast<const MD_BLOCK_TD_DETAIL*>(detail);
		context.alignments.append(static_cast<int>(cell->align));
		if (type == MD_BLOCK_TH && context.inHeader)
			++context.headerCellCount;
		else if (type == MD_BLOCK_TD && context.inBody)
			++context.bodyCellCount;
		else
			context.unsupported = true;
		return 0;
	}
	default:
		context.unsupported = true;
		return 0;
	}
}

int leaveTableBlock(MD_BLOCKTYPE type, void*, void* userData)
{
	auto& context = *static_cast<TableValidationContext*>(userData);
	if (type == MD_BLOCK_THEAD)
		context.inHeader = false;
	else if (type == MD_BLOCK_TBODY)
		context.inBody = false;
	return 0;
}

int ignoreTableSpan(MD_SPANTYPE, void*, void*) { return 0; }

int ignoreTableText(MD_TEXTTYPE, const MD_CHAR*, MD_SIZE, void*) { return 0; }

bool fitsMd4cInput(const QByteArray& input)
{
	return static_cast<quint64>(input.size()) <=
	       static_cast<quint64>(std::numeric_limits<MD_SIZE>::max());
}

struct ParseContext
{
	const QString* source = nullptr;
	FormatData* output = nullptr;
	QVector<SpanFrame> spans;
	int cursor = 0;
	bool unsupported = false;
};

int markerLength(const QString& source, int position, QChar marker)
{
	int length = 0;
	while (position + length < source.size() &&
	       source.at(position + length) == marker)
		++length;
	return length;
}

bool applyAtxHeading(const QString& source, unsigned level,
                     FormatData* output, int& contentStart)
{
	int indent = 0;
	while (indent < source.size() && indent < 3 &&
	       source.at(indent) == QLatin1Char(' '))
		++indent;

	int markerEnd = indent;
	while (markerEnd < source.size() &&
	       source.at(markerEnd) == QLatin1Char('#'))
		++markerEnd;

	if (markerEnd - indent != static_cast<int>(level) ||
	    (markerEnd < source.size() &&
	     source.at(markerEnd) != QLatin1Char(' ') &&
	     source.at(markerEnd) != QLatin1Char(9)))
		return false;

	QString symbol;
	switch (level)
	{
	case 1: symbol = QStringLiteral(HEADING1_SYMBOL); break;
	case 2: symbol = QStringLiteral(HEADING2_SYMBOL); break;
	case 3: symbol = QStringLiteral(HEADING3_SYMBOL); break;
	case 4: symbol = QStringLiteral(HEADING4_SYMBOL); break;
	case 5: symbol = QStringLiteral(HEADING5_SYMBOL); break;
	case 6: symbol = QStringLiteral(HEADING6_SYMBOL); break;
	default: return false;
	}

	contentStart = markerEnd;
	while (contentStart < source.size() &&
	       (source.at(contentStart) == QLatin1Char(' ') ||
	        source.at(contentStart) == QLatin1Char(9)))
		++contentStart;

	output->addFormat(0, contentStart - 1, symbol);

	int contentEnd = source.size() - 1;
	while (contentEnd >= contentStart &&
	       (source.at(contentEnd) == QLatin1Char(' ') ||
	        source.at(contentEnd) == QLatin1Char(9)))
		--contentEnd;

	if (contentEnd >= contentStart &&
	    source.at(contentEnd) == QLatin1Char('#'))
	{
		int closingStart = contentEnd;
		while (closingStart >= contentStart &&
		       source.at(closingStart) == QLatin1Char('#'))
			--closingStart;
		++closingStart;

		const bool validCloser =
		    closingStart == contentStart ||
		    source.at(closingStart - 1).isSpace();
		if (validCloser)
		{
			int hideStart = closingStart;
			if (hideStart > contentStart &&
			    source.at(hideStart - 1).isSpace())
				--hideStart;
			output->addMaskRange(hideStart, source.size() - 1);
		}
	}
	return true;
}

int enterBlock(MD_BLOCKTYPE type, void* detail, void* userData)
{
	auto& context = *static_cast<ParseContext*>(userData);
	if (type == MD_BLOCK_H)
	{
		const auto* heading = static_cast<const MD_BLOCK_H_DETAIL*>(detail);
		if (!heading ||
		    !applyAtxHeading(*context.source, heading->level, context.output,
		                     context.cursor))
			context.unsupported = true;
		return 0;
	}

	if (type == MD_BLOCK_LI)
	{
		const auto* item = static_cast<const MD_BLOCK_LI_DETAIL*>(detail);
		if (item && item->is_task)
		{
			// The editor's checkbox metadata has a two-stage marker contract.
			// Keep task lists on the native path until that contract is migrated
			// without changing cursor, rendering, and undo/redo behaviour.
			context.unsupported = true;
		}
		return 0;
	}

	if (type != MD_BLOCK_DOC && type != MD_BLOCK_P &&
	    type != MD_BLOCK_UL && type != MD_BLOCK_OL)
		context.unsupported = true;
	return 0;
}

int leaveBlock(MD_BLOCKTYPE, void*, void*) { return 0; }

int enterSpan(MD_SPANTYPE type, void*, void* userData)
{
	auto& context = *static_cast<ParseContext*>(userData);
	if (type != MD_SPAN_EM && type != MD_SPAN_STRONG &&
	    type != MD_SPAN_DEL && type != MD_SPAN_CODE)
	{
		context.unsupported = true;
		return 0;
	}

	SpanFrame frame;
	frame.type = type;
	frame.sourceStart = context.cursor;

	QChar marker;
	int delimiterLength = 0;
	switch (type)
	{
	case MD_SPAN_EM:
	case MD_SPAN_STRONG:
		if (context.cursor >= context.source->size())
		{
			context.unsupported = true;
			return 0;
		}
		marker = context.source->at(context.cursor);
		if (marker != QLatin1Char('*') && marker != QLatin1Char('_'))
		{
			context.unsupported = true;
			return 0;
		}
		delimiterLength = type == MD_SPAN_STRONG ? 2 : 1;
		break;
	case MD_SPAN_DEL:
		marker = QLatin1Char('~');
		delimiterLength = 2;
		break;
	case MD_SPAN_CODE:
		marker = QLatin1Char('`');
		delimiterLength = markerLength(*context.source, context.cursor, marker);
		break;
	default:
		context.unsupported = true;
		return 0;
	}

	if (delimiterLength <= 0 ||
	    markerLength(*context.source, context.cursor, marker) != delimiterLength)
	{
		context.unsupported = true;
		return 0;
	}

	context.cursor += delimiterLength;
	frame.contentStart = context.cursor;
	context.spans.append(frame);
	return 0;
}

int leaveSpan(MD_SPANTYPE type, void*, void* userData)
{
	auto& context = *static_cast<ParseContext*>(userData);
	if (context.spans.isEmpty())
	{
		context.unsupported = true;
		return 0;
	}

	const SpanFrame frame = context.spans.takeLast();
	const QString& source = *context.source;
	if (frame.type != type || frame.sourceStart < 0 ||
	    frame.sourceStart >= source.size() || frame.contentStart < 0 ||
	    frame.contentStart > source.size() ||
	    frame.contentEnd < frame.contentStart ||
	    frame.contentEnd >= source.size() || context.cursor < frame.contentEnd + 1 ||
	    context.cursor > source.size())
	{
		context.unsupported = true;
		return 0;
	}
	QChar marker;
	QString formatSymbol;
	int expectedLength = 0;
	switch (type)
	{
	case MD_SPAN_EM:
	case MD_SPAN_STRONG:
		marker = source.at(frame.sourceStart);
		expectedLength = type == MD_SPAN_STRONG ? 2 : 1;
		formatSymbol = type == MD_SPAN_STRONG
		                  ? (marker == QLatin1Char('_')
		                         ? QStringLiteral(BOLD_SYMBOL_U)
		                         : QStringLiteral(BOLD_SYMBOL_A))
		                  : (marker == QLatin1Char('_')
		                         ? QStringLiteral(ITALIC_SYMBOL_U)
		                         : QStringLiteral(ITALIC_SYMBOL_A));
		break;
	case MD_SPAN_DEL:
		marker = QLatin1Char('~');
		expectedLength = 2;
		formatSymbol = QStringLiteral(STRIKETHROUGH_SYMBOL);
		break;
	case MD_SPAN_CODE:
		marker = QLatin1Char('`');
		expectedLength = frame.contentStart - frame.sourceStart;
		break;
	default:
		context.unsupported = true;
		return 0;
	}

	if (expectedLength <= 0 || frame.contentStart != frame.sourceStart + expectedLength ||
	    context.cursor < frame.contentStart ||
	    context.cursor > source.size() ||
	    expectedLength > source.size() - context.cursor ||
	    markerLength(source, context.cursor, marker) != expectedLength)
	{
		context.unsupported = true;
		return 0;
	}

	const int closingStart = context.cursor;
	const int closingEnd = closingStart + expectedLength - 1;

	if (type == MD_SPAN_CODE)
	{
		// Only the delimiters are hidden; the code content remains visible.
		context.output->addMaskRange(frame.sourceStart,
		                             frame.contentStart - 1);
		context.output->addMaskRange(closingStart, closingEnd);
		context.output->addFormat(frame.contentStart, closingStart - 1,
		                          QStringLiteral(CODE_SPAN_SYMBOL));
	}
	else
	{
		// FormatData::addFormat expects the closing delimiter's first source
		// position. It applies the delimiter width itself when building masks.
		context.output->addFormat(frame.sourceStart, closingStart, formatSymbol);
	}

	context.cursor += expectedLength;
	// A nested span's closing delimiter is still part of its parent's content.
	for (SpanFrame& parent : context.spans)
		parent.contentEnd = context.cursor - 1;
	return 0;
}

int text(MD_TEXTTYPE type, const MD_CHAR* value, MD_SIZE size, void* userData)
{
	auto& context = *static_cast<ParseContext*>(userData);
	if (type != MD_TEXT_NORMAL && type != MD_TEXT_ENTITY &&
	    type != MD_TEXT_CODE)
	{
		context.unsupported = true;
		return 0;
	}

	const QString decoded = QString::fromUtf8(value, static_cast<int>(size));
	if (decoded.isEmpty())
		return 0;

	// Map callbacks strictly at the current QString cursor. Searching forward
	// can silently bind repeated text to a later occurrence and skip syntax.
	// Any entity normalization or source transformation that prevents an exact
	// match is intentionally delegated to the native backend.
	if (context.cursor < 0 || context.cursor > context.source->size() ||
	    decoded.size() > context.source->size() - context.cursor ||
	    context.source->mid(context.cursor, decoded.size()) != decoded)
	{
		context.unsupported = true;
		return 0;
	}

	const int sourceEnd = context.cursor + decoded.size() - 1;
	for (SpanFrame& frame : context.spans)
		frame.contentEnd = sourceEnd;
	context.cursor = sourceEnd + 1;
	return 0;
}

}  // namespace
#endif  // REMINI_HAS_MD4C


bool Md4cMarkdownParserBackend::validateTable(
    const QString& source, TableSourceTable* mappedTable)
{
#ifdef REMINI_HAS_MD4C
	TableSourceTable mapped = TableSourceMapper::mapTable(source);
	if (!mapped.valid)
		return false;

	const QByteArray utf8 = source.toUtf8();
	if (!fitsMd4cInput(utf8))
		return false;

	TableValidationContext context;
	MD_PARSER parser = {};
	parser.abi_version = 0;
	parser.flags = MD_FLAG_TABLES;
	parser.enter_block = enterTableBlock;
	parser.leave_block = leaveTableBlock;
	parser.enter_span = ignoreTableSpan;
	parser.leave_span = ignoreTableSpan;
	parser.text = ignoreTableText;

	const int result = md_parse(
	    utf8.constData(), static_cast<MD_SIZE>(utf8.size()), &parser, &context);
	if (result != 0 || context.unsupported || !context.sawTable ||
	    context.columnCount != static_cast<unsigned>(mapped.columnCount) ||
	    context.headerRowCount != 1 ||
	    context.bodyRowCount != static_cast<unsigned>(mapped.rows.size() - 2) ||
	    context.headerCellCount != context.columnCount ||
	    context.bodyCellCount != context.bodyRowCount * context.columnCount ||
	    context.alignments.size() !=
	        static_cast<int>((context.headerRowCount + context.bodyRowCount) *
	                         context.columnCount))
		return false;

	for (int index = 0; index < context.alignments.size(); ++index)
	{
		const int expected = mapped.alignments.at(index % mapped.columnCount);
		if (context.alignments.at(index) != expected)
			return false;
	}

	if (mappedTable)
		*mappedTable = std::move(mapped);
	return true;
#else
	Q_UNUSED(source);
	Q_UNUSED(mappedTable);
	return false;
#endif
}

FormatData* Md4cMarkdownParserBackend::parseBlock(
    const QString& text, FormatData* existing, bool tableRow,
    bool tableDelimiter,
    const QVector<QPair<int, int>>* tableCellRanges)
{
#ifdef REMINI_HAS_MD4C
	// Existing FormatData may already contain renderer-owned state. Keep the
	// native update path for that case until the result contract supports
	// transactional replacement.
	if (!existing && !tableRow && !tableDelimiter)
	{
		const QByteArray utf8 = text.toUtf8();
		// Never narrow an input length into MD_SIZE. If MD4C cannot represent
		// this block, preserve correctness by delegating to the native parser.
		if (!fitsMd4cInput(utf8))
			return nativeFallback.parseBlock(text, existing, tableRow,
			                                 tableDelimiter, tableCellRanges);

		auto candidate = std::make_unique<FormatData>();
		candidate->setMaskSize(text.size());
		candidate->setOriginalText(text);

		ParseContext context;
		context.source = &text;
		context.output = candidate.get();

		MD_PARSER parser = {};
		parser.abi_version = 0;
		parser.flags = MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS |
		               MD_FLAG_TABLES | MD_FLAG_PERMISSIVEAUTOLINKS;
		parser.enter_block = enterBlock;
		parser.leave_block = leaveBlock;
		parser.enter_span = enterSpan;
		parser.leave_span = leaveSpan;
		parser.text = ::text;

		const int result = md_parse(
		    utf8.constData(), static_cast<MD_SIZE>(utf8.size()), &parser,
		    &context);
		if (result == 0 && !context.unsupported && context.spans.isEmpty())
		{
			if (!candidate->isEmpty() || candidate->hasMaskedCharacters())
				return candidate.release();
			return nullptr;
		}
	}
#endif

	return nativeFallback.parseBlock(text, existing, tableRow, tableDelimiter,
	                                 tableCellRanges);
}
