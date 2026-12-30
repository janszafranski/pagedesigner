#include "Preflight.h"

#include "../colour/Pipeline.h"
#include "../content/Toc.h"
#include "../doc/Credits.h"
#include "../pic/ImageStore.h"
#include "../text/FontCatalogue.h"

#include <QHash>
#include <QSet>
#include <QtMath>

#include <algorithm>
#include <optional>

namespace Out {
namespace {

// The category names, once. They are keys as well as headings — Report sorts
// by them — so they live here rather than being spelled out at each use.
const QString kDocument = QStringLiteral("Document");
const QString kText = QStringLiteral("Text");
const QString kPictures = QStringLiteral("Pictures");
const QString kColour = QStringLiteral("Colour");
const QString kGeometry = QStringLiteral("Geometry");
const QString kOutput = QStringLiteral("Output");
const QString kAccessibility = QStringLiteral("Accessibility");

/** Where an object lives, so an Issue can be anchored without the collector
 *  passing three parameters to every check. */
struct Site
{
    const Doc::PageObject *object = nullptr;
    int page = -1;
    QString masterId;
};

/** The collector. Everything a check wants to say goes through add(), which
 *  is what guarantees each issue carries its site and that `checksRun` counts
 *  the checks rather than the findings. */
class Collector
{
public:
    Collector(const Doc::Publication *publication, const Profile &profile,
              const QSet<QString> &only)
        : m_publication(publication), m_profile(profile), m_only(only)
    {
    }

    /** True when @a code is to be run, and counts it as run. Called once per
     *  check, outside its loop — so a check that finds nothing is still
     *  counted, which is the number the dialog shows. */
    bool enabled(const QString &code)
    {
        if (!m_only.isEmpty() && !m_only.contains(code))
            return false;
        ++m_report.checksRun;
        return true;
    }

    void add(const QString &code, const QString &message, const QString &detail = {},
             const Site &site = {})
    {
        const Check *definition = check(code);
        Q_ASSERT_X(definition, "Out::Preflight", qPrintable(code));
        if (!definition)
            return;
        Issue issue;
        issue.code = code;
        issue.category = definition->category;
        issue.severity = definition->severity;
        issue.message = message;
        issue.detail = detail;
        issue.page = site.page;
        issue.masterId = site.masterId;
        if (site.object) {
            issue.objectId = site.object->id;
            issue.objectName = site.object->name.isEmpty()
                                   ? Doc::typeName(site.object->type)
                                   : site.object->name;
            // Down the page, then across — the order a person reads a proof in.
            issue.order = int(site.object->box.top()) * 4096 + int(site.object->box.left());
        }
        m_report.issues.append(issue);
    }

    /** As add(), but the severity is decided at the call site: the resolution
     *  check is an error below one threshold and a warning below another, and
     *  both are the same check. */
    void addAs(const QString &code, Severity severity, const QString &message,
               const QString &detail, const Site &site)
    {
        add(code, message, detail, site);
        if (!m_report.issues.isEmpty())
            m_report.issues.last().severity = severity;
    }

    Report take()
    {
        std::stable_sort(m_report.issues.begin(), m_report.issues.end(),
                         [](const Issue &a, const Issue &b) {
                             if (a.severity != b.severity)
                                 return a.severity < b.severity;
                             if (a.page != b.page)
                                 return a.page < b.page;
                             return a.order < b.order;
                         });
        return std::move(m_report);
    }

