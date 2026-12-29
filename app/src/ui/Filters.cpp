#include "Filters.h"

#include "Paint.h"

#include <QLinearGradient>
#include <QPainterPath>
#include <QtMath>

#include <algorithm>

using Doc::Effect;
using Doc::EffectKind;

namespace Filters {
namespace {

double clamp01(double v)
{
    return std::clamp(v, 0.0, 1.0);
}

/** The mask grown by @a pixels: what a glow and an outline are built on.
 *
 *  Done with the distance transform rather than by blurring and thresholding,
 *  because a threshold on a blur rounds off corners by an amount that depends
 *  on the blur radius — so a 2pt outline and a 20pt outline would have
 *  differently shaped corners. */
QImage grown(const QImage &mask, double pixels)
{
    if (pixels <= 0.5)
        return mask;
    const QVector<float> outside = Paint::distanceOutside(mask);
    QImage out(mask.size(), QImage::Format_Grayscale8);
    const double r = pixels;
    for (int y = 0; y < mask.height(); ++y) {
        const uchar *in = mask.constScanLine(y);
        uchar *line = out.scanLine(y);
        for (int x = 0; x < mask.width(); ++x) {
            if (in[x] >= 128) {
                line[x] = 255;
                continue;
            }
            const double d = outside[size_t(y) * mask.width() + x];
            // One pixel of softness at the new edge, so a grown mask is
            // antialiased rather than jagged.
            line[x] = uchar(clamp01(r - d + 0.5) * 255.0);
        }
    }
    return out;
}

/** @a a with @a b multiplied into its alpha — "keep only where both are". */
QImage intersect(const QImage &a, const QImage &b)
{
    QImage out = a;
    for (int y = 0; y < out.height(); ++y) {
        uchar *line = out.scanLine(y);
        const uchar *other = b.constScanLine(y);
        for (int x = 0; x < out.width(); ++x)
            line[x] = uchar(line[x] * other[x] / 255);
    }
    return out;
}

QImage inverted(const QImage &mask)
{
    QImage out = mask;
    for (int y = 0; y < out.height(); ++y) {
        uchar *line = out.scanLine(y);
        for (int x = 0; x < out.width(); ++x)
            line[x] = uchar(255 - line[x]);
    }
    return out;
}

/** The transform a shadow is cast under (§9.28's scaling and skew). */
QTransform shadowTransform(const Effect &e, const QRectF &box, double scale)
{
    QTransform t;
    const double sx = std::max(0.01, e.scaleX / 100.0);
    const double sy = std::max(0.01, e.scaleY / 100.0);
    // A basic shadow is scaled about the object's centre; a skewed one about
    // the foot of the object, because that is where a shadow is attached to
    // the thing casting it.
    const QPointF anchor = e.skewed ? QPointF(box.center().x(), box.bottom())
                                    : box.center();
    t.translate(anchor.x() + e.offsetX * scale, anchor.y() + e.offsetY * scale);
    if (e.skewed && !qFuzzyIsNull(e.shear))
        t.shear(qTan(qDegreesToRadians(std::clamp(e.shear, -89.0, 89.0))), 0);
    t.scale(sx, sy);
    t.translate(-anchor.x(), -anchor.y());
    return t;
}

/** One light's direction, in the painter's coordinates (y down). */
void lightDirection(const Doc::Light &light, double out[3])
{
    const double az = qDegreesToRadians(light.angle);
    const double el = qDegreesToRadians(std::clamp(light.elevation, 0.0, 90.0));
    out[0] = std::cos(az) * std::cos(el);
    out[1] = -std::sin(az) * std::cos(el);
    out[2] = std::sin(el);
}

/** A height field for the 3D pass, 0…1, and whether there is one at all. */
QVector<float> heightField(const QImage &mask, const QRectF &box, const Doc::Effects3D &e,
                           double scale, const Doc::Publication *publication)
{
    const int w = mask.width();
    const int h = mask.height();
    QVector<float> height(size_t(w) * h, 0.0f);
    if (w == 0 || h == 0)
        return height;

    const QVector<float> inside = Paint::distanceInside(mask);
    // How far in the bevel reaches, in pixels. The depth is in points and the
    // mask is in painter pixels, so the scale is what connects them.
    const double reachPixels = std::max(1.0, e.depth * scale);

    QImage mapImage;
    if (e.surface == Doc::Surface3D::BumpMap && !e.map.isEmpty()) {
        mapImage = Paint::bitmapFor(e.map, mask.size(), publication);
        if (!mapImage.isNull())
            mapImage = mapImage.convertToFormat(QImage::Format_Grayscale8);
    }

    for (int y = 0; y < h; ++y) {
        const uchar *line = mask.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            if (line[x] < 8)
                continue;
            double value = 0;
            if (e.lathe != Doc::Lathe::None) {
                // A lathe is a solid of revolution: the profile gives the
                // radius at each point down the object, and the height at a
                // point across it is the surface of that solid — which is
                // what makes a turned cork look turned rather than embossed.
                const double along = box.height() > 0
                    ? clamp01((y - box.top()) / box.height())
                    : 0.5;
                const double across = box.width() > 0
                    ? (x - box.center().x()) / (box.width() / 2.0)
                    : 0.0;
                const double radius = std::max(0.01, Doc::latheProfile(e.lathe, along));
                const double u = std::abs(across) / radius;
                value = u >= 1.0 ? 0.0 : std::sqrt(1.0 - u * u);
            } else {
                const double t = clamp01(inside[size_t(y) * w + x] / reachPixels);
                value = Doc::bevelProfile(e.bevel, t);
            }

            switch (e.surface) {
            case Doc::Surface3D::BumpFunction: {
                const double u = box.width() > 0 ? (x - box.left()) / box.width() : 0;
                const double v = box.height() > 0 ? (y - box.top()) / box.height() : 0;
                // The function adds peaks and valleys to the surface it is on,
                // rather than replacing it.
                value = clamp01(value * 0.6
                                + 0.4 * Doc::surfaceFunction(e.function, u, v, e.mapScale));
                break;
            }
            case Doc::Surface3D::BumpMap:
                if (!mapImage.isNull())
                    value = clamp01(value * 0.6
                                    + 0.4 * mapImage.constScanLine(y)[x] / 255.0);
                break;
            default:
                break;
            }
            height[size_t(y) * w + x] = float(value);
        }
    }

