#include "Scheme.h"

#include <QJsonArray>

namespace Ink {
namespace {

/** A CMYK colour from a hue, a saturation and a lightness.
 *
 *  Scheme colours are *described* in hue terms — "the base, a light wash of
 *  the base, its complement" — and *stored* in CMYK, because this is a print
 *  application and a scheme has to be printable. So the recipe is worked out in
 *  HSL and converted once, here, rather than scheme colours being HSL values
 *  that every separation would have to convert again. */
Colour fromHsl(double hue, double saturation, double lightness)
{
    const QColor c = Colour::hsl(hue, saturation, lightness).rgbApproximation();
    const double rgb[3] = {c.redF(), c.greenF(), c.blueF()};
    double cmyk[4];
    rgbToCmyk(rgb, cmyk);
    return Colour::cmyk(cmyk[0], cmyk[1], cmyk[2], cmyk[3]);
}

} // namespace

Colour Scheme::colourFor(int number) const
{
    if (number < 1 || number > Slots)
        return Colour::none();
    return slot[number - 1];
}

void Scheme::setColourFor(int number, const Colour &colour)
{
    if (number < 1 || number > Slots)
        return;
    slot[number - 1] = colour;
}

bool Scheme::isEmpty() const
{
    for (const Colour &c : slot)
        if (c.isSet())
            return false;
    return true;
}

QJsonObject Scheme::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")] = id;
    o[QStringLiteral("name")] = name;
    QJsonArray colours;
    for (const Colour &c : slot)
        colours.append(c.toJson());
    o[QStringLiteral("colours")] = colours;
    return o;
}

Scheme Scheme::fromJson(const QJsonObject &o)
{
    Scheme s;
    s.id = o.value(QStringLiteral("id")).toString();
    s.name = o.value(QStringLiteral("name")).toString();
    const QJsonArray colours = o.value(QStringLiteral("colours")).toArray();
    for (int i = 0; i < Slots && i < colours.size(); ++i)
        s.slot[i] = Colour::fromJson(colours.at(i));
    return s;
}

bool Scheme::operator==(const Scheme &o) const
{
    if (id != o.id || name != o.name)
        return false;
    for (int i = 0; i < Slots; ++i)
        if (!(slot[i] == o.slot[i]))
            return false;
    return true;
}

Scheme schemeFromHue(const QString &id, const QString &name, double hue)
{
    Scheme s;
    s.id = id;
    s.name = name;
    // The recipe, in the order the five numbers are usually used: a dark
    // neutral for type, the base for headings and rules, a light wash for
    // panels and fills, the complement for an accent that has to be noticed,
    // and a muted neighbour for everything that must not be.
    s.slot[0] = fromHsl(hue, 0.35, 0.16);
    s.slot[1] = fromHsl(hue, 0.70, 0.42);
    s.slot[2] = fromHsl(hue, 0.45, 0.88);
    s.slot[3] = fromHsl(hue + 180.0, 0.65, 0.48);
    s.slot[4] = fromHsl(hue + 35.0, 0.25, 0.62);
    return s;
}

QVector<Scheme> presetSchemes()
{
    // Twelve base hues, a third of a turn apart in threes so that neighbouring
    // entries in the panel are visibly different rather than almost the same.
    // The names are descriptive and ours.
    struct Entry
    {
        const char *id;
        const char *name;
        double hue;
    };
    static const Entry entries[] = {
        {"harbour", "Harbour", 205},    {"ironwork", "Ironwork", 230},
        {"orchard", "Orchard", 95},     {"seagrass", "Seagrass", 155},
        {"terracotta", "Terracotta", 18}, {"plum", "Plum", 310},
        {"saffron", "Saffron", 42},     {"slate", "Slate", 215},
        {"heather", "Heather", 275},    {"brickwork", "Brickwork", 5},
        {"moss", "Moss", 120},          {"inkwell", "Inkwell", 250},
    };
    QVector<Scheme> out;
    out.reserve(int(std::size(entries)));
    for (const Entry &e : entries)
        out.append(schemeFromHue(QString::fromLatin1(e.id), QString::fromLatin1(e.name), e.hue));

    // Two achromatic schemes, because a great many jobs are printed in black
    // and one other thing. They cannot come out of a hue recipe, so they are
    // written out.
    Scheme mono;
    mono.id = QStringLiteral("monochrome");
    mono.name = QStringLiteral("Monochrome");
    mono.slot[0] = Colour::cmykPercent(0, 0, 0, 100);
    mono.slot[1] = Colour::cmykPercent(0, 0, 0, 70);
    mono.slot[2] = Colour::cmykPercent(0, 0, 0, 12);
    mono.slot[3] = Colour::cmykPercent(0, 0, 0, 45);
    mono.slot[4] = Colour::cmykPercent(0, 0, 0, 25);
    out.append(mono);

    Scheme press;
    press.id = QStringLiteral("two-colour");
    press.name = QStringLiteral("Two Colour");
    press.slot[0] = Colour::cmykPercent(0, 0, 0, 100);
    press.slot[1] = Colour::cmykPercent(100, 60, 0, 10);
    press.slot[2] = Colour::cmykPercent(20, 12, 0, 2);
    press.slot[3] = Colour::cmykPercent(0, 0, 0, 60);
    press.slot[4] = Colour::cmykPercent(60, 36, 0, 6);
    out.append(press);
    return out;
}

Scheme presetScheme(const QString &id)
{
    for (const Scheme &s : presetSchemes())
        if (s.id == id)
            return s;
    return Scheme();
}

} // namespace Ink
