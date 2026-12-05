#include "doc/PppImport.h"
#include "doc/Publication.h"
#include "out/Zip.h"
#include "pic/ImageStore.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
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
    void aNamedThemeAssetIsResolvedAndAMetafileBecomesSvg();
    void somethingThatIsNotAPublicationIsRefused();

private:
    QString m_fixture;
    /** The reader's own synthetic publication, which the theme-asset test
     *  rewrites a copy of. Separate from `m_fixture`, which may be one of
     *  Jan's own documents and must not be assumed to hold anything. */
    QString m_synthetic;
    /** A copy of Serif's install trees holding `webplus-x8`, or empty. */
    QString m_themeAssets;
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

    for (const QString &root : {qEnvironmentVariable("PAGEDESIGNER_SERIF_LINUX"),
                                QDir::homePath()
                                    + QStringLiteral("/Documents/Development/serif-linux"),
                                QStringLiteral("/usr/share/pagedesigner/serif-linux")}) {
        const QString fixture =
            root + QStringLiteral("/corpus/synthetic/fixture-publication.ppp");
        // The two modules this test is about, as well as the fixture: an older
        // checkout of the reader has `pageplus.py` and not these.
        if (!root.isEmpty() && QFileInfo::exists(fixture)
            && QFileInfo::exists(root + QStringLiteral("/serif/themeassets.py"))
            && QFileInfo::exists(root + QStringLiteral("/serif/metafile.py"))) {
            m_synthetic = fixture;
            break;
        }
    }

    // Serif's own install-tree pictures. They are committed — the one
    // exception to docs/CLEAN-ROOM.md's "no Serif content ships" — so the
    // source tree always has them and the theme-asset test below does not
    // skip. The same search the helper's `theme_asset_roots()` makes, in the
    // same order, keyed on the one file the test needs.
    const QStringList roots = {
        qEnvironmentVariable("SERIF_THEME_ASSETS"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/theme-assets"),
        QStringLiteral(PAGEDESIGNER_SOURCE_DIR "/assets/theme-assets"),
        QStringLiteral("/usr/share/pagedesigner/theme-assets"),
        QStringLiteral("/usr/local/share/pagedesigner/theme-assets"),
    };
    for (const QString &root : roots) {
        if (!root.isEmpty()
            && QFileInfo::exists(root + QStringLiteral("/webplus-x8/Images/MR10005.smf"))) {
            m_themeAssets = root;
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

void TestPpp::aNamedThemeAssetIsResolvedAndAMetafileBecomesSvg()
{
    if (m_synthetic.isEmpty())
        QSKIP("no serif-linux checkout with serif/themeassets.py and serif/metafile.py");
    // Not a skip: the trees are committed (assets/theme-assets), so their
    // absence is a broken checkout and not a machine without Jan's media.
    QVERIFY2(!m_themeAssets.isEmpty(),
             "assets/theme-assets/webplus-x8/Images/MR10005.smf is missing from this tree");
    QString whyNot;
    if (!PppImport::available(&whyNot))
        QSKIP(qPrintable(whyNot));

    // A `.ppp` that *names* a picture without carrying it — Serif's own theme
    // backgrounds, social icons and placeholders are all linked out of its
    // install tree with nothing but the path kept. There is no such document
    // in the reader's corpus, so one is made here by rewriting a copy of the
    // corpus publication's resource: the path becomes an install-tree path
    // and the `Data=` that pointed at the embedded bytes goes away.
    //
    // And the picture named is one of the five `.smf` metafiles, so this is
    // both halves at once — the resolution and the conversion — which is also
    // the likeliest real case, five of the fourteen files being metafiles.
    QTemporaryDir work;
    QVERIFY(work.isValid());
    const QString themed = work.filePath(QStringLiteral("themed.ppp"));

    QString error;
    const QHash<QString, QByteArray> parts = Out::Zip::readAll(m_synthetic, &error);
    QVERIFY2(!parts.isEmpty(), qPrintable(error));
    QVERIFY(parts.contains(QStringLiteral("resources.xml")));

    QVector<Out::Zip::Entry> entries;
    for (const QString &name : Out::Zip::names(m_synthetic)) {
        Out::Zip::Entry entry;
        entry.name = name;
        entry.data = parts.value(name);
        if (name == QLatin1String("resources.xml")) {
            QString xml = QString::fromUtf8(entry.data);
            const QString before = xml;
            xml.replace(QRegularExpression(QStringLiteral("FileName=\"[^\"]*\" Data=\"[^\"]*\"")),
                        QStringLiteral("FileName=\"C:\\Program Files\\Serif\\WebPlus\\X8\\Images\\"
                                       "MR10005.smf\" Embedded=\"0\""));
            QVERIFY2(xml != before, "the corpus publication's resource is not shaped as expected");
            entry.data = xml.toUtf8();
        }
        entries.append(entry);
    }
    QVERIFY2(Out::Zip::writeFile(themed, entries, &error), qPrintable(error));

    // The helper would find the copy on its own, through the same list this
    // test searched. Naming the one that was found is what keeps the test from
    // depending on *which* of those places it came from.
    qputenv("SERIF_THEME_ASSETS", m_themeAssets.toUtf8());

    QScopedPointer<Publication> p(new Publication());
    const PppImport::Result r = PppImport::read(themed, p.data());
    if (!r.ok && r.error.contains(QStringLiteral("serif-linux")))
        QSKIP(qPrintable(r.error));
    QVERIFY2(r.ok, qPrintable(r.error));

    // Said out loud, because a picture that came from somewhere other than the
    // file the user opened should not look like one that was in it.
    QCOMPARE(r.themed, 1);

    QString source;
    Pic::Fit fit = Pic::Fit::ScaleToMaximum;
    for (int page = 0; page < p->pageCount() && source.isEmpty(); ++page) {
        p->setCurrentPageIndex(page);
        for (const PageObject &o : p->objects()) {
            if (o.type == ObjectType::Picture && !o.source.isEmpty()) {
                source = o.source;
                fit = o.picture.fit;
                break;
            }
        }
    }
    QVERIFY2(source.startsWith(QStringLiteral("asset:")),
             "the named picture did not come back as an embedded asset");
    const QString uri = p->asset(source.mid(6));

    // A metafile is a display list, not pixels: it comes across as vector.
    QVERIFY2(uri.startsWith(QStringLiteral("data:image/svg+xml;base64,")),
             qPrintable(uri.left(40)));
    const QString svg =
        QString::fromUtf8(QByteArray::fromBase64(uri.mid(uri.indexOf(QLatin1Char(',')) + 1)
                                                     .toLatin1()));
    QVERIFY(svg.contains(QStringLiteral("<svg")));
    QVERIFY(svg.contains(QStringLiteral("<path")));

    // And it has ink. `MR10005` names its fill by `SchemeIndex="6"`; the corpus
    // publication has no sixth scheme entry, so what lands is the baked
    // `#50484b` the file also carries. Either way there is a colour: a metafile
    // whose fill resolved to nothing would pass every check above and draw an
    // invisible band.
    QVERIFY2(svg.contains(QStringLiteral("fill=\"#")), qPrintable(svg.left(400)));

    // The size is in points, which is this application's unit, and carries no
    // unit suffix: `serif.metafile` writes `pt`, Qt reads `11.242pt` as 11 user
    // units and a browser reads it as 15, and one asset cannot mean two sizes.
    // Scaling by 96/72 the way the Python PAGEdesigner does — it works in
    // pixels — would lay every metafile out a third too large here.
    QVERIFY2(!svg.contains(QStringLiteral("pt\"")), qPrintable(svg.left(200)));
    QVERIFY(svg.contains(QStringLiteral("width=\"11.242\"")));
    QVERIFY(svg.contains(QStringLiteral("height=\"598.520\"")));

    // The frame is the publication's and the drawing's declared size is its
    // own, so the frame wins rather than cropping the band by a rounding error.
    QCOMPARE(fit, Pic::Fit::StretchToFit);

    // And the point of the whole exercise: the pixels come back. The asset is
    // put through the same reader the canvas uses, and the band's ink is in the
    // result — an SVG that parsed but drew nothing would pass every check above
    // and still be an empty frame on the page.
    const Pic::Bits bits = Pic::readDataUri(uri, QSize(64, 2048));
    QVERIFY2(bits.error.isEmpty(), qPrintable(bits.error));
    QVERIFY(!bits.image.isNull());
    QCOMPARE(bits.natural.toSize(), QSize(11, 598));
    bool inked = false;
    for (int y = 0; y < bits.image.height() && !inked; y += 8) {
        for (int x = 0; x < bits.image.width(); ++x) {
            if (qAlpha(bits.image.pixel(x, y)) > 0) {
                inked = true;
                break;
            }
        }
    }
    QVERIFY2(inked, "the metafile rendered to nothing");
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
