#include "PhotoFilter.h"

#include <QColor>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>

namespace Pic {

namespace {

FilterParameter param(const QString &name, double minimum, double maximum, double initial,
                      const QString &unit = QString())
{
    return FilterParameter{name, minimum, maximum, initial, unit};
}

/** @a p, doing nothing at @a neutral rather than at its initial value. */
FilterParameter withNeutral(FilterParameter p, double neutral)
{
    p.neutral = neutral;
    return p;
}

/** @a p, for a filter that changes the picture at every value @a p can take —
 *  Posterise at 16 levels still quantises, and Pixelate's smallest block is
 *  2 px. Its neutral is below its minimum, which setValue() never lets a
 *  value reach, so the filter is never an identity and never skipped. */
FilterParameter actsAtEveryValue(FilterParameter p)
{
    return withNeutral(p, p.minimum - 1);
}

/** A strength that starts at @a initial and does nothing at 0. */
FilterParameter strength(double initial)
{
    return withNeutral(param(QStringLiteral("Strength"), 0, 1, initial, QStringLiteral("%")), 0);
}

/** The filter table. Everything about a filter that is not its values is
 *  here: its token in the file, its label in the dialog, which category it is
 *  listed under, and its parameters with their ranges. */
QVector<FilterDefinition> buildDefinitions()
{
    const QString pc = QStringLiteral("%");
    QVector<FilterDefinition> out;
    const auto add = [&out](FilterKind kind, const char *id, const char *label,
                            FilterCategory category, QVector<FilterParameter> parameters) {
        out.append(FilterDefinition{kind, QString::fromLatin1(id), QString::fromLatin1(label),
                                    category, std::move(parameters)});
    };

    add(FilterKind::Brightness, "brightness", "Brightness", FilterCategory::Adjustment,
        {param(QStringLiteral("Amount"), -1, 1, 0, pc)});
    add(FilterKind::Contrast, "contrast", "Contrast", FilterCategory::Adjustment,
        {param(QStringLiteral("Amount"), -1, 1, 0, pc)});
    add(FilterKind::Levels, "levels", "Levels", FilterCategory::Adjustment,
        {param(QStringLiteral("Black"), 0, 1, 0), param(QStringLiteral("White"), 0, 1, 1),
         param(QStringLiteral("Gamma"), 0.1, 4, 1)});
    add(FilterKind::Curves, "curves", "Curves", FilterCategory::Adjustment,
        {param(QStringLiteral("Midtones"), -1, 1, 0),
         param(QStringLiteral("Shadows"), -1, 1, 0),
         param(QStringLiteral("Highlights"), -1, 1, 0)});
    add(FilterKind::WhiteBalance, "white-balance", "White Balance", FilterCategory::Adjustment,
        {param(QStringLiteral("Temperature"), -1, 1, 0), param(QStringLiteral("Tint"), -1, 1, 0)});
    add(FilterKind::Saturation, "saturation", "Saturation", FilterCategory::Adjustment,
        {param(QStringLiteral("Amount"), -1, 1, 0, pc)});
    // PhotoCraft's Hue/Saturation (crates/engine-core/src/cmd/table/image/
    // adjustments.rs, `hueSaturation`): a hue turn of -180..180°, saturation
    // and lightness of -100..100%, and Colourise, which takes its own hue of
    // 0..360° — PhotoCraft keeps the two sets apart too (`masterValues`,
    // `colorizeValues`), so ticking Colourise does not lose the turn.
    FilterParameter colourise = param(QStringLiteral("Colourise"), 0, 1, 0);
    colourise.isSwitch = true;
    add(FilterKind::HueSaturation, "hue-saturation", "Hue/Saturation", FilterCategory::Adjustment,
        {param(QStringLiteral("Hue"), -180, 180, 0, QStringLiteral("°")),
         param(QStringLiteral("Saturation"), -1, 1, 0, pc),
         param(QStringLiteral("Lightness"), -1, 1, 0, pc), colourise,
         param(QStringLiteral("Colourise hue"), 0, 360, 0, QStringLiteral("°"))});
    add(FilterKind::Sharpen, "sharpen", "Sharpen", FilterCategory::Adjustment,
        {withNeutral(param(QStringLiteral("Amount"), 0, 1, 0.4, pc), 0)});
    add(FilterKind::Blur, "blur", "Blur", FilterCategory::Adjustment,
        {withNeutral(param(QStringLiteral("Radius"), 0, 32, 4, QStringLiteral("px")), 0)});
    add(FilterKind::Greyscale, "greyscale", "Greyscale", FilterCategory::Adjustment, {});
    add(FilterKind::Invert, "invert", "Invert", FilterCategory::Adjustment, {});
    add(FilterKind::RedEye, "red-eye", "Red-eye", FilterCategory::Adjustment,
        {withNeutral(param(QStringLiteral("Strength"), 0, 1, 0.8, pc), 0)});
    add(FilterKind::FaceRetouch, "face-retouch", "Face Retouch", FilterCategory::Adjustment,
        {strength(0.5)});

    add(FilterKind::Sepia, "sepia", "Sepia", FilterCategory::Effect,
        {withNeutral(param(QStringLiteral("Amount"), 0, 1, 1, pc), 0)});
    add(FilterKind::Duotone, "duotone", "Duotone", FilterCategory::Effect,
        {param(QStringLiteral("Hue"), 0, 360, 210, QStringLiteral("°")),
         withNeutral(param(QStringLiteral("Amount"), 0, 1, 1, pc), 0)});
    add(FilterKind::Posterise, "posterise", "Posterise", FilterCategory::Effect,
        {actsAtEveryValue(param(QStringLiteral("Levels"), 2, 16, 5))});
    add(FilterKind::Threshold, "threshold", "Threshold", FilterCategory::Effect,
        {actsAtEveryValue(param(QStringLiteral("Level"), 0, 1, 0.5))});
    add(FilterKind::Vignette, "vignette", "Vignette", FilterCategory::Effect,
        {withNeutral(param(QStringLiteral("Amount"), 0, 1, 0.5, pc), 0),
         param(QStringLiteral("Radius"), 0.1, 1.5, 0.8)});
    add(FilterKind::AutoFocus, "auto-focus", "Auto Focus", FilterCategory::Effect,
        {strength(0.5)});
    add(FilterKind::Pixelate, "pixelate", "Pixelate", FilterCategory::Effect,
        {actsAtEveryValue(param(QStringLiteral("Size"), 2, 64, 8, QStringLiteral("px")))});
    add(FilterKind::Emboss, "emboss", "Emboss", FilterCategory::Effect,
        {withNeutral(param(QStringLiteral("Amount"), 0, 1, 0.6, pc), 0)});
    add(FilterKind::Diffuse, "diffuse", "Diffuse", FilterCategory::Effect,
        {actsAtEveryValue(param(QStringLiteral("Radius"), 1, 16, 4, QStringLiteral("px")))});
    return out;
}

/** @a image as ARGB32, which every filter here works on. Premultiplied is
 *  deliberately *not* used: a filter that changes a channel has to see the
 *  channel's own value, and in a premultiplied image it would see the value
 *  times the alpha. */
QImage asArgb(const QImage &image)
{
    return image.format() == QImage::Format_ARGB32 ? image
                                                   : image.convertToFormat(QImage::Format_ARGB32);
}

inline int clamp8(double v)
{
    return int(qBound(0.0, v, 255.0) + 0.5);
}

/** A 256-entry lookup table, applied per channel. Most of the adjustments are
 *  a curve over one channel, and a table is both faster than the arithmetic
 *  and the plainest way to write what the filter does. */
using Lut = std::array<uchar, 256>;

void applyLut(QImage &image, const Lut &r, const Lut &g, const Lut &b)
{
    for (int y = 0; y < image.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb p = line[x];
            line[x] = qRgba(r[qRed(p)], g[qGreen(p)], b[qBlue(p)], qAlpha(p));
        }
    }
}

Lut identityLut()
{
    Lut lut{};
    for (int i = 0; i < 256; ++i)
        lut[i] = uchar(i);
    return lut;
}

/** A separable box blur over an ARGB image, run @a passes times. The same
 *  reasoning as the mask's feather: linear in the radius, and three passes is
 *  indistinguishable from a Gaussian. Alpha is blurred with the colour, so
 *  blurring a cut-out picture softens its edge rather than leaving a hard
 *  silhouette round a soft photograph. */
void boxBlur(QImage &image, int radius, int passes = 3)
{
    if (radius < 1)
        return;
    const int w = image.width();
    const int h = image.height();
    if (w < 2 || h < 2)
        return;
    const int window = 2 * radius + 1;
    QVector<int> rr(qMax(w, h)), gg(qMax(w, h)), bb(qMax(w, h)), aa(qMax(w, h));

    const auto pass = [&](bool horizontal) {
        const int outer = horizontal ? h : w;
        const int inner = horizontal ? w : h;
        for (int o = 0; o < outer; ++o) {
            for (int i = 0; i < inner; ++i) {
                const QRgb p = horizontal ? reinterpret_cast<const QRgb *>(image.constScanLine(o))[i]
                                          : reinterpret_cast<const QRgb *>(image.constScanLine(i))[o];
                rr[i] = qRed(p);
                gg[i] = qGreen(p);
                bb[i] = qBlue(p);
                aa[i] = qAlpha(p);
            }
            int sr = 0, sg = 0, sb = 0, sa = 0;
            for (int k = -radius; k <= radius; ++k) {
                const int i = std::clamp(k, 0, inner - 1);
                sr += rr[i];
                sg += gg[i];
                sb += bb[i];
                sa += aa[i];
            }
            for (int i = 0; i < inner; ++i) {
                const QRgb out = qRgba(sr / window, sg / window, sb / window, sa / window);
                if (horizontal)
                    reinterpret_cast<QRgb *>(image.scanLine(o))[i] = out;
                else
                    reinterpret_cast<QRgb *>(image.scanLine(i))[o] = out;
                const int drop = std::clamp(i - radius, 0, inner - 1);
                const int take = std::clamp(i + radius + 1, 0, inner - 1);
                sr += rr[take] - rr[drop];
                sg += gg[take] - gg[drop];
                sb += bb[take] - bb[drop];
                sa += aa[take] - aa[drop];
            }
        }
    };

    for (int p = 0; p < passes; ++p) {
        pass(true);
        pass(false);
    }
}

/** A 3×3 convolution, for sharpen and emboss. */
void convolve(QImage &image, const double kernel[9], double bias)
{
    const QImage source = image;
    const int w = image.width();
    const int h = image.height();
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < w; ++x) {
            double r = 0, g = 0, b = 0;
            for (int ky = -1; ky <= 1; ++ky) {
                const int sy = std::clamp(y + ky, 0, h - 1);
                const QRgb *srow = reinterpret_cast<const QRgb *>(source.constScanLine(sy));
                for (int kx = -1; kx <= 1; ++kx) {
                    const int sx = std::clamp(x + kx, 0, w - 1);
                    const double k = kernel[(ky + 1) * 3 + (kx + 1)];
                    const QRgb p = srow[sx];
                    r += k * qRed(p);
                    g += k * qGreen(p);
                    b += k * qBlue(p);
                }
            }
            line[x] = qRgba(clamp8(r + bias), clamp8(g + bias), clamp8(b + bias),
                            qAlpha(line[x]));
        }
    }
}

