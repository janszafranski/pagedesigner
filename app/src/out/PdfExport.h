#pragma once

#include "PdfDevice.h"
#include "PdfEncrypt.h"
#include "PrintJob.h"

#include <QString>
#include <QStringList>
#include <QVector>

// Publishing a PDF (parity J; `X9` p. 116, `X5` ch. 9).
//
// PdfDevice.h draws the pages. This file decides what *kind* of PDF they go
// into — which is nearly all of the user-visible difference between a file a
// printer accepts and one they send back.
//
// The five PDF/X profiles parity J names are not five settings; each is a
// published standard with its own rules, and the ones this writer has to obey
// are:
//
// | Profile | ISO | PDF | Colour | Transparency | Layers |
// | --- | --- | --- | --- | --- | --- |
// | X-1 / X-1a | 15930-1 / -4 | 1.3-1.4 | CMYK and spot only | **no** | no |
// | X-3 | 15930-3 / -6 | 1.3-1.4 | CMYK, spot, and managed RGB | **no** | no |
// | X-4 | 15930-7 | 1.6 | as X-3 | yes | yes |
// | X-5 | 15930-8 | 1.6 | as X-4 | yes | yes |
//
// All five need an OutputIntent naming the printing condition, with the
// destination profile embedded (X-5n/X-5pg may reference it externally, which
// is the whole of what X-5 adds for a file like ours). All five need a TrimBox
// on every page, XMP metadata that agrees with the Info dictionary, and no
// encryption.
//
// So the two profiles that cannot carry transparency get it flattened, and the
// writer *says so* rather than writing a file that claims a conformance it has
// not got. `Result::warnings` is that sentence.
namespace Out {

/** The profiles the Publish PDF dialog offers, in its order. */
enum class PdfProfile {
    /** An ordinary PDF: whatever the publication is, at screen resolution.
     *  No standard is claimed and none is met. */
    Standard,
    /** High quality for a printer who has not asked for PDF/X: CMYK, full
     *  resolution, bleed and marks if the job has them. */
    Press,
    /** Small, RGB, downsampled — a file to email. */
    Screen,
    /** Reading on a screen: RGB, bookmarks on, no marks and no bleed. */
    Ebook,
    X1,
    X1a,
    X3,
    X4,
    X5,
};

QString pdfProfileToken(PdfProfile profile);
PdfProfile pdfProfileFromToken(const QString &token, bool *ok = nullptr);
/** The name the drop-down shows. */
QString pdfProfileName(PdfProfile profile);
/** One line of what it is for. */
QString pdfProfileWhat(PdfProfile profile);
/** True for the five that are a published standard. */
bool isPdfX(PdfProfile profile);
/** The PDF version the profile is written at. */
QString pdfVersionFor(PdfProfile profile);
/** The ink the profile is written in. */
ColourModel colourModelFor(PdfProfile profile);
/** False for X-1, X-1a and X-3, which have to have transparency flattened. */
bool carriesTransparency(PdfProfile profile);
/** The `/GTS_PDFXVersion` string, or empty. */
QString pdfXVersion(PdfProfile profile);
/** The `/GTS_PDFXConformance` string, or empty — X-1a's "PDF/X-1a:2003" is in
 *  the version key and its conformance key is the letter. */
QString pdfXConformance(PdfProfile profile);
/** Every profile, in the dialog's order. */
const QVector<PdfProfile> &pdfProfiles();

/** A page transition, for the slideshow (`X5` ch. 9's "PDF slideshow"). */
enum class Transition {
    None,
    Split,
    Blinds,
    Box,
    Wipe,
    Dissolve,
    Glitter,
    Fade,
    Push,
    Cover,
    Uncover,
};

QString transitionToken(Transition transition);
Transition transitionFromToken(const QString &token, bool *ok = nullptr);
QString transitionName(Transition transition);

/** One bookmark. A flat list with levels rather than a tree, because that is
 *  what a contents list is and what the dialog's table shows; the writer
 *  builds the tree. */
struct Bookmark
{
    QString title;
    /** Zero-based page index in the **published** file. */
    int page = 0;
    /** 1 is a top-level bookmark. */
    int level = 1;
    /** Open with its children showing. */
    bool open = true;
};

/** Everything about the PDF that is not about which pages go in it — the page
 *  range, the imposition, the marks and the bleed are `Out::Job`'s, and the
 *  Publish PDF dialog edits both. */
struct PdfOptions
{
    PdfProfile profile = PdfProfile::Press;

