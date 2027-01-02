#include "markdowntableinteraction.h"

bool MarkdownTableInteraction::move(const MarkdownTableModel& model,
                                    const CellPosition& current,
                                    bool backwards,
                                    MoveResult* result)
{
    if (!result || !model.isValid() || model.rowCount() < 2 ||
        current.row < 0 || current.row >= model.rowCount() ||
        current.row == 1 || current.column < 0 ||
        current.column >= model.columnCount())
        return false;

    MoveResult next;
    next.position = current;

    if (!backwards)
    {
        if (current.column + 1 < model.columnCount())
        {
            ++next.position.column;
        }
        else if (current.row == 0)
        {
            if (model.rowCount() > 2)
                next.position.row = 2;
            else
            {
                next.position.row = 2;
                next.appendBodyRow = true;
            }
            next.position.column = 0;
        }
        else if (current.row + 1 < model.rowCount())
        {
            next.position.row = current.row + 1;
            next.position.column = 0;
        }
        else
        {
            next.position.row = model.rowCount();
            next.position.column = 0;
            next.appendBodyRow = true;
        }
    }
    else
    {
        if (current.column > 0)
        {
            --next.position.column;
        }
        else if (current.row == 0)
        {
            return false;
        }
        else if (current.row == 2)
        {
            next.position.row = 0;
            next.position.column = model.columnCount() - 1;
        }
        else
        {
            next.position.row = current.row - 1;
            next.position.column = model.columnCount() - 1;
        }
    }

    *result = next;
    return true;
}
