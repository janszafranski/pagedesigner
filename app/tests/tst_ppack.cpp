#include "SerifCorpus.h"
#include "TestEnvironment.h"

#include "asset/Assets.h"
#include "asset/Design.h"
#include "asset/Packs.h"
#include "doc/Publication.h"
#include "out/Zip.h"
#include "pic/ImageStore.h"
#include "doc/UndoStack.h"
#include "ui/AssetPanels.h"
#include "ui/PanelCensus.h"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QProcessEnvironment>
#include <QScopeGuard>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>

using namespace Asset;

/** Serif `.ppack`/`.wpack` asset packs, read into designs (JAN-532).
 *
 *  **The packs this is really for are Jan's and are not in this repository**,
 *  and `tools/wpack-read.py` says why there is no test over them: "the only
 *  corpus is Jan's own archive, so a test over it would pass on his machine
 *  and fail everywhere else — the fault JAN-261 exists to stop".
 *
 *  So most of this suite reads packs it **builds itself**. A `.ppack` is a Zip
 *  of SerifXML and this application can write both, which means the whole
 *  chain — the helper, the object translation, the category, the language
 *  lookup, the embedding of a pack's bitmaps into a publication — is tested on
 *  every machine, with no Serif artwork anywhere near the repository.
 *
 *  Two things still have to be here and cannot be faked: `serif-linux`, which
 *  holds the container reader, and Jan's archive, which the last two tests
 *  measure. A run without the reader **fails in `initTestCase()`** rather than
 *  skipping twelve cases and reporting a pass; a run without the archive skips
 *  its two cases and says so out loud. `SerifCorpus.h` has the measurement
 *  behind that split and `PAGEDESIGNER_ALLOW_SKIPPED_CORPUS`, which is how a
 *  machine with neither says so.
 */
class TestPpack : public QObject
{
    Q_OBJECT

    PAGEDESIGNER_TEST_ENVIRONMENT

private Q_SLOTS:
    void initTestCase();
    void cleanup();

    void theHelperShipsWithTheApplication();
    void aPackBecomesACatalogue();
    void anAssetBecomesEditableCurves();
    void aFramesDesignMakesRoomForItsBorder();
    void aWebPackIsNotOffered();
    void aPacksBitmapIsEmbeddedWhenPlaced();
    void theBrowserOffersThePackItems();
    void theGuideDoesNotCountTheArchive();
    void aPreviewIsKeptUntilItIsForgotten();
    void theCatalogueIsKeptBetweenRuns();
    void thePackIsNotTouched();
    void jansOwnPacksRead();
    void theGridIsDrawnFromSerifsOwnThumbnails();
    void browseAddsAPackThatThenGoesOnThePage();

private:
    /** A `.ppack` of @a parts under the scratch directory, named @a fileName.
     *  Returns its path. */
    QString writePack(const QString &fileName, const QVector<Out::Zip::Entry> &parts);
    /** The parts a one-graphic pack needs, with @a englishName as the
     *  pack's name and `de-DE` written first — which is the order Serif's own
     *  packs use and the reason `serif.packtags` exists. */
    QVector<Out::Zip::Entry> triangleParts(const QString &englishName,
                                           const QString &classList);
    /** A one-background pack whose asset is a `BitmapObject` over a real PNG. */
    QVector<Out::Zip::Entry> bitmapParts();
    /** A one-frame pack: a `PictureObject` wearing a nine-slice decoration. */
    QVector<Out::Zip::Entry> frameParts();
    static QByteArray utf16(const QString &text);
    static QByteArray pngBytes();

    QTemporaryDir m_dir;
    bool m_haveReader = false;
    /** Jan's `pageplus-x8` disc directory, or empty: the artwork the last two
     *  tests count. Resolved once, because `$HOME` is not where it is under a
     *  harness that rewrites `$HOME` (JAN-838). */
    QString m_discs;
};

QByteArray TestPpack::utf16(const QString &text)
{
    // `Class.List` is UTF-16LE with no BOM, which is what `is_web()` decodes.
    QByteArray out;
    for (const QChar c : text) {
        out.append(char(c.unicode() & 0xFF));
        out.append(char(c.unicode() >> 8));
    }
    return out;
}