/** Blend @a over onto @a under where @a mask says so. The one place the brush
 *  and the filter meet: every filter is run over the whole picture and then
 *  masked back, which is both simpler and more correct than running a filter
 *  over a sub-rectangle — a blur inside a mask has to read pixels from outside
 *  it or it darkens at the mask's edge. */
void blendThroughMask(QImage &under, const QImage &over, const QImage &mask)
{
    for (int y = 0; y < under.height(); ++y) {
        QRgb *u = reinterpret_cast<QRgb *>(under.scanLine(y));
        const QRgb *o = reinterpret_cast<const QRgb *>(over.constScanLine(y));
        const uchar *m = mask.constScanLine(y);
        for (int x = 0; x < under.width(); ++x) {
            const int a = m[x];
            if (a == 0)
                continue;
            if (a == 255) {
                u[x] = o[x];
                continue;
            }
            const double t = a / 255.0;
            u[x] = qRgba(clamp8(qRed(u[x]) * (1 - t) + qRed(o[x]) * t),
                         clamp8(qGreen(u[x]) * (1 - t) + qGreen(o[x]) * t),
                         clamp8(qBlue(u[x]) * (1 - t) + qBlue(o[x]) * t),
                         clamp8(qAlpha(u[x]) * (1 - t) + qAlpha(o[x]) * t));
        }
    }
}

