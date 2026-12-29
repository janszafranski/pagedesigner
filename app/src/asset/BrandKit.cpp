#include "BrandKit.h"

#include "../pic/ImageStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace Asset {

namespace {

/** The store's format, and an exported kit's. One number for both, because an
 *  exported kit is one entry of the store written on its own. */
constexpr int kVersion = 1;
const QLatin1String kKind("pagedesigner-brand-kit");

bool writeJson(const QString &path, const QJsonObject &root, QString *error)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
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

QJsonObject readJson(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return {};
    }
    QJsonParseError parse;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parse);
    if (!doc.isObject()) {
        if (error)
            *error = parse.errorString();
        return {};
    }
    return doc.object();
}

/** What `brandKits()` last read, and from what. Saving clears it, so a save
 *  inside the file system's timestamp resolution is still seen. */
struct Cache
{
    QString path;
    QDateTime stamp;
    qint64 size = -1;
    QVector<BrandKit> kits;
} s_cache;

} // namespace

// ------------------------------------------------------------------ logos

QJsonObject BrandLogo::toJson() const
{
    return {{QStringLiteral("name"), name}, {QStringLiteral("data"), dataUri}};
}

BrandLogo BrandLogo::fromJson(const QJsonObject &o)
{
    return {o.value(QStringLiteral("name")).toString(),
            o.value(QStringLiteral("data")).toString()};
}

bool BrandLogo::operator==(const BrandLogo &o) const
{
    return name == o.name && dataUri == o.dataUri;
}

BrandLogo logoFromFile(const QString &path, QString *error, int longestSide)
{
    Pic::Bits bits = Pic::read(path, 1, QSize(longestSide, longestSide));
    if (bits.isNull()) {
        if (error)
            *error = bits.error.isEmpty() ? QStringLiteral("That picture could not be read.")
                                          : bits.error;
        return {};
    }
    // A raster logo bigger than the cap is kept at the cap: a kit holds a
    // mark for a letterhead, not a print master, and it is read whole every
    // time the Swatches panel asks what kits there are.
    QImage image = bits.image;
    if (qMax(image.width(), image.height()) > longestSide)
        image = image.scaled(longestSide, longestSide, Qt::KeepAspectRatio,
                             Qt::SmoothTransformation);
    return {QFileInfo(path).completeBaseName(), Pic::toDataUri(image)};
}

// ------------------------------------------------------------------ fonts

QVector<BrandFont> brandFonts()
{
    return {BrandFont::Heading, BrandFont::Subheading, BrandFont::Body};
}

QString brandFontName(BrandFont role)
{
    switch (role) {
    case BrandFont::Heading:
        return QStringLiteral("Heading");
    case BrandFont::Subheading:
        return QStringLiteral("Subheading");
    case BrandFont::Body:
        return QStringLiteral("Body");
    }
    return {};
}

QString brandFontToken(BrandFont role)
{
    return brandFontName(role).toLower();
}

double brandFontSize(BrandFont role)
{
    switch (role) {
    case BrandFont::Heading:
        return 36;
    case BrandFont::Subheading:
        return 24;
    case BrandFont::Body:
        return 12;
    }
    return 12;
}

// ------------------------------------------------------------------- kits

QString BrandKit::font(BrandFont role) const
{
    switch (role) {
    case BrandFont::Heading:
        return headingFont;
    case BrandFont::Subheading:
        return subheadingFont;
    case BrandFont::Body:
        return bodyFont;
    }
    return {};
}

void BrandKit::setFont(BrandFont role, const QString &family)
{
    switch (role) {
    case BrandFont::Heading:
        headingFont = family;
        break;
    case BrandFont::Subheading:
        subheadingFont = family;
        break;
    case BrandFont::Body:
        bodyFont = family;
        break;
    }
}

Ink::Palette BrandKit::palette() const
{
    Ink::Palette out(QStringLiteral("brand:") + id, name, false);
    for (const Ink::Swatch &s : colours)
        out.add(s);
    return out;
}

