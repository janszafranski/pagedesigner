#pragma once

#include "Effects.h"
#include "../colour/Fill.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

// Object styles — UI spec §11.3's Styles panel, and `X5` pp. 214-216.
//
// "Once you've come up with a set of attributes that you like — properties
// like line colour, fill, border, and so on — you can save this cluster of
// attributes as a named style." The two properties that make it worth having
// are both in the guide:
//
//   - a style may **include or exclude** each attribute, so a style that is
//     only a shadow leaves an object's own fill alone;
//   - changing the style's definition **repaints every object using it**,
//     which is why an object stores the style's name rather than a copy of
//     its attributes.
namespace Doc {

struct PageObject;

/** One named style. */
struct ObjectStyle
{
    QString name;
    /** The gallery it appears in — "Blurs", "Shadows", "Materials", "My
     *  Styles" (`X5` p. 215). */
    QString category;

    // --- which attributes the style carries -------------------------------
    bool hasFill = false;
    bool hasLine = false;
    bool hasTransparency = false;
    bool hasEffects = false;
    bool hasBorder = false;

    Ink::Fill fill;
    Ink::Stroke line;
    Ink::Transparency transparency;
    Effects effects;
    Ink::Border border;

    bool isEmpty() const
    {
        return !hasFill && !hasLine && !hasTransparency && !hasEffects && !hasBorder;
    }
    /** Put the style's attributes onto @a object, leaving the ones it does not
     *  carry alone. Returns true when anything changed. */
    bool applyTo(PageObject &object) const;
    /** Take the attributes off @a object — the Styles panel's Save Current as
     *  Style, and Update Style. Every attribute the object has is included;
     *  the caller narrows it if it wants a style of only a shadow. */
    static ObjectStyle fromObject(const QString &name, const PageObject &object,
                                  const QString &category = {});

    QJsonObject toJson() const;
    static ObjectStyle fromJson(const QJsonObject &o);
    bool operator==(const ObjectStyle &o) const;
    bool operator!=(const ObjectStyle &o) const { return !(*this == o); }
};

/** The styles the application ships, in their categories.
 *
 *  Built from the effect model rather than from artwork, which is the same
 *  decision the icon set made: a gallery of 44px thumbnails drawn from a
 *  parameter table has nothing to licence and nothing to keep in a resource
 *  file. */
QVector<ObjectStyle> presetObjectStyles();
/** The preset categories, in gallery order. */
QStringList presetStyleCategories();

} // namespace Doc
