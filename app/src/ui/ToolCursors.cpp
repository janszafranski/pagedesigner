#include "ui/ToolCursors.h"

#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QRegularExpression>
#include <QSvgRenderer>
#include <QtMath>

namespace {

enum class Mark { Cross, IBeam, Zoom, Turn };

struct Recipe
{
    Mark mark = Mark::Cross;
    QString badge;   // icon id drawn on the tile, empty for none
    int zoomSign = 0; // +1 a plus in the glass, -1 a minus
    bool close = false; // the ring that says the next click closes an outline
};

Recipe recipeFor(const QString &name)
{
    if (name == QLatin1String("zoom-in"))
        return {Mark::Zoom, {}, +1};
    if (name == QLatin1String("zoom-out"))
        return {Mark::Zoom, {}, -1};
    if (name == QLatin1String("rotate-handle"))
        return {Mark::Turn, {}, 0};
    // The Polygonal Lasso where a click closes its outline: PhotoCraft's
    // close badge (polygon.rs `cursor()`, `CursorBadge::Close`), JAN-1060.
    if (name == QLatin1String("polygonal-lasso-close"))
        return {Mark::Cross, QStringLiteral("tool-polygonal-lasso"), 0, true};
    const QString icon = QStringLiteral("tool-") + name;
    const bool text = name == QLatin1String("frame-text")
        || name == QLatin1String("artistic-text");
    return {text ? Mark::IBeam : Mark::Cross,
            QFile::exists(QStringLiteral(":/assets/icons/%1.svg").arg(icon)) ? icon : QString(),
            0};
}

// Dark ink and the rail's accent, fixed rather than themed: the tile behind the
// icon is always white, because the cursor sits on the page and the page is
// paper whatever the theme of the window around it.
QByteArray inked(QByteArray svg)
{
    static const QRegularExpression base(QStringLiteral("var\\(\\s*--icon-base\\s*[^)]*\\)"));
    static const QRegularExpression accent(QStringLiteral("var\\(\\s*--icon-accent\\s*[^)]*\\)"));
    QString text = QString::fromUtf8(svg);
    text.replace(accent, QStringLiteral("#2f6fd0"));
    text.replace(base, QStringLiteral("#1d2329"));
    return text.toUtf8();
}

/** Stroke @a path black on a white halo, so the mark reads on any colour. */
void outlined(QPainter &p, const QPainterPath &path, qreal width = 1.0)
{
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Qt::white, width + 2.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    p.drawPath(path);
    p.setPen(QPen(Qt::black, width, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    p.drawPath(path);
}

// Wayland takes a whole-number buffer scale and nothing else (qtwayland's
// QWaylandInputDevice::setCursor truncates the ratio and rescales the hot spot
// to match), so the art is drawn at the ratio rounded *up*: crisp at 125% and
// 150%, and the same 32 logical pixels on screen.
qreal cursorRatio()
{
    const qreal dpr = qGuiApp ? qGuiApp->devicePixelRatio() : 1.0;
    return qMax(1, qCeil(dpr - 0.01));
}

} // namespace

namespace ToolCursors {

void turnArch(const QPointF &centre, qreal radius, QPainterPath *arc, QPainterPath *heads)
{
    // tool-rotate.svg: "M3.2 9.5A4.8 4.8 0 0 1 12.8 9.5", round (8, 9.5).
    const qreal k = radius / 4.8;
    const auto at = [&](qreal x, qreal y) {
        return centre + QPointF((x - 8.0) * k, (y - 9.5) * k);
    };
    if (arc) {
        *arc = QPainterPath();
        arc->moveTo(at(3.2, 9.5));
        // Qt's angles run anticlockwise from 3 o'clock, so 180° to 0° through
        // 90° is over the top.
        arc->arcTo(QRectF(centre.x() - radius, centre.y() - radius, 2 * radius, 2 * radius),
                   180, -180);
    }
    if (heads) {
        *heads = QPainterPath();
        heads->moveTo(at(2.3, 11.06));
        heads->lineTo(at(2.07, 8.85));
        heads->lineTo(at(4.33, 10.15));
        heads->closeSubpath();
        heads->moveTo(at(14.36, 10.4));
        heads->lineTo(at(12.15, 10.63));
        heads->lineTo(at(13.45, 8.37));
        heads->closeSubpath();
    }
}

QPoint hotSpot(const QString &name)
{
    switch (recipeFor(name).mark) {
    case Mark::IBeam:
        return {7, 10};
    case Mark::Zoom:
        return {9, 9};
    case Mark::Turn:
        return {13, 13};
    case Mark::Cross:
        break;
    }
    return {8, 8};
}

QCursor cursor(const QString &name)
{
    const qreal dpr = cursorRatio();
    static QHash<QString, QCursor> cache;
    const QString key = name + QLatin1Char('@') + QString::number(dpr);
    const auto hit = cache.constFind(key);
    if (hit != cache.cend())
        return *hit;

    const Recipe r = recipeFor(name);
    QPixmap pm(qRound(kSize * dpr), qRound(kSize * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, r.mark == Mark::Zoom || r.mark == Mark::Turn);

    // Half-pixel coordinates put a 1px line on exactly one column at 100%.
    QPainterPath mark;
    switch (r.mark) {
    case Mark::Cross:
        // Open at the centre, so the pixel being aimed at is not covered.
        mark.moveTo(8.5, 1.5);  mark.lineTo(8.5, 6.5);
        mark.moveTo(8.5, 10.5); mark.lineTo(8.5, 15.5);
        mark.moveTo(1.5, 8.5);  mark.lineTo(6.5, 8.5);
        mark.moveTo(10.5, 8.5); mark.lineTo(15.5, 8.5);
        outlined(p, mark);
        break;
    case Mark::Turn: {
        // JAN-1150: the Rotate tool's arch, round the hot spot. It was a
        // quarter circle with two arrows, the picture JAN-1035 replaced on
        // the rail and Jan still met every time he reached for the knob.
        QPainterPath arc, heads;
        turnArch(QPointF(13.0, 14.0), 9.0, &arc, &heads);
        outlined(p, arc, 1.8);
        p.setPen(QPen(Qt::white, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::black);
        p.drawPath(heads);
        p.setPen(Qt::NoPen);
        p.drawPath(heads);
        break;
    }
    case Mark::IBeam:
        mark.moveTo(4.5, 2.5);  mark.lineTo(10.5, 2.5);
        mark.moveTo(7.5, 2.5);  mark.lineTo(7.5, 18.5);
        mark.moveTo(4.5, 18.5); mark.lineTo(10.5, 18.5);
        outlined(p, mark);
        break;
    case Mark::Zoom: {
        QPainterPath handle;
        handle.moveTo(14.5, 14.5);
        handle.lineTo(21.0, 21.0);
        p.setPen(QPen(Qt::white, 6.0, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(handle);
        p.setPen(QPen(Qt::black, 3.5, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(handle);
        p.setPen(QPen(Qt::white, 4.0));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(9.5, 9.5), 6.5, 6.5);
        p.setPen(QPen(Qt::black, 1.6));
        p.setBrush(QColor(255, 255, 255, 200));
        p.drawEllipse(QPointF(9.5, 9.5), 6.5, 6.5);
        p.setPen(QPen(Qt::black, 1.6, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(QPointF(6.5, 9.5), QPointF(12.5, 9.5));
        if (r.zoomSign > 0)
            p.drawLine(QPointF(9.5, 6.5), QPointF(9.5, 12.5));
        break;
    }
    }

    if (!r.badge.isEmpty()) {
        QFile f(QStringLiteral(":/assets/icons/%1.svg").arg(r.badge));
        if (f.open(QIODevice::ReadOnly)) {
            QSvgRenderer svg(inked(f.readAll()));
            p.setRenderHint(QPainter::Antialiasing, true);
            const QRectF tile(13.5, 13.5, 18, 18);
            p.setPen(QPen(QColor(0x1d, 0x23, 0x29), 1.0));
            p.setBrush(Qt::white);
            p.drawRoundedRect(tile, 3, 3);
            // On whole pixels: the icons' 1-unit strokes sit on half units of
            // their 16px grid, so this puts each on one pixel column, not two.
            svg.render(&p, QRectF(14, 14, 16, 16));
        }
    }
    if (r.close) {
        p.setRenderHint(QPainter::Antialiasing, true);
        QPainterPath ring;
        ring.addEllipse(QPointF(12.5, 12.5), 2.5, 2.5);
        outlined(p, ring, 1.2);
    }
    p.end();

    // X11 hands the hot spot to the server untouched, against an image in
    // device pixels (QXcbCursor::createBitmapCursor); Wayland reads it as
    // logical. So the hot spot is scaled for xcb only.
    QPoint spot = hotSpot(name);
    if (QGuiApplication::platformName() == QLatin1String("xcb"))
        spot = (QPointF(spot) * dpr).toPoint();
    const QCursor c(pm, spot.x(), spot.y());
    cache.insert(key, c);
    return c;
}

} // namespace ToolCursors
