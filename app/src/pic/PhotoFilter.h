#pragma once

#include "Mask.h"

#include <QImage>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

// Photo Filters — PagePlus's PhotoLab, renamed by docs/CLEAN-ROOM.md and
// renamed the same way in just a... GRAPHICartist so that one person moving
// between the two apps learns one word.
//
// `X9` p. 86: "non-destructive adjustment and effect filters", applied as a
// stack, each one brushable onto part of the picture, with favourite
// combinations savable for reuse.
//
// **Non-destructive** is the load-bearing word, and it is why this is a model
// rather than a function that edits a QImage. A filter stack is stored *on the
// object*, in the publication, as a list of named filters with their
// parameters. The pixels on disk are never touched; the renderer runs the
// stack when it draws. So a brightness of +20 set last Tuesday is a number to
// go back and change, a `.pagc` file holds a few hundred bytes rather than a
// second copy of the photograph, and undo of a filter is undo of a document
// change like any other.
//
// The current Python PAGEdesigner takes the other road — `open_photolab()`
// applies Pillow to the bits and stores the result as a new asset
// (docs/CARRY-OVER.md §2). That works, needs Pillow, and cannot be unwound by
// moving a slider back. This is the same feature done the way X9 does it.
namespace Pic {

/** The filters, in the two categories §14.16 groups them under.
 *
 *  Each takes between zero and three parameters, named, each normalised so the
 *  dialog can build a slider for any filter without knowing which one it is —
 *  the same trick the 24 Smart Shapes use for their parameters. */
enum class FilterKind {
    // --- Adjustments ---
    Brightness,
    Contrast,
    /** Black point, white point and gamma — the Levels dialog's three
     *  controls, which is what X9's Levels filter is. */
    Levels,
    /** A tone curve as a midpoint lift, which is the one control a curve
     *  needs before it needs a whole curve editor. */
    Curves,
    WhiteBalance,
    Saturation,
    Sharpen,
    Blur,
    Greyscale,
    Invert,
    /** Red-eye removal: desaturates and darkens red where red dominates
     *  (`X9` p. 86, and parity G's retouching line). Brushed onto the eyes,
     *  which is how it is used and why it is a filter with a mask rather than
     *  an operation on a point. */
    RedEye,
    // --- Effects ---
    Sepia,
    Duotone,
    Posterise,
    Threshold,
    Vignette,
    Pixelate,
    Emboss,
    Diffuse,
};

/** Which half of §14.16's category list a filter is in. */
enum class FilterCategory {
    Adjustment,
    Effect,
};

struct FilterParameter
{
    QString name;
    double minimum = -1.0;
    double maximum = 1.0;
    double initial = 0.0;
    /** What the slider's number means to a person: "%" , "px", "°", or empty
     *  for a bare number. */
    QString unit;
};

/** What a filter is, apart from its values: its token, its label, its
 *  category and its parameters. One table, read by the dialog, the JSON and
 *  the renderer, so a filter cannot be in one of the three and not the
 *  others. */
struct FilterDefinition
{
    FilterKind kind;
    QString id;
    QString label;
    FilterCategory category;
    QVector<FilterParameter> parameters;
};

const QVector<FilterDefinition> &filterDefinitions();
const FilterDefinition *filterDefinition(FilterKind kind);
const FilterDefinition *filterDefinition(const QString &id);
QString filterToken(FilterKind kind);
FilterKind filterFromToken(const QString &token, bool *ok = nullptr);

/** One filter in the stack: which one, its parameter values, whether it is
 *  switched on, and where it applies. */
struct Filter
{
    FilterKind kind = FilterKind::Brightness;
    /** One value per parameter of `kind`, in the definition's order. A short
     *  list is filled out with the initial values, so a filter read from a
     *  file written by a later version that added a parameter still opens. */
    QVector<double> values;
    bool enabled = true;
    /** Where the filter applies. Empty means the whole picture, which is what
     *  a filter with no brushwork on it has to mean. */
    Mask mask;

    /** Parameter @a index, or its initial value when the list is short. */
    double value(int index) const;
    void setValue(int index, double value);
    /** True when every parameter is at its initial value — a filter that is in
     *  the stack but doing nothing. */
    bool isIdentity() const;

    QJsonObject toJson() const;
    static Filter fromJson(const QJsonObject &o);
    /** @a kind with its parameters at their initial values. */
    static Filter make(FilterKind kind);
};

/** The stack: the filters in the order they are applied, bottom first.
 *
 *  Order matters and is a user-visible property — a blur under a posterise is
 *  not a posterise under a blur — which is why §14.16's dialog has a filter
 *  list with move-up and move-down rather than a row of sliders. */
struct Stack
{
    QVector<Filter> filters;

    bool isEmpty() const { return filters.isEmpty(); }
    /** True when the stack would leave @a image exactly as it is: empty, or
     *  every filter switched off or at its initial values. */
    bool isIdentity() const;
    /** @a image with the stack applied. Returns @a image unchanged for an
     *  identity stack, so the common case costs nothing. */
    QImage apply(const QImage &image) const;
    /** A short, stable string that changes whenever the stack would produce a
     *  different picture — the cache key the image store needs. */
    QString fingerprint() const;

    QJsonObject toJson() const;
    static Stack fromJson(const QJsonObject &o);
};

/** One filter applied to @a image on its own, ignoring its mask. Public
 *  because the §14.16 dialog previews a single filter while it is being set
 *  up, and because a one-filter path is the one the context toolbar's
 *  Brightness and Contrast sliders take. */
QImage applyFilter(const QImage &image, const Filter &filter);

/** Savable favourite combinations (`X9` p. 86: "save your favourite filter
 *  combinations"). They are a user preference rather than part of a
 *  publication, so they live in QSettings beside the window layout and are
 *  shared by every publication the person opens. */
namespace Favourites {
QStringList names();
Stack load(const QString &name);
void save(const QString &name, const Stack &stack);
void remove(const QString &name);
} // namespace Favourites

} // namespace Pic
