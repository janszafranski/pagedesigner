#include "PagcFile.h"

#include "Publication.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTextDocument>

namespace Doc {
namespace PagcFile {

namespace {

// Version 4 from `P9`: a publication carries its own designs and its own
// variables (docs/FORMATS.md §2.8). Version 3 from `P6` is where a colour
// became an object in the space it was authored in rather than an `#rrggbb`
// string (§2.6); version 2 still reads — every colour in one is RGB, which is
// what it was — and version 1, the Python app's, still reads too. Nothing is
// migrated away.
//
// The bump is for the sake of the two new keys and not a change to the old
// ones: a build that reads only version 3 would open a version 4 file, drop
// the designs and the variables it did not know about, and lose them on the
// next save. Refusing the file is the honest outcome, and the version number
// is the only thing that produces it (§2.3).
constexpr int kVersion = 4;
constexpr const char *kAppName = "just a... PAGEdesigner";

/** The Python PAGEdesigner counted in CSS pixels at 96 dpi: an A4 page is
 *  794 × 1123 there. Points are 72 to the inch, so the conversion is exact. */
constexpr double kPixelToPoint = 72.0 / 96.0;

double px(double value)
{
    return value * kPixelToPoint;
}

/** Version 1 stored text as a fragment of HTML, because the app it grew out of
 *  published websites. Our text objects hold text. QTextDocument does the
 *  conversion rather than a regular expression, so entities, `<br>` and nested
 *  markup all come out as the characters they stand for. */
QString htmlToText(const QString &html)
{
    if (html.isEmpty())
        return {};
    if (!html.contains(QLatin1Char('<')))
        return html;
    QTextDocument doc;
    doc.setHtml(html);
    return doc.toPlainText();
}

QColor colourOrNone(const QJsonObject &o, const char *key)
{
    const QString s = o.value(QLatin1String(key)).toString();
    if (s.isEmpty())
        return {}; // version 1 wrote "" for "no fill"
    const QColor c(s);
    return c.isValid() ? c : QColor();
}

/** The version 1 object kinds we model, mapped onto ours. Anything not here is
 *  reported in ReadResult::skipped rather than silently dropped. */
bool mapLegacyType(const QJsonObject &o, ObjectType *out)
{
    const QString t = o.value(QStringLiteral("type")).toString();
    if (t == QLatin1String("text")) {
        *out = ObjectType::TextFrame;
        return true;
    }
    if (t == QLatin1String("artistic")) {
        *out = ObjectType::ArtisticText;
        return true;
    }
    if (t == QLatin1String("line")) {
        *out = ObjectType::Line;
        return true;
    }
    if (t == QLatin1String("picture")) {
        *out = ObjectType::Picture;
        return true;
    }
    if (t == QLatin1String("ellipse")) {
        *out = ObjectType::Ellipse;
        return true;
    }
    if (t == QLatin1String("rect")) {
        *out = ObjectType::Rectangle;
        return true;
    }
    if (t == QLatin1String("shape")) {
        // One version 1 kind covering both; the `shape` field says which.
        *out = o.value(QStringLiteral("shape")).toString() == QLatin1String("ellipse")
            ? ObjectType::Ellipse
            : ObjectType::Rectangle;
        return true;
    }
    return false;
}

Qt::Alignment legacyAlign(const QString &a)
{
    if (a == QLatin1String("center") || a == QLatin1String("centre"))
        return Qt::AlignHCenter;
    if (a == QLatin1String("right"))
        return Qt::AlignRight;
    if (a == QLatin1String("justify"))
        return Qt::AlignJustify;
    return Qt::AlignLeft;
}

PageObject readLegacyObject(const QJsonObject &o, ObjectType type)
{
    PageObject obj;
    obj.id = o.value(QStringLiteral("id")).toString();
    if (obj.id.isEmpty())
        obj.id = newId();
    obj.type = type;
    obj.box = QRectF(px(o.value(QStringLiteral("x")).toDouble()),
                     px(o.value(QStringLiteral("y")).toDouble()),
                     px(o.value(QStringLiteral("w")).toDouble()),
                     px(o.value(QStringLiteral("h")).toDouble()));
    obj.rotation = o.value(QStringLiteral("rot")).toDouble(0.0);
    obj.opacity = o.value(QStringLiteral("opacity")).toDouble(1.0);
    obj.locked = o.value(QStringLiteral("locked")).toBool(false);
    obj.hidden = o.value(QStringLiteral("hidden")).toBool(false);
    // Version 1 is a web document: every colour in it is an `#rrggbb`, which
    // is RGB and is read as RGB. Nothing is invented — see
    // docs/FORMATS.md §2.6.
    obj.fill = Ink::Fill::solidRgb(colourOrNone(o, "fill"));
    obj.cornerRadius = px(o.value(QStringLiteral("radius")).toDouble(0.0));

    // Version 1 always stored a stroke colour and used a zero width to mean
    // "no line", so the width is what decides whether there is one.
    const double strokeW = o.value(QStringLiteral("strokeW")).toDouble(0.0);
    if (type == ObjectType::Line) {
        QColor stroke = colourOrNone(o, "stroke");
        if (!stroke.isValid())
            stroke = QColor(QStringLiteral("#2b3a42"));
        obj.line = Ink::Stroke::solidRgb(stroke, px(strokeW > 0 ? strokeW : 2.0));
    } else if (strokeW > 0) {
        obj.line = Ink::Stroke::solidRgb(colourOrNone(o, "stroke"), px(strokeW));
    } else {
        obj.line = Ink::Stroke::none();
    }

    if (isTextual(type)) {
        obj.text = htmlToText(o.value(QStringLiteral("html")).toString());
        TextStyle s;
        s.family = o.value(QStringLiteral("font")).toString(s.family);
        // A version 1 point size was really a pixel size; converting it is what
        // keeps the text the same physical size on the page.
        s.size = px(o.value(QStringLiteral("size")).toDouble(16.0));
        s.bold = o.value(QStringLiteral("bold")).toBool(false);
        s.italic = o.value(QStringLiteral("italic")).toBool(false);
        s.underline = o.value(QStringLiteral("underline")).toBool(false);
        s.lineHeight = o.value(QStringLiteral("lh")).toDouble(1.5);
        const QColor c = colourOrNone(o, "color");
        if (c.isValid())
            s.colour = Ink::Colour::fromQColor(c);
        s.align = legacyAlign(o.value(QStringLiteral("align")).toString());
        s.inset = px(o.value(QStringLiteral("pad")).toDouble(0.0));
        s.columns = qMax(1, o.value(QStringLiteral("cols")).toInt(1));
        s.columnGap = px(o.value(QStringLiteral("colgap")).toDouble(16.0));
        obj.style = s;
    }

    if (type == ObjectType::Picture) {
        const QString src = o.value(QStringLiteral("src")).toString();
        if (!src.isEmpty()) {
            // Version 1's `src` was either a 12-hex-digit asset key or a path.
            static const QRegularExpression assetKey(QStringLiteral("^[0-9a-f]{12}$"));
            obj.source = assetKey.match(src).hasMatch()
                ? QStringLiteral("asset:") + src
                : src;
        }
    }
    return obj;
}

QVector<PageObject> readLegacyObjects(const QJsonArray &a, QSet<QString> *skipped)
{
    QVector<PageObject> out;
    for (const QJsonValue &v : a) {
        const QJsonObject o = v.toObject();
        ObjectType type = ObjectType::Rectangle;
        if (!mapLegacyType(o, &type)) {
            skipped->insert(o.value(QStringLiteral("type")).toString());
            continue;
        }
        out.append(readLegacyObject(o, type));
    }
    return out;
}

/** Build a version 2 publication object out of a version 1 `site`. */
QJsonObject convertLegacySite(const QJsonObject &site, QStringList *skippedOut)
{
    QSet<QString> skipped;

    const double w = site.value(QStringLiteral("width")).toDouble(794.0);
    const double h = site.value(QStringLiteral("height")).toDouble(1123.0);

    PageSetup setup;
    setup.width = px(w);
    setup.height = px(h);
    // Version 1 had no margins or bleed of its own. A publication with none at
    // all has nothing to lay out against, so it gets the defaults a new one
    // would get — and nothing on the page moves, because margins are guides.
    const PageSetup fresh = PageSetup::a4Portrait();
    setup.marginLeft = setup.marginRight = qMin(fresh.marginLeft, setup.width / 4);
    setup.marginTop = setup.marginBottom = qMin(fresh.marginTop, setup.height / 4);
    setup.bleed = fresh.bleed;

    QJsonObject root;
    root[QStringLiteral("name")] =
        site.value(QStringLiteral("name")).toString(QStringLiteral("Untitled Publication"));
    root[QStringLiteral("unit")] = Units::token(Units::Unit::Millimetres);
    root[QStringLiteral("scale")] = 1.0;
    root[QStringLiteral("page")] = setup.toJson();

    const auto objectArray = [](const QVector<PageObject> &objs) {
        QJsonArray a;
        for (const PageObject &o : objs)
            a.append(o.toJson());
        return a;
    };

    QJsonArray masters;
    for (const QJsonValue &v : site.value(QStringLiteral("masters")).toArray()) {
        const QJsonObject m = v.toObject();
        QJsonObject out;
        out[QStringLiteral("id")] = m.value(QStringLiteral("id")).toString(newId());
        out[QStringLiteral("name")] = m.value(QStringLiteral("name")).toString(
            QStringLiteral("Master A"));
        out[QStringLiteral("objects")] =
            objectArray(readLegacyObjects(m.value(QStringLiteral("objects")).toArray(), &skipped));
        masters.append(out);
    }
    root[QStringLiteral("masters")] = masters;

    QJsonArray pages;
    for (const QJsonValue &v : site.value(QStringLiteral("pages")).toArray()) {
        const QJsonObject p = v.toObject();
        QJsonObject out;
        out[QStringLiteral("id")] = p.value(QStringLiteral("id")).toString(newId());
        // Version 1 called it `title`; a page with none is numbered on load.
        out[QStringLiteral("title")] = p.value(QStringLiteral("title")).toString();
        out[QStringLiteral("master")] = p.value(QStringLiteral("master")).toString();
        out[QStringLiteral("objects")] =
            objectArray(readLegacyObjects(p.value(QStringLiteral("objects")).toArray(), &skipped));
        pages.append(out);
    }
    root[QStringLiteral("pages")] = pages;

    const QJsonObject assets = site.value(QStringLiteral("assets")).toObject();
    if (!assets.isEmpty())
        root[QStringLiteral("assets")] = assets;

    *skippedOut = QStringList(skipped.cbegin(), skipped.cend());
    skippedOut->removeAll(QString());
    skippedOut->sort();
    return root;
}

} // namespace

QString extension()
{
    return QStringLiteral(".pagc");
}

QString nameFilter()
{
    return QStringLiteral("PAGEdesigner publications (*.pagc)");
}

int currentVersion()
{
    return kVersion;
}

ReadResult read(const QString &path, Publication *publication)
{
    ReadResult r;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        r.error = QStringLiteral("%1 could not be opened: %2")
                      .arg(QFileInfo(path).fileName(), f.errorString());
        return r;
    }

