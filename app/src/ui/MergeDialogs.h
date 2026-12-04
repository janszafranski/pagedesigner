#pragma once

#include "../doc/Publication.h"

#include <QString>

class QWidget;

namespace Doc {
class UndoStack;
}

// §14.24 Mail and Photo Merge, and the two smaller forms around it.
//
// The division here is the one the dialog's own shape forces. **Choosing the
// data and filtering it** changes the publication's merge list, and this file
// does that itself as its own undo entry — it is a property of the publication
// and `X5` p. 163's Merge List dialog is where it is edited. **Carrying the
// merge out** produces a whole new publication, and only the window can decide
// what to do with one: open it, print it, or save it as a file per record. So
// `mailMerge()` returns what was asked for and the window does it.
namespace MergeDialogs {

enum class Action {
    None,
    /** Merge to Print: one publication of every record, opened so it can be
     *  looked at before it goes to the printer. */
    ToPrint,
    /** Merge to Publications: a file per record, written into a folder. */
    ToPublications,
    /** Merge to Labels: the repeating area tiled across the sheet. */
    ToLabels,
};

struct Result
{
    Action action = Action::None;
    Doc::Publication::MergeOptions options;
    /** For ToPublications: the folder the files go in, and the stem their
     *  names are built from. */
    QString folder;
    QString stem;
};

/** §14.24. Reads from CSV, HTML tables, database files and ODBC; filters and
 *  sorts the records; and offers the three merges. */
Result mailMerge(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** Tools ▸ Mail and Photo Merge ▸ Create Merge List: the source step on its
 *  own. Returns true when the publication's merge list changed. */
bool createMergeList(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** What a merge field inserted into the page is. */
enum class FieldKind {
    /** `«Name»` in the text. */
    Text,
    /** A picture frame whose source is `merge:Name` (`X5` p. 172's photo
     *  merge). */
    Picture,
    /** A QR code whose content is a field — X9's new QR code fields in a mail
     *  merge (`X9` p. 92). */
    QrCode,
};

/** Insert ▸ Mail and Photo Merge Field: which field, and what kind of field it
 *  is on the page. */
bool mergeField(QWidget *parent, const Doc::Publication *publication, QString *field,
                FieldKind *kind);

} // namespace MergeDialogs
