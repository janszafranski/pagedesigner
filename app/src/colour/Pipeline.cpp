#include "Pipeline.h"

#include <algorithm>
#include <cmath>

namespace Ink {
namespace {

bool same(double a, double b)
{
    return std::abs(a - b) < 5e-7;
}

/** The ink a spot colour puts on its own plate, and the black it may add.
 *
 *  A tint of a spot ink is not a lighter ink: it is *less* of the same ink, and
 *  the paper does the rest. That is why a spot's tint cannot be flattened in
 *  Colour::tinted() — there is no channel to scale, only a coverage that
 *  nothing but a separation knows about.
 *
 *  A negative tint — asking for a *darker* spot — cannot be done with one ink
 *  at all. The honest answer is the printer's own: keep the ink at full
 *  strength and add black over it, which is what @a addedBlack reports. */
void spotCoverage(double tint, double *coverage, double *addedBlack)
{
    const double t = std::clamp(tint, -100.0, 100.0) / 100.0;
    if (t >= 0) {
        *coverage = 1.0 - t;
        *addedBlack = 0.0;
    } else {
        *coverage = 1.0;
        *addedBlack = -t;
    }
}

/** @a context with the palette, the scheme and the colour management it has —
 *  and nothing else — with spot inks turned into process ink.
 *
 *  Deliberately *not* a copy of @a context. The fields it leaves out are the
 *  ones that would answer a different question: with `plate` set, `separate()`
 *  reports that one plate's coverage, and what the two callers want here is
 *  the fallback colour's own four numbers.
 *
 *  Written out field by field rather than as `Context{a, b, c, true}`, which
 *  is the same thing but leaves the rest of the struct to brace elision — so
 *  the compiler is right to warn about it (-Wmissing-field-initializers), and
 *  a field added to `Context` tomorrow would silently join this list. */
Context asProcess(const Context &context)
{
    Context out;
    out.palette = context.palette;
    out.scheme = context.scheme;
    out.cms = context.cms;
    out.spotsToProcess = true;
    return out;
}

} // namespace

// ------------------------------------------------------------- separation

double Separation::plate(const QString &name) const
{
    const QStringList process = processPlates();
    const int at = process.indexOf(name);
    if (at >= 0)
        return this->process[at];
    for (const auto &spot : spots)
        if (spot.first == name)
            return spot.second;
    return 0.0;
}

double Separation::totalCoverage() const
{
    double total = 0;
    for (double v : process)
        total += v;
    for (const auto &spot : spots)
        total += spot.second;
    return total;
}

bool Separation::isBlank() const
{
    return totalCoverage() < 5e-7 || alpha < 5e-7;
}

bool Separation::operator==(const Separation &o) const
{
    for (int i = 0; i < 4; ++i)
        if (!same(process[i], o.process[i]))
            return false;
    if (spots.size() != o.spots.size())
        return false;
    for (int i = 0; i < spots.size(); ++i)
        if (spots[i].first != o.spots[i].first || !same(spots[i].second, o.spots[i].second))
            return false;
    return same(alpha, o.alpha);
}

QStringList processPlates()
{
    return {QStringLiteral("Cyan"), QStringLiteral("Magenta"), QStringLiteral("Yellow"),
            QStringLiteral("Black")};
}

QString processPlateName(int index)
{
    const QStringList plates = processPlates();
    return index >= 0 && index < plates.size() ? plates.at(index) : QString();
}

// --------------------------------------------------------- spot registry

QColor SpotRegistry::note(const QColor &shown, const QString &ink, double coverage)
{
    if (!shown.isValid() || ink.isEmpty())
        return shown;
    QColor value = shown;
    for (int attempt = 0; attempt < 16; ++attempt) {
        const QRgb key = value.rgba();
        auto it = m_byPixel.constFind(key);
        if (it == m_byPixel.constEnd()) {
            m_byPixel.insert(key, Use{ink, coverage});
            if (!m_order.contains(ink))
                m_order.append(ink);
            return value;
        }
        if (it->ink == ink && std::abs(it->coverage - coverage) < 5e-4)
            return value;
        // Taken by something else. Nudge the blue channel and try again; the
        // direction alternates so a colour at either end of the range still
        // has somewhere to go.
        const int blue = value.blue();
        value.setBlue(blue >= 255 ? blue - attempt - 1
                                  : qMin(255, blue + attempt + 1));
    }
    return value;
}

const SpotRegistry::Use *SpotRegistry::lookup(const QColor &shown) const
{
    if (!shown.isValid())
        return nullptr;
    auto it = m_byPixel.constFind(shown.rgba());
    return it == m_byPixel.constEnd() ? nullptr : &it.value();
}

QStringList SpotRegistry::inks() const
{
    return m_order;
}

void SpotRegistry::clear()
{
    m_byPixel.clear();
    m_order.clear();
}

// ---------------------------------------------------------------- resolve

Colour resolve(const Colour &colour, const Context &context)
{
    if (colour.space != Space::Scheme)
        return colour;
    if (!context.scheme)
        return Colour::none();

    Colour slot = context.scheme->colourFor(colour.slot);
    if (!slot.isSet())
        return Colour::none();
    // The slot's own tint and the reference's tint are both real: a scheme
    // colour defined as a 20% tint, used at a further 50%, is both. They
    // compose rather than one winning, which is what the two sliders in front
    // of the user imply.
    if (!qFuzzyIsNull(colour.tint)) {
        if (slot.space == Space::Spot || slot.space == Space::Scheme) {
            // A named colour in a slot keeps its name; the tints add, clamped.
            slot.tint = std::clamp(slot.tint + colour.tint, -100.0, 100.0);
        } else {
            slot = slot.tinted().withTint(colour.tint);
        }
    }
    if (!qFuzzyCompare(colour.alpha, 1.0))
        slot = slot.withAlpha(slot.alpha * colour.alpha);
    // A slot holding another slot is a file that has been hand-edited into a
    // cycle. One level is resolved and that is the end of it.
    if (slot.space == Space::Scheme)
        return Colour::none();
    return slot;
}

// ---------------------------------------------------------------- display

QColor display(const Colour &colour, const Context &context)
{
    Colour c = resolve(colour, context);
    if (!c.isSet())
        return QColor();

    if (!context.plate.isEmpty())
        return plateColour(colour, context);

    if (context.preserveCmyk) {
        // The four numbers that were typed, as a QColor that is still four
        // numbers. A spot ink goes round by its own route: the separation
        // keeps its name, so its fallback is what is shown and the registry
        // is what carries the name.
        const Separation separation = separate(colour, context);
        const double alpha = std::clamp(separation.alpha, 0.0, 1.0);
        if (c.space == Space::Spot) {
            const Spot *ink = context.palette ? context.palette->ink(c.spot) : nullptr;
            double coverage = 1.0;
            double addedBlack = 0.0;
            spotCoverage(c.tint, &coverage, &addedBlack);
            Colour fallback = ink ? ink->alternate : Colour::grey(0.5);
            if (!qFuzzyCompare(coverage, 1.0))
                fallback = fallback.withTint((1.0 - coverage) * 100.0);
            Separation flat = separate(fallback, asProcess(context));
            if (addedBlack > 0)
                flat.process[3] = std::min(1.0, flat.process[3] + addedBlack);
            QColor q = QColor::fromCmykF(float(flat.process[0]), float(flat.process[1]),
                                         float(flat.process[2]), float(flat.process[3]),
                                         float(alpha));
            return context.spots ? context.spots->note(q, c.spot, coverage) : q;
        }
        return QColor::fromCmykF(float(separation.process[0]), float(separation.process[1]),
                                 float(separation.process[2]), float(separation.process[3]),
                                 float(alpha));
    }

    if (c.space == Space::Spot) {
        // The ink's fallback, at the coverage the tint asks for. A spot ink on
        // screen is always a fallback: a monitor has no pot of gold ink.
        const Spot *ink = context.palette ? context.palette->ink(c.spot) : nullptr;
        if (!ink) {
            // An ink the palette has never heard of — a file whose palette was
            // edited away, or a publication opened beside a template that
            // defined it. It is drawn in a mid grey that is obviously not a
            // colour anyone chose, and it still separates onto its own plate:
            // losing the swatch must not lose the plate.
            QColor q(128, 128, 128);
            q.setAlphaF(float(std::clamp(c.alpha, 0.0, 1.0)));
            double unknownCoverage = 1.0;
            double unknownBlack = 0.0;
            spotCoverage(c.tint, &unknownCoverage, &unknownBlack);
            return context.spots ? context.spots->note(q, c.spot, unknownCoverage) : q;
        }
        double coverage = 1.0;
        double addedBlack = 0.0;
        spotCoverage(c.tint, &coverage, &addedBlack);

        Colour shown = ink->alternate;
        // Less ink on paper is the fallback scaled towards the paper, which is
        // what a positive tint on the fallback's own space already means.
        if (!qFuzzyCompare(coverage, 1.0))
            shown = shown.withTint((1.0 - coverage) * 100.0).tinted();
        if (addedBlack > 0)
            shown = shown.withTint(-addedBlack * 100.0).tinted();
        shown = shown.withAlpha(shown.alpha * c.alpha);
        const QColor q = context.cms ? context.cms->displayColour(shown)
                                     : shown.rgbApproximation();
        // The one place an ink's name can be kept: see SpotRegistry. The
        // fallback is still what comes back, so nothing that draws to a
        // screen is affected by whether a registry is attached.
        return context.spots ? context.spots->note(q, c.spot, coverage) : q;
    }

    return context.cms ? context.cms->displayColour(c) : c.rgbApproximation();
}

// ----------------------------------------------------------------- plate

QColor plateColour(const Colour &colour, const Context &context)
{
    if (context.plate.isEmpty())
        return display(colour, context);

    // The separation is taken with the context's own spot handling, so a plate
    // run with spotsToProcess on asks for a process plate and gets one.
    const Separation separation = separate(colour, context);
    const double coverage = std::clamp(separation.plate(context.plate), 0.0, 1.0);
    const double alpha = std::clamp(separation.alpha, 0.0, 1.0);

    if (!colour.isSet() || alpha < 5e-7)
        return QColor();

    if (coverage < 5e-7) {
        // Nothing on this plate. Black that overprints leaves what is under it
        // alone; everything else knocks out, which is a solid paper-coloured
        // mark and not nothing at all.
        if (context.overprintBlack && context.plate != processPlateName(3)
            && separation.process[3] > 0.5 && separation.process[0] < 0.05
            && separation.process[1] < 0.05 && separation.process[2] < 0.05
            && separation.spots.isEmpty())
            return QColor();
    }

    if (context.plateInInk) {
        // The plate in the ink it will be printed in: the process colour for
        // one of the four, the ink's own fallback for a spot. The coverage is
        // the alpha, so overlapping plates build up the way ink does.
        Colour ink;
        const int process = processPlates().indexOf(context.plate);
        if (process >= 0) {
            double channels[4] = {0, 0, 0, 0};
            channels[process] = 1.0;
            ink = Colour::cmyk(channels[0], channels[1], channels[2], channels[3]);
        } else if (const Spot *spot = context.palette ? context.palette->ink(context.plate)
                                                      : nullptr) {
            ink = spot->alternate;
        } else {
            ink = Colour::grey(1.0);
        }
        QColor q = context.cms ? context.cms->displayColour(ink) : ink.rgbApproximation();
        q.setAlphaF(float(coverage * alpha));
        return q;
    }

    // A plate as the press sees it: ink coverage as density, paper white at
    // zero. Drawn opaque, because a plate is not a transparency — a 40% tint
    // over a 40% tint on the same plate is 40%, not 64%.
    const int grey = qRound((1.0 - coverage) * 255.0);
    QColor q(grey, grey, grey);
    q.setAlphaF(float(alpha));
    return q;
}

// -------------------------------------------------------------- separate

Separation separate(const Colour &colour, const Context &context)
{
    Separation out;
    const Colour c = resolve(colour, context);
    if (!c.isSet()) {
        out.alpha = 0.0;
        return out;
    }
    out.alpha = std::clamp(c.alpha, 0.0, 1.0);

    if (c.space == Space::Spot) {
        double coverage = 1.0;
        double addedBlack = 0.0;
        spotCoverage(c.tint, &coverage, &addedBlack);

        if (!context.spotsToProcess) {
            out.spots.append({c.spot, coverage});
            if (addedBlack > 0)
                out.process[3] = addedBlack;
            return out;
        }
        // Converted on purpose: the ink's fallback, at that coverage, as
        // process ink. The spot's identity is lost here *because the caller
        // asked for it*, which is the only circumstance in which it is lost.
        const Spot *ink = context.palette ? context.palette->ink(c.spot) : nullptr;
        Colour flattened = ink ? ink->alternate : Colour::grey(0.5);
        if (!qFuzzyCompare(coverage, 1.0))
            flattened = flattened.withTint((1.0 - coverage) * 100.0);
        Separation process = separate(flattened, asProcess(context));
        process.alpha = out.alpha;
        if (addedBlack > 0)
            process.process[3] = std::min(1.0, process.process[3] + addedBlack);
        return process;
    }

    if (context.cms) {
        context.cms->toOutput(c, out.process);
    } else {
        // No management: Cms's own unmanaged path, without needing one built.
        const Cms plain;
        plain.toOutput(c, out.process);
    }
    return out;
}

QStringList platesFor(const QVector<Colour> &colours, const Context &context)
{
    bool used[4] = {false, false, false, false};
    QStringList spots;
    for (const Colour &colour : colours) {
        const Separation s = separate(colour, context);
        for (int i = 0; i < 4; ++i)
            if (s.process[i] > 5e-7)
                used[i] = true;
        for (const auto &spot : s.spots)
            if (spot.second > 5e-7 && !spots.contains(spot.first))
                spots.append(spot.first);
    }

    QStringList out;
    for (int i = 0; i < 4; ++i)
        if (used[i])
            out.append(processPlateName(i));

    // Spot plates in the order the palette defines the inks, which is the
    // order the printer was told about them in. An ink that is not in the
    // palette still gets a plate, after the ones that are.
    QStringList ordered;
    if (context.palette) {
        for (const QString &name : context.palette->inkNames())
            if (spots.contains(name))
                ordered.append(name);
    }
    QStringList unknown;
    for (const QString &name : spots)
        if (!ordered.contains(name))
            unknown.append(name);
    unknown.sort();
    return out + ordered + unknown;
}

} // namespace Ink
