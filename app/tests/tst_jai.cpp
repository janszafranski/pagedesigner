#include "TestEnvironment.h"

#include "doc/Publication.h"
#include "out/Zip.h"
#include "pic/ImageStore.h"
#include "pic/JaiRender.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QTest>

using namespace Pic;

/** Placing a **just a… GRAPHICartist** drawing — parity section G's "place a
 *  DrawPlus X8 design as its project file, embedded or linked, updating
 *  without re-import", where our equivalent of a `.dpp` is a `.jai`.
 *
 *  The drawing is rendered by GRAPHICartist and placed by us
 *  (`pic/JaiRender.h` has the whole of why). So these tests need something
 *  this repository does not contain: a GRAPHICartist new enough to have
 *  `--export`. They skip rather than fail without one, as tst_ppp does
 *  without the `serif-linux` reader — but they say so, because a silent skip
 *  is how a feature stops being tested.
 *
 *  The `.jai` itself is written here rather than committed. The point of
 *  `aDrawingPlacesAtItsPageSize()` is that a page of 200 document pixels
 *  arrives as 150 points, and a committed binary fixture would hide the half
 *  of that which the test is asserting.
 */
class TestJai : public QObject
{
    Q_OBJECT

    PAGEDESIGNER_TEST_ENVIRONMENT

private Q_SLOTS:
    void initTestCase();
    void init();

    void theDrawingFormatIsInTheTable();
    void theRendererIsTheCollectionsOwnCommand();
    void aDrawingPlacesAtItsPageSize();
    void aDrawingIsLinkedAndUpdatesWithoutReimport();
    void aDrawingCanBeEmbedded();
    void somethingThatIsNotADrawingIsRefusedByName();

private:
    /** A minimal `.jai`: one page of @a width × @a height document pixels with
     *  one rectangle on it, to GRAPHICartist's schema v1
     *  (`~/src/graphicartist/docs/FORMATS.md` §4). Only `document.json` is
     *  required of the container.
     *
     *  **Stored rather than deflated**, which is what that reader accepts. Its
     *  own writer stores too, so the two agree; a conforming ZIP writer that
     *  deflated would not be read. */
    static bool writeJai(const QString &path, int width, int height);
    /** True when @a executable has `--export` and not only `--screenshot`.
     *  Worth asking rather than assuming: an older GRAPHICartist is installed
     *  under the same command, and "the feature is not built yet" and "the
     *  feature is broken" are different results. */
    static bool hasExport(const QString &executable);
    QString m_renderer;
};

void TestJai::initTestCase()
{
    // What is installed first, and then a GRAPHICartist built out of its own
    // source tree. The build tree is a developer's path and belongs in the
    // test rather than in JaiRender::helperPath(), which is what an *installed*
    // PAGEdesigner resolves — the same division tst_ppp keeps for the
    // `serif-linux` reader.
    const QStringList candidates = {
        JaiRender::helperPath(),
        QDir::homePath() + QStringLiteral("/src/graphicartist/app/build/graphicartist"),
    };
    for (const QString &candidate : candidates) {
        if (hasExport(candidate)) {
            m_renderer = candidate;
            break;
        }
    }
    // Before anything asks for the format table, which is built once.
    if (!m_renderer.isEmpty())
        qputenv("PAGEDESIGNER_GRAPHICARTIST", m_renderer.toLocal8Bit());
}

void TestJai::init()
{
    // One test's drawing cannot be another's: these fixtures are written to
    // paths a temporary directory may well reuse.
    Store::instance().clear();
}

bool TestJai::hasExport(const QString &executable)
{
    if (executable.isEmpty() || !QFileInfo(executable).isExecutable())
        return false;
    QProcess proc;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    proc.setProcessEnvironment(environment);
    // Asked for something impossible on purpose: what is being read is whether
    // the option is understood, not whether it worked.
    proc.start(executable, {QStringLiteral("--export"),
                            QStringLiteral("/nonexistent/pagedesigner-probe.svg"),
                            QStringLiteral("/nonexistent/pagedesigner-probe.jai")});
    if (!proc.waitForFinished(30000)) {
        proc.kill();
        proc.waitForFinished(2000);
        return false;
    }
    return !QString::fromUtf8(proc.readAllStandardError())
                .contains(QStringLiteral("Unknown option"));
}

