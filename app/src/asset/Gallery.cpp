#include "Gallery.h"

#include "Banner.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace Asset {

namespace {

/** A text object for a gallery design: no inset, no fill, set in the words it
 *  is given. */
int addText(Design *design, const QRectF &box, double size, int slot, bool bold,
            Text::Align align, const QString &text, bool artistic = true)
{
    Doc::PageObject o;
    o.type = artistic ? Doc::ObjectType::ArtisticText : Doc::ObjectType::TextFrame;
    o.box = box;
    o.fill = Ink::Fill::none();
    o.line = Ink::Stroke::none();
    o.style.inset = 0;
    o.style.size = size;
    Words words;
    words.text = text;
    words.character.size = size;
    words.character.bold = bold;
    words.character.colour = Ink::Colour::schemeSlot(slot, 0);
    words.paragraph.align = align;
    return design->add(o, words);
}

Doc::PageObject shapeObject(const QString &shapeId, const QRectF &box, int slot,
                            double tint = 0, double outline = 0)
{
    Doc::PageObject o;
    if (shapeId == QLatin1String("rect"))
        o.type = Doc::ObjectType::Rectangle;
    else if (shapeId == QLatin1String("ellipse"))
        o.type = Doc::ObjectType::Ellipse;
    else if (shapeId == QLatin1String("line"))
        o.type = Doc::ObjectType::Line;
    else {
        o.type = Doc::ObjectType::SmartShape;
        o.shapeId = shapeId;
        o.shapeParameters = Doc::Shapes::defaults(shapeId);
    }
    o.box = box;
    if (outline > 0) {
        o.fill = Ink::Fill::none();
        o.line = Ink::Stroke::solid(Ink::Colour::schemeSlot(slot, tint), outline);
    } else {
        o.fill = Ink::Fill::solid(Ink::Colour::schemeSlot(slot, tint));
        o.line = Ink::Stroke::none();
    }
    return o;
}

// ------------------------------------------------------------------- logos
// Eight marks. Each is a shape, a name and a strapline — the three parts of a
// logo you would want to edit, as three objects, grouped when it lands.

struct LogoRecipe
{
    const char *key;
    const char *name;
    const char *keywords;
    /** The mark's shape, and whether it sits beside the name or above it. */
    const char *mark;
    bool stacked;
    /** The mark drawn as an outline of this many points, or filled at 0. */
    double outline;
    const char *wordmark;
    const char *strapline;
};

const LogoRecipe kLogos[] = {
    {"mark-and-name", "Mark and Name", "logo mark name horizontal", "hexagon", false, 0,
     "Harbour & Co.", "JOINERY & RESTORATION"},
    {"stacked-round", "Stacked Round", "logo stacked circle round", "ellipse", true, 0,
     "Quayside", "est. 1974"},
    {"outline-diamond", "Outline Diamond", "logo outline diamond line", "diamond", true, 3,
     "Marram", "studio"},
    {"seal-crest", "Seal Crest", "logo seal crest badge award", "seal", true, 0,
     "The Boathouse", "CAFÉ · HARBOUR"},
    {"shield-mark", "Shield", "logo shield crest pentagon trust", "pentagon", false, 0,
     "Low Tide", "SURVEYORS"},
    {"star-mark", "Star", "logo star five point", "star-5", false, 0, "Northlight",
     "photography"},
    {"ring-wordmark", "Ring Wordmark", "logo ring circle outline", "ellipse", true, 4,
     "Ember", "FINE BAKING"},
    {"chevron-mark", "Chevron", "logo chevron arrow forward", "chevron", false, 0,
     "Forward", "LOGISTICS"},
};

Design logoDesign(const LogoRecipe &recipe)
{
    Design design;
    const QString mark = QString::fromLatin1(recipe.mark);
    if (recipe.stacked) {
        design.box = QSizeF(200, 150);
        design.objects.append(shapeObject(mark, QRectF(70, 0, 60, 60), 2, 0, recipe.outline));
        addText(&design, QRectF(0, 72, 200, 36), 26, 1, true, Text::Align::Centre,
                QString::fromUtf8(recipe.wordmark));
        addText(&design, QRectF(0, 112, 200, 20), 10, 2, false, Text::Align::Centre,
                QString::fromUtf8(recipe.strapline));
    } else {
        design.box = QSizeF(280, 68);
        design.objects.append(shapeObject(mark, QRectF(0, 4, 60, 60), 2, 0, recipe.outline));
        addText(&design, QRectF(74, 8, 206, 32), 26, 1, true, Text::Align::Left,
                QString::fromUtf8(recipe.wordmark));
        addText(&design, QRectF(74, 44, 206, 18), 10, 2, false, Text::Align::Left,
                QString::fromUtf8(recipe.strapline));
    }
    return design;
}

// ----------------------------------------------------------------- flashes
// The burst a price or a "NEW" goes in. A shape and a line of type, which is
// the whole of what a flash is.

struct FlashRecipe
{
    const char *key;
    const char *name;
    const char *keywords;
    const char *shape;
    int slot;
    double size;
    const char *text;
};

const FlashRecipe kFlashes[] = {
    {"starburst-sale", "Starburst — Sale", "flash burst sale offer", "starburst", 4, 26,
     "SALE"},
    {"starburst-new", "Starburst — New", "flash burst new arrival", "starburst", 2, 26,
     "NEW"},
    {"seal-percent", "Seal — 20% Off", "flash seal discount percent", "seal", 4, 22,
     "20%\nOFF"},
    {"circle-price", "Circle — Price", "flash circle price only", "ellipse", 2, 22,
     "only\n£9.99"},
    {"star-free", "Star — Free", "flash star free gift", "star-5", 4, 20, "FREE"},
    {"ribbon-offer", "Ribbon — Offer", "flash ribbon banner offer", "ribbon", 2, 20,
     "THIS WEEK ONLY"},
    {"lightning-fast", "Lightning — Fast", "flash lightning quick urgent", "lightning", 4,
     16, "FAST"},
    {"hexagon-save", "Hexagon — Save", "flash hexagon save deal", "hexagon", 2, 20,
     "SAVE\n£5"},
};

Design flashDesign(const FlashRecipe &recipe)
{
    Design design;
    const bool wide = QLatin1String(recipe.shape) == QLatin1String("ribbon");
    design.box = wide ? QSizeF(220, 70) : QSizeF(130, 130);
    design.objects.append(
        shapeObject(QString::fromUtf8(recipe.shape), QRectF(QPointF(0, 0), design.box),
                    recipe.slot));
    const QRectF textBox = wide ? QRectF(20, 20, 180, 32)
                                : QRectF(20, design.box.height() / 2 - 26, 90, 52);
    addText(&design, textBox, recipe.size, 0, true, Text::Align::Centre,
            QString::fromUtf8(recipe.text), /*artistic=*/false);
    return design;
}

// ----------------------------------------------------------- picture frames
// Decorative surrounds, as distinct from the Asset Browser's frame *shapes*: a
// gallery frame is a picture frame with furniture round it, which is several
// objects and so belongs here rather than in a shape table.

struct GalleryFrameRecipe
{
    const char *key;
    const char *name;
    const char *keywords;
    /** How many keylines, and the gap between them in points. */
    int rules;
    double gap;
    /** A caption bar under the picture. */
    bool caption;
    /** Corner marks. */
    bool corners;
};

const GalleryFrameRecipe kFrames[] = {
    {"single-keyline", "Single Keyline", "frame keyline simple", 1, 0, false, false},
    {"double-keyline", "Double Keyline", "frame keyline double classic", 2, 5, false, false},
    {"triple-keyline", "Triple Keyline", "frame keyline triple formal", 3, 4, false, false},
    {"captioned", "Captioned", "frame caption title plate", 1, 0, true, false},
    {"cornered", "Corner Marks", "frame corner marks crop", 1, 0, false, true},
    {"plate", "Plate", "frame plate mount gallery", 2, 8, true, false},
};

Design galleryFrameDesign(const GalleryFrameRecipe &recipe)
{
    Design design;
    design.box = QSizeF(220, recipe.caption ? 190 : 165);
    const QRectF picture(0, 0, 220, 165);

    Doc::PageObject frame;
    frame.type = Doc::ObjectType::Picture;
    frame.box = picture.adjusted(recipe.rules * recipe.gap + 6, recipe.rules * recipe.gap + 6,
                                 -(recipe.rules * recipe.gap + 6),
                                 -(recipe.rules * recipe.gap + 6));
    frame.fill = Ink::Fill::solid(Ink::Colour::schemeSlot(3, 0.4));
    frame.line = Ink::Stroke::none();
    design.add(frame);

    for (int i = 0; i < recipe.rules; ++i) {
        const double inset = i * recipe.gap;
        design.objects.append(shapeObject(QStringLiteral("rect"),
                                          picture.adjusted(inset, inset, -inset, -inset), 2, 0,
                                          i == 0 ? 2.0 : 0.8));
    }

    if (recipe.corners) {
        const double side = 16;
        const QPointF corners[4] = {picture.topLeft(), QPointF(picture.right() - side, 0),
                                    QPointF(0, picture.bottom() - side),
                                    QPointF(picture.right() - side, picture.bottom() - side)};
        for (const QPointF &at : corners)
            design.objects.append(
                shapeObject(QStringLiteral("rect"), QRectF(at, QSizeF(side, side)), 2));
    }

    if (recipe.caption) {
        design.objects.append(
            shapeObject(QStringLiteral("rect"), QRectF(0, 168, 220, 22), 2, 0.8));
        addText(&design, QRectF(6, 171, 208, 16), 10, 1, false, Text::Align::Centre,
                QStringLiteral("Your caption here"), /*artistic=*/false);
    }
    return design;
}

// --------------------------------------------------------------- the user's
QString galleryDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/assets");
}

