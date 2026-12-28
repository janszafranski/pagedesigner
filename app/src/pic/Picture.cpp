#include "Picture.h"

#include <QCryptographicHash>
#include <QJsonDocument>

#include <cmath>

namespace Pic {

namespace {

struct FitName
{
    Fit fit;
    const char *token;
    const char *label;
};

const FitName kFits[] = {
    {Fit::ScaleToMinimum, "scale-to-minimum", "Scale to Minimum"},
    {Fit::ScaleToMaximum, "scale-to-maximum", "Scale to Maximum"},
    {Fit::StretchToFit, "stretch-to-fit", "Stretch to Fit"},
    {Fit::NoScale, "no-scale", "No Scale"},
};

/** The content rectangle before pan and zoom: the fit and the alignment
 *  alone. Separated out because `clampPan()` needs it without the pan it is
 *  about to work out. */
QRectF placed(const QRectF &frame, const QSizeF &natural, const Settings &settings)
{
    QSizeF size = natural;
    switch (settings.fit) {
    case Fit::ScaleToMinimum:
        size.scale(frame.size(), Qt::KeepAspectRatio);
        break;
    case Fit::ScaleToMaximum:
        size.scale(frame.size(), Qt::KeepAspectRatioByExpanding);
        break;
    case Fit::StretchToFit:
        size = frame.size();
        break;
    case Fit::NoScale:
        break;
    }
    size = QSizeF(size.width() * settings.zoom, size.height() * settings.zoom);

    // The alignment decides where the slack goes. Centre is the default and
    // the only one that is right for a filling picture; the other five matter
    // for a letterboxed one and for No Scale.
    double x = frame.left() + (frame.width() - size.width()) / 2.0;
    if (settings.alignment & Qt::AlignLeft)
        x = frame.left();
    else if (settings.alignment & Qt::AlignRight)
        x = frame.right() - size.width();
    double y = frame.top() + (frame.height() - size.height()) / 2.0;
    if (settings.alignment & Qt::AlignTop)
        y = frame.top();
    else if (settings.alignment & Qt::AlignBottom)
        y = frame.bottom() - size.height();

    return QRectF(QPointF(x, y), size);
}

} // namespace

QString fitToken(Fit fit)
{
    for (const FitName &f : kFits)
        if (f.fit == fit)
            return QString::fromLatin1(f.token);
    return QStringLiteral("scale-to-maximum");
}

Fit fitFromToken(const QString &token, bool *ok)
{
    for (const FitName &f : kFits) {
        if (token == QLatin1String(f.token)) {
            if (ok)
                *ok = true;
            return f.fit;
        }
    }
    if (ok)
        *ok = false;
    return Fit::ScaleToMaximum;
}

QString fitName(Fit fit)
{
    for (const FitName &f : kFits)
        if (f.fit == fit)
            return QString::fromLatin1(f.label);
    return QString();
}

QString linkToken(Link link)
{
    return link == Link::Embedded ? QStringLiteral("embedded") : QStringLiteral("linked");
}

Link linkFromToken(const QString &token, bool *ok)
{
    const bool embedded = token == QLatin1String("embedded");
    if (ok)
        *ok = embedded || token == QLatin1String("linked");
    return embedded ? Link::Embedded : Link::Linked;
}

bool Settings::isUntouched() const
{
    return filters.isIdentity() && !cutout.isOn() && qFuzzyIsNull(straighten);
}

QString Settings::fingerprint() const
{
    if (isUntouched())
        return QString();
    QJsonObject o;
    o[QStringLiteral("filters")] = filters.toJson();
    o[QStringLiteral("cutout")] = cutout.toJson();
    o[QStringLiteral("straighten")] = straighten;
    const QByteArray json = QJsonDocument(o).toJson(QJsonDocument::Compact);
    return QString::fromLatin1(
        QCryptographicHash::hash(json, QCryptographicHash::Sha1).toHex().left(16));
}

QJsonObject Settings::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("link")] = linkToken(link);
    o[QStringLiteral("fit")] = fitToken(fit);
    o[QStringLiteral("alignment")] = int(alignment);
    if (!pan.isNull()) {
        o[QStringLiteral("panX")] = pan.x();
        o[QStringLiteral("panY")] = pan.y();
    }
    if (!qFuzzyCompare(zoom, 1.0))
        o[QStringLiteral("zoom")] = zoom;
    if (!qFuzzyIsNull(straighten))
        o[QStringLiteral("straighten")] = straighten;
    if (!qFuzzyIsNull(cropFeather))
        o[QStringLiteral("cropFeather")] = cropFeather;
    const QJsonObject filtersJson = filters.toJson();
    if (!filtersJson.isEmpty())
        o[QStringLiteral("filters")] = filtersJson;
    const QJsonObject cutoutJson = cutout.toJson();
    if (!cutoutJson.isEmpty())
        o[QStringLiteral("cutout")] = cutoutJson;
    if (fileSize)
        o[QStringLiteral("fileSize")] = double(fileSize);
    if (fileModified)
        o[QStringLiteral("fileModified")] = double(fileModified);
    if (pixelWidth && pixelHeight) {
        o[QStringLiteral("pixelWidth")] = pixelWidth;
        o[QStringLiteral("pixelHeight")] = pixelHeight;
    }
    return o;
}

