#include "Texture.h"

#include <QPainter>
#include <QPainterPath>
#include <QtMath>

#include <algorithm>

namespace Pic {
namespace {

/** Value noise with a fixed hash rather than a random generator.
 *
 *  A texture on a page has to be the same texture the next time the page is
 *  drawn, the next time the file is opened and on the printer's machine. A
 *  pseudo-random sequence would be none of those unless its seed and its
 *  consumption order were part of the document, so there is no generator here
 *  at all: the value at a point is a function of the point. */
double hashNoise(int x, int y, int layer)
{
    quint32 h = quint32(x) * 374761393u + quint32(y) * 668265263u + quint32(layer) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return double(h % 100000u) / 100000.0;
}

/** Smooth noise: the hash at the lattice points, interpolated. */
double smoothNoise(double x, double y, int layer)
{
    const int x0 = int(std::floor(x));
    const int y0 = int(std::floor(y));
    const double fx = x - x0;
    const double fy = y - y0;
    const double sx = fx * fx * (3 - 2 * fx);
    const double sy = fy * fy * (3 - 2 * fy);
    const double a = hashNoise(x0, y0, layer);
    const double b = hashNoise(x0 + 1, y0, layer);
    const double c = hashNoise(x0, y0 + 1, layer);
    const double d = hashNoise(x0 + 1, y0 + 1, layer);
    return (a * (1 - sx) + b * sx) * (1 - sy) + (c * (1 - sx) + d * sx) * sy;
}

/** Several octaves of it — what makes stone look like stone. */
double fractalNoise(double x, double y, int octaves, int layer = 0)
{
    double total = 0;
    double amplitude = 1;
    double sum = 0;
    double frequency = 1;
    for (int i = 0; i < octaves; ++i) {
        total += smoothNoise(x * frequency, y * frequency, layer + i) * amplitude;
        sum += amplitude;
        amplitude *= 0.5;
        frequency *= 2.0;
    }
    return sum > 0 ? total / sum : 0;
}

QRgb mix(const QColor &a, const QColor &b, double t)
{
    const double f = std::clamp(t, 0.0, 1.0);
    return qRgb(int(a.red() + (b.red() - a.red()) * f),
                int(a.green() + (b.green() - a.green()) * f),
                int(a.blue() + (b.blue() - a.blue()) * f));
}

// --------------------------------------------------------------- the table
//
// One row per texture: its key, its name, its category, and which generator
// draws it. Adding a texture is a row and a case, which is the same shape the
// icon generator and the Smart Shape table have.

enum class Pattern {
    Laid,
    Linen,
    Canvas,
    Recycled,
    Granite,
    Marble,
    Slate,
    Concrete,
    BrushedMetal,
    Hammered,
    Mesh,
    Oak,
    Plank,
    Weave,
    Denim,
    Tweed,
    Dots,
    Stripes,
    Checks,
    Chevron,
    Houndstooth,
    Hexagons,
    Clouds,
    Crumpled,
};

struct Entry
{
    const char *key;
    const char *name;
    const char *category;
    Pattern pattern;
    /** The two colours the pattern grades between. */
    const char *from;
    const char *to;
};

const Entry entries[] = {
    {"paper-laid", "Laid Paper", "Paper", Pattern::Laid, "#faf7f0", "#e8e2d4"},
    {"paper-linen", "Linen Paper", "Paper", Pattern::Linen, "#f7f5ef", "#e2ddcd"},
    {"paper-canvas", "Canvas", "Paper", Pattern::Canvas, "#f3ece0", "#d8cfbd"},
    {"paper-recycled", "Recycled", "Paper", Pattern::Recycled, "#eee7d6", "#cdc0a4"},
    {"stone-granite", "Granite", "Stone", Pattern::Granite, "#8d8d91", "#4f4f55"},
    {"stone-marble", "Marble", "Stone", Pattern::Marble, "#f2f2ee", "#9aa0a6"},
    {"stone-slate", "Slate", "Stone", Pattern::Slate, "#54606a", "#2b333a"},
    {"stone-concrete", "Concrete", "Stone", Pattern::Concrete, "#b9b7b2", "#86847f"},
    {"metal-brushed", "Brushed Metal", "Metal", Pattern::BrushedMetal, "#d8dadd", "#8e9298"},
    {"metal-hammered", "Hammered", "Metal", Pattern::Hammered, "#c8ccd1", "#7d8288"},
    {"metal-mesh", "Metal Mesh", "Metal", Pattern::Mesh, "#b3b8bd", "#5b6166"},
    {"wood-oak", "Oak", "Wood", Pattern::Oak, "#c99a63", "#8d6134"},
    {"wood-plank", "Planks", "Wood", Pattern::Plank, "#b98b57", "#7d5529"},
    {"fabric-weave", "Weave", "Fabric", Pattern::Weave, "#d9cfbd", "#ab9d85"},
    {"fabric-denim", "Denim", "Fabric", Pattern::Denim, "#43618c", "#2b3f5c"},
    {"fabric-tweed", "Tweed", "Fabric", Pattern::Tweed, "#9a9281", "#5f5a4d"},
    {"pattern-dots", "Dots", "Pattern", Pattern::Dots, "#ffffff", "#2b6ca3"},
    {"pattern-stripes", "Stripes", "Pattern", Pattern::Stripes, "#ffffff", "#2b6ca3"},
    {"pattern-checks", "Checks", "Pattern", Pattern::Checks, "#ffffff", "#c0392b"},
    {"pattern-chevron", "Chevron", "Pattern", Pattern::Chevron, "#ffffff", "#2f6f4f"},
    {"pattern-houndstooth", "Houndstooth", "Pattern", Pattern::Houndstooth, "#ffffff",
     "#1b2026"},
    {"pattern-hexagons", "Hexagons", "Pattern", Pattern::Hexagons, "#ffffff", "#6b4a8a"},
    {"cloud-sky", "Clouds", "Cloud", Pattern::Clouds, "#dff0ff", "#5a9bd4"},
    {"cloud-crumpled", "Crumpled", "Cloud", Pattern::Crumpled, "#f0ece4", "#9d948a"},
};

/** The transparency masks. Greyscale, white opaque. */
enum class Mask {
    FadeDown,
    FadeAcross,
    Vignette,
    Spotlight,
    Clouds,
    Speckle,
    Scratches,
    Halftone,
    Brush,
    TornEdge,
    Bars,
    Grunge,
};

struct MaskEntry
{
    const char *key;
    const char *name;
    Mask mask;
};

const MaskEntry masks[] = {
    {"fade-down", "Fade Down", Mask::FadeDown},
    {"fade-across", "Fade Across", Mask::FadeAcross},
    {"vignette", "Vignette", Mask::Vignette},
    {"spotlight", "Spotlight", Mask::Spotlight},
    {"clouds", "Clouds", Mask::Clouds},
    {"speckle", "Speckle", Mask::Speckle},
    {"scratches", "Scratches", Mask::Scratches},
    {"halftone", "Halftone", Mask::Halftone},
    {"brush", "Brush", Mask::Brush},
    {"torn-edge", "Torn Edge", Mask::TornEdge},
    {"bars", "Bars", Mask::Bars},
    {"grunge", "Grunge", Mask::Grunge},
};

/** The photo borders. Each is drawn as the top edge of the frame. */
enum class BorderArt {
    Plain,
    DoubleRule,
    Beaded,
    Deco,
    Torn,
    Brush,
    FilmStrip,
    Rough,
    Rope,
    Zigzag,
    Dotted,
    Scallop,
};

struct BorderEntry
{
    const char *key;
    const char *name;
    BorderArt art;
};

const BorderEntry borders[] = {
    {"border-plain", "Plain Band", BorderArt::Plain},
    {"border-double-rule", "Double Rule", BorderArt::DoubleRule},
    {"border-beaded", "Beaded", BorderArt::Beaded},
    {"border-deco", "Deco", BorderArt::Deco},
    {"border-torn", "Torn Paper", BorderArt::Torn},
    {"border-brush", "Brush Stroke", BorderArt::Brush},
    {"border-film", "Film Strip", BorderArt::FilmStrip},
    {"border-rough", "Rough Edge", BorderArt::Rough},
    {"border-rope", "Rope", BorderArt::Rope},
    {"border-zigzag", "Zigzag", BorderArt::Zigzag},
    {"border-dotted", "Dotted", BorderArt::Dotted},
    {"border-scallop", "Scallop", BorderArt::Scallop},
};

const Entry *findFill(const QString &key)
{
    for (const Entry &e : entries)
        if (key == QLatin1String(e.key))
            return &e;
    return nullptr;
}

/** The pattern's value at a point in the unit square, 0…1. */
double patternValue(Pattern pattern, double u, double v)
{
    switch (pattern) {
    case Pattern::Laid:
        // Fine horizontal laid lines with a faint vertical chain.
        return 0.5 + 0.3 * std::sin(v * 180.0) + 0.2 * std::sin(u * 22.0)
            + 0.1 * (fractalNoise(u * 40, v * 40, 2) - 0.5);
    case Pattern::Linen:
        return 0.5 + 0.25 * (std::sin(u * 110.0) + std::sin(v * 110.0))
            + 0.2 * (fractalNoise(u * 30, v * 30, 3) - 0.5);
    case Pattern::Canvas:
        return 0.5 + 0.3 * std::sin(u * 70.0) * std::sin(v * 70.0)
            + 0.3 * (fractalNoise(u * 24, v * 24, 3) - 0.5);
    case Pattern::Recycled:
        return fractalNoise(u * 12, v * 12, 4) * 0.7
            + 0.3 * (hashNoise(int(u * 400), int(v * 400), 7) > 0.985 ? 0.0 : 1.0);
    case Pattern::Granite:
        return fractalNoise(u * 48, v * 48, 2) * 0.6 + fractalNoise(u * 6, v * 6, 3) * 0.4;
    case Pattern::Marble: {
        const double veins = std::sin((u * 6.0 + fractalNoise(u * 4, v * 4, 5) * 6.0) * M_PI);
        return 0.65 + 0.35 * veins * veins * veins;
    }
    case Pattern::Slate:
        return fractalNoise(u * 10, v * 30, 4);
    case Pattern::Concrete:
        return 0.35 + 0.65 * fractalNoise(u * 20, v * 20, 5);
    case Pattern::BrushedMetal:
        // Long horizontal streaks: noise stretched across.
        return 0.35 + 0.65 * fractalNoise(u * 2.0, v * 260.0, 3);
    case Pattern::Hammered: {
        const double cell = 14.0;
        const double fu = std::fmod(u * cell, 1.0) - 0.5;
        const double fv = std::fmod(v * cell, 1.0) - 0.5;
        return std::clamp(1.0 - std::hypot(fu, fv) * 2.0, 0.0, 1.0);
    }
    case Pattern::Mesh: {
        // Eight wires each way rather than sixteen, and a wire a fifth of the
        // gap wide: a mesh has to still read as a mesh in a 20px swatch and in
        // a 24px texture, not just on a full page.
        const double g = 8.0;
        const double fu = std::abs(std::fmod(u * g, 1.0) - 0.5);
        const double fv = std::abs(std::fmod(v * g, 1.0) - 0.5);
        return std::min(fu, fv) < 0.2 ? 0.15 : 0.9;
    }
    case Pattern::Oak: {
        const double rings = std::sin((u * 7.0 + fractalNoise(u * 3, v * 1.2, 9) * 4.0) * M_PI
                                      * 2.0);
        return 0.5 + 0.5 * rings * 0.6 + 0.2 * (fractalNoise(u * 60, v * 8, 2) - 0.5);
    }
    case Pattern::Plank: {
        const double plank = std::floor(v * 5.0);
        const double seam = std::abs(std::fmod(v * 5.0, 1.0) - 0.0) < 0.03 ? 0.0 : 1.0;
        return seam * (0.45 + 0.4 * fractalNoise(u * 40 + plank * 13, v * 6, 3));
    }
    case Pattern::Weave: {
        const double g = 18.0;
        const double a = std::sin(u * g * M_PI);
        const double b = std::sin(v * g * M_PI);
        return std::abs(a) > std::abs(b) ? 0.3 + 0.5 * std::abs(a) : 0.75 + 0.25 * std::abs(b);
    }
    case Pattern::Denim: {
        const double twill = std::fmod(u * 40.0 + v * 40.0, 1.0);
        return (twill < 0.5 ? 0.35 : 0.8) * (0.85 + 0.3 * fractalNoise(u * 80, v * 80, 2));
    }
    case Pattern::Tweed: {
        const double a = std::fmod(std::floor(u * 24) + std::floor(v * 24), 2.0);
        return (a < 1.0 ? 0.3 : 0.8) * (0.8 + 0.4 * fractalNoise(u * 60, v * 60, 3));
    }
    case Pattern::Dots: {
        const double cell = 8.0;
        const double fu = std::fmod(u * cell, 1.0) - 0.5;
        const double fv = std::fmod(v * cell, 1.0) - 0.5;
        return std::hypot(fu, fv) < 0.28 ? 1.0 : 0.0;
    }
    case Pattern::Stripes:
        return std::fmod(u * 10.0, 1.0) < 0.5 ? 1.0 : 0.0;
    case Pattern::Checks:
        return std::fmod(std::floor(u * 8) + std::floor(v * 8), 2.0) < 1.0 ? 1.0 : 0.0;
    case Pattern::Chevron: {
        const double row = std::floor(v * 8.0);
        const double zig = std::abs(std::fmod(u * 8.0 + (std::fmod(row, 2.0) < 1 ? 0 : 0.5),
                                              1.0)
                                    - 0.5);
        return zig < 0.25 ? 1.0 : 0.0;
    }
    case Pattern::Houndstooth: {
        // The classic four-square broken check, built from two offset
        // triangles per cell.
        const double cell = 6.0;
        const double fu = std::fmod(u * cell, 1.0);
        const double fv = std::fmod(v * cell, 1.0);
        const bool quarter = (fu < 0.5) == (fv < 0.5);
        const double d = std::fmod(fu + fv, 1.0);
        return quarter ? (d < 0.5 ? 1.0 : 0.0) : (d < 0.5 ? 0.0 : 1.0);
    }
    case Pattern::Hexagons: {
        const double sx = u * 7.0;
        const double sy = v * 7.0 * 1.1547;
        const double row = std::floor(sy);
        const double fx = std::fmod(sx + (std::fmod(row, 2.0) < 1 ? 0.0 : 0.5), 1.0) - 0.5;
        const double fy = std::fmod(sy, 1.0) - 0.5;
        const double hex = std::max(std::abs(fy), std::abs(fx) * 0.866 + std::abs(fy) * 0.5);
        return hex > 0.42 ? 0.0 : 1.0;
    }
    case Pattern::Clouds:
        return std::clamp(fractalNoise(u * 4, v * 4, 5) * 1.6 - 0.3, 0.0, 1.0);
    case Pattern::Crumpled: {
        const double n = fractalNoise(u * 8, v * 8, 4);
        return std::clamp(0.5 + (n - 0.5) * 2.2, 0.0, 1.0);
    }
    }
    return 0.5;
}

double maskValue(Mask mask, double u, double v)
{
    switch (mask) {
    case Mask::FadeDown:
        return 1.0 - v;
    case Mask::FadeAcross:
        return 1.0 - u;
    case Mask::Vignette:
        return std::clamp(1.3 - std::hypot(u - 0.5, v - 0.5) * 2.4, 0.0, 1.0);
    case Mask::Spotlight:
        return std::clamp(1.6 - std::hypot(u - 0.35, v - 0.3) * 3.2, 0.0, 1.0);
    case Mask::Clouds:
        return std::clamp(fractalNoise(u * 5, v * 5, 5) * 1.5 - 0.2, 0.0, 1.0);
    case Mask::Speckle:
        return hashNoise(int(u * 600), int(v * 600), 3) > 0.45 ? 1.0 : 0.15;
    case Mask::Scratches: {
        const double n = fractalNoise(u * 3.0, v * 200.0, 3);
        return n > 0.62 ? 0.1 : 1.0;
    }
    case Mask::Halftone: {
        const double cell = 26.0;
        const double fu = std::fmod(u * cell, 1.0) - 0.5;
        const double fv = std::fmod(v * cell, 1.0) - 0.5;
        // The dot grows across the mask, which is what a halftone fade is.
        const double r = 0.1 + 0.42 * (1.0 - v);
        return std::hypot(fu, fv) < r ? 1.0 : 0.0;
    }
    case Mask::Brush: {
        const double stroke = std::sin(u * M_PI);
        return std::clamp(stroke * (0.55 + 0.6 * fractalNoise(u * 24, v * 6, 3)), 0.0, 1.0);
    }
    case Mask::TornEdge: {
        const double tear = 0.72 + 0.22 * fractalNoise(u * 14, 0.5, 4);
        return v < tear ? 1.0 : 0.0;
    }
    case Mask::Bars:
        return std::fmod(v * 12.0, 1.0) < 0.6 ? 1.0 : 0.0;
    case Mask::Grunge:
        return std::clamp(fractalNoise(u * 16, v * 16, 5) * 1.8 - 0.4, 0.0, 1.0);
    }
    return 1.0;
}

} // namespace

QVector<Texture> fillTextures()
{
    QVector<Texture> out;
    out.reserve(int(std::size(entries)));
    for (const Entry &e : entries)
        out.append(Texture{QString::fromLatin1(e.key), QString::fromLatin1(e.name),
                           QString::fromLatin1(e.category)});
    return out;
}

QStringList fillCategories()
{
    QStringList out;
    for (const Entry &e : entries) {
        const QString category = QString::fromLatin1(e.category);
        if (!out.contains(category))
            out.append(category);
    }
    return out;
}

QVector<Texture> transparencyTextures()
{
    QVector<Texture> out;
    for (const MaskEntry &m : masks)
        out.append(Texture{QString::fromLatin1(m.key), QString::fromLatin1(m.name),
                           QStringLiteral("Transparency")});
    return out;
}

QVector<Texture> borderTextures()
{
    QVector<Texture> out;
    for (const BorderEntry &b : borders)
        out.append(Texture{QString::fromLatin1(b.key), QString::fromLatin1(b.name),
                           QStringLiteral("Border")});
    return out;
}

bool isLibraryTexture(const QString &key)
{
    if (findFill(key))
        return true;
    for (const MaskEntry &m : masks)
        if (key == QLatin1String(m.key))
            return true;
    for (const BorderEntry &b : borders)
        if (key == QLatin1String(b.key))
            return true;
    return false;
}

QImage fillTexture(const QString &key, const QSize &size)
{
    const Entry *entry = findFill(key);
    if (!entry || size.isEmpty())
        return QImage();

    QImage image(size, QImage::Format_ARGB32);
    const QColor from(QString::fromLatin1(entry->from));
    const QColor to(QString::fromLatin1(entry->to));
    for (int y = 0; y < size.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        const double v = (y + 0.5) / size.height();
        for (int x = 0; x < size.width(); ++x) {
            const double u = (x + 0.5) / size.width();
            line[x] = mix(from, to, 1.0 - patternValue(entry->pattern, u, v)) | 0xff000000;
        }
    }
    return image;
}

QImage transparencyMask(const QString &key, const QSize &size)
{
    const MaskEntry *found = nullptr;
    for (const MaskEntry &m : masks)
        if (key == QLatin1String(m.key))
            found = &m;
    if (!found || size.isEmpty())
        return QImage();

    QImage image(size, QImage::Format_Grayscale8);
    for (int y = 0; y < size.height(); ++y) {
        uchar *line = image.scanLine(y);
        const double v = (y + 0.5) / size.height();
        for (int x = 0; x < size.width(); ++x) {
            const double u = (x + 0.5) / size.width();
            line[x] = uchar(std::clamp(maskValue(found->mask, u, v), 0.0, 1.0) * 255.0);
        }
    }
    return image;
}

QImage borderTile(const QString &key, const QSize &size)
{
    const BorderEntry *found = nullptr;
    for (const BorderEntry &b : borders)
        if (key == QLatin1String(b.key))
            found = &b;
    if (!found || size.isEmpty())
        return QImage();

    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    const double w = size.width();
    const double h = size.height();
    // The tile is drawn as the **top** edge: the outside of the frame is the
    // top of the image and the object's content is below it. Every border is
    // drawn in opaque black and recoloured by the renderer, so one tile serves
    // every colour — which is what makes a border a border rather than a
    // picture of one.
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::black);

