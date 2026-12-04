#include "PictureExport.h"

#include "../pic/ImageStore.h"
#include "../ui/Render.h"

#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QSvgGenerator>
#include <QtMath>

namespace Out {
namespace {

const char *const kAreaTokens[] = {"page", "selection", "publication", "custom"};
const char *const kAreaNames[] = {"Whole page", "Current selection", "Whole publication",
                                  "Custom area"};
const char *const kSizeTokens[] = {"scale", "dpi", "width"};

} // namespace

QString pictureAreaToken(PictureArea area)
{
    return QString::fromLatin1(kAreaTokens[int(area)]);
}

PictureArea pictureAreaFromToken(const QString &token, bool *ok)
{
    for (int i = 0; i < 4; ++i) {
        if (QLatin1String(kAreaTokens[i]) == token) {
            if (ok)
                *ok = true;
            return PictureArea(i);
        }
    }
    if (ok)
        *ok = false;
    return PictureArea::Page;
}

QString pictureAreaName(PictureArea area)
{
    return QString::fromLatin1(kAreaNames[int(area)]);
}

QString sizeByToken(SizeBy by)
{
    return QString::fromLatin1(kSizeTokens[int(by)]);
}

SizeBy sizeByFromToken(const QString &token, bool *ok)
{
    for (int i = 0; i < 3; ++i) {
        if (QLatin1String(kSizeTokens[i]) == token) {
            if (ok)
                *ok = true;
            return SizeBy(i);
        }
    }
    if (ok)
        *ok = false;
    return SizeBy::Dpi;
}

const QVector<QPair<QString, QString>> &pictureFormats()
{
    // Parity G asks for WebP export as well as import, and parity J names
    // seven formats. SVG is last because it is the one that is not pixels.
    static const QVector<QPair<QString, QString>> all{
        {QStringLiteral("PNG"), QStringLiteral("png")},
        {QStringLiteral("JPEG"), QStringLiteral("jpg")},
        {QStringLiteral("TIFF"), QStringLiteral("tif")},
        {QStringLiteral("GIF"), QStringLiteral("gif")},
        {QStringLiteral("BMP"), QStringLiteral("bmp")},
        {QStringLiteral("WebP"), QStringLiteral("webp")},
        {QStringLiteral("SVG"), QStringLiteral("svg")},
    };
    return all;
}

bool supportsTransparency(const QString &format)
{
    const QString f = format.toLower();
    return f == QLatin1String("png") || f == QLatin1String("webp")
        || f == QLatin1String("gif") || f == QLatin1String("tif")
        || f == QLatin1String("tiff") || f == QLatin1String("svg");
}

bool isVector(const QString &format)
{
    return format.compare(QLatin1String("svg"), Qt::CaseInsensitive) == 0;
}

QRectF PictureRequest::areaRect(const Doc::Publication *publication,
                                const QStringList &selection) const
{
    if (!publication)
        return {};
    const Doc::PageSetup setup = publication->setup();
    const double bleed = includeBleed ? setup.bleed : 0.0;
    const QRectF whole =
        QRectF(-bleed, -bleed, setup.width + 2 * bleed, setup.height + 2 * bleed);

    switch (area) {
    case PictureArea::Custom:
        return rect.isValid() && !rect.isEmpty() ? rect : whole;
    case PictureArea::Selection: {
        const QRectF bounds = publication->boundsOf(selection);
        return bounds.isValid() && !bounds.isEmpty() ? bounds : whole;
    }
    case PictureArea::Page:
    case PictureArea::Publication:
        break;
    }
    return whole;
}

QSize PictureRequest::pixelSize(const Doc::Publication *publication,
                                const QStringList &selection) const
{
    const QRectF box = areaRect(publication, selection);
    if (box.isEmpty())
        return {};
    // Three ways of asking for one number. A point is 1/72 inch, so a scale
    // of 100% is 72 dpi and the three meet here.
    double perPoint = 1.0;
    switch (sizeBy) {
    case SizeBy::Scale:
        perPoint = qMax(0.01, scale / 100.0);
        break;
    case SizeBy::Dpi:
        perPoint = qMax(1, dpi) / 72.0;
        break;
    case SizeBy::Width:
        perPoint = qMax(1, pixelWidth) / box.width();
        break;
    }
    return QSize(qMax(1, qRound(box.width() * perPoint)),
                 qMax(1, qRound(box.height() * perPoint)));
}

namespace {

/** Draw @a box of the publication into @a painter, which is in the image's
 *  own pixels. */
void paintArea(QPainter &painter, const Doc::Publication *publication, int page,
               const QRectF &box, double perPoint, const PictureRequest &request,
               const QStringList &selection)
{
    const bool paper = !(request.transparent && supportsTransparency(request.format));
    if (paper) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::white);
        painter.drawRect(QRectF(0, 0, box.width() * perPoint, box.height() * perPoint));
    }