QJsonObject BrandKit::toJson() const
{
    QJsonArray swatches;
    for (const Ink::Swatch &s : colours)
        swatches.append(s.toJson());
    QJsonObject fonts;
    for (BrandFont role : brandFonts()) {
        if (!font(role).isEmpty())
            fonts[brandFontToken(role)] = font(role);
    }
    QJsonArray marks;
    for (const BrandLogo &logo : logos)
        marks.append(logo.toJson());
    return {{QStringLiteral("id"), id},
            {QStringLiteral("name"), name},
            {QStringLiteral("colours"), swatches},
            {QStringLiteral("fonts"), fonts},
            {QStringLiteral("logos"), marks}};
}

BrandKit BrandKit::fromJson(const QJsonObject &o)
{
    BrandKit kit;
    kit.id = o.value(QStringLiteral("id")).toString();
    kit.name = o.value(QStringLiteral("name")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("colours")).toArray()) {
        Ink::Swatch s = Ink::Swatch::fromJson(v.toObject());
        // Never global: a global swatch is a reference by name into the
        // publication's own palette, and a kit's colour is not in it. What
        // the Swatches panel applies is the colour itself.
        s.global = false;
        if (!s.name.isEmpty())
            kit.colours.append(s);
    }
    const QJsonObject fonts = o.value(QStringLiteral("fonts")).toObject();
    for (BrandFont role : brandFonts())
        kit.setFont(role, fonts.value(brandFontToken(role)).toString());
    for (const QJsonValue &v : o.value(QStringLiteral("logos")).toArray()) {
        const BrandLogo logo = BrandLogo::fromJson(v.toObject());
        if (logo.dataUri.startsWith(QLatin1String("data:")))
            kit.logos.append(logo);
    }
    return kit;
}

bool BrandKit::operator==(const BrandKit &o) const
{
    return id == o.id && name == o.name && colours == o.colours && headingFont == o.headingFont
        && subheadingFont == o.subheadingFont && bodyFont == o.bodyFont && logos == o.logos;
}

// ------------------------------------------------------------------ store

QString brandKitsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/assets/brand-kits.json");
}

QVector<BrandKit> brandKits()
{
    // Asked on every refresh of the Swatches and Assets panels, and the file
    // carries its logos, so it is parsed again only when it has changed —
    // which is also what lets a kit saved in one window reach the next.
    QString &cachedPath = s_cache.path;
    QDateTime &cachedStamp = s_cache.stamp;
    qint64 &cachedSize = s_cache.size;
    QVector<BrandKit> &cached = s_cache.kits;
    const QString path = brandKitsPath();
    const QFileInfo info(path);
    if (!info.exists())
        return {};
    if (path == cachedPath && info.lastModified() == cachedStamp && info.size() == cachedSize)
        return cached;

    QVector<BrandKit> out;
    const QJsonObject root = readJson(path, nullptr);
    for (const QJsonValue &v : root.value(QStringLiteral("kits")).toArray()) {
        const BrandKit kit = BrandKit::fromJson(v.toObject());
        if (!kit.isNull())
            out.append(kit);
    }
    cachedPath = path;
    cachedStamp = info.lastModified();
    cachedSize = info.size();
    cached = out;
    return out;
}

BrandKit brandKit(const QString &id)
{
    for (const BrandKit &kit : brandKits()) {
        if (kit.id == id)
            return kit;
    }
    return {};
}

QString newBrandKitId(const QString &name, const QVector<BrandKit> &kits)
{
    QString base = name.toLower();
    base.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("-"));
    base = base.section(QLatin1Char('-'), 0, -1, QString::SectionSkipEmpty);
    if (base.isEmpty())
        base = QStringLiteral("kit");
    const auto taken = [&kits](const QString &id) {
        for (const BrandKit &kit : kits) {
            if (kit.id == id)
                return true;
        }
        return false;
    };
    QString id = base;
    for (int n = 2; taken(id); ++n)
        id = QStringLiteral("%1-%2").arg(base).arg(n);
    return id;
}

bool saveBrandKits(const QVector<BrandKit> &kits, QString *error)
{
    QVector<BrandKit> stored;
    QJsonArray array;
    for (BrandKit kit : kits) {
        if (kit.id.isEmpty())
            kit.id = newBrandKitId(kit.name, stored);
        stored.append(kit);
        array.append(kit.toJson());
    }
    s_cache = Cache();
    return writeJson(brandKitsPath(),
                     {{QStringLiteral("version"), kVersion}, {QStringLiteral("kits"), array}},
                     error);
}

