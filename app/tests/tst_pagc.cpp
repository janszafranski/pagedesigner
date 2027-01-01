#include "TestEnvironment.h"
#include "asset/Banner.h"
#include "doc/PagcFile.h"
#include "doc/Publication.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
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
    PAGEDESIGNER_TEST_ENVIRONMENT

private Q_SLOTS:
    void init();
    void writtenFileSaysWhatItIs();
    void aPublicationSurvivesTheRoundTrip();
    void aPageMasterGuideAndLayerSurviveTheFile();
    void speakerNotesSurviveTheFile();
    void everyKindOfObjectSurvivesTheFile_data();
    void everyKindOfObjectSurvivesTheFile();
    void jansCoverOpensAsSeparateObjects();
    void aBannerComesBackAsOneEditableObject();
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

void TestPagc::everyKindOfObjectSurvivesTheFile_data()
{
    QTest::addColumn<int>("type");
    for (int t = int(ObjectType::Rectangle); t <= int(ObjectType::Connector); ++t)
        QTest::newRow(qPrintable(typeToken(ObjectType(t)))) << t;
}

void TestPagc::everyKindOfObjectSurvivesTheFile()
{
    // JAN-1045: Jan's cover — a big "6", a banner picture and a second picture,
    // coloured — came back as what looked like one object. The file says it
    // was saved as separate objects, and this holds every half of that down:
    // save -> reopen keeps every object, its kind, its layer, its place in the
    // stacking order, its colours and line, and its group, for every kind of
    // object PAGEdesigner has.
    QFETCH(int, type);
    const ObjectType kind = ObjectType(type);

    const QString png = path(QStringLiteral("banner.png"));
    {
        QImage banner(120, 32, QImage::Format_RGB32);
        banner.fill(QColor(170, 40, 40));
        QVERIFY(banner.save(png));
    }

    Publication p;
    const QString textLayer = p.currentLayer();

    // The "6": artistic text with a story, coloured, on the first layer.
    const QString six = p.addTextFrame(QRectF(-300, -350, 900, 1300), ObjectType::ArtisticText);
    QVERIFY(!six.isEmpty());
    {
        Text::Story story = *p.story(p.object(six)->storyId);
        story.insert(story.begin(), QStringLiteral("6"));
        Text::CharFormat format;
        format.size = 1322.0;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        p.setStory(story);
        PageObject o = *p.object(six);
        o.fill = Ink::Fill::solid(Ink::Colour::rgb(1.0, 0.948, 0.942));
        p.updateObject(o);
    }

    // Two pictures and the object under test on a second layer.
    const QString pictureLayer = p.addLayer(QStringLiteral("Pictures"));
    p.setCurrentLayer(pictureLayer);
    const QString banner = p.placePicture(QRectF(24, 520, 560, 150), png, false);
    const QString second = p.placePicture(QRectF(-27, 520, 300, 170), png, true);
    QVERIFY(!banner.isEmpty() && !second.isEmpty());
    for (const QString &id : {banner, second}) {
        PageObject o = *p.object(id);
        o.fill = Ink::Fill::solid(Ink::Colour::cmyk(0.0, 0.85, 0.9, 0.2));
        o.line = Ink::Stroke::solid(Ink::Colour::rgb(0.1, 0.12, 0.15), 1.5);
        p.updateObject(o);
    }

    const QRectF box(300, 120, 160, 100);
    QString subject;
    switch (kind) {
    case ObjectType::TextFrame:
    case ObjectType::ArtisticText: {
        subject = p.addTextFrame(box, kind);
        Text::Story story = *p.story(p.object(subject)->storyId);
        story.insert(story.begin(), QStringLiteral("Cover line"));
        p.setStory(story);
        break;
    }
    case ObjectType::Picture:
        subject = p.placePicture(box, png, false);
        break;
    case ObjectType::QrCode: {
        Pic::QrSettings qr;
        qr.content.type = Pic::QrType::PlainText;
        qr.content.fields.insert(Pic::QrContent::fieldsFor(Pic::QrType::PlainText).first(),
                                 QStringLiteral("issue 6"));
        subject = p.addQrCode(box, qr);
        break;
    }
    case ObjectType::Table:
        subject = p.addTable(box, 3, 2);
        QVERIFY(p.setCellText(subject, 0, 0, QStringLiteral("Issue")));
        break;
    case ObjectType::Chart:
        subject = p.addChart(box);
        break;
    case ObjectType::Calendar:
        subject = p.addCalendar(box);
        break;
    case ObjectType::Connector: {
        Content::Connector c;
        c.kind = Content::ConnectorKind::Elbow;
        c.startObject = banner;
        c.startPoint = 0;
        c.endFree = QPointF(500, 400);
        subject = p.addConnector(c);
        break;
    }
    default: {
        PageObject o;
        o.type = kind;
        o.box = box;
        if (kind == ObjectType::SmartShape)
            o.shapeId = QStringLiteral("star");
        else if (kind == ObjectType::Curves)
            o.curve = Curve::polygon(QPolygonF({box.topLeft(), box.topRight(), box.bottomLeft()}));
        else if (kind == ObjectType::Line)
            o.curve = Curve::line(box.topLeft(), box.bottomRight());
        else if (kind == ObjectType::Pdf)
            o.source = path(QStringLiteral("insert.pdf"));
        subject = p.addObject(o);
        break;
    }
    }
    QVERIFY2(!subject.isEmpty(), qPrintable(typeToken(kind)));
    {
        PageObject o = *p.object(subject);
        o.fill = Ink::Fill::solid(Ink::Colour::cmyk(0.65, 0.05, 0.8, 0.1));
        o.line = Ink::Stroke::solid(Ink::Colour::cmyk(0, 0, 0, 1), 2.0);
        p.updateObject(o);
    }
    // The second picture and the subject are grouped; the banner and the 6
    // are not, and must not come back in a group either.
    const QString group = p.groupObjects({second, subject});
    QVERIFY(!group.isEmpty());

    const QVector<PageObject> before = p.objects();
    QVERIFY(before.size() >= 4);

    const QString file = path(QStringLiteral("cover.pagc"));
    QString error;
    QVERIFY2(PagcFile::write(file, &p, &error), qPrintable(error));

    Publication reopened;
    const PagcFile::ReadResult r = PagcFile::read(file, &reopened);
    QVERIFY2(r.ok, qPrintable(r.error));

    const QVector<PageObject> after = reopened.objects();
    QCOMPARE(after.size(), before.size());
    for (int i = 0; i < before.size(); ++i) {
        const PageObject &a = before.at(i);
        const PageObject &b = after.at(i);
        // Same place in the stacking order, same kind, same layer, same group.
        QCOMPARE(b.id, a.id);
        QCOMPARE(typeToken(b.type), typeToken(a.type));
        QCOMPARE(b.layerId, a.layerId);
        QCOMPARE(b.groupId, a.groupId);
        // And everything else the object is, colours and line included.
        QCOMPARE(QJsonDocument(b.toJson()).toJson(), QJsonDocument(a.toJson()).toJson());
    }
    QCOMPARE(reopened.object(six)->layerId, textLayer);
    QCOMPARE(reopened.object(banner)->layerId, pictureLayer);
    QVERIFY(reopened.object(six)->groupId.isEmpty());
    QVERIFY(reopened.object(banner)->groupId.isEmpty());
    QCOMPARE(reopened.object(second)->groupId, group);
    QCOMPARE(reopened.object(subject)->groupId, group);
    QCOMPARE(reopened.object(six)->type, ObjectType::ArtisticText);
    QCOMPARE(reopened.object(banner)->type, ObjectType::Picture);
    QCOMPARE(reopened.object(second)->type, ObjectType::Picture);
    QCOMPARE(reopened.object(subject)->type, kind);
    // The 6 is still editable text, not a picture of one.
    QCOMPARE(reopened.story(reopened.object(six)->storyId)->plainText(), QStringLiteral("6"));

    QCOMPARE(reopened.layers().size(), 2);
    QCOMPARE(reopened.groups().size(), 1);
    QCOMPARE(reopened.objectsInGroup(group).size(), 2);

    // Nothing at all is lost or added: the reopened publication writes out
    // exactly what was read in.
    QCOMPARE(QJsonDocument(reopened.toJson()).toJson(), QJsonDocument(p.toJson()).toJson());
}