bool TestJai::writeJai(const QString &path, int width, int height)
{
    QJsonObject fill{{QStringLiteral("kind"), QStringLiteral("solid")},
                     {QStringLiteral("colour"), QStringLiteral("#2277dd")},
                     {QStringLiteral("alpha"), 1}};
    QJsonObject rectangle{
        {QStringLiteral("id"), QStringLiteral("r1")},
        {QStringLiteral("name"), QStringLiteral("Rectangle")},
        {QStringLiteral("type"), QStringLiteral("rect")},
        {QStringLiteral("t"), QJsonArray{1, 0, 0, 1, 0, 0}},
        {QStringLiteral("w"), width},
        {QStringLiteral("h"), height},
        {QStringLiteral("fill"), fill},
    };
    QJsonObject layer{{QStringLiteral("id"), QStringLiteral("p1-l1")},
                      {QStringLiteral("name"), QStringLiteral("Layer 1")},
                      {QStringLiteral("visible"), true},
                      {QStringLiteral("locked"), false},
                      {QStringLiteral("children"), QJsonArray{rectangle}}};
    QJsonObject page{{QStringLiteral("id"), QStringLiteral("p1")},
                     {QStringLiteral("name"), QStringLiteral("Page 1")},
                     {QStringLiteral("width"), width},
                     {QStringLiteral("height"), height},
                     {QStringLiteral("activeLayer"), 0},
                     {QStringLiteral("layers"), QJsonArray{layer}}};
    const QJsonObject document{{QStringLiteral("schema"), 1},
                               {QStringLiteral("title"), QStringLiteral("fixture")},
                               {QStringLiteral("units"), QStringLiteral("mm")},
                               {QStringLiteral("activePage"), 0},
                               {QStringLiteral("pages"), QJsonArray{page}}};

    Out::Zip::Entry entry;
    entry.name = QStringLiteral("document.json");
    entry.data = QJsonDocument(document).toJson(QJsonDocument::Compact);
    entry.store = true;
    return Out::Zip::writeFile(path, {entry});
}

void TestJai::theDrawingFormatIsInTheTable()
{
    // This one does not skip: the entry is part of the build whether or not
    // the renderer is on this machine, and the Place Picture dialog and the
    // preflight check both read it.
    const Format *format = formatFor(QStringLiteral("jai"));
    QVERIFY2(format, "`.jai` is not in the picture format table");
    QCOMPARE(format->name, QStringLiteral("GRAPHICartist drawing"));
    QCOMPARE(format->suffixes, QStringList{QStringLiteral("jai")});
    // We read its drawings; we do not write them. File ▸ Export ▸ Picture must
    // not offer to.
    QVERIFY(!format->canWrite);
    QVERIFY(!saveFilter().contains(QStringLiteral("*.jai")));

    // Readable exactly when the command that renders it can be found — the
    // table's whole job is to be the truth about *this* machine.
    QCOMPARE(format->canRead, !JaiRender::helperPath().isEmpty());
    QCOMPARE(canRead(QStringLiteral("/tmp/design.jai")), format->canRead);
    QCOMPARE(openFilter().contains(QStringLiteral("*.jai")), format->canRead);
    if (format->canRead) {
        QVERIFY(!missing().contains(QStringLiteral("GRAPHICartist drawing")));
    } else {
        // And when it cannot, the message says what to install rather than
        // leaving somebody with an empty frame.
        QVERIFY(missing().contains(QStringLiteral("GRAPHICartist drawing")));
        QVERIFY(missingMessage().contains(QStringLiteral("GRAPHICartist")));
        QString whyNot;
        QVERIFY(!JaiRender::available(&whyNot));
        QVERIFY(whyNot.contains(QStringLiteral("GRAPHICartist")));
    }
}