    // `X5` p. 209: "larger blur sizes give the impression of broader, more
    // gradual changes in height", and the dialog links blur to depth unless
    // the "+" is clicked.
    const double blurPixels = e.blur / 100.0 * reachPixels * (e.linked ? 1.0 : 0.5);
    if (blurPixels >= 1.0) {
        QImage field(mask.size(), QImage::Format_Grayscale8);
        for (int y = 0; y < h; ++y) {
            uchar *line = field.scanLine(y);
            for (int x = 0; x < w; ++x)
                line[x] = uchar(height[size_t(y) * w + x] * 255.0f);
        }
        Paint::blur(field, blurPixels);
        for (int y = 0; y < h; ++y) {
            const uchar *line = field.constScanLine(y);
            for (int x = 0; x < w; ++x)
                height[size_t(y) * w + x] = line[x] / 255.0f;
        }
    }
    return height;
}

} // namespace

QMarginsF reach(const Doc::Effects &effects, double scale)
{
    double left = 0;
    double right = 0;
    double top = 0;
    double bottom = 0;
    if (!effects.on)
        return QMarginsF();

    for (const Effect &e : effects.twoD) {
        if (!e.on)
            continue;
        const double blur = e.blur * scale;
        const double size = e.size * scale;
        switch (e.kind) {
        case EffectKind::DropShadow: {
            // Room for the blur **and** for the offset, on every side. The
            // blur happens where the object is and the whole layer is moved
            // afterwards, so a side that the shadow does not reach still needs
            // the blur's room — otherwise the fade is cut off against the edge
            // of the layer and the shadow has a straight line down it.
            // An echo's farthest copy is `copies` offsets away.
            const double dx = e.offsetX * scale * std::max(1, e.copies);
            const double dy = e.offsetY * scale * std::max(1, e.copies);
            left = std::max(left, blur + 2 + std::max(0.0, -dx));
            right = std::max(right, blur + 2 + std::max(0.0, dx));
            top = std::max(top, blur + 2 + std::max(0.0, -dy));
            bottom = std::max(bottom, blur + 2 + std::max(0.0, dy));
            break;
        }
        case EffectKind::OuterGlow:
        case EffectKind::OuterBevel:
        case EffectKind::Outline:
        case EffectKind::BackgroundBox:
            left = std::max(left, size + blur + 2);
            right = std::max(right, size + blur + 2);
            top = std::max(top, size + blur + 2);
            bottom = std::max(bottom, size + blur + 2);
            break;
        case EffectKind::GaussianBlur:
        case EffectKind::ZoomBlur:
        case EffectKind::RadialBlur:
        case EffectKind::MotionBlur:
        case EffectKind::Feather:
            left = std::max(left, blur + 2);
            right = std::max(right, blur + 2);
            top = std::max(top, blur + 2);
            bottom = std::max(bottom, blur + 2);
            break;
        case EffectKind::Reflection:
            // The height is a fraction of the object, so the room it needs is
            // worked out by the caller against the box; a generous constant
            // here would be wrong at both ends. Reported as the object's own
            // height, which `Render` scales.
            bottom = std::max(bottom, 0.0);
            break;
        default:
            break;
        }
    }
    if (effects.threeD.isSet()) {
        // A 3D surface is drawn inside the object, but its lighting can throw
        // a little beyond the edge once the height field is blurred.
        const double room = effects.threeD.depth * scale * 0.5 + 2;
        left = std::max(left, room);
        right = std::max(right, room);
        top = std::max(top, room);
        bottom = std::max(bottom, room);
    }
    return QMarginsF(left, top, right, bottom);
}

