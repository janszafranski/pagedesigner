#pragma once

#include "Colour.h"

#include <QJsonObject>
#include <QString>
#include <QVector>

// Colour schemes — `X9` pp. 97-100.
//
// A scheme is paint-by-numbers. An object's fill is not "this blue", it is
// "scheme colour 2"; the scheme says what number 2 is; swapping the scheme
// repaints every object that used a number. That indirection is the whole
// feature, and it is why Ink::Colour has a `Scheme` space rather than a
// resolved colour with a note attached: a resolved colour would be repainted
// once, at the moment of applying the scheme, and would then be ordinary paint
// that the next scheme could not touch.
namespace Ink {

/** One scheme: five numbered colours.
 *
 *  The guide describes a cluster of eleven of which five are mainly used; the
 *  five are the ones a publication assigns to objects and the ones the Schemes
 *  panel shows, so five is what the model carries. The other six are
 *  PagePlus's own hyperlink and visited-link colours, which belong to its web
 *  output and not to a page. */
struct Scheme
{
    static constexpr int Slots = 5;

    QString id;
    QString name;
    /** Slots 1…5, held at index 0…4. */
    Colour slot[Slots];

    /** The colour in slot @a number (1-based), or `None` for a number that is
     *  not one of the five. */
    Colour colourFor(int number) const;
    void setColourFor(int number, const Colour &colour);
    bool isEmpty() const;

    QJsonObject toJson() const;
    static Scheme fromJson(const QJsonObject &o);
    bool operator==(const Scheme &o) const;
    bool operator!=(const Scheme &o) const { return !(*this == o); }
};

/** The schemes the application ships.
 *
 *  Generated from a recipe rather than listed: each scheme takes a base hue
 *  and builds five colours from it by a fixed rule — a dark neutral, the base,
 *  a light wash of the base, a complement and a muted accent. That keeps the
 *  set consistent, makes adding one a one-line change, and means no other
 *  product's palette had to be looked at to produce it (docs/CLEAN-ROOM.md).
 *
 *  The colours are CMYK because the application is a print application and a
 *  scheme applied to a job for the press should not quietly introduce RGB. */
QVector<Scheme> presetSchemes();

/** The preset with this id, or an empty scheme. */
Scheme presetScheme(const QString &id);

/** Five colours built from @a hue by the preset recipe — exposed because the
 *  Schemes panel's New Scheme does exactly this with a hue the user picks
 *  ("create your own scheme from a colour spread", `X9` p. 100). */
Scheme schemeFromHue(const QString &id, const QString &name, double hue);

} // namespace Ink
