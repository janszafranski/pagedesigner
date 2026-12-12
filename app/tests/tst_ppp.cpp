#include "doc/PppImport.h"
#include "doc/Publication.h"
#include "pic/ImageStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTest>

using namespace Doc;

/** Reading a Serif PagePlus `.ppp`, read-only, onto a new publication
 *  (parity C; docs/CLEAN-ROOM.md's `.ppp` exception).
 *
 *  These tests need two things that are Jan's own and not in this repository:
 *  the `serif-linux` reader and a `.ppp` to read. They skip rather than fail
 *  when either is absent, so the suite still runs on a machine without the
 *  archive — but they do not skip quietly, because a silent skip is how a
 *  feature stops being tested.
 */
class TestPpp : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void theHelperShipsWithTheApplication();
    void aPublicationImports();
    void theImportIsANewUnsavedPublication();
    void theOriginalIsNotTouched();
    void everyEmbeddedPictureOfTheFixtureDraws();
    void anEmbeddedPictureThatWillNotDecodeIsReported();
    void somethingThatIsNotAPublicationIsRefused();

private:
    QString m_fixture;
};

void TestPpp::initTestCase()
{
    // The reader's own corpus first, then Jan's archive. Either will do.
    const QStringList candidates = {
        QDir::homePath()
            + QStringLiteral("/Documents/Development/serif-linux/corpus/synthetic/"
                             "fixture-publication.ppp"),
        QDir::homePath()
            + QStringLiteral("/serif-archive/documents/pagepublisher/untitled-publications/"
                             "Publication1a.ppp"),
    };
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c)) {
            m_fixture = c;
            break;
        }
    }
}

void TestPpp::theHelperShipsWithTheApplication()
{
    // The helper is part of the build and the install, so this does not depend
    // on the archive and does not skip.
    const QString helper = PppImport::helperPath();
    QVERIFY2(!helper.isEmpty(),
             "ppp-read.py was not found beside the binary or in the source tree");
    QVERIFY(QFileInfo(helper).isFile());

    // And it is a working Python program, whatever it is pointed at.
    QProcess proc;
    proc.start(QStringLiteral("python3"), {helper, QStringLiteral("--help")});
    QVERIFY(proc.waitForFinished(30000));
    QCOMPARE(proc.exitCode(), 0);
    QVERIFY(QString::fromUtf8(proc.readAllStandardOutput())
                .contains(QStringLiteral("ppp")));
}

void TestPpp::aPublicationImports()
{
    if (m_fixture.isEmpty())
        QSKIP("no .ppp to read: neither serif-linux's corpus nor ~/serif-archive is here");
    QString whyNot;
    if (!PppImport::available(&whyNot))
        QSKIP(qPrintable(whyNot));

    QScopedPointer<Publication> p(new Publication());
    const PppImport::Result r = PppImport::read(m_fixture, p.data());
    if (!r.ok && r.error.contains(QStringLiteral("serif-linux")))
        QSKIP(qPrintable(r.error));
    QVERIFY2(r.ok, qPrintable(r.error));

    // A publication with a page of a sensible size, and the application it
    // came out of named.
    QVERIFY(p->pageCount() >= 1);
    QVERIFY2(p->setup().width > 100 && p->setup().height > 100,
             qPrintable(QStringLiteral("page is %1 × %2")
                            .arg(p->setup().width)
                            .arg(p->setup().height)));
    QVERIFY(r.sourceApp.contains(QStringLiteral("PagePlus"), Qt::CaseInsensitive));

    // Something was actually placed, and it is on the page rather than all at
    // the origin — which is what a reader that drops the transforms produces.
    int objects = 0;
    int atOrigin = 0;
    for (int page = 0; page < p->pageCount(); ++page) {
        p->setCurrentPageIndex(page);
        objects += p->objects().size();
        for (const PageObject &o : p->objects()) {
            if (qFuzzyIsNull(o.box.x()) && qFuzzyIsNull(o.box.y()))
                ++atOrigin;
        }
    }
    QVERIFY2(objects > 0, "nothing was placed");
    QVERIFY2(atOrigin < objects, "every object landed at the page origin");
}

void TestPpp::theImportIsANewUnsavedPublication()
{
    if (m_fixture.isEmpty())
        QSKIP("no .ppp to read");
    if (!PppImport::available())
        QSKIP("the PagePlus reader is not available here");

    QScopedPointer<Publication> p(new Publication());
    p->setFilePath(QStringLiteral("/tmp/should-be-cleared.pagc"));
    const PppImport::Result r = PppImport::read(m_fixture, p.data());
    if (!r.ok)
        QSKIP(qPrintable(r.error));

    // docs/CLEAN-ROOM.md: "Opening a `.ppp` is an import onto a new, unsaved
    // publication." No path, so Ctrl+S cannot write back to the `.ppp`;
    // modified, so quitting asks rather than discarding the import.
    QVERIFY(p->filePath().isEmpty());
    QVERIFY(p->isModified());
}