// --------------------------------------------------------- export, import

QString brandKitSuffix()
{
    return QStringLiteral("pagebrand");
}

bool exportBrandKit(const BrandKit &kit, const QString &path, QString *error)
{
    return writeJson(path,
                     {{QStringLiteral("kind"), kKind},
                      {QStringLiteral("version"), kVersion},
                      {QStringLiteral("kit"), kit.toJson()}},
                     error);
}

BrandKit readBrandKitFile(const QString &path, QString *error)
{
    QString why;
    const QJsonObject root = readJson(path, &why);
    if (root.value(QStringLiteral("kind")).toString() != kKind) {
        if (error)
            *error = why.isEmpty() ? QStringLiteral("That file is not a PAGEdesigner brand kit.")
                                   : why;
        return {};
    }
    if (root.value(QStringLiteral("version")).toInt() > kVersion) {
        if (error)
            *error = QStringLiteral("That brand kit was made by a newer PAGEdesigner.");
        return {};
    }
    BrandKit kit = BrandKit::fromJson(root.value(QStringLiteral("kit")).toObject());
    if (kit.name.isEmpty())
        kit.name = QFileInfo(path).completeBaseName();
    return kit;
}

BrandKit importBrandKit(const QString &path, QString *error)
{
    BrandKit kit = readBrandKitFile(path, error);
    if (kit.name.isEmpty())
        return {};
    QVector<BrandKit> kits = brandKits();
    kit.id = newBrandKitId(kit.id.isEmpty() ? kit.name : kit.id, kits);
    kits.append(kit);
    if (!saveBrandKits(kits, error))
        return {};
    return kit;
}

// ---------------------------------------------------------- on the page

Design brandLogoDesign(const BrandKit &kit, int index)
{
    if (index < 0 || index >= kit.logos.size())
        return {};
    const BrandLogo &logo = kit.logos.at(index);
    const Pic::Bits bits = Pic::readDataUri(logo.dataUri);
    QSizeF natural = bits.natural;
    if (!natural.isValid() || natural.isEmpty())
        natural = QSizeF(4, 3);
    const double s = 200.0 / qMax(natural.width(), natural.height());
    Design design;
    design.box = natural * s;
    Doc::PageObject o;
    o.type = Doc::ObjectType::Picture;
    o.box = QRectF(QPointF(0, 0), design.box);
    // A `data:` source is what `place()` embeds into the publication, so the
    // logo travels with the file and not with this machine's kit.
    o.source = logo.dataUri;
    o.name = logo.name;
    o.fill = Ink::Fill::none();
    o.line = Ink::Stroke::none();
    // A logo is a whole thing: shown entire, never cropped to its frame.
    o.picture.fit = Pic::Fit::ScaleToMinimum;
    design.add(o);
    return design;
}

Design brandFontDesign(const BrandKit &kit, BrandFont role)
{
    const QString family = kit.font(role);
    if (family.isEmpty())
        return {};
    const double size = brandFontSize(role);
    Design design;
    design.box = QSizeF(size * 8, size * 1.6);
    Doc::PageObject o;
    o.type = Doc::ObjectType::ArtisticText;
    o.box = QRectF(QPointF(0, 0), design.box);
    o.name = brandFontName(role);
    Words words;
    words.text = role == BrandFont::Body ? QStringLiteral("Body text") : brandFontName(role);
    words.character.family = family;
    words.character.size = size;
    words.character.bold = role == BrandFont::Heading;
    design.add(o, words);
    return design;
}

QStringList applyBrandFont(Doc::Publication *publication, const BrandKit &kit, BrandFont role,
                           const QStringList &targets)
{
    const QString family = kit.font(role);
    if (!publication || family.isEmpty())
        return {};
    const QStringList stories = publication->storiesOfTextObjects(targets);
    Text::CharFormat format;
    format.family = family;
    if (stories.isEmpty() || publication->applyCharFormatToStories(stories, format) == 0)
        return {};
    QStringList changed;
    for (const QString &id : targets) {
        const Doc::PageObject *o = publication->object(id);
        if (o && stories.contains(publication->storyIdForFrame(id)))
            changed.append(id);
    }
    return changed;
}

} // namespace Asset
