#include "doc/PagcFile.h"
#include "doc/Publication.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

using namespace Doc;

/** `.pagc` — our own format, and the promise that it opens the publications
 *  the Python PAGEdesigner already saved (parity C; docs/FORMATS.md). */
class TestPagc : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init();
    void writtenFileSaysWhatItIs();
    void aPublicationSurvivesTheRoundTrip();
    void aPageMasterGuideAndLayerSurviveTheFile();
    void theWriteIsAtomic();
    void aLegacyFileOpens();
    void aLegacyFileConvertsPixelsToPoints();
    void aLegacyFileReportsWhatItCouldNotPlace();
    void aLegacyFileWithoutTheSiteWrapperOpens();
    void rubbishIsRefusedWithAReason();
    void aNewerFormatIsRefusedRatherThanGuessedAt();

private:
    QTemporaryDir m_dir;
    QString path(const QString &name) const { return m_dir.filePath(name); }
    void writeJson(const QString &name, const QJsonObject &root) const;
};

void TestPagc::init()
{
    QVERIFY(m_dir.isValid());
}

void TestPagc::writeJson(const QString &name, const QJsonObject &root) const
{
    QFile f(m_dir.filePath(name));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(root).toJson());
}

void TestPagc::writtenFileSaysWhatItIs()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString file = path(QStringLiteral("named.pagc"));
    QString error;
    QVERIFY2(PagcFile::write(file, p.data(), &error), qPrintable(error));

    QFile f(file);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    // The application name is first in the file because the MIME magic in
    // packaging/pagedesigner-mime.xml matches on it.
    QCOMPARE(root.value(QStringLiteral("app")).toString(),
             QStringLiteral("just a... PAGEdesigner"));
    QCOMPARE(root.value(QStringLiteral("format")).toObject()
                 .value(QStringLiteral("name")).toString(),
             QStringLiteral("pagc"));
    QCOMPARE(root.value(QStringLiteral("format")).toObject()
                 .value(QStringLiteral("version")).toInt(),
             PagcFile::currentVersion());
    QVERIFY(root.contains(QStringLiteral("publication")));
}

void TestPagc::aPublicationSurvivesTheRoundTrip()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    p->setName(QStringLiteral("Menu"));
    p->setUnit(Units::Unit::Points);
    p->addPage();

    PageObject frame;
    frame.type = ObjectType::TextFrame;
    frame.box = QRectF(42.5, 56.25, 240, 180);
    frame.text = QStringLiteral("Olivish\nSmall plates");
    frame.style.size = 18;
    frame.style.align = Qt::AlignHCenter;
    const QString id = p->addObject(frame);

    const QString file = path(QStringLiteral("menu.pagc"));
    QString error;
    QVERIFY2(PagcFile::write(file, p.data(), &error), qPrintable(error));

    QScopedPointer<Publication> back(new Publication());
    const PagcFile::ReadResult r = PagcFile::read(file, back.data());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.version, PagcFile::currentVersion());
    QVERIFY(!r.converted);

    QCOMPARE(back->name(), QStringLiteral("Menu"));
    QCOMPARE(back->unit(), Units::Unit::Points);
    QCOMPARE(back->pageCount(), 2);
    const PageObject *o = back->object(id);
    QVERIFY(o);
    QCOMPARE(o->box, frame.box);
    QCOMPARE(o->text, frame.text);
    QCOMPARE(o->style.size, 18.0);
    QCOMPARE(o->style.align, Qt::Alignment(Qt::AlignHCenter));
}