    switch (found->art) {
    case BorderArt::Plain:
        p.drawRect(QRectF(0, 0, w, h));
        break;
    case BorderArt::DoubleRule:
        p.drawRect(QRectF(0, 0, w, h * 0.22));
        p.drawRect(QRectF(0, h * 0.62, w, h * 0.16));
        break;
    case BorderArt::Beaded: {
        p.drawRect(QRectF(0, 0, w, h * 0.18));
        const int beads = std::max(1, int(w / (h * 0.7)));
        for (int i = 0; i < beads; ++i) {
            const double cx = (i + 0.5) * w / beads;
            p.drawEllipse(QPointF(cx, h * 0.6), h * 0.3, h * 0.3);
        }
        break;
    }
    case BorderArt::Deco: {
        p.drawRect(QRectF(0, 0, w, h * 0.3));
        const int units = std::max(1, int(w / (h * 1.2)));
        for (int i = 0; i < units; ++i) {
            const double x0 = i * w / units;
            QPainterPath path;
            path.moveTo(x0 + w / units * 0.15, h * 0.3);
            path.lineTo(x0 + w / units * 0.5, h);
            path.lineTo(x0 + w / units * 0.85, h * 0.3);
            path.closeSubpath();
            p.drawPath(path);
        }
        break;
    }
    case BorderArt::Torn: {
        // A deckle edge: the band's inner edge wanders.
        QPainterPath path;
        path.moveTo(0, 0);
        path.lineTo(w, 0);
        const int steps = std::max(8, int(w / 3));
        for (int i = steps; i >= 0; --i) {
            const double u = double(i) / steps;
            path.lineTo(u * w, h * (0.55 + 0.4 * fractalNoise(u * 16, 0.5, 4)));
        }
        path.closeSubpath();
        p.drawPath(path);
        break;
    }
    case BorderArt::Brush: {
        QPainterPath path;
        path.moveTo(0, h * 0.1);
        path.lineTo(w, h * 0.05);
        const int steps = std::max(8, int(w / 3));
        for (int i = steps; i >= 0; --i) {
            const double u = double(i) / steps;
            path.lineTo(u * w, h * (0.5 + 0.45 * fractalNoise(u * 9, 0.3, 3)));
        }
        path.closeSubpath();
        p.drawPath(path);
        break;
    }
    case BorderArt::FilmStrip: {
        p.drawRect(QRectF(0, 0, w, h));
        p.setBrush(Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_Clear);
        const int holes = std::max(1, int(w / (h * 0.9)));
        for (int i = 0; i < holes; ++i) {
            const double cx = (i + 0.5) * w / holes;
            p.drawRoundedRect(QRectF(cx - h * 0.22, h * 0.3, h * 0.44, h * 0.4), h * 0.1,
                              h * 0.1);
        }
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        break;
    }
    case BorderArt::Rough: {
        const int steps = std::max(10, int(w / 2));
        QPainterPath path;
        path.moveTo(0, 0);
        path.lineTo(w, 0);
        for (int i = steps; i >= 0; --i) {
            const double u = double(i) / steps;
            path.lineTo(u * w, h * (0.35 + 0.6 * hashNoise(i, 3, 11)));
        }
        path.closeSubpath();
        p.drawPath(path);
        break;
    }
    case BorderArt::Rope: {
        const int twists = std::max(2, int(w / (h * 0.8)));
        for (int i = 0; i < twists; ++i) {
            const double x0 = i * w / twists;
            QPainterPath path;
            path.moveTo(x0, h);
            path.quadTo(x0 + w / twists * 0.5, -h * 0.2, x0 + w / twists, h);
            path.quadTo(x0 + w / twists * 0.5, h * 0.45, x0, h);
            p.drawPath(path);
        }
        break;
    }
    case BorderArt::Zigzag: {
        const int points = std::max(2, int(w / (h * 0.6)));
        QPainterPath path;
        path.moveTo(0, 0);
        path.lineTo(w, 0);
        for (int i = points; i >= 0; --i) {
            const double x = double(i) * w / points;
            path.lineTo(x, i % 2 == 0 ? h : h * 0.35);
        }
        path.closeSubpath();
        p.drawPath(path);
        break;
    }
    case BorderArt::Dotted: {
        const int dots = std::max(1, int(w / (h * 0.8)));
        for (int i = 0; i < dots; ++i)
            p.drawEllipse(QPointF((i + 0.5) * w / dots, h * 0.5), h * 0.3, h * 0.3);
        break;
    }
    case BorderArt::Scallop: {
        p.drawRect(QRectF(0, 0, w, h * 0.35));
        const int scallops = std::max(1, int(w / (h * 1.0)));
        for (int i = 0; i < scallops; ++i) {
            const double cx = (i + 0.5) * w / scallops;
            p.drawEllipse(QPointF(cx, h * 0.35), w / scallops * 0.5, h * 0.55);
        }
        break;
    }
    }
    p.end();
    return image;
}

} // namespace Pic
