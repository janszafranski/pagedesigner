#include "Assets.h"

#include "BrandKit.h"
#include "Packs.h"
#include "Templates.h"
#include "../doc/ObjectStyle.h"
#include "../pic/ImageStore.h"
#include "../pic/Picture.h"
#include "../pic/PictureLibrary.h"
#include "../pic/Texture.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include <optional>

namespace Asset {

namespace {

/** My Designs keys are `mine/<slug>`; a publication's own are
 *  `mine/pub:<slug>`. One category in the tree, two places the design can
 *  live, and `isPublicationDesign()` is the only thing that has to know. */
const QLatin1String kPublicationPrefix("mine/pub:");

// ---------------------------------------------------------------- graphics
// A graphic is one to three layered shapes in scheme colours. That covers the
// whole of what an asset pack of clip art is for — arrows, banners, badges,
// callouts, rules and marks — out of the Smart Shape table already in the
// application, and it means the Backgrounds and the Graphics are the same kind
// of generated thing rather than two libraries.
//
// Scheme slots and not inks: an asset dropped onto a page takes the
// publication's own colours, and swapping the scheme repaints it (`X9` p. 97).
// An asset that arrived in its own blue would be the one object on the page
// that a theme change did not reach.

struct Layer
{
    /** The Smart Shape, or "rect" for a plain rectangle and "line" for a
     *  rule. */
    const char *shape;
    /** Inset from the graphic's box, as a fraction of the smaller side. */
    double inset;
    /** Which scheme colour, 1…5. 0 is paper white. */
    int slot;
    /** 0 is the colour itself; positive tints it towards white. */
    double tint;
    /** Drawn as an outline rather than filled, and how thick in points. */
    double outline;
};

struct GraphicRecipe
{
    const char *key;
    const char *name;
    const char *pack;
    const char *keywords;
    double w;
    double h;
    Layer layers[3];
};

constexpr Layer kNoLayer{nullptr, 0, 0, 0, 0};

const GraphicRecipe kGraphics[] = {
    // --- Arrows & Pointers ---
    {"arrow-right", "Arrow Right", "Arrows & Pointers", "arrow right direction pointer next",
     120, 64, {{"arrow", 0, 2, 0, 0}, kNoLayer, kNoLayer}},
    {"arrow-right-outline", "Arrow Right Outline", "Arrows & Pointers",
     "arrow right outline hollow", 120, 64,
     {{"arrow", 0, 2, 0, 2.5}, kNoLayer, kNoLayer}},
    {"arrow-double", "Double Arrow", "Arrows & Pointers", "arrow both ways exchange swap",
     140, 56, {{"double-arrow", 0, 3, 0, 0}, kNoLayer, kNoLayer}},
    {"chevron-run", "Chevron", "Arrows & Pointers", "chevron step process stage",
     100, 70, {{"chevron", 0, 2, 0, 0}, {"chevron", 0.12, 0, 0, 0}, kNoLayer}},
    {"arrow-badge", "Arrow Badge", "Arrows & Pointers", "arrow circle round button",
     90, 90, {{"ellipse", 0, 1, 0, 0}, {"arrow", 0.26, 0, 0, 0}, kNoLayer}},
    {"pointer-pin", "Map Pin", "Arrows & Pointers", "pin map location place here",
     64, 90, {{"pennant", 0, 4, 0, 0}, kNoLayer, kNoLayer}},

    // --- Banners & Ribbons ---
    {"ribbon-plain", "Ribbon", "Banners & Ribbons", "ribbon banner title header",
     260, 70, {{"ribbon", 0, 2, 0, 0}, kNoLayer, kNoLayer}},
    {"ribbon-lined", "Lined Ribbon", "Banners & Ribbons", "ribbon banner rule inner",
     260, 70, {{"ribbon", 0, 2, 0, 0}, {"ribbon", 0.1, 2, 0.55, 1.2}, kNoLayer}},
    {"banner-flat", "Flat Banner", "Banners & Ribbons", "banner bar strip header",
     300, 54, {{"rect", 0, 1, 0, 0}, kNoLayer, kNoLayer}},
    {"banner-two-tone", "Two-Tone Banner", "Banners & Ribbons", "banner bar two colour",
     300, 54, {{"rect", 0, 1, 0, 0}, {"rect", 0.33, 3, 0, 0}, kNoLayer}},
    {"pennant-flag", "Pennant", "Banners & Ribbons", "pennant flag bunting party",
     120, 80, {{"pennant", 0, 4, 0, 0}, kNoLayer, kNoLayer}},
    {"trapezoid-tab", "Tab", "Banners & Ribbons", "tab label heading",
     160, 56, {{"trapezoid", 0, 2, 0, 0}, kNoLayer, kNoLayer}},

    // --- Badges & Flashes ---
    {"seal-badge", "Seal", "Badges & Flashes", "seal badge rosette award guarantee",
     110, 110, {{"seal", 0, 2, 0, 0}, {"ellipse", 0.2, 0, 0, 0}, kNoLayer}},
    {"starburst-flash", "Starburst", "Badges & Flashes", "burst flash star sale new",
     120, 120, {{"starburst", 0, 4, 0, 0}, kNoLayer, kNoLayer}},
    {"star-badge", "Star Badge", "Badges & Flashes", "star badge rating best",
     110, 110, {{"star-5", 0, 4, 0, 0}, kNoLayer, kNoLayer}},
    {"ring-badge", "Ring Badge", "Badges & Flashes", "ring circle badge stamp",
     110, 110, {{"ellipse", 0, 2, 0, 3}, {"ellipse", 0.12, 2, 0.7, 0}, kNoLayer}},
    {"hex-badge", "Hex Badge", "Badges & Flashes", "hexagon badge tile",
     110, 110, {{"hexagon", 0, 3, 0, 0}, {"hexagon", 0.16, 0, 0, 0}, kNoLayer}},
    {"shield-mark", "Shield", "Badges & Flashes", "shield crest emblem trust",
     100, 120, {{"pentagon", 0, 1, 0, 0}, {"pentagon", 0.14, 0, 0, 0}, kNoLayer}},

    // --- Bubbles & Callouts ---
    {"speech-bubble", "Speech Bubble", "Bubbles & Callouts", "speech bubble quote callout say",
     180, 110, {{"speech-bubble", 0, 3, 0.6, 0}, kNoLayer, kNoLayer}},
    {"speech-bubble-outline", "Speech Bubble Outline", "Bubbles & Callouts",
     "speech bubble outline quote", 180, 110,
     {{"speech-bubble", 0, 2, 0, 2}, kNoLayer, kNoLayer}},
    {"thought-cloud", "Thought Cloud", "Bubbles & Callouts", "cloud thought dream idea",
     180, 120, {{"cloud", 0, 3, 0.65, 0}, kNoLayer, kNoLayer}},
    {"flash-callout", "Flash Callout", "Bubbles & Callouts", "lightning flash alert fast",
     90, 130, {{"lightning", 0, 4, 0, 0}, kNoLayer, kNoLayer}},
    {"note-card", "Note", "Bubbles & Callouts", "note card panel aside",
     200, 130, {{"rect", 0, 3, 0.75, 0}, {"rect", 0, 2, 0, 1.5}, kNoLayer}},

    // --- Rules & Dividers ---
    {"rule-plain", "Rule", "Rules & Dividers", "rule line divider separator",
     300, 2, {{"line", 0, 2, 0, 2}, kNoLayer, kNoLayer}},
    {"rule-double", "Double Rule", "Rules & Dividers", "rule double line divider",
     300, 10, {{"line", 0, 2, 0, 2}, {"line", 1, 2, 0, 1}, kNoLayer}},
    {"rule-diamond", "Diamond Divider", "Rules & Dividers", "divider diamond ornament rule",
     300, 20, {{"line", 0.5, 2, 0.4, 1.2}, {"diamond", 0, 2, 0, 0}, kNoLayer}},
    {"rule-thick-thin", "Thick and Thin", "Rules & Dividers", "rule thick thin divider",
     300, 12, {{"rect", 0, 2, 0, 0}, {"line", 1, 2, 0.5, 1}, kNoLayer}},

    // --- Bullets & Marks ---
    {"bullet-disc", "Disc", "Bullets & Marks", "bullet disc dot round list",
     24, 24, {{"ellipse", 0, 2, 0, 0}, kNoLayer, kNoLayer}},
    {"bullet-square", "Square", "Bullets & Marks", "bullet square list",
     24, 24, {{"rect", 0, 2, 0, 0}, kNoLayer, kNoLayer}},
    {"bullet-diamond", "Diamond", "Bullets & Marks", "bullet diamond list",
     24, 24, {{"diamond", 0, 2, 0, 0}, kNoLayer, kNoLayer}},
    {"bullet-check", "Tick", "Bullets & Marks", "tick check done yes bullet",
     26, 26, {{"ellipse", 0, 3, 0, 0}, {"cross", 0.22, 0, 0, 0}, kNoLayer}},
    {"mark-cross", "Cross", "Bullets & Marks", "cross plus add medical",
     40, 40, {{"cross", 0, 4, 0, 0}, kNoLayer, kNoLayer}},
    {"mark-heart", "Heart", "Bullets & Marks", "heart love favourite",
     40, 36, {{"heart", 0, 4, 0, 0}, kNoLayer, kNoLayer}},
};

/** The scheme colour @a slot at @a tint, or paper white for slot 0. */
Ink::Colour layerColour(int slot, double tint)
{
    if (slot <= 0)
        return Ink::Colour::rgb8(255, 255, 255);
    return Ink::Colour::schemeSlot(slot, tint);
}

Doc::PageObject layerObject(const Layer &layer, const QSizeF &box)
{
    Doc::PageObject o;
    const double inset = layer.inset <= 0 ? 0.0 : layer.inset * qMin(box.width(), box.height());
    const QRectF rect = QRectF(QPointF(0, 0), box).adjusted(inset, inset, -inset, -inset);

    const QString shape = QString::fromLatin1(layer.shape);
    if (shape == QLatin1String("rect")) {
        o.type = Doc::ObjectType::Rectangle;
    } else if (shape == QLatin1String("line")) {
        o.type = Doc::ObjectType::Line;
    } else if (shape == QLatin1String("ellipse")) {
        o.type = Doc::ObjectType::Ellipse;
    } else {
        o.type = Doc::ObjectType::SmartShape;
        o.shapeId = shape;
        o.shapeParameters = Doc::Shapes::defaults(shape);
    }

    if (o.type == Doc::ObjectType::Line) {
        // A rule is a horizontal line across the box at the layer's inset,
        // measured in whole points rather than as a fraction: a 1pt second
        // rule 1pt under the first is what "double rule" means.
        const double y = layer.inset;
        o.box = QRectF(0, y, box.width(), 0);
        o.fill = Ink::Fill::none();
        o.line = Ink::Stroke::solid(layerColour(layer.slot, layer.tint),
                                    layer.outline > 0 ? layer.outline : 1.0);
        return o;
    }

    o.box = rect;
    if (layer.outline > 0) {
        o.fill = Ink::Fill::none();
        o.line = Ink::Stroke::solid(layerColour(layer.slot, layer.tint), layer.outline);
    } else {
        o.fill = Ink::Fill::solid(layerColour(layer.slot, layer.tint));
        o.line = Ink::Stroke::none();
    }
    return o;
}

Design graphicDesign(const GraphicRecipe &recipe)
{
    Design design;
    design.box = QSizeF(recipe.w, recipe.h);
    for (const Layer &layer : recipe.layers) {
        if (!layer.shape)
            continue;
        design.add(layerObject(layer, design.box));
    }
    return design;
}

const GraphicRecipe *graphicFor(const QString &slug)
{
    for (const GraphicRecipe &recipe : kGraphics) {
        if (slug == QLatin1String(recipe.key))
            return &recipe;
    }
    return nullptr;
}

// ------------------------------------------------------------- backgrounds
// A background is a page-sized object with a fill. The fills are the texture
// library's — generated, so there is nothing to licence (`pic/Texture.h`) —
// plus the gradient types in scheme colours, which is what makes a background
// follow a theme.

struct GradientRecipe
{
    const char *key;
    const char *name;
    Ink::FillType type;
    int from;
    int to;
    double fromTint;
    double toTint;
};

const GradientRecipe kGradients[] = {
    {"wash-down", "Wash Down", Ink::FillType::Linear, 2, 2, 0.0, 0.85},
    {"wash-across", "Wash Across", Ink::FillType::Linear, 1, 1, 0.0, 0.8},
    {"two-colour", "Two Colour", Ink::FillType::Linear, 1, 3, 0.0, 0.0},
    {"spotlight", "Spotlight", Ink::FillType::Radial, 2, 1, 0.7, 0.0},
    {"corner-glow", "Corner Glow", Ink::FillType::Radial, 4, 2, 0.6, 0.0},
    {"cone", "Cone", Ink::FillType::Conical, 1, 2, 0.0, 0.5},
    {"soft-square", "Soft Square", Ink::FillType::Square, 2, 2, 0.75, 0.1},
    {"ellipse-fade", "Ellipse Fade", Ink::FillType::Ellipse, 3, 1, 0.65, 0.0},
};

/** A4 portrait at 72dpi points — the size a background is authored at. It is
 *  scaled to the page it is dropped on, so the size only sets the aspect
 *  ratio of the swatch. */
constexpr double kBackgroundW = 595.0;
constexpr double kBackgroundH = 842.0;

Design backgroundDesign(const Ink::Fill &fill)
{
    Design design;
    design.box = QSizeF(kBackgroundW, kBackgroundH);
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(0, 0, kBackgroundW, kBackgroundH);
    o.fill = fill;
    o.line = Ink::Stroke::none();
    o.name = QStringLiteral("Background");
    design.add(o);
    return design;
}

// ----------------------------------------------------------- picture frames
/** An empty picture frame of @a shapeId, 160 × 120, with a thin keyline so an
 *  empty one can be seen on the page. */
Design frameDesign(const QString &shapeId)
{
    Design design;
    design.box = QSizeF(160, 120);
    Doc::PageObject o;
    o.type = Doc::ObjectType::Picture;
    o.box = QRectF(0, 0, 160, 120);
    o.fill = Ink::Fill::solid(Ink::Colour::schemeSlot(2, 0.85));
    o.line = Ink::Stroke::solid(Ink::Colour::schemeSlot(2, 0.4), 1.0);
    // The same two cases the Picture Frame tool has (CanvasView::
    // applyFrameShape): twelve of the fourteen are Smart Shapes with their
    // parameters turned, and the arch and the bevel carry their own outline as
    // a crop path so that nothing downstream has a special case.
    if (const Pic::FrameShape *shape = Pic::frameShape(shapeId)) {
        if (!shape->shapeId.isEmpty()) {
            o.shapeId = shape->shapeId;
            o.shapeParameters = Doc::Shapes::defaults(shape->shapeId);
            for (int i = 0; i < shape->parameters.size() && i < o.shapeParameters.size(); ++i)
                o.shapeParameters[i] = shape->parameters.at(i);
        } else {
            const QPainterPath path = Pic::frameShapePath(shapeId, o.box.size());
            if (!path.isEmpty())
                o.clip = Doc::Curve::fromPath(path);
        }
    }
    design.add(o);
    return design;
}

/** A picture frame with the photo border @a borderKey round it. */
Design borderedFrameDesign(const QString &borderKey)
{
    Design design = frameDesign(QStringLiteral("rectangle-frame"));
    if (!design.objects.isEmpty()) {
        Ink::Border border;
        border.name = borderKey;
        border.width = 12;
        design.objects[0].border = border;
    }
    return design;
}

// ------------------------------------------------------------------ pictures
/** The pictures the Pictures category offers from the shared library, newest
 *  folder order, capped so that a 20,000-photograph NAS copy does not become
 *  a 20,000-row model. The browser's Search reaches the whole library through
 *  Insert ▸ Picture ▸ From Library, which is the picker built for it. */
constexpr int kMaxLibraryPictures = 400;

QVector<Item> libraryPictures()
{
    QVector<Item> out;
    const QVector<Pic::Category> categories = Pic::categories();
    for (const Pic::Category &category : categories) {
        for (const QString &path : Pic::picturesIn(category.path)) {
            Item item;
            item.category = Category::Pictures;
            item.key = QStringLiteral("pictures/%1").arg(path);
            item.name = QFileInfo(path).completeBaseName();
            item.pack = category.label.isEmpty() ? QStringLiteral("Your Library")
                                                 : category.label;
            item.keywords = category.label.split(QStringLiteral(" / "), Qt::SkipEmptyParts);
            item.payload = path;
            out.append(item);
            if (out.size() >= kMaxLibraryPictures)
                return out;
        }
    }
    return out;
}

// ------------------------------------------------------------- my designs
QString myDesignsDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/assets");
}

QJsonObject readMyDesigns()
{
    QFile f(myDesignsPath());
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

bool writeMyDesigns(const QJsonObject &root, QString *error)
{
    QDir().mkpath(myDesignsDirectory());
    QSaveFile f(myDesignsPath());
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

/** `name` turned into something that can be part of a key, and unique within
 *  @a taken. */
QString slugFor(const QString &name, const QStringList &taken)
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

/** The designs stored in a JSON object of `key -> {name, design}`, as items
 *  of @a category with the key prefix @a prefix. */
QVector<Item> storedItems(const QJsonObject &root, Category category, const QString &prefix,
                          const QString &pack)
{
    QVector<Item> out;
    QStringList keys = root.keys();
    keys.sort();
    for (const QString &key : keys) {
        const QJsonObject entry = root.value(key).toObject();
        Item item;
        item.category = category;
        item.key = prefix + key;
        item.name = entry.value(QStringLiteral("name")).toString(key);
        item.pack = pack;
        out.append(item);
    }
    return out;
}

// ------------------------------------------------------------- Serif packs
/** Jan's own PagePlus and WebPlus asset packs, where they are on the machine
 *  (`asset/Packs.h`, JAN-532). Three of the seven categories can receive them
 *  — Graphics, Backgrounds and Picture Frames — and on a machine without the
 *  packs every one of these returns nothing, which is what keeps the browser
 *  the same browser with or without Jan's archive. */
QVector<Item> packItems(Category category)
{
    QVector<Item> out;
    for (const Packs::Entry &entry : Packs::items(category)) {
        Item item;
        item.category = category;
        item.key = entry.key;
        item.name = entry.name;
        item.pack = entry.pack;
        item.keywords = entry.keywords;
        out.append(item);
    }
    return out;
}

/** The preset object style called @a name, if there is one. */
std::optional<Doc::ObjectStyle> presetStyle(const QString &name)
{
    for (const Doc::ObjectStyle &style : Doc::presetObjectStyles())
        if (style.name == name)
            return style;
    return std::nullopt;
}

/** True for a key that names an asset in one of Jan's packs rather than one
 *  of the application's own.
 *
 *  The marker has to sit immediately after the category, where `Packs` puts
 *  it, and not merely somewhere in the key: My Designs keys carry a name the
 *  user typed, and a design called "pack: ideas" must not be mistaken for a
 *  Serif asset and sent to a helper that has never heard of it. */
bool isPackItem(const QString &key)
{
    const int slash = key.indexOf(QLatin1Char('/'));
    return slash >= 0 && QStringView(key).mid(slash + 1).startsWith(QLatin1String("pack:"));
}

} // namespace

QVector<Category> categories()
{
    return {Category::Pictures,      Category::Graphics, Category::Backgrounds,
            Category::PictureFrames, Category::Styles,   Category::Pages,
            Category::MyDesigns, Category::BrandKit};
}

bool isUserSupplied(Category category)
{
    switch (category) {
    case Category::Pictures:
    case Category::MyDesigns:
    case Category::BrandKit:
        return true;
    case Category::Graphics:
    case Category::Backgrounds:
    case Category::PictureFrames:
    case Category::Styles:
    case Category::Pages:
        return false;
    }
    return false;
}

QString categoryName(Category category)
{
    switch (category) {
    case Category::Pictures:
        return QStringLiteral("Pictures");
    case Category::Graphics:
        return QStringLiteral("Graphics");
    case Category::Backgrounds:
        return QStringLiteral("Backgrounds");
    case Category::PictureFrames:
        return QStringLiteral("Picture Frames");
    case Category::Styles:
        return QStringLiteral("Styles");
    case Category::Pages:
        return QStringLiteral("Pages");
    case Category::MyDesigns:
        return QStringLiteral("My Designs");
    case Category::BrandKit:
        return QStringLiteral("Brand Kit");
    }
    return {};
}

QString categoryToken(Category category)
{
    switch (category) {
    case Category::Pictures:
        return QStringLiteral("pictures");
    case Category::Graphics:
        return QStringLiteral("graphics");
    case Category::Backgrounds:
        return QStringLiteral("backgrounds");
    case Category::PictureFrames:
        return QStringLiteral("frames");
    case Category::Styles:
        return QStringLiteral("styles");
    case Category::Pages:
        return QStringLiteral("pages");
    case Category::MyDesigns:
        return QStringLiteral("mine");
    case Category::BrandKit:
        return QStringLiteral("brand");
    }
    return {};
}

Category categoryFromToken(const QString &token, bool *ok)
{
    for (Category category : categories()) {
        if (categoryToken(category) == token) {
            if (ok)
                *ok = true;
            return category;
        }
    }
    if (ok)
        *ok = false;
    return Category::Graphics;
}

QVector<Item> items(Category category)
{
    QVector<Item> out;
    switch (category) {
    case Category::Pictures:
        return libraryPictures();

    case Category::Graphics:
        for (const GraphicRecipe &recipe : kGraphics) {
            Item item;
            item.category = category;
            item.key = QStringLiteral("graphics/%1").arg(QLatin1String(recipe.key));
            item.name = QString::fromUtf8(recipe.name);
            item.pack = QString::fromUtf8(recipe.pack);
            item.keywords = QString::fromUtf8(recipe.keywords).split(QLatin1Char(' '));
            out.append(item);
        }
        return out + packItems(category);

    case Category::Backgrounds:
        for (const GradientRecipe &recipe : kGradients) {
            Item item;
            item.category = category;
            item.key = QStringLiteral("backgrounds/gradient-%1").arg(QLatin1String(recipe.key));
            item.name = QString::fromUtf8(recipe.name);
            item.pack = QStringLiteral("Gradients");
            item.keywords = {QStringLiteral("gradient"), QStringLiteral("background"),
                             QStringLiteral("wash")};
            out.append(item);
        }
        for (const Pic::Texture &texture : Pic::fillTextures()) {
            Item item;
            item.category = category;
            item.key = QStringLiteral("backgrounds/texture-%1").arg(texture.key);
            item.name = texture.name;
            item.pack = texture.category;
            item.keywords = {QStringLiteral("texture"), QStringLiteral("background"),
                             texture.category.toLower()};
            item.payload = texture.key;
            out.append(item);
        }
        return out + packItems(category);

    case Category::PictureFrames:
        for (const Pic::FrameShape &shape : Pic::frameShapes()) {
            Item item;
            item.category = category;
            item.key = QStringLiteral("frames/shape-%1").arg(shape.id);
            item.name = shape.label;
            item.pack = QStringLiteral("Frame Shapes");
            item.keywords = {QStringLiteral("frame"), QStringLiteral("picture"),
                             shape.label.toLower()};
            item.payload = shape.id;
            out.append(item);
        }
        for (const Pic::Texture &border : Pic::borderTextures()) {
            Item item;
            item.category = category;
            item.key = QStringLiteral("frames/border-%1").arg(border.key);
            item.name = border.name;
            item.pack = QStringLiteral("Photo Borders");
            item.keywords = {QStringLiteral("border"), QStringLiteral("edge"),
                             QStringLiteral("frame")};
            item.payload = border.key;
            out.append(item);
        }
        return out + packItems(category);

    case Category::Styles:
        for (const Doc::ObjectStyle &style : Doc::presetObjectStyles()) {
            Item item;
            item.category = category;
            item.key = QStringLiteral("styles/%1").arg(style.name);
            item.name = style.name;
            item.pack = style.category;
            item.keywords = {QStringLiteral("style"), style.category.toLower()};
            item.payload = style.name;
            out.append(item);
        }
        return out;

    case Category::Pages:
        // The design templates, offered as pages rather than as publications:
        // parity K's "use several layouts as new pages".
        for (const Template &one : templates()) {
            Item item;
            item.category = category;
            item.key = QStringLiteral("pages/%1").arg(one.id);
            item.name = one.name;
            item.pack = one.kind;
            item.keywords = one.keywords;
            item.payload = one.id;
            out.append(item);
        }
        return out;

    case Category::MyDesigns:
        return myDesigns();

    case Category::BrandKit:
        // Each kit is a pack, so the Pack drop-down chooses between kits:
        // its fonts first, then its logos. A font with no face chosen is left
        // out rather than shown as a cell that does nothing.
        for (const BrandKit &kit : brandKits()) {
            for (BrandFont role : brandFonts()) {
                if (kit.font(role).isEmpty())
                    continue;
                Item item;
                item.category = category;
                item.key = QStringLiteral("brand/%1/font-%2").arg(kit.id, brandFontToken(role));
                item.name = QStringLiteral("%1 — %2").arg(brandFontName(role), kit.font(role));
                item.pack = kit.name;
                item.keywords = {QStringLiteral("font"), QStringLiteral("brand"),
                                 brandFontToken(role), kit.font(role).toLower()};
                item.payload = kit.id;
                out.append(item);
            }
            for (int i = 0; i < kit.logos.size(); ++i) {
                Item item;
                item.category = category;
                item.key = QStringLiteral("brand/%1/logo-%2").arg(kit.id).arg(i);
                item.name = kit.logos.at(i).name.isEmpty() ? QStringLiteral("Logo")
                                                           : kit.logos.at(i).name;
                item.pack = kit.name;
                item.keywords = {QStringLiteral("logo"), QStringLiteral("brand"),
                                 QStringLiteral("mark")};
                item.payload = kit.id;
                out.append(item);
            }
        }
        return out;
    }
    return out;
}

QStringList packs()
{
    QStringList out;
    for (Category category : categories()) {
        for (const Item &item : items(category)) {
            if (!item.pack.isEmpty() && !out.contains(item.pack))
                out.append(item.pack);
        }
    }
    return out;
}

QVector<Item> search(const QString &query)
{
    QVector<Item> out;
    const QStringList words = query.simplified().toLower().split(QLatin1Char(' '),
                                                                 Qt::SkipEmptyParts);
    if (words.isEmpty())
        return out;
    for (Category category : categories()) {
        for (const Item &item : items(category)) {
            const QString haystack =
                (item.name + QLatin1Char(' ') + item.pack + QLatin1Char(' ')
                 + item.keywords.join(QLatin1Char(' ')) + QLatin1Char(' ')
                 + categoryName(item.category))
                    .toLower();
            bool all = true;
            for (const QString &word : words) {
                if (!haystack.contains(word)) {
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

Item item(const QString &key)
{
    const int slash = key.indexOf(QLatin1Char('/'));
    if (slash < 0)
        return {};
    bool ok = false;
    const Category category = categoryFromToken(key.left(slash), &ok);
    if (!ok)
        return {};
    for (const Item &one : items(category)) {
        if (one.key == key)
            return one;
    }
    return {};
}

Design design(const Item &item)
{
    if (item.isNull())
        return {};
    // A pack asset's geometry is in the pack and is read by the helper, so it
    // is answered before the generated recipes rather than inside one of
    // them: it belongs to three of the categories below and none of their
    // switches would be the right place for it.
    if (isPackItem(item.key))
        return Packs::design(Packs::entry(item.key));
    const QString slug = item.key.section(QLatin1Char('/'), 1);

    switch (item.category) {
    case Category::Pictures: {
        Design design;
        // At the picture's own aspect ratio, 200pt on its longer side, so a
        // landscape photograph does not arrive as a square. `probe()` reads
        // the header rather than decoding the file, which is the difference
        // between a grid of forty thumbnails and a gigabyte of pixels.
        QSize pixels;
        QSizeF natural;
        if (!Pic::probe(item.payload, &pixels, &natural) || !natural.isValid()
            || natural.isEmpty())
            natural = QSizeF(4, 3);
        const double s = 200.0 / qMax(natural.width(), natural.height());
        design.box = natural * s;
        Doc::PageObject o;
        o.type = Doc::ObjectType::Picture;
        o.box = QRectF(QPointF(0, 0), design.box);
        o.source = item.payload;
        o.name = item.name;
        o.fill = Ink::Fill::none();
        o.line = Ink::Stroke::none();
        design.add(o);
        return design;
    }

    case Category::Graphics:
        if (const GraphicRecipe *recipe = graphicFor(slug))
            return graphicDesign(*recipe);
        return {};

    case Category::Backgrounds:
        if (slug.startsWith(QLatin1String("gradient-"))) {
            const QString key = slug.mid(9);
            for (const GradientRecipe &recipe : kGradients) {
                if (key != QLatin1String(recipe.key))
                    continue;
                return backgroundDesign(Ink::Fill::gradient(
                    recipe.type, layerColour(recipe.from, recipe.fromTint),
                    layerColour(recipe.to, recipe.toTint)));
            }
            return {};
        }
        if (slug.startsWith(QLatin1String("texture-")))
            return backgroundDesign(Ink::Fill::bitmapFill(item.payload));
        return {};

    case Category::PictureFrames:
        if (slug.startsWith(QLatin1String("shape-")))
            return frameDesign(item.payload);
        if (slug.startsWith(QLatin1String("border-")))
            return borderedFrameDesign(item.payload);
        return {};

    case Category::Styles: {
        // A style has no geometry. Its swatch is the style applied to a
        // rounded rectangle, which is what every styles gallery shows and
        // what makes "Soft Shadow" legible at 72px.
        Design design;
        design.box = QSizeF(120, 90);
        Doc::PageObject o;
        o.type = Doc::ObjectType::Rectangle;
        o.box = QRectF(12, 12, 96, 66);
        o.cornerRadius = 6;
        o.fill = Ink::Fill::solid(Ink::Colour::schemeSlot(2, 0.35));
        o.line = Ink::Stroke::none();
        // The style itself, not just its name: a name on its own is a link
        // nothing resolves on the swatch's scratch page, so all 35 swatches
        // drew this same rectangle (JAN-1019, JAN-1117).
        if (const auto style = presetStyle(item.payload))
            style->applyTo(o);
        o.objectStyle = item.payload;
        design.add(o);
        return design;
    }

    case Category::Pages:
        return templateDesign(item.payload);

    case Category::MyDesigns:
        return myDesign(item.key);

    case Category::BrandKit: {
        const BrandKit kit = brandKit(item.payload);
        const QString what = item.key.section(QLatin1Char('/'), 2);
        if (what.startsWith(QLatin1String("logo-")))
            return brandLogoDesign(kit, what.mid(5).toInt());
        for (BrandFont role : brandFonts()) {
            if (what == QLatin1String("font-") + brandFontToken(role))
                return brandFontDesign(kit, role);
        }
        return {};
    }
    }
    return {};
}

QImage thumbnail(const Item &item, const QSize &size)
{
    if (item.isNull() || size.isEmpty())
        return {};
    // Serif shipped a 100×100 thumbnail beside every pack asset, so the grid
    // is drawn from those rather than by converting 828 object trees to find
    // out what they look like.
    if (isPackItem(item.key))
        return Packs::preview(Packs::entry(item.key), size);
    if (item.category == Category::Pictures) {
        // Decoded small rather than loaded and scaled — the library's own
        // reader, for the reason its note gives: the stock photographs are
        // about 6.7 MB each.
        const QPixmap pixmap = Pic::thumbnail(item.payload,
                                              qMax(size.width(), size.height()));
        return pixmap.isNull() ? QImage() : pixmap.toImage();
    }
    const bool paper = item.category == Category::Pages
        || item.category == Category::Backgrounds;
    // A page layout is shown in its own colours, because those are the point
    // of it; everything else takes the browser's default scheme.
    Ink::Scheme scheme;
    if (item.category == Category::Pages)
        scheme = templateFor(item.payload).scheme;
    return preview(design(item), size, paper, scheme);
}

QStringList placeBackground(Doc::Publication *publication, const Design &one)
{
    if (!publication || one.isEmpty())
        return {};
    const QSizeF page = publication->setup().size();
    QStringList ids;
    if (one.objects.size() == 1 || one.box.isEmpty()) {
        // One object — a picture, a gradient, a texture — is the page:
        // its frame is the page and its own fill or fit covers it.
        Design covering = one;
        covering.objects[0].box = QRectF(QPointF(0, 0), page);
        covering.box = page;
        ids = place(publication, covering, QPointF(0, 0), QSizeF(), false);
    } else {
        // A background of several objects — a Serif pack's pattern laid
        // over its base — is scaled as one, by the factor that covers the
        // page, and centred on it. Sizing only the first object to the
        // page, as this used to, left the pattern at its own square size
        // over an A4 base: cut off down the right and along the bottom,
        // the "assets show only part" of Jan's PAGE-1 (JAN-983).
        const double s = qMax(page.width() / one.box.width(),
                              page.height() / one.box.height());
        const QSizeF size = one.box * s;
        const QPointF at((page.width() - size.width()) / 2,
                         (page.height() - size.height()) / 2);
        ids = place(publication, one, at, size, false);
    }
    publication->reorderObjects(ids, Doc::Publication::Order::Back);
    return ids;
}

QStringList insert(Doc::Publication *publication, const Item &item, const QPointF &at,
                   const QStringList &targets)
{
    if (!publication || item.isNull())
        return {};

    // A brand font clicked with text selected sets that text in it; with
    // nothing selected it makes a new heading, subheading or body text in it,
    // which is what a font in a brand kit is for.
    if (item.category == Category::BrandKit
        && item.key.section(QLatin1Char('/'), 2).startsWith(QLatin1String("font-"))
        && !targets.isEmpty()) {
        const QString token = item.key.section(QLatin1Char('/'), 2).mid(5);
        for (BrandFont role : brandFonts()) {
            if (brandFontToken(role) != token)
                continue;
            const QStringList changed =
                applyBrandFont(publication, brandKit(item.payload), role, targets);
            if (!changed.isEmpty())
                return changed;
        }
        // Nothing selected was text: a new one is made, below.
    }

    if (item.category == Category::Styles) {
        // Applying, not placing. A style with nothing selected is not an
        // insertion and says so by returning nothing, which is what lets the
        // Insert button be disabled for it.
        //
        // As the Styles panel does it: a preset is adopted into the
        // publication the first time it is used, so the link survives a save
        // and Update Style reaches it, and its attributes go onto the objects.
        // Setting the name alone, as this used to, linked the object to a
        // style it never looked like (JAN-1117).
        if (!publication->objectStyle(item.payload)) {
            if (const auto style = presetStyle(item.payload))
                publication->setObjectStyle(*style);
        }
        const Doc::ObjectStyle *style = publication->objectStyle(item.payload);
        QStringList changed;
        for (const QString &id : targets) {
            const Doc::PageObject *existing = publication->object(id);
            if (!existing)
                continue;
            Doc::PageObject o = *existing;
            if (style)
                style->applyTo(o);
            o.objectStyle = item.payload;
            publication->updateObject(o);
            changed.append(id);
        }
        return changed;
    }

    const Design one = design(item);
    if (one.isEmpty())
        return {};

    // A background covers the page rather than landing where the pointer was:
    // that is what a background is, and it goes to the back of the z-order.
    if (item.category == Category::Backgrounds)
        return placeBackground(publication, one);

    // A page layout becomes the page's content, laid out inside its margins.
    if (item.category == Category::Pages) {
        const QRectF margins = publication->setup().marginRect();
        return place(publication, one, margins.topLeft(), margins.size(), false);
    }

    // A picture that is part of an asset shows the whole of itself, however
    // its frame is later stretched (JAN-983, Jan's PAGE-1). A picture's own
    // default is Fill, which crops two edges to fill the frame — right for a
    // photo put into a frame somebody drew, wrong for clip art, a badge or a
    // cut-out, which are whole things. Python's JAN-754 made the same call.
    // A Picture Frame asset is the frame somebody puts a photo in, so it keeps
    // Fill, and My Designs keep whatever their owner saved them with.
    const QStringList ids = place(publication, one, at);
    if (item.category == Category::Graphics || item.category == Category::Pictures) {
        for (const QString &id : ids) {
            const Doc::PageObject *placed = publication->object(id);
            if (!placed || placed->type != Doc::ObjectType::Picture
                || placed->picture.fit != Pic::Fit::ScaleToMaximum)
                continue;
            Doc::PageObject o = *placed;
            o.picture.fit = Pic::Fit::ScaleToMinimum;
            publication->updateObject(o);
        }
    }
    return ids;
}

QVector<Item> myDesigns()
{
    return storedItems(readMyDesigns(), Category::MyDesigns, QStringLiteral("mine/"),
                       QStringLiteral("My Designs"));
}

QString myDesignsPath()
{
    return myDesignsDirectory() + QStringLiteral("/my-designs.json");
}

QString addToMyDesigns(const QString &name, const Design &design, QString *error)
{
    if (design.isEmpty()) {
        if (error)
            *error = QStringLiteral("There is nothing selected to add.");
        return {};
    }
    QJsonObject root = readMyDesigns();
    const QString slug = slugFor(name, root.keys());
    QJsonObject entry;
    entry[QStringLiteral("name")] = name.isEmpty() ? slug : name;
    entry[QStringLiteral("design")] = toJson(design);
    root[slug] = entry;
    if (!writeMyDesigns(root, error))
        return {};
    return QStringLiteral("mine/%1").arg(slug);
}

bool removeFromMyDesigns(const QString &key)
{
    QJsonObject root = readMyDesigns();
    const QString slug = key.section(QLatin1Char('/'), 1);
    if (!root.contains(slug))
        return false;
    root.remove(slug);
    return writeMyDesigns(root, nullptr);
}

Design myDesign(const QString &key)
{
    const QJsonObject root = readMyDesigns();
    const QString slug = key.section(QLatin1Char('/'), 1);
    if (!root.contains(slug))
        return {};
    return fromJson(root.value(slug).toObject().value(QStringLiteral("design")).toObject());
}

QVector<Item> publicationDesigns(const Doc::Publication *publication)
{
    QVector<Item> out;
    if (!publication)
        return out;
    QJsonObject root;
    const QHash<QString, QJsonObject> &designs = publication->designs();
    for (auto it = designs.cbegin(); it != designs.cend(); ++it)
        root[it.key()] = it.value();
    return storedItems(root, Category::MyDesigns, QString(kPublicationPrefix),
                       QStringLiteral("This Publication"));
}

QString addToPublication(Doc::Publication *publication, const QString &name,
                         const Design &design)
{
    if (!publication || design.isEmpty())
        return {};
    const QString slug = slugFor(name, publication->designs().keys());
    QJsonObject entry;
    entry[QStringLiteral("name")] = name.isEmpty() ? slug : name;
    entry[QStringLiteral("design")] = toJson(design);
    publication->setDesign(slug, entry);
    return QString(kPublicationPrefix) + slug;
}

bool isPublicationDesign(const QString &key)
{
    return key.startsWith(kPublicationPrefix);
}

Design design(const Item &item, const Doc::Publication *publication)
{
    if (publication && isPublicationDesign(item.key)) {
        const QString slug = item.key.mid(kPublicationPrefix.size());
        return fromJson(publication->design(slug)
                            .value(QStringLiteral("design"))
                            .toObject());
    }
    return design(item);
}

} // namespace Asset
