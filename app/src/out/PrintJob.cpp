#include "PrintJob.h"

#include "../ui/Render.h"

#include <QDate>
#include <QFont>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace Out {
namespace {

QString tokenOf(int value, const char *const *table, int count)
{
    return value >= 0 && value < count ? QString::fromLatin1(table[value]) : QString();
}

const char *const kRangeTokens[] = {"all", "current", "selection", "custom"};
const char *const kColourTokens[] = {"composite", "composite-grey", "separations",
                                     "separations-in-ink"};
const char *const kColourNames[] = {"Composite colour", "Composite greyscale",
                                    "Separations", "Separations in ink"};

/** The plates this job prints, in press order. */
QStringList platesOf(const Doc::Publication *publication, const Job &job)
{
    if (!isSeparated(job.colour))
        return {QString()}; // one composite sheet
    Ink::Context context = publication->inkContext();
    context.spotsToProcess = job.spotsToProcess;
    QStringList available = Ink::platesFor(publication->coloursUsed(), context);
    if (available.isEmpty())
        available = Ink::processPlates();
    if (job.plates.isEmpty())
        return available;
    QStringList out;
    for (const QString &plate : available)
        if (job.plates.contains(plate))
            out.append(plate);
    return out;
}

/** How far past the trim the sheet has to reach: the bleed when it is being
 *  printed, the marks when they are on, and whichever of the two is further. */
double roomPastTrim(const Doc::Publication *publication, const Job &job)
{
    const double bleed = job.printBleed ? publication->setup().bleed : 0.0;
    return qMax(bleed, job.marks.room());
}

} // namespace

// ------------------------------------------------------------------ tokens

QString pageRangeToken(PageRange range)
{
    return tokenOf(int(range), kRangeTokens, 4);
}

PageRange pageRangeFromToken(const QString &token, bool *ok)
{
    for (int i = 0; i < 4; ++i) {
        if (QLatin1String(kRangeTokens[i]) == token) {
            if (ok)
                *ok = true;
            return PageRange(i);
        }
    }
    if (ok)
        *ok = false;
    return PageRange::All;
}

QString colourOutputToken(ColourOutput output)
{
    return tokenOf(int(output), kColourTokens, 4);
}

ColourOutput colourOutputFromToken(const QString &token, bool *ok)
{
    for (int i = 0; i < 4; ++i) {
        if (QLatin1String(kColourTokens[i]) == token) {
            if (ok)
                *ok = true;
            return ColourOutput(i);
        }
    }
    if (ok)
        *ok = false;
    return ColourOutput::Composite;
}

QString colourOutputName(ColourOutput output)
{
    return tokenOf(int(output), kColourNames, 4);
}

bool isSeparated(ColourOutput output)
{
    return output == ColourOutput::Separations || output == ColourOutput::SeparationsInInk;
}

// ------------------------------------------------------------------- marks

double Marks::room() const
{
    if (!any())
        return 0;
    double r = 0;
    if (crop || bleedMarks || registration)
        r = offset + length;
    if (colourBars || pageInformation)
        r = qMax(r, offset + 16.0);
    return r;
}

Marks Marks::pressDefaults()
{
    Marks m;
    m.crop = true;
    m.registration = true;
    m.colourBars = true;
    m.pageInformation = true;
    m.bleedMarks = true;
    return m;
}

// --------------------------------------------------------------- page list

