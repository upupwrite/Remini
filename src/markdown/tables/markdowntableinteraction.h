#ifndef MARKDOWNTABLEINTERACTION_H
#define MARKDOWNTABLEINTERACTION_H

#include "markdowntablemodel.h"

// Pure keyboard-navigation policy for a Markdown table.
// The delimiter row is structural and is never an editable destination.
class MarkdownTableInteraction final
{
public:
    struct CellPosition
    {
        int row = -1;
        int column = -1;
    };

    struct MoveResult
    {
        CellPosition position;
        bool appendBodyRow = false;
    };

    // Moves by one cell. Forward movement past the final cell requests a new
    // body row; backward movement before the first cell is rejected.
    static bool move(const MarkdownTableModel& model,
                     const CellPosition& current,
                     bool backwards,
                     MoveResult* result);
};

#endif  // MARKDOWNTABLEINTERACTION_H