// Ported from PhotoCraft crates/compose/src/adjust/color.rs: `rgb_to_hsl`.
// Channels and results in 0..1, hue as a fraction of a turn.
void rgbToHsl(const double c[3], double &h, double &s, double &l)
{
    const double max = std::max({c[0], c[1], c[2]});
    const double min = std::min({c[0], c[1], c[2]});
    l = (max + min) / 2.0;
    if (std::abs(max - min) < 1e-7) {
        h = s = 0.0;
        return;
    }
    const double d = max - min;
    s = l > 0.5 ? d / (2.0 - max - min) : d / (max + min);
    double sector;
    if (max == c[0])
        sector = std::fmod((c[1] - c[2]) / d + 6.0, 6.0);
    else if (max == c[1])
        sector = (c[2] - c[0]) / d + 2.0;
    else
        sector = (c[0] - c[1]) / d + 4.0;
    h = sector / 6.0;
}

/** @a v wrapped into 0..1, as Rust's `rem_euclid(1.0)`. */
double wrapTurn(double v)
{
    v = std::fmod(v, 1.0);
    return v < 0 ? v + 1.0 : v;
}

// Ported from PhotoCraft crates/compose/src/adjust/color.rs: `hue_rgb` — the
// colour of hue @a h with its smallest channel at @a p and its largest at @a q.
void hueRgb(double h, double p, double q, double out[3])
{
    const auto f = [p, q](double t) {
        t = wrapTurn(t);
        if (t < 1.0 / 6.0)
            return p + (q - p) * 6.0 * t;
        if (t < 0.5)
            return q;
        if (t < 2.0 / 3.0)
            return p + (q - p) * (2.0 / 3.0 - t) * 6.0;
        return p;
    };
    out[0] = f(h + 1.0 / 3.0);
    out[1] = f(h);
    out[2] = f(h - 1.0 / 3.0);
}

// Ported from PhotoCraft crates/compose/src/adjust/color.rs: `hsl_to_rgb`.
void hslToRgb(double h, double s, double l, double out[3])
{
    if (s <= 0.0) {
        out[0] = out[1] = out[2] = l;
        return;
    }
    const double q = l < 0.5 ? l * (1.0 + s) : l + s - l * s;
    hueRgb(h, 2.0 * l - q, q, out);
}

// Ported from PhotoCraft crates/compose/src/adjust/color.rs:
// `hue_saturation_in`, the 8- and 16-bit path with no colour ranges (the
// `lighten`, hue-rotate and `scale` lambdas and the Colorize branch). @a hue
// in degrees, @a s and @a l in -1..1, channels in 0..1.
void hueSaturation(double c[3], double hue, double s, double l, bool colourise)
{
    const auto lighten = [l](double v) { return l > 0.0 ? v + (1.0 - v) * l : v * (1.0 + l); };
    double hh, ss, ll;
    if (colourise) {
        // Colorize builds the colour at the lightened (or darkened)
        // lightness, so black with Lightness +30 becomes a 30% lightness
        // colour, not grey.
        rgbToHsl(c, hh, ss, ll);
        hslToRgb(wrapTurn(hue / 360.0), std::min(std::abs(s), 1.0), lighten(ll), c);
        return;
    }
    // Lightness first, then the hue turn and the saturation scale of the
    // result: Hue +40, Saturation +25, Lightness -10 turns (240, 160, 30) into
    // (173, 243, 0), as PhotoCraft measured in Photoshop.
    for (int i = 0; i < 3; ++i)
        c[i] = lighten(c[i]);
    rgbToHsl(c, hh, ss, ll);
    hh = wrapTurn(hh + hue / 360.0);
    // Raising saturation divides by 1 - s, lowering it multiplies by 1 + s:
    // +50% doubles it, +100% saturates any colour that has some.
    ss = s > 0.0 ? ss / std::max(1.0 - s, 1.0 / 512.0) : ss * (1.0 + s);
    hslToRgb(hh, qBound(0.0, ss, 1.0), ll, c);
}

/** One channel of a picture as floats, which the two filters below need: a
 *  sum of a few hundred 8-bit values divided back down loses the gentle
 *  gradients skin and an out-of-focus background are made of. */
using Plane = QVector<float>;

/** @a plane, @a w by @a h, replaced by the mean of the (2r+1)² square round
 *  each pixel, run @a passes times — box means, linear in the radius, edges
 *  clamped as boxBlur()'s are. Three passes is near enough a Gaussian. */