QVector<int> parsePageList(const QString &text, int pageCount, bool *ok)
{
    if (ok)
        *ok = true;
    QVector<int> out;
    QSet<int> seen;
    const auto append = [&out, &seen, pageCount](int index) {
        if (index < 0 || index >= pageCount || seen.contains(index))
            return;
        seen.insert(index);
        out.append(index);
    };

    const QStringList parts = text.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &raw : parts) {
        const QString part = raw.trimmed();
        if (part.isEmpty())
            continue;
        const int dash = part.indexOf(QLatin1Char('-'));
        if (dash < 0) {
            bool good = false;
            const int page = part.toInt(&good);
            if (!good) {
                if (ok)
                    *ok = false;
                continue;
            }
            append(page - 1);
            continue;
        }
        const QString fromText = part.left(dash).trimmed();
        const QString toText = part.mid(dash + 1).trimmed();
        bool goodFrom = true;
        bool goodTo = true;
        // "-4" is "up to 4" and "7-" is "7 to the end", which is what every
        // print dialog means by them.
        const int from = fromText.isEmpty() ? 1 : fromText.toInt(&goodFrom);
        const int to = toText.isEmpty() ? pageCount : toText.toInt(&goodTo);
        if (!goodFrom || !goodTo) {
            if (ok)
                *ok = false;
            continue;
        }
        if (from <= to) {
            for (int page = from; page <= to; ++page)
                append(page - 1);
        } else {
            // A reversed range is a range, printed backwards. Refusing it
            // would be pedantry: "9-7" says what it means.
            for (int page = from; page >= to; --page)
                append(page - 1);
        }
    }
    return out;
}

QString formatPageList(const QVector<int> &pages)
{
    if (pages.isEmpty())
        return QString();
    QVector<int> sorted = pages;
    std::sort(sorted.begin(), sorted.end());
    sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());

    QStringList parts;
    int runStart = sorted.first();
    int previous = runStart;
    const auto flush = [&parts, &runStart, &previous] {
        if (runStart == previous)
            parts << QString::number(runStart + 1);
        else
            parts << QStringLiteral("%1-%2").arg(runStart + 1).arg(previous + 1);
    };
    for (int i = 1; i < sorted.size(); ++i) {
        if (sorted[i] == previous + 1) {
            previous = sorted[i];
            continue;
        }
        flush();
        runStart = previous = sorted[i];
    }
    flush();
    return parts.join(QStringLiteral(", "));
}

// --------------------------------------------------------------------- job

QSizeF Job::sheetSize(const Doc::Publication *publication) const
{
    if (!publication)
        return {};
    const Doc::Impose::Result imposed =
        Doc::Impose::impose(impositionFor(publication), qMax(1, publication->pageCount()));
    QSizeF trim = imposed.sheets.isEmpty() ? publication->setup().size()
                                           : imposed.sheets.first().size;
    const double past = roomPastTrim(publication, *this);
    trim += QSizeF(2 * past, 2 * past);
    return QSizeF(trim.width() * scale, trim.height() * scale);
}

Doc::Impose::Setup Job::impositionFor(const Doc::Publication *publication) const
{
    if (overrideImposition) {
        Doc::Impose::Setup setup = imposition;
        if (!setup.pageSize.isValid() || setup.pageSize.isEmpty())
            setup.pageSize = publication->setup().size();
        return setup;
    }
    return publication->setup().impositionSetup();
}

Ink::Context Job::inkContext(const Doc::Publication *publication, const QString &plate) const
{
    Ink::Context context = publication->inkContext();
    context.spotsToProcess = spotsToProcess;
    context.plate = plate;
    context.plateInInk = colour == ColourOutput::SeparationsInInk;
    context.overprintBlack = overprintBlack;
    return context;
}

Job Job::composite()
{
    return {};
}

Job Job::pressSeparations()
{
    Job job;
    job.colour = ColourOutput::Separations;
    job.printBleed = true;
    job.marks = Marks::pressDefaults();
    job.overprintBlack = true;
    return job;
}

// ------------------------------------------------------------------ sheets

