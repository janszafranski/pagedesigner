#pragma once

#include "../doc/Publication.h"

#include <QString>
#include <QVector>

// The preflight check (parity J, first line; `X9` p. 114).
//
// The Python PAGEdesigner has four checks. This has thirty-two, and the
// difference is the whole point of the line: a preflight that only reports
// overflowing text and missing pictures is a preflight you learn to ignore,
// and the job still comes back from the printer.
//
// Two decisions shape this file.
//
// **Every issue carries where it is, not what it says about where it is.** An
// Issue holds an object id and a page index, so the dialog's double-click is
// `MainWindow::goToObject(issue.objectId, issue.page)` and nothing has to
// parse a sentence to find the object. That is parity J's "each one clickable
// through to the object", and it is why `message` is free to be prose.
//
// **The thresholds are a profile, not constants.** "Low resolution" means 150
// dpi for a press and 96 for a laser printer, and 300% total ink is a warning
// on coated stock and an error on newsprint. The checks are the same; what
// counts as a failure is the job. `Profile::builtIn()` is the list the
// dialog's drop-down shows.
namespace Out {

enum class Severity {
    /** The job will come back wrong, or will not print. */
    Error,
    /** It will print, and it may not be what was meant. */
    Warning,
    /** Worth knowing before it goes out. Never blocks anything. */
    Info,
};

QString severityToken(Severity severity);
Severity severityFromToken(const QString &token, bool *ok = nullptr);
QString severityName(Severity severity);

/** The groups the dialog puts its tree under, in the order it shows them. */
QStringList categories();

/** One problem found, in one place.
 *
 *  `objectId` and `page` are the click-through. A publication-wide issue — a
 *  booklet whose page count is not a multiple of four — leaves both empty, and
 *  the dialog shows it at the top level with nothing to double-click. */
struct Issue
{
    /** The check that raised it: "picture.low-resolution". Stable, so a
     *  preference that switches a check off can name it, and so a test can
     *  assert on it without depending on the wording. */
    QString code;
    QString category;
    Severity severity = Severity::Warning;
    /** What is wrong, as one line. */
    QString message;
    /** What to do about it, or an empty string when there is nothing useful
     *  to add. The dialog shows it under the message. */
    QString detail;

    /** The object at fault, or empty. */
    QString objectId;
    /** Its page, zero-based, or −1 for an issue on a master page or on the
     *  publication as a whole. */
    int page = -1;
    /** The master it is on, when `page` is −1 because the object belongs to a
     *  master rather than to a page. */
    QString masterId;
    /** The object's name, so the dialog can say which object without going
     *  back to the publication. */
    QString objectName;

    /** How the dialog sorts within a category: page, then the object's
     *  position down the page. Set by the engine. */
    int order = 0;

    bool isAnchored() const { return !objectId.isEmpty(); }
};

/** What counts as a problem for this job.
 *
 *  Every threshold is the value at which the check *fires*, so raising one
 *  makes the check stricter and the comment beside each says which way round
 *  that is. */
struct Profile
{
    QString id;
    QString name;
    /** One line for the drop-down's tooltip. */
    QString what;

    /** A picture placed at fewer effective dots per inch than this is an
     *  error, and fewer than `pictureDpiWarning` is a warning. */
    double pictureDpiError = 96;
    double pictureDpiWarning = 150;
    /** More than this is wasted file size — the check that stops a 1200 dpi
     *  scan being sent to a press that images at 300. */
    double pictureDpiCeiling = 900;

    /** A line narrower than this may not survive the press. 0.25pt is the
     *  usual quarter-point rule. */
    double minimumLineWidth = 0.25;
    /** Type below this size is not reliably legible in print. */
    double minimumTextSize = 5.0;
    /** Type below this size set in more than one ink needs registration the
     *  press may not hold. */
    double richBlackTextSize = 12.0;

    /** Body text — any paragraph not in a heading style — smaller than this
     *  is hard to read for anyone with less than perfect sight (JAN-1087). */
    double minimumBodyTextSize = 9.0;
    /** Text against what is behind it below this contrast ratio fails WCAG
     *  2.x AA. Large text — 18pt, or 14pt bold — needs only 3:1. */
    double minimumContrast = 4.5;

    /** Total ink coverage above this — 1.0 per plate — is more ink than the
     *  stock takes. 3.0 is 300%. */
    double maximumInkCoverage = 3.0;

    /** How far inside the trim edge is still risky for text, in points. */
    double safeMargin = 9.0;
    /** An object that crosses the trim should reach at least this far past it,
     *  or the trim will show paper. Points; the publication's own bleed when
     *  it has one and this when it does not. */
    double minimumBleed = 3.0;

    /** Flag a colour that is not in the publication's primary space. Off for
     *  a screen job, where RGB is the point. */
    bool checkColourSpace = true;
    /** Flag spot inks. On for a four-colour job the printer has not been told
     *  about a fifth plate for. */
    bool flagSpotColours = false;
    /** Flag transparency and filter effects. On for the PDF/X profiles that
     *  cannot carry them (X-1 and X-1a), where they will be flattened. */
    bool flagTransparency = false;
    /** Flag a picture whose own colour space is not the job's. */
    bool checkPictureColourSpace = true;

    static Profile press();      //!< CMYK, 150 dpi, 300% ink — the default
    static Profile digital();    //!< a digital press or a good office printer
    static Profile newsprint();  //!< 240% ink, 170 dpi, no spots
    static Profile screen();     //!< RGB, no trim, no ink limit
    static Profile pdfX1a();     //!< as press, and transparency is an error
    /** The five, in the order the drop-down shows them. */
    static const QVector<Profile> &builtIn();
    /** The entry @a id names, or the press profile. */
    static Profile byId(const QString &id);
};

/** What the engine found. */
struct Report
{
    QVector<Issue> issues;
    /** The profile it was run against, so a saved report says what it meant. */
    QString profileId;
    /** How many checks ran. Not how many fired — a report of nothing from 32
     *  checks is worth more than one from four, and the dialog says so. */
    int checksRun = 0;

    int count(Severity severity) const;
    int errors() const { return count(Severity::Error); }
    int warnings() const { return count(Severity::Warning); }
    /** No errors. Warnings do not stop a job going out. */
    bool ok() const { return errors() == 0; }
    bool isEmpty() const { return issues.isEmpty(); }
    /** The categories that actually have issues, in `categories()` order. */
    QStringList usedCategories() const;
    QVector<Issue> inCategory(const QString &category) const;
    /** The issues on one page — what the preview's per-sheet warning reads. */
    QVector<Issue> onPage(int page) const;
    /** One line for the status bar: "3 errors, 11 warnings". */
    QString summary() const;
};

/** One check the engine runs, described. The dialog lists these so that a
 *  clean report still says what was looked for, and `tst_publish` asserts
 *  the list is the one the code implements — a check with no entry here, or an
 *  entry with no check, fails the test. */
struct Check
{
    QString code;
    QString category;
    Severity severity;
    /** What it looks for, as one line. */
    QString what;
};

/** The WCAG 2.x contrast ratio between two colours, 1…21. */
double contrastRatio(const QColor &a, const QColor &b);

/** Every check, in category order. */
const QVector<Check> &checks();
/** The entry for @a code, or nullptr. */
const Check *check(const QString &code);

/** Run the checks over @a publication.
 *
 *  @a only, when not empty, restricts the run to those codes — the dialog's
 *  category switches, and what makes a re-check after a fix cheap. */
Report run(const Doc::Publication *publication, const Profile &profile = Profile::press(),
           const QSet<QString> &only = {});

} // namespace Out