Settings Settings::fromJson(const QJsonObject &o)
{
    Settings settings;
    if (o.isEmpty())
        return settings;
    settings.link = linkFromToken(o.value(QStringLiteral("link")).toString());
    settings.fit = fitFromToken(o.value(QStringLiteral("fit")).toString());
    if (o.contains(QStringLiteral("alignment")))
        settings.alignment = Qt::Alignment(o.value(QStringLiteral("alignment")).toInt());
    settings.pan = QPointF(o.value(QStringLiteral("panX")).toDouble(0),
                           o.value(QStringLiteral("panY")).toDouble(0));
    settings.zoom = o.value(QStringLiteral("zoom")).toDouble(1.0);
    settings.straighten = o.value(QStringLiteral("straighten")).toDouble(0);
    settings.cropFeather = o.value(QStringLiteral("cropFeather")).toDouble(0);
    settings.filters = Stack::fromJson(o.value(QStringLiteral("filters")).toObject());
    settings.cutout = Cutout::fromJson(o.value(QStringLiteral("cutout")).toObject());
    settings.fileSize = qint64(o.value(QStringLiteral("fileSize")).toDouble(0));
    settings.fileModified = qint64(o.value(QStringLiteral("fileModified")).toDouble(0));
    settings.pixelWidth = o.value(QStringLiteral("pixelWidth")).toInt(0);
    settings.pixelHeight = o.value(QStringLiteral("pixelHeight")).toInt(0);
    return settings;
}

const QVector<FrameShape> &frameShapes()
{
    // §9.16's list, in its order. The twelve with a `shapeId` are Smart
    // Shapes; the arch and the bevel draw themselves in frameShapePath().
    static const QVector<FrameShape> table = {
        {QStringLiteral("rectangle-frame"), QStringLiteral("Rectangle"), QString(), {}},
        // A rounded frame is the rectangle shape with its corner radius turned
        // up, which is exactly what a Smart Shape parameter is for.
        {QStringLiteral("rounded-frame"), QStringLiteral("Rounded"),
         QStringLiteral("rectangle"), {0.35}},
        {QStringLiteral("ellipse-frame"), QStringLiteral("Ellipse"),
         QStringLiteral("ellipse"), {}},
        {QStringLiteral("diamond-frame"), QStringLiteral("Diamond"),
         QStringLiteral("diamond"), {}},
        {QStringLiteral("hexagon-frame"), QStringLiteral("Hexagon"),
         QStringLiteral("hexagon"), {}},
        {QStringLiteral("star-5-frame"), QStringLiteral("Star 5"),
         QStringLiteral("star-5"), {}},
        {QStringLiteral("heart-frame"), QStringLiteral("Heart"), QStringLiteral("heart"), {}},
        {QStringLiteral("arch-frame"), QStringLiteral("Arch"), QString(), {}},
        {QStringLiteral("bevel-frame"), QStringLiteral("Bevel"), QString(), {}},
        {QStringLiteral("chevron-frame"), QStringLiteral("Chevron"),
         QStringLiteral("chevron"), {}},
        {QStringLiteral("cloud-frame"), QStringLiteral("Cloud"), QStringLiteral("cloud"), {}},
        {QStringLiteral("pennant-frame"), QStringLiteral("Pennant"),
         QStringLiteral("pennant"), {}},
        {QStringLiteral("seal-frame"), QStringLiteral("Seal"), QStringLiteral("seal"), {}},
        {QStringLiteral("speech-bubble-frame"), QStringLiteral("Speech Bubble"),
         QStringLiteral("speech-bubble"), {}},
    };
    return table;
}

const FrameShape *frameShape(const QString &id)
{
    for (const FrameShape &shape : frameShapes())
        if (shape.id == id)
            return &shape;
    return nullptr;
}