QVector<Sheet> sheets(const Doc::Publication *publication, const Job &job,
                      const QStringList &selection)
{
    QVector<Sheet> out;
    if (!publication || publication->pageCount() == 0)
        return out;

    // Which pages the job asks for.
    QVector<int> wanted;
    switch (job.range) {
    case PageRange::All:
        for (int i = 0; i < publication->pageCount(); ++i)
            wanted.append(i);
        break;
    case PageRange::Current:
        for (int page : publication->spreadFor(publication->currentPageIndex()))
            if (page >= 0)
                wanted.append(page);
        break;
    case PageRange::Selection: {
        QSet<int> pages;
        for (int p = 0; p < publication->pageCount(); ++p)
            for (const Doc::PageObject &o : publication->page(p).objects)
                if (selection.contains(o.id))
                    pages.insert(p);
        wanted = QVector<int>(pages.constBegin(), pages.constEnd());
        std::sort(wanted.begin(), wanted.end());
        break;
    }
    case PageRange::Custom:
        wanted = parsePageList(job.pageList, publication->pageCount());
        break;
    }

    if (job.oddPagesOnly || job.evenPagesOnly) {
        QVector<int> filtered;
        for (int page : wanted) {
            const bool odd = (page % 2) == 0; // page 1 is index 0
            if (odd ? job.oddPagesOnly : job.evenPagesOnly)
                filtered.append(page);
        }
        wanted = filtered;
    }
    if (wanted.isEmpty())
        return out;
    if (job.reverseOrder)
        std::reverse(wanted.begin(), wanted.end());

    const Doc::Impose::Setup setup = job.impositionFor(publication);
    const double past = roomPastTrim(publication, job);
    const QStringList plates = platesOf(publication, job);

    QVector<Doc::Impose::Sheet> layouts;
    if (setup.mode == Doc::Impose::Mode::None) {
        // One page per sheet, in the order the job asked for them — which is
        // not the imposition's order when the range was reversed or custom.
        // Everything else is `Doc::Impose::imposeNone()`, the sheet bigger
        // than the page included: a Standard imposition onto chosen paper
        // centres the page on it, which is what keeps the crop marks
        // symmetrical.
        const QSizeF trim = setup.pageSize.isValid() && !setup.pageSize.isEmpty()
                                ? setup.pageSize
                                : publication->setup().size();
        const QSizeF onSheet = setup.sheetSize.isValid() && !setup.sheetSize.isEmpty()
                                   ? setup.sheetSize
                                   : trim;
        for (int page : wanted) {
            Doc::Impose::Sheet layout;
            layout.size = onSheet;
            layout.paper = layouts.size();
            layout.front = true;
            Doc::Impose::Place place;
            place.page = page;
            place.rect = QRectF(QPointF((onSheet.width() - trim.width()) / 2.0,
                                        (onSheet.height() - trim.height()) / 2.0),
                                trim);
            layout.places.append(place);
            layouts.append(layout);
        }
    } else {
        // A real imposition imposes the whole publication: the page order on a
        // folded sheet is a property of the whole signature, so a subset
        // cannot be imposed on its own. What a page range does instead is
        // choose which *sheets* are printed — the ones carrying a wanted page.
        const Doc::Impose::Result imposed =
            Doc::Impose::impose(setup, publication->pageCount());
        if (!imposed.ok())
            return out;
        const QSet<int> keep(wanted.constBegin(), wanted.constEnd());
        for (const Doc::Impose::Sheet &layout : imposed.sheets) {
            bool used = false;
            for (const Doc::Impose::Place &place : layout.places)
                if (place.page >= 0 && keep.contains(place.page))
                    used = true;
            if (used)
                layouts.append(layout);
        }
    }

    // Plate-major: every plate of sheet one, then every plate of sheet two.
    // That is the order a press wants them in, and it is what makes a
    // separated preview step plate by plate through a sheet.
    for (const Doc::Impose::Sheet &layout : layouts) {
        for (const QString &plate : plates) {
            Sheet sheet;
            sheet.layout = layout;
            sheet.plate = plate;
            sheet.paper = layout.paper;
            sheet.front = layout.front;
            sheet.record = job.mergeRecord;

            const QSizeF trim = layout.size;
            const QSizeF paper(
                (trim.width() + 2 * past) * job.scale,
                (trim.height() + 2 * past) * job.scale);
            QSizeF onPaper = job.paperSize.isValid() && !job.paperSize.isEmpty()
                                 ? job.paperSize
                                 : paper;
            double scale = job.scale;
            if (job.fitToSheet) {
                const double usable = qMin(
                    (onPaper.width() - 2 * job.paperMarginX) / (trim.width() + 2 * past),
                    (onPaper.height() - 2 * job.paperMarginY) / (trim.height() + 2 * past));
                scale = qMax(0.01, usable);
            }
            const QSizeF scaled(trim.width() * scale, trim.height() * scale);
            sheet.paperSize = onPaper;
            sheet.sheetRect = QRectF(
                QPointF((onPaper.width() - scaled.width()) / 2.0,
                        (onPaper.height() - scaled.height()) / 2.0),
                scaled);

            QStringList label;
            QStringList pageNumbers;
            for (const Doc::Impose::Place &place : layout.places)
                pageNumbers << (place.page >= 0
                                    ? publication->pageNumberText(place.page)
                                    : QStringLiteral("blank"));
            label << (pageNumbers.size() == 1
                          ? QStringLiteral("Page %1").arg(pageNumbers.first())
                          : QStringLiteral("Pages %1").arg(pageNumbers.join(
                                QStringLiteral(", "))));
            if (!plate.isEmpty())
                label << plate;
            if (!layout.front)
                label << QStringLiteral("reverse");
            if (sheet.record >= 0)
                label << QStringLiteral("record %1").arg(sheet.record + 1);
            sheet.label = label.join(QStringLiteral(" · "));

            out.append(sheet);
        }
    }

    return out;
}