QByteArray TestPpack::pngBytes()
{
    QImage image(8, 8, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QByteArray out;
    QBuffer buffer(&out);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return out;
}

QString TestPpack::writePack(const QString &fileName, const QVector<Out::Zip::Entry> &parts)
{
    const QString path = m_dir.filePath(fileName);
    QString error;
    if (!Out::Zip::writeFile(path, parts, &error)) {
        qWarning("could not write %s: %s", qPrintable(path), qPrintable(error));
        return {};
    }
    return path;
}

QVector<Out::Zip::Entry> TestPpack::triangleParts(const QString &englishName,
                                                  const QString &classList)
{
    // Geometry is in thousandths of a point, so 72000 is one inch. A closed
    // triangle, filled black, with its first point repeated as its last —
    // which is how Serif closes a curve and the case the reader has to spot.
    const QByteArray document =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<SerifXML version=\"1.0\" _class=\"AssetPack\" SavedIn=\"PagePlus 16.0.0.15\" "
        "PackGuid=\"{0e5e0000-0000-4000-8000-000000000001}\">"
        "<Name>"
        "<name lang=\"de-DE\">Deutscher Name</name>"
        "<name lang=\"en-GB\">" + englishName.toUtf8() + "</name>"
        "</Name></SerifXML>";

    const QByteArray asset =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<SerifXML version=\"1.0\"><_item Guid=\"{0e5e0000-0000-4000-8000-00000000000a}\">"
        "<Tags>"
        "<tag lang=\"de-DE\">Dreieck;Schwarz;</tag>"
        "<tag lang=\"en-GB\">Triangle;Black;</tag>"
        "</Tags>"
        "<Preview _ref=\"3\"/>"
        "<Objects><_item _class=\"DrawObjectRefWrapper\">"
        "<DrawObject _class=\"SMetaFileObject\" BBox=\"0,0,72000,72000\" Scale=\"1,1\" "
        "Size=\"72000,72000\"><Resource _ref=\"24\"/></DrawObject>"
        "</_item></Objects></_item></SerifXML>";

    const QByteArray summary =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<SerifXML version=\"1.0\"><pp-graphics class_list=\"\">"
        "<_item Guid=\"{0e5e0000-0000-4000-8000-00000000000a}\">"
        "<Preview _class=\"CLtBitmap\" _id=\"3\">"
        "<image Image=\"_bin_images\\00000000.png\" Width=\"8\" Height=\"8\"/>"
        "</Preview></_item></pp-graphics></SerifXML>";

    const QByteArray resources =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<SerifXML version=\"1.0\">"
        "<_object _id=\"24\" _class=\"SMetaFileResource\">"
        "<Metafile _class=\"SMetaFile\" Bounds=\"0,0,72000,72000\"><Records>"
        "<_item _class=\"SMRPolyCurve\" FillMode=\"1\">"
        "<Pen _class=\"CGDIPen\"><fill _class=\"CFillNone\"/>"
        "<linestyle _class=\"CLineStyleNone\" width=\"0\"/></Pen>"
        "<Brush _class=\"CGDIBrush\"><fill _class=\"CFillSolid\">"
        "<colour _class=\"CRGBColour\" rgb=\"0\"/></fill></Brush>"
        "<Curve><_item _class=\"S2DCurve\" "
        "points=\"_arr_p:4:0,0;72000,0;36000,72000;0,0\" "
        "types=\"_arr_W:4:16;16;16;16\"/></Curve>"
        "</_item></Records></Metafile></_object></SerifXML>";

    return {
        {QStringLiteral("document.xml"), document, false},
        {QStringLiteral("Class.List"), utf16(classList), false},
        {QStringLiteral("summary.xml"), summary, false},
        {QStringLiteral("pp-graphics/1.xml"), asset, false},
        {QStringLiteral("resources.xml"), resources, false},
        {QStringLiteral("images/00000000.png"), pngBytes(), false},
    };
}

QVector<Out::Zip::Entry> TestPpack::bitmapParts()
{
    const QByteArray document =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<SerifXML version=\"1.0\" _class=\"AssetPack\" SavedIn=\"PagePlus 16.0.0.15\">"
        "<Name><name lang=\"en-GB\">PAGEdesigner Test Wash</name></Name></SerifXML>";

    const QByteArray asset =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<SerifXML version=\"1.0\"><_item Guid=\"{0e5e0000-0000-4000-8000-00000000000b}\">"
        "<Tags><tag lang=\"en-GB\">Wash;Blue;</tag></Tags>"
        "<Preview _ref=\"3\"/>"
        "<Objects><_item _class=\"DrawObjectRefWrapper\">"
        "<DrawObject _class=\"BitmapObject\" BBox=\"0,0,144000,72000\" "
        "Size=\"144000,72000\"><BitmapResource _ref=\"16\"/></DrawObject>"
        "</_item></Objects></_item></SerifXML>";

    const QByteArray summary =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<SerifXML version=\"1.0\"><pp-backgrounds class_list=\"\">"
        "<_item Guid=\"{0e5e0000-0000-4000-8000-00000000000b}\">"
        "<Preview _class=\"CLtBitmap\" _id=\"3\">"
        "<image Image=\"_bin_images\\00000000.png\" Width=\"8\" Height=\"8\"/>"
        "</Preview></_item></pp-backgrounds></SerifXML>";

    const QByteArray resources =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<SerifXML version=\"1.0\">"
        "<_object _id=\"16\" _class=\"BitmapResource\" Data=\"_bin_images\\00000000.png\" "
        "OriginalSize=\"8,8\"/></SerifXML>";

    return {
        {QStringLiteral("document.xml"), document, false},
        {QStringLiteral("Class.List"), utf16(QStringLiteral("BitmapObject;BitmapResource")),
         false},
        {QStringLiteral("summary.xml"), summary, false},
        {QStringLiteral("pp-backgrounds/1.xml"), asset, false},
        {QStringLiteral("resources.xml"), resources, false},
        {QStringLiteral("images/00000000.png"), pngBytes(), false},
    };
}

QVector<Out::Zip::Entry> TestPpack::frameParts()
{
    const QByteArray document =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<SerifXML version=\"1.0\" _class=\"AssetPack\" SavedIn=\"PagePlus 16.0.0.15\">"
        "<Name><name lang=\"en-GB\">PAGEdesigner Test Frames</name></Name></SerifXML>";

    // The aperture is `PathBBox` — 72 × 36 points — and the decoration's
    // `weight` is 18. `BorderFlags` 1039 is what every PagePlus frame carries:
    // all four edges on, in the low nibble.
    const QByteArray asset =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<SerifXML version=\"1.0\"><_item Guid=\"{0e5e0000-0000-4000-8000-00000000000c}\">"
        "<Tags><tag lang=\"en-GB\">Frame;Plain;</tag></Tags>"
        "<Preview _ref=\"3\"/>"
        "<Objects><_item _class=\"DrawObjectRefWrapper\">"
        "<DrawObject _class=\"PictureObject\" BBox=\"-9000,-9000,81000,45000\" "
        "PathBBox=\"0,0,72000,36000\" IsFrameObject=\"1\">"
        "<FrontDecoration _class=\"DecorationObject\" BorderFlags=\"1039\" "
        "weight=\"18000\" displayName=\"Test: Plain\">"
        "<PSPBitmapResource _ref=\"16\"/></FrontDecoration>"
        "</DrawObject></_item></Objects></_item></SerifXML>";

    const QByteArray summary =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<SerifXML version=\"1.0\"><pp-frames class_list=\"\">"
        "<_item Guid=\"{0e5e0000-0000-4000-8000-00000000000c}\">"
        "<Preview _class=\"CLtBitmap\" _id=\"3\">"
        "<image Image=\"_bin_images\\00000000.png\" Width=\"8\" Height=\"8\"/>"
        "</Preview></_item></pp-frames></SerifXML>";

    const QByteArray resources =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<SerifXML version=\"1.0\">"
        "<_object _id=\"16\" _class=\"PSPBitmapResource\" Data=\"_bin_images\\00000000.png\" "
        "OriginalSize=\"24,24\" EdgeWidthsValid=\"1\" EdgeWidths=\"_arr_W:4:8;8;8;8\" "
        "GridWidth=\"3\" GridHeight=\"3\"/></SerifXML>";

    QImage nine(24, 24, QImage::Format_ARGB32);
    nine.fill(Qt::blue);
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    nine.save(&buffer, "PNG");

    return {
        {QStringLiteral("document.xml"), document, false},
        {QStringLiteral("Class.List"),
         utf16(QStringLiteral("DecorationObject;PSPBitmapResource;PictureObject")), false},
        {QStringLiteral("summary.xml"), summary, false},
        {QStringLiteral("pp-frames/1.xml"), asset, false},
        {QStringLiteral("resources.xml"), resources, false},
        {QStringLiteral("images/00000000.png"), png, false},
    };
}

void TestPpack::initTestCase()
{
    QVERIFY(m_dir.isValid());
    // Only the packs this test writes, so an archive on the machine running it
    // cannot change what these assertions see.
    qputenv("PAGEDESIGNER_SERIF_PACKS", m_dir.path().toUtf8());
    // And the catalogue `Packs::entries()` keeps between runs goes in here
    // too, rather than in the cache directory of whoever is running the test.
    qputenv("XDG_CACHE_HOME", m_dir.filePath(QStringLiteral("cache")).toUtf8());
    // And what Browse remembers is kept in the application's settings, which
    // for this binary are a file in here rather than anybody's own.
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                       m_dir.filePath(QStringLiteral("settings")));

    // The container reader. Without it the helper can say nothing about any
    // pack, synthetic or Jan's, so not one reading test can run.
    const QString reader = SerifCorpus::rootHolding(SerifCorpus::readerRoots(),
                                                    {QStringLiteral("serif/serifxml.py")});
    m_haveReader = !reader.isEmpty();
    SerifCorpus::useReader(reader);
    const QString discs = SerifCorpus::filePath(SerifCorpus::archiveRoots(),
                                                QStringLiteral("installers/pageplus-x8-disc"));
    if (QFileInfo(discs).isDir())
        m_discs = discs;

    // And the guard (JAN-838): twelve of the thirteen cases in this file need
    // the reader, and two of those twelve need the discs as well. Without the
    // reader this suite is three cases and a pass, which is not a measurement
    // of anything, so that is a failure here rather than twelve quiet skips.
    QStringList required;
    QStringList announced;
    if (!m_haveReader)
        required << QStringLiteral(
            "a serif-linux checkout with serif/serifxml.py, which reads the containers — "
            "without it the helper can say nothing about any pack, including the ones this "
            "test writes itself (12 cases)");
    if (m_discs.isEmpty())
        announced << QStringLiteral(
            "installers/pageplus-x8-disc under Jan's archive, which is where the 600-odd "
            "assets JAN-505 measured and the thumbnails JAN-245 reads are (2 cases)");
    const QByteArray verdict = SerifCorpus::verdict("tst_ppack", required, announced);
    QVERIFY2(verdict.isEmpty(), verdict.constData());
}