void TestPpp::theOriginalIsNotTouched()
{
    if (m_fixture.isEmpty())
        QSKIP("no .ppp to read");
    if (!PppImport::available())
        QSKIP("the PagePlus reader is not available here");

    const QFileInfo before(m_fixture);
    const QDateTime modified = before.lastModified();
    const qint64 size = before.size();

    QScopedPointer<Publication> p(new Publication());
    const PppImport::Result r = PppImport::read(m_fixture, p.data());
    if (!r.ok)
        QSKIP(qPrintable(r.error));

    const QFileInfo after(m_fixture);
    QCOMPARE(after.size(), size);
    QCOMPARE(after.lastModified(), modified);

    // And nothing was written beside it either.
    const QDir dir(before.absolutePath());
    for (const QString &name : dir.entryList(QDir::Files)) {
        QVERIFY2(!name.endsWith(QStringLiteral(".pagc")),
                 qPrintable(QStringLiteral("the import wrote %1 next to the original")
                                .arg(name)));
    }
}

void TestPpp::everyEmbeddedPictureOfTheFixtureDraws()
{
    if (m_fixture.isEmpty())
        QSKIP("no .ppp to read");
    if (!PppImport::available())
        QSKIP("the PagePlus reader is not available here");

    QScopedPointer<Publication> p(new Publication());
    const PppImport::Result r = PppImport::read(m_fixture, p.data());
    if (!r.ok)
        QSKIP(qPrintable(r.error));

    // JAN-483's lesson, as a test: the import returning `ok` says the reader
    // finished, and says nothing at all about whether a page can be drawn.
    // Every picture it carried over has to decode, and an import that leaves
    // one of them an empty frame has to have said so.
    int embedded = 0;
    for (const Publication::PictureUse &use : p->pictureReport()) {
        if (!use.source.startsWith(QStringLiteral("asset:")))
            continue;
        ++embedded;
        const Pic::Bits bits = Pic::readDataUri(p->asset(use.source.mid(6)));
        QVERIFY2(!bits.isNull(),
                 qPrintable(QStringLiteral("an embedded picture on page %1 does not decode: %2")
                                .arg(use.page + 1)
                                .arg(bits.error)));
    }
    if (embedded == 0)
        QSKIP("this fixture has no embedded pictures, so there is nothing to decode");
    QVERIFY2(!r.skipped.contains(QStringLiteral("a picture on page 1")),
             "the import reported a picture as not placed and it decodes perfectly well");
}

void TestPpp::anEmbeddedPictureThatWillNotDecodeIsReported()
{
    // The other half of JAN-483, and the half no archive can test: a `.ppp`
    // whose bytes this build has no decoder for. The helper is a process named
    // by an environment variable, so a stub standing in for it exercises the
    // whole of `read()`'s tail — the publication, the assets and the report —
    // with no Serif container and nothing of Jan's involved.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString stub = dir.filePath(QStringLiteral("stub-read.py"));
    {
        QFile file(stub);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(
            "import json, sys\n"
            "print(json.dumps({'source': {'app': 'PagePlus', 'appVersion': '0'},\n"
            "  'warnings': [], 'skipped': [],\n"
            "  'publication': {'name': 'stub', 'unit': 'mm', 'page':"
            " {'width': 595, 'height': 842},\n"
            "    'pages': [{'objects': [\n"
            "      {'x': 10, 'y': 10, 'w': 50, 'h': 50, 'type': 'picture',"
            " 'source': 'asset:good'},\n"
            "      {'x': 70, 'y': 10, 'w': 50, 'h': 50, 'type': 'picture',"
            " 'source': 'asset:bad'}]}],\n"
            "    'assets': {\n"
            "      'good': 'data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfF"
            "cSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==',\n"
            "      'bad': 'data:image/bmp;base64,"
            + QByteArray(QByteArrayLiteral("these bytes are not a bitmap of any kind").toBase64())
            + "'}}}))\n");
    }

    QScopedPointer<Publication> p(new Publication());
    qputenv("PAGEDESIGNER_PPP_HELPER", stub.toUtf8());
    const PppImport::Result r = PppImport::read(QStringLiteral("stand-in.ppp"), p.data());
    qunsetenv("PAGEDESIGNER_PPP_HELPER");

    QVERIFY2(r.ok, qPrintable(r.error));
    // The import still succeeds and still places both frames — the picture
    // that did arrive must not be held back by the one that did not.
    QCOMPARE(p->pictureReport().size(), 2);
    // And it says which frame is empty. Before this, `skipped` was the
    // reader's list alone, the reader had carried both sets of bytes over
    // faithfully, and so nothing anywhere mentioned the empty frame.
    QVERIFY2(r.skipped.contains(QStringLiteral("a picture on page 1")),
             qPrintable(QStringLiteral("an undecodable picture went unreported: skipped = [%1]")
                            .arg(r.skipped.join(QStringLiteral(", ")))));
    QCOMPARE(r.skipped.count(QStringLiteral("a picture on page 1")), 1);
}

void TestPpp::somethingThatIsNotAPublicationIsRefused()
{
    if (!PppImport::available())
        QSKIP("the PagePlus reader is not available here");

    QTemporaryFile fake;
    fake.setFileTemplate(QDir::tempPath() + QStringLiteral("/XXXXXX.ppp"));
    QVERIFY(fake.open());
    fake.write("not a Serif publication");
    fake.flush();

    QScopedPointer<Publication> p(new Publication());
    const PppImport::Result r = PppImport::read(fake.fileName(), p.data());
    QVERIFY(!r.ok);
    // A clear refusal, naming the file — an empty publication would be a worse
    // answer, which is the reader's own reasoning too.
    QVERIFY(!r.error.isEmpty());
}

QTEST_MAIN(TestPpp)
#include "tst_ppp.moc"