void TestPagc::aBannerComesBackAsOneEditableObject()
{
    // JAN-1154: Insert ▸ Banner puts the "just a… CREATORsuite" banner on the
    // page as one group of editable objects. Saved and reopened it is still
    // that — one group, named for what it says, kept in proportion, its
    // background a four-colour fill and its words text — and the words
    // retyped are what come back the next time.
    Publication p;
    const QStringList ids = Asset::insertBanner(
        &p, Asset::bannerPreset(QStringLiteral("creator-suite")), QPointF(36, 36));
    QCOMPARE(ids.size(), 3);

    const auto check = [](const Publication &pub, const QStringList &members,
                          const QString &head, const QString &tail) {
        QCOMPARE(pub.groups().size(), 1);
        const Group &g = pub.groups().first();
        QCOMPARE(g.name, QStringLiteral("Banner — CREATORsuite"));
        QVERIFY(g.keepProportions);
        QCOMPARE(pub.objectsInGroup(g.id), members);
        for (const QString &id : members)
            QCOMPARE(pub.outermostGroup(id), g.id);

        const PageObject *background = pub.object(members.at(0));
        QCOMPARE(background->type, ObjectType::Rectangle);
        QCOMPARE(background->fill.type, Ink::FillType::FourColour);
        QCOMPARE(background->fill.stops.size(), 4);
        QCOMPARE(background->fill.stops.at(0).colour, Ink::Colour::rgb8(38, 42, 50));
        QCOMPARE(background->fill.stops.at(2).colour, Ink::Colour::rgb8(60, 66, 76));

        const PageObject *tagline = pub.object(members.at(1));
        QCOMPARE(tagline->type, ObjectType::ArtisticText);
        QCOMPARE(pub.story(tagline->storyId)->plainText(), QStringLiteral("just a…"));

        const PageObject *name = pub.object(members.at(2));
        QCOMPARE(name->type, ObjectType::ArtisticText);
        const Text::Story *story = pub.story(name->storyId);
        QCOMPARE(story->plainText(), head + tail);
        // The head and the tail are two runs of one text: bold white, then
        // light and tinted.
        const Text::Paragraph &para = story->paragraphs.first();
        QCOMPARE(para.runs.size(), 2);
        QCOMPARE(para.runs.at(0).length, int(head.size()));
        QCOMPARE(para.runs.at(0).format.bold, std::optional<bool>(true));
        QCOMPARE(para.runs.at(0).format.colour, std::optional<Ink::Colour>(
                                                    Ink::Colour::rgb8(255, 255, 255)));
        QCOMPARE(para.runs.at(1).length, int(tail.size()));
        QCOMPARE(para.runs.at(1).format.bold, std::optional<bool>(false));
        QCOMPARE(para.runs.at(1).format.colour, std::optional<Ink::Colour>(
                                                    Ink::Colour::rgb8(176, 182, 192)));
    };
    check(p, ids, QStringLiteral("CREATOR"), QStringLiteral("suite"));

    const QString file = path(QStringLiteral("banner.pagc"));
    QString error;
    QVERIFY2(PagcFile::write(file, &p, &error), qPrintable(error));
    Publication reopened;
    PagcFile::ReadResult r = PagcFile::read(file, &reopened);
    QVERIFY2(r.ok, qPrintable(r.error));
    check(reopened, ids, QStringLiteral("CREATOR"), QStringLiteral("suite"));
    QCOMPARE(QJsonDocument(reopened.toJson()).toJson(), QJsonDocument(p.toJson()).toJson());

    // Retype the head, as Jan would: CREATIVE. The tail keeps its own run.
    {
        Text::Story story = *reopened.story(reopened.object(ids.at(2))->storyId);
        story.replace(Text::Range(story.begin(), story.fromOffset(7)),
                      QStringLiteral("CREATIVE"));
        reopened.setStory(story);
    }
    QVERIFY2(PagcFile::write(file, &reopened, &error), qPrintable(error));
    Publication again;
    r = PagcFile::read(file, &again);
    QVERIFY2(r.ok, qPrintable(r.error));
    check(again, ids, QStringLiteral("CREATIVE"), QStringLiteral("suite"));
}