void TestPagc::theWriteIsAtomic()
{
    // The previous publication has to survive a failed save, so the write goes
    // to a temporary and is renamed. A save over a path whose directory does
    // not exist must fail without touching anything.
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString good = path(QStringLiteral("keepme.pagc"));
    QString error;
    QVERIFY(PagcFile::write(good, p.data(), &error));
    const qint64 size = QFileInfo(good).size();
    QVERIFY(size > 0);

    QVERIFY(!PagcFile::write(path(QStringLiteral("nope/deeper/x.pagc")), p.data(), &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(QFileInfo(good).size(), size);

    // And the save leaves no temporary behind.
    const QDir dir(m_dir.path());
    for (const QString &name : dir.entryList(QDir::Files))
        QVERIFY2(!name.endsWith(QStringLiteral(".tmp")), qPrintable(name));
}

/** A file in the shape the Python PAGEdesigner wrote: `app`/`version`/`site`,
 *  geometry in 96-dpi pixels, text as HTML, a web document model underneath. */
static QJsonObject legacyFile()
{
    QJsonObject master;
    master[QStringLiteral("id")] = QStringLiteral("m1");
    master[QStringLiteral("name")] = QStringLiteral("Master A");
    master[QStringLiteral("objects")] = QJsonArray();

    QJsonObject text;
    text[QStringLiteral("id")] = QStringLiteral("o1");
    text[QStringLiteral("type")] = QStringLiteral("text");
    text[QStringLiteral("x")] = 96;   // one inch
    text[QStringLiteral("y")] = 192;  // two inches
    text[QStringLiteral("w")] = 320;
    text[QStringLiteral("h")] = 120;
    text[QStringLiteral("rot")] = 0;
    text[QStringLiteral("html")] = QStringLiteral("<p>First line</p><p>Second &amp; last</p>");
    text[QStringLiteral("font")] = QStringLiteral("Noto Sans");
    text[QStringLiteral("size")] = 16;
    text[QStringLiteral("color")] = QStringLiteral("#2b2b2b");
    text[QStringLiteral("align")] = QStringLiteral("center");
    text[QStringLiteral("lh")] = 1.5;
    text[QStringLiteral("pad")] = 8;
    text[QStringLiteral("fill")] = QString();   // "" means no fill
    text[QStringLiteral("stroke")] = QStringLiteral("#333333");
    text[QStringLiteral("strokeW")] = 0;        // zero width means no line
    text[QStringLiteral("cols")] = 2;
    text[QStringLiteral("colgap")] = 16;

    QJsonObject shape;
    shape[QStringLiteral("id")] = QStringLiteral("o2");
    shape[QStringLiteral("type")] = QStringLiteral("shape");
    shape[QStringLiteral("shape")] = QStringLiteral("ellipse");
    shape[QStringLiteral("x")] = 0;
    shape[QStringLiteral("y")] = 0;
    shape[QStringLiteral("w")] = 192;
    shape[QStringLiteral("h")] = 96;
    shape[QStringLiteral("fill")] = QStringLiteral("#9fc3d6");
    shape[QStringLiteral("stroke")] = QStringLiteral("#2b3a42");
    shape[QStringLiteral("strokeW")] = 2;

    QJsonObject picture;
    picture[QStringLiteral("id")] = QStringLiteral("o3");
    picture[QStringLiteral("type")] = QStringLiteral("picture");
    picture[QStringLiteral("x")] = 10;
    picture[QStringLiteral("y")] = 10;
    picture[QStringLiteral("w")] = 100;
    picture[QStringLiteral("h")] = 100;
    picture[QStringLiteral("src")] = QStringLiteral("0123456789ab");

    QJsonObject web;
    web[QStringLiteral("id")] = QStringLiteral("o4");
    web[QStringLiteral("type")] = QStringLiteral("youtube");
    web[QStringLiteral("x")] = 0;
    web[QStringLiteral("y")] = 0;
    web[QStringLiteral("w")] = 560;
    web[QStringLiteral("h")] = 315;

    QJsonObject page;
    page[QStringLiteral("id")] = QStringLiteral("p1");
    page[QStringLiteral("title")] = QStringLiteral("Home");
    page[QStringLiteral("file")] = QStringLiteral("index.html");
    page[QStringLiteral("master")] = QStringLiteral("m1");
    page[QStringLiteral("objects")] = QJsonArray({text, shape, picture, web});

    QJsonObject assets;
    assets[QStringLiteral("0123456789ab")] = QStringLiteral("data:image/png;base64,AAAA");

    QJsonObject site;
    site[QStringLiteral("name")] = QStringLiteral("Legacy Publication");
    site[QStringLiteral("width")] = 794;    // A4 in 96-dpi pixels
    site[QStringLiteral("height")] = 1123;
    site[QStringLiteral("masters")] = QJsonArray({master});
    site[QStringLiteral("pages")] = QJsonArray({page});
    site[QStringLiteral("assets")] = assets;

    QJsonObject root;
    root[QStringLiteral("app")] = QStringLiteral("just a... PAGEdesigner");
    root[QStringLiteral("version")] = QStringLiteral("1.49-00");
    root[QStringLiteral("site")] = site;
    return root;
}

void TestPagc::aLegacyFileOpens()
{
    writeJson(QStringLiteral("legacy.pagc"), legacyFile());

    QScopedPointer<Publication> p(new Publication());
    const PagcFile::ReadResult r = PagcFile::read(path(QStringLiteral("legacy.pagc")), p.data());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.version, 1);
    // Converted, so saving goes somewhere the user chose rather than silently
    // rewriting the old file in the new format.
    QVERIFY(r.converted);

    QCOMPARE(p->name(), QStringLiteral("Legacy Publication"));
    QCOMPARE(p->pageCount(), 1);
    QCOMPARE(p->page(0).title, QStringLiteral("Home"));

    const PageObject *text = p->object(QStringLiteral("o1"));
    QVERIFY(text);
    QCOMPARE(text->type, ObjectType::TextFrame);
    // The HTML became text, entities and paragraph breaks and all.
    QCOMPARE(text->text, QStringLiteral("First line\nSecond & last"));
    QCOMPARE(text->style.align, Qt::Alignment(Qt::AlignHCenter));
    QCOMPARE(text->style.columns, 2);
    QCOMPARE(text->style.family, QStringLiteral("Noto Sans"));
    // "" meant no fill, and a zero stroke width meant no line.
    QVERIFY(text->fill.isNone());
    QVERIFY(text->line.isNone());

    const PageObject *shape = p->object(QStringLiteral("o2"));
    QVERIFY(shape);
    QCOMPARE(shape->type, ObjectType::Ellipse);
    // A version 1 colour is an `#rrggbb`, so it reads as RGB and nothing is
    // invented for it (docs/FORMATS.md §2.6).
    QCOMPARE(shape->fill.colour().space, Ink::Space::Rgb);
    QCOMPARE(shape->fill.colour().rgbApproximation(), QColor(QStringLiteral("#9fc3d6")));
    QCOMPARE(shape->line.colour().rgbApproximation(), QColor(QStringLiteral("#2b3a42")));
    QVERIFY(shape->line.width > 0);

    // An asset key became an `asset:` source, and the asset came with it, so
    // the picture is still there rather than an empty frame.
    const PageObject *picture = p->object(QStringLiteral("o3"));
    QVERIFY(picture);
    QCOMPARE(picture->type, ObjectType::Picture);
    QCOMPARE(picture->source, QStringLiteral("asset:0123456789ab"));
    QCOMPARE(p->asset(QStringLiteral("0123456789ab")),
             QStringLiteral("data:image/png;base64,AAAA"));
}

void TestPagc::aLegacyFileConvertsPixelsToPoints()
{
    writeJson(QStringLiteral("units.pagc"), legacyFile());
    QScopedPointer<Publication> p(new Publication());
    QVERIFY(PagcFile::read(path(QStringLiteral("units.pagc")), p.data()).ok);

    // 794 × 1123 pixels at 96 dpi is A4 — the page keeps its physical size.
    QVERIFY(qAbs(p->setup().width - 595.5) < 0.6);
    QVERIFY(qAbs(p->setup().height - 842.25) < 0.6);

    // An object at 96, 192 pixels is at one inch, two inches — 72, 144 points.
    const PageObject *text = p->object(QStringLiteral("o1"));
    QVERIFY(text);
    QCOMPARE(text->box.x(), 72.0);
    QCOMPARE(text->box.y(), 144.0);
    QCOMPARE(text->box.width(), 240.0);
    // A 16-pixel font is a 12-point font, which is the same size on paper.
    QCOMPARE(text->style.size, 12.0);
    QCOMPARE(text->style.inset, 6.0);
}

void TestPagc::aLegacyFileReportsWhatItCouldNotPlace()
{
    writeJson(QStringLiteral("web.pagc"), legacyFile());
    QScopedPointer<Publication> p(new Publication());
    const PagcFile::ReadResult r = PagcFile::read(path(QStringLiteral("web.pagc")), p.data());
    QVERIFY(r.ok);
    // The web objects the Python app inherited from WEBcreator have no place in
    // a press sheet (docs/CARRY-OVER.md §3) — but the user is told, rather than
    // left to notice that something has gone.
    QCOMPARE(r.skipped, QStringList({QStringLiteral("youtube")}));
    QVERIFY(p->object(QStringLiteral("o4")) == nullptr);
    QCOMPARE(p->objects().size(), 3);
}

void TestPagc::aLegacyFileWithoutTheSiteWrapperOpens()
{
    // `load_path` in the Python app reads `data.get('site', data)`, so a file
    // that is the site itself is valid. Ours reads the same two shapes.
    const QJsonObject site = legacyFile().value(QStringLiteral("site")).toObject();
    writeJson(QStringLiteral("bare.pagc"), site);

    QScopedPointer<Publication> p(new Publication());
    const PagcFile::ReadResult r = PagcFile::read(path(QStringLiteral("bare.pagc")), p.data());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.version, 1);
    QCOMPARE(p->pageCount(), 1);
}

