#ifndef MARKDOWNRENDERER_H
#define MARKDOWNRENDERER_H

#include <QPair>
#include <QString>
#include <QTextBlock>
#include <QVector>
#include <tuple>

#include "blockdata.h"
#include "formatcollection.h"
#include "parsing/formatdata.h"
#include "tabledata.h"

class QTextDocument;

// Stateless Markdown rendering primitives. These helpers know how to draw or
// hide syntax for a single block given its parsed user-data, but they do not
// track cursor/selection state or emit editor signals. The document keeps the
// "when" logic; the renderer keeps the "how".
class MarkdownRenderer final
{
public:
    static void applyMkFormat(QTextDocument *document, QTextBlock &block,
                              const BlockSupport &span,
                              FragmentData::FormatSymbol status,
                              FormatCollection &formatCollection);

    // Insert the block's inline images into a line whose masked characters
    // have already been deleted. Every image still occupies its full Markdown
    // expression at this point, so the expression is replaced by the image
    // object. Applied right-to-left so an insertion cannot shift the offsets
    // of an earlier image.
    static void insertImages(QTextDocument *document, QTextBlock &block,
                             FormatData *data);

    static void applyCheckBoxLinkEffect(
        FormatData *data, QTextBlock &block,
        QVector<QPair<int, int>> &checkMarkPositions,
        QVector<std::tuple<int, int, int, const QString *>> &linkPositions);

    static void hideSymbols(QTextBlock &block, const QString &symbol);
    static void showSymbols(QTextBlock &block, const QString &symbol);
    static void hideSymbolsAtPos(QString &text, int pos, const QString &symbol);
    static void showSymbolsAtPos(QString &text, int pos, const QString &symbol);

    static void removeCheckBoxLinkMousePosition(
        QTextBlock &block,
        QVector<QPair<int, int>> &checkMarkPositions,
        QVector<std::tuple<int, int, int, const QString *>> &linkPositions);

    // Apply the rendered look of one table row: shared tab stops, a bold
    // header, and a collapsed delimiter row (the header separator is drawn by
    // the editor).
    static void applyTableRowFormat(QTextDocument *document, QTextBlock &block,
                                    TableData *table,
                                    FormatCollection &formatCollection);

    // Restore a table row to plain text while it is being edited.
    static void resetTableRowFormat(QTextBlock &block);

    static void setCodeBlockMargin(QTextBlock &block, int leftMargin = 0,
                                   int rightMargin = 0, int topMargin = 0,
                                   int bottomMargin = 0);
    static void resetTextBlockFormat(QTextBlock block);

    static void showHideCodeBlock(QTextDocument *document, BlockData *data,
                                  bool hide, int fontSize);
};

#endif  // MARKDOWNRENDERER_H