void boxMean(Plane &plane, int w, int h, int r, int passes = 1)
{
    if (r < 1 || w < 1 || h < 1)
        return;
    QVector<float> line(qMax(w, h));
    const float window = float(2 * r + 1);
    const auto run = [&](bool horizontal) {
        const int outer = horizontal ? h : w;
        const int inner = horizontal ? w : h;
        for (int o = 0; o < outer; ++o) {
            const auto at = [&](int i) -> float & {
                return horizontal ? plane[o * w + i] : plane[i * w + o];
            };
            for (int i = 0; i < inner; ++i)
                line[i] = at(i);
            double sum = 0;
            for (int k = -r; k <= r; ++k)
                sum += line[std::clamp(k, 0, inner - 1)];
            for (int i = 0; i < inner; ++i) {
                at(i) = float(sum / window);
                sum += line[std::clamp(i + r + 1, 0, inner - 1)]
                    - line[std::clamp(i - r, 0, inner - 1)];
            }
        }
    };
    for (int p = 0; p < passes; ++p) {
        run(true);
        run(false);
    }
}

/** How much @a p looks like skin, 0…1: its chroma inside the Cb/Cr box skin
 *  of every complexion falls in (Chai and Ngan, 1999: Cb 77–127, Cr 133–173),
 *  faded over a few steps at the box's edge rather than cut, so the smoothing
 *  does not stop in a visible line across a cheek. Very dark and very bright
 *  pixels are left alone too — pupils, nostrils and highlights. */
float skinness(QRgb p)
{
    const double r = qRed(p), g = qGreen(p), b = qBlue(p);
    const double y = 0.299 * r + 0.587 * g + 0.114 * b;
    const double cb = 128 - 0.168736 * r - 0.331264 * g + 0.5 * b;
    const double cr = 128 + 0.5 * r - 0.418688 * g - 0.081312 * b;
    const auto inside = [](double v, double lo, double hi, double fade) {
        return qBound(0.0, qMin(v - lo, hi - v) / fade + 0.5, 1.0);
    };
    return float(inside(cb, 77, 127, 8) * inside(cr, 133, 173, 8) * inside(y, 35, 250, 20));
}

/** Face Retouch over @a image: a self-guided filter (He, Sun and Tang, 2010)
 *  on each channel, which averages where the picture is flat and leaves it
 *  alone where it has an edge — the property a skin smoother needs, because
 *  a pore is a small variance and an eyelid a large one. Weighted by
 *  skinness() and @a strength. */
void faceRetouch(QImage &image, double strength)
{
    const int w = image.width(), h = image.height();
    if (w < 3 || h < 3 || strength <= 0)
        return;
    const int n = w * h;
    // Half a percent of the longer side: a pore's width on a head-and-
    // shoulders portrait, at any size the picture is drawn.
    const int r = qMax(2, qRound(qMax(w, h) * 0.005));
    // The variance below which a patch counts as flat, as a tone step on
    // 0…255: about 10, so the grain of skin goes and an eyelash stays.
    const float eps = 10.0f * 10.0f;
    Plane skin(n);
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < w; ++x)
            skin[y * w + x] = skinness(line[x]);
    }
    // The skin map softened, so one freckle the box does not cover is not a
    // sharp dot in a smoothed cheek.
    boxMean(skin, w, h, r, 2);

    Plane out[3];
    for (int c = 0; c < 3; ++c) {
        Plane I(n), II(n);
        for (int y = 0; y < h; ++y) {
            const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            for (int x = 0; x < w; ++x) {
                const QRgb p = line[x];
                const float v = float(c == 0 ? qRed(p) : c == 1 ? qGreen(p) : qBlue(p));
                I[y * w + x] = v;
                II[y * w + x] = v * v;
            }
        }
        Plane mean = I, meanSq = II;
        boxMean(mean, w, h, r);
        boxMean(meanSq, w, h, r);
        Plane a(n), b(n);
        for (int i = 0; i < n; ++i) {
            const float var = qMax(0.0f, meanSq[i] - mean[i] * mean[i]);
            a[i] = var / (var + eps);
            b[i] = mean[i] - a[i] * mean[i];
        }
        boxMean(a, w, h, r);
        boxMean(b, w, h, r);
        out[c].resize(n);
        for (int i = 0; i < n; ++i)
            out[c][i] = a[i] * I[i] + b[i];
    }
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const int i = y * w + x;
            const double t = strength * skin[i];
            const QRgb p = line[x];
            line[x] = qRgba(clamp8(qRed(p) + (out[0][i] - qRed(p)) * t),
                            clamp8(qGreen(p) + (out[1][i] - qGreen(p)) * t),
                            clamp8(qBlue(p) + (out[2][i] - qBlue(p)) * t), qAlpha(p));
        }
    }
}

/** Auto Focus's blur radius for @a size at @a strength: up to 3 % of the
 *  longer side, which at full strength is a background with no detail left
 *  in it and at the 50 % it starts at reads as a portrait lens. */
int focusRadius(const QSize &size, double strength)
{
    return qRound(qBound(0.0, strength, 1.0) * 0.03 * qMax(size.width(), size.height()));
}

/** @a image blurred by @a radius reading only where @a where (Grayscale8)
 *  says, each pixel the weighted mean of the background round it — a
 *  normalised convolution. A plain blur masked back would carry the
 *  subject's colour a radius out into the background as a glow round it;
 *  this is what keeps a red coat's edge from bleeding into a green hedge. */
QImage focusBlur(const QImage &image, int radius, const QImage &where)
{
    QImage out = image;
    const int w = image.width(), h = image.height();
    if (radius < 1 || w < 2 || h < 2)
        return out;
    const int n = w * h;
    Plane weight(n), planes[4];
    for (Plane &plane : planes)
        plane.resize(n);
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        const uchar *m = where.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            const int i = y * w + x;
            // Never quite nought, so a pixel deep inside the subject still
            // has a defined mean — of the subject — where the mask is fading
            // in to it.
            const float t = qMax(1.0f / 255.0f, m[x] / 255.0f);
            weight[i] = t;
            planes[0][i] = qRed(line[x]) * t;
            planes[1][i] = qGreen(line[x]) * t;
            planes[2][i] = qBlue(line[x]) * t;
            planes[3][i] = qAlpha(line[x]) * t;
        }
    }
    boxMean(weight, w, h, radius, 3);
    for (Plane &plane : planes)
        boxMean(plane, w, h, radius, 3);
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const int i = y * w + x;
            const float t = weight[i];
            line[x] = qRgba(clamp8(planes[0][i] / t), clamp8(planes[1][i] / t),
                            clamp8(planes[2][i] / t), clamp8(planes[3][i] / t));
        }
    }
    return out;
}

} // namespace

