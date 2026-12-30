// bookgen — the pictures and the catalogue for the printed book (JAN-1019).
//
// The book is the User Guide followed by a resource section showing every
// template, theme, graphic, background, frame, gallery design and style the
// application ships. Those are *generated* designs (`asset/Assets.h`), so
// there is no folder of artwork to page through: the only way to show them is
// to draw them, and the only honest way to draw them is with the renderer
// the application itself uses — `Asset::preview()` over `Render::thumbnail()`.
//
// So, like guidegen, this links `pagedesigner-core` and asks the application.
// It writes one PNG per design and a `catalogue.json` naming each one, and
// `tools/bookgen/book.py` lays the book out from that. Everything a person
// *owns* — their Pictures library, My Designs, Serif's packs and templates —
// is left out, because a book sold to other people cannot carry it.
//
//   bookgen <outdir>
#include "app/Build.h"
#include "app/Fonts.h"
#include "asset/Assets.h"
#include "asset/Gallery.h"
#include "asset/HowTo.h"
#include "asset/Templates.h"
#include "colour/Scheme.h"
#include "doc/Publication.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

namespace {

QString slugOf(const QString &key)
{
    QString s;
    for (const QChar c : key.section(QLatin1Char('/'), 1).toLower()) {
        if (c.isLetterOrNumber())
            s.append(c);
        else if (!s.endsWith(QLatin1Char('-')))
            s.append(QLatin1Char('-'));
    }
    while (s.endsWith(QLatin1Char('-')))
        s.chop(1);
    return s.isEmpty() ? QStringLiteral("design") : s;
}

QString hex(const Ink::Colour &c)
{
    return c.rgbApproximation().name();
}

QJsonArray schemeJson(const Ink::Scheme &scheme)
{
    QJsonArray out;
    for (int i = 1; i <= Ink::Scheme::Slots; ++i)
        out.append(hex(scheme.colourFor(i)));
    return out;
}

/** A box of @a longSide on its longer edge, at @a aspect (w/h). The sizes
 *  asked for below are what puts each picture at 300 pixels to the inch or
 *  more where `book.py` prints it, which is the least Lulu accepts. */
QSize boxFor(double aspect, int longSide)
{
    if (aspect >= 1.0)
        return QSize(longSide, qMax(1, int(longSide / aspect)));
    return QSize(qMax(1, int(longSide * aspect)), longSide);
}

bool save(const QImage &image, const QString &path, int *failed)
{
    if (image.isNull() || !image.save(path, "PNG")) {
        QTextStream(stderr) << "could not write " << path << '\n';
        ++*failed;
        return false;
    }
    return true;
}

bool isPackKey(const QString &key)
{
    const int slash = key.indexOf(QLatin1Char('/'));
    return slash >= 0 && QStringView(key).mid(slash + 1).startsWith(QLatin1String("pack:"));
}

} // namespace

