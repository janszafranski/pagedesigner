#include "Cutout.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QPainter>
#include <QQueue>

#include <algorithm>
#include <cmath>

namespace Pic {

namespace {

struct ModeName
{
    CutoutMode mode;
    const char *token;
};

const ModeName kModes[] = {
    {CutoutMode::Off, "off"},
    {CutoutMode::UniformColour, "uniform-colour"},
    {CutoutMode::ConnectedToEdge, "connected-to-edge"},
    {CutoutMode::Brushed, "brushed"},
    {CutoutMode::Object, "object"},
};

QImage asArgb(const QImage &image)
{
    return image.format() == QImage::Format_ARGB32 ? image
                                                   : image.convertToFormat(QImage::Format_ARGB32);
}

/** The distance between two colours, 0…1 over the diagonal of the RGB cube.
 *  Plain Euclidean RGB: a perceptual space would be better for judging whether
 *  two greens look alike, and worse for the thing this is used for, which is
 *  deciding whether a pixel is the same flat backdrop as its neighbour. */
double colourDistance(QRgb a, QRgb b)
{
    const double dr = qRed(a) - qRed(b);
    const double dg = qGreen(a) - qGreen(b);
    const double db = qBlue(a) - qBlue(b);
    return std::sqrt(dr * dr + dg * dg + db * db) / 441.6729559300637;
}

/** The mean colour under @a mask, or an invalid colour when the mask is
 *  empty. This is how a brush seeds a colour: a stroke over the backdrop says
 *  "this is the background", and what it means by that is the average of what
 *  it covered. */
QColor meanUnder(const QImage &image, const QImage &mask)
{
    long r = 0, g = 0, b = 0, n = 0;
    for (int y = 0; y < image.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        const uchar *m = mask.constScanLine(y);
        for (int x = 0; x < image.width(); ++x) {
            if (m[x] < 128)
                continue;
            r += qRed(line[x]);
            g += qGreen(line[x]);
            b += qBlue(line[x]);
            ++n;
        }
    }
    if (!n)
        return QColor();
    return QColor(int(r / n), int(g / n), int(b / n));
}

} // namespace

QString cutoutModeToken(CutoutMode mode)
{
    for (const ModeName &m : kModes)
        if (m.mode == mode)
            return QString::fromLatin1(m.token);
    return QStringLiteral("off");
}

CutoutMode cutoutModeFromToken(const QString &token, bool *ok)
{
    for (const ModeName &m : kModes) {
        if (token == QLatin1String(m.token)) {
            if (ok)
                *ok = true;
            return m.mode;
        }
    }
    if (ok)
        *ok = false;
    return CutoutMode::Off;
}

QColor sampleBackground(const QImage &image)
{
    if (image.isNull())
        return QColor();
    const QImage argb = asArgb(image);
    const int w = argb.width();
    const int h = argb.height();
    // A few pixels in from each corner, so a one-pixel dark border or a JPEG
    // artefact at the very edge does not decide it.
    const int inset = qBound(1, qMin(w, h) / 50, 8);
    const QPoint corners[4] = {QPoint(inset, inset), QPoint(w - 1 - inset, inset),
                               QPoint(inset, h - 1 - inset), QPoint(w - 1 - inset, h - 1 - inset)};
    QRgb samples[4];
    for (int i = 0; i < 4; ++i)
        samples[i] = argb.pixel(corners[i].x(), corners[i].y());

    // They have to agree. Two corners of a flat backdrop are within a hair of
    // each other; two corners of a landscape photograph are sky and grass, and
    // this says so by returning nothing rather than guessing.
    double worst = 0;
    for (int i = 0; i < 4; ++i)
        for (int j = i + 1; j < 4; ++j)
            worst = qMax(worst, colourDistance(samples[i], samples[j]));
    if (worst > 0.12)
        return QColor();

    long r = 0, g = 0, b = 0;
    for (QRgb s : samples) {
        r += qRed(s);
        g += qGreen(s);
        b += qBlue(s);
    }
    return QColor(int(r / 4), int(g / 4), int(b / 4));
}

QImage Cutout::alpha(const QImage &source) const
{
    QImage out(source.size(), QImage::Format_Grayscale8);
    if (out.isNull())
        return out;
    out.fill(255);
    if (mode == CutoutMode::Off)
        return out;

    const QImage image = asArgb(source);
    const int w = image.width();
    const int h = image.height();
    const QImage keepMask = keep.isEmpty() ? QImage() : keep.rasterise(image.size());
    const QImage discardMask = discard.isEmpty() ? QImage() : discard.rasterise(image.size());
    const double tol = qBound(0.0, tolerance, 1.0);

    if (mode == CutoutMode::Object) {
        // The object's outline and the keep brush are one mask already; the
        // discard brush is the only thing left to say.
        if (keepMask.isNull())
            out.fill(0);
        else
            out = keepMask.convertToFormat(QImage::Format_Grayscale8);
        if (!discardMask.isNull())
            for (int y = 0; y < h; ++y) {
                uchar *o = out.scanLine(y);
                const uchar *d = discardMask.constScanLine(y);
                for (int x = 0; x < w; ++x)
                    if (d[x] > 128)
                        o[x] = 0;
            }
    } else if (mode == CutoutMode::Brushed) {
        // Two seed colours — what the discard brush covered and what the keep
        // brush covered — and every pixel goes with whichever it is nearer.
        // That is the cheapest segmentation that actually does the job on the
        // case the brushes are for: a subject in front of a background that is
        // a different colour but not a flat one.
        const QColor away = discardMask.isNull() ? QColor() : meanUnder(image, discardMask);
        const QColor stay = keepMask.isNull() ? QColor() : meanUnder(image, keepMask);
        if (!away.isValid())
            return out; // nothing said to discard: nothing is cut out
        const QRgb awayRgb = away.rgb();
        const QRgb stayRgb = stay.isValid() ? stay.rgb() : qRgb(0, 0, 0);
        for (int y = 0; y < h; ++y) {
            const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            uchar *o = out.scanLine(y);
            const uchar *k = keepMask.isNull() ? nullptr : keepMask.constScanLine(y);
            const uchar *d = discardMask.isNull() ? nullptr : discardMask.constScanLine(y);
            for (int x = 0; x < w; ++x) {
                // A stroke is an instruction, not a hint: what the person
                // painted over is kept or discarded whatever the colour test
                // would have said.
                if (k && k[x] > 128) {
                    o[x] = 255;
                    continue;
                }
                if (d && d[x] > 128) {
                    o[x] = 0;
                    continue;
                }
                const double toAway = colourDistance(line[x], awayRgb);
                if (!stay.isValid()) {
                    o[x] = toAway <= tol ? 0 : 255;
                    continue;
                }
                const double toStay = colourDistance(line[x], stayRgb);
                o[x] = toAway < toStay ? 0 : 255;
            }
        }
    } else {
        QColor target = background;
        if (!target.isValid())
            target = sampleBackground(image);
        if (!target.isValid())
            return out; // no uniform background to remove: leave the picture alone
        const QRgb targetRgb = target.rgb();

        if (mode == CutoutMode::UniformColour) {
            for (int y = 0; y < h; ++y) {
                const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
                uchar *o = out.scanLine(y);
                for (int x = 0; x < w; ++x)
                    o[x] = colourDistance(line[x], targetRgb) <= tol ? 0 : 255;
            }
        } else {
            // Connected to the edge: a flood fill inwards from every border
            // pixel that matches. Iterative with an explicit queue, because a
            // recursive fill over a 24-megapixel photograph is a stack
            // overflow waiting for a large picture.
            QQueue<int> queue;
            QVector<bool> seen(w * h, false);
            const auto consider = [&](int x, int y) {
                const int index = y * w + x;
                if (seen[index])
                    return;
                seen[index] = true;
                const QRgb p = reinterpret_cast<const QRgb *>(image.constScanLine(y))[x];
                if (colourDistance(p, targetRgb) > tol)
                    return;
                out.scanLine(y)[x] = 0;
                queue.enqueue(index);
            };
            for (int x = 0; x < w; ++x) {
                consider(x, 0);
                consider(x, h - 1);
            }
            for (int y = 0; y < h; ++y) {
                consider(0, y);
                consider(w - 1, y);
            }
            while (!queue.isEmpty()) {
                const int index = queue.dequeue();
                const int x = index % w;
                const int y = index / w;
                if (x > 0)
                    consider(x - 1, y);
                if (x < w - 1)
                    consider(x + 1, y);
                if (y > 0)
                    consider(x, y - 1);
                if (y < h - 1)
                    consider(x, y + 1);
            }
        }

        // The brushes override the colour test in the colour modes too, which
        // is what makes them a correction to a one-click removal rather than a
        // separate mode a person has to choose first.
        if (!keepMask.isNull() || !discardMask.isNull()) {
            for (int y = 0; y < h; ++y) {
                uchar *o = out.scanLine(y);
                const uchar *k = keepMask.isNull() ? nullptr : keepMask.constScanLine(y);
                const uchar *d = discardMask.isNull() ? nullptr : discardMask.constScanLine(y);
                for (int x = 0; x < w; ++x) {
                    if (k && k[x] > 128)
                        o[x] = 255;
                    else if (d && d[x] > 128)
                        o[x] = 0;
                }
            }
        }
    }

    if (feather > 0)
        featherMask(out, int(qRound(feather * qMax(w, h))));
    return out;
}

QImage Cutout::apply(const QImage &source) const
{
    if (!isOn() || source.isNull())
        return source;
    const QImage mask = alpha(source);
    if (mask.isNull())
        return source;

    QImage out = asArgb(source);
    for (int y = 0; y < out.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        const uchar *m = mask.constScanLine(y);
        for (int x = 0; x < out.width(); ++x) {
            const int a = qAlpha(line[x]) * m[x] / 255;
            line[x] = qRgba(qRed(line[x]), qGreen(line[x]), qBlue(line[x]), a);
        }
    }

    if (matte.isValid()) {
        // The matte is a colour laid *under* the cut-out picture, not over it
        // — so the subject's soft edge blends into the matte rather than being
        // ringed by whatever it used to sit on.
        QImage composed(out.size(), QImage::Format_ARGB32);
        composed.fill(matte);
        QPainter p(&composed);
        p.drawImage(0, 0, out);
        p.end();
        return composed;
    }
    return out;
}

QString Cutout::fingerprint() const
{
    if (!isOn())
        return QString();
    const QByteArray json = QJsonDocument(toJson()).toJson(QJsonDocument::Compact);
    return QString::fromLatin1(
        QCryptographicHash::hash(json, QCryptographicHash::Sha1).toHex().left(16));
}

QJsonObject Cutout::toJson() const
{
    QJsonObject o;
    if (mode == CutoutMode::Off)
        return o;
    o[QStringLiteral("mode")] = cutoutModeToken(mode);
    if (background.isValid())
        o[QStringLiteral("background")] = background.name();
    o[QStringLiteral("tolerance")] = tolerance;
    const QJsonObject keepJson = keep.toJson();
    if (!keepJson.isEmpty())
        o[QStringLiteral("keep")] = keepJson;
    const QJsonObject discardJson = discard.toJson();
    if (!discardJson.isEmpty())
        o[QStringLiteral("discard")] = discardJson;
    if (feather > 0)
        o[QStringLiteral("feather")] = feather;
    if (matte.isValid())
        o[QStringLiteral("matte")] = matte.name();
    return o;
}

Cutout Cutout::fromJson(const QJsonObject &o)
{
    Cutout cutout;
    if (o.isEmpty())
        return cutout;
    cutout.mode = cutoutModeFromToken(o.value(QStringLiteral("mode")).toString());
    const QString background = o.value(QStringLiteral("background")).toString();
    if (!background.isEmpty())
        cutout.background = QColor(background);
    cutout.tolerance = o.value(QStringLiteral("tolerance")).toDouble(0.15);
    cutout.keep = Mask::fromJson(o.value(QStringLiteral("keep")).toObject());
    cutout.discard = Mask::fromJson(o.value(QStringLiteral("discard")).toObject());
    cutout.feather = o.value(QStringLiteral("feather")).toDouble(0);
    const QString matte = o.value(QStringLiteral("matte")).toString();
    if (!matte.isEmpty())
        cutout.matte = QColor(matte);
    return cutout;
}

} // namespace Pic