void TestJai::theRendererIsTheCollectionsOwnCommand()
{
    // `graphicartist` and never `draw`: `draw` is the Python GRAPHICartist this
    // collection replaces, it is listed as the same sibling, and it has no
    // `--export`. Pointing the renderer at it would fail in a way that looked
    // like a missing feature.
    QByteArray saved = qgetenv("PAGEDESIGNER_GRAPHICARTIST");
    qunsetenv("PAGEDESIGNER_GRAPHICARTIST");
    const QString found = JaiRender::helperPath();
    if (!saved.isEmpty())
        qputenv("PAGEDESIGNER_GRAPHICARTIST", saved);
    if (!found.isEmpty())
        QCOMPARE(QFileInfo(found).fileName(), QStringLiteral("graphicartist"));

    // And the override is what the tests themselves travel on, so it has to
    // win over whatever is installed.
    if (m_renderer.isEmpty())
        QSKIP("no GRAPHICartist with --export: neither the installed command nor a build in "
              "~/src/graphicartist/app/build");
    QCOMPARE(JaiRender::helperPath(), m_renderer);
}

void TestJai::aDrawingPlacesAtItsPageSize()
{
    if (m_renderer.isEmpty())
        QSKIP("no GRAPHICartist with --export to render a .jai");

    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("design.jai"));
    QVERIFY(writeJai(path, 200, 100));

    // 200 × 100 document pixels. GRAPHICartist's documents are 96 dpi, so that
    // is 150 × 75 points — which is the measurement this whole test exists
    // for. Read off the SVG's own width instead and it would be 187 × 93,
    // because that width is in millimetres and Qt resolves millimetres at 90
    // dpi: a quarter too big, on every drawing, for ever.
    const Bits bits = read(path);
    QVERIFY2(bits.error.isEmpty(), qPrintable(bits.error));
    QVERIFY(!bits.isNull());
    QCOMPARE(bits.pixels, QSize(200, 100));
    QCOMPARE(qRound(bits.natural.width()), 150);
    QCOMPARE(qRound(bits.natural.height()), 75);

    // Measuring one takes the same route and gets the same answer.
    QSize pixels;
    QSizeF natural;
    QVERIFY(probe(path, &pixels, &natural));
    QCOMPARE(pixels, QSize(200, 100));
    QCOMPARE(qRound(natural.width()), 150);

    // It is a vector picture, so it is rendered at the size it is drawn at
    // rather than decoded once and scaled — the same as a placed `.svg`.
    const Bits large = read(path, 1, QSize(800, 400));
    QVERIFY(large.image.width() >= 800);
    QCOMPARE(large.pixels, QSize(200, 100));

    // And placed by clicking, it arrives at its own size on the page.
    Doc::Publication publication;
    publication.loadJson(Doc::Publication::createDefault()->toJson());
    QString error;
    const QString id = publication.placePicture(QRectF(20, 20, 0, 0), path, false, &error);
    QVERIFY2(!id.isEmpty(), qPrintable(error));
    const Doc::PageObject *object = publication.object(id);
    QVERIFY(object);
    QCOMPARE(object->type, Doc::ObjectType::Picture);
    QCOMPARE(qRound(object->box.width()), 150);
    QCOMPARE(qRound(object->box.height()), 75);
    QCOMPARE(object->picture.pixelWidth, 200);
}