QImage apply3D(const QImage &object, const Doc::Effects3D &effects, const Ink::Context &ink,
               double scale, const Doc::Publication *publication)
{
    if (object.isNull() || !effects.isSet())
        return object;

    QImage out = object.convertToFormat(QImage::Format_ARGB32);
    const QImage mask = Paint::alphaOf(out);
    const QRectF box(0, 0, out.width(), out.height());
    const QVector<float> height = heightField(mask, box, effects, scale, publication);
    const int w = out.width();
    const int h = out.height();

    QVector<Doc::Light> lights = effects.effectiveLights();
    QVector<double> directions;
    QVector<QColor> colours;
    for (const Doc::Light &light : lights) {
        double d[3];
        lightDirection(light, d);
        directions << d[0] << d[1] << d[2];
        colours.append(Ink::display(light.colour, ink));
    }

    QImage reflection;
    if (effects.surface == Doc::Surface3D::ReflectionMap && !effects.map.isEmpty())
        reflection = Paint::bitmapFor(effects.map, QSize(128, 128), publication)
                         .convertToFormat(QImage::Format_ARGB32);
    QImage pattern;
    if (effects.surface == Doc::Surface3D::PatternMap && !effects.map.isEmpty())
        pattern = Paint::bitmapFor(effects.map, out.size(), publication)
                      .convertToFormat(QImage::Format_ARGB32);

    // How steep the surface is: the height field is 0…1, so the gradient has
    // to be scaled by the depth to mean anything in the lighting.
    const double relief = std::max(0.5, effects.depth * scale * 0.5);

    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const int alpha = qAlpha(line[x]);
            if (alpha == 0)
                continue;

            // The surface normal from the height field's slope.
            const auto at = [&height, w, h](int px, int py) {
                return double(height[size_t(std::clamp(py, 0, h - 1)) * w
                                     + std::clamp(px, 0, w - 1)]);
            };
            const double dx = (at(x + 1, y) - at(x - 1, y)) * relief;
            const double dy = (at(x, y + 1) - at(x, y - 1)) * relief;
            double n[3] = {-dx, -dy, 1.0};
            const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            n[0] /= length;
            n[1] /= length;
            n[2] /= length;

            double r = qRed(line[x]) / 255.0;
            double g = qGreen(line[x]) / 255.0;
            double b = qBlue(line[x]) / 255.0;
            // Premultiplied input would darken the lighting, so the colour is
            // taken straight (the image was converted to ARGB32 above).
            if (effects.surface == Doc::Surface3D::PatternFunction) {
                // A pattern map varies the colour rather than the height.
                const double u = w > 0 ? double(x) / w : 0;
                const double v = h > 0 ? double(y) / h : 0;
                const double f =
                    Doc::surfaceFunction(effects.function, u, v, effects.mapScale);
                const double mix = 0.5 + 0.5 * f;
                r *= mix;
                g *= mix;
                b *= mix;
            } else if (!pattern.isNull()) {
                const QRgb p = reinterpret_cast<const QRgb *>(pattern.constScanLine(y))[x];
                const double mix = qGray(p) / 255.0 * 0.5 + 0.5;
                r *= mix;
                g *= mix;
                b *= mix;
            }

            double litR = r * effects.ambient;
            double litG = g * effects.ambient;
            double litB = b * effects.ambient;
            double specular = 0;
            QColor specularColour(Qt::white);

            for (int i = 0; i < lights.size(); ++i) {
                const double *d = directions.constData() + i * 3;
                const double diffuse = std::max(0.0, n[0] * d[0] + n[1] * d[1] + n[2] * d[2]);
                const double strength = diffuse * effects.diffuse * lights[i].intensity;
                const QColor &lc = colours[i];
                litR += r * strength * lc.redF();
                litG += g * strength * lc.greenF();
                litB += b * strength * lc.blueF();

                // Phong's reflected ray against the viewer, who is straight
                // ahead: the gloss is the exponent.
                const double dot = n[0] * d[0] + n[1] * d[1] + n[2] * d[2];
                const double rz = 2.0 * dot * n[2] - d[2];
                const double shininess = 2.0 + effects.gloss * 120.0;
                const double s = std::pow(std::max(0.0, rz), shininess) * effects.specular
                    * lights[i].intensity;
                if (s > specular) {
                    specular = s;
                    specularColour = lc;
                }
            }

            if (!reflection.isNull() && effects.reflection > 0) {
                // The reflection map is wrapped on: the normal's x and y pick
                // a point in it, which is the cheap environment map every
                // renderer uses and is exactly what `X5` p. 211 describes.
                const int rx = std::clamp(int((n[0] * 0.5 + 0.5) * (reflection.width() - 1)),
                                          0, reflection.width() - 1);
                const int ry = std::clamp(int((n[1] * 0.5 + 0.5) * (reflection.height() - 1)),
                                          0, reflection.height() - 1);
                const QRgb sample =
                    reinterpret_cast<const QRgb *>(reflection.constScanLine(ry))[rx];
                const double k = effects.reflection;
                litR = litR * (1 - k) + qRed(sample) / 255.0 * k;
                litG = litG * (1 - k) + qGreen(sample) / 255.0 * k;
                litB = litB * (1 - k) + qBlue(sample) / 255.0 * k;
            }

            litR += specular * specularColour.redF();
            litG += specular * specularColour.greenF();
            litB += specular * specularColour.blueF();

            // 3D transparency: the flat areas and the reflective edges
            // independently, which is what makes glass look like glass
            // (`X5` p. 210). "Flat" is a normal facing the viewer.
            double a = alpha / 255.0;
            if (effects.transparency > 0 || effects.edgeTransparency > 0) {
                const double flatness = clamp01(n[2]);
                const double clear = effects.transparency * flatness
                    + effects.edgeTransparency * (1.0 - flatness);
                a *= clamp01(1.0 - clear);
            }

            const int ir = int(clamp01(litR) * 255.0);
            const int ig = int(clamp01(litG) * 255.0);
            const int ib = int(clamp01(litB) * 255.0);
            line[x] = qRgba(ir, ig, ib, int(clamp01(a) * 255.0));
        }
    }
    return out.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