void TestPpack::cleanup()
{
    // Every case writes its own packs into one directory, so the directory is
    // emptied between them — a leftover pack is another case's library, and
    // the one that asserts a web pack is *not* offered would pass on the
    // previous case's artwork. The catalogue is cached against the directory
    // rather than against its contents, so it is forgotten with them.
    QDir dir(m_dir.path());
    for (const QString &name : dir.entryList(QDir::Files))
        QVERIFY(dir.remove(name));
    Packs::forget();
}

void TestPpack::theHelperShipsWithTheApplication()
{
    // Part of the build and of the install, so this needs neither the reader
    // nor the archive and does not skip.
    const QString helper = Packs::helperPath();
    QVERIFY2(!helper.isEmpty(),
             "ppack-read.py was not found beside the binary or in the source tree");
    QVERIFY(QFileInfo(helper).isFile());

    QProcess process;
    process.start(QStringLiteral("python3"), {helper, QStringLiteral("--help")});
    QVERIFY(process.waitForFinished(30000));
    QCOMPARE(process.exitCode(), 0);
    QVERIFY(QString::fromUtf8(process.readAllStandardOutput())
                .contains(QStringLiteral("ppack")));
}

void TestPpack::aPackBecomesACatalogue()
{
    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");
    QVERIFY(!writePack(QStringLiteral("Shapes.ppack"),
                       triangleParts(QStringLiteral("PAGEdesigner Test Shapes"),
                                     QStringLiteral("S2DCurve;SMRPolyCurve;SMetaFile")))
                 .isEmpty());

    const QVector<Packs::Entry> graphics = Packs::items(Category::Graphics);
    QCOMPARE(graphics.size(), 1);
    const Packs::Entry &entry = graphics.first();

    // The pack's name in Jan's language and not the German one that is first
    // in document order — the whole of what `serif.packtags` is for.
    QCOMPARE(entry.pack, QStringLiteral("PAGEdesigner Test Shapes"));
    QCOMPARE(entry.keywords, QStringList({QStringLiteral("Triangle"),
                                          QStringLiteral("Black")}));
    // Serif gives an asset no name, so one is made from the tags it does not
    // share with its pack-mates — and with one asset it shares nothing.
    QCOMPARE(entry.name, QStringLiteral("Triangle Black"));
    QVERIFY(entry.key.startsWith(QStringLiteral("graphics/pack:")));
    QCOMPARE(entry.assetId, QStringLiteral("pp-graphics/1.xml"));

    // And the entry is reachable the way the browser reaches one.
    QCOMPARE(Packs::entry(entry.key).assetId, entry.assetId);
    QVERIFY(Packs::packs().contains(QStringLiteral("PAGEdesigner Test Shapes")));
    QVERIFY(Packs::available());

    // Serif's own thumbnail is what the grid draws, so it has to decode.
    const QImage thumbnail = Packs::preview(entry, QSize(48, 48));
    QVERIFY(!thumbnail.isNull());
    QVERIFY(thumbnail.width() <= 48 && thumbnail.height() <= 48);
}