void TestJai::aDrawingIsLinkedAndUpdatesWithoutReimport()
{
    if (m_renderer.isEmpty())
        QSKIP("no GRAPHICartist with --export to render a .jai");

    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("logo.jai"));
    QVERIFY(writeJai(path, 200, 100));

    Doc::Publication publication;
    publication.loadJson(Doc::Publication::createDefault()->toJson());
    const QString id = publication.placePicture(QRectF(0, 0, 150, 75), path, false);
    QVERIFY(!id.isEmpty());
    QCOMPARE(publication.object(id)->picture.link, Link::Linked);
    QCOMPARE(publication.object(id)->source, QFileInfo(path).absoluteFilePath());
    QCOMPARE(publication.updateChangedPictures(), 0);

    // The drawing is edited in GRAPHICartist — a bigger page, a bigger
    // rectangle. Nothing in this publication is re-imported.
    Doc::PageObject aged = *publication.object(id);
    aged.picture.fileModified -= 10;
    publication.updateObject(aged);
    QVERIFY(writeJai(path, 400, 100));

    QCOMPARE(publication.updateChangedPictures(), 1);
    const Doc::PageObject *updated = publication.object(id);
    QCOMPARE(updated->picture.pixelWidth, 400);
    // The frame has not moved and the crop has not been thrown away: only what
    // the object remembers about the file has changed.
    QCOMPARE(updated->box, QRectF(0, 0, 150, 75));
    QCOMPARE(publication.updateChangedPictures(), 0);

    // The Resource Manager's view of it: a named, linked file that is neither
    // missing nor stale.
    bool seen = false;
    for (const Doc::Publication::PictureUse &use : publication.pictureReport()) {
        if (use.objectId != id)
            continue;
        seen = true;
        QCOMPARE(use.name, QStringLiteral("logo.jai"));
        QVERIFY(!use.embedded);
        QVERIFY(!use.missing);
        QVERIFY(!use.outOfDate);
    }
    QVERIFY(seen);
}

void TestJai::aDrawingCanBeEmbedded()
{
    if (m_renderer.isEmpty())
        QSKIP("no GRAPHICartist with --export to render a .jai");

    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("embedded.jai"));
    QVERIFY(writeJai(path, 200, 100));

    Doc::Publication publication;
    publication.loadJson(Doc::Publication::createDefault()->toJson());
    QString error;
    const QString id = publication.placePicture(QRectF(), path, true, &error);
    QVERIFY2(!id.isEmpty(), qPrintable(error));
    const Doc::PageObject *object = publication.object(id);
    QCOMPARE(object->picture.link, Link::Embedded);
    QVERIFY(object->source.startsWith(QStringLiteral("asset:")));

    // What is embedded is the rendering, so the publication draws it with no
    // GRAPHICartist and no `.jai` anywhere — and stops tracking the file,
    // which is what embedding means for every other picture too.
    QVERIFY(!Doc::pictureImage(&publication, *object, QSize(200, 100)).isNull());
    QCOMPARE(object->picture.fileModified, qint64(0));
}

void TestJai::somethingThatIsNotADrawingIsRefusedByName()
{
    if (m_renderer.isEmpty())
        QSKIP("no GRAPHICartist with --export to render a .jai");

    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("notes.jai"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("this is not a drawing");
    file.close();

    // The caller chose this file rather than being sat in front of it, so the
    // message has to name it: "document.json is missing" on its own would
    // leave somebody with four `.jai` files and no idea which.
    const Bits bits = read(path);
    QVERIFY(bits.isNull());
    QVERIFY2(bits.error.contains(QStringLiteral("notes.jai")), qPrintable(bits.error));

    Doc::Publication publication;
    publication.loadJson(Doc::Publication::createDefault()->toJson());
    QString error;
    QVERIFY(publication.placePicture(QRectF(), path, false, &error).isEmpty());
    QVERIFY2(error.contains(QStringLiteral("notes.jai")), qPrintable(error));

    // A file that is not there at all is the other half, and is answered
    // before GRAPHICartist is ever started.
    const Bits gone = read(dir.filePath(QStringLiteral("never-existed.jai")));
    QVERIFY(gone.isNull());
    QVERIFY(gone.error.contains(QStringLiteral("never-existed.jai")));
}

QTEST_MAIN(TestJai)
#include "tst_jai.moc"