QJsonObject readGallery()
{
    QFile f(galleryPath());
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

bool writeGallery(const QJsonObject &root, QString *error)
{
    QDir().mkpath(galleryDirectory());
    QSaveFile f(galleryPath());
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (error)
            *error = f.errorString();
        return false;
    }
    return true;
}

QString gallerySlug(const QString &name, const QStringList &taken)
{
    QString slug;
    for (const QChar c : name.toLower()) {
        if (c.isLetterOrNumber())
            slug.append(c);
        else if (!slug.endsWith(QLatin1Char('-')))
            slug.append(QLatin1Char('-'));
    }
    while (slug.endsWith(QLatin1Char('-')))
        slug.chop(1);
    if (slug.isEmpty())
        slug = QStringLiteral("design");
    QString candidate = slug;
    int n = 2;
    while (taken.contains(candidate))
        candidate = QStringLiteral("%1-%2").arg(slug).arg(n++);
    return candidate;
}

} // namespace

QVector<GalleryCategory> galleryCategories()
{
    return {GalleryCategory::Logos, GalleryCategory::Banners, GalleryCategory::Flashes,
            GalleryCategory::PictureFrames, GalleryCategory::MyDesigns};
}

bool isUserSupplied(GalleryCategory category)
{
    switch (category) {
    case GalleryCategory::MyDesigns:
        return true;
    case GalleryCategory::Logos:
    case GalleryCategory::Banners:
    case GalleryCategory::Flashes:
    case GalleryCategory::PictureFrames:
        return false;
    }
    return false;
}