    QJsonParseError parse{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parse);
    if (parse.error != QJsonParseError::NoError || !doc.isObject()) {
        r.error = QStringLiteral("%1 is not a PAGEdesigner publication, or it is damaged (%2)")
                      .arg(QFileInfo(path).fileName(), parse.errorString());
        return r;
    }

    const QJsonObject root = doc.object();

    // Versions 2 and up say so outright. Version 1 is recognised by its
    // `site`.
    const QJsonObject format = root.value(QStringLiteral("format")).toObject();
    const int version = format.value(QStringLiteral("version")).toInt(
        root.contains(QStringLiteral("publication")) ? kVersion : 1);

    if (version > kVersion) {
        r.error = QStringLiteral(
                      "%1 was saved by a newer version of PAGEdesigner (format %2; this one "
                      "reads up to %3).")
                      .arg(QFileInfo(path).fileName())
                      .arg(version)
                      .arg(kVersion);
        return r;
    }

    QJsonObject publicationJson;
    if (version >= 2) {
        publicationJson = root.value(QStringLiteral("publication")).toObject();
        if (publicationJson.isEmpty()) {
            r.error = QStringLiteral("%1 has no publication in it.").arg(QFileInfo(path).fileName());
            return r;
        }
    } else {
        const QJsonObject site = root.contains(QStringLiteral("site"))
            ? root.value(QStringLiteral("site")).toObject()
            : root;
        if (site.value(QStringLiteral("pages")).toArray().isEmpty()) {
            r.error = QStringLiteral("%1 is not a PAGEdesigner publication, or it is damaged "
                                     "(it has no pages).")
                          .arg(QFileInfo(path).fileName());
            return r;
        }
        publicationJson = convertLegacySite(site, &r.skipped);
        r.converted = true;
    }