    const Doc::Publication *publication() const { return m_publication; }
    const Profile &profile() const { return m_profile; }

private:
    const Doc::Publication *m_publication;
    Profile m_profile;
    QSet<QString> m_only;
    Report m_report;
};

/** Every object in the publication with where it is, pages then masters.
 *  One sweep, because thirty-two checks walking the pages each is thirty-two
 *  walks of a hundred-page publication. */
QVector<Site> sites(const Doc::Publication *publication)
{
    QVector<Site> out;
    for (int p = 0; p < publication->pageCount(); ++p) {
        const Doc::Page &page = publication->page(p);
        for (const Doc::PageObject &o : page.objects)
            out.append({&o, p, QString()});
    }
    for (const Doc::Master &master : publication->masters()) {
        for (const Doc::PageObject &o : master.objects)
            out.append({&o, -1, master.id});
        for (const Doc::PageObject &o : master.rightObjects)
            out.append({&o, -1, master.id});
    }
    return out;
}

/** "page 4", or "the master Default" — how an issue names where it is when
 *  the message has to say so in words. */
QString whereOf(const Doc::Publication *publication, const Site &site)
{
    if (site.page >= 0)
        return QStringLiteral("page %1").arg(publication->pageNumberText(site.page));
    if (const Doc::Master *master = publication->master(site.masterId))
        return QStringLiteral("the master “%1”").arg(master->name);
    return QStringLiteral("the publication");
}

QString nameOf(const Doc::PageObject &o)
{
    return o.name.isEmpty() ? Doc::typeName(o.type).toLower() : o.name;
}

/** The page rectangle, and the bleed rectangle round it. */
QRectF pageRect(const Doc::Publication *publication)
{
    const Doc::PageSetup setup = publication->setup();
    return QRectF(0, 0, setup.width, setup.height);
}

QRectF bleedRect(const Doc::Publication *publication, const Profile &profile)
{
    const double bleed = publication->setup().bleed > 0 ? publication->setup().bleed
                                                        : profile.minimumBleed;
    return pageRect(publication).adjusted(-bleed, -bleed, bleed, bleed);
}

/** Every colour one object puts on the page, with the object it came from.
 *  PageObject::colours() already sweeps the fill, the line, the effects and
 *  the text style, so this is that plus the story runs a frame shows — which
 *  the object itself cannot see, because the words are not in it. */
QVector<Ink::Colour> coloursOf(const Doc::Publication *publication, const Doc::PageObject &o)
{
    QVector<Ink::Colour> out = o.colours();
    if (const Text::Story *story = publication->storyForFrame(o.id)) {
        const Text::StyleSheet &styles = publication->textStyles();
        for (const Text::Paragraph &paragraph : story->paragraphs) {
            for (const Text::Run &run : paragraph.runs) {
                const Text::ResolvedChar resolved = styles.resolve(*story, paragraph, run.format);
                out.append(resolved.colour);
                if (resolved.highlight.space != Ink::Space::None)
                    out.append(resolved.highlight);
            }
        }
    }
    return out;
}

/** True when @a colour is authored outside @a primary — the RGB-in-a-CMYK-job
 *  check. A spot ink, registration and a scheme slot are all deliberate and
 *  none of them is "the wrong space"; greyscale separates onto black and is
 *  right in either job. */
bool isForeignSpace(const Ink::Colour &colour, Ink::Space primary)
{
    switch (colour.space) {
    case Ink::Space::None:
    case Ink::Space::Spot:
    case Ink::Space::Registration:
    case Ink::Space::Scheme:
    case Ink::Space::Grey:
        return false;
    case Ink::Space::Rgb:
    case Ink::Space::Hsl:
        return primary == Ink::Space::Cmyk;
    case Ink::Space::Cmyk:
        return primary == Ink::Space::Rgb;
    }
    return false;
}

/** Whether the object is drawn at all: a hidden one, or one on a layer that is
 *  switched off, is not a press problem. */
bool isPrinted(const Doc::Publication *publication, const Site &site)
{
    const Doc::PageObject &o = *site.object;
    if (o.hidden)
        return false;
    if (site.page < 0)
        return true; // masters have no layers of their own
    const Doc::Page &page = publication->page(site.page);
    for (const Doc::Layer &layer : page.layers) {
        if (layer.id == o.layerId)
            return layer.visible && layer.printable;
    }
    return true;
}

double percent(double coverage)
{
    return qRound(coverage * 1000.0) / 10.0;
}

// ------------------------------------------------------------------- checks

void checkDocument(Collector &c)
{
    const Doc::Publication *publication = c.publication();
    const Doc::PageSetup setup = publication->setup();

    if (c.enabled(QStringLiteral("document.no-pages"))) {
        if (publication->pageCount() == 0)
            c.add(QStringLiteral("document.no-pages"),
                  QStringLiteral("The publication has no pages."));
    }

    if (c.enabled(QStringLiteral("document.booklet-page-count"))) {
        const bool stitched = setup.imposition == Doc::Impose::Mode::SideFoldBooklet
                              || setup.imposition == Doc::Impose::Mode::TopFoldBooklet;
        if (stitched && publication->pageCount() % 4 != 0) {
            const int padded = Doc::Impose::paddedBookletPages(publication->pageCount());
            c.add(QStringLiteral("document.booklet-page-count"),
                  QStringLiteral("A saddle-stitched booklet prints in fours; this one has "
                                 "%1 pages.")
                      .arg(publication->pageCount()),
                  QStringLiteral("%1 pages will be printed, so %2 will come out blank. Add "
                                 "or remove pages to make a multiple of four.")
                      .arg(padded)
                      .arg(padded - publication->pageCount()));
        }
    }

    if (c.enabled(QStringLiteral("document.no-bleed"))) {
        if (setup.bleed <= 0) {
            // Only worth saying when something actually runs off the page.
            bool runsOff = false;
            const QRectF page = pageRect(publication);
            for (const Site &site : sites(publication)) {
                if (!isPrinted(publication, site))
                    continue;
                const QRectF bounds = site.object->bounds();
                if (bounds.intersects(page) && !page.contains(bounds)) {
                    runsOff = true;
                    break;
                }
            }
            if (runsOff)
                c.add(QStringLiteral("document.no-bleed"),
                      QStringLiteral("Objects run off the page and no bleed is set up."),
                      QStringLiteral("Set a bleed in Publication Setup — 3pt is usual — so "
                                     "the trim cuts through ink rather than beside it."));
        }
    }

    if (c.enabled(QStringLiteral("document.blank-page"))) {
        for (int p = 0; p < publication->pageCount(); ++p) {
            if (!publication->page(p).objects.isEmpty())
                continue;
            if (!publication->masterObjectsForPage(p).isEmpty())
                continue;
            Site site;
            site.page = p;
            c.add(QStringLiteral("document.blank-page"),
                  QStringLiteral("Page %1 is blank.").arg(publication->pageNumberText(p)),
                  QStringLiteral("Deliberate in a booklet; worth a look anywhere else."),
                  site);
        }
    }

    if (c.enabled(QStringLiteral("document.non-printing-layer"))) {
        for (int p = 0; p < publication->pageCount(); ++p) {
            const Doc::Page &page = publication->page(p);
            for (const Doc::Layer &layer : page.layers) {
                if (layer.printable && layer.visible)
                    continue;
                int count = 0;
                for (const Doc::PageObject &o : page.objects)
                    if (o.layerId == layer.id)
                        ++count;
                if (count == 0)
                    continue;
                Site site;
                site.page = p;
                c.add(QStringLiteral("document.non-printing-layer"),
                      QStringLiteral("%1 object%2 on page %3 %4 on the layer “%5”, which "
                                     "will not print.")
                          .arg(count)
                          .arg(count == 1 ? QString() : QStringLiteral("s"))
                          .arg(publication->pageNumberText(p))
                          .arg(count == 1 ? QStringLiteral("is") : QStringLiteral("are"))
                          .arg(layer.name),
                      QString(), site);
            }
        }
    }

    if (c.enabled(QStringLiteral("document.merge-no-data"))) {
        const QStringList fields = publication->mergeFieldsUsed();
        if (!fields.isEmpty() && publication->mergeData().records.isEmpty())
            c.add(QStringLiteral("document.merge-no-data"),
                  QStringLiteral("%1 merge field%2 used and no merge data attached.")
                      .arg(fields.size())
                      .arg(fields.size() == 1 ? QString() : QStringLiteral("s")),
                  QStringLiteral("The fields will print as their own names. Attach a data "
                                 "source in Tools ▸ Mail and Photo Merge."));
    }

    if (c.enabled(QStringLiteral("document.merge-missing-field"))) {
        const Content::MergeData &data = publication->mergeData();
        if (!data.records.isEmpty()) {
            for (const QString &field : publication->mergeFieldsUsed()) {
                if (data.fields.contains(field, Qt::CaseInsensitive))
                    continue;
                c.add(QStringLiteral("document.merge-missing-field"),
                      QStringLiteral("The merge field “%1” is not in the data source.")
                          .arg(field));
            }
        }
    }
}

void checkText(Collector &c)
{
    const Doc::Publication *publication = c.publication();
    const Profile &profile = c.profile();
    const QVector<Site> all = sites(publication);

    if (c.enabled(QStringLiteral("text.overflow"))) {
        for (const QString &storyId : publication->storyIds()) {
            if (!publication->storyOverflows(storyId))
                continue;
            const Text::Story *story = publication->story(storyId);
            if (!story || story->frames.isEmpty())
                continue;
            // The last frame of the chain is where the text stops fitting, and
            // it is the one the user has to make bigger or link onwards.
            const QString lastFrame = story->frames.last();
            Site site;
            for (const Site &candidate : all) {
                if (candidate.object->id == lastFrame) {
                    site = candidate;
                    break;
                }
            }
            if (!site.object)
                continue;
            c.add(QStringLiteral("text.overflow"),
                  QStringLiteral("Text overflows the frame on %1.")
                      .arg(whereOf(publication, site)),
                  QStringLiteral("Enlarge the frame, link it to another, or use Autofit."),
                  site);
        }
    }

    if (c.enabled(QStringLiteral("text.empty-frame"))) {
        for (const Site &site : all) {
            const Doc::PageObject &o = *site.object;
            if (!Doc::isTextual(o.type) || o.field != Doc::Field::None)
                continue;
            const Text::Story *story = publication->storyForFrame(o.id);
            const bool empty = (!story || story->isEmpty()) && o.text.isEmpty();
            if (empty)
                c.add(QStringLiteral("text.empty-frame"),
                      QStringLiteral("The text frame on %1 is empty.")
                          .arg(whereOf(publication, site)),
                      QString(), site);
        }
    }

    if (c.enabled(QStringLiteral("text.tiny-type"))) {
        for (const Site &site : all) {
            if (!isPrinted(publication, site))
                continue;
            const Doc::PageObject &o = *site.object;
            double smallest = 0;
            if (const Text::Story *story = publication->storyForFrame(o.id)) {
                const Text::StyleSheet &styles = publication->textStyles();
                for (const Text::Paragraph &paragraph : story->paragraphs) {
                    if (paragraph.text.isEmpty())
                        continue;
                    for (const Text::Run &run : paragraph.runs) {
                        const double size =
                            styles.resolve(*story, paragraph, run.format).size
                            * story->fitScale / 100.0;
                        if (smallest == 0 || size < smallest)
                            smallest = size;
                    }
                }
            } else if (Doc::isTextual(o.type) && !o.text.isEmpty()) {
                smallest = o.style.size;
            }
            if (smallest > 0 && smallest < profile.minimumTextSize)
                c.add(QStringLiteral("text.tiny-type"),
                      QStringLiteral("Type as small as %1pt on %2.")
                          .arg(smallest, 0, 'f', 1)
                          .arg(whereOf(publication, site)),
                      QStringLiteral("Below %1pt it will not read in print.")
                          .arg(profile.minimumTextSize, 0, 'f', 1),
                      site);
        }
    }

    if (c.enabled(QStringLiteral("text.missing-font"))) {
        const QHash<QString, QString> substitutions =
            Text::FontCatalogue::substitutions(publication->fontsUsed());
        for (auto it = substitutions.constBegin(); it != substitutions.constEnd(); ++it) {
            c.add(QStringLiteral("text.missing-font"),
                  QStringLiteral("The font “%1” is not installed.").arg(it.key()),
                  QStringLiteral("It will be set in %1 instead, and the line breaks will "
                                 "not be the ones you laid out.")
                      .arg(it.value()));
        }
    }

    if (c.enabled(QStringLiteral("text.inside-safe-margin"))) {
        const QRectF page = pageRect(publication);
        const QRectF safe = page.adjusted(profile.safeMargin, profile.safeMargin,
                                          -profile.safeMargin, -profile.safeMargin);
        if (safe.isValid()) {
            for (const Site &site : all) {
                if (site.page < 0 || !isPrinted(publication, site))
                    continue;
                const Doc::PageObject &o = *site.object;
                if (!Doc::isTextual(o.type))
                    continue;
                const Text::Story *story = publication->storyForFrame(o.id);
                if ((!story || story->isEmpty()) && o.text.isEmpty())
                    continue;
                const QRectF bounds = o.bounds();
                if (!bounds.intersects(page) || safe.contains(bounds))
                    continue;
                c.add(QStringLiteral("text.inside-safe-margin"),
                      QStringLiteral("Text on %1 comes within %2pt of the trim.")
                          .arg(whereOf(publication, site))
                          .arg(profile.safeMargin, 0, 'f', 1),
                      QStringLiteral("Trimming is accurate to about a point; text this "
                                     "close to the edge may be cut."),
                      site);
            }
        }
    }

    if (c.enabled(QStringLiteral("text.generated-stale"))) {
        for (const Site &site : all) {
            const Doc::PageObject &o = *site.object;
            if (o.generated == Doc::PageObject::Generated::None)
                continue;
            const Text::Story *story = publication->storyForFrame(o.id);
            if (!story || story->isEmpty())
                c.add(QStringLiteral("text.generated-stale"),
                      QStringLiteral("The %1 on %2 has not been built.")
                          .arg(o.generated == Doc::PageObject::Generated::Contents
                                   ? QStringLiteral("contents list")
                                   : QStringLiteral("index"))
                          .arg(whereOf(publication, site)),
                      QStringLiteral("Run Tools ▸ Update Contents and Index."), site);
        }
    }
}

void checkPictures(Collector &c)
{
    const Doc::Publication *publication = c.publication();
    const Profile &profile = c.profile();
    const QVector<Doc::Publication::PictureUse> report = publication->pictureReport();

    // The report is keyed by object id; the sites sweep gives the object back
    // so an issue can be anchored and named.
    QHash<QString, Site> byId;
    for (const Site &site : sites(publication))
        byId.insert(site.object->id, site);

    const bool missing = c.enabled(QStringLiteral("picture.missing"));
    const bool outOfDate = c.enabled(QStringLiteral("picture.out-of-date"));
    const bool empty = c.enabled(QStringLiteral("picture.empty-frame"));
    const bool resolution = c.enabled(QStringLiteral("picture.low-resolution"));
    const bool ceiling = c.enabled(QStringLiteral("picture.excessive-resolution"));
    const bool rgb = c.enabled(QStringLiteral("picture.colour-space"));
    const bool transparency = c.enabled(QStringLiteral("picture.transparency"));
    const bool unreadable = c.enabled(QStringLiteral("picture.unreadable-format"));

    for (const Doc::Publication::PictureUse &use : report) {
        const Site site = byId.value(use.objectId);
        if (!site.object)
            continue;
        if (!isPrinted(publication, site))
            continue;
        const QString where = whereOf(publication, site);

        if (missing && use.missing)
            c.add(QStringLiteral("picture.missing"),
                  QStringLiteral("The picture “%1” on %2 is not where it was linked from.")
                      .arg(use.name, where),
                  QStringLiteral("%1 — relink it in the Images panel, or embed it.")
                      .arg(use.source),
                  site);

        if (outOfDate && use.outOfDate)
            c.add(QStringLiteral("picture.out-of-date"),
                  QStringLiteral("The linked picture “%1” on %2 has changed on disk.")
                      .arg(use.name, where),
                  QStringLiteral("Use Images ▸ Update to take the new version."), site);

        if (empty && use.empty)
            c.add(QStringLiteral("picture.empty-frame"),
                  QStringLiteral("The picture frame on %1 is empty.").arg(where),
                  QStringLiteral("It will print as a frame with nothing in it."), site);

        if (unreadable && !use.missing && !use.empty && !use.embedded
            && !Pic::canRead(use.source)) {
            c.add(QStringLiteral("picture.unreadable-format"),
                  QStringLiteral("Nothing on this machine reads “%1”.").arg(use.name),
                  Pic::missingMessage(), site);
        }

        if (resolution && use.dpi > 0 && !use.missing && !use.empty) {
            if (use.dpi < profile.pictureDpiError)
                c.addAs(QStringLiteral("picture.low-resolution"), Severity::Error,
                        QStringLiteral("“%1” on %2 is placed at %3 dpi.")
                            .arg(use.name, where)
                            .arg(use.dpi, 0, 'f', 0),
                        QStringLiteral("Below %1 dpi it will print visibly soft. The "
                                       "picture is %2×%3 pixels.")
                            .arg(profile.pictureDpiError, 0, 'f', 0)
                            .arg(use.pixels.width())
                            .arg(use.pixels.height()),
                        site);
            else if (use.dpi < profile.pictureDpiWarning)
                c.addAs(QStringLiteral("picture.low-resolution"), Severity::Warning,
                        QStringLiteral("“%1” on %2 is placed at %3 dpi.")
                            .arg(use.name, where)
                            .arg(use.dpi, 0, 'f', 0),
                        QStringLiteral("%1 dpi is the figure this profile wants for press "
                                       "work.")
                            .arg(profile.pictureDpiWarning, 0, 'f', 0),
                        site);
        }

        if (ceiling && use.dpi > profile.pictureDpiCeiling)
            c.add(QStringLiteral("picture.excessive-resolution"),
                  QStringLiteral("“%1” on %2 is placed at %3 dpi.")
                      .arg(use.name, where)
                      .arg(use.dpi, 0, 'f', 0),
                  QStringLiteral("More than %1 dpi is detail no press can image. It only "
                                 "makes the file bigger.")
                      .arg(profile.pictureDpiCeiling, 0, 'f', 0),
                  site);

        const bool wantsPixels = (rgb && profile.checkPictureColourSpace) || transparency;
        if (wantsPixels && !use.missing && !use.empty) {
            // Decoded down to a thumbnail: the two questions being asked —
            // which colour space, and is there an alpha channel — are answered
            // by the format of the decoded image and not by its size, and a
            // preflight over a hundred-page publication must not decode a
            // hundred full-resolution photographs to find that out.
            const Pic::Bits bits =
                use.embedded && use.source.startsWith(QLatin1String("asset:"))
                    ? Pic::readDataUri(publication->asset(use.source.mid(6)), QSize(64, 64))
                    : Pic::read(use.source, site.object->sourcePage, QSize(64, 64));
            if (!bits.isNull()) {
                if (rgb && profile.checkPictureColourSpace
                    && publication->colourManagement().primary == Ink::Space::Cmyk
                    && !bits.image.isGrayscale()
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
                    && bits.image.format() != QImage::Format_CMYK8888
#endif
                )
                    c.add(QStringLiteral("picture.colour-space"),
                          QStringLiteral("“%1” on %2 is an RGB picture in a CMYK job.")
                              .arg(use.name, where),
                          QStringLiteral("It will be converted on output. Convert it "
                                         "yourself if the colour matters."),
                          site);
                if (transparency && bits.image.hasAlphaChannel())
                    c.add(QStringLiteral("picture.transparency"),
                          QStringLiteral("“%1” on %2 carries transparency.")
                              .arg(use.name, where),
                          QStringLiteral("This profile cannot carry it, so it will be "
                                         "flattened against the page."),
                          site);
            }
        }
    }
}

void checkColour(Collector &c)
{
    const Doc::Publication *publication = c.publication();
    const Profile &profile = c.profile();
    const Ink::Context context = publication->inkContext();
    const Ink::Space primary = publication->colourManagement().primary;
    const QVector<Site> all = sites(publication);

    const bool space = c.enabled(QStringLiteral("colour.foreign-space"));
    const bool spots = c.enabled(QStringLiteral("colour.spot-ink"));
    const bool coverage = c.enabled(QStringLiteral("colour.ink-coverage"));
    const bool registration = c.enabled(QStringLiteral("colour.registration-artwork"));
    const bool undefinedInk = c.enabled(QStringLiteral("colour.undefined-ink"));
    const bool richBlack = c.enabled(QStringLiteral("colour.rich-black-text"));
    const bool overprintWhite = c.enabled(QStringLiteral("colour.overprint-paper"));
    const bool overprintGradient = c.enabled(QStringLiteral("colour.overprint-gradient"));
    const bool schemeSlot = c.enabled(QStringLiteral("colour.unset-scheme-slot"));

    QSet<QString> reportedSpots;
    QSet<QString> reportedUndefined;

    for (const Site &site : all) {
        if (!isPrinted(publication, site))
            continue;
        const Doc::PageObject &o = *site.object;
        const QString where = whereOf(publication, site);

        for (const Ink::Colour &colour : coloursOf(publication, o)) {
            if (space && profile.checkColourSpace && isForeignSpace(colour, primary))
                c.add(QStringLiteral("colour.foreign-space"),
                      QStringLiteral("The %1 on %2 uses a %3 colour in a %4 job.")
                          .arg(nameOf(o), where, Ink::spaceName(colour.space),
                               Ink::spaceName(primary)),
                      QStringLiteral("It will be converted on output, which may not give "
                                     "the colour you chose."),
                      site);

            if (colour.space == Ink::Space::Spot) {
                if (spots && profile.flagSpotColours && !reportedSpots.contains(colour.spot)) {
                    reportedSpots.insert(colour.spot);
                    c.add(QStringLiteral("colour.spot-ink"),
                          QStringLiteral("The spot ink “%1” needs a plate of its own.")
                              .arg(colour.spot),
                          QStringLiteral("This profile expects process colour only. "
                                         "Convert the ink, or tell the printer about the "
                                         "extra plate."),
                          site);
                }
                if (undefinedInk && !reportedUndefined.contains(colour.spot)
                    && !publication->palette().ink(colour.spot)) {
                    reportedUndefined.insert(colour.spot);
                    c.add(QStringLiteral("colour.undefined-ink"),
                          QStringLiteral("The ink “%1” is used but not defined in the "
                                         "publication palette.")
                              .arg(colour.spot),
                          QStringLiteral("It will print as a neutral grey. Define it in "
                                         "the Swatches panel."),
                          site);
                }
            }

            if (schemeSlot && colour.space == Ink::Space::Scheme
                && (colour.slot < 1 || colour.slot > 5))
                c.add(QStringLiteral("colour.unset-scheme-slot"),
                      QStringLiteral("The %1 on %2 refers to scheme slot %3, which does "
                                     "not exist.")
                          .arg(nameOf(o), where)
                          .arg(colour.slot),
                      QString(), site);

            if (registration && colour.space == Ink::Space::Registration)
                c.add(QStringLiteral("colour.registration-artwork"),
                      QStringLiteral("The %1 on %2 is filled with registration colour.")
                          .arg(nameOf(o), where),
                      QStringLiteral("Registration prints at 100% on every plate. It is "
                                     "for crop marks, not for artwork."),
                      site);

            if (coverage) {
                const Ink::Separation separation = Ink::separate(colour, context);
                const double total = separation.totalCoverage();
                if (total > profile.maximumInkCoverage)
                    c.add(QStringLiteral("colour.ink-coverage"),
                          QStringLiteral("The %1 on %2 lays down %3% ink.")
                              .arg(nameOf(o), where)
                              .arg(percent(total), 0, 'f', 1),
                          QStringLiteral("This profile's limit is %1%. More ink than that "
                                         "will not dry.")
                              .arg(percent(profile.maximumInkCoverage), 0, 'f', 0),
                          site);
            }
        }

        if (overprintGradient && Ink::isGradient(o.fill.type)) {
            for (const Ink::Stop &stop : o.fill.stops) {
                if (stop.colour.space != Ink::Space::Spot)
                    continue;
                const Ink::Spot *ink = publication->palette().ink(stop.colour.spot);
                if (!ink || !ink->overprint)
                    continue;
                c.add(QStringLiteral("colour.overprint-gradient"),
                      QStringLiteral("The %1 on %2 grades an overprinting ink.")
                          .arg(nameOf(o), where),
                      QStringLiteral("An overprinting gradient is unpredictable on press. "
                                     "Ask the printer before relying on it."),
                      site);
                break;
            }
        }

        if (overprintWhite && o.fill.type == Ink::FillType::Solid) {
            const Ink::Colour fill = Ink::resolve(o.fill.colour(), context);
            const Ink::Separation separation = Ink::separate(fill, context);
            bool overprints = false;
            for (const auto &pair : separation.spots) {
                const Ink::Spot *ink = publication->palette().ink(pair.first);
                if (ink && ink->overprint)
                    overprints = true;
            }
            if (overprints && separation.isBlank())
                c.add(QStringLiteral("colour.overprint-paper"),
                      QStringLiteral("The %1 on %2 overprints with no ink in it.")
                          .arg(nameOf(o), where),
                      QStringLiteral("An overprinting object that puts down nothing "
                                     "disappears. Knock it out instead."),
                      site);
        }

        if (richBlack) {
            if (const Text::Story *story = publication->storyForFrame(o.id)) {
                const Text::StyleSheet &styles = publication->textStyles();
                bool flagged = false;
                for (const Text::Paragraph &paragraph : story->paragraphs) {
                    if (flagged || paragraph.text.trimmed().isEmpty())
                        continue;
                    for (const Text::Run &run : paragraph.runs) {
                        const Text::ResolvedChar resolved =
                            styles.resolve(*story, paragraph, run.format);
                        if (resolved.size >= profile.richBlackTextSize)
                            continue;
                        const Ink::Separation separation =
                            Ink::separate(resolved.colour, context);
                        int plates = 0;
                        for (double channel : separation.process)
                            if (channel > 0.01)
                                ++plates;
                        plates += separation.spots.size();
                        if (plates > 1 && separation.process[3] > 0.5) {
                            c.add(QStringLiteral("colour.rich-black-text"),
                                  QStringLiteral("Type below %1pt on %2 is set in a black "
                                                 "made of %3 inks.")
                                      .arg(profile.richBlackTextSize, 0, 'f', 0)
                                      .arg(where)
                                      .arg(plates),
                                  QStringLiteral("Small type in rich black shows every "
                                                 "registration error. Set it in black "
                                                 "alone."),
                                  site);
                            flagged = true;
                            break;
                        }
                    }
                }
            }
        }
    }
}

void checkGeometry(Collector &c)
{
    const Doc::Publication *publication = c.publication();
    const Profile &profile = c.profile();
    const QRectF page = pageRect(publication);
    const QRectF bleed = bleedRect(publication, profile);
    const QRectF margins = publication->setup().marginRect();

    const bool offPage = c.enabled(QStringLiteral("geometry.off-page"));
    const bool shortBleed = c.enabled(QStringLiteral("geometry.short-bleed"));
    const bool inBleed = c.enabled(QStringLiteral("geometry.in-bleed-only"));
    const bool hairline = c.enabled(QStringLiteral("geometry.hairline"));
    const bool zeroSize = c.enabled(QStringLiteral("geometry.zero-size"));
    const bool outsideMargins = c.enabled(QStringLiteral("geometry.outside-margins"));
    const bool hidden = c.enabled(QStringLiteral("geometry.hidden-object"));
    const bool emptyShape = c.enabled(QStringLiteral("geometry.invisible-object"));

    for (const Site &site : sites(publication)) {
        const Doc::PageObject &o = *site.object;
        const QString where = whereOf(publication, site);

        if (hidden && o.hidden) {
            c.add(QStringLiteral("geometry.hidden-object"),
                  QStringLiteral("The %1 on %2 is hidden and will not print.")
                      .arg(nameOf(o), where),
                  QString(), site);
            continue;
        }
        if (!isPrinted(publication, site))
            continue;

        const QRectF bounds = o.bounds();

        if (zeroSize && (bounds.width() <= 0.01 || bounds.height() <= 0.01)) {
            c.add(QStringLiteral("geometry.zero-size"),
                  QStringLiteral("The %1 on %2 has no size.").arg(nameOf(o), where),
                  QStringLiteral("An object %1pt by %2pt cannot be seen or selected on the "
                                 "page.")
                      .arg(bounds.width(), 0, 'f', 2)
                      .arg(bounds.height(), 0, 'f', 2),
                  site);
            continue;
        }

        if (offPage && !bounds.intersects(bleed))
            c.add(QStringLiteral("geometry.off-page"),
                  QStringLiteral("The %1 is off %2 altogether.").arg(nameOf(o), where),
                  QStringLiteral("It will not print. Delete it, or bring it onto the "
                                 "page."),
                  site);
        else if (inBleed && !bounds.intersects(page))
            c.add(QStringLiteral("geometry.in-bleed-only"),
                  QStringLiteral("The %1 on %2 is entirely in the bleed.")
                      .arg(nameOf(o), where),
                  QStringLiteral("Everything in the bleed is trimmed off, so none of it "
                                 "will be on the finished piece."),
                  site);
        else if (shortBleed && bounds.intersects(page) && !page.contains(bounds)) {
            // It crosses the trim. Does it reach the bleed on the side it
            // crosses? A picture stopping a point past the trim is the single
            // commonest reason a job comes back with a white hairline.
            const double needed = publication->setup().bleed > 0 ? publication->setup().bleed
                                                                 : profile.minimumBleed;
            QStringList sides;
            if (bounds.left() < page.left() && bounds.left() > page.left() - needed)
                sides << QStringLiteral("left");
            if (bounds.top() < page.top() && bounds.top() > page.top() - needed)
                sides << QStringLiteral("top");
            if (bounds.right() > page.right() && bounds.right() < page.right() + needed)
                sides << QStringLiteral("right");
            if (bounds.bottom() > page.bottom() && bounds.bottom() < page.bottom() + needed)
                sides << QStringLiteral("bottom");
            if (!sides.isEmpty())
                c.add(QStringLiteral("geometry.short-bleed"),
                      QStringLiteral("The %1 on %2 crosses the trim but stops short of the "
                                     "bleed on the %3.")
                          .arg(nameOf(o), where, sides.join(QStringLiteral(" and "))),
                      QStringLiteral("Extend it to %1pt past the trim, or the cut will "
                                     "leave a white edge.")
                          .arg(needed, 0, 'f', 1),
                      site);
        }

        if (outsideMargins && site.page >= 0 && margins.isValid()
            && bounds.intersects(page) && !margins.contains(bounds)
            && page.contains(bounds))
            c.add(QStringLiteral("geometry.outside-margins"),
                  QStringLiteral("The %1 on %2 is outside the margins.")
                      .arg(nameOf(o), where),
                  QString(), site);

        if (hairline && o.line.isSet() && !o.line.hairline
            && o.line.width < profile.minimumLineWidth)
            c.add(QStringLiteral("geometry.hairline"),
                  QStringLiteral("The %1 on %2 has a %3pt line.")
                      .arg(nameOf(o), where)
                      .arg(o.line.width, 0, 'f', 2),
                  QStringLiteral("A line below %1pt may not survive the press. Use the "
                                 "Hairline setting if that is what you want.")
                      .arg(profile.minimumLineWidth, 0, 'f', 2),
                  site);

        if (emptyShape && !o.fill.isSet() && !o.line.isSet() && !o.effects.isActive()
            && !Doc::isTextual(o.type) && o.type != Doc::ObjectType::Picture
            && o.type != Doc::ObjectType::Pdf && o.type != Doc::ObjectType::QrCode
            && !o.hasTable() && o.type != Doc::ObjectType::Chart
            && o.type != Doc::ObjectType::Connector)
            c.add(QStringLiteral("geometry.invisible-object"),
                  QStringLiteral("The %1 on %2 has no fill and no line.")
                      .arg(nameOf(o), where),
                  QStringLiteral("Nothing will be printed where it is."), site);
    }
}

void checkOutput(Collector &c)
{
    const Doc::Publication *publication = c.publication();
    const Profile &profile = c.profile();

    const bool transparency = c.enabled(QStringLiteral("output.transparency"));
    const bool effects = c.enabled(QStringLiteral("output.filter-effects"));
    const bool blend = c.enabled(QStringLiteral("output.blend-mode"));
    const bool unmanaged = c.enabled(QStringLiteral("output.unmanaged-colour"));
    const bool linked = c.enabled(QStringLiteral("output.linked-pictures"));

    if (unmanaged && publication->colourManagement().primary == Ink::Space::Cmyk
        && !publication->colourManagement().enabled)
        c.add(QStringLiteral("output.unmanaged-colour"),
              QStringLiteral("This is a CMYK job with colour management switched off."),
              QStringLiteral("The textbook conversions will be used instead of the "
                             "printer's profile. Turn it on in Publication Setup ▸ "
                             "Intent."));

    if (linked) {
        int count = 0;
        for (const Doc::Publication::PictureUse &use : publication->pictureReport())
            if (!use.embedded && !use.empty && !use.missing)
                ++count;
        if (count > 0)
            c.add(QStringLiteral("output.linked-pictures"),
                  QStringLiteral("%1 picture%2 linked rather than embedded.")
                      .arg(count)
                      .arg(count == 1 ? QString() : QStringLiteral("s")),
                  QStringLiteral("Use File ▸ Collect for Output to gather them beside the "
                                 "publication before sending it anywhere."));
    }

    if (!transparency && !effects && !blend)
        return;

    for (const Site &site : sites(publication)) {
        if (!isPrinted(publication, site))
            continue;
        const Doc::PageObject &o = *site.object;
        const QString where = whereOf(publication, site);

        if (transparency && profile.flagTransparency
            && (o.transparency.isSet() || o.opacity < 1.0))
            c.add(QStringLiteral("output.transparency"),
                  QStringLiteral("The %1 on %2 is transparent.").arg(nameOf(o), where),
                  QStringLiteral("This output profile cannot carry transparency, so it "
                                 "will be flattened against what is behind it."),
                  site);

        if (effects && profile.flagTransparency && o.effects.isActive())
            c.add(QStringLiteral("output.filter-effects"),
                  QStringLiteral("The %1 on %2 has filter effects.").arg(nameOf(o), where),
                  QStringLiteral("Shadows, glows and feathers are transparency. They will "
                                 "be rasterised for this profile."),
                  site);

        if (blend && o.transparency.blend != Ink::BlendMode::Normal)
            c.add(QStringLiteral("output.blend-mode"),
                  QStringLiteral("The %1 on %2 uses the %3 blend mode.")
                      .arg(nameOf(o), where, Ink::blendModeName(o.transparency.blend)),
                  QStringLiteral("Blend modes are worked out in the output colour space. "
                                 "Proof it before the run."),
                  site);
    }
}

/** What is behind @a site's text: the frame's own solid fill, else the first
 *  solid-filled object under the frame's centre, else the paper. Empty when
 *  what is behind it is a picture or a gradient, where one colour cannot be
 *  measured and guessing would be worse than saying nothing. */
std::optional<QColor> backgroundOf(const Doc::Publication *publication, const Site &site,
                                   const Ink::Context &ink)
{
    const auto solid = [&](const Doc::PageObject &o) -> std::optional<QColor> {
        if (o.fill.type != Ink::FillType::Solid || o.opacity < 0.99
            || o.transparency.isSet())
            return std::nullopt;
        const QColor colour = Ink::display(o.fill.colour(), ink);
        if (!colour.isValid() || colour.alphaF() < 0.99)
            return std::nullopt;
        return colour;
    };
    const Doc::PageObject &frame = *site.object;
    if (frame.fill.isSet())
        return solid(frame);

    QVector<Doc::PageObject> below;
    if (site.page >= 0) {
        below = publication->masterObjectsForPage(site.page);
        below += publication->objectsInPaintOrder(site.page);
    } else if (const Doc::Master *master = publication->master(site.masterId)) {
        below = master->objects;
    }
    int at = -1;
    for (int i = 0; i < below.size(); ++i)
        if (below.at(i).id == frame.id)
            at = i;
    const QPointF centre = frame.bounds().center();
    for (int i = at - 1; i >= 0; --i) {
        const Doc::PageObject &o = below.at(i);
        if (o.hidden || !o.contains(centre))
            continue;
        switch (o.type) {
        case Doc::ObjectType::Picture:
        case Doc::ObjectType::Pdf:
        case Doc::ObjectType::Chart:
        case Doc::ObjectType::QrCode:
            return std::nullopt;
        default:
            break;
        }
        if (o.fill.isNone())
            continue; // a line, or a frame with no fill: see through it
        return solid(o);
    }
    return QColor(Qt::white);
}

/** A photo or icon from Assets ▸ Online whose licence asks to be credited
 *  where it is used, and is not (JAN-1097). Once per work: the same photo
 *  placed on three pages wants one credit, so it is one issue, anchored on
 *  the first. */
void checkCredits(Collector &c)
{
    if (!c.enabled(QStringLiteral("picture.missing-credit")))
        return;
    const Doc::Publication *publication = c.publication();
    QSet<QString> asked;
    for (const Site &site : sites(publication)) {
        const Doc::PageObject &o = *site.object;
        if (o.credit.isEmpty() || !o.credit.requiresAttribution() || !isPrinted(publication, site))
            continue;
        const QString key = o.credit.url.isEmpty() ? Doc::creditLine(o.credit) : o.credit.url;
        if (asked.contains(key))
            continue;
        asked.insert(key);
        if (Doc::isCredited(*publication, o.credit))
            continue;
        c.add(QStringLiteral("picture.missing-credit"),
              QStringLiteral("The %1 on %2 is %3 and is not credited.")
                  .arg(nameOf(o), whereOf(publication, site), o.credit.licence),
              QStringLiteral("Its licence asks for a credit where it is used. Insert ▸ "
                             "Credits… ▸ Place as Text puts the line on the page: %1")
                  .arg(Doc::creditLine(o.credit)),
              site);
    }
}

void checkAccessibility(Collector &c)
{
    const Doc::Publication *publication = c.publication();
    const Profile &profile = c.profile();
    const QVector<Site> all = sites(publication);
    const Ink::Context ink = publication->inkContext();

    if (c.enabled(QStringLiteral("accessibility.missing-alt-text"))) {
        for (const Site &site : all) {
            const Doc::PageObject &o = *site.object;
            if (!isPrinted(publication, site) || !o.wantsAltText() || o.decorative
                || !o.altText.trimmed().isEmpty())
                continue;
            c.add(QStringLiteral("accessibility.missing-alt-text"),
                  QStringLiteral("The %1 on %2 has no alt text.")
                      .arg(nameOf(o), whereOf(publication, site)),
                  QStringLiteral("A screen reader has nothing to say for it. Give it alt "
                                 "text in Format ▸ Alt Text…, or tick Decorative there if it "
                                 "carries no meaning."),
                  site);
        }
    }

    const bool contrast = c.enabled(QStringLiteral("accessibility.low-contrast"));
    const bool bodySize = c.enabled(QStringLiteral("accessibility.small-body-text"));
    if (!contrast && !bodySize)
        return;
    const Text::StyleSheet &styles = publication->textStyles();
    for (const Site &site : all) {
        if (!isPrinted(publication, site))
            continue;
        const Doc::PageObject &o = *site.object;
        const Text::Story *story = publication->storyForFrame(o.id);
        if (!story || story->isEmpty())
            continue;
        const std::optional<QColor> background =
            contrast ? backgroundOf(publication, site, ink) : std::nullopt;
        double worst = 0;      // the lowest ratio that fails, or 0 for none
        double worstNeeded = 0;
        double smallest = 0;   // the smallest body text size, or 0 for none
        for (const Text::Paragraph &paragraph : story->paragraphs) {
            if (paragraph.text.trimmed().isEmpty())
                continue;
            const bool heading = Content::headingLevel(paragraph.style) > 0;
            for (const Text::Run &run : paragraph.runs) {
                const Text::ResolvedChar resolved =
                    styles.resolve(*story, paragraph, run.format);
                const double size = resolved.size * story->fitScale / 100.0;
                if (!heading && size >= profile.minimumTextSize
                    && size < profile.minimumBodyTextSize && (smallest == 0 || size < smallest))
                    smallest = size;
                if (!background)
                    continue;
                // The highlight is what is directly behind highlighted letters.
                QColor behind = *background;
                if (resolved.highlight.isSet())
                    behind = Ink::display(resolved.highlight, ink);
                const QColor letters = Ink::display(resolved.colour, ink);
                if (!letters.isValid() || !behind.isValid())
                    continue;
                const bool large = size >= 18.0 || (resolved.bold && size >= 14.0);
                const double needed = large ? 3.0 : profile.minimumContrast;
                const double ratio = contrastRatio(letters, behind);
                if (ratio < needed && (worst == 0 || ratio < worst)) {
                    worst = ratio;
                    worstNeeded = needed;
                }
            }
        }
        if (contrast && worst > 0)
            c.add(QStringLiteral("accessibility.low-contrast"),
                  QStringLiteral("Text on %1 has a contrast of %2:1 against its background.")
                      .arg(whereOf(publication, site))
                      .arg(worst, 0, 'f', 1),
                  QStringLiteral("WCAG AA asks for %1:1 at this size. Darken the text or "
                                 "lighten what is behind it.")
                      .arg(worstNeeded, 0, 'f', 1),
                  site);
        if (bodySize && smallest > 0)
            c.add(QStringLiteral("accessibility.small-body-text"),
                  QStringLiteral("Body text as small as %1pt on %2.")
                      .arg(smallest, 0, 'f', 1)
                      .arg(whereOf(publication, site)),
                  QStringLiteral("Below %1pt it is hard to read for anyone with less than "
                                 "perfect sight.")
                      .arg(profile.minimumBodyTextSize, 0, 'f', 1),
                  site);
    }
}

} // namespace

double contrastRatio(const QColor &a, const QColor &b)
{
    // WCAG 2.x relative luminance, from sRGB.
    const auto luminance = [](const QColor &colour) {
        const QColor rgb = colour.toRgb();
        const auto channel = [](double v) {
            return v <= 0.04045 ? v / 12.92 : qPow((v + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * channel(rgb.redF()) + 0.7152 * channel(rgb.greenF())
            + 0.0722 * channel(rgb.blueF());
    };
    const double la = luminance(a);
    const double lb = luminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}

// --------------------------------------------------------------- severity

QString severityToken(Severity severity)
{
    switch (severity) {
    case Severity::Error: return QStringLiteral("error");
    case Severity::Warning: return QStringLiteral("warning");
    case Severity::Info: return QStringLiteral("info");
    }
    return QStringLiteral("warning");
}

Severity severityFromToken(const QString &token, bool *ok)
{
    if (ok)
        *ok = true;
    if (token == QLatin1String("error"))
        return Severity::Error;
    if (token == QLatin1String("warning"))
        return Severity::Warning;
    if (token == QLatin1String("info"))
        return Severity::Info;
    if (ok)
        *ok = false;
    return Severity::Warning;
}

QString severityName(Severity severity)
{
    switch (severity) {
    case Severity::Error: return QStringLiteral("Error");
    case Severity::Warning: return QStringLiteral("Warning");
    case Severity::Info: return QStringLiteral("Note");
    }
    return QString();
}

QStringList categories()
{
    return {kDocument, kText, kPictures, kColour, kGeometry, kOutput, kAccessibility};
}

// --------------------------------------------------------------- profiles

Profile Profile::press()
{
    Profile p;
    p.id = QStringLiteral("press");
    p.name = QStringLiteral("Commercial press (CMYK)");
    p.what = QStringLiteral("Litho or offset on coated stock: 150 dpi, 300% ink, "
                            "transparency allowed.");
    return p;
}

Profile Profile::digital()
{
    Profile p = press();
    p.id = QStringLiteral("digital");
    p.name = QStringLiteral("Digital press or office printer");
    p.what = QStringLiteral("A toner device: 120 dpi is enough, ink limit is not a "
                            "drying problem, spots become process.");
    p.pictureDpiError = 72;
    p.pictureDpiWarning = 120;
    p.maximumInkCoverage = 3.6;
    p.minimumLineWidth = 0.1;
    p.checkColourSpace = false;
    return p;
}

Profile Profile::newsprint()
{
    Profile p = press();
    p.id = QStringLiteral("newsprint");
    p.name = QStringLiteral("Newsprint");
    p.what = QStringLiteral("Uncoated web: 170 dpi, 240% ink, no fifth plate, nothing "
                            "below half a point.");
    p.pictureDpiError = 120;
    p.pictureDpiWarning = 170;
    p.pictureDpiCeiling = 400;
    p.maximumInkCoverage = 2.4;
    p.minimumLineWidth = 0.5;
    p.minimumTextSize = 6.0;
    p.flagSpotColours = true;
    p.safeMargin = 12.0;
    return p;
}

Profile Profile::screen()
{
    Profile p;
    p.id = QStringLiteral("screen");
    p.name = QStringLiteral("Screen and web");
    p.what = QStringLiteral("Nothing is trimmed and no ink is laid down: resolution and "
                            "RGB are not problems.");
    p.pictureDpiError = 48;
    p.pictureDpiWarning = 72;
    p.pictureDpiCeiling = 300;
    p.minimumLineWidth = 0.0;
    p.minimumTextSize = 6.0;
    p.maximumInkCoverage = 4.0;
    p.safeMargin = 0;
    p.minimumBleed = 0;
    p.checkColourSpace = false;
    p.checkPictureColourSpace = false;
    return p;
}

Profile Profile::pdfX1a()
{
    Profile p = press();
    p.id = QStringLiteral("pdf-x1a");
    p.name = QStringLiteral("PDF/X-1a");
    p.what = QStringLiteral("As the press profile, and transparency is reported because "
                            "X-1a cannot carry it.");
    p.flagTransparency = true;
    return p;
}

const QVector<Profile> &Profile::builtIn()
{
    static const QVector<Profile> all{press(), digital(), newsprint(), screen(), pdfX1a()};
    return all;
}

Profile Profile::byId(const QString &id)
{
    for (const Profile &p : builtIn())
        if (p.id == id)
            return p;
    return press();
}

// ----------------------------------------------------------------- report

int Report::count(Severity severity) const
{
    int n = 0;
    for (const Issue &issue : issues)
        if (issue.severity == severity)
            ++n;
    return n;
}

QStringList Report::usedCategories() const
{
    QStringList out;
    for (const QString &category : categories()) {
        for (const Issue &issue : issues) {
            if (issue.category == category) {
                out << category;
                break;
            }
        }
    }
    return out;
}

QVector<Issue> Report::inCategory(const QString &category) const
{
    QVector<Issue> out;
    for (const Issue &issue : issues)
        if (issue.category == category)
            out.append(issue);
    return out;
}

QVector<Issue> Report::onPage(int page) const
{
    QVector<Issue> out;
    for (const Issue &issue : issues)
        if (issue.page == page)
            out.append(issue);
    return out;
}

QString Report::summary() const
{
    const int e = errors();
    const int w = warnings();
    const int i = count(Severity::Info);
    if (e == 0 && w == 0 && i == 0)
        return QStringLiteral("No problems found in %1 checks.").arg(checksRun);
    QStringList parts;
    if (e)
        parts << QStringLiteral("%1 error%2").arg(e).arg(e == 1 ? QString() : QStringLiteral("s"));
    if (w)
        parts << QStringLiteral("%1 warning%2").arg(w).arg(w == 1 ? QString() : QStringLiteral("s"));
    if (i)
        parts << QStringLiteral("%1 note%2").arg(i).arg(i == 1 ? QString() : QStringLiteral("s"));
    return parts.join(QStringLiteral(", "));
}

// ----------------------------------------------------------------- checks

const QVector<Check> &checks()
{
    static const QVector<Check> all{
        // Document
        {QStringLiteral("document.no-pages"), kDocument, Severity::Error,
         QStringLiteral("A publication with nothing to print")},
        {QStringLiteral("document.booklet-page-count"), kDocument, Severity::Warning,
         QStringLiteral("A saddle-stitched booklet whose page count is not a multiple of four")},
        {QStringLiteral("document.no-bleed"), kDocument, Severity::Warning,
         QStringLiteral("Objects running off the page with no bleed set up")},
        {QStringLiteral("document.blank-page"), kDocument, Severity::Info,
         QStringLiteral("A page with nothing on it, its master included")},
        {QStringLiteral("document.non-printing-layer"), kDocument, Severity::Info,
         QStringLiteral("Objects on a layer that is hidden or marked not to print")},
        {QStringLiteral("document.merge-no-data"), kDocument, Severity::Error,
         QStringLiteral("Merge fields on the page with no data source attached")},
        {QStringLiteral("document.merge-missing-field"), kDocument, Severity::Error,
         QStringLiteral("A merge field the data source does not have a column for")},

        // Text
        {QStringLiteral("text.overflow"), kText, Severity::Error,
         QStringLiteral("A story with more text than its frames hold")},
        {QStringLiteral("text.empty-frame"), kText, Severity::Info,
         QStringLiteral("A text frame with nothing in it")},
        {QStringLiteral("text.tiny-type"), kText, Severity::Warning,
         QStringLiteral("Type too small to read in print")},
        {QStringLiteral("text.missing-font"), kText, Severity::Error,
         QStringLiteral("A font the publication asks for that is not installed")},
        {QStringLiteral("text.inside-safe-margin"), kText, Severity::Warning,
         QStringLiteral("Text close enough to the trim that the cut may take it")},
        {QStringLiteral("text.generated-stale"), kText, Severity::Warning,
         QStringLiteral("A contents list or index that has never been built")},

        // Pictures
        {QStringLiteral("picture.missing"), kPictures, Severity::Error,
         QStringLiteral("A linked picture whose file is not there")},
        {QStringLiteral("picture.out-of-date"), kPictures, Severity::Warning,
         QStringLiteral("A linked picture whose file has changed since it was placed")},
        {QStringLiteral("picture.empty-frame"), kPictures, Severity::Warning,
         QStringLiteral("A picture frame with no picture in it")},
        {QStringLiteral("picture.low-resolution"), kPictures, Severity::Warning,
         QStringLiteral("A picture placed at fewer dots per inch than the job wants")},
        {QStringLiteral("picture.excessive-resolution"), kPictures, Severity::Info,
         QStringLiteral("A picture at far more resolution than any press can image")},
        {QStringLiteral("picture.colour-space"), kPictures, Severity::Warning,
         QStringLiteral("An RGB picture in a CMYK job")},
        {QStringLiteral("picture.transparency"), kPictures, Severity::Warning,
         QStringLiteral("A picture with an alpha channel, for a profile that cannot carry one")},
        {QStringLiteral("picture.unreadable-format"), kPictures, Severity::Error,
         QStringLiteral("A picture in a format this installation has no decoder for")},
        {QStringLiteral("picture.missing-credit"), kPictures, Severity::Warning,
         QStringLiteral("An online photo or icon whose licence asks for a credit that is not "
                        "on the page")},

        // Colour
        {QStringLiteral("colour.foreign-space"), kColour, Severity::Warning,
         QStringLiteral("A colour authored outside the publication's primary space")},
        {QStringLiteral("colour.spot-ink"), kColour, Severity::Warning,
         QStringLiteral("A spot ink needing a plate the job did not budget for")},
        {QStringLiteral("colour.undefined-ink"), kColour, Severity::Error,
         QStringLiteral("A named ink used on the page but missing from the palette")},
        {QStringLiteral("colour.ink-coverage"), kColour, Severity::Warning,
         QStringLiteral("More total ink than the stock will take")},
        {QStringLiteral("colour.registration-artwork"), kColour, Severity::Error,
         QStringLiteral("Registration colour used as artwork rather than for marks")},
        {QStringLiteral("colour.rich-black-text"), kColour, Severity::Warning,
         QStringLiteral("Small type set in a black built from more than one ink")},
        {QStringLiteral("colour.overprint-paper"), kColour, Severity::Error,
         QStringLiteral("An overprinting object that puts down no ink, so it vanishes")},
        {QStringLiteral("colour.overprint-gradient"), kColour, Severity::Warning,
         QStringLiteral("A gradient in an overprinting ink")},
        {QStringLiteral("colour.unset-scheme-slot"), kColour, Severity::Error,
         QStringLiteral("A scheme colour pointing at a slot that does not exist")},

        // Geometry
        {QStringLiteral("geometry.off-page"), kGeometry, Severity::Warning,
         QStringLiteral("An object entirely off the page and bleed")},
        {QStringLiteral("geometry.in-bleed-only"), kGeometry, Severity::Warning,
         QStringLiteral("An object wholly inside the bleed, so all of it is trimmed off")},
        {QStringLiteral("geometry.short-bleed"), kGeometry, Severity::Error,
         QStringLiteral("An object crossing the trim that stops short of the bleed")},
        {QStringLiteral("geometry.outside-margins"), kGeometry, Severity::Info,
         QStringLiteral("An object outside the margin guides")},
        {QStringLiteral("geometry.hairline"), kGeometry, Severity::Warning,
         QStringLiteral("A line too narrow to survive the press")},
        {QStringLiteral("geometry.zero-size"), kGeometry, Severity::Warning,
         QStringLiteral("An object with no width or no height")},
        {QStringLiteral("geometry.hidden-object"), kGeometry, Severity::Info,
         QStringLiteral("An object marked hidden")},
        {QStringLiteral("geometry.invisible-object"), kGeometry, Severity::Info,
         QStringLiteral("A shape with neither a fill nor a line")},

        // Output
        {QStringLiteral("output.transparency"), kOutput, Severity::Warning,
         QStringLiteral("Transparency, for a profile that has to flatten it")},
        {QStringLiteral("output.filter-effects"), kOutput, Severity::Warning,
         QStringLiteral("Filter effects, which are transparency and will be rasterised")},
        {QStringLiteral("output.blend-mode"), kOutput, Severity::Info,
         QStringLiteral("A blend mode, whose result depends on the output space")},
        // A note rather than a warning: X9 ships with colour management off
        // and most jobs are printed that way quite happily. It is worth
        // knowing before a job where the colour matters, and it is not a
        // defect in the publication.
        {QStringLiteral("output.unmanaged-colour"), kOutput, Severity::Info,
         QStringLiteral("A CMYK job with colour management switched off")},
        {QStringLiteral("output.linked-pictures"), kOutput, Severity::Info,
         QStringLiteral("Pictures linked rather than embedded, which have to travel too")},

        // Accessibility (JAN-1087)
        {QStringLiteral("accessibility.low-contrast"), kAccessibility, Severity::Warning,
         QStringLiteral("Text with less contrast against its background than WCAG AA asks for")},
        {QStringLiteral("accessibility.small-body-text"), kAccessibility, Severity::Warning,
         QStringLiteral("Body text too small to read comfortably")},
        {QStringLiteral("accessibility.missing-alt-text"), kAccessibility, Severity::Warning,
         QStringLiteral("A picture or graphic with no alt text that is not marked decorative")},
    };
    return all;
}

const Check *check(const QString &code)
{
    static const QHash<QString, const Check *> index = [] {
        QHash<QString, const Check *> map;
        for (const Check &entry : checks())
            map.insert(entry.code, &entry);
        return map;
    }();
    return index.value(code, nullptr);
}

Report run(const Doc::Publication *publication, const Profile &profile,
           const QSet<QString> &only)
{
    if (!publication)
        return {};
    Collector collector(publication, profile, only);
    checkDocument(collector);
    checkText(collector);
    checkPictures(collector);
    checkCredits(collector);
    checkColour(collector);
    checkGeometry(collector);
    checkOutput(collector);
    checkAccessibility(collector);
    Report report = collector.take();
    report.profileId = profile.id;
    return report;
}

} // namespace Out
