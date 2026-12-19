#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

class QFont;

// OpenType features — Format ▸ OpenType Features (§3), §9.12's control 27 and
// the Character panel's OpenType tree (§11.3).
//
// A feature is a four-character tag the font itself implements: `liga` turns
// "fi" into a ligature, `onum` draws figures with ascenders and descenders,
// `smcp` draws lower case as small capitals. Applying one is
// `QFont::setFeature` (Qt 6.7), so the whole of the rendering change is in
// `Text::ResolvedChar::font()` — which is also what makes the *measurement*
// right, because the layout measures with the same font it draws with.
//
// **Which features a font offers** is a question about the font's GSUB and
// GPOS tables, and Qt exposes neither. So it is answered the way a person
// would answer it: set the feature on and off over a sample string and see
// whether the font draws anything differently. A face that does not implement
// `smcp` draws the sample identically with it on and off, and is reported as
// not offering it. That is a true answer to "does this do anything here",
// which is the question the menu is really asking.
namespace Text {

struct OpenTypeFeature
{
    /** The four-character OpenType tag — "liga", "onum". */
    QString tag;
    /** What the menu calls it. */
    QString name;
    /** A string the feature visibly changes, used both for the hover preview
     *  §9.12 asks for and for the detection above. */
    QString sample;
    /** True for a feature fonts normally apply unasked, so the menu item
     *  starts checked and unchecking it is the meaningful act. */
    bool onByDefault = false;
};

/** The features this application offers, in menu order. Not every tag in the
 *  OpenType register: the ones a page-layout application actually reaches for
 *  (`X5` p. 128), because a menu of 150 four-letter codes is not a menu. */
const QVector<OpenTypeFeature> &openTypeFeatures();
/** The feature with tag @a tag, or nullptr. */
const OpenTypeFeature *openTypeFeature(const QString &tag);

/** The tags of the features @a font actually does something with. Cached per
 *  font, because it costs one sample render per feature and the menu asks
 *  every time it opens. Empty when this build has no `QFont::setFeature` —
 *  Qt 6.7 — which the menu says rather than offering features that would do
 *  nothing.
 *
 *  Only the **family, weight and slant** of @a font are read: size and letter
 *  spacing are normalised away before anything is measured, and the cache is
 *  keyed on those same three. Which features a font offers is a question about
 *  the font, so the answer must not depend on the size that happened to ask
 *  first — a 6 pt caller whose advances round together must not be what a
 *  72 pt run is told. */
QStringList featuresOffered(const QFont &font);

/** Empty what `featuresOffered()` has measured, so the next call measures
 *  again. For the test that asks one face at two sizes and requires the same
 *  answer; nothing in the application needs it, because the answer does not
 *  change while the process runs. */
void forgetFeaturesOffered();

/** Put @a tags on @a font: each listed tag on, and each default-on feature
 *  that is **not** listed off. That second half is what makes unticking
 *  Ligatures mean something.
 *
 *  Does nothing before Qt 6.7, so a build against 6.5 draws text exactly as
 *  it did rather than failing to compile. */
void applyFeatures(QFont *font, const QStringList &tags);

/** True when this build can apply features at all — Qt 6.7's
 *  `QFont::setFeature`. The menu reads it. */
bool featuresAvailable();

/** @a tags with one tag toggled, kept in the table's own order so that a
 *  run's feature list is stable in the file. */
QStringList toggleFeature(const QStringList &tags, const QString &tag, bool on);

/** The default set: every feature a font applies unasked. What a run with no
 *  feature list of its own means. */
QStringList defaultFeatures();

} // namespace Text
