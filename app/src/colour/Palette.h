#pragma once

#include "Colour.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

// The palette: named colours, and the spot inks a publication prints with.
//
// Two things live here that look alike and are not. A **swatch** is a colour
// with a name, so a person can pick it again. A **spot ink** is a physical
// pot of ink the job is printed with, and it has a plate of its own on the
// press. Every spot ink has a swatch so it can be picked; not every swatch is
// an ink.
namespace Ink {

/** A spot ink: one named colour, printed from its own plate (`X9` p. 96).
 *
 *  The definition lives here once and objects refer to it by name, which is
 *  what makes "make this ink a little warmer" one edit rather than a search
 *  through the publication — and what makes a spot colour recoverable at
 *  separation time however many times the file has been saved. */
struct Spot
{
    QString name;
    /** What the ink falls back to where it cannot have a plate of its own: on
     *  screen, in an RGB export, and in a four-colour job that the printer has
     *  asked to have the spots converted into. CMYK by convention, because
     *  that is the space the fallback is actually printed in. */
    Colour alternate = Colour::cmyk(0, 0, 0, 1);
    /** Print this ink over what is beneath rather than knocking it out. A
     *  property of the ink and not of the object, because it is a property of
     *  the ink: a varnish overprints and an opaque metallic does not.
     *  `P8`'s preflight reads it. */
    bool overprint = false;

    QJsonObject toJson() const;
    static Spot fromJson(const QJsonObject &o);
    bool operator==(const Spot &o) const;
};

/** A named colour in a palette. */
struct Swatch
{
    /** May be empty: a colour collected from use has no name until someone
     *  gives it one (`X9` p. 95's automatic Publication Palette). */
    QString name;
    Colour colour;
    /** A global colour: objects refer to it by name and editing the swatch
     *  repaints them. Marked in the Swatches panel, as X9 marks them.
     *
     *  Unnamed swatches cannot be global, because the reference is the name. */
    bool global = false;

    QJsonObject toJson() const;
    static Swatch fromJson(const QJsonObject &o);
    bool operator==(const Swatch &o) const;
};

/** A palette: the publication's own, or one of the standard ones.
 *
 *  The Publication Palette is the only editable one (`X9` p. 96: "Colours can
 *  be added, edited, or deleted from the Publication Palette but not from
 *  other palettes"), and it is the one that is saved with the file. The
 *  standard palettes are built, not stored.
 */
class Palette
{
public:
    Palette() = default;
    explicit Palette(const QString &id, const QString &name, bool editable = true);

    QString id() const { return m_id; }
    QString name() const { return m_name; }
    bool isEditable() const { return m_editable; }

    const QVector<Swatch> &swatches() const { return m_swatches; }
    int indexOf(const QString &name) const;
    /** The index of the first swatch holding exactly @a colour, or -1. */
    int indexOf(const Colour &colour) const;
    const Swatch *swatch(const QString &name) const;
    /** The colour a global swatch called @a name holds, or `None`. */
    Colour colourOf(const QString &name) const;

    /** Add @a swatch, or update the one with its name. Returns its index. */
    int add(const Swatch &swatch);
    /** Collect @a colour if nothing in the palette equals it — X9's automatic
     *  Publication Palette. Returns true when it was new. Named colours (spot
     *  and scheme) are not collected: they are references to entries that are
     *  already here. */
    bool collect(const Colour &colour);
    bool remove(const QString &name);
    void clear();

    /** Swap every use of @a from for @a to inside the palette itself — the
     *  palette's half of Replace Colour (`X9` p. 96). The publication's half
     *  is Publication::replaceColour(), which walks the objects. Returns how
     *  many swatches changed. */
    int replace(const Colour &from, const Colour &to);

    // --- the spot inks -----------------------------------------------------
    const QVector<Spot> &inks() const { return m_inks; }
    const Spot *ink(const QString &name) const;
    /** Define or redefine an ink, and give it a swatch if it has none.
     *  Returns false for an ink with no name. */
    bool defineInk(const Spot &ink);
    /** Take the ink away, and with it the swatch that named it. Objects still
     *  referring to it keep their reference: a missing ink separates onto its
     *  own plate regardless, which is the safe failure (see Pipeline.h). */
    bool removeInk(const QString &name);
    /** Turn the swatch called @a name into a spot ink, the colour it already
     *  holds becoming the ink's fallback — the Swatches panel's Spot Colour
     *  box (`X9` p. 96). */
    bool makeSpot(const QString &name);
    QStringList inkNames() const;

    QJsonObject toJson() const;
    static Palette fromJson(const QJsonObject &o);

    // --- the palettes that are built rather than stored --------------------
    /** An empty, editable Publication Palette. */
    static Palette publicationPalette();
    /** The standard RGB palette: the sixteen web-safe primaries plus a
     *  ten-step grey ramp. Ours, by construction rather than by copying any
     *  product's list. */
    static Palette standardRgb();
    /** The standard CMYK palette: the process primaries, their two-ink
     *  overprints, and a ten-step black ramp — the colours a four-colour job
     *  is actually built from. */
    static Palette standardCmyk();
    /** The spot inks we ship: generic trade inks, named by what they are.
     *
     *  No third-party ink book is included. A commercial matching system's
     *  names and values are that company's data, and shipping them would be
     *  exactly the kind of copying docs/CLEAN-ROOM.md forbids — so the user
     *  defines their own inks, or imports them, and these few are the ones
     *  that have no owner. */
    static Palette tradeInks();

private:
    QString m_id;
    QString m_name;
    bool m_editable = true;
    QVector<Swatch> m_swatches;
    QVector<Spot> m_inks;
};

} // namespace Ink
