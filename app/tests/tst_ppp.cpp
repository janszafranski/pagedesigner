#include "SerifCorpus.h"
#include "TestEnvironment.h"

#include "doc/PagcFile.h"
#include "doc/PppImport.h"
#include "doc/Publication.h"
#include "out/Zip.h"
#include "pic/ImageStore.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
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
 *  the `serif-linux` reader and a `.ppp` to read. A run that cannot reach
 *  either **fails in `initTestCase()`** rather than skipping, because a silent
 *  skip is how a feature stops being tested and this file had six of them:
 *  see `SerifCorpus.h` for the measurement and for
 *  `PAGEDESIGNER_ALLOW_SKIPPED_CORPUS`, which is how a machine that genuinely
 *  has neither says so and gets the old skipping behaviour.
 */
class TestPpp : public QObject
{
    Q_OBJECT

    PAGEDESIGNER_TEST_ENVIRONMENT

private Q_SLOTS:
    void initTestCase();
    void theHelperShipsWithTheApplication();
    void aPublicationImports();
    void theImportIsANewUnsavedPublication();
    void theOriginalIsNotTouched();
    void aNamedThemeAssetIsResolvedAndAMetafileBecomesSvg();
    void bothAssetKindsSurviveASaveAndReopen();
    void everyEmbeddedPictureOfTheFixtureDraws();
    void anEmbeddedPictureThatWillNotDecodeIsReported();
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
    const QString fixtureInCorpus =
        QStringLiteral("corpus/synthetic/fixture-publication.ppp");

    // The two modules this test is about, as well as the fixture: an older
    // checkout of the reader has `pageplus.py` and not these.
    const QString reader = SerifCorpus::rootHolding(
        SerifCorpus::readerRoots(),
        {fixtureInCorpus, QStringLiteral("serif/themeassets.py"),
         QStringLiteral("serif/metafile.py")});
    if (!reader.isEmpty())
        m_synthetic = reader + QLatin1Char('/') + fixtureInCorpus;

    // The reader's own corpus first — wherever the search above found it, so
    // that `PAGEDESIGNER_SERIF_LINUX` moves every test in this file and not
    // only the two that read it directly. Then the same file under a checkout
    // the module test above rejects, and then Jan's archive. Any of the three
    // will do.
    const QString older = SerifCorpus::rootHolding(SerifCorpus::readerRoots(),
                                                   {fixtureInCorpus});
    const QStringList candidates = {
        m_synthetic,
        older.isEmpty() ? QString() : older + QLatin1Char('/') + fixtureInCorpus,
        SerifCorpus::filePath(
            SerifCorpus::archiveRoots(),
            QStringLiteral("documents/pagepublisher/untitled-publications/Publication1a.ppp")),
    };
    for (const QString &c : candidates) {
        if (!c.isEmpty()) {
            m_fixture = c;
            break;
        }
    }

    // And whichever checkout that was is the one the helper processes below
    // must read through as well.
    SerifCorpus::useReader(reader.isEmpty() ? older : reader);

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

