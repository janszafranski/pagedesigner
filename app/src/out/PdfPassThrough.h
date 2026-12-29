#pragma once

#include "Pdf.h"
#include "PdfRead.h"

#include <QHash>
#include <QRectF>
#include <QString>

// PDF pass-through: a placed PDF written into our file as the vector content
// it is, rather than as a raster of it (parity C, `docs/FORMATS.md` §5).
//
// A page of the source becomes a **Form XObject** in the output: its content
// stream, its `/Resources`, and the transitive closure of every object those
// name — images, fonts, colour spaces, shadings, patterns — copied in and
// renumbered. Every stream except the content is copied **byte for byte with
// its filters on**, which is what makes this pass-through rather than
// re-encoding: a JPEG in the source is the same JPEG in the output, not a
// decode and a re-encode of it.
//
// The content streams are the one exception, and only because they have to be:
// a page may have several and they are concatenated, which cannot be done to
// compressed bytes. They are inflated, joined and re-deflated by our own
// writer. The *marks* are identical either way; it is the compression that is
// redone.
//
// **What is not passed through, and why.** A source whose content stream uses
// a filter this build cannot undo, or that is encrypted, or whose page has no
// content at all. The caller then draws the page the way `P1` always has —
// `QPdfDocument` renders it — and the export says so in its warnings. Falling
// back is better than writing a form that is wrong, and saying so is better
// than falling back quietly.
namespace Out {
namespace PassThrough {

/** One source file's pages, copied on demand. A publication with the same PDF
 *  placed on twelve pages copies it **once**: the cache is what makes that
 *  true, and it is per export because the object numbers it hands out belong
 *  to one writer. */
class Forms
{
public:
    explicit Forms(Pdf::Writer *writer) : m_writer(writer) {}

    /** The Form XObject for page @a page (one-based, as `PageObject::sourcePage`
     *  counts) of @a path, copying it if this is the first ask. Zero when the
     *  file cannot be passed through, with the reason in `reason()`. */
    Pdf::Ref form(const QString &path, int page);

    /** The size of the form's `/BBox`, in points — the source page's media box,
     *  which is what the caller scales the placed box against. Null for a page
     *  that could not be passed through. */
    QSizeF boxSize(const QString &path, int page);

    /** For a tagged export (JAN-1087): take the source's own marked content
     *  out of every form, so its MCIDs and artifacts do not end up nested
     *  inside ours. Optional content (`/OC` sequences) is kept, because
     *  taking it out would show layers the source hides. Before the first
     *  form(). */
    void setStripMarkedContent(bool on) { m_strip = on; }

    /** Why the last `form()` returned zero. Empty when it did not. */
    QString reason() const { return m_reason; }
    /** Every reason this export has given, each once, for the warnings. */
    QStringList reasons() const { return m_reasons; }

private:
    struct Source
    {
        std::shared_ptr<PdfIn::Document> document;
        QString error;
    };
    Source *open(const QString &path);
    /** @a value copied into the output, following references and copying each
     *  object once. */
    Pdf::Value copy(const PdfIn::Document &document, const PdfIn::Value &value,
                    QHash<int, Pdf::Ref> *done, int depth);

    Pdf::Writer *m_writer = nullptr;
    QHash<QString, Source> m_sources;
    /** path + '#' + page -> the form, and its box. */
    QHash<QString, Pdf::Ref> m_forms;
    QHash<QString, QSizeF> m_boxes;
    QString m_reason;
    QStringList m_reasons;
    bool m_strip = false;
};

/** @a content with its marked-content operators — `BMC`, `BDC`, `EMC`,
 *  `MP`, `DP` and their operands — taken out, except an `/OC` sequence's,
 *  which says what is shown rather than what it means. Strings, dictionaries,
 *  comments and inline images are stepped over, so a `BDC` inside a string
 *  is not mistaken for one. */
QByteArray stripMarkedContent(const QByteArray &content);

} // namespace PassThrough
} // namespace Out
