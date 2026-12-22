#pragma once

#include <QColor>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

// The colour model — a print colour, not a screen colour.
//
// This is the design problem `P6` exists to solve. Qt's QColor is three 8-bit
// channels and a name for them; it cannot hold "60% cyan, 0% magenta, 30%
// yellow, 10% black", it cannot hold "PANTONE 2726 C at 40%", and it cannot be
// asked which plate it prints on. A publication that stores its colours as
// QColor and converts them when it exports has already thrown away the two
// things a printer needs: the author's own ink values, and the identity of
// every spot ink.
//
// So the pipeline runs the other way round. A colour is stored in the space it
// was **authored** in, with the channel values the author typed, and it stays
// that way from entry to separation. RGB is a projection taken at the moment of
// painting to a screen, and nothing upstream of a QPainter ever sees one.
//
// The namespace is `Ink` rather than `Colour` because that is what these values
// are: amounts of ink. It also leaves `Ink::Colour` readable, which
// `Colour::Colour` would not be.
namespace Ink {

/** What a colour *is*. Not how it is shown — see Pipeline.h for that. */
enum class Space {
    /** No colour at all: an object with no fill, a line with no colour. Not
     *  "white", and not "transparent": nothing is put down here. */
    None,
    Rgb,
    Cmyk,
    /** Hue, saturation, lightness. Its own space and not a view of RGB,
     *  because a colour authored by dragging a hue slider should still read as
     *  that hue after a save and an open. */
    Hsl,
    /** One channel, ink coverage: 0 is paper, 1 is solid black. Greyscale is
     *  not "RGB with three equal channels" — it separates onto the black plate
     *  alone, which is the whole reason a job is set in it. */
    Grey,
    /** A named ink, with `tint` as its strength. The ink's own definition —
     *  what it looks like and what it falls back to in process colour — lives
     *  once in the palette, so editing the ink changes every use of it. */
    Spot,
    /** Every plate at 100%: the colour crop marks and registration targets are
     *  printed in. It is never a colour you would choose for artwork, and it
     *  is dangerous as one, so it is its own space rather than "CMYK at
     *  100,100,100,100" that something might helpfully convert. */
    Registration,
    /** One of the publication's five scheme slots (`X9` p. 97's
     *  paint-by-numbers). What it resolves to is the publication's current
     *  scheme, which is why an object cannot hold the resolved colour: the
     *  point of a scheme is that changing it repaints the publication. */
    Scheme,
};

QString spaceToken(Space space);
Space spaceFromToken(const QString &token, bool *ok = nullptr);
/** The name the Colour panel's Model drop-down calls this space. */
QString spaceName(Space space);
/** How many channels the space uses — 3, 4, 1 or 0. */
int channelCount(Space space);

/** A colour, in the space it was authored in.
 *
 *  Copyable, comparable and small: it goes in every object, every text run and
 *  every gradient stop, so it holds no pointers and no allocation beyond the
 *  spot name.
 */
struct Colour
{
    Space space = Space::None;

    /** The channels, in the space's own order and its own units:
     *
     *  | Space | `ch[0]` | `ch[1]` | `ch[2]` | `ch[3]` |
     *  | --- | --- | --- | --- | --- |
     *  | `Rgb`  | red 0…1 | green 0…1 | blue 0…1 | — |
     *  | `Cmyk` | cyan 0…1 | magenta 0…1 | yellow 0…1 | black 0…1 |
     *  | `Hsl`  | hue 0…360 | saturation 0…1 | lightness 0…1 | — |
     *  | `Grey` | black 0…1 | — | — | — |
     *
     *  A CMYK reading of "60%" is 0.6 here. Percentages are a presentation of
     *  these numbers and not a second storage unit, so no part of the model
     *  has to know which of the two it is holding.
     *
     *  `Spot`, `Scheme`, `Registration` and `None` use none of them. */
    double ch[4] = {0, 0, 0, 0};

    /** The named ink, for `Space::Spot`. */
    QString spot;
    /** The scheme slot, 1…5, for `Space::Scheme`. */
    int slot = 0;

    /** Shade and tint, −100…100 per cent (`X9` p. 95). Positive lightens
     *  towards the paper, negative darkens; 0 is the colour as authored. It is
     *  a property of the colour rather than a separate colour because that is
     *  what makes "this is the same blue, at 20%" survive a save — and for a
     *  spot ink it is not a lightening at all but the ink's coverage, which
     *  only the separation can honour. */
    double tint = 0;

    /** Opacity, 0…1. A colour's own alpha, which is not the object's
     *  transparency: a 50% red line on a 50% transparent object is 25% red. */
    double alpha = 1.0;

    // --- the named readings, so no caller indexes ch[] ---------------------
    double red() const { return ch[0]; }
    double green() const { return ch[1]; }
    double blue() const { return ch[2]; }
    double cyan() const { return ch[0]; }
    double magenta() const { return ch[1]; }
    double yellow() const { return ch[2]; }
    double black() const { return space == Space::Grey ? ch[0] : ch[3]; }
    double hue() const { return ch[0]; }
    double saturation() const { return ch[1]; }
    double lightness() const { return ch[2]; }

