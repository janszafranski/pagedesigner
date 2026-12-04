#pragma once

#include "../doc/Publication.h"

#include <QString>
#include <QStringList>

// eBook publishing: EPUB, and the Kindle route (parity J; `X9` p. 118).
//
// A page-layout publication and an eBook disagree about something fundamental.
// A publication is a set of fixed pages, and an eBook is a river of text that
// a reader pours into whatever screen it has. There is no conversion between
// them that loses nothing, and pretending otherwise produces the kind of EPUB
// that is one enormous picture per page and unreadable on a phone.
//
// So this exporter is explicit about which of the two it is making:
//
//  - **Reflowable** (the default, and what `X9` means by eBook): the stories
//    in reading order become XHTML, the paragraph styles become CSS classes,
//    and the pictures come across at the size they were placed. The layout
//    does not survive; the writing does.
//  - **Fixed layout**: one XHTML per page with everything positioned
//    absolutely, which is EPUB 3's own `rendition:layout` of `pre-paginated`.
//    The layout survives; the reflowing does not.
//
// The Kindle route is the honest one too. Amazon's own tools take EPUB now —
// KindlePreviewer and Send to Kindle both do — so there is no second format
// to write, and `kindleAdvice()` is the sentence the dialog shows rather than
// a `.mobi` writer nobody at Amazon wants any more.
namespace Out {

enum class EpubLayout {
    /** Text that reflows. */
    Reflowable,
    /** Pages that do not. */
    FixedLayout,
};

QString epubLayoutToken(EpubLayout layout);
EpubLayout epubLayoutFromToken(const QString &token, bool *ok = nullptr);
QString epubLayoutName(EpubLayout layout);

struct EpubOptions
{
    EpubLayout layout = EpubLayout::Reflowable;

    QString title;
    QString author;
    QString language = QStringLiteral("en-GB");
    /** The book's identifier. Empty makes a `urn:uuid:` from the
     *  publication's own name and page count, so re-exporting the same book
     *  twice gives the same identifier rather than a new edition each time. */
    QString identifier;
    QString publisher;
    QString description;

    /** A cover made from page one. */
    bool cover = true;
    /** One XHTML per publication page, rather than one per story. Off joins a
     *  story that runs over several pages into one chapter, which is what a
     *  reflowable book wants. */
    bool chapterPerPage = false;
    /** The resolution the fixed-layout pages and the cover are rasterised at,
     *  and the cap on a placed picture's longest side. */
    int imageDpi = 150;
    /** Include a navigation document built from the headings. */
    bool contents = true;
};

struct EpubResult
{
    bool ok = false;
    QString error;
    QStringList warnings;
    QString file;
    int chapters = 0;
    int pictures = 0;
    int words = 0;
};

EpubResult exportEpub(const Doc::Publication *publication, const EpubOptions &options,
                      const QString &path);

/** What to tell the author about getting the book onto a Kindle. One
 *  sentence, shown under the Kindle button in the dialog. */
QString kindleAdvice();

} // namespace Out
