#include "doc/PppImport.h"
#include "doc/Publication.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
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