QString impositionError(const Doc::Publication *publication, const Job &job)
{
    if (!publication || publication->pageCount() == 0)
        return {};
    const Doc::Impose::Setup setup = job.impositionFor(publication);
    if (setup.mode == Doc::Impose::Mode::None)
        return {}; // `sheets()` imposes that one itself and cannot fail at it.
    return Doc::Impose::impose(setup, publication->pageCount()).error;
}

int paperCount(const QVector<Sheet> &sheets)
{
    QSet<int> papers;
    for (const Sheet &sheet : sheets)
        papers.insert(sheet.paper);
    return papers.size();
}

int mergeRecordCount(const Doc::Publication *publication)
{
    if (!publication)
        return 0;
    const Content::MergeData &data = publication->mergeData();
    return data.records.isEmpty() ? 0 : data.selectedRecords().size();
}

const Doc::Publication *printable(const Doc::Publication *publication, const Job &job,
                                  std::unique_ptr<Doc::Publication> *owner, QString *error)
{
    if (!publication)
        return nullptr;
    if (job.mergeRecord == -2 || publication->mergeData().records.isEmpty()
        || publication->mergeFieldsUsed().isEmpty())
        return publication;

    Doc::Publication::MergeOptions options;
    options.target = Doc::Publication::MergeTarget::Pages;
    if (job.mergeRecord >= 0) {
        const QVector<int> selected = publication->mergeData().selectedRecords();
        // The preview steps through the *selected* records, so record 3 of the
        // control is the third record anyone will print, not the third row of
        // a file half of which is filtered out.
        if (job.mergeRecord < selected.size())
            options.records = {selected.at(job.mergeRecord)};
        else
            options.records = {job.mergeRecord};
    }
    Doc::Publication *merged = publication->merge(options, error);
    if (!merged)
        return publication;
    if (owner)
        owner->reset(merged);
    else
        delete merged;
    return owner ? owner->get() : publication;
}

// ----------------------------------------------------------------- drawing

namespace {

/** The pages and the marks of one sheet, drawn. Everything except the two
 *  whole-sheet transforms — the mirror and the negative — which paintSheet()
 *  wraps round it. */
bool paintSheetBody(QPainter &painter, const Doc::Publication *publication, const Job &job,
                    const Sheet &sheet, const QStringList &selection,
                    const Ink::Context *ink, const PassThroughHook &passThrough,
                    Render::Tagger *tagger);

} // namespace