void TestPpack::anAssetBecomesEditableCurves()
{
    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");
    QVERIFY(!writePack(QStringLiteral("Shapes.ppack"),
                       triangleParts(QStringLiteral("PAGEdesigner Test Shapes"),
                                     QStringLiteral("S2DCurve;SMRPolyCurve")))
                 .isEmpty());

    const QVector<Packs::Entry> graphics = Packs::items(Category::Graphics);
    QCOMPARE(graphics.size(), 1);
    const Design design = Packs::design(graphics.first());

    // The point of the card: real objects, not a picture of a drawing.
    QCOMPARE(design.objects.size(), 1);
    const Doc::PageObject &object = design.objects.first();
    QCOMPARE(object.type, Doc::ObjectType::Curves);
    QCOMPARE(object.curve.subpaths.size(), 1);

    // Three nodes and not four: Serif closes a curve by repeating its first
    // point as its last, and a reader that keeps the duplicate leaves a
    // zero-length segment in every closed subpath.
    QCOMPARE(object.curve.subpaths.first().nodes.size(), 3);
    QVERIFY(object.curve.subpaths.first().closed);
    QCOMPARE(object.curve.fillRule, Qt::OddEvenFill);

    // The nodes are where the triangle's corners are, in the object's own
    // coordinates. Asserting the *geometry* and not only the node count,
    // because the two come apart silently: a point written in the wrong
    // shape parses to (0, 0), which counts correctly, previews to an empty
    // image and draws nothing anywhere in the application.
    const QVector<Doc::CurveNode> &nodes = object.curve.subpaths.first().nodes;
    QCOMPARE(nodes.at(0).point, QPointF(0, 0));
    QCOMPARE(nodes.at(1).point, QPointF(72, 0));
    QCOMPARE(nodes.at(2).point, QPointF(36, 72));
    QCOMPARE(object.curve.bounds(), QRectF(0, 0, 72, 72));

    // One inch square, in points, at the design's own origin.
    QCOMPARE(design.box.width(), 72.0);
    QCOMPARE(design.box.height(), 72.0);
    QCOMPARE(object.box.topLeft(), QPointF(0, 0));
    QCOMPARE(object.fill.type, Ink::FillType::Solid);
    QCOMPARE(object.fill.colour().space, Ink::Space::Rgb);

    // And it previews, which is what the browser falls back to when the
    // thumbnail will not decode.
    QVERIFY(!Asset::preview(design, QSize(64, 64), false).isNull());
}

