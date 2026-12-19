#include "OpenType.h"

#include <QFont>
#include <QFontMetricsF>
#include <QHash>
#include <QImage>
#include <QPainter>
#include <QtGlobal>

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
#define PAGEDESIGNER_HAS_FONT_FEATURES 1
#endif

namespace Text {
namespace {

struct Row
{
    const char *tag;
    const char *name;
    const char *sample;
    bool onByDefault;
};

// `X5` p. 128's list, which is the set a page-layout application reaches for.
// **Not** `kern`: X9 gives GPOS kerning a control of its own (`X9` p. 10) and
// so does this application (`ResolvedChar::gposKerning`, the Character panel's
// Kerning), and one property set from two places is a property that ends up
// disagreeing with itself.
// The sample for each is a string that feature visibly changes, so it serves
// as both the preview and the test for "does this font do anything with it".
const Row kRows[] = {
    {"liga", "Standard Ligatures", "fi fl ffi ffl", true},
    {"dlig", "Discretionary Ligatures", "st ct sp", false},
    {"hlig", "Historical Ligatures", "ſt ct", false},
    {"calt", "Contextual Alternates", "the quick brown fox", true},
    {"clig", "Contextual Ligatures", "fi fl ffi", true},
    {"smcp", "Small Capitals", "Small Capitals", false},
    {"c2sc", "Capitals to Small Capitals", "ALL CAPS", false},
    {"onum", "Oldstyle Figures", "0123456789", false},
    {"lnum", "Lining Figures", "0123456789", false},
    {"pnum", "Proportional Figures", "0123456789", false},
    {"tnum", "Tabular Figures", "0123456789", false},
    {"zero", "Slashed Zero", "0 00 100", false},
    {"frac", "Fractions", "1/2 3/4 5/8", false},
    {"ordn", "Ordinals", "1st 2nd 3rd", false},
    {"sups", "Superscript Figures", "123", false},
    {"subs", "Subscript Figures", "123", false},
    {"swsh", "Swashes", "Quietly", false},
    {"salt", "Stylistic Alternates", "agly", false},
    {"titl", "Titling Alternates", "TITLE CASE", false},
};

/** The size every probe is measured at. Big enough that a substitution which
 *  changes the advance by a fraction of a glyph is not lost to the rounding
 *  floor the width check fights, and small enough that the sample image is a
 *  few kilobytes. */
constexpr int kProbePixels = 64;

/** The sample drawn as pixels. Grayscale and small: this is compared for
 *  difference, not looked at. @a font arrives already at the probe size —
 *  normalising here as well would leave the width check in `featuresOffered()`
 *  measuring the caller's size instead. */
QImage sampleImage(const QFont &font, const QString &text)
{
    const QFontMetricsF metrics(font);
    const int width = qMax(8, int(qRound(metrics.horizontalAdvance(text))) + 8);
    const int height = qMax(8, int(qRound(metrics.height())) + 8);
    // Headroom for the whole sample at kProbePixels. The longest sample in
    // kRows is 19 characters, which fits the old 1200x120 at 64 px too, so
    // this is slack and not a fix — but a clamp that did crop would compare
    // two clipped images and read a real substitution as no difference.
    QImage image(QSize(qMin(width, 2400), qMin(height, 200)), QImage::Format_Grayscale8);
    image.fill(255);
    QPainter p(&image);
    p.setFont(font);
    p.setPen(Qt::black);
    p.drawText(QRectF(2, 2, image.width() - 4, image.height() - 4), Qt::AlignLeft, text);
    p.end();
    return image;
}

QString cacheKey(const QFont &font)
{
    return QStringLiteral("%1|%2|%3")
        .arg(font.family())
        .arg(font.bold() ? 1 : 0)
        .arg(font.italic() ? 1 : 0);
}

/** What `featuresOffered()` has already measured, by `cacheKey()`. Out here
 *  rather than inside the function so `forgetFeaturesOffered()` can empty it. */
QHash<QString, QStringList> &offeredCache()
{
    static QHash<QString, QStringList> cache;
    return cache;
}

} // namespace

const QVector<OpenTypeFeature> &openTypeFeatures()
{
    static const QVector<OpenTypeFeature> table = [] {
        QVector<OpenTypeFeature> out;
        for (const Row &row : kRows) {
            OpenTypeFeature one;
            one.tag = QString::fromLatin1(row.tag);
            one.name = QString::fromUtf8(row.name);
            one.sample = QString::fromUtf8(row.sample);
            one.onByDefault = row.onByDefault;
            out.append(one);
        }
        return out;
    }();
    return table;
}

const OpenTypeFeature *openTypeFeature(const QString &tag)
{
    for (const OpenTypeFeature &one : openTypeFeatures()) {
        if (one.tag == tag)
            return &one;
    }
    return nullptr;
}

bool featuresAvailable()
{
#ifdef PAGEDESIGNER_HAS_FONT_FEATURES
    return true;
#else
    return false;
#endif
}

QStringList defaultFeatures()
{
    QStringList out;
    for (const OpenTypeFeature &one : openTypeFeatures()) {
        if (one.onByDefault)
            out.append(one.tag);
    }
    return out;
}

void applyFeatures(QFont *font, const QStringList &tags)
{
    if (!font)
        return;
#ifdef PAGEDESIGNER_HAS_FONT_FEATURES
    for (const OpenTypeFeature &one : openTypeFeatures()) {
        const std::optional<QFont::Tag> tag = QFont::Tag::fromString(one.tag);
        if (!tag)
            continue;
        const bool wanted = tags.contains(one.tag);
        if (wanted)
            font->setFeature(*tag, 1);
        else if (one.onByDefault)
            // Off explicitly, not merely unmentioned: a font applies `liga`
            // unasked, so "no ligatures" has to be said out loud.
            font->setFeature(*tag, 0);
    }
#else
    Q_UNUSED(tags);
#endif
}

QStringList featuresOffered(const QFont &font)
{
#ifndef PAGEDESIGNER_HAS_FONT_FEATURES
    Q_UNUSED(font);
    return {};
#else
    QHash<QString, QStringList> &cache = offeredCache();
    const QString key = cacheKey(font);
    const auto found = cache.constFind(key);
    if (found != cache.constEnd())
        return *found;

    // The family, weight and slant of the font asked about — and nothing else
    // of it, so that the answer this caches under those three is the same
    // answer for every size that asks. Letter spacing goes back to neutral for
    // the same reason: absolute tracking adds the same constant to both
    // advances below and percentage tracking scales both, so neither is
    // expected to change the comparison — but both are caller state in a
    // measurement whose whole job is to be about the face.
    QFont probe = font;
    probe.setPixelSize(kProbePixels);
    probe.setLetterSpacing(QFont::PercentageSpacing, 100.0);

    QStringList offered;
    for (const OpenTypeFeature &one : openTypeFeatures()) {
        const std::optional<QFont::Tag> tag = QFont::Tag::fromString(one.tag);
        if (!tag)
            continue;
        QFont on = probe;
        on.setFeature(*tag, 1);
        QFont off = probe;
        off.setFeature(*tag, 0);
        // The width first, because it is cheap and catches every feature that
        // substitutes a glyph of a different advance — which is most of them.
        const double widthOn = QFontMetricsF(on).horizontalAdvance(one.sample);
        const double widthOff = QFontMetricsF(off).horizontalAdvance(one.sample);
        if (!qFuzzyCompare(widthOn + 1.0, widthOff + 1.0)) {
            offered.append(one.tag);
            continue;
        }
        // Then the pixels, for a substitution that keeps the advance — a
        // small-cap or an oldstyle figure in a face whose metrics match.
        if (sampleImage(on, one.sample) != sampleImage(off, one.sample))
            offered.append(one.tag);
    }
    cache.insert(key, offered);
    return offered;
#endif
}

void forgetFeaturesOffered()
{
    offeredCache().clear();
}

QStringList toggleFeature(const QStringList &tags, const QString &tag, bool on)
{
    QStringList wanted = tags;
    wanted.removeAll(tag);
    if (on)
        wanted.append(tag);
    // Back into the table's order, so that a run's list is the same list
    // however it was arrived at — which is what keeps a saved file stable.
    QStringList out;
    for (const OpenTypeFeature &one : openTypeFeatures()) {
        if (wanted.contains(one.tag))
            out.append(one.tag);
    }
    return out;
}

} // namespace Text