QPainterPath frameShapePath(const QString &id, const QSizeF &size)
{
    QPainterPath path;
    if (size.isEmpty())
        return path;
    const double w = size.width();
    const double h = size.height();

    if (id == QLatin1String("arch-frame")) {
        // A semicircular head on straight sides — a window, which is what a
        // photograph in an arch frame is meant to read as. The head is half
        // the width tall, or the whole height when the frame is wider than it
        // is tall and there would be no sides left.
        const double head = qMin(w / 2.0, h);
        path.moveTo(0, h);
        path.lineTo(0, head);
        path.arcTo(QRectF(0, 0, w, head * 2.0), 180, -180);
        path.lineTo(w, h);
        path.closeSubpath();
        return path;
    }
    if (id == QLatin1String("bevel-frame")) {
        // A rectangle with its corners cut off: an octagon whose cut is an
        // eighth of the shorter side.
        const double cut = qMin(w, h) / 8.0;
        path.moveTo(cut, 0);
        path.lineTo(w - cut, 0);
        path.lineTo(w, cut);
        path.lineTo(w, h - cut);
        path.lineTo(w - cut, h);
        path.lineTo(cut, h);
        path.lineTo(0, h - cut);
        path.lineTo(0, cut);
        path.closeSubpath();
        return path;
    }
    return path;
}

QRectF contentRect(const QRectF &frame, const QSizeF &natural, const Settings &settings)
{
    if (natural.isEmpty() || frame.isEmpty())
        return frame;
    return placed(frame, natural, settings).translated(settings.pan);
}

void cropAmounts(const QRectF &frame, const QSizeF &natural, const Settings &settings,
                 double *left, double *right, double *top, double *bottom)
{
    const QRectF content = contentRect(frame, natural, settings);
    if (left)
        *left = frame.left() - content.left();
    if (right)
        *right = content.right() - frame.right();
    if (top)
        *top = frame.top() - content.top();
    if (bottom)
        *bottom = content.bottom() - frame.bottom();
}

QPointF panForCrop(const QRectF &frame, const QSizeF &natural, const Settings &settings,
                   Qt::Edge edge, double crop)
{
    double left = 0, right = 0, top = 0, bottom = 0;
    cropAmounts(frame, natural, settings, &left, &right, &top, &bottom);
    QPointF pan = settings.pan;
    switch (edge) {
    case Qt::LeftEdge:
        pan.setX(pan.x() - (crop - left));
        break;
    case Qt::RightEdge:
        pan.setX(pan.x() + (crop - right));
        break;
    case Qt::TopEdge:
        pan.setY(pan.y() - (crop - top));
        break;
    case Qt::BottomEdge:
        pan.setY(pan.y() + (crop - bottom));
        break;
    }
    return pan;
}

double effectiveDpi(const QRectF &frame, const QSizeF &natural, const Settings &settings)
{
    if (!settings.pixelWidth || !settings.pixelHeight)
        return 0.0;
    const QRectF content = contentRect(frame, natural, settings);
    if (content.width() <= 0 || content.height() <= 0)
        return 0.0;
    // 72 points to the inch. The lower of the two axes is the honest number:
    // a picture stretched wide is as coarse as its worst direction.
    const double across = settings.pixelWidth * 72.0 / content.width();
    const double down = settings.pixelHeight * 72.0 / content.height();
    return qMin(across, down);
}

QPointF clampPan(const QRectF &frame, const QSizeF &natural, const Settings &settings)
{
    if (natural.isEmpty() || frame.isEmpty())
        return settings.pan;
    const QRectF base = placed(frame, natural, settings);
    QPointF pan = settings.pan;
    // Only a picture that is bigger than its frame has anywhere to go. One
    // that is smaller is positioned by its alignment, and panning it is how a
    // person nudges it off centre — so it is left alone.
    //
    // The two bounds are: the content's left may not come right of the
    // frame's left, and its right may not come left of the frame's right.
    if (base.width() >= frame.width()) {
        pan.setX(qBound(frame.right() - base.right(), pan.x(), frame.left() - base.left()));
    }
    if (base.height() >= frame.height()) {
        pan.setY(qBound(frame.bottom() - base.bottom(), pan.y(), frame.top() - base.top()));
    }
    return pan;
}

Settings keepContent(const QRectF &frame, const QSizeF &natural, const Settings &settings,
                     const QRectF &content)
{
    Settings kept = settings;
    if (natural.isEmpty() || frame.isEmpty() || content.isEmpty())
        return kept;
    // The fit works the size out from the frame, so a frame that changes size
    // changes the content's size with it unless the zoom makes up the
    // difference. Worked out at zoom 1 and then scaled, because the zoom
    // multiplies whatever the fit gave.
    kept.zoom = 1.0;
    kept.pan = QPointF();
    const QRectF unzoomed = placed(frame, natural, kept);
    if (unzoomed.isEmpty())
        return settings;
    // The two ratios are the same for every fit but Stretch to Fit, whose
    // aspect follows the frame and so cannot be kept by one zoom; the larger
    // keeps the content covering what it covered.
    kept.zoom = qMax(content.width() / unzoomed.width(), content.height() / unzoomed.height());
    kept.pan = content.topLeft() - placed(frame, natural, kept).topLeft();
    return kept;
}

} // namespace Pic