const QVector<FilterDefinition> &filterDefinitions()
{
    static const QVector<FilterDefinition> table = buildDefinitions();
    return table;
}

const FilterDefinition *filterDefinition(FilterKind kind)
{
    for (const FilterDefinition &d : filterDefinitions())
        if (d.kind == kind)
            return &d;
    return nullptr;
}

const FilterDefinition *filterDefinition(const QString &id)
{
    for (const FilterDefinition &d : filterDefinitions())
        if (d.id == id)
            return &d;
    return nullptr;
}

QString filterToken(FilterKind kind)
{
    const FilterDefinition *d = filterDefinition(kind);
    return d ? d->id : QString();
}

FilterKind filterFromToken(const QString &token, bool *ok)
{
    const FilterDefinition *d = filterDefinition(token);
    if (ok)
        *ok = d != nullptr;
    return d ? d->kind : FilterKind::Brightness;
}

// ------------------------------------------------------------------- Filter

double Filter::value(int index) const
{
    if (index >= 0 && index < values.size())
        return values.at(index);
    const FilterDefinition *d = filterDefinition(kind);
    if (d && index >= 0 && index < d->parameters.size())
        return d->parameters.at(index).initial;
    return 0.0;
}

void Filter::setValue(int index, double v)
{
    const FilterDefinition *d = filterDefinition(kind);
    if (!d || index < 0 || index >= d->parameters.size())
        return;
    while (values.size() < d->parameters.size())
        values.append(d->parameters.at(values.size()).initial);
    const FilterParameter &p = d->parameters.at(index);
    values[index] = qBound(p.minimum, v, p.maximum);
}

bool Filter::isIdentity() const
{
    const FilterDefinition *d = filterDefinition(kind);
    if (!d)
        return true;
    // Greyscale and Invert take no parameters, so "every parameter is at its
    // initial value" would call them identities. They are not: they are
    // switches, and being in the stack *is* their value.
    if (d->parameters.isEmpty())
        return false;
    for (int i = 0; i < d->parameters.size(); ++i)
        if (!qFuzzyCompare(1.0 + value(i), 1.0 + d->parameters.at(i).neutralValue()))
            return false;
    return true;
}

Filter Filter::make(FilterKind kind)
{
    Filter filter;
    filter.kind = kind;
    if (const FilterDefinition *d = filterDefinition(kind))
        for (const FilterParameter &p : d->parameters)
            filter.values.append(p.initial);
    return filter;
}

QJsonObject Filter::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("kind")] = filterToken(kind);
    QJsonArray array;
    for (double v : values)
        array.append(v);
    if (!array.isEmpty())
        o[QStringLiteral("values")] = array;
    if (!enabled)
        o[QStringLiteral("off")] = true;
    const QJsonObject maskJson = mask.toJson();
    if (!maskJson.isEmpty())
        o[QStringLiteral("mask")] = maskJson;
    return o;
}

Filter Filter::fromJson(const QJsonObject &o)
{
    bool ok = false;
    Filter filter = make(filterFromToken(o.value(QStringLiteral("kind")).toString(), &ok));
    const QJsonArray array = o.value(QStringLiteral("values")).toArray();
    for (int i = 0; i < array.size(); ++i)
        filter.setValue(i, array.at(i).toDouble());
    filter.enabled = !o.value(QStringLiteral("off")).toBool(false);
    filter.mask = Mask::fromJson(o.value(QStringLiteral("mask")).toObject());
    return filter;
}

// -------------------------------------------------------------- the filters

