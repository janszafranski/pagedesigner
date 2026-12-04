#pragma once

#include "../doc/Publication.h"

#include <QString>
#include <QStringList>

// The Canva bridge, both ways (docs/CARRY-OVER.md §1, parity section L).
//
// Carried over from the Python PAGEdesigner's `export_canva()` and
// `import_canva()`, which exist because Canva is where Serif's customers went
// and this is the bridge back. The design decision is the Python app's and it
// is the right one: **Canva has no file you can open.** What it has is an
// Upload that takes PowerPoint, PDF and images, and a Download that writes
// the same three. So the bridge speaks those, and `.pptx` is the one that
// round-trips, because it is the only one of the three Canva both reads and
// writes.
//
// What survives the round trip, and what does not, is worth being plain
// about. A slide carries a full-page raster of the design plus every text
// frame as a real PowerPoint text box, so the text stays editable in Canva
// and the design stays visible. Shapes, pictures and effects are in the
// raster. That is the Python app's model, kept, and it is a bridge rather
// than an interchange format.
namespace Out {

/** The three things Canva's Upload takes. */
enum class CanvaFormat {
    /** PowerPoint: the round-trip format, and the only one whose text stays
     *  editable on the other side. */
    PowerPoint,
    /** PDF: one page per sheet. */
    Pdf,
    /** One PNG per page, into a folder. */
    Images,
};

QString canvaFormatToken(CanvaFormat format);
CanvaFormat canvaFormatFromToken(const QString &token, bool *ok = nullptr);
QString canvaFormatName(CanvaFormat format);
/** The sentence the dialog shows under the format drop-down. */
QString canvaFormatWhat(CanvaFormat format);

struct CanvaExportOptions
{
    CanvaFormat format = CanvaFormat::PowerPoint;
    /** How many pixels per point the slide's background raster is made at.
     *  1.5 is the Python app's figure and is a good one: Canva displays at
     *  screen resolution and a 300 dpi raster makes a file nobody can
     *  upload. */
    double rasterScale = 1.5;
    /** Overlay the text frames as editable PowerPoint text boxes. Off makes
     *  slides that are only pictures. */
    bool editableText = true;
};

struct CanvaResult
{
    bool ok = false;
    QString error;
    QStringList warnings;
    QStringList files;
    int pages = 0;
};

/** Write @a publication in a form Canva's Upload takes.
 *
 *  For `Images`, @a path is the folder; for the other two it is the file. */
CanvaResult exportForCanva(const Doc::Publication *publication,
                           const CanvaExportOptions &options, const QString &path);

/** Read a file Canva's Download wrote — `.pptx`, or any picture — onto a new
 *  publication. The caller owns it, and it is new rather than opened in
 *  place: an import is never an edit of the source.
 *
 *  A PDF is not read here. The application already places and opens PDFs
 *  (`Doc::PppImport`'s sibling route, File ▸ Import ▸ PDF), and a second PDF
 *  reader living in the Canva bridge would be a second thing to keep right.
 *  `isPdf()` tells the caller to take that route instead. */
Doc::Publication *importFromCanva(const QString &path, QString *error = nullptr);

/** True for a path the caller should send to the PDF importer rather than
 *  here. */
bool isPdf(const QString &path);
/** The file dialog filter — what Canva's Download writes. */
QString canvaOpenFilter();

} // namespace Out