int main(int argc, char *argv[])
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner"));

    const QStringList args = app.arguments();
    if (args.size() < 2) {
        QTextStream(stderr) << "bookgen <outdir>\n";
        return 2;
    }
    const QDir out(args.at(1));
    for (const char *sub : {".", "templates", "themes", "assets", "gallery"}) {
        if (!out.mkpath(QLatin1String(sub))) {
            QTextStream(stderr) << "could not make " << out.filePath(QLatin1String(sub)) << '\n';
            return 1;
        }
    }

    // The bundled faces, so a template set in one of them is drawn in it.
    const int fonts = App::Fonts::loadBundled();
    int failed = 0;
    QJsonObject catalogue;
    catalogue[QStringLiteral("version")] = QStringLiteral(PAGEDESIGNER_VERSION);

    // --- design templates, each in its own colours -----------------------
    QJsonArray templates;
    for (const Asset::Template &t : Asset::templates()) {
        const double aspect = t.page.width() / t.page.height();
        const QImage image = Asset::preview(Asset::templateDesign(t.id), boxFor(aspect, 1000),
                                            /*paper=*/true, t.scheme);
        const QString file = QStringLiteral("templates/%1.png").arg(t.id);
        save(image, out.filePath(file), &failed);
        QJsonObject o;
        o[QStringLiteral("id")] = t.id;
        o[QStringLiteral("name")] = t.name;
        o[QStringLiteral("family")] = t.family;
        o[QStringLiteral("kind")] = t.kind;
        o[QStringLiteral("keywords")] = QJsonArray::fromStringList(t.keywords);
        o[QStringLiteral("widthMm")] = qRound(t.page.width() * 25.4 / 72.0);
        o[QStringLiteral("heightMm")] = qRound(t.page.height() * 25.4 / 72.0);
        o[QStringLiteral("scheme")] = schemeJson(t.scheme);
        o[QStringLiteral("image")] = file;
        templates.append(o);
    }
    catalogue[QStringLiteral("templates")] = templates;

    // --- themes: the scheme, the pairing, and one layout drawn in it -------
    QJsonArray themes;
    for (const Asset::Theme &theme : Asset::themes()) {
        const Asset::Template sample = Asset::templateFor(QStringLiteral("poster-event"));
        const double aspect = sample.page.width() / sample.page.height();
        const QImage image = Asset::preview(Asset::templateDesign(sample.id), boxFor(aspect, 1000),
                                            /*paper=*/true, theme.scheme);
        const QString file = QStringLiteral("themes/%1.png").arg(theme.id);
        save(image, out.filePath(file), &failed);
        QJsonObject o;
        o[QStringLiteral("id")] = theme.id;
        o[QStringLiteral("name")] = theme.name;
        o[QStringLiteral("heading")] = theme.headingFamily;
        o[QStringLiteral("body")] = theme.bodyFamily;
        o[QStringLiteral("scheme")] = schemeJson(theme.scheme);
        o[QStringLiteral("image")] = file;
        themes.append(o);
    }
    catalogue[QStringLiteral("themes")] = themes;

    // --- the Asset Browser: what the application itself draws -------------
    QJsonArray assets;
    for (Asset::Category category : Asset::categories()) {
        if (Asset::isUserSupplied(category))
            continue;
        const QString token = Asset::categoryToken(category);
        out.mkpath(QStringLiteral("assets/%1").arg(token));
        for (const Asset::Item &item : Asset::items(category)) {
            if (isPackKey(item.key))
                continue;
            // Pages are the templates again, already drawn above.
            if (category == Asset::Category::Pages)
                continue;
            const Asset::Design design = Asset::design(item);
            double aspect = 1.0;
            if (!design.box.isEmpty())
                aspect = design.box.width() / design.box.height();
            // Rules are 300×2: give a very wide design a usable height.
            aspect = qBound(0.5, aspect, 3.0);
            const QImage image = Asset::thumbnail(item, boxFor(aspect, 720));
            const QString file = QStringLiteral("assets/%1/%2.png").arg(token, slugOf(item.key));
            save(image, out.filePath(file), &failed);
            QJsonObject o;
            o[QStringLiteral("key")] = item.key;
            o[QStringLiteral("name")] = item.name;
            o[QStringLiteral("category")] = Asset::categoryName(category);
            o[QStringLiteral("pack")] = item.pack;
            o[QStringLiteral("keywords")] = QJsonArray::fromStringList(item.keywords);
            o[QStringLiteral("image")] = file;
            assets.append(o);
        }
    }
    catalogue[QStringLiteral("assets")] = assets;

    // --- the Gallery ------------------------------------------------------
    QJsonArray gallery;
    for (Asset::GalleryCategory category : Asset::galleryCategories()) {
        if (Asset::isUserSupplied(category))
            continue;
        const QString token = Asset::galleryCategoryToken(category);
        out.mkpath(QStringLiteral("gallery/%1").arg(token));
        for (const Asset::GalleryItem &item : Asset::galleryItems(category)) {
            const Asset::Design design = Asset::galleryDesign(item);
            double aspect = 1.0;
            if (!design.box.isEmpty())
                aspect = design.box.width() / design.box.height();
            aspect = qBound(0.5, aspect, 3.0);
            const QImage image = Asset::galleryThumbnail(item, boxFor(aspect, 720));
            const QString file = QStringLiteral("gallery/%1/%2.png").arg(token, slugOf(item.key));
            save(image, out.filePath(file), &failed);
            QJsonObject o;
            o[QStringLiteral("key")] = item.key;
            o[QStringLiteral("name")] = item.name;
            o[QStringLiteral("category")] = Asset::galleryCategoryName(category);
            o[QStringLiteral("keywords")] = QJsonArray::fromStringList(item.keywords);
            o[QStringLiteral("image")] = file;
            gallery.append(o);
        }
    }
    catalogue[QStringLiteral("gallery")] = gallery;

    // --- How To, with the pictures each step has ---------------------------
    QJsonArray howto;
    for (const Asset::HowToTopic &topic : Asset::howToTopics()) {
        QJsonObject o;
        o[QStringLiteral("id")] = topic.id;
        o[QStringLiteral("group")] = topic.group;
        o[QStringLiteral("title")] = topic.title;
        o[QStringLiteral("action")] = topic.action;
        o[QStringLiteral("steps")] = QJsonArray::fromStringList(topic.steps);
        o[QStringLiteral("keywords")] = QJsonArray::fromStringList(topic.keywords);
        QJsonArray shots;
        for (const Asset::HowToShot &shot : topic.shots) {
            QJsonObject s;
            s[QStringLiteral("key")] = shot.key;
            s[QStringLiteral("step")] = shot.step;
            s[QStringLiteral("target")] = shot.target;
            shots.append(s);
        }
        o[QStringLiteral("shots")] = shots;
        howto.append(o);
    }
    catalogue[QStringLiteral("howto")] = howto;

    // --- Insert ▸ Picture Grid's layouts (JAN-1083) -------------------------
    // The dialog's own list: the plain grid it opens on, then the collages.
    // Each cell is where `pictureGridRects` puts it in a 4:3 box at the
    // dialog's own 6 pt gap, as fractions of the box, so the book draws the
    // arrangement the application would make and not its own idea of one.
    QJsonArray pictureGrids;
    {
        QVector<Doc::PictureGridLayout> layouts{Doc::uniformPictureGrid(2, 2)};
        layouts += Doc::pictureGridCollages();
        const QRectF box(0, 0, 288, 216);
        for (const Doc::PictureGridLayout &layout : layouts) {
            Doc::PictureGrid grid;
            grid.columns = layout.columns;
            grid.rows = layout.rows;
            grid.gap = 6;
            QJsonArray cells;
            for (const QRectF &r : Doc::pictureGridRects(box, grid, layout.cells)) {
                cells.append(QJsonArray{r.x() / box.width(), r.y() / box.height(),
                                        r.width() / box.width(), r.height() / box.height()});
            }
            QJsonObject o;
            o[QStringLiteral("id")] = layout.id;
            o[QStringLiteral("name")] = layout.name;
            o[QStringLiteral("pictures")] = layout.cells.size();
            o[QStringLiteral("cells")] = cells;
            pictureGrids.append(o);
        }
    }
    catalogue[QStringLiteral("pictureGrids")] = pictureGrids;

    // --- the bundled typefaces, as the application knows them ---------------
    catalogue[QStringLiteral("fontFiles")] = fonts;
    catalogue[QStringLiteral("fontFamilies")] = QJsonArray::fromStringList(App::Fonts::bundledFamilies());

    // --- the preset schemes on their own ------------------------------------
    QJsonArray schemes;
    for (const Ink::Scheme &scheme : Ink::presetSchemes()) {
        QJsonObject o;
        o[QStringLiteral("id")] = scheme.id;
        o[QStringLiteral("name")] = scheme.name;
        o[QStringLiteral("scheme")] = schemeJson(scheme);
        schemes.append(o);
    }
    catalogue[QStringLiteral("schemes")] = schemes;

    QFile f(out.filePath(QStringLiteral("catalogue.json")));
    if (!f.open(QIODevice::WriteOnly)) {
        QTextStream(stderr) << "could not write " << f.fileName() << '\n';
        return 1;
    }
    f.write(QJsonDocument(catalogue).toJson(QJsonDocument::Indented));
    QTextStream(stdout) << templates.size() << " templates, " << themes.size() << " themes, "
                        << assets.size() << " assets, " << gallery.size() << " gallery designs, "
                        << howto.size() << " How To topics, " << pictureGrids.size()
                        << " picture grid layouts, " << fonts << " font files -> "
                        << out.absolutePath() << '\n';
    return failed ? 1 : 0;
}