QString galleryCategoryName(GalleryCategory category)
{
    switch (category) {
    case GalleryCategory::Logos:
        return QStringLiteral("Logos");
    case GalleryCategory::Banners:
        return QStringLiteral("Banners");
    case GalleryCategory::Flashes:
        return QStringLiteral("Flashes");
    case GalleryCategory::PictureFrames:
        return QStringLiteral("Picture Frames");
    case GalleryCategory::MyDesigns:
        return QStringLiteral("My Designs");
    }
    return {};
}

QString galleryCategoryToken(GalleryCategory category)
{
    switch (category) {
    case GalleryCategory::Logos:
        return QStringLiteral("logos");
    case GalleryCategory::Banners:
        return QStringLiteral("banners");
    case GalleryCategory::Flashes:
        return QStringLiteral("flashes");
    case GalleryCategory::PictureFrames:
        return QStringLiteral("gallery-frames");
    case GalleryCategory::MyDesigns:
        return QStringLiteral("gallery-mine");
    }
    return {};
}

QVector<GalleryItem> galleryItems(GalleryCategory category)
{
    QVector<GalleryItem> out;
    const QString prefix = galleryCategoryToken(category) + QLatin1Char('/');
    switch (category) {
    case GalleryCategory::Logos:
        for (const LogoRecipe &recipe : kLogos) {
            GalleryItem item;
            item.category = category;
            item.key = prefix + QLatin1String(recipe.key);
            item.name = QString::fromUtf8(recipe.name);
            item.keywords = QString::fromUtf8(recipe.keywords).split(QLatin1Char(' '));
            out.append(item);
        }
        return out;
    case GalleryCategory::Banners:
        for (const BannerPreset &preset : bannerPresets()) {
            GalleryItem item;
            item.category = category;
            item.key = prefix + preset.key;
            item.name = preset.banner.tagline + QLatin1Char(' ') + preset.banner.name();
            item.keywords = {QStringLiteral("banner"), QStringLiteral("just"),
                             QStringLiteral("suite"), QStringLiteral("heading"),
                             preset.banner.head.toLower(), preset.banner.tail.toLower(),
                             preset.banner.name().toLower()};
            out.append(item);
        }
        return out;
    case GalleryCategory::Flashes:
        for (const FlashRecipe &recipe : kFlashes) {
            GalleryItem item;
            item.category = category;
            item.key = prefix + QLatin1String(recipe.key);
            item.name = QString::fromUtf8(recipe.name);
            item.keywords = QString::fromUtf8(recipe.keywords).split(QLatin1Char(' '));
            out.append(item);
        }
        return out;
    case GalleryCategory::PictureFrames:
        for (const GalleryFrameRecipe &recipe : kFrames) {
            GalleryItem item;
            item.category = category;
            item.key = prefix + QLatin1String(recipe.key);
            item.name = QString::fromUtf8(recipe.name);
            item.keywords = QString::fromUtf8(recipe.keywords).split(QLatin1Char(' '));
            out.append(item);
        }
        return out;
    case GalleryCategory::MyDesigns:
        return myGalleryItems();
    }
    return out;
}