void TestPagc::jansCoverOpensAsSeparateObjects()
{
    // A copy of the file Jan saved at 19:21 on 26 December (JAN-1045). It
    // opens as the four objects it was saved as — the "6", the banner, the
    // second picture and a rectangle Smart Shape — each one selectable on its own.
    Publication p;
    const PagcFile::ReadResult r =
        PagcFile::read(QStringLiteral(PAGEDESIGNER_FIXTURES "/jans-cover-6.pagc"), &p);
    QVERIFY2(r.ok, qPrintable(r.error));
    const QVector<PageObject> objs = p.objects();
    QCOMPARE(objs.size(), 4);
    QCOMPARE(objs.at(0).type, ObjectType::ArtisticText);
    QCOMPARE(objs.at(1).type, ObjectType::Picture);
    QCOMPARE(objs.at(2).type, ObjectType::Picture);
    QCOMPARE(objs.at(3).type, ObjectType::SmartShape);
    QCOMPARE(objs.at(3).shapeId, QStringLiteral("rectangle"));
    QCOMPARE(p.story(objs.at(0).storyId)->plainText(), QStringLiteral("6"));
    QVERIFY(p.groups().isEmpty());
    for (const PageObject &o : objs) {
        QVERIFY(o.groupId.isEmpty());
        QVERIFY(p.isSelectable(o));
        QCOMPARE(p.outermostGroup(o.id), QString());
    }
}

