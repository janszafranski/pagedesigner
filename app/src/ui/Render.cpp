#include "Render.h"

#include "../Tokens.h"

#include <QByteArray>
#include <QPainter>
#include <QPdfDocument>
#include <QTextOption>
#include <QtMath>

#include <functional>

using Doc::ObjectType;
using Doc::PageObject;

namespace Render {

namespace {

QColor token(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

/** The picture an `asset:` source names, decoded from its data URI. */
QImage decodeAsset(const QString &dataUri)
{
    const int comma = dataUri.indexOf(QLatin1Char(','));
    if (comma < 0 || !dataUri.left(comma).contains(QLatin1String("base64")))
        return {};
    const QByteArray payload = QByteArray::fromBase64(dataUri.mid(comma + 1).toLatin1());
    QImage img;
    img.loadFromData(payload);
    return img;
}

} // namespace

QFont fontFor(const PageObject &o, double scale)
{
    QFont f(o.style.family);
    // Qt sizes fonts in points and scales them by the painter, so the font is
    // asked for at its real point size and the scale does the zoom.
    // setPointSizeF would re-apply the screen DPI on top of our own.
    f.setPixelSize(qMax(1, int(qRound(o.style.size * scale))));
    f.setBold(o.style.bold);
    f.setItalic(o.style.italic);
    f.setUnderline(o.style.underline);
    return f;
}

QRectF textRect(const PageObject &o)
{
    const double inset = qMax(0.0, o.style.inset);
    return o.box.normalized().adjusted(inset, inset, -inset, -inset);
}

QPointF Options::map(const QPointF &pagePoint) const
{
    return origin + pagePoint * scale;
}

QRectF Options::map(const QRectF &pageRect) const
{
    return QRectF(map(pageRect.topLeft()), map(pageRect.bottomRight())).normalized();
}

void paintObject(QPainter &p, const Doc::Publication *publication, const PageObject &o,
                 const Options &options)
{
    const double scale = options.scale;
    const QRectF v = options.map(o.box.normalized());

    p.save();
    if (o.opacity < 1.0)
        p.setOpacity(qBound(0.0, o.opacity, 1.0));
    if (!qFuzzyIsNull(o.rotation)) {
        p.translate(v.center());
        p.rotate(o.rotation);
        p.translate(-v.center());
    }

    QPen pen = Qt::NoPen;
    if (o.line.isValid() && o.lineWidth > 0) {
        pen = QPen(o.line);
        // A line width is a measurement, so it zooms with everything else —
        // but it never disappears, or a hairline rule vanishes at Fit Page.
        pen.setWidthF(qMax(1.0, o.lineWidth * scale));
        pen.setJoinStyle(Qt::MiterJoin);
    }
    p.setPen(pen);
    p.setBrush(o.fill.isValid() ? QBrush(o.fill) : Qt::NoBrush);

    switch (o.type) {
    case ObjectType::Rectangle:
        if (o.cornerRadius > 0) {
            const double r = o.cornerRadius * scale;
            p.drawRoundedRect(v, r, r);
        } else {
            p.drawRect(v);
        }
        break;
    case ObjectType::Ellipse:
        p.drawEllipse(v);
        break;
    case ObjectType::Line:
        if (pen.style() == Qt::NoPen) {
            QPen fallback(o.line.isValid() ? o.line : token("fill-path", QColor("#1b2026")));
            fallback.setWidthF(qMax(1.0, o.lineWidth * scale));
            p.setPen(fallback);
        }
        p.drawLine(v.topLeft(), v.bottomRight());
        break;

    case ObjectType::Picture:
    case ObjectType::Pdf: {
        QImage img;
        if (o.source.startsWith(QLatin1String("asset:")) && publication) {
            img = decodeAsset(publication->asset(o.source.mid(6)));
        } else if (!o.source.isEmpty() && o.type == ObjectType::Picture) {
            img.load(o.source);
        } else if (!o.source.isEmpty() && o.type == ObjectType::Pdf) {
            QPdfDocument pdf;
            if (pdf.load(o.source) == QPdfDocument::Error::None) {
                const int index = qBound(0, o.sourcePage - 1, qMax(0, pdf.pageCount() - 1));
                img = pdf.render(index, v.size().toSize());
            }
        }

        if (img.isNull()) {
            // An empty frame says so, rather than being a blank rectangle with
            // nothing to explain it. Preflight (section J) will flag it too.
            p.setBrush(token("surface-sunken", QColor("#eef1f4")));
            p.drawRect(v);
            p.setPen(token("text-muted", QColor("#5a646f")));
            p.drawLine(v.topLeft(), v.bottomRight());
            p.drawLine(v.topRight(), v.bottomLeft());
        } else {
            // Fill the frame and crop, which is what "cover" means and what a
            // picture frame does in every DTP application.
            const QSizeF target = v.size();
            QSizeF scaled = QSizeF(img.size());
            scaled.scale(target, Qt::KeepAspectRatioByExpanding);
            QRectF source(0, 0, img.width(), img.height());
            source.setWidth(img.width() * target.width() / scaled.width());
            source.setHeight(img.height() * target.height() / scaled.height());
            source.moveCenter(QPointF(img.width() / 2.0, img.height() / 2.0));
            p.save();
            p.setClipRect(v);
            p.drawImage(v, img, source);
            p.restore();
            if (pen.style() != Qt::NoPen) {
                p.setBrush(Qt::NoBrush);
                p.drawRect(v);
            }
        }
        break;
    }

    case ObjectType::TextFrame:
    case ObjectType::ArtisticText: {
        if (o.fill.isValid()) {
            p.setPen(Qt::NoPen);
            p.drawRect(v);
        }
        if (o.type == ObjectType::TextFrame && options.frameEdges) {
            // The frame itself is a guide, not ink: visible on screen, never
            // on the press. The same convention as a margin.
            QPen frame(token("frame-edge", QColor("#9aa4af")));
            frame.setWidth(1);
            frame.setStyle(Qt::DotLine);
            p.setPen(frame);
            p.setBrush(Qt::NoBrush);
            p.drawRect(v);
        }
        if (pen.style() != Qt::NoPen) {
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawRect(v);
        }

        // A field's text comes from the publication, not from the object: one
        // page-number object on a master shows a different number on every
        // page it backs (`X5` p. 59).
        const QString content = o.field != Doc::Field::None && publication
            ? publication->fieldText(o.field, options.pageIndex)
            : o.text;
        if (!content.isEmpty()) {
            p.setPen(o.style.colour);
            p.setFont(fontFor(o, scale));
            QTextOption option(o.style.align | Qt::AlignTop);
            option.setWrapMode(o.type == ObjectType::TextFrame ? QTextOption::WordWrap
                                                               : QTextOption::NoWrap);
            const QRectF r = options.map(textRect(o));
            p.save();
            p.setClipRect(v);
            p.drawText(r, content, option);
            p.restore();
        }
        break;
    }
    }

    if (options.masterTint) {
        // Objects from the master read as background: washed, and not
        // selectable from the page (UI spec §13.4).
        p.setPen(Qt::NoPen);
        p.setBrush(token("master-tint", QColor(47, 111, 208, 18)));
        p.drawRect(v);
    }
    p.restore();
}

void paintPage(QPainter &p, const Doc::Publication *publication, int pageIndex,
               const Options &options)
{
    if (!publication)
        return;

    // The master's objects first, then the page's own on top of them.
    if (options.showMaster) {
        for (const PageObject &o : publication->masterObjectsForPage(pageIndex)) {
            if (o.hidden || options.skip.contains(o.id))
                continue;
            paintObject(p, publication, o, options);
        }
    }

    Options pageOptions = options;
    pageOptions.masterTint = false;
    for (const PageObject &o : publication->objectsInPaintOrder(pageIndex)) {
        if (o.hidden || options.skip.contains(o.id))
            continue;
        paintObject(p, publication, o, pageOptions);
    }
}

namespace {

QImage renderSheet(const Doc::Publication *publication, const QSize &size,
                   const std::function<void(QPainter &, const Options &)> &body)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    if (!publication || size.isEmpty())
        return image;