bool paintSheet(QPainter &painter, const Doc::Publication *publication, const Job &job,
                const Sheet &sheet, const QStringList &selection, const Ink::Context *ink,
                const PassThroughHook &passThrough, Render::Tagger *tagger)
{
    if (!publication || sheet.layout.size.isEmpty())
        return false;

    if (!job.negative)
        return paintSheetBody(painter, publication, job, sheet, selection, ink, passThrough,
                              tagger);

    // A negative is the sheet inverted, and inverting is a pixel operation:
    // there is no such thing as a negative vector. So the sheet is rendered
    // off-screen at the device's own resolution, inverted, and placed — which
    // is exactly what an imagesetter driver does and is why film comes out of
    // one at the device's resolution rather than at the page's.
    const QTransform world = painter.worldTransform();
    const double deviceScale =
        qMax(0.05, qSqrt(qAbs(world.m11() * world.m22() - world.m12() * world.m21())));
    const QSize pixels((sheet.paperSize.width() * deviceScale) + 1,
                       (sheet.paperSize.height() * deviceScale) + 1);
    if (pixels.isEmpty() || qint64(pixels.width()) * pixels.height() > 200000000)
        return paintSheetBody(painter, publication, job, sheet, selection, ink, passThrough,
                              tagger);

    QImage film(pixels, QImage::Format_RGB32);
    film.fill(Qt::white);
    QPainter filmPainter(&film);
    filmPainter.setRenderHint(QPainter::Antialiasing, true);
    filmPainter.setRenderHint(QPainter::TextAntialiasing, true);
    filmPainter.scale(deviceScale, deviceScale);
    // A negative is a raster of the whole sheet, so nothing on it can be
    // passed through: there is no such thing as a negative of a vector.
    const bool drew =
        paintSheetBody(filmPainter, publication, job, sheet, selection, ink, {}, nullptr);
    filmPainter.end();
    film.invertPixels();

    painter.save();
    painter.drawImage(QRectF(QPointF(0, 0), sheet.paperSize), film);
    painter.restore();
    return drew;
}

namespace {

bool paintSheetBody(QPainter &painter, const Doc::Publication *publication, const Job &job,
                    const Sheet &sheet, const QStringList &selection,
                    const Ink::Context *inkOverride, const PassThroughHook &passThrough,
                    Render::Tagger *tagger)
{
    painter.save();
    if (job.mirror) {
        // Emulsion down: the whole sheet flipped left to right, marks and all,
        // so what is read through the film is the right way round.
        painter.translate(sheet.paperSize.width(), 0);
        painter.scale(-1, 1);
    }

    const double scale = sheet.sheetRect.width() / sheet.layout.size.width();
    const double bleed = job.printBleed ? publication->setup().bleed : 0.0;

    const Ink::Context ink =
        inkOverride ? *inkOverride : job.inkContext(publication, sheet.plate);
    bool drew = false;

    for (const Doc::Impose::Place &place : sheet.layout.places) {
        if (place.page < 0 || place.page >= publication->pageCount())
            continue;

        // Where this page lands on the paper.
        const QRectF target(sheet.sheetRect.topLeft() + place.rect.topLeft() * scale,
                            place.rect.size() * scale);

        painter.save();
        if (!qFuzzyIsNull(place.rotation)) {
            painter.translate(target.center());
            painter.rotate(place.rotation);
            painter.translate(-target.center());
        }
        // The bleed is ink outside the page, so the clip has to let it out —
        // but only as far as the bleed goes, or an object sitting off the page
        // would print across the marks.
        painter.setClipRect(target.adjusted(-bleed * scale, -bleed * scale,
                                            bleed * scale, bleed * scale));

        Render::Options options;
        options.scale = scale;
        options.origin = target.topLeft();
        // A printed page is the page and nothing else: no frame edges, no
        // formatting marks, no text-flow arrows, no master tint.
        options.frameEdges = false;
        options.formattingMarks = false;
        options.flowIndicators = false;
        options.masterTint = false;
        options.pageIndex = place.page;
        options.ink = ink;
        options.passThrough = passThrough;
        options.tagger = tagger;
        if (job.selectionOnly && !selection.isEmpty()) {
            // Everything that is not selected is skipped, which is what
            // "print selection" means: the page's geometry is unchanged.
            for (const Doc::PageObject &o : publication->objectsOfPage(place.page))
                if (!selection.contains(o.id))
                    options.skip.insert(o.id);
            options.showMaster = false;
        }
        Render::paintPage(painter, publication, place.page, options);
        painter.restore();
        drew = true;
    }

    paintMarks(painter, publication, job, sheet, inkOverride);
    painter.restore();
    return drew;
}

} // namespace

