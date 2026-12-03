#include "Palette.h"

namespace Ink {

// --------------------------------------------------------------------- spot

QJsonObject Spot::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("name")] = name;
    o[QStringLiteral("alternate")] = alternate.toJson();
    if (overprint)
        o[QStringLiteral("overprint")] = true;
    return o;
}

Spot Spot::fromJson(const QJsonObject &o)
{
    Spot s;
    s.name = o.value(QStringLiteral("name")).toString();
    s.alternate = Colour::fromJson(o.value(QStringLiteral("alternate")));
    s.overprint = o.value(QStringLiteral("overprint")).toBool();
    return s;
}

bool Spot::operator==(const Spot &o) const
{
    return name == o.name && alternate == o.alternate && overprint == o.overprint;
}

// ------------------------------------------------------------------ swatch

QJsonObject Swatch::toJson() const
{
    QJsonObject o;
    if (!name.isEmpty())
        o[QStringLiteral("name")] = name;
    o[QStringLiteral("colour")] = colour.toJson();
    if (global)
        o[QStringLiteral("global")] = true;
    return o;
}

Swatch Swatch::fromJson(const QJsonObject &o)
{
    Swatch s;
    s.name = o.value(QStringLiteral("name")).toString();
    s.colour = Colour::fromJson(o.value(QStringLiteral("colour")));
    s.global = o.value(QStringLiteral("global")).toBool() && !s.name.isEmpty();
    return s;
}

bool Swatch::operator==(const Swatch &o) const
{
    return name == o.name && colour == o.colour && global == o.global;
}

// ----------------------------------------------------------------- palette

Palette::Palette(const QString &id, const QString &name, bool editable)
    : m_id(id)
    , m_name(name)
    , m_editable(editable)
{
}

int Palette::indexOf(const QString &name) const
{
    if (name.isEmpty())
        return -1;
    for (int i = 0; i < m_swatches.size(); ++i)
        if (m_swatches[i].name == name)
            return i;
    return -1;
}

int Palette::indexOf(const Colour &colour) const
{
    for (int i = 0; i < m_swatches.size(); ++i)
        if (m_swatches[i].colour == colour)
            return i;
    return -1;
}

const Swatch *Palette::swatch(const QString &name) const
{
    const int at = indexOf(name);
    return at < 0 ? nullptr : &m_swatches[at];
}

Colour Palette::colourOf(const QString &name) const
{
    const Swatch *s = swatch(name);
    return s ? s->colour : Colour::none();
}

int Palette::add(const Swatch &swatch)
{
    const int at = indexOf(swatch.name);
    if (at >= 0 && !swatch.name.isEmpty()) {
        m_swatches[at] = swatch;
        return at;
    }
    m_swatches.append(swatch);
    return m_swatches.size() - 1;
}

bool Palette::collect(const Colour &colour)
{
    // A named colour is already a reference to an entry in this palette or to
    // a scheme slot, so collecting it would make a second entry that meant the
    // same thing. `None` is not a colour to collect either.
    if (!colour.isSet() || colour.isNamed())
        return false;
    // The tint is part of the colour's identity for a swatch — a 20% tint of a
    // blue is a different swatch from the blue — so the comparison is the
    // whole value, which is what Colour::operator== already is.
    if (indexOf(colour) >= 0)
        return false;
    m_swatches.append(Swatch{QString(), colour, false});
    return true;
}

bool Palette::remove(const QString &name)
{
    const int at = indexOf(name);
    if (at < 0)
        return false;
    m_swatches.removeAt(at);
    return true;
}

void Palette::clear()
{
    m_swatches.clear();
    m_inks.clear();
}

int Palette::replace(const Colour &from, const Colour &to)
{
    int changed = 0;
    for (Swatch &s : m_swatches) {
        if (s.colour == from) {
            s.colour = to;
            ++changed;
        }
    }
    return changed;
}

const Spot *Palette::ink(const QString &name) const
{
    for (const Spot &s : m_inks)
        if (s.name == name)
            return &s;
    return nullptr;
}

bool Palette::defineInk(const Spot &ink)
{
    if (ink.name.isEmpty())
        return false;
    bool found = false;
    for (Spot &s : m_inks) {
        if (s.name == ink.name) {
            s = ink;
            found = true;
            break;
        }
    }
    if (!found)
        m_inks.append(ink);

    // Every ink is pickable, so it gets a swatch naming it. The swatch holds
    // the *spot* colour and not the fallback: picking it must apply the ink.
    Swatch s;
    s.name = ink.name;
    s.colour = Colour::spotInk(ink.name);
    s.global = true;
    add(s);
    return true;
}

bool Palette::removeInk(const QString &name)
{
    const int before = m_inks.size();
    for (int i = 0; i < m_inks.size(); ++i) {
        if (m_inks[i].name == name) {
            m_inks.removeAt(i);
            break;
        }
    }
    if (m_inks.size() == before)
        return false;
    // The swatch went with it only if it was the ink's own swatch.
    const int at = indexOf(name);
    if (at >= 0 && m_swatches[at].colour.space == Space::Spot
        && m_swatches[at].colour.spot == name)
        m_swatches.removeAt(at);
    return true;
}

bool Palette::makeSpot(const QString &name)
{
    const int at = indexOf(name);
    if (at < 0)
        return false;
    const Colour was = m_swatches[at].colour;
    if (was.space == Space::Spot)
        return false;

    Spot ink;
    ink.name = name;
    // The fallback is the colour the swatch already held, kept in whatever
    // space it was authored in. Converting it to CMYK here would be the first
    // lossy step in the pipeline and there is no reason for one.
    ink.alternate = was;
    return defineInk(ink);
}