    const Doc::PageSetup setup = publication->setup();
    if (setup.width <= 0 || setup.height <= 0)
        return image;

    const double scale =
        qMin(size.width() / setup.width, size.height() / setup.height);
    const QSizeF paper(setup.width * scale, setup.height * scale);

    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const QRectF sheet(QPointF((size.width() - paper.width()) / 2.0,
                               (size.height() - paper.height()) / 2.0),
                       paper);
    p.setPen(Qt::NoPen);
    p.setBrush(token("page", QColor("#ffffff")));
    p.drawRect(sheet);

    Options options;
    options.scale = scale;
    options.origin = sheet.topLeft();
    // A thumbnail is a picture of the printed page: no frame edges, no
    // guides, nothing that is only on the screen.
    options.frameEdges = false;
    p.setClipRect(sheet);
    body(p, options);
    p.setClipping(false);

    p.setPen(QPen(token("border-strong", QColor("#b4bcc5")), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(sheet.adjusted(0, 0, -1, -1));
    return image;
}

} // namespace

void paintMasterObjects(QPainter &p, const Doc::Publication *publication,
                        const QString &masterId, const Options &options)
{
    const Doc::Master *m = publication ? publication->master(masterId) : nullptr;
    if (!m)
        return;
    Options o = options;
    o.masterTint = false;
    o.pageIndex = -1; // a master has no page number of its own
    for (const PageObject &object : m->objects) {
        if (object.hidden || o.skip.contains(object.id))
            continue;
        paintObject(p, publication, object, o);
    }
}

QImage thumbnail(const Doc::Publication *publication, int pageIndex, const QSize &size)
{
    return renderSheet(publication, size, [&](QPainter &p, const Options &options) {
        Options o = options;
        o.pageIndex = pageIndex;
        paintPage(p, publication, pageIndex, o);
    });
}

QImage masterThumbnail(const Doc::Publication *publication, const QString &masterId,
                       const QSize &size)
{
    return renderSheet(publication, size, [&](QPainter &p, const Options &options) {
        paintMasterObjects(p, publication, masterId, options);
    });
}

} // namespace Render