void TestPagc::rubbishIsRefusedWithAReason()
{
    QFile f(path(QStringLiteral("rubbish.pagc")));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("this is not JSON at all");
    f.close();

    QScopedPointer<Publication> p(new Publication());
    const PagcFile::ReadResult r = PagcFile::read(path(QStringLiteral("rubbish.pagc")), p.data());
    QVERIFY(!r.ok);
    QVERIFY(r.error.contains(QStringLiteral("rubbish.pagc")));

    // A missing file, likewise — and both say which file.
    const PagcFile::ReadResult gone =
        PagcFile::read(path(QStringLiteral("nothere.pagc")), p.data());
    QVERIFY(!gone.ok);
    QVERIFY(gone.error.contains(QStringLiteral("nothere.pagc")));

    // Valid JSON with no pages in it is not a publication.
    writeJson(QStringLiteral("empty.pagc"), QJsonObject{{QStringLiteral("hello"), 1}});
    const PagcFile::ReadResult empty =
        PagcFile::read(path(QStringLiteral("empty.pagc")), p.data());
    QVERIFY(!empty.ok);
}

void TestPagc::aNewerFormatIsRefusedRatherThanGuessedAt()
{
    QJsonObject format;
    format[QStringLiteral("name")] = QStringLiteral("pagc");
    format[QStringLiteral("version")] = PagcFile::currentVersion() + 7;
    QJsonObject root;
    root[QStringLiteral("app")] = QStringLiteral("just a... PAGEdesigner");
    root[QStringLiteral("format")] = format;
    root[QStringLiteral("publication")] = QJsonObject();
    writeJson(QStringLiteral("future.pagc"), root);

    QScopedPointer<Publication> p(new Publication());
    const PagcFile::ReadResult r = PagcFile::read(path(QStringLiteral("future.pagc")), p.data());
    QVERIFY(!r.ok);
    // Half-reading a file from a newer version loses the half it did not
    // understand on the next save, so it is refused instead.
    QVERIFY(r.error.contains(QStringLiteral("newer")));
}