void TestPpack::aFramesDesignMakesRoomForItsBorder()
{
    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");
    QVERIFY(!writePack(QStringLiteral("Frames.ppack"), frameParts()).isEmpty());

    const QVector<Packs::Entry> frames = Packs::items(Category::PictureFrames);
    QCOMPARE(frames.size(), 1);
    const Design design = Packs::design(frames.first());
    QCOMPARE(design.objects.size(), 1);
    const Doc::PageObject &object = design.objects.first();

    // A picture frame is an *empty* picture wearing a border: the aperture is
    // where a photograph goes, and the frame is the border round it.
    QCOMPARE(object.type, Doc::ObjectType::Picture);
    QVERIFY(object.isEmptyPictureFrame());
    QVERIFY(object.border.isSet());
    QCOMPARE(object.border.alignment, Ink::StrokeAlignment::Outside);
    QCOMPARE(object.border.width, 18.0);

    // And the design is bigger than the aperture by the border's width on
    // every side, or the browser's own preview cuts the frame off the asset —
    // which is what it did until the design was asked to make room.
    QCOMPARE(object.box, QRectF(18, 18, 72, 36));
    QCOMPARE(design.box, QSizeF(108, 72));
}

void TestPpack::aWebPackIsNotOffered()
{
    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");
    // The same artwork, in a pack whose `Class.List` names WebPlus's own
    // document model. docs/CARRY-OVER.md §3 declines it and JAN-249 gives it
    // to WEBcreator, so it must not reach this browser at all — 48 of
    // PagePlus's 79 packs and 111 of WebPlus's 120 are excluded this way.
    QVERIFY(!writePack(QStringLiteral("Themed.ppack"),
                       triangleParts(QStringLiteral("PAGEdesigner Test Themed"),
                                     QStringLiteral("S2DCurve;WebBackgroundInfo")))
                 .isEmpty());

    QCOMPARE(Packs::items(Category::Graphics).size(), 0);
    QVERIFY(!Packs::packs().contains(QStringLiteral("PAGEdesigner Test Themed")));
}

void TestPpack::aPacksBitmapIsEmbeddedWhenPlaced()
{
    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");
    QVERIFY(!writePack(QStringLiteral("Wash.ppack"), bitmapParts()).isEmpty());

    const QVector<Packs::Entry> backgrounds = Packs::items(Category::Backgrounds);
    QCOMPARE(backgrounds.size(), 1);
    const Design design = Packs::design(backgrounds.first());
    QCOMPARE(design.objects.size(), 1);
    QCOMPARE(design.objects.first().type, Doc::ObjectType::Picture);

    // A pack's bitmap is a member of a Zip, so the design carries the bytes
    // rather than a path — and `place()` moves them into the publication,
    // because that is the only thing that can hold an embedded picture.
    QVERIFY(design.objects.first().source.startsWith(QStringLiteral("data:")));

    QScopedPointer<Doc::Publication> publication(new Doc::Publication());
    const QStringList ids = place(publication.data(), design, QPointF(10, 10));
    QCOMPARE(ids.size(), 1);
    const Doc::PageObject *placed = publication->object(ids.first());
    QVERIFY(placed);
    QVERIFY(placed->source.startsWith(QStringLiteral("asset:")));
    QCOMPARE(publication->assets().size(), 1);
    QVERIFY(!publication->asset(placed->source.mid(6)).isEmpty());

    // Content-addressed: the same background placed again is stored once.
    place(publication.data(), design, QPointF(200, 10));
    QCOMPARE(publication->assets().size(), 1);
}

void TestPpack::theBrowserOffersThePackItems()
{
    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");
    QVERIFY(!writePack(QStringLiteral("Shapes.ppack"),
                       triangleParts(QStringLiteral("PAGEdesigner Test Shapes"),
                                     QStringLiteral("S2DCurve")))
                 .isEmpty());

    // Through the Asset Browser's own front door, which is where the card
    // said this would land: the pack item is in the category, in the Pack
    // drop-down, reachable by key, findable by Serif's own tags, and it has a
    // design and a thumbnail like every other item.
    const QVector<Item> graphics = items(Category::Graphics);
    const auto found = std::find_if(graphics.cbegin(), graphics.cend(), [](const Item &i) {
        return i.pack == QStringLiteral("PAGEdesigner Test Shapes");
    });
    QVERIFY2(found != graphics.cend(), "the pack's asset is not in Graphics");
    QCOMPARE(item(found->key).key, found->key);
    QVERIFY(packs().contains(QStringLiteral("PAGEdesigner Test Shapes")));

    const QVector<Item> hits = search(QStringLiteral("triangle"));
    QVERIFY2(!hits.isEmpty(), "Serif's own tags do not reach the search box");

    QVERIFY(!design(*found).isEmpty());
    QVERIFY(!thumbnail(*found, QSize(48, 48)).isNull());

    // The generated graphics are still there. Reading Jan's packs adds to the
    // browser; it does not replace what the application draws itself.
    QVERIFY(graphics.size() > 1);
}

