#include "Banner.h"

#include "../ui/Render.h"

#include <QBuffer>
#include <QFont>
#include <QFontMetricsF>

namespace Asset {

namespace {

// make-banner.py's metrics, in the banners' own pixels: a 1200 × 320 banner,
// "just a…" italic at 53px with its ink starting at x 150 and its top at y 55,
// the name's ink starting at x 164 on a baseline at y 254, set at 149px and
// shrunk only if it would pass x 1150.
constexpr double kWidth = 1200;
constexpr double kHeight = 320;
constexpr double kTaglineSize = 53;
constexpr double kTaglineX = 150;
constexpr double kTaglineTop = 55;
constexpr double kNameX = 164;
constexpr double kNameBaseline = 254;
constexpr double kNameRight = 1150;
constexpr double kNameSizeMax = 149;
constexpr double kNameSizeMin = 60;
/** Points per banner pixel: 1200px is 360pt, five inches. */
constexpr double kPoint = 0.3;

const QString kFamily = QStringLiteral("Noto Sans");

QFont bannerFont(double pixels, bool bold, bool italic)
{
    QFont font(kFamily);
    font.setPixelSize(qMax(1, qRound(pixels)));
    font.setBold(bold);
    font.setItalic(italic);
    return font;
}

/** make-banner.py's fit_name_size(): the largest size, in banner pixels, at
 *  which head and tail together still end before the right margin. */
double nameSize(const Banner &banner)
{
    for (double size = kNameSizeMax; size > kNameSizeMin; size -= 1) {
        const double width =
            QFontMetricsF(bannerFont(size, banner.headBold, false)).horizontalAdvance(banner.head)
            + QFontMetricsF(bannerFont(size, false, false)).horizontalAdvance(banner.tail);
        if (kNameX + width <= kNameRight)
            return size;
    }
    return kNameSizeMin;
}

Ink::Colour colourOf(const QColor &c)
{
    return Ink::Colour::rgb8(c.red(), c.green(), c.blue());
}

Banner preset(int tl0, int tl1, int tl2, int tr0, int tr1, int tr2, int br0, int br1, int br2,
              int bl0, int bl1, int bl2, QColor tagline, QColor tail, const char *head,
              const char *tailWord, bool headBold = true)
{
    Banner b;
    b.head = QString::fromUtf8(head);
    b.tail = QString::fromUtf8(tailWord);
    b.topLeft = QColor(tl0, tl1, tl2);
    b.topRight = QColor(tr0, tr1, tr2);
    b.bottomRight = QColor(br0, br1, br2);
    b.bottomLeft = QColor(bl0, bl1, bl2);
    b.taglineColour = tagline;
    b.tailColour = tail;
    b.headBold = headBold;
    return b;
}

/** An artistic text for a banner: no inset, no fill, no line. */
Doc::PageObject bannerText(const QRectF &box, const QString &name)
{
    Doc::PageObject o;
    o.type = Doc::ObjectType::ArtisticText;
    o.name = name;
    o.box = box;
    o.fill = Ink::Fill::none();
    o.line = Ink::Stroke::none();
    o.style.inset = 0;
    return o;
}

QRectF pts(double x, double y, double w, double h)
{
    return QRectF(x * kPoint, y * kPoint, w * kPoint, h * kPoint);
}

} // namespace

const QVector<BannerPreset> &bannerPresets()
{
    // Sampled off the installed banners in ~/.local/share/<app>/banner.png:
    // the four corners, and the commonest colour of the tagline and the tail.
    static const QVector<BannerPreset> presets = {
        {QStringLiteral("creator-suite"),
         preset(38, 42, 50, 50, 55, 64, 60, 66, 76, 48, 53, 62, QColor(168, 175, 188),
                QColor(176, 182, 192), "CREATOR", "suite")},
        {QStringLiteral("page-designer"),
         preset(171, 58, 58, 104, 29, 29, 99, 27, 27, 166, 56, 56, QColor(215, 171, 171),
                QColor(207, 181, 181), "PAGE", "designer", /*headBold=*/false)},
        {QStringLiteral("graphic-artist"),
         preset(240, 140, 38, 168, 70, 12, 156, 62, 10, 232, 132, 34, QColor(250, 222, 190),
                QColor(250, 220, 186), "GRAPHIC", "artist")},
        {QStringLiteral("paint-canvas"),
         preset(122, 79, 176, 63, 41, 95, 58, 38, 90, 118, 76, 170, QColor(196, 180, 217),
                QColor(194, 186, 206), "PAINT", "canvas", /*headBold=*/false)},
        {QStringLiteral("movie-editor"),
         preset(230, 126, 34, 132, 72, 20, 106, 58, 16, 204, 112, 30, QColor(240, 213, 189),
                QColor(248, 219, 188), "MOVIE", "editor")},
        {QStringLiteral("web-creator"),
         preset(43, 118, 103, 56, 131, 115, 44, 120, 104, 31, 107, 92, QColor(193, 215, 210),
                QColor(235, 235, 235), "WEB", "creator")},
        {QStringLiteral("digital-artist"),
         preset(47, 127, 176, 23, 63, 89, 21, 58, 82, 45, 122, 170, QColor(167, 195, 213),
                QColor(178, 192, 201), "DIGITAL", "artist")},
        {QStringLiteral("collection-of-apps"),
         preset(38, 42, 50, 61, 67, 77, 61, 67, 77, 38, 42, 50, QColor(168, 175, 188),
                QColor(190, 196, 206), "COLLECTION", "ofapps")},
    };
    return presets;
}

Banner bannerPreset(const QString &key)
{
    for (const BannerPreset &p : bannerPresets())
        if (p.key == key)
            return p.banner;
    return bannerPresets().first().banner;
}

QSizeF bannerSize()
{
    return QSizeF(kWidth * kPoint, kHeight * kPoint);
}

Design bannerDesign(const Banner &banner)
{
    Design design;
    design.box = bannerSize();
    design.groupName = QStringLiteral("Banner — %1").arg(banner.name());
    design.keepProportions = true;

    Doc::PageObject background;
    background.type = Doc::ObjectType::Rectangle;
    background.name = QStringLiteral("Banner background");
    background.box = QRectF(QPointF(0, 0), design.box);
    background.line = Ink::Stroke::none();
    background.fill.type = Ink::FillType::FourColour;
    // In the fill's handle order: top left, top right, bottom right, bottom
    // left (Fill::defaultPath()).
    for (const QColor &c : {banner.topLeft, banner.topRight, banner.bottomRight,
                            banner.bottomLeft}) {
        Ink::Stop stop;
        stop.colour = colourOf(c);
        background.fill.stops.append(stop);
    }
    design.add(background);

    // The boxes are placed so the *ink* lands where make-banner.py puts it:
    // the text's line starts its ascent above the baseline, and a glyph's ink
    // starts its left bearing in from the box's edge. They are drawn roomy on
    // purpose: placing artistic text shrinks its type until it fits the box
    // and then hugs the box to the text, so a box cut to the font's own
    // metrics came out a few percent small (43.5pt, not 44.7).
    {
        const QFont font = bannerFont(kTaglineSize, false, true);
        const QFontMetricsF m(font);
        const QRectF ink = m.tightBoundingRect(banner.tagline);
        const double left = kTaglineX - (ink.isEmpty() ? 0 : ink.left());
        const double top = kTaglineTop - (ink.isEmpty() ? 0 : m.ascent() + ink.top());
        Words words;
        words.text = banner.tagline;
        words.character.family = kFamily;
        words.character.size = kTaglineSize * kPoint;
        words.character.italic = true;
        words.character.bold = false;
        words.character.colour = colourOf(banner.taglineColour);
        words.paragraph.lineSpacing = 1.0;
        design.add(bannerText(pts(left, top, 2 * kWidth, kHeight),
                              QStringLiteral("Banner tagline")),
                   words);
    }
    {
        const double size = nameSize(banner);
        const QFontMetricsF head(bannerFont(size, banner.headBold, false));
        const QRectF ink = head.tightBoundingRect(banner.head);
        const double left = kNameX - (ink.isEmpty() ? 0 : ink.left());
        const double top = kNameBaseline - head.ascent();
        Words words;
        words.text = banner.head + banner.tail;
        words.character.family = kFamily;
        words.character.size = size * kPoint;
        words.character.italic = false;
        words.paragraph.lineSpacing = 1.0;
        Text::Run headRun;
        headRun.length = banner.head.size();
        headRun.format.bold = banner.headBold;
        headRun.format.colour = colourOf(banner.headColour);
        Text::Run tailRun;
        tailRun.length = banner.tail.size();
        tailRun.format.bold = false;
        tailRun.format.colour = colourOf(banner.tailColour);
        words.runs = {headRun, tailRun};
        design.add(bannerText(pts(left, top, 2 * kWidth, kHeight),
                              QStringLiteral("Banner name")),
                   words);
    }
    return design;
}

QImage bannerImage(const Banner &banner, const QSize &size)
{
    // On a page of its own exactly its size, drawn as the audience sees a
    // page — so the picture is the editable banner and nothing else.
    Doc::Publication scratch;
    Doc::PageSetup setup;
    setup.width = bannerSize().width();
    setup.height = bannerSize().height();
    scratch.setSetup(setup);
    place(&scratch, bannerDesign(banner), QPointF(0, 0));
    return Render::slide(&scratch, 0, size);
}

QStringList insertBanner(Doc::Publication *publication, const Banner &banner,
                         const QPointF &at)
{
    if (!publication)
        return {};
    return place(publication, bannerDesign(banner), at);
}

QString insertBannerPicture(Doc::Publication *publication, const Banner &banner,
                            const QPointF &at)
{
    if (!publication)
        return {};
    const QImage image = bannerImage(banner);
    if (image.isNull())
        return {};
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    Doc::PageObject picture;
    picture.type = Doc::ObjectType::Picture;
    picture.name = QStringLiteral("Banner — %1").arg(banner.name());
    picture.box = QRectF(at, bannerSize());
    picture.source = QLatin1String("asset:")
        + publication->addAsset(QLatin1String("data:image/png;base64,")
                                + QString::fromLatin1(png.toBase64()));
    picture.altText = banner.tagline + QLatin1Char(' ') + banner.name();
    return publication->addObject(picture);
}

} // namespace Asset