    Render::Options options;
    options.scale = perPoint;
    options.origin = QPointF(-box.left() * perPoint, -box.top() * perPoint);
    // A picture of the page is a picture of what prints: no frame edges, no
    // formatting marks, no flow arrows.
    options.frameEdges = false;
    options.formattingMarks = false;
    options.flowIndicators = false;
    options.pageIndex = page;
    options.ink = publication->inkContext();
    if (request.area == PictureArea::Selection && !selection.isEmpty()) {
        for (const Doc::PageObject &o : publication->objectsOfPage(page))
            if (!selection.contains(o.id))
                options.skip.insert(o.id);
        options.showMaster = false;
    }
    Render::paintPage(painter, publication, page, options);
}

} // namespace

QImage renderPicture(const Doc::Publication *publication, const PictureRequest &request,
                     const QStringList &selection)
{
    if (!publication || isVector(request.format))
        return {};
    const QRectF box = request.areaRect(publication, selection);
    const QSize size = request.pixelSize(publication, selection);
    if (box.isEmpty() || size.isEmpty())
        return {};

    // Supersampling: render at twice the size and scale down. It is the
    // difference between a hairline that is there and one that is not, and
    // it costs four times the memory for the length of this function.
    const int factor = request.supersample && size.width() * size.height() < 40000000 ? 2 : 1;
    const QSize rendered = size * factor;

    QImage image(rendered, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const double perPoint = double(rendered.width()) / box.width();
    paintArea(painter, publication, qBound(0, request.page, publication->pageCount() - 1),
              box, perPoint, request, selection);
    painter.end();

    if (factor > 1)
        image = image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (!supportsTransparency(request.format) || !request.transparent)
        return image.convertToFormat(QImage::Format_RGB32);
    return image;
}

namespace {

PictureResult writeOne(const Doc::Publication *publication, const PictureRequest &request,
                       const QString &path, const QStringList &selection)
{
    PictureResult result;
    const QRectF box = request.areaRect(publication, selection);
    const QSize size = request.pixelSize(publication, selection);
    if (box.isEmpty() || size.isEmpty()) {
        result.error = QStringLiteral("there is nothing in that area to export");
        return result;
    }
    result.size = size;

    if (isVector(request.format)) {
        // SVG is a QPaintDevice, so the page goes through the one renderer
        // like everything else and comes out as vector rather than as a
        // picture of itself.
        QSvgGenerator generator;
        generator.setFileName(path);
        generator.setSize(size);
        generator.setViewBox(QRect(QPoint(0, 0), size));
        generator.setTitle(publication->name());
        generator.setDescription(
            QStringLiteral("Page %1")
                .arg(publication->pageNumberText(qBound(0, request.page,
                                                        publication->pageCount() - 1))));
        QPainter painter;
        if (!painter.begin(&generator)) {
            result.error = QStringLiteral("%1 could not be written").arg(path);
            return result;
        }
        painter.setRenderHint(QPainter::Antialiasing, true);
        const double perPoint = double(size.width()) / box.width();
        paintArea(painter, publication,
                  qBound(0, request.page, publication->pageCount() - 1), box, perPoint,
                  request, selection);
        painter.end();
        result.ok = true;
        result.files << path;
        return result;
    }

    const QImage image = renderPicture(publication, request, selection);
    if (image.isNull()) {
        result.error = QStringLiteral("the page could not be rendered");
        return result;
    }
    const QByteArray format = request.format.toUpper().toLatin1();
    const int quality = (request.format.compare(QLatin1String("jpg"), Qt::CaseInsensitive) == 0
                         || request.format.compare(QLatin1String("jpeg"),
                                                   Qt::CaseInsensitive) == 0
                         || request.format.compare(QLatin1String("webp"),
                                                   Qt::CaseInsensitive) == 0)
                            ? qBound(0, request.quality, 100)
                            : -1;
    if (!image.save(path, format.constData(), quality)) {
        result.error = QStringLiteral("%1 could not be written. %2")
                           .arg(path, Pic::missingMessage());
        return result;
    }
    result.ok = true;
    result.files << path;
    return result;
}

} // namespace

PictureResult exportPicture(const Doc::Publication *publication,
                            const PictureRequest &request, const QString &path,
                            const QStringList &selection)
{
    PictureResult result;
    if (!publication) {
        result.error = QStringLiteral("there is no publication to export");
        return result;
    }
    if (request.area != PictureArea::Publication)
        return writeOne(publication, request, path, selection);

    // Every page, one file each. The name is a template: "booklet.png"
    // becomes "booklet-001.png", which sorts the way the pages read.
    const QFileInfo info(path);
    for (int page = 0; page < publication->pageCount(); ++page) {
        PictureRequest one = request;
        one.area = PictureArea::Page;
        one.page = page;
        const QString pagePath =
            info.dir().filePath(QStringLiteral("%1-%2.%3")
                                    .arg(info.completeBaseName(),
                                         QString::number(page + 1).rightJustified(
                                             3, QLatin1Char('0')),
                                         info.suffix()));
        const PictureResult written = writeOne(publication, one, pagePath, selection);
        if (!written.ok) {
            result.error = written.error;
            return result;
        }
        result.files << written.files;
        result.size = written.size;
    }
    result.ok = !result.files.isEmpty();
    if (!result.ok)
        result.error = QStringLiteral("the publication has no pages");
    return result;
}

} // namespace Out