void TestPpack::theGuideDoesNotCountTheArchive()
{
    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");
    QVERIFY(!writePack(QStringLiteral("Shapes.ppack"),
                       triangleParts(QStringLiteral("PAGEdesigner Test Shapes"),
                                     QStringLiteral("S2DCurve")))
                 .isEmpty());
    // The fixture is live before anything is concluded from it: Graphics
    // really does hold one asset this application did not draw, so a guide
    // that counted the browser would count it. Without this the case is a
    // guard that has quietly stopped guarding.
    QCOMPARE(Packs::items(Category::Graphics).size(), 1);

    // `guidegen --check` twice over, differing in nothing but whether a pack
    // is in reach. Whether the committed guide is *current* is `guides-lint`'s
    // business; what this says is that the answer does not depend on Jan's
    // archive — which is the half of that lint no machine without the discs
    // can fail, and so the half that failed on his alone for eight days
    // (JAN-540). 646 of his graphics, 93 of his backgrounds and 89 of his
    // picture frames are in the browser and must be in no committed file.
    QTemporaryDir empty;
    QVERIFY(empty.isValid());
    const auto check = [](const QString &packs) {
        QProcess guidegen;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("PAGEDESIGNER_SERIF_PACKS"), packs);
        guidegen.setProcessEnvironment(env);
        guidegen.setProcessChannelMode(QProcess::MergedChannels);
        guidegen.start(QStringLiteral(PAGEDESIGNER_GUIDEGEN),
                       {QStringLiteral(PAGEDESIGNER_REPO_ROOT), QStringLiteral("--check")});
        if (!guidegen.waitForFinished(300000) || guidegen.exitStatus() != QProcess::NormalExit)
            return QPair<int, QString>(-1, guidegen.errorString());
        return QPair<int, QString>(guidegen.exitCode(),
                                   QString::fromUtf8(guidegen.readAll()).trimmed());
    };

    const QPair<int, QString> withPacks = check(m_dir.path());
    const QPair<int, QString> without = check(empty.path());
    QVERIFY2(without.first >= 0, qPrintable(without.second));
    QVERIFY2(withPacks.first >= 0, qPrintable(withPacks.second));
    QCOMPARE(withPacks.second, without.second);
    QCOMPARE(withPacks.first, without.first);
}

void TestPpack::aPreviewIsKeptUntilItIsForgotten()
{
    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");
    const QString path = writePack(QStringLiteral("Shapes.ppack"),
                                   triangleParts(QStringLiteral("PAGEdesigner Test Shapes"),
                                                 QStringLiteral("S2DCurve")));
    QVERIFY(!path.isEmpty());
    const QVector<Packs::Entry> graphics = Packs::items(Category::Graphics);
    QCOMPARE(graphics.size(), 1);
    const Packs::Entry entry = graphics.first();

    const QSize cell(48, 48);
    const QImage first = Packs::preview(entry, cell);
    QVERIFY(!first.isNull());

    // JAN-541: the browser asks for the same thumbnails over and over —
    // every keystroke in the search box refills the grid — so they are kept.
    // The proof that this one was kept rather than read again is to take the
    // pack away: nothing on disk can answer now, and the same call still does.
    QVERIFY(QFile::remove(path));
    QCOMPARE(Packs::preview(entry, cell), first);
    // A different cell size is a different question, and has no answer left.
    QVERIFY(Packs::preview(entry, QSize(112, 112)).isNull());

    // And `forget()` empties what is kept, which the cases around this one
    // rely on to see their own packs and not the previous case's.
    Packs::forget();
    QVERIFY(Packs::preview(entry, cell).isNull());
}

void TestPpack::theCatalogueIsKeptBetweenRuns()
{
    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");
    const QString path = writePack(QStringLiteral("Shapes.ppack"),
                                   triangleParts(QStringLiteral("PAGEdesigner Test Shapes"),
                                                 QStringLiteral("S2DCurve")));
    QVERIFY(!path.isEmpty());
    const QVector<Packs::Entry> read = Packs::entries();
    QCOMPARE(read.size(), 1);

    // JAN-541: reading the catalogue is 828 XML parts parsed in Python over
    // Jan's two discs — 1.2–2.6 s, and the Assets panel cannot draw a cell
    // without it — so it is kept against the size and modification time of
    // every pack under the roots.
    //
    // Which is what this replaces the pack with: nonsense of exactly the same
    // length, at exactly the same time. That is the one change the stamp
    // cannot see, and it is deliberate — the point is that the catalogue
    // comes back without the pack having been read, which nothing else here
    // can prove without taking the reader away from the whole process.
    const QFileInfo before(path);
    const qint64 size = before.size();
    const QDateTime modified = before.lastModified();
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(file.write(QByteArray(int(size), 'x')), size);
        file.close();
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(modified, QFileDevice::FileModificationTime));
    }
    QCOMPARE(QFileInfo(path).size(), size);
    QCOMPARE(QFileInfo(path).lastModified(), modified);

    Packs::forget();
    const QVector<Packs::Entry> kept = Packs::entries();
    QCOMPARE(kept.size(), read.size());
    QCOMPARE(kept.first().key, read.first().key);
    QCOMPARE(kept.first().name, read.first().name);
    QCOMPARE(kept.first().pack, read.first().pack);
    QCOMPARE(kept.first().keywords, read.first().keywords);
    QCOMPARE(kept.first().previewMember, read.first().previewMember);

    // And a pack that is no longer there takes its assets with it rather than
    // outliving them — a disc unplugged is the case that matters.
    QVERIFY(QFile::remove(path));
    Packs::forget();
    QVERIFY(Packs::entries().isEmpty());
}