    QString error;
    if (!publication->loadJson(publicationJson, &error)) {
        r.error = QStringLiteral("%1 could not be read: %2")
                      .arg(QFileInfo(path).fileName(), error);
        return r;
    }

    // Not part of the document, so not in `publication`: which Version
    // History its saves are kept under (JAN-1096). A file from before that
    // has none, and is given one the next time it is saved.
    publication->setHistoryId(root.value(QStringLiteral("history")).toString());

    r.ok = true;
    r.version = version;
    return r;
}

bool write(const QString &path, const Publication *publication, QString *error)
{
    QJsonObject format;
    format[QStringLiteral("name")] = QStringLiteral("pagc");
    format[QStringLiteral("version")] = kVersion;

    QJsonObject root;
    root[QStringLiteral("app")] = QLatin1String(kAppName);
    root[QStringLiteral("format")] = format;
    root[QStringLiteral("publication")] = publication->toJson();
    if (!publication->historyId().isEmpty())
        root[QStringLiteral("history")] = publication->historyId();

    // QSaveFile is the atomic write: it builds a temporary beside the target and
    // renames it into place on commit, so an interrupted save leaves the
    // previous publication intact rather than a half-written one.
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = QStringLiteral("%1 could not be written: %2").arg(path, f.errorString());
        return false;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (error)
            *error = QStringLiteral("%1 could not be written: %2").arg(path, f.errorString());
        return false;
    }
    return true;
}

} // namespace PagcFile
} // namespace Doc
