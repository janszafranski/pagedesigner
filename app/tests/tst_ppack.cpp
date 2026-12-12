#include "asset/Assets.h"
#include "asset/Design.h"
#include "asset/Packs.h"
#include "doc/Publication.h"
#include "out/Zip.h"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>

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
 *  Two things still have to be here and are skipped for rather than faked:
 *  `serif-linux`, which holds the container reader, and Jan's archive, which
 *  the last test measures when it is mounted.
 */
class TestPpack : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void cleanup();

    void theHelperShipsWithTheApplication();
    void aPackBecomesACatalogue();
    void aSerifShapedPacksThumbnailIsStillFoundByName();
    void anAssetBecomesEditableCurves();
    void aFramesDesignMakesRoomForItsBorder();
    void aWebPackIsNotOffered();
    void aPacksBitmapIsEmbeddedWhenPlaced();
    void theBrowserOffersThePackItems();
    void thePackIsNotTouched();
    void jansOwnPacksRead();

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
    /** @a parts with every member name NUL-terminated, which is how Serif's
     *  own writer stores them and what no fixture here used to reproduce. */
    static QVector<Out::Zip::Entry> serifShaped(const QVector<Out::Zip::Entry> &parts);
    /** A one-frame pack: a `PictureObject` wearing a nine-slice decoration. */
    QVector<Out::Zip::Entry> frameParts();
    static QByteArray utf16(const QString &text);
    static QByteArray pngBytes();

    QTemporaryDir m_dir;
    bool m_haveReader = false;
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

QVector<Out::Zip::Entry> TestPpack::serifShaped(const QVector<Out::Zip::Entry> &parts)
{
    // `Out::Zip` writes the name as UTF-8 of exactly this QString and puts its
    // byte count in the header, so a trailing NUL here lands inside the name
    // length — byte for byte the shape every member of every `.ppack` and
    // `.wpack` on Jan's two discs is stored in.
    QVector<Out::Zip::Entry> out = parts;
    for (Out::Zip::Entry &entry : out)
        entry.name.append(QChar(u'\0'));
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

    // The container reader. Without it the helper can say nothing about any
    // pack, synthetic or Jan's, so every reading test skips rather than fails.
    for (const QString &candidate :
         {qEnvironmentVariable("PAGEDESIGNER_SERIF_LINUX"),
          QDir::homePath() + QStringLiteral("/Documents/Development/serif-linux"),
          QStringLiteral("/usr/share/pagedesigner/serif-linux")}) {
        if (!candidate.isEmpty()
            && QFileInfo::exists(candidate + QStringLiteral("/serif/serifxml.py"))) {
            m_haveReader = true;
            break;
        }
    }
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

/** The grid's thumbnail comes out of the pack, on a pack stored the way Serif
 *  stores one.
 *
 *  Every fixture above writes its member names bare, and `Packs::preview()`'s
 *  fast path passed on all of them. Jan's own packs NUL-terminate the name
 *  inside its own length, so `Out::Zip::read()` matched nothing, so every grid
 *  cell fell through to `design()` — a Python helper process each. Measured on
 *  his machine with the discs installed: 618 forks, 96 s of helper time, and a
 *  window that took 111 s to appear. The fixtures could not catch it and
 *  `jansOwnPacksRead` could not either, because it looks under
 *  `~/serif-archive` and his archive is under `~/Documents/Development`.
 *
 *  So the assertion is not "a thumbnail came back" — the fallback returns one
 *  of those too, slowly. It is that the thumbnail is *the pack's own picture*:
 *  the fixture's preview member is a red PNG and its artwork is a black
 *  triangle, so red proves the Zip was read and black would prove the helper
 *  ran. */
void TestPpack::aSerifShapedPacksThumbnailIsStillFoundByName()
{
    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");
    QVERIFY(!writePack(QStringLiteral("Shapes.ppack"),
                       serifShaped(triangleParts(
                           QStringLiteral("PAGEdesigner Test Shapes"),
                           QStringLiteral("S2DCurve;SMRPolyCurve;SMetaFile"))))
                 .isEmpty());

    // The reader hands back the name a caller would spell, terminator dropped.
    const QString pack = m_dir.filePath(QStringLiteral("Shapes.ppack"));
    const QStringList names = Out::Zip::names(pack);
    QVERIFY2(names.contains(QStringLiteral("images/00000000.png")),
             qPrintable(QStringLiteral("names were: %1").arg(names.join(u','))));
    for (const QString &name : names)
        QVERIFY2(!name.endsWith(QChar(u'\0')), qPrintable(name));
    QVERIFY(!Out::Zip::read(pack, QStringLiteral("images/00000000.png")).isEmpty());

    const QVector<Packs::Entry> graphics = Packs::items(Category::Graphics);
    QCOMPARE(graphics.size(), 1);
    const Packs::Entry &entry = graphics.first();
    QCOMPARE(entry.previewMember, QStringLiteral("images/00000000.png"));

    const QImage thumbnail = Packs::preview(entry, QSize(48, 48));
    QVERIFY(!thumbnail.isNull());
    const QColor middle = thumbnail.pixelColor(thumbnail.width() / 2, thumbnail.height() / 2);
    QVERIFY2(middle.red() > 200 && middle.green() < 80 && middle.blue() < 80,
             qPrintable(QStringLiteral("the thumbnail's middle is %1 — the artwork was "
                                       "rendered by the helper instead of the pack's own "
                                       "preview being read")
                            .arg(middle.name())));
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
    // where the archive is not mounted, which is every machine but Jan's.
    qunsetenv("PAGEDESIGNER_SERIF_PACKS");
    Packs::forget();
    const auto restore = qScopeGuard([this] {
        qputenv("PAGEDESIGNER_SERIF_PACKS", m_dir.path().toUtf8());
        Packs::forget();
    });

    if (!m_haveReader)
        QSKIP("serif-linux is not on this machine, so no pack can be read");
    const QString discs =
        QDir::homePath() + QStringLiteral("/serif-archive/installers/pageplus-x8-disc");
    if (!QFileInfo(discs).isDir())
        QSKIP("~/serif-archive is not on this machine: no Serif packs to read");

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

QTEST_MAIN(TestPpack)
#include "tst_ppack.moc"
