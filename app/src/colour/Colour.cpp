#include "Colour.h"

#include <QHashFunctions>
#include <QtMath>

#include <algorithm>

namespace Ink {
namespace {

double clamp01(double v)
{
    return std::clamp(v, 0.0, 1.0);
}

/** A channel written to a file. Rounded to six places so that a value typed as
 *  a percentage — 0.6 from "60%" — comes back as 0.6 rather than as
 *  0.59999999999999998, and so two saves of the same publication are the same
 *  bytes. Six places is finer than any press and far finer than any slider. */
double store(double v)
{
    return qRound(v * 1e6) / 1e6;
}

bool same(double a, double b)
{
    // Not qFuzzyCompare: it is a *relative* comparison and says 0.0 and 1e-12
    // differ by everything. Channels are 0…1 (or 0…360), so an absolute
    // tolerance is the right test, and it has to be coarser than store()'s
    // rounding or a saved colour would not equal the one it was saved from.
    return std::abs(a - b) < 5e-7;
}

} // namespace

QString spaceToken(Space space)
{
    switch (space) {
    case Space::None:
        return QStringLiteral("none");
    case Space::Rgb:
        return QStringLiteral("rgb");
    case Space::Cmyk:
        return QStringLiteral("cmyk");
    case Space::Hsl:
        return QStringLiteral("hsl");
    case Space::Grey:
        return QStringLiteral("grey");
    case Space::Spot:
        return QStringLiteral("spot");
    case Space::Registration:
        return QStringLiteral("registration");
    case Space::Scheme:
        return QStringLiteral("scheme");
    }
    return QStringLiteral("none");
}

Space spaceFromToken(const QString &token, bool *ok)
{
    static const QHash<QString, Space> table = {
        {QStringLiteral("none"), Space::None},
        {QStringLiteral("rgb"), Space::Rgb},
        {QStringLiteral("cmyk"), Space::Cmyk},
        {QStringLiteral("hsl"), Space::Hsl},
        {QStringLiteral("grey"), Space::Grey},
        {QStringLiteral("gray"), Space::Grey},
        {QStringLiteral("spot"), Space::Spot},
        {QStringLiteral("registration"), Space::Registration},
        {QStringLiteral("scheme"), Space::Scheme},
    };
    const auto at = table.constFind(token);
    if (ok)
        *ok = at != table.constEnd();
    return at == table.constEnd() ? Space::None : *at;
}

QString spaceName(Space space)
{
    switch (space) {
    case Space::None:
        return QStringLiteral("None");
    case Space::Rgb:
        return QStringLiteral("RGB");
    case Space::Cmyk:
        return QStringLiteral("CMYK");
    case Space::Hsl:
        return QStringLiteral("HSL");
    case Space::Grey:
        return QStringLiteral("Greyscale");
    case Space::Spot:
        return QStringLiteral("Spot");
    case Space::Registration:
        return QStringLiteral("Registration");
    case Space::Scheme:
        return QStringLiteral("Scheme");
    }
    return QStringLiteral("None");
}

int channelCount(Space space)
{
    switch (space) {
    case Space::Rgb:
    case Space::Hsl:
        return 3;
    case Space::Cmyk:
        return 4;
    case Space::Grey:
        return 1;
    case Space::None:
    case Space::Spot:
    case Space::Registration:
    case Space::Scheme:
        return 0;
    }
    return 0;
}

// ------------------------------------------------------------- construction

Colour Colour::rgb(double r, double g, double b, double alpha)
{
    Colour c;
    c.space = Space::Rgb;
    c.ch[0] = clamp01(r);
    c.ch[1] = clamp01(g);
    c.ch[2] = clamp01(b);
    c.alpha = clamp01(alpha);
    return c;
}

Colour Colour::rgb8(int r, int g, int b, int alpha)
{
    return rgb(r / 255.0, g / 255.0, b / 255.0, alpha / 255.0);
}

Colour Colour::cmyk(double c, double m, double y, double k, double alpha)
{
    Colour out;
    out.space = Space::Cmyk;
    out.ch[0] = clamp01(c);
    out.ch[1] = clamp01(m);
    out.ch[2] = clamp01(y);
    out.ch[3] = clamp01(k);
    out.alpha = clamp01(alpha);
    return out;
}

Colour Colour::cmykPercent(double c, double m, double y, double k)
{
    return cmyk(c / 100.0, m / 100.0, y / 100.0, k / 100.0);
}

Colour Colour::hsl(double hue, double saturation, double lightness, double alpha)
{
    Colour c;
    c.space = Space::Hsl;
    // Hue wraps rather than clamps: 370 degrees is 10 degrees, and a hue
    // slider dragged past the end should come round rather than stick.
    double h = std::fmod(hue, 360.0);
    if (h < 0)
        h += 360.0;
    c.ch[0] = h;
    c.ch[1] = clamp01(saturation);
    c.ch[2] = clamp01(lightness);
    c.alpha = clamp01(alpha);
    return c;
}

Colour Colour::grey(double black, double alpha)
{
    Colour c;
    c.space = Space::Grey;
    c.ch[0] = clamp01(black);
    c.alpha = clamp01(alpha);
    return c;
}

Colour Colour::spotInk(const QString &name, double tint, double alpha)
{
    Colour c;
    c.space = Space::Spot;
    c.spot = name;
    c.tint = std::clamp(tint, -100.0, 100.0);
    c.alpha = clamp01(alpha);
    return c;
}

Colour Colour::schemeSlot(int slot, double tint)
{
    Colour c;
    c.space = Space::Scheme;
    c.slot = std::clamp(slot, 1, 5);
    c.tint = std::clamp(tint, -100.0, 100.0);
    return c;
}

Colour Colour::defaultInk()
{
    // 85% black: the same darkness as the #1b2026 this replaced, on one plate.
    return grey(0.85);
}

Colour Colour::registration()
{
    Colour c;
    c.space = Space::Registration;
    return c;
}

Colour Colour::fromQColor(const QColor &c)
{
    if (!c.isValid())
        return none();
    return rgb(c.redF(), c.greenF(), c.blueF(), c.alphaF());
}

Colour Colour::withTint(double t) const
{
    Colour c = *this;
    c.tint = std::clamp(t, -100.0, 100.0);
    return c;
}

Colour Colour::withAlpha(double a) const
{
    Colour c = *this;
    c.alpha = clamp01(a);
    return c;
}

// ------------------------------------------------------------------- tinting

Colour Colour::tinted() const
{
    if (qFuzzyIsNull(tint) || !isSet())
        return *this;

    // Positive tint lightens towards the paper, negative darkens towards
    // black (`X9` p. 95). Each space does it in its own terms, because a tint
    // worked out in RGB and converted back would not be the same colour and
    // would not separate the same way.
    const double t = std::clamp(tint, -100.0, 100.0) / 100.0;
    Colour c = *this;
    c.tint = 0;

    switch (space) {
    case Space::Rgb:
        for (int i = 0; i < 3; ++i)
            c.ch[i] = t > 0 ? ch[i] + (1.0 - ch[i]) * t : ch[i] * (1.0 + t);
        break;
    case Space::Cmyk:
        if (t > 0) {
            // Less ink is a lighter colour: the paper does the lightening, and
            // no white ink is involved.
            for (int i = 0; i < 4; ++i)
                c.ch[i] = ch[i] * (1.0 - t);
        } else {
            // Darker means more black, with the chromatic inks left where they
            // are so the hue survives the shading.
            c.ch[3] = ch[3] + (1.0 - ch[3]) * (-t);
        }
        break;
    case Space::Hsl:
        c.ch[2] = t > 0 ? ch[2] + (1.0 - ch[2]) * t : ch[2] * (1.0 + t);
        break;
    case Space::Grey:
        c.ch[0] = t > 0 ? ch[0] * (1.0 - t) : ch[0] + (1.0 - ch[0]) * (-t);
        break;
    case Space::Spot:
    case Space::Scheme:
        // Not flattenable here: a spot's tint is a coverage of that ink and a
        // scheme slot has no channels at all until the publication's scheme
        // says what it is. Both keep their tint and are resolved in
        // Pipeline.cpp, which has the palette and the scheme to hand.
        return *this;
    case Space::Registration:
    case Space::None:
        break;
    }
    return c;
}

// ------------------------------------------------------------- conversions

void cmykToRgb(const double cmyk[4], double rgb[3])
{
    const double k = clamp01(cmyk[3]);
    for (int i = 0; i < 3; ++i)
        rgb[i] = (1.0 - clamp01(cmyk[i])) * (1.0 - k);
}

void rgbToCmyk(const double rgb[3], double cmyk[4])
{
    const double r = clamp01(rgb[0]);
    const double g = clamp01(rgb[1]);
    const double b = clamp01(rgb[2]);
    const double k = 1.0 - std::max({r, g, b});
    cmyk[3] = k;
    if (k >= 1.0 - 1e-9) {
        cmyk[0] = cmyk[1] = cmyk[2] = 0.0;
        return;
    }
    cmyk[0] = (1.0 - r - k) / (1.0 - k);
    cmyk[1] = (1.0 - g - k) / (1.0 - k);
    cmyk[2] = (1.0 - b - k) / (1.0 - k);
}

QColor Colour::rgbApproximation() const
{
    const Colour c = tinted();
    QColor out;
    switch (c.space) {
    case Space::None:
        return QColor();
    case Space::Rgb:
        out = QColor::fromRgbF(float(c.ch[0]), float(c.ch[1]), float(c.ch[2]));
        break;
    case Space::Cmyk: {
        double rgbv[3];
        cmykToRgb(c.ch, rgbv);
        out = QColor::fromRgbF(float(rgbv[0]), float(rgbv[1]), float(rgbv[2]));
        break;
    }
    case Space::Hsl:
        out = QColor::fromHslF(float(c.ch[0] / 360.0), float(c.ch[1]), float(c.ch[2]));
        break;
    case Space::Grey: {
        const float v = float(1.0 - c.ch[0]);
        out = QColor::fromRgbF(v, v, v);
        break;
    }
    case Space::Registration:
        out = QColor(Qt::black);
        break;
    case Space::Spot:
    case Space::Scheme:
        // No palette here, so there is no honest answer. A mid grey is the
        // least misleading one: it is visibly not the ink, which is what a
        // caller that has lost the palette should see. Ink::display() is the
        // function with the palette, and the application never calls this one
        // for a named colour.
        out = QColor(128, 128, 128);
        break;
    }
    if (out.isValid())
        out.setAlphaF(float(clamp01(c.alpha)));
    return out;
}

// -------------------------------------------------------------------- json

QJsonValue Colour::toJson() const
{
    if (space == Space::None)
        return QJsonValue(QStringLiteral("none"));

    QJsonObject o;
    o[QStringLiteral("space")] = spaceToken(space);
    switch (space) {
    case Space::Rgb:
        o[QStringLiteral("r")] = store(ch[0]);
        o[QStringLiteral("g")] = store(ch[1]);
        o[QStringLiteral("b")] = store(ch[2]);
        break;
    case Space::Cmyk:
        o[QStringLiteral("c")] = store(ch[0]);
        o[QStringLiteral("m")] = store(ch[1]);
        o[QStringLiteral("y")] = store(ch[2]);
        o[QStringLiteral("k")] = store(ch[3]);
        break;
    case Space::Hsl:
        o[QStringLiteral("h")] = store(ch[0]);
        o[QStringLiteral("s")] = store(ch[1]);
        o[QStringLiteral("l")] = store(ch[2]);
        break;
    case Space::Grey:
        o[QStringLiteral("k")] = store(ch[0]);
        break;
    case Space::Spot:
        o[QStringLiteral("ink")] = spot;
        break;
    case Space::Scheme:
        o[QStringLiteral("slot")] = slot;
        break;
    case Space::Registration:
    case Space::None:
        break;
    }
    if (!qFuzzyIsNull(tint))
        o[QStringLiteral("tint")] = store(tint);
    if (!qFuzzyCompare(alpha, 1.0))
        o[QStringLiteral("alpha")] = store(alpha);
    return o;
}

Colour Colour::fromJson(const QJsonValue &v)
{
    // Three shapes are read, and only the first is written:
    //
    //   an object   — a colour of this model, in its own space
    //   "#rrggbb"   — a solid RGB colour, which is every colour in a file
    //                 written before this phase, and in the Python app's files
    //   "none"      — no colour
    //
    // A string is a legacy reading and is marked Space::Rgb, which is honest:
    // that is what an `#rrggbb` was. Nothing is invented for it — no CMYK is
    // guessed, because a guess would be indistinguishable from an authored
    // value the next time the file was read.
    if (v.isString()) {
        const QString s = v.toString();
        if (s.isEmpty() || s == QLatin1String("none"))
            return none();
        const QColor c(s);
        return c.isValid() ? fromQColor(c) : none();
    }
    if (!v.isObject())
        return none();

    const QJsonObject o = v.toObject();
    bool ok = false;
    const Space space = spaceFromToken(o.value(QStringLiteral("space")).toString(), &ok);
    if (!ok)
        return none();

    Colour c;
    c.space = space;
    switch (space) {
    case Space::Rgb:
        c.ch[0] = clamp01(o.value(QStringLiteral("r")).toDouble());
        c.ch[1] = clamp01(o.value(QStringLiteral("g")).toDouble());
        c.ch[2] = clamp01(o.value(QStringLiteral("b")).toDouble());
        break;
    case Space::Cmyk:
        c.ch[0] = clamp01(o.value(QStringLiteral("c")).toDouble());
        c.ch[1] = clamp01(o.value(QStringLiteral("m")).toDouble());
        c.ch[2] = clamp01(o.value(QStringLiteral("y")).toDouble());
        c.ch[3] = clamp01(o.value(QStringLiteral("k")).toDouble());
        break;
    case Space::Hsl:
        c.ch[0] = o.value(QStringLiteral("h")).toDouble();
        c.ch[1] = clamp01(o.value(QStringLiteral("s")).toDouble());
        c.ch[2] = clamp01(o.value(QStringLiteral("l")).toDouble());
        break;
    case Space::Grey:
        c.ch[0] = clamp01(o.value(QStringLiteral("k")).toDouble());
        break;
    case Space::Spot:
        c.spot = o.value(QStringLiteral("ink")).toString();
        // A spot with no name is not a spot. It becomes `None` rather than an
        // ink called "", which would print a plate with no name on it.
        if (c.spot.isEmpty())
            return none();
        break;
    case Space::Scheme:
        c.slot = std::clamp(o.value(QStringLiteral("slot")).toInt(), 1, 5);
        break;
    case Space::Registration:
    case Space::None:
        break;
    }
    c.tint = std::clamp(o.value(QStringLiteral("tint")).toDouble(), -100.0, 100.0);
    c.alpha = o.contains(QStringLiteral("alpha"))
        ? clamp01(o.value(QStringLiteral("alpha")).toDouble())
        : 1.0;
    return c;
}

bool Colour::operator==(const Colour &o) const
{
    if (space != o.space || !same(tint, o.tint) || !same(alpha, o.alpha))
        return false;
    switch (space) {
    case Space::Spot:
        return spot == o.spot;
    case Space::Scheme:
        return slot == o.slot;
    case Space::None:
    case Space::Registration:
        return true;
    default:
        break;
    }
    const int n = channelCount(space);
    for (int i = 0; i < n; ++i)
        if (!same(ch[i], o.ch[i]))
            return false;
    return true;
}

size_t qHash(const Colour &c, size_t seed)
{
    // Quantised to the same six places toJson() writes, so two colours that
    // compare equal hash equally — which "collect every colour used" depends
    // on, since it keys a hash by colour.
    // ::qHash, not qHash: inside this namespace the unqualified name finds
    // this function and nothing else.
    size_t h = ::qHash(int(c.space), seed);
    const int n = channelCount(c.space);
    for (int i = 0; i < n; ++i)
        h = ::qHash(qRound64(c.ch[i] * 1e6), h);
    h = ::qHash(qRound64(c.tint * 1e6), h);
    h = ::qHash(qRound64(c.alpha * 1e6), h);
    if (c.space == Space::Spot)
        h = ::qHash(c.spot, h);
    if (c.space == Space::Scheme)
        h = ::qHash(c.slot, h);
    return h;
}

Colour inSpace(const QColor &rgb, Space space, double tint)
{
    switch (space) {
    case Space::Cmyk: {
        double in[3] = {rgb.redF(), rgb.greenF(), rgb.blueF()};
        double out[4];
        rgbToCmyk(in, out);
        return Colour::cmyk(out[0], out[1], out[2], out[3]).withTint(tint);
    }
    case Space::Hsl:
        return Colour::hsl(qMax(0, rgb.hue()), rgb.hslSaturationF(), rgb.lightnessF())
            .withTint(tint);
    case Space::Grey:
        return Colour::grey(1.0 - rgb.lightnessF()).withTint(tint);
    case Space::Registration:
        // Registration is every plate at once and has no numbers to carry.
        return Colour::registration();
    default:
        return Colour::fromQColor(rgb).withTint(tint);
    }
}

} // namespace Ink