QImage applyFilter(const QImage &source, const Filter &filter)
{
    QImage image = asArgb(source);
    if (image.isNull())
        return image;

    switch (filter.kind) {
    case FilterKind::Brightness: {
        const double amount = filter.value(0);
        Lut lut{};
        for (int i = 0; i < 256; ++i) {
            // A positive amount lifts towards white and a negative one towards
            // black, rather than adding a constant — so +100% is white and
            // -100% is black instead of clipping half the range on the way.
            const double v = amount >= 0 ? i + (255 - i) * amount : i * (1 + amount);
            lut[i] = uchar(clamp8(v));
        }
        applyLut(image, lut, lut, lut);
        break;
    }
    case FilterKind::Contrast: {
        const double amount = filter.value(0);
        // The usual contrast curve, pivoting about mid grey. The factor runs
        // from 0 (flat grey) through 1 (unchanged) to 5 at full strength.
        const double factor = amount >= 0 ? 1.0 + amount * 4.0 : 1.0 + amount;
        Lut lut{};
        for (int i = 0; i < 256; ++i)
            lut[i] = uchar(clamp8((i - 127.5) * factor + 127.5));
        applyLut(image, lut, lut, lut);
        break;
    }
    case FilterKind::Levels: {
        const double black = qBound(0.0, filter.value(0), 1.0) * 255.0;
        const double white = qBound(0.0, filter.value(1), 1.0) * 255.0;
        const double gamma = qMax(0.01, filter.value(2));
        const double span = qMax(1.0, white - black);
        Lut lut{};
        for (int i = 0; i < 256; ++i) {
            const double t = qBound(0.0, (i - black) / span, 1.0);
            lut[i] = uchar(clamp8(std::pow(t, 1.0 / gamma) * 255.0));
        }
        applyLut(image, lut, lut, lut);
        break;
    }
    case FilterKind::Curves: {
        // Three handles on one curve: shadows at a quarter, midtones at a
        // half, highlights at three quarters, each lifting or dropping the
        // tone there and fading out towards the ends. Enough to do what a
        // curve is used for without a curve editor, and the three numbers are
        // what §14.16's dialog shows.
        const double mid = filter.value(0);
        const double shadow = filter.value(1);
        const double high = filter.value(2);
        Lut lut{};
        const auto bump = [](double t, double centre, double amount) {
            const double d = (t - centre) / 0.25;
            return amount * std::exp(-d * d) * 0.5;
        };
        for (int i = 0; i < 256; ++i) {
            const double t = i / 255.0;
            double v = t + bump(t, 0.25, shadow) + bump(t, 0.5, mid) + bump(t, 0.75, high);
            lut[i] = uchar(clamp8(v * 255.0));
        }
        applyLut(image, lut, lut, lut);
        break;
    }
    case FilterKind::WhiteBalance: {
        // Temperature warms by lifting red and dropping blue; tint moves
        // between green and magenta. Both are gentle multipliers rather than
        // a full chromatic-adaptation model, which is what a page-layout
        // application's white balance is for: correcting a photograph that
        // looks a bit blue.
        const double temperature = filter.value(0);
        const double tint = filter.value(1);
        Lut r = identityLut(), g = identityLut(), b = identityLut();
        for (int i = 0; i < 256; ++i) {
            r[i] = uchar(clamp8(i * (1 + temperature * 0.3)));
            g[i] = uchar(clamp8(i * (1 - tint * 0.2)));
            b[i] = uchar(clamp8(i * (1 - temperature * 0.3)));
        }
        applyLut(image, r, g, b);
        break;
    }
    case FilterKind::Saturation: {
        const double amount = filter.value(0);
        const double factor = amount >= 0 ? 1.0 + amount * 2.0 : 1.0 + amount;
        for (int y = 0; y < image.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                const QRgb p = line[x];
                const double luma = 0.299 * qRed(p) + 0.587 * qGreen(p) + 0.114 * qBlue(p);
                line[x] = qRgba(clamp8(luma + (qRed(p) - luma) * factor),
                                clamp8(luma + (qGreen(p) - luma) * factor),
                                clamp8(luma + (qBlue(p) - luma) * factor), qAlpha(p));
            }
        }
        break;
    }
    case FilterKind::HueSaturation: {
        const bool colourise = filter.value(3) >= 0.5;
        const double hue = colourise ? filter.value(4) : filter.value(0);
        const double s = filter.value(1);
        const double l = filter.value(2);
        // A photograph repeats colours a great deal, and the HSL round trip is
        // the slow part, so the last colour's answer is kept. `lastIn` starts
        // at 0, which no opaque-ised pixel below can equal.
        QRgb lastIn = 0, lastOut = 0;
        for (int y = 0; y < image.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                const QRgb p = line[x];
                const QRgb rgb = p | 0xff000000u;
                if (rgb != lastIn) {
                    double c[3] = {qRed(p) / 255.0, qGreen(p) / 255.0, qBlue(p) / 255.0};
                    hueSaturation(c, hue, s, l, colourise);
                    lastIn = rgb;
                    lastOut = qRgb(clamp8(c[0] * 255.0), clamp8(c[1] * 255.0),
                                   clamp8(c[2] * 255.0));
                }
                line[x] = (lastOut & 0x00ffffffu) | (p & 0xff000000u);
            }
        }
        break;
    }
    case FilterKind::Sharpen: {
        const double amount = qBound(0.0, filter.value(0), 1.0) * 2.0;
        const double k[9] = {0,          -amount / 4, 0,
                             -amount / 4, 1 + amount,  -amount / 4,
                             0,          -amount / 4, 0};
        convolve(image, k, 0);
        break;
    }
    case FilterKind::Blur:
        boxBlur(image, int(qRound(filter.value(0))));
        break;
    case FilterKind::Greyscale: {
        for (int y = 0; y < image.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                const QRgb p = line[x];
                const int luma = clamp8(0.299 * qRed(p) + 0.587 * qGreen(p) + 0.114 * qBlue(p));
                line[x] = qRgba(luma, luma, luma, qAlpha(p));
            }
        }
        break;
    }
    case FilterKind::Invert: {
        Lut lut{};
        for (int i = 0; i < 256; ++i)
            lut[i] = uchar(255 - i);
        applyLut(image, lut, lut, lut);
        break;
    }
    case FilterKind::RedEye: {
        // Red-eye is red that is much stronger than both other channels. Where
        // that is true the red is pulled down to the green-blue average, which
        // leaves a dark pupil rather than a grey smudge. The strength is how
        // far down it is pulled, so the slider can be eased off on a
        // photograph where the correction is too strong.
        const double strength = qBound(0.0, filter.value(0), 1.0);
        for (int y = 0; y < image.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                const QRgb p = line[x];
                const int r = qRed(p);
                const int gb = (qGreen(p) + qBlue(p)) / 2;
                if (r > 60 && r > gb * 3 / 2) {
                    const int target = qMin(r, gb);
                    line[x] = qRgba(clamp8(r + (target - r) * strength), qGreen(p), qBlue(p),
                                    qAlpha(p));
                }
            }
        }
        break;
    }
    case FilterKind::FaceRetouch:
        faceRetouch(image, qBound(0.0, filter.value(0), 1.0));
        break;
    case FilterKind::AutoFocus:
        // On its own, with no mask to read, it is a blur of the whole
        // picture; Stack::apply() is where it meets the subject.
        boxBlur(image, focusRadius(image.size(), filter.value(0)));
        break;
    case FilterKind::Sepia: {
        const double amount = qBound(0.0, filter.value(0), 1.0);
        for (int y = 0; y < image.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                const QRgb p = line[x];
                const double luma = 0.299 * qRed(p) + 0.587 * qGreen(p) + 0.114 * qBlue(p);
                const double r = qMin(255.0, luma * 1.07 + 24);
                const double g = luma * 0.94 + 10;
                const double b = luma * 0.72;
                line[x] = qRgba(clamp8(qRed(p) + (r - qRed(p)) * amount),
                                clamp8(qGreen(p) + (g - qGreen(p)) * amount),
                                clamp8(qBlue(p) + (b - qBlue(p)) * amount), qAlpha(p));
            }
        }
        break;
    }
    case FilterKind::Duotone: {
        const QColor tone = QColor::fromHsvF(qBound(0.0, filter.value(0) / 360.0, 0.999), 0.65,
                                             0.95);
        const double amount = qBound(0.0, filter.value(1), 1.0);
        for (int y = 0; y < image.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                const QRgb p = line[x];
                const double t = (0.299 * qRed(p) + 0.587 * qGreen(p) + 0.114 * qBlue(p)) / 255.0;
                const double r = tone.redF() * 255.0 * t;
                const double g = tone.greenF() * 255.0 * t;
                const double b = tone.blueF() * 255.0 * t;
                line[x] = qRgba(clamp8(qRed(p) + (r - qRed(p)) * amount),
                                clamp8(qGreen(p) + (g - qGreen(p)) * amount),
                                clamp8(qBlue(p) + (b - qBlue(p)) * amount), qAlpha(p));
            }
        }
        break;
    }
    case FilterKind::Posterise: {
        const int levels = qBound(2, int(qRound(filter.value(0))), 64);
        Lut lut{};
        for (int i = 0; i < 256; ++i) {
            const int step = int(i * levels / 256);
            lut[i] = uchar(clamp8(step * 255.0 / (levels - 1)));
        }
        applyLut(image, lut, lut, lut);
        break;
    }
    case FilterKind::Threshold: {
        const int level = clamp8(qBound(0.0, filter.value(0), 1.0) * 255.0);
        for (int y = 0; y < image.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                const QRgb p = line[x];
                const int luma = clamp8(0.299 * qRed(p) + 0.587 * qGreen(p) + 0.114 * qBlue(p));
                const int v = luma >= level ? 255 : 0;
                line[x] = qRgba(v, v, v, qAlpha(p));
            }
        }
        break;
    }
    case FilterKind::Vignette: {
        const double amount = qBound(0.0, filter.value(0), 1.0);
        const double radius = qMax(0.05, filter.value(1));
        const double cx = image.width() / 2.0;
        const double cy = image.height() / 2.0;
        const double maximum = std::hypot(cx, cy) * radius;
        for (int y = 0; y < image.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                const double d = std::hypot(x - cx, y - cy) / maximum;
                const double shade = 1.0 - amount * qBound(0.0, d - 0.6, 1.0) / 0.4;
                const QRgb p = line[x];
                line[x] = qRgba(clamp8(qRed(p) * shade), clamp8(qGreen(p) * shade),
                                clamp8(qBlue(p) * shade), qAlpha(p));
            }
        }
        break;
    }
    case FilterKind::Pixelate: {
        const int block = qBound(2, int(qRound(filter.value(0))), 256);
        for (int by = 0; by < image.height(); by += block) {
            for (int bx = 0; bx < image.width(); bx += block) {
                long r = 0, g = 0, b = 0, a = 0, n = 0;
                const int yEnd = qMin(by + block, image.height());
                const int xEnd = qMin(bx + block, image.width());
                for (int y = by; y < yEnd; ++y) {
                    const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
                    for (int x = bx; x < xEnd; ++x) {
                        r += qRed(line[x]);
                        g += qGreen(line[x]);
                        b += qBlue(line[x]);
                        a += qAlpha(line[x]);
                        ++n;
                    }
                }
                if (!n)
                    continue;
                const QRgb mean = qRgba(int(r / n), int(g / n), int(b / n), int(a / n));
                for (int y = by; y < yEnd; ++y) {
                    QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
                    for (int x = bx; x < xEnd; ++x)
                        line[x] = mean;
                }
            }
        }
        break;
    }
    case FilterKind::Emboss: {
        const double amount = qBound(0.0, filter.value(0), 1.0) * 2.0;
        const double k[9] = {-amount, -amount, 0, -amount, 1, amount, 0, amount, amount};
        convolve(image, k, 0);
        break;
    }
    case FilterKind::Diffuse: {
        // Each pixel takes the colour of a neighbour picked from a fixed
        // pseudo-random sequence. Fixed, because the same picture has to
        // diffuse the same way every time it is drawn — a filter that changed
        // between two repaints would shimmer under the pointer and would make
        // a printed page differ from the one on screen.
        const int radius = qBound(1, int(qRound(filter.value(0))), 64);
        const QImage source = image;
        quint32 seed = 0x9e3779b9;
        for (int y = 0; y < image.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                seed = seed * 1664525u + 1013904223u;
                const int dx = int((seed >> 16) % quint32(2 * radius + 1)) - radius;
                seed = seed * 1664525u + 1013904223u;
                const int dy = int((seed >> 16) % quint32(2 * radius + 1)) - radius;
                const int sx = std::clamp(x + dx, 0, image.width() - 1);
                const int sy = std::clamp(y + dy, 0, image.height() - 1);
                line[x] = reinterpret_cast<const QRgb *>(source.constScanLine(sy))[sx];
            }
        }
        break;
    }
    }
    return image;
}