// A table, a chart and a calendar lay their text out with real fonts, which
// needs a QGuiApplication (offscreen under ctest).
void TestPagc::speakerNotesSurviveTheFile()
{
    // JAN-1089: a page's notes are on disk, line breaks and all; a page with
    // none writes no key, so a file without notes is what it always was.
    Publication p;
    p.addPages(2);
    const QString notes = QStringLiteral("Welcome — thank everyone for coming.\n"
                                         "Mention the Ladywell move: 14 March.\n\n"
                                         "Ask for questions at the end ✓");
    p.setPageNotes(0, notes);
    p.setPageNotes(2, QStringLiteral("Last page"));
    QVERIFY(p.isModified());

    const QString file = path(QStringLiteral("notes.pagc"));
    QString error;
    QVERIFY2(PagcFile::write(file, &p, &error), qPrintable(error));

    QFile raw(file);
    QVERIFY(raw.open(QIODevice::ReadOnly));
    const QJsonArray pages = QJsonDocument::fromJson(raw.readAll())
                                 .object()
                                 .value(QStringLiteral("publication"))
                                 .toObject()
                                 .value(QStringLiteral("pages"))
                                 .toArray();
    QCOMPARE(pages.size(), 3);
    QCOMPARE(pages.at(0).toObject().value(QStringLiteral("notes")).toString(), notes);
    QVERIFY(!pages.at(1).toObject().contains(QStringLiteral("notes")));

    Publication reopened;
    const PagcFile::ReadResult r = PagcFile::read(file, &reopened);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(reopened.pageCount(), 3);
    QCOMPARE(reopened.page(0).notes, notes);
    QCOMPARE(reopened.page(1).notes, QString());
    QCOMPARE(reopened.page(2).notes, QStringLiteral("Last page"));

    // Moving a page takes its notes with it.
    reopened.movePage(0, 2);
    QCOMPARE(reopened.page(2).notes, notes);
}

QTEST_MAIN(TestPagc)
#include "tst_pagc.moc"
