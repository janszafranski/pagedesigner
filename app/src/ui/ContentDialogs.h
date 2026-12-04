#pragma once

#include "../content/Calendar.h"
#include "../content/Table.h"
#include "../content/Toc.h"

#include <QString>
#include <QVector>

class QWidget;

namespace Doc {
class Publication;
class UndoStack;
}

// The modal windows §14 lists that belong to section F: Table Formats (§14.4),
// Sort (§14.10), Calendar Properties (§14.11), the Event Manager (§14.13), and
// the smaller forms the Table menu opens — Insert Table, Insert Function,
// Cell Properties, Borders and Fills, Row Height, Column Width, Split Cells,
// Convert Text to Table — plus Insert ▸ Table of Contents and Insert ▸ Index.
//
// The division is the same one Dialogs.h and PictureDialogs.h use. A dialog
// that **changes the publication** takes the undo stack and pushes exactly one
// entry itself, returning true when it changed something. A dialog that only
// **asks a question** — how many rows, which delimiter — takes pointers to the
// answers and leaves the change to its caller, because the caller is the one
// that knows what undo entry the whole gesture should be.
namespace ContentDialogs {

/** Insert Table (`X9` p. 69): the size, and the AutoFormat to start from, with
 *  a preview of each. Returns false when it was cancelled. */
bool insertTable(QWidget *parent, const Doc::Publication *publication, int *rows,
                 int *columns, QString *formatName);

/** §14.4 Table Formats: the presets and the user's own, with Save and Delete.
 *  Returns the name that was chosen, or an empty string. Changes to the saved
 *  formats are pushed as their own undo entry as they are made. */
QString tableFormats(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                     const QString &current = {});

/** §14.10 Sort: up to three keys, each ascending or descending. */
bool sort(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
          const QString &tableId);

/** §9.13's Insert Function: the function, and the range it is over. Returns
 *  the formula, or an empty string. @a suggested is the range the cell
 *  selection implies — the column above the cell, which is what a total at the
 *  foot of a table nearly always wants. */
QString insertFunction(QWidget *parent, const QString &suggestedRange);

/** Table ▸ Cell Properties: the cell format, its decimals, its vertical
 *  alignment and its margins, over every selected cell. */
bool cellProperties(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                    const QString &tableId, const QVector<QPair<int, int>> &cells);

/** Table ▸ Borders and Fills: which edges, how heavy, what colour, and the
 *  cell fill. */
bool bordersAndFills(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                     const QString &tableId, const QVector<QPair<int, int>> &cells);

/** Table ▸ Row Height and Column Width. @a value is in the publication's own
 *  units going in and coming out. */
bool rowHeight(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
               const QString &tableId, const QVector<int> &rows);
bool columnWidth(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                 const QString &tableId, const QVector<int> &columns);

/** Table ▸ Split Cells: into how many rows and columns. */
bool splitCells(QWidget *parent, int *rows, int *columns);

/** Table ▸ Convert Text to Table (`X9` p. 69): the delimiter — detected from
 *  the text and shown as the default — and, for a list with no delimiter in
 *  it, how many columns. */
bool convertTextToTable(QWidget *parent, const QString &text, Content::Delimiter *delimiter,
                        int *columns);
/** The other way: which delimiter the text comes out with. */
bool convertTableToText(QWidget *parent, Content::Delimiter *delimiter);

/** §14.11 Calendar Properties: month, year, layout, week start, and which
 *  events the calendar shows. */
bool calendarProperties(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                        const QString &calendarId);

/** §14.13 Event Manager: the colour-coded event types, the events in them,
 *  and the iCalendar import and export (`X9` p. 75). */
bool eventManager(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** Insert ▸ Table of Contents (`X5` p. 164): which styles are headings at
 *  which level, and what the list looks like. */
bool tableOfContents(QWidget *parent, const Doc::Publication *publication,
                     Content::TocSettings *settings);

/** Insert ▸ Index (`X5` p. 165). */
bool indexSettings(QWidget *parent, const Doc::Publication *publication,
                   Content::IndexSettings *settings);

/** Insert ▸ Index Entry: the main entry and the sub-entry for the marked text.
 *  @a mark goes in as what is there and comes out as what was typed; an empty
 *  one clears the mark. */
bool indexEntry(QWidget *parent, const QString &selectedText, QString *mark);

} // namespace ContentDialogs