// --------------------------------------------------- the one-click two
//
// §9.17 controls 7 and 8. Both measure the same thing and both answer with a
// `Levels` filter; the whole difference between them is whether the gamma
// comes with it.

namespace {

struct ToneRange
{
    bool valid = false;
    /** The `Levels` filter's three parameters, in its own units. */
    double black = 0.0;
    double white = 1.0;
    double gamma = 1.0;
};

/** Where @a source's tones actually start, stop and sit in the middle.
 *
 *  Luminance rather than per-channel, because `FilterKind::Levels` is one
 *  tone curve over all three channels — see the header.
 */
ToneRange measureTones(const QImage &source)
{
    if (source.isNull())
        return {};

    const QImage image = asArgb(source);
    std::array<qint64, 256> bins{};
    qint64 total = 0;
    for (int y = 0; y < image.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb p = line[x];
            // A straightened picture has transparent corners and a cut-out one
            // has a transparent background. Counting them pins the black point
            // at whatever `qGray` makes of a transparent pixel, which is a fact
            // about the corner and not about the photograph.
            if (qAlpha(p) == 0)
                continue;
            ++bins[std::size_t(qGray(p))];
            ++total;
        }
    }
    if (total == 0)
        return {};

    // Half a percent off each end. A photograph reaches 0 and 255 in a handful
    // of pixels far more often than it does not — one blown highlight is
    // enough — and a stretch measured from the outright extremes is then the
    // identity on exactly the pictures this button exists for.
    const qint64 clip = qMax<qint64>(1, total / 200);
    int low = 0;
    for (qint64 seen = 0; low < 255; ++low) {
        seen += bins[std::size_t(low)];
        if (seen >= clip)
            break;
    }
    int high = 255;
    for (qint64 seen = 0; high > 0; --high) {
        seen += bins[std::size_t(high)];
        if (seen >= clip)
            break;
    }
    // A flat picture — one tone, or two next to each other. Stretching that
    // over the whole range is a posterise and not an adjustment.
    if (high - low < 2)
        return {};