    bool isNone() const { return space == Space::None; }
    /** True when this colour puts ink down — anything but `None`. Named for
     *  what it means rather than `isValid()`, because `None` is a perfectly
     *  valid answer to "what is this object's fill". */
    bool isSet() const { return space != Space::None; }
    /** True when the colour's identity cannot be reduced to channel values:
     *  a spot ink or a scheme slot. These are the two cases a QColor-based
     *  pipeline loses, and the reason this one exists. */
    bool isNamed() const { return space == Space::Spot || space == Space::Scheme; }
    /** True when the colour is process ink in a form a press can take
     *  directly. */
    bool isProcess() const { return space == Space::Cmyk || space == Space::Grey; }

    // --- construction ------------------------------------------------------
    static Colour none() { return {}; }
    static Colour rgb(double r, double g, double b, double alpha = 1.0);
    /** From 0…255 readings, which is what a hex field and a picker give. */
    static Colour rgb8(int r, int g, int b, int alpha = 255);
    static Colour cmyk(double c, double m, double y, double k, double alpha = 1.0);
    /** From 0…100 readings, which is what the Colour panel's CMYK fields
     *  show. */
    static Colour cmykPercent(double c, double m, double y, double k);
    static Colour hsl(double hue, double saturation, double lightness, double alpha = 1.0);
    static Colour grey(double black, double alpha = 1.0);
    static Colour spotInk(const QString &name, double tint = 0, double alpha = 1.0);
    static Colour schemeSlot(int slot, double tint = 0);
    static Colour registration();
    /** The application's own near-black: what text, a table rule and a
     *  connector are drawn in before anybody chooses a colour.
     *
     *  It is **greyscale and not RGB**, and that is the whole point of
     *  naming it. A near-black authored in RGB is a colour the preflight
     *  check correctly reports as foreign in a CMYK job — every publication
     *  would open with a warning per text frame — and converting it would
     *  make a rich black that no small type should be set in. Grey separates
     *  onto the black plate alone and is right in either kind of job.
     *
     *  Found by `P8`'s preflight panel on a publication that had nothing
     *  wrong with it. */
    static Colour defaultInk();
    /** A QColor taken in. The only way one gets into the model, and it is
     *  marked `Space::Rgb` because that is what it is: a screen colour from a
     *  colour dialog or an old file. Used by the version 1 and version 2 file
     *  readers and by the system colour picker, and nowhere else. */
    static Colour fromQColor(const QColor &c);

    /** The same colour with a different shade/tint. */
    Colour withTint(double tint) const;
    Colour withAlpha(double alpha) const;

    /** This colour's channels with `tint` worked into them, in its own space —
     *  so a tinted CMYK colour is still CMYK and a tinted spot is still that
     *  spot at a coverage. A spot or a scheme slot comes back unchanged
     *  because neither can be flattened without the palette; see
     *  Pipeline.h. */
    Colour tinted() const;

    /** An RGB projection with no colour management and no palette: the naive
     *  conversion, for a swatch in a dialog that has no document behind it and
     *  for the spot fallback of last resort. Everything that draws a
     *  publication goes through Ink::display() instead, which honours the
     *  palette, the scheme and the ICC profiles. */
    QColor rgbApproximation() const;

    /** Lossless, and short: only the space's own channels are written, under
     *  their own names, so a CMYK colour in a saved file reads as CMYK to a
     *  person as well as to the reader. */
    QJsonValue toJson() const;
    static Colour fromJson(const QJsonValue &v);

    bool operator==(const Colour &o) const;
    bool operator!=(const Colour &o) const { return !(*this == o); }
};

/** A hash, so colours can key a QHash — which the publication palette's
 *  "collect every colour used" needs. */
size_t qHash(const Colour &c, size_t seed = 0);

// --- the naive conversions -------------------------------------------------
// Used when no ICC profile is in play. They are deliberately the textbook
// formulae rather than anything clever: a reader comparing our output with a
// profile-managed one must be able to see exactly which it is looking at.

/** CMYK to RGB, all 0…1. */
void cmykToRgb(const double cmyk[4], double rgb[3]);
/** RGB to CMYK with maximum black generation — the conversion that keeps the
 *  most ink off the page for the same colour. */
void rgbToCmyk(const double rgb[3], double cmyk[4]);

/** @a rgb expressed in @a space, keeping @a tint.
 *
 *  Every Model drop-down needs exactly this: changing the model **converts**
 *  the colour rather than reinterpreting its numbers, so the colour on screen
 *  stays the colour on screen. Reinterpreting is the trap — picking RGB on 60%
 *  cyan would read the 60 as a red channel and hand back a colour nobody
 *  chose. An eyedropper needs it too: a colour sampled off the screen arrives
 *  as sRGB and has to land in whichever model is current.
 *
 *  Takes a QColor rather than a Colour because both callers already have the
 *  screen projection in hand — a spot or a scheme slot cannot be converted
 *  without the palette, so the caller resolves through Ink::display() first. */
Colour inSpace(const QColor &rgb, Space space, double tint);

} // namespace Ink