void TestPagc::aPageMasterGuideAndLayerSurviveTheFile()
{
    // The round trip through the *file*, not just through the JSON: a page's
    // guides, its layers, the master it is on, the section it starts and the
    // imposition the publication is set up for all have to be on disk.
    Publication p;
    PageSetup setup = p.setup();
    const Impose::Stock *card = Impose::stock(QStringLiteral("card-a5-side"));
    QVERIFY(card);
    setup.applyStock(*card);
    setup.columns = 3;
    setup.columnGutter = 12;
    p.setSetup(setup);
    p.addPages(3);

    const QString opener = p.addMaster(QStringLiteral("Opener"));
    p.assignMaster({1}, opener);
    p.setEditingMaster(opener);
    PageObject folio;
    folio.type = ObjectType::ArtisticText;
    folio.field = Field::PageNumber;
    folio.box = QRectF(40, 700, 60, 16);
    p.addObject(folio);
    p.addGuide(Qt::Horizontal, 690);
    p.setEditingMaster(QString());

    p.setCurrentPageIndex(2);
    const QString layer = p.addLayer(QStringLiteral("Notes"));
    p.setLayerVisible(layer, false);
    const QString guide = p.addGuide(Qt::Vertical, 72);
    p.setGuideSticky(guide, true);
    PageObject note;
    note.type = ObjectType::Rectangle;
    note.box = QRectF(72, 100, 40, 40);
    note.stuckTo = {guide};
    const QString noteId = p.addObject(note);

    Section section;
    section.start = true;
    section.continueNumbering = false;
    section.startNumber = 1;
    section.style = NumberStyle::RomanLower;
    p.setPageSection(2, section);

    const QString file = path(QStringLiteral("pages.pagc"));
    QString error;
    QVERIFY2(PagcFile::write(file, &p, &error), qPrintable(error));

    Publication reopened;
    const PagcFile::ReadResult r = PagcFile::read(file, &reopened);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.version, PagcFile::currentVersion());
    QVERIFY(!r.converted);

    QCOMPARE(reopened.pageCount(), 4);
    QCOMPARE(reopened.setup().stockId, QStringLiteral("card-a5-side"));
    QCOMPARE(reopened.setup().imposition, Impose::Mode::SideFoldBooklet);
    QCOMPARE(reopened.setup().columns, 3);
    QCOMPARE(reopened.setup().columnGutter, 12.0);

    QCOMPARE(reopened.masters().size(), 2);
    QCOMPARE(reopened.master(opener)->name, QStringLiteral("Opener"));
    QCOMPARE(reopened.master(opener)->objects.size(), 1);
    QCOMPARE(reopened.master(opener)->objects.first().field, Field::PageNumber);
    QCOMPARE(reopened.master(opener)->guides.size(), 1);
    QCOMPARE(reopened.masterForPage(1)->id, opener);

    reopened.setCurrentPageIndex(2);
    QCOMPARE(reopened.layers().size(), 2);
    QVERIFY(reopened.layer(layer) != nullptr);
    QVERIFY(!reopened.layer(layer)->visible);
    QCOMPARE(reopened.guides().size(), 1);
    QVERIFY(reopened.guides().first().sticky);
    QCOMPARE(reopened.object(noteId)->stuckTo.size(), 1);
    QCOMPARE(reopened.pageNumberText(2), QStringLiteral("i"));

    // And the imposition the reopened publication produces is the same one.
    QCOMPARE(reopened.imposition().sheets.at(0).pages(), QVector<int>({3, 0}));
}

QTEST_APPLESS_MAIN(TestPagc)
#include "tst_pagc.moc"
