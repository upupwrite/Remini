#ifndef MARKDOWNTABLESERIALIZER_H
#define MARKDOWNTABLESERIALIZER_H

#include <QString>
#include <QVector>

#include "markdowntablemodel.h"

// Converts edited Markdown cell contents back to canonical GFM pipe-table
// source. It never mutates the model or the document.
class MarkdownTableSerializer final
{
public:
	static bool serialize(const MarkdownTableModel& model,
	                      const QVector<QVector<QString>>& contentRows,
	                      QString* markdown);
};

#endif  // MARKDOWNTABLESERIALIZER_H