void TestPpack::thePackIsNotTouched()
{
    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");
    const QString path = writePack(QStringLiteral("Shapes.ppack"),
                                   triangleParts(QStringLiteral("PAGEdesigner Test Shapes"),
                                                 QStringLiteral("S2DCurve")));
    QVERIFY(!path.isEmpty());
    const QFileInfo before(path);
    const QDateTime modified = before.lastModified();
    const qint64 size = before.size();
    const QStringList beside = QDir(before.absolutePath()).entryList(QDir::Files);

    const QVector<Packs::Entry> graphics = Packs::items(Category::Graphics);
    QCOMPARE(graphics.size(), 1);
    QVERIFY(!Packs::design(graphics.first()).isEmpty());
    Packs::preview(graphics.first(), QSize(48, 48));

    // docs/CLEAN-ROOM.md: read, never write, and never beside the original.
    const QFileInfo after(path);
    QCOMPARE(after.size(), size);
    QCOMPARE(after.lastModified(), modified);
    QCOMPARE(QDir(before.absolutePath()).entryList(QDir::Files), beside);
}

void TestPpack::jansOwnPacksRead()
{
    // The measurement JAN-505 made and this reader has to keep making. Skips
    // where the archive is not mounted, which is every machine but Jan's —
    // and `initTestCase()` has already said so in as many words, which is the
    // half of JAN-838 that applies to a skip nothing can remove.
    qunsetenv("PAGEDESIGNER_SERIF_PACKS");
    Packs::forget();
    const auto restore = qScopeGuard([this] {
        qputenv("PAGEDESIGNER_SERIF_PACKS", m_dir.path().toUtf8());
        Packs::forget();
    });

    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");
    if (m_discs.isEmpty())
        QSKIP("Jan's archive is not on this machine: no Serif packs to read");

    const QVector<Packs::Entry> all = Packs::entries();
    QVERIFY2(all.size() > 600,
             qPrintable(QStringLiteral("only %1 assets were read").arg(all.size())));

    // The three categories the artwork packs land in, and no others: Serif
    // filed clip art, silhouettes, backgrounds and picture frames, and two of
    // the four were already the browser's own.
    QVERIFY(!Packs::items(Category::Graphics).isEmpty());
    QVERIFY(!Packs::items(Category::Backgrounds).isEmpty());
    QVERIFY(!Packs::items(Category::PictureFrames).isEmpty());
    QVERIFY(Packs::items(Category::Pictures).isEmpty());
    QVERIFY(Packs::items(Category::Styles).isEmpty());

    // One of each kind really converts — a curve asset, a bitmap background
    // and a picture frame — rather than only being listed.
    for (Category category : {Category::Graphics, Category::Backgrounds,
                              Category::PictureFrames}) {
        const Packs::Entry entry = Packs::items(category).first();
        const Design design = Packs::design(entry);
        QVERIFY2(!design.isEmpty(),
                 qPrintable(QStringLiteral("%1 produced no objects").arg(entry.key)));
        QVERIFY(design.box.width() > 0 && design.box.height() > 0);
    }
}