    // And the guard (JAN-838). Said here, once, for the whole binary: the six
    // cases below that need one of these two used to skip one at a time, which
    // is how this suite came to report `5 passed, 6 skipped` and a pass with
    // `everyEmbeddedPictureOfTheFixtureDraws` — JAN-483's own regression test —
    // among the six.
    //
    // Both are required rather than announced: each is satisfied by a
    // `serif-linux` checkout, which is not Jan's private media and which
    // `PAGEDESIGNER_SERIF_LINUX_DIR` reaches whatever the run's `$HOME` is.
    QStringList required;
    if (m_fixture.isEmpty())
        required << QStringLiteral(
            "a .ppp to read — serif-linux's corpus/synthetic/fixture-publication.ppp, or "
            "Publication1a.ppp under Jan's archive (4 cases)");
    if (m_synthetic.isEmpty())
        required << QStringLiteral(
            "a serif-linux checkout with serif/themeassets.py and serif/metafile.py, whose "
            "corpus publication the theme-asset cases rewrite a copy of (2 cases)");
    const QByteArray verdict = SerifCorpus::verdict("tst_ppp", required);
    QVERIFY2(verdict.isEmpty(), verdict.constData());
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

namespace {

/** One placed picture, as both tests below want to see it: the data URI it
 *  draws and the fit it was placed with. */
struct Placed
{
    QString uri;
    Pic::Fit fit = Pic::Fit::ScaleToMaximum;
};

/** Every embedded picture in @a p, page order, resolved to the URI it draws.
 *  The asset keys themselves are not compared: the helper derives them from
 *  Python's `hash()`, which is salted per process, so the same picture read
 *  twice is the same bytes under a different name. */
QVector<Placed> placedPictures(Publication *p)
{
    QVector<Placed> out;
    const int current = p->currentPageIndex();
    for (int page = 0; page < p->pageCount(); ++page) {
        p->setCurrentPageIndex(page);
        for (const PageObject &o : p->objects()) {
            if (o.type != ObjectType::Picture
                || !o.source.startsWith(QStringLiteral("asset:")))
                continue;
            out.append({p->asset(o.source.mid(6)), o.picture.fit});
        }
    }
    p->setCurrentPageIndex(current);
    return out;
}

} // namespace

void TestPpp::bothAssetKindsSurviveASaveAndReopen()
{
    if (m_synthetic.isEmpty())
        QSKIP("no serif-linux checkout with serif/themeassets.py and serif/metafile.py");
    QVERIFY2(!m_themeAssets.isEmpty(),
             "assets/theme-assets/webplus-x8/Images/MR10005.smf is missing from this tree");
    QString whyNot;
    if (!PppImport::available(&whyNot))
        QSKIP(qPrintable(whyNot));

    // One publication carrying **both** kinds, each on its own, which is the
    // case the test above does not reach: there the single picture is a named
    // theme asset *and* a metafile, so a break in either plain path — raster
    // theme assets resolving, embedded metafiles converting — would still pass
    // it. Here the social icon proves resolution without conversion and the
    // embedded band proves conversion without resolution.
    //
    // Then the whole thing is saved and reopened, because an import that draws
    // and a `.pagc` that keeps what was drawn are two different claims: the
    // pictures live in the publication's asset table, and a `.ppp` is gone from
    // the import's point of view the moment it is read.
    QTemporaryDir work;
    QVERIFY(work.isValid());
    const QString both = work.filePath(QStringLiteral("both.ppp"));

    QString error;
    const QHash<QString, QByteArray> parts = Out::Zip::readAll(m_synthetic, &error);
    QVERIFY2(!parts.isEmpty(), qPrintable(error));

    const QString band = m_themeAssets
        + QStringLiteral("/webplus-x8/Images/MR10005.smf");
    QFile bandFile(band);
    QVERIFY2(bandFile.open(QIODevice::ReadOnly), qPrintable(band));
    const QByteArray bandBytes = bandFile.readAll();
    QVERIFY(!bandBytes.isEmpty());

    QVector<Out::Zip::Entry> entries;
    bool rewroteResources = false;
    bool rewroteSpread = false;
    for (const QString &name : Out::Zip::names(m_synthetic)) {
        Out::Zip::Entry entry;
        entry.name = name;
        entry.data = parts.value(name);
        if (name == QLatin1String("resources.xml")) {
            // Two resources where the corpus has one: the first keeps nothing
            // but an install-tree path (`Embedded="0"`, no `Data=`), the second
            // names a member of this container.
            QString xml = QString::fromUtf8(entry.data);
            static const QRegularExpression resource(
                QStringLiteral("<_object _id=\"700\"[^>]*/>"));
            const QRegularExpressionMatch m = resource.match(xml);
            QVERIFY2(m.hasMatch(), "the corpus publication's resource is not shaped as expected");
            xml.replace(m.capturedStart(), m.capturedLength(),
                        QStringLiteral(
                            "<_object _id=\"700\" _class=\"BitmapResource\" FileName=\""
                            "C:\\Program Files\\Serif\\WebPlus\\X8\\Images\\"
                            "Alleberry_twitter.png\" Embedded=\"0\" OriginalSize=\"34,34\""
                            " Width=\"34\" Height=\"34\"/>"
                            "<_object _id=\"701\" _class=\"BitmapResource\" FileName=\"band.smf\""
                            " Data=\"_bin_images\\band.smf\" OriginalSize=\"11,598\""
                            " Width=\"11\" Height=\"598\"/>"));
            entry.data = xml.toUtf8();
            rewroteResources = true;
        } else if (name == QLatin1String("spreads/1.xml")) {
            // A second picture frame beside the corpus one, showing the
            // metafile. Placed elsewhere on the page so a reader that dropped
            // the transforms could not pass by stacking them.
            QString xml = QString::fromUtf8(entry.data);
            const QString frame =
                QStringLiteral("<BitmapResource _ref=\"700\"/></_item>");
            QVERIFY2(xml.contains(frame), "the corpus spread's picture frame has moved");
            xml.replace(frame,
                        frame
                            + QStringLiteral(
                                "<_item _class=\"BitmapObject\" BBox=\"0,0,11000,598000\""
                                " Transform=\"_arr_d:6:1;0;100000;0;1;100000\">"
                                "<BitmapResource _ref=\"701\"/></_item>"));
            entry.data = xml.toUtf8();
            rewroteSpread = true;
        }
        entries.append(entry);
    }
    QVERIFY(rewroteResources);
    QVERIFY(rewroteSpread);

    Out::Zip::Entry metafile;
    metafile.name = QStringLiteral("images/band.smf");
    metafile.data = bandBytes;
    entries.append(metafile);
    QVERIFY2(Out::Zip::writeFile(both, entries, &error), qPrintable(error));

    qputenv("SERIF_THEME_ASSETS", m_themeAssets.toUtf8());

    QScopedPointer<Publication> p(new Publication());
    const PppImport::Result r = PppImport::read(both, p.data());
    if (!r.ok && r.error.contains(QStringLiteral("serif-linux")))
        QSKIP(qPrintable(r.error));
    QVERIFY2(r.ok, qPrintable(r.error));

    // One of the two came from outside the file. The embedded metafile does
    // not count: it was in the container, like any other picture.
    QCOMPARE(r.themed, 1);

    const QVector<Placed> imported = placedPictures(p.data());
    QCOMPARE(imported.size(), 2);

    // Save and reopen, then the same two pictures again — byte for byte, since
    // an asset that lost a chunk would still start `data:image/...`.
    const QString saved = work.filePath(QStringLiteral("both.pagc"));
    QVERIFY2(PagcFile::write(saved, p.data(), &error), qPrintable(error));

    QScopedPointer<Publication> reopened(new Publication());
    const PagcFile::ReadResult back = PagcFile::read(saved, reopened.data());
    QVERIFY2(back.ok, qPrintable(back.error));

    const QVector<Placed> after = placedPictures(reopened.data());
    QCOMPARE(after.size(), imported.size());
    for (int i = 0; i < after.size(); ++i) {
        QCOMPARE(after.at(i).uri, imported.at(i).uri);
        QCOMPARE(after.at(i).fit, imported.at(i).fit);
    }

    // And each kind is what it should be, in the reopened publication rather
    // than the imported one — the raster as pixels at the size the file on
    // Serif's install tree is, the metafile as vector at its own declared
    // size, stretched because that size is the drawing's and not the frame's.
    int rasters = 0;
    int vectors = 0;
    for (const Placed &placed : after) {
        const Pic::Bits bits = Pic::readDataUri(placed.uri, QSize(1024, 2048));
        QVERIFY2(bits.error.isEmpty(), qPrintable(bits.error));
        QVERIFY(!bits.image.isNull());
        if (placed.uri.startsWith(QStringLiteral("data:image/png;base64,"))) {
            ++rasters;
            // Pixels, not points: the icon is 34×34 and declares 3779 pixels
            // per metre in its `pHYs` chunk, which is 95.99 dpi, so its natural
            // size is 25.5 points and not 34. Both are checked, because the two
            // claims are different — the pixel size says the asset came back
            // whole, the point size says it will be laid out at the size Serif
            // drew it rather than a third too large.
            QCOMPARE(bits.pixels, QSize(34, 34));
            QCOMPARE(bits.image.size(), QSize(34, 34));
            QVERIFY2(qAbs(bits.natural.width() - 25.5) < 0.1
                         && qAbs(bits.natural.height() - 25.5) < 0.1,
                     qPrintable(QStringLiteral("natural %1×%2 points, expected 25.5×25.5")
                                    .arg(bits.natural.width())
                                    .arg(bits.natural.height())));
            QCOMPARE(placed.fit, Pic::Fit::ScaleToMaximum);
        } else if (placed.uri.startsWith(QStringLiteral("data:image/svg+xml;base64,"))) {
            ++vectors;
            QCOMPARE(bits.natural.toSize(), QSize(11, 598));
            QCOMPARE(placed.fit, Pic::Fit::StretchToFit);
        } else {
            QFAIL(qPrintable(placed.uri.left(40)));
        }
    }
    QCOMPARE(rasters, 1);
    QCOMPARE(vectors, 1);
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