QImage apply(const QImage &object, const QRectF &localBox, const Doc::Effects &effects,
             const Ink::Context &ink, double scale, const Doc::Publication *publication)
{
    if (object.isNull() || !effects.isActive())
        return object;

    // The object's own coverage, which every effect is a function of.
    QImage content = object.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const QImage mask = Paint::alphaOf(content);

    QImage result(content.size(), QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);
    QPainter p(&result);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const auto effectOf = [&effects](EffectKind kind) -> const Effect * {
        const Effect *e = effects.effect(kind);
        return e && e->on ? e : nullptr;
    };

    // --- behind the object ------------------------------------------------

    if (const Effect *e = effectOf(EffectKind::BackgroundBox)) {
        // The object's own box, padded, with rounded corners: it follows the
        // text's size because the box is the text's (hugArtisticText()).
        const double pad = e->size * scale;
        const QRectF box = localBox.adjusted(-pad, -pad, pad, pad);
        const double radius = std::min(e->radius * scale,
                                       std::min(box.width(), box.height()) / 2);
        QImage plate(content.size(), QImage::Format_Grayscale8);
        plate.fill(0);
        {
            QPainter bp(&plate);
            bp.setRenderHint(QPainter::Antialiasing, true);
            bp.setPen(Qt::NoPen);
            bp.setBrush(Qt::white);
            bp.drawRoundedRect(box, radius, radius);
        }
        if (e->blur > 0)
            Paint::blur(plate, e->blur * scale);
        p.setCompositionMode(Paint::compositionFor(e->blend));
        p.drawImage(0, 0, Paint::tint(plate, Ink::display(e->colour, ink), e->opacity));
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }

    if (const Effect *e = effectOf(EffectKind::Reflection)) {
        // A vertical reflection under the object, fading out: height, opacity,
        // offset and blur, the four settings `X5` p. 206 names.
        const double height = clamp01(e->size) * localBox.height();
        if (height > 1) {
            QImage flipped = content.flipped(Qt::Vertical);
            if (e->blur > 0)
                Paint::blur(flipped, e->blur * scale);
            // The fade, as an alpha ramp down the reflection.
            QImage faded(flipped.size(), QImage::Format_ARGB32_Premultiplied);
            faded.fill(Qt::transparent);
            {
                QPainter fp(&faded);
                fp.drawImage(0, 0, flipped);
                fp.setCompositionMode(QPainter::CompositionMode_DestinationIn);
                QLinearGradient ramp(0, localBox.bottom(), 0, localBox.bottom() + height);
                ramp.setColorAt(0.0, QColor(0, 0, 0, int(255 * clamp01(e->opacity))));
                ramp.setColorAt(1.0, QColor(0, 0, 0, 0));
                fp.fillRect(faded.rect(), ramp);
            }
            p.save();
            // Mirrored about the object's foot, then dropped by the offset.
            p.translate(0, 2 * localBox.bottom() - content.height()
                            + e->offsetY * scale);
            p.drawImage(0, 0, faded);
            p.restore();
        }
    }

    if (const Effect *e = effectOf(EffectKind::Outline)) {
        // A ring round the object: the mask grown by the width, with the mask
        // itself taken out of it, filled with the effect's colour or its own
        // fill.
        const double size = std::max(1.0, e->size * scale);
        QImage ring = grown(mask, e->alignment == Ink::StrokeAlignment::Inside ? 0 : size);
        if (e->alignment == Ink::StrokeAlignment::Inside) {
            // Inside: the ring is the mask less the mask shrunk, which the
            // distance transform gives directly.
            const QVector<float> inside = Paint::distanceInside(mask);
            for (int y = 0; y < ring.height(); ++y) {
                uchar *line = ring.scanLine(y);
                for (int x = 0; x < ring.width(); ++x) {
                    const double d = inside[size_t(y) * ring.width() + x];
                    line[x] = uchar(line[x] * clamp01(size - d + 0.5));
                }
            }
        } else {
            ring = intersect(ring, inverted(mask));
        }
        QImage inked;
        if (e->fill.isSet()) {
            // The outline's own fill, which may be a gradient (`X5` p. 206).
            inked = QImage(content.size(), QImage::Format_ARGB32_Premultiplied);
            inked.fill(Qt::transparent);
            QPainter ip(&inked);
            ip.fillRect(inked.rect(), Paint::brushFor(e->fill, localBox, ink, publication));
            ip.end();
            for (int y = 0; y < inked.height(); ++y) {
                QRgb *line = reinterpret_cast<QRgb *>(inked.scanLine(y));
                const uchar *m = ring.constScanLine(y);
                for (int x = 0; x < inked.width(); ++x) {
                    const int a = int(m[x] * clamp01(e->opacity));
                    line[x] = qRgba(qRed(line[x]) * a / 255, qGreen(line[x]) * a / 255,
                                    qBlue(line[x]) * a / 255, a);
                }
            }
        } else {
            inked = Paint::tint(ring, Ink::display(e->colour, ink), e->opacity);
        }
        p.setCompositionMode(Paint::compositionFor(e->blend));
        p.drawImage(0, 0, inked);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }

    if (const Effect *e = effectOf(EffectKind::OuterBevel)) {
        // The shade an outer bevel casts on the page round the object: the
        // grown mask lit from the effect's angle. Drawn behind, which is what
        // makes it *outer*.
        const double size = std::max(1.0, e->size * scale);
        QImage ring = intersect(grown(mask, size), inverted(mask));
        if (e->blur > 0)
            Paint::blur(ring, e->blur * scale);
        const double az = qDegreesToRadians(e->angle);
        const QPointF offset(std::cos(az) * size * 0.4, -std::sin(az) * size * 0.4);
        QImage shade = Paint::tint(ring, Ink::display(e->colour, ink), e->opacity);
        p.drawImage(offset, shade);
    }

    if (const Effect *e = effectOf(EffectKind::OuterGlow)) {
        QImage glow = grown(mask, e->size * scale);
        Paint::blur(glow, std::max(1.0, e->blur * scale));
        p.setCompositionMode(Paint::compositionFor(e->blend));
        p.drawImage(0, 0, Paint::tint(glow, Ink::display(e->colour, ink), e->opacity));
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }

    if (const Effect *e = effectOf(EffectKind::DropShadow)) {
        QImage shadow = mask;
        if (e->blur > 0)
            Paint::blur(shadow, e->blur * scale);
        // An echo (JAN-1080) is the same shadow drawn `copies` times, the
        // farthest first so the nearer ones are on top of it, each one step of
        // the offset further and one step fainter.
        const int copies = std::max(1, e->copies);
        for (int n = copies; n >= 1; --n) {
            Effect step = *e;
            step.offsetX = e->offsetX * n;
            step.offsetY = e->offsetY * n;
            const double fade = double(copies - n + 1) / copies;
            const QImage tinted =
                Paint::tint(shadow, Ink::display(e->colour, ink), e->opacity * fade);
            p.save();
            p.setTransform(shadowTransform(step, localBox, scale), true);
            p.drawImage(0, 0, tinted);
            p.restore();
        }
    }

    // --- the object itself, with what changes it --------------------------

    if (const Effect *e = effectOf(EffectKind::ColourFill)) {
        // The object's shape in one flat colour — `X5`'s Colour Fill.
        content = Paint::tint(mask, Ink::display(e->colour, ink), e->opacity);
    }

    if (effects.threeD.isSet())
        content = apply3D(content, effects.threeD, ink, scale, publication);

    if (const Effect *e = effectOf(EffectKind::GaussianBlur))
        Paint::blur(content, e->blur * scale);

    if (const Effect *e = effectOf(EffectKind::MotionBlur)) {
        // A streak: the object drawn several times along one direction and
        // averaged, which is what motion is.
        const double length = e->blur * scale;
        const int steps = std::max(2, int(length / 2));
        QImage streak(content.size(), QImage::Format_ARGB32_Premultiplied);
        streak.fill(Qt::transparent);
        QPainter sp(&streak);
        const double az = qDegreesToRadians(e->angle);
        for (int i = 0; i < steps; ++i) {
            const double t = double(i) / (steps - 1) - 0.5;
            sp.setOpacity(1.0 / steps);
            sp.drawImage(QPointF(std::cos(az) * length * t, -std::sin(az) * length * t),
                         content);
        }
        sp.end();
        content = streak;
    }

    if (const Effect *e = effectOf(EffectKind::ZoomBlur)) {
        const double amount = e->blur * scale / std::max(8.0, localBox.width());
        const int steps = 8;
        QImage zoomed(content.size(), QImage::Format_ARGB32_Premultiplied);
        zoomed.fill(Qt::transparent);
        QPainter zp(&zoomed);
        for (int i = 0; i < steps; ++i) {
            const double k = 1.0 + amount * (double(i) / steps);
            zp.save();
            zp.setOpacity(1.0 / steps);
            zp.translate(localBox.center());
            zp.scale(k, k);
            zp.translate(-localBox.center());
            zp.drawImage(0, 0, content);
            zp.restore();
        }
        zp.end();
        content = zoomed;
    }

    if (const Effect *e = effectOf(EffectKind::RadialBlur)) {
        const double degrees = e->blur;
        const int steps = 8;
        QImage spun(content.size(), QImage::Format_ARGB32_Premultiplied);
        spun.fill(Qt::transparent);
        QPainter rp(&spun);
        for (int i = 0; i < steps; ++i) {
            const double angle = degrees * (double(i) / (steps - 1) - 0.5);
            rp.save();
            rp.setOpacity(1.0 / steps);
            rp.translate(localBox.center());
            rp.rotate(angle);
            rp.translate(-localBox.center());
            rp.drawImage(0, 0, content);
            rp.restore();
        }
        rp.end();
        content = spun;
    }

    if (const Effect *e = effectOf(EffectKind::Feather)) {
        // The edge softened rather than cut: the alpha blurred, and the
        // colour left where it was.
        QImage soft = Paint::alphaOf(content);
        const QVector<float> inside = Paint::distanceInside(soft);
        const double size = std::max(1.0, e->size * scale);
        for (int y = 0; y < soft.height(); ++y) {
            uchar *line = soft.scanLine(y);
            for (int x = 0; x < soft.width(); ++x)
                line[x] = uchar(line[x]
                                * clamp01(inside[size_t(y) * soft.width() + x] / size));
        }
        if (e->blur > 0)
            Paint::blur(soft, e->blur * scale * 0.5);
        for (int y = 0; y < content.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(content.scanLine(y));
            const uchar *m = soft.constScanLine(y);
            for (int x = 0; x < content.width(); ++x) {
                const int was = qAlpha(line[x]);
                if (was == 0)
                    continue;
                const int now = m[x];
                if (now >= was)
                    continue;
                const double k = double(now) / was;
                line[x] = qRgba(int(qRed(line[x]) * k), int(qGreen(line[x]) * k),
                                int(qBlue(line[x]) * k), now);
            }
        }
    }

    p.drawImage(0, 0, content);

    // --- over the object --------------------------------------------------

    const auto innerShade = [&](const Effect &e, bool glow) {
        // An inner shadow and an inner glow are the same operation from
        // opposite sides: the outside of the shape blurred inwards for the
        // shadow, the edge blurred inwards for the glow, both clipped to the
        // shape so nothing escapes it.
        QImage source = glow ? intersect(mask, inverted(grown(inverted(mask), e.size * scale)))
                             : inverted(mask);
        if (e.blur > 0)
            Paint::blur(source, std::max(1.0, e.blur * scale));
        // The shadow is clipped once, after its offset: clipping it before as
        // well left nothing to move for a hard (unblurred) inner shadow, which
        // drew no shadow at all (JAN-1080's Glitch is one).
        QImage layer = Paint::tint(glow ? intersect(source, mask) : source,
                                   Ink::display(e.colour, ink), e.opacity);
        p.save();
        p.setCompositionMode(Paint::compositionFor(e.blend));
        if (!glow)
            p.translate(e.offsetX * scale, e.offsetY * scale);
        // Clipped again after the offset, or an offset inner shadow would
        // hang outside the shape.
        QImage clipped = layer;
        if (!glow) {
            QImage shifted(layer.size(), QImage::Format_ARGB32_Premultiplied);
            shifted.fill(Qt::transparent);
            QPainter cp(&shifted);
            cp.drawImage(QPointF(e.offsetX * scale, e.offsetY * scale), layer);
            cp.setCompositionMode(QPainter::CompositionMode_DestinationIn);
            cp.drawImage(0, 0, Paint::tint(mask, Qt::black, 1.0));
            cp.end();
            clipped = shifted;
            p.translate(-e.offsetX * scale, -e.offsetY * scale);
        }
        p.drawImage(0, 0, clipped);
        p.restore();
    };

    if (const Effect *e = effectOf(EffectKind::InnerShadow))
        innerShade(*e, false);
    if (const Effect *e = effectOf(EffectKind::InnerGlow))
        innerShade(*e, true);

    const auto bevelLight = [&](const Effect &e, bool pillow) {
        // A bevel, an emboss and a pillow emboss are one operation: a height
        // field from the distance to the edge, lit from the effect's angle,
        // with the lit side and the shaded side composited over the object.
        // Pillow runs the profile the other way, which is what makes it a
        // dent rather than a bump.
        Doc::Effects3D surface;
        surface.on = true;
        surface.depth = e.size;
        surface.blur = e.blur / std::max(1.0, e.size) * 100.0;
        surface.bevel = pillow ? Doc::Bevel::Groove : Doc::Bevel::Round;
        const QRectF box(0, 0, content.width(), content.height());
        const QVector<float> height = heightField(mask, box, surface, scale, publication);

        double d[3];
        Doc::Light light;
        light.angle = e.angle;
        lightDirection(light, d);
        const double relief = std::max(0.5, e.size * scale * 0.6);

        QImage lit(content.size(), QImage::Format_ARGB32_Premultiplied);
        lit.fill(Qt::transparent);
        const QColor shade = Ink::display(e.colour, ink);
        for (int y = 0; y < lit.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(lit.scanLine(y));
            const uchar *m = mask.constScanLine(y);
            for (int x = 0; x < lit.width(); ++x) {
                if (m[x] == 0)
                    continue;
                const auto at = [&height, &lit](int px, int py) {
                    return double(height[size_t(std::clamp(py, 0, lit.height() - 1))
                                             * lit.width()
                                         + std::clamp(px, 0, lit.width() - 1)]);
                };
                const double dx = (at(x + 1, y) - at(x - 1, y)) * relief;
                const double dy = (at(x, y + 1) - at(x, y - 1)) * relief;
                double n[3] = {-dx, -dy, 1.0};
                const double len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                const double dot = (n[0] * d[0] + n[1] * d[1] + n[2] * d[2]) / len;
                // Against the *flat* surface, not against nothing. A bevel's
                // interior is flat and has to come out untouched: what a bevel
                // draws is the difference between a sloping surface and a flat
                // one, which is why this is a subtraction. Doubled, because
                // half the difference is all a gentle slope gives and a bevel
                // that cannot be seen is not a bevel.
                const double relief = (dot - d[2]) * 2.0;
                const double strength = std::abs(relief) < 0.04
                    ? 0.0
                    : std::clamp(relief, -1.0, 1.0);
                const int a = int(m[x] * std::abs(strength) * clamp01(e.opacity));
                if (a <= 0)
                    continue;
                const QColor c = strength > 0 ? QColor(Qt::white) : shade;
                line[x] = qRgba(c.red() * a / 255, c.green() * a / 255, c.blue() * a / 255,
                                a);
            }
        }
        p.drawImage(0, 0, lit);
    };

    if (const Effect *e = effectOf(EffectKind::InnerBevel))
        bevelLight(*e, false);
    if (const Effect *e = effectOf(EffectKind::Emboss))
        bevelLight(*e, false);
    if (const Effect *e = effectOf(EffectKind::PillowEmboss))
        bevelLight(*e, true);

    p.end();
    return result;
}

} // namespace Filters