void TestPpack::theGridIsDrawnFromSerifsOwnThumbnails()
{
    // `Packs.h` says the grid is drawn from the 100×100 bitmap Serif shipped
    // beside every asset "rather than by converting 828 object trees to find
    // out what they look like". It was not: Serif writes its ZIP member names
    // NUL-terminated, `Out::Zip` kept the terminator, so every lookup by name
    // missed, `preview()` fell through to `design()`, and the browser spawned
    // a helper process per cell. One `MainWindow` on Jan's machine took
    // **98.9 seconds** to build instead of 3.4, and the window the shoot
    // script waits 34 seconds for never appeared at all.
    //
    // So this asserts the thumbnail branch was taken, and does it by value
    // rather than by clock: the preview has to be Serif's own bitmap decoded,
    // which a rendering of the object tree would not match.
    qunsetenv("PAGEDESIGNER_SERIF_PACKS");
    Packs::forget();
    const auto restore = qScopeGuard([this] {
        qputenv("PAGEDESIGNER_SERIF_PACKS", m_dir.path().toUtf8());
        Packs::forget();
    });

    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");
    if (m_discs.isEmpty())
        QSKIP("Jan's archive is not on this machine: no Serif packs to read");

    const QVector<Packs::Entry> all = Packs::entries();
    QVERIFY(!all.isEmpty());

    // Every one of them, because the fault was uniform: not one name matched.
    int readable = 0;
    for (const Packs::Entry &entry : all) {
        QVERIFY2(!entry.previewMember.isEmpty(),
                 qPrintable(QStringLiteral("%1 has no thumbnail member").arg(entry.key)));
        if (!Out::Zip::read(entry.packPath, entry.previewMember).isEmpty())
            ++readable;
    }
    QCOMPARE(readable, all.size());

    // And the cell really is that bitmap, scaled, for one of each kind.
    for (Category category : {Category::Graphics, Category::Backgrounds,
                              Category::PictureFrames}) {
        const Packs::Entry entry = Packs::items(category).first();
        const QSize size(48, 48);
        const QByteArray bytes = Out::Zip::read(entry.packPath, entry.previewMember);
        const QImage serifs =
            Pic::readDataUri(QStringLiteral("data:application/octet-stream;base64,")
                                 + QString::fromLatin1(bytes.toBase64()),
                             size)
                .image;
        QVERIFY2(!serifs.isNull(),
                 qPrintable(QStringLiteral("%1's own thumbnail did not decode")
                                .arg(entry.key)));
        const QImage cell = Packs::preview(entry, size);
        QVERIFY(!cell.isNull());
        QCOMPARE(cell, serifs.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
}

void TestPpack::browseAddsAPackThatThenGoesOnThePage()
{
    // JAN-797. §11.3 gives the Assets panel a Browse button that "adds a pack
    // or folder to the browser", and the panel never built one: the only way
    // to get a pack into the browser was to have it where `searchPath()`
    // looks. This is the person's route — press Browse, choose a pack that is
    // somewhere else, see it, put it on the page — and it asserts the page,
    // because a button that exists is the thing JAN-617 said proves nothing.
    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");

    const QString elsewhere = m_dir.filePath(QStringLiteral("browsed"));
    QVERIFY(QDir().mkpath(elsewhere));
    const QString written = writePack(
        QStringLiteral("Shapes.ppack"),
        triangleParts(QStringLiteral("PAGEdesigner Browsed Shapes"),
                      QStringLiteral("S2DCurve;SMRPolyCurve;SMetaFile")));
    QVERIFY(!written.isEmpty());
    const QString pack = elsewhere + QStringLiteral("/Shapes.ppack");
    QVERIFY(QFile::rename(written, pack));

    // The variable is the whole search path and would hide what Browse adds,
    // so it goes for this case — and `$HOME` and the data directory with it,
    // pointed at empty ones, so Jan's archive cannot be what the grid shows.
    const QByteArray home = qgetenv("HOME");
    const QByteArray data = qgetenv("XDG_DATA_HOME");
    const bool hadData = qEnvironmentVariableIsSet("XDG_DATA_HOME");
    qunsetenv("PAGEDESIGNER_SERIF_PACKS");
    qputenv("HOME", m_dir.filePath(QStringLiteral("home")).toUtf8());
    qputenv("XDG_DATA_HOME", m_dir.filePath(QStringLiteral("data")).toUtf8());
    const auto restore = qScopeGuard([&] {
        qputenv("PAGEDESIGNER_SERIF_PACKS", m_dir.path().toUtf8());
        qputenv("HOME", home);
        if (hadData)
            qputenv("XDG_DATA_HOME", data);
        else
            qunsetenv("XDG_DATA_HOME");
        QSettings().clear();
        QDir(elsewhere).removeRecursively();
        Packs::forget();
    });
    QSettings().clear();
    Packs::forget();
    QVERIFY(Packs::roots().isEmpty());

    Doc::Publication publication;
    Doc::UndoStack undo(&publication);
    AssetsPanel panel;
    panel.setPublication(&publication, &undo);
    panel.resize(420, 700);
    panel.show();
    QVERIFY(QTest::qWaitForWindowExposed(&panel));

    auto *browse = panel.findChild<QToolButton *>(
        PanelCensus::name(QStringLiteral("assets"), QStringLiteral("Browse")));
    QVERIFY2(browse, "the Assets panel has no Browse button");
    QVERIFY(PanelCensus::isWired(browse));

    bool chose = false;
    QTimer::singleShot(0, &panel, [&] {
        auto *chooser = panel.findChild<QFileDialog *>();
        QVERIFY(chooser);
        chooser->selectFile(pack);
        chose = true;
        // accept() is protected on QFileDialog and still the slot QDialog
        // declares, so this is the call pressing Open makes.
        QVERIFY(QMetaObject::invokeMethod(chooser, "accept"));
    });
    QTest::mouseClick(browse, Qt::LeftButton);
    QVERIFY2(chose, "Browse never opened a file chooser");

    // Offered, and shown: the grid is the pack that arrived and nothing else.
    QCOMPARE(Packs::added(), QStringList{QFileInfo(pack).canonicalFilePath()});
    QCOMPARE(panel.category(), Category::Graphics);
    QCOMPARE(panel.shownCount(), 1);
    QCOMPARE(panel.currentItem().pack, QStringLiteral("PAGEdesigner Browsed Shapes"));

    // And it goes on the page, by the panel's own Insert button.
    auto *insert = panel.findChild<QToolButton *>(
        PanelCensus::name(QStringLiteral("assets"), QStringLiteral("Insert")));
    QVERIFY(insert);
    QVERIFY(insert->isEnabled());
    const int before = publication.objects().size();
    QTest::mouseClick(insert, Qt::LeftButton);
    QVERIFY(publication.objects().size() > before);
    QCOMPARE(undo.undoText(), QStringLiteral("Insert Asset"));

    // Kept: the next run of the application still has it.
    Packs::forget();
    QCOMPARE(Packs::items(Category::Graphics).size(), 1);

    // Browsing to it again is not a second copy of it.
    QVERIFY(Packs::add(pack));
    QCOMPARE(Packs::added().size(), 1);
    // And something that is not a pack is refused, with the reason.
    QString why;
    QVERIFY(!Packs::add(m_dir.filePath(QStringLiteral("settings")) + QStringLiteral("/no.txt"),
                        &why));
    QVERIFY(!why.isEmpty());
}

QTEST_MAIN(TestPpack)
#include "tst_ppack.moc"