QVector<GalleryItem> searchGallery(const QString &query)
{
    QVector<GalleryItem> out;
    const QStringList terms = query.simplified().toLower().split(QLatin1Char(' '),
                                                                 Qt::SkipEmptyParts);
    if (terms.isEmpty())
        return out;
    for (GalleryCategory category : galleryCategories()) {
        for (const GalleryItem &item : galleryItems(category)) {
            const QString haystack = (item.name + QLatin1Char(' ')
                                      + item.keywords.join(QLatin1Char(' ')) + QLatin1Char(' ')
                                      + galleryCategoryName(category))
                                         .toLower();
            bool all = true;
            for (const QString &term : terms) {
                if (!haystack.contains(term)) {
                    all = false;
                    break;
                }
            }
            if (all)
                out.append(item);
        }
    }
    return out;
}

GalleryItem galleryItem(const QString &key)
{
    for (GalleryCategory category : galleryCategories()) {
        if (!key.startsWith(galleryCategoryToken(category) + QLatin1Char('/')))
            continue;
        for (const GalleryItem &item : galleryItems(category)) {
            if (item.key == key)
                return item;
        }
    }
    return {};
}

Design galleryDesign(const GalleryItem &item)
{
    if (item.isNull())
        return {};
    const QString slug = item.key.section(QLatin1Char('/'), 1);
    switch (item.category) {
    case GalleryCategory::Logos:
        for (const LogoRecipe &recipe : kLogos) {
            if (slug == QLatin1String(recipe.key))
                return logoDesign(recipe);
        }
        return {};
    case GalleryCategory::Banners:
        for (const BannerPreset &preset : bannerPresets()) {
            if (slug == preset.key)
                return bannerDesign(preset.banner);
        }
        return {};
    case GalleryCategory::Flashes:
        for (const FlashRecipe &recipe : kFlashes) {
            if (slug == QLatin1String(recipe.key))
                return flashDesign(recipe);
        }
        return {};
    case GalleryCategory::PictureFrames:
        for (const GalleryFrameRecipe &recipe : kFrames) {
            if (slug == QLatin1String(recipe.key))
                return galleryFrameDesign(recipe);
        }
        return {};
    case GalleryCategory::MyDesigns: {
        const QJsonObject root = readGallery();
        if (!root.contains(slug))
            return {};
        return fromJson(root.value(slug).toObject().value(QStringLiteral("design")).toObject());
    }
    }
    return {};
}

QImage galleryThumbnail(const GalleryItem &item, const QSize &size)
{
    return preview(galleryDesign(item), size, /*paper=*/false);
}

QStringList insertGalleryItem(Doc::Publication *publication, const GalleryItem &item,
                              const QPointF &at)
{
    const Design design = galleryDesign(item);
    if (!publication || design.isEmpty())
        return {};
    return place(publication, design, at);
}

QVector<GalleryItem> myGalleryItems()
{
    QVector<GalleryItem> out;
    const QJsonObject root = readGallery();
    QStringList keys = root.keys();
    keys.sort();
    for (const QString &key : keys) {
        GalleryItem item;
        item.category = GalleryCategory::MyDesigns;
        item.key = galleryCategoryToken(GalleryCategory::MyDesigns) + QLatin1Char('/') + key;
        item.name = root.value(key).toObject().value(QStringLiteral("name")).toString(key);
        out.append(item);
    }
    return out;
}

QString galleryPath()
{
    return galleryDirectory() + QStringLiteral("/gallery.json");
}

QString addToGallery(const QString &name, const Design &design, QString *error)
{
    if (design.isEmpty()) {
        if (error)
            *error = QStringLiteral("There is nothing selected to add.");
        return {};
    }
    QJsonObject root = readGallery();
    const QString slug = gallerySlug(name, root.keys());
    QJsonObject entry;
    entry[QStringLiteral("name")] = name.isEmpty() ? slug : name;
    entry[QStringLiteral("design")] = toJson(design);
    root[slug] = entry;
    if (!writeGallery(root, error))
        return {};
    return galleryCategoryToken(GalleryCategory::MyDesigns) + QLatin1Char('/') + slug;
}

bool removeFromGallery(const QString &key)
{
    QJsonObject root = readGallery();
    const QString slug = key.section(QLatin1Char('/'), 1);
    if (!root.contains(slug))
        return false;
    root.remove(slug);
    return writeGallery(root, nullptr);
}

} // namespace Asset