QStringList Palette::inkNames() const
{
    QStringList out;
    out.reserve(m_inks.size());
    for (const Spot &s : m_inks)
        out.append(s.name);
    return out;
}

QJsonObject Palette::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")] = m_id;
    o[QStringLiteral("name")] = m_name;
    QJsonArray swatches;
    for (const Swatch &s : m_swatches)
        swatches.append(s.toJson());
    o[QStringLiteral("swatches")] = swatches;
    QJsonArray inks;
    for (const Spot &s : m_inks)
        inks.append(s.toJson());
    if (!inks.isEmpty())
        o[QStringLiteral("inks")] = inks;
    return o;
}

Palette Palette::fromJson(const QJsonObject &o)
{
    Palette p(o.value(QStringLiteral("id")).toString(QStringLiteral("publication")),
              o.value(QStringLiteral("name")).toString(QStringLiteral("Publication Palette")));
    const QJsonArray swatches = o.value(QStringLiteral("swatches")).toArray();
    for (const QJsonValue &v : swatches)
        p.m_swatches.append(Swatch::fromJson(v.toObject()));
    const QJsonArray inks = o.value(QStringLiteral("inks")).toArray();
    for (const QJsonValue &v : inks) {
        const Spot s = Spot::fromJson(v.toObject());
        if (!s.name.isEmpty())
            p.m_inks.append(s);
    }
    return p;
}

// --------------------------------------------- the palettes that are built

Palette Palette::publicationPalette()
{
    return Palette(QStringLiteral("publication"), QStringLiteral("Publication Palette"));
}

Palette Palette::standardRgb()
{
    Palette p(QStringLiteral("standard-rgb"), QStringLiteral("Standard RGB"), false);
    struct Entry
    {
        const char *name;
        int r;
        int g;
        int b;
    };
    static const Entry entries[] = {
        {"Black", 0, 0, 0},         {"White", 255, 255, 255},   {"Red", 255, 0, 0},
        {"Green", 0, 255, 0},       {"Blue", 0, 0, 255},        {"Cyan", 0, 255, 255},
        {"Magenta", 255, 0, 255},   {"Yellow", 255, 255, 0},    {"Maroon", 128, 0, 0},
        {"Olive", 128, 128, 0},     {"Dark Green", 0, 128, 0},  {"Teal", 0, 128, 128},
        {"Navy", 0, 0, 128},        {"Purple", 128, 0, 128},    {"Orange", 255, 128, 0},
        {"Rose", 255, 0, 128},
    };
    for (const Entry &e : entries)
        p.add(Swatch{QString::fromLatin1(e.name), Colour::rgb8(e.r, e.g, e.b), false});
    // A ten-step grey ramp, in RGB because that is this palette's space.
    for (int i = 1; i <= 9; ++i) {
        const int v = qRound(255.0 * (10 - i) / 10.0);
        p.add(Swatch{QStringLiteral("Grey %1%").arg(i * 10), Colour::rgb8(v, v, v), false});
    }
    return p;
}

Palette Palette::standardCmyk()
{
    Palette p(QStringLiteral("standard-cmyk"), QStringLiteral("Standard CMYK"), false);
    const auto add = [&p](const char *name, double c, double m, double y, double k) {
        p.add(Swatch{QString::fromLatin1(name), Colour::cmykPercent(c, m, y, k), false});
    };
    // The four inks, then what two of them make when they are printed over
    // each other. These are the colours a four-colour job is built out of, so
    // they are the ones worth having a name for.
    add("Paper", 0, 0, 0, 0);
    add("Cyan", 100, 0, 0, 0);
    add("Magenta", 0, 100, 0, 0);
    add("Yellow", 0, 0, 100, 0);
    add("Black", 0, 0, 0, 100);
    add("Blue", 100, 100, 0, 0);
    add("Red", 0, 100, 100, 0);
    add("Green", 100, 0, 100, 0);
    add("Rich Black", 60, 40, 40, 100);
    add("Registration", 100, 100, 100, 100);
    for (int i = 1; i <= 9; ++i)
        p.add(Swatch{QStringLiteral("Black %1%").arg(i * 10),
                     Colour::cmykPercent(0, 0, 0, i * 10), false});
    return p;
}

Palette Palette::tradeInks()
{
    Palette p(QStringLiteral("trade-inks"), QStringLiteral("Trade Inks"), false);
    const auto ink = [&p](const char *name, double c, double m, double y, double k,
                          bool overprint = false) {
        Spot s;
        s.name = QString::fromLatin1(name);
        s.alternate = Colour::cmykPercent(c, m, y, k);
        s.overprint = overprint;
        p.defineInk(s);
    };
    // Generic inks, described rather than matched: a printer asked for "gold"
    // supplies a gold, and the number on the tin is between the printer and
    // the press. The fallbacks are what each looks like in process colour.
    ink("Gold", 20, 30, 80, 10);
    ink("Silver", 10, 5, 5, 35);
    ink("Fluorescent Pink", 0, 85, 10, 0);
    ink("Fluorescent Orange", 0, 55, 90, 0);
    ink("Opaque White", 0, 0, 0, 0);
    // A varnish is an ink with no colour that goes over everything — which is
    // why it is the one entry here that overprints.
    ink("Gloss Varnish", 0, 0, 0, 0, true);
    ink("Spot Varnish", 0, 0, 0, 0, true);
    return p;
}

} // namespace Ink