    /** The destination profile for the OutputIntent: a path to an ICC file.
     *  Empty uses the built-in one and says so in the warnings. */
    QString outputIntentProfile;
    /** The printing condition's name — "ISO Coated v2 (ECI)", "US Web Coated
     *  (SWOP) v2". Empty takes the profile file's own name. */
    QString outputIntentName;
    /** The registry a named printing condition comes from. ICC's own registry
     *  is the usual answer and is the default. */
    QString outputIntentRegistry = QStringLiteral("http://www.color.org");

    /** The resolution the rasterised parts are made at. */
    int resolution = 300;
    /** Downsample placed pictures to this, or 0 to leave them alone. */
    int imageDownsampling = 0;
    /** JPEG quality for placed photographs, or 0 for lossless. */
    int jpegQuality = 0;

    /** Write a bookmark tree. */
    bool bookmarks = false;
    /** Take the bookmarks from the publication's headings, as the contents
     *  list does. Off uses `ownBookmarks`. */
    bool bookmarksFromHeadings = true;
    QVector<Bookmark> ownBookmarks;

    /** Open full screen and advance on a timer. */
    bool slideshow = false;
    double slideSeconds = 5.0;
    Transition transition = Transition::Fade;

    /** Write the form fields the objects carry as an AcroForm. */
    bool forms = true;
    /** Write a link annotation over every object with a `link`. */
    bool links = true;
    /** **Tagged PDF** (JAN-1087): a structure tree in reading order —
     *  headings from the paragraph styles, paragraphs, figures with their alt
     *  text, links and form fields — the document's language, and everything
     *  else marked as an artifact. On by default and off for the PDF/X
     *  profiles, which are for a press. */
    bool tagged = true;
    /** **PDF pass-through** (parity C, `docs/FORMATS.md` §5): a placed PDF
     *  written as the vector content it is rather than as a raster of it. On
     *  by default and ignored for the PDF/X profiles, which make claims about
     *  what is in the file that copied objects would not have been checked
     *  against. */
    bool passThrough = true;

    // --- the Info dictionary and the XMP ---------------------------------
    QString title;
    QString author;
    QString subject;
    QString keywords;

    /** One file per plate rather than one composite file, for a job going to
     *  an imagesetter as PDF. The plate's name is added to the file name. */
    bool separateFiles = false;

    /** A password to open the file and one to lift its restrictions
     *  (JAN-1088). Never saved anywhere: the dialog asks each time. Refused
     *  for the PDF/X profiles, which forbid encryption. */
    PdfSecurity security;

    /** The settings each profile implies, applied over @a base — what the
     *  dialog does when the profile drop-down changes. */
    static PdfOptions forProfile(PdfProfile profile, const PdfOptions &base = defaults());
    /** A default-constructed one, so forProfile() can have a default. */
    static PdfOptions defaults();
};

/** What happened. */
struct PdfResult
{
    bool ok = false;
    QString error;
    /** Things the author should know: transparency flattened, a profile that
     *  could not be found, a spot ink in a file that has no plate for it.
     *  Never a reason to stop; always a reason to say something. */
    QStringList warnings;
    /** The files written. More than one only when `separateFiles` is on. */
    QStringList files;
    int pages = 0;
    QStringList spotInks;
    /** The printing condition actually used. */
    QString outputIntent;
};

/** Write @a publication to @a path.
 *
 *  @a job decides which pages, how they are imposed, whether the bleed and
 *  the marks are included and whether the file is separated;
 *  @a options decides what kind of PDF it is. */
PdfResult publishPdf(const Doc::Publication *publication, const Job &job,
                     const PdfOptions &options, const QString &path,
                     const QStringList &selection = {});

/** The bookmarks @a publication's headings imply, using the same style-to-
 *  level mapping the contents list uses. What `bookmarksFromHeadings` writes
 *  and what the dialog shows before it writes them. */
QVector<Bookmark> headingBookmarks(const Doc::Publication *publication);

} // namespace Out
