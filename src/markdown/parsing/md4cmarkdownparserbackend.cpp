#include "md4cmarkdownparserbackend.h"

#include <memory>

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

struct ParseContext
{
	const QString* source = nullptr;
	const QByteArray* utf8Source = nullptr;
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

int utf8OffsetToQStringIndex(const QByteArray& source, MD_OFFSET offset)
{
	if (offset > static_cast<MD_OFFSET>(source.size()))
		return -1;

	const QByteArray prefix = source.left(static_cast<int>(offset));
	const QString decoded = QString::fromUtf8(prefix);
	if (decoded.toUtf8() != prefix)
		return -1;

	return decoded.size();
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
		if (!item || !item->is_task)
			return 0;

		const int taskMark = utf8OffsetToQStringIndex(
		    *context.utf8Source, item->task_mark_offset);
		const int markerStart = taskMark - 3;
		const QString& source = *context.source;

		// Remini's checkbox renderer currently recognizes the '- [x] '
		// spelling. Keep other valid MD4C task-list spellings on the native
		// path rather than emitting metadata the editor cannot render.
		if (taskMark < 3 || taskMark + 2 >= source.size() ||
		    source.mid(markerStart, 3) != QStringLiteral("- [") ||
		    source.at(taskMark) != QChar(item->task_mark) ||
		    source.at(taskMark + 1) != QLatin1Char(']') ||
		    source.at(taskMark + 2) != QLatin1Char(' '))
		{
			context.unsupported = true;
			return 0;
		}

		const QString symbol = item->task_mark == QLatin1Char(' ')
		                           ? QStringLiteral(UNCHECKED_SYMBOL_END)
		                           : QStringLiteral(CHECKED_SYMBOL_END);
		context.output->addFormat(markerStart, taskMark + 2, symbol);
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
	if (frame.type != type || frame.contentStart < 0 ||
	    frame.contentEnd < frame.contentStart)
	{
		context.unsupported = true;
		return 0;
	}

	const QString& source = *context.source;
	QChar marker;
	QString formatSymbol;
	int expectedLength = 0;

	switch (type)
	{
	case MD_SPAN_EM:
		if (frame.sourceStart >= source.size())
		{
			context.unsupported = true;
			return 0;
		}
		marker = source.at(frame.sourceStart);
		if (marker != QLatin1Char('*') && marker != QLatin1Char('_'))
		{
			context.unsupported = true;
			return 0;
		}
		expectedLength = 1;
		formatSymbol = marker == QLatin1Char('_')
		                  ? QStringLiteral(ITALIC_SYMBOL_U)
		                  : QStringLiteral(ITALIC_SYMBOL_A);
		break;
	case MD_SPAN_STRONG:
		if (frame.sourceStart >= source.size())
		{
			context.unsupported = true;
			return 0;
		}
		marker = source.at(frame.sourceStart);
		if (marker != QLatin1Char('*') && marker != QLatin1Char('_'))
		{
			context.unsupported = true;
			return 0;
		}
		expectedLength = 2;
		formatSymbol = marker == QLatin1Char('_')
		                  ? QStringLiteral(BOLD_SYMBOL_U)
		                  : QStringLiteral(BOLD_SYMBOL_A);
		break;
	case MD_SPAN_DEL:
		marker = QLatin1Char('~');
		expectedLength = 2;
		formatSymbol = QStringLiteral(STRIKETHROUGH_SYMBOL);
		break;
	case MD_SPAN_CODE:
		marker = QLatin1Char('`');
		expectedLength = markerLength(source, frame.sourceStart, marker);
		if (expectedLength <= 0 ||
		    frame.contentStart != frame.sourceStart + expectedLength ||
		    markerLength(source, context.cursor, marker) != expectedLength)
		{
			context.unsupported = true;
			return 0;
		}
		context.output->addMaskRange(frame.sourceStart,
		                             frame.sourceStart + expectedLength - 1);
		context.output->addMaskRange(context.cursor,
		                             context.cursor + expectedLength - 1);
		context.output->addFormat(frame.contentStart, context.cursor - 1,
		                          QStringLiteral(CODE_SPAN_SYMBOL));
		context.cursor += expectedLength;
		return 0;
	default:
		context.unsupported = true;
		return 0;
	}

	if (markerLength(source, frame.sourceStart, marker) != expectedLength ||
	    frame.contentStart != frame.sourceStart + expectedLength ||
	    markerLength(source, context.cursor, marker) != expectedLength)
	{
		// Ambiguous delimiter runs (for example ***strong emphasis***) are
		// delegated until the source adapter can represent their exact ranges.
		context.unsupported = true;
		return 0;
	}

	context.output->addFormat(frame.sourceStart, context.cursor, formatSymbol);
	context.cursor += expectedLength;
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

	// MD4C reports entity spellings verbatim. Matching each callback chunk
	// against this block's QString keeps all editor offsets in Qt coordinates;
	// no document-wide UTF-8/UTF-16 offset table is needed.
	const int sourceStart = context.source->indexOf(decoded, context.cursor);
	if (sourceStart < 0 ||
	    context.source->mid(context.cursor, sourceStart - context.cursor)
	        .contains(QChar(0x5c)))
	{
		context.unsupported = true;
		return 0;
	}

	const int sourceEnd = sourceStart + decoded.size() - 1;
	for (SpanFrame& frame : context.spans)
	{
		if (frame.contentStart < 0)
		{
			int markerStart = frame.sourceStart;
			while (markerStart < sourceStart &&
			       context.source->at(markerStart).isSpace())
				++markerStart;
			frame.sourceStart = markerStart;
			frame.contentStart = sourceStart;
		}
		frame.contentEnd = sourceEnd;
	}
	context.cursor = sourceEnd + 1;
	return 0;
}

}  // namespace
#endif  // REMINI_HAS_MD4C

FormatData* Md4cMarkdownParserBackend::parseBlock(
    const QString& text, FormatData* existing, bool tableRow,
    bool tableDelimiter)
{
#ifdef REMINI_HAS_MD4C
	// Existing FormatData may already contain renderer-owned state. Keep the
	// native update path for that case until the result contract supports
	// transactional replacement.
	if (!existing && !tableRow && !tableDelimiter)
	{
		const QByteArray utf8 = text.toUtf8();
		auto candidate = std::make_unique<FormatData>();
		candidate->setMaskSize(text.size());
		candidate->setOriginalText(text);

		ParseContext context;
		context.source = &text;
		context.utf8Source = &utf8;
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

	return nativeFallback.parseBlock(text, existing, tableRow, tableDelimiter);
}