    // The median of what is left. `Levels` raises the stretched value to
    // 1/gamma, so the gamma that lands the median on mid grey is
    // log(t) / log(0.5).
    qint64 half = 0;
    for (int i = low; i <= high; ++i)
        half += bins[std::size_t(i)];
    half /= 2;
    int median = low;
    for (qint64 seen = 0; median < high; ++median) {
        seen += bins[std::size_t(median)];
        if (seen >= half)
            break;
    }

    ToneRange out;
    out.valid = true;
    out.black = low / 255.0;
    out.white = high / 255.0;
    const double t = double(median - low) / double(high - low);
    out.gamma = (t > 0.01 && t < 0.99)
        ? qBound(0.1, std::log(t) / std::log(0.5), 4.0)
        : 1.0;
    return out;
}

} // namespace

Filter autoLevels(const QImage &image)
{
    // An identity `Levels` when there is nothing to measure, so that the
    // caller's "did this do anything" is `isIdentity()` and not a second rule.
    Filter filter = Filter::make(FilterKind::Levels);
    const ToneRange tones = measureTones(image);
    if (!tones.valid)
        return filter;
    filter.setValue(0, tones.black);
    filter.setValue(1, tones.white);
    filter.setValue(2, tones.gamma);
    return filter;
}

Filter autoContrast(const QImage &image)
{
    Filter filter = autoLevels(image);
    filter.setValue(2, 1.0); // the one difference between the two (§9.17)
    return filter;
}

// --------------------------------------------------------------- the stack

bool Stack::isIdentity() const
{
    for (const Filter &filter : filters)
        if (filter.enabled && !filter.isIdentity())
            return false;
    return true;
}

QImage Stack::apply(const QImage &source) const
{
    if (isIdentity() || source.isNull())
        return source;
    QImage image = asArgb(source);
    for (const Filter &filter : filters) {
        if (!filter.enabled || filter.isIdentity())
            continue;
        if (filter.mask.isWholePicture()) {
            image = applyFilter(image, filter);
            continue;
        }
        const QImage mask = filter.mask.rasterise(image.size());
        const QImage filtered = filter.kind == FilterKind::AutoFocus
            ? focusBlur(image, focusRadius(image.size(), filter.value(0)), mask)
            : applyFilter(image, filter);
        blendThroughMask(image, filtered, mask);
    }
    return image;
}

QString Stack::fingerprint() const
{
    if (isEmpty())
        return QString();
    const QByteArray json = QJsonDocument(toJson()).toJson(QJsonDocument::Compact);
    return QString::fromLatin1(
        QCryptographicHash::hash(json, QCryptographicHash::Sha1).toHex().left(16));
}

QJsonObject Stack::toJson() const
{
    QJsonObject o;
    QJsonArray array;
    for (const Filter &filter : filters)
        array.append(filter.toJson());
    if (!array.isEmpty())
        o[QStringLiteral("filters")] = array;
    return o;
}

Stack Stack::fromJson(const QJsonObject &o)
{
    Stack stack;
    const QJsonArray array = o.value(QStringLiteral("filters")).toArray();
    for (const QJsonValue &value : array)
        stack.filters.append(Filter::fromJson(value.toObject()));
    return stack;
}

// ------------------------------------------------------------- favourites

namespace Favourites {

namespace {
QString group()
{
    return QStringLiteral("photoFilterFavourites");
}
} // namespace

QStringList names()
{
    QSettings settings;
    settings.beginGroup(group());
    QStringList out = settings.childKeys();
    out.sort(Qt::CaseInsensitive);
    return out;
}

Stack load(const QString &name)
{
    QSettings settings;
    settings.beginGroup(group());
    const QByteArray json = settings.value(name).toByteArray();
    return Stack::fromJson(QJsonDocument::fromJson(json).object());
}

void save(const QString &name, const Stack &stack)
{
    if (name.trimmed().isEmpty())
        return;
    QSettings settings;
    settings.beginGroup(group());
    settings.setValue(name.trimmed(),
                      QJsonDocument(stack.toJson()).toJson(QJsonDocument::Compact));
}

void remove(const QString &name)
{
    QSettings settings;
    settings.beginGroup(group());
    settings.remove(name);
}

} // namespace Favourites

} // namespace Pic