void paintMarks(QPainter &painter, const Doc::Publication *publication, const Job &job,
                const Sheet &sheet, const Ink::Context *inkOverride)
{
    const Marks &marks = job.marks;
    if (!marks.any() || sheet.sheetRect.isEmpty())
        return;

    const Ink::Context ink =
        inkOverride ? *inkOverride : job.inkContext(publication, sheet.plate);
    // Every mark is in registration colour, which separates onto every plate
    // at 100%. That is the whole reason Ink::Space::Registration exists.
    QColor markColour = Ink::display(Ink::Colour::registration(), ink);
    if (!markColour.isValid())
        markColour = QColor(Qt::black);

    const QRectF trim = sheet.sheetRect;
    const double scale = trim.width() / sheet.layout.size.width();
    const double offset = marks.offset * scale;
    const double length = marks.length * scale;
    const double bleed = publication->setup().bleed * scale;

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(markColour);
    pen.setWidthF(marks.weight * scale);
    pen.setCapStyle(Qt::FlatCap);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    const auto cornerMarks = [&painter](const QRectF &box, double gap, double len) {
        // Four corners, two rules each, each starting `gap` out from the box
        // and running `len` further out. They never cross the box, so they are
        // never on the piece.
        const double x0 = box.left();
        const double x1 = box.right();
        const double y0 = box.top();
        const double y1 = box.bottom();
        painter.drawLine(QPointF(x0 - gap, y0), QPointF(x0 - gap - len, y0));
        painter.drawLine(QPointF(x0, y0 - gap), QPointF(x0, y0 - gap - len));
        painter.drawLine(QPointF(x1 + gap, y0), QPointF(x1 + gap + len, y0));
        painter.drawLine(QPointF(x1, y0 - gap), QPointF(x1, y0 - gap - len));
        painter.drawLine(QPointF(x0 - gap, y1), QPointF(x0 - gap - len, y1));
        painter.drawLine(QPointF(x0, y1 + gap), QPointF(x0, y1 + gap + len));
        painter.drawLine(QPointF(x1 + gap, y1), QPointF(x1 + gap + len, y1));
        painter.drawLine(QPointF(x1, y1 + gap), QPointF(x1, y1 + gap + len));
    };

    if (marks.crop)
        cornerMarks(trim, offset, length);
    if (marks.bleedMarks && bleed > 0.5) {
        // The bleed's own corners, drawn shorter so the two sets are told
        // apart at a glance.
        QPen bleedPen = pen;
        bleedPen.setStyle(Qt::DashLine);
        painter.setPen(bleedPen);
        cornerMarks(trim.adjusted(-bleed, -bleed, bleed, bleed), offset / 2.0, length / 2.0);
        painter.setPen(pen);
    }

    if (marks.registration) {
        // A target at the middle of each side: a circle, a cross through it,
        // and the middle left open — the shape a press operator lines up.
        const double radius = qMin(length, 12.0 * scale) / 2.0;
        const QVector<QPointF> centres{
            QPointF(trim.center().x(), trim.top() - offset - radius),
            QPointF(trim.center().x(), trim.bottom() + offset + radius),
            QPointF(trim.left() - offset - radius, trim.center().y()),
            QPointF(trim.right() + offset + radius, trim.center().y())};
        for (const QPointF &centre : centres) {
            painter.drawEllipse(centre, radius, radius);
            painter.drawLine(QPointF(centre.x() - radius * 1.4, centre.y()),
                             QPointF(centre.x() - radius * 0.3, centre.y()));
            painter.drawLine(QPointF(centre.x() + radius * 0.3, centre.y()),
                             QPointF(centre.x() + radius * 1.4, centre.y()));
            painter.drawLine(QPointF(centre.x(), centre.y() - radius * 1.4),
                             QPointF(centre.x(), centre.y() - radius * 0.3));
            painter.drawLine(QPointF(centre.x(), centre.y() + radius * 0.3),
                             QPointF(centre.x(), centre.y() + radius * 1.4));
        }
    }

    if (marks.colourBars) {
        // A step wedge: solid, then 75, 50 and 25 per cent, per plate. On a
        // separation it is one plate's steps; on a composite it is all of
        // them, which is what a proof wants to be measured against.
        const QStringList plates =
            sheet.plate.isEmpty() ? Ink::processPlates() : QStringList{sheet.plate};
        const double patch = qMin(8.0 * scale, length / 2.0);
        const QVector<double> steps{1.0, 0.75, 0.5, 0.25};
        double x = trim.left();
        const double y = trim.bottom() + offset;
        painter.setPen(Qt::NoPen);
        for (const QString &plate : plates) {
            for (double step : steps) {
                Ink::Colour patchColour;
                const int process = Ink::processPlates().indexOf(plate);
                if (process >= 0) {
                    double channels[4] = {0, 0, 0, 0};
                    channels[process] = step;
                    patchColour = Ink::Colour::cmyk(channels[0], channels[1], channels[2],
                                                    channels[3]);
                } else {
                    patchColour = Ink::Colour::spotInk(plate, (1.0 - step) * 100.0);
                }
                const QColor shown = Ink::display(patchColour, ink);
                if (shown.isValid()) {
                    painter.setBrush(shown);
                    painter.drawRect(QRectF(x, y, patch, patch));
                }
                x += patch;
                if (x + patch > trim.right())
                    break;
            }
            x += patch / 2.0;
            if (x + patch > trim.right())
                break;
        }
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
    }

    if (marks.pageInformation) {
        // Small, along the foot, outside the trim: what this sheet is, which
        // plate it carries and when it was made. A printer with a stack of
        // film needs this more than anything else on the sheet.
        QStringList parts{publication->name(), sheet.label};
        if (job.scale < 0.999 || job.scale > 1.001)
            parts << QStringLiteral("%1%").arg(job.scale * 100.0, 0, 'f', 0);
        parts << QDate::currentDate().toString(Qt::ISODate);
        QFont font = painter.font();
        // Pixels, not points: the painter is already in the sheet's own units
        // and setPointSizeF would re-apply the device's DPI on top of that —
        // which on a 300 dpi PDF page is type four times too big. Render.cpp
        // sizes the page's own text the same way and for the same reason.
        font.setPixelSize(qMax(2, int(qRound(6.0 * scale))));
        painter.setFont(font);
        painter.setPen(markColour);
        // Indented past the corner marks, so the strip never runs through one.
        const double indent = offset + length;
        const QRectF strip(trim.left() + indent, trim.top() - offset - 8.0 * scale,
                           qMax(10.0, trim.width() - 2 * indent), 7.0 * scale);
        painter.drawText(strip, Qt::AlignLeft | Qt::AlignVCenter,
                         parts.join(QStringLiteral("  ·  ")));
    }

    painter.restore();
}

} // namespace Out
