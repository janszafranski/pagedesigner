#pragma once

#include "Cms.h"
#include "Colour.h"
#include "Palette.h"
#include "Scheme.h"

#include <QColor>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

// Entry to separation, in one direction.
//
// A colour is authored (Colour.h), it may name an ink or a scheme slot
// (Palette.h, Scheme.h), and it ends up either on a screen or on a plate. This
// header is the two ends of that journey:
//
//   display()  — the projection to RGB, taken as late as possible, never
//                stored, and the only place in the application that turns a
//                publication's colour into a QColor.
//   separate() — the ink each plate receives. An authored CMYK value arrives
//                here as the four numbers that were typed; a spot ink arrives
//                as its own named plate. Nothing is round-tripped through RGB
//                on the way, which is the requirement this phase was set.
namespace Ink {

/** What a colour needs in order to be understood: the palette its spot inks
 *  are defined in, the scheme its slot numbers refer to, and the colour
 *  management in force. All three may be null, and a null one means the
 *  obvious thing — no inks defined, no scheme applied, no management — so a
 *  swatch in a dialog with no document behind it can still be drawn. */
struct Context
{
    const Palette *palette = nullptr;
    const Scheme *scheme = nullptr;
    const Cms *cms = nullptr;
    /** Turn spot inks into process ink rather than giving them a plate — what
     *  an RGB export, a composite proof and a four-colour job that the printer
     *  asked to have the spots converted into all want. Off for a real
     *  separation. */
    bool spotsToProcess = false;

    // --- printing one plate (`P8`, parity J's separations) -----------------
    /** When set, `display()` answers with this plate's coverage rather than
     *  with the colour: paper for none, solid for full.
     *
     *  This is how the application gets a separation renderer without having a
     *  second renderer. `Render::paintPage()` already takes an `Ink::Context`
     *  and asks it what every colour looks like, so setting one field turns
     *  the page the canvas draws into the plate the press images — and a
     *  separation can never drift from the composite, because they are the
     *  same drawing code reading the same objects. */
    QString plate;
    /** Draw the plate in its own ink rather than as grey. What the preview's
     *  coloured separations mode shows; a real plate is grey. */
    bool plateInInk = false;
    /** Black that overprints rather than knocking out (parity J's "overprint").
     *
     *  On a plate other than Black, an object whose ink is essentially black
     *  alone is not drawn at all rather than drawn as paper — which is exactly
     *  the difference between black type overprinting a tint and black type
     *  punching a white hole in it. Only meaningful with `plate` set: a
     *  composite proof has nothing to knock out of. */
    bool overprintBlack = false;
};

/** The ink one colour puts down, per plate.
 *
 *  Coverage is 0…1, as the rest of the model holds ink. A separation is the
 *  end of the pipeline: there is nothing to convert it to and nothing it can
 *  be converted from. */
struct Separation
{
    /** Cyan, magenta, yellow, black. */
    double process[4] = {0, 0, 0, 0};
    /** The named inks this colour uses, by name, sorted — so two separations
     *  of the same colour compare equal whatever order the palette is in. */
    QVector<QPair<QString, double>> spots;
    /** The colour's own opacity, carried through: a separation of a 50% red is
     *  red ink at half opacity, not pink ink. */
    double alpha = 1.0;

    /** The coverage on the plate called @a name — "Cyan", "Magenta",
     *  "Yellow", "Black", or a spot ink's name. Zero for a plate this colour
     *  does not touch. */
    double plate(const QString &name) const;
    /** Every plate's coverage added up, as a press measures it: a total of
     *  more than about 3.0 is more ink than paper can take, which is what
     *  `P8`'s preflight will warn about. */
    double totalCoverage() const;
    /** True when this colour marks the page at all. */
    bool isBlank() const;

    bool operator==(const Separation &o) const;
    bool operator!=(const Separation &o) const { return !(*this == o); }
};

/** The four process plates, in printing order. */
QStringList processPlates();
/** One of them, 0…3. */
QString processPlateName(int index);

/** @a colour with its scheme slot looked up, so what comes back has channels
 *  or is a spot ink. A spot stays a spot: resolving it would be exactly the
 *  loss this pipeline exists to prevent. The tint is left on the colour for
 *  the same reason — separate() and display() each apply it in the right
 *  space. */
Colour resolve(const Colour &colour, const Context &context);

/** @a colour as RGB for a screen: the scheme slot looked up, the spot ink
 *  replaced by its fallback, the tint worked in, and the whole thing put
 *  through the display profile. */
QColor display(const Colour &colour, const Context &context);

/** @a colour as ink. */
Separation separate(const Colour &colour, const Context &context);

/** @a colour as it appears on `context.plate`: a grey whose darkness is the
 *  coverage, or the ink itself when `plateInInk` is set. An invalid QColor
 *  means "put nothing down here", which is what an overprinting black does on
 *  a plate it has no ink on. `display()` calls this whenever a plate is set,
 *  so a caller only needs it to ask the question directly. */
QColor plateColour(const Colour &colour, const Context &context);

/** The plates @a colours need: the process plates that are actually used,
 *  then one per spot ink, in the order the palette defines the inks (and
 *  alphabetically for an ink the palette has never heard of). This is what a
 *  separated print run and the separations preview are built from. */
QStringList platesFor(const QVector<Colour> &colours, const Context &context);

} // namespace Ink
