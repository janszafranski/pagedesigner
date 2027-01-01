#include "TestEnvironment.h"

#include "asset/Assets.h"
#include "asset/BrandKit.h"
#include "asset/Design.h"
#include "asset/Banner.h"
#include "asset/Gallery.h"
#include "asset/HowTo.h"
#include "asset/Online.h"
#include "asset/PagePlusPack.h"
#include "asset/Templates.h"
#include "UiSpec.h"
#include "doc/Credits.h"
#include "doc/ObjectStyle.h"
#include "doc/PagcFile.h"
#include "doc/Publication.h"
#include "pic/ImageStore.h"
#include "pic/Picture.h"
#include "text/Story.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include <QTest>

#include <functional>

using namespace Asset;

/** The asset, gallery and template model — parity section K's first half.
 *
 *  The running window's half (the Startup Assistant, the three rail overlays,
 *  the Options dialog, the Help menu) is in tst_window. This file is the
 *  model: what is in the browsers, what a design puts on a page, what a
 *  template makes, and what survives being written down and read back.
 *
 *  Every design in the application is **generated** (docs/CLEAN-ROOM.md), so
 *  "the same name gives the same design" is an assertion here rather than a
 *  property of a resource file, and it is asserted.
 */
class TestAssets : public QObject
{
    Q_OBJECT

    PAGEDESIGNER_TEST_ENVIRONMENT

private Q_SLOTS:
    void initTestCase();

    // --- the design, which all four browsers are made of ---
    void aDesignPlacesItsObjectsAndItsWords();
    void aPlacedDesignIsOneGroup();
    void placedWordsAreInTheirStoryAndLayOut();
    void aDesignScalesWholeIntoABox();
    void aDesignSurvivesBeingWrittenDownAndReadBack();
    void aPageBecomesADesignAndGoesBackOnAPage();
    void aPreviewIsDrawnByThePageRenderer();

    // --- the Asset Browser ---
    void everyCategoryHasItemsAndEveryItemAPack();
    void everyAssetResolvesToADesignOrIsAStyle();
    void anAssetIsTheSameDesignEveryTime();
    void everyFrameAndStyleHasItsOwnPreview();
    void searchFindsByNameByPackAndByKeyword();
    void aBackgroundCoversThePageAndGoesToTheBack();
    void aBackgroundOfSeveralObjectsIsScaledAsOne();
    void aPlacedPictureAssetShowsTheWholeOfItself();
    void aPreviewKeepsTheWholeOfAnOutline();
    void aStyleIsAppliedRatherThanPlaced();
    void myDesignsAreKeptOnDiskAndComeBack();
    void anOnlineLicenceSaysWhetherItAsksForCredit();
    void aPublicationCarriesItsOwnDesigns();

    // --- the brand kit (JAN-1086) ---
    void aBrandKitIsKeptOnDiskAndComesBack();
    void aBrandKitIsExportedAndImportedAsOneFile();
    void aBrandKitIsUsedInTwoDifferentPublications();

    // --- the Gallery ---
    void theGalleryOffersLogosFlashesAndFrames();
    void aGalleryItemIsSeveralObjectsGrouped();
    void theSuitesBannersAreInTheGalleryAndInsertAsAPicture();
    void theUsersOwnGalleryItemsRoundTrip();

    // --- design templates ---
    void theEighteenTemplatesAreAllThere();
    void everyTemplateMakesAPublicationAtItsOwnSize();
    void noTemplateHeadlineRunsIntoTheWordsBelowIt();
    void aTemplateCarriesItsOwnSchemeAndObjectsUseNumbers();
    void templateSearchReachesNamesKindsAndPageSizes();
    void aTemplateWithPicturesHasPlaceholdersToFill();

    // --- theme layouts ---
    void everySchemeIsAThemeWithATypePairing();
    void severalLayoutsBecomeSeveralPagesInOneTheme();
    void aThemeRepaintsALayoutWithoutRedrawingIt();

    // --- the user's own templates ---
    void savingATemplateMakesOneThatOpens();
    void aCategoryIsAFolderAndTheGalleryGroupsByIt();
    void importingATemplateCopiesItInAndLeavesTheOriginal();

    // --- a folder of the user's own (the My Templates route, JAN-285) ---
    void anUnsetMissingEmptyAndFilledFolderAreFourDifferentThings();
    void aFolderIsWalkedAndGroupedTheWayTheLibrariesNameTheirFiles();
    void aPackNameIsNotRepeatedInEveryTemplateUnderIt();
    void theChainIsEveryFolderHeFiledItUnderAndNotJustTheLast();
    void aPreviewIsFoundInTheParallelGalleryTreeSerifShipped();
    void aFolderTemplatePreviewIsOnlyEverACheapOne();

    // --- the 698 ---
    void thePagePlusPackIsReadFromTheArchiveAndNeverShipped();
    void thePagePlusCatalogueTreeAndSearchWork();

    // --- How To ---
    void everyHowToTopicHasStepsAndMostHaveAnAction();
    void howToSearchFindsATopicByWhatItIsFor();
    void everyHowToTopicHasAPictureInBothThemes();
    void everyToolPanelAndMenuHasAHowToTopic();

    // --- the icon set ---
    void everyElementOfEveryIconDrawsSomething();

private:
    /** A scratch home, so the tests that write My Designs, the gallery and the
     *  user's templates cannot touch Jan's own. */
    QString m_home;
};

void TestAssets::initTestCase()
{
    m_home = QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/assets-home");
    QDir(m_home).removeRecursively();
    QVERIFY(QDir().mkpath(m_home));
    // Both, because QStandardPaths::AppDataLocation is built out of
    // XDG_DATA_HOME on this platform and out of HOME where that is unset — and
    // Jan's own session sets XDG_CONFIG_HOME to something unusual, which is
    // exactly the mistake JAN-78 was about.
#ifdef Q_OS_WIN
    // Windows takes these from its known folders and not from XDG, and test
    // mode is the one redirect it has: a `qttest` tree beside the person's own
    // (JAN-1145). Emptied first, as m_home is.
    QStandardPaths::setTestModeEnabled(true);
    const QString data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QVERIFY2(data.contains(QStringLiteral("/qttest/")), qPrintable(data));
    QDir(data).removeRecursively();
#else
    QStandardPaths::setTestModeEnabled(false);
    qputenv("XDG_DATA_HOME", (m_home + QStringLiteral("/share")).toUtf8());
    qputenv("XDG_CONFIG_HOME", (m_home + QStringLiteral("/config")).toUtf8());
    QVERIFY(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                .startsWith(m_home));
#endif
}

// ------------------------------------------------------------------ design

void TestAssets::aDesignPlacesItsObjectsAndItsWords()
{
    Design design;
    design.box = QSizeF(200, 100);

    Doc::PageObject panel;
    panel.type = Doc::ObjectType::Rectangle;
    panel.box = QRectF(0, 0, 200, 40);
    design.add(panel);

    Doc::PageObject text;
    text.type = Doc::ObjectType::TextFrame;
    text.box = QRectF(10, 50, 180, 40);
    Words words;
    words.text = QStringLiteral("One\nTwo");
    words.character.size = 18;
    words.character.bold = true;
    design.add(text, words);

    Doc::Publication p;
    const QStringList ids = place(&p, design, QPointF(72, 144));
    QCOMPARE(ids.size(), 2);

    const Doc::PageObject *placedPanel = p.object(ids.first());
    QVERIFY(placedPanel);
    QCOMPARE(placedPanel->box, QRectF(72, 144, 200, 40));

    // The words became a story of their own, two paragraphs, set in the
    // design's formats. A text frame with its words in `PageObject::text`
    // would not be editable or reflowable, which is why `place()` makes a
    // story instead.
    const Doc::PageObject *placedText = p.object(ids.at(1));
    QVERIFY(placedText);
    QVERIFY(!placedText->storyId.isEmpty());
    const Text::Story *story = p.story(placedText->storyId);
    QVERIFY(story);
    QCOMPARE(story->paragraphCount(), 2);
    QCOMPARE(story->paragraphs.first().text, QStringLiteral("One"));
    QVERIFY(!story->paragraphs.first().runs.isEmpty());
    QCOMPARE(story->paragraphs.first().runs.first().format.size.value_or(0), 18.0);
    QCOMPARE(story->paragraphs.first().runs.first().format.bold.value_or(false), true);
}

void TestAssets::aPlacedDesignIsOneGroup()
{
    const Design logo = galleryDesign(galleryItem(QStringLiteral("logos/mark-and-name")));
    QVERIFY(logo.objects.size() > 1);

    Doc::Publication p;
    const QStringList ids = place(&p, logo, QPointF(20, 20));
    QCOMPARE(ids.size(), logo.objects.size());

    // Dropping a logo onto a page has to give you a logo and not three loose
    // shapes, so the objects arrive grouped.
    const Doc::PageObject *first = p.object(ids.first());
    QVERIFY(first);
    QVERIFY(!first->groupId.isEmpty());
    for (const QString &id : ids)
        QCOMPARE(p.object(id)->groupId, first->groupId);
}

void TestAssets::placedWordsAreInTheirStoryAndLayOut()
{
    // Two faults that a "the story exists and has the right paragraphs" test
    // cannot see, and that the first screenshots of this phase showed at once:
    // every template's panels were there and none of its words were.
    QScopedPointer<Doc::Publication> p(createFromTemplate(QStringLiteral("poster-event")));
    QVERIFY(!p.isNull());

    int laidOut = 0;
    for (const Doc::PageObject &o : p->currentPage().objects) {
        if (!Doc::isTextual(o.type) || o.storyId.isEmpty())
            continue;
        const Text::Story *story = p->story(o.storyId);
        QVERIFY(story);
        // 1. The frame has to be **in** the story, not merely pointing at it.
        //    The flow lays a story out through the frames it lists, so a story
        //    with none lays nothing out and the words are invisible.
        QVERIFY2(story->frames.contains(o.id), qPrintable(o.id));
        // 2. And it has to come out as lines with something in them.
        const Text::Result &result = p->layoutFor(o.storyId);
        QVERIFY2(!result.allLines().isEmpty(), qPrintable(story->plainText().left(30)));
        ++laidOut;
    }
    QVERIFY2(laidOut >= 4, qPrintable(QString::number(laidOut)));

    // Artistic text shrinks rather than overflowing — "scales as artwork".
    // The poster's headline is two lines in a box that one line of its
    // authored size fills, so the second line only survives because of it.
    for (const Doc::PageObject &o : p->currentPage().objects) {
        if (o.type != Doc::ObjectType::ArtisticText || o.storyId.isEmpty())
            continue;
        const Text::Story *story = p->story(o.storyId);
        if (story->paragraphCount() < 2)
            continue;
        QVERIFY2(p->layoutFor(o.storyId).allLines().size() >= story->paragraphCount(),
                 qPrintable(story->plainText()));
        QVERIFY(!p->storyOverflows(o.storyId));
    }
}

void TestAssets::noTemplateHeadlineRunsIntoTheWordsBelowIt()
{
    // JAN-1146: the event poster's "Summer / Festival" is two lines of 69pt in
    // a 135pt box. Artistic text's box hugs its text, so unless the type came
    // down to fit the box first, the box grew to 208pt and "Festival" was
    // drawn over "Live music, street food…" — on every desktop, not only
    // Wayland. The designs keep their words apart, so a headline that ends
    // up over another text object has grown out of the room it was given.
    for (const Template &one : templates()) {
        QScopedPointer<Doc::Publication> p(createFromTemplate(one.id));
        QVERIFY2(!p.isNull(), qPrintable(one.id));
        const QList<Doc::PageObject> &objects = p->currentPage().objects;
        for (const Doc::PageObject &headline : objects) {
            if (headline.type != Doc::ObjectType::ArtisticText)
                continue;
            QVERIFY2(!p->storyOverflows(headline.storyId), qPrintable(one.id));
            for (const Doc::PageObject &other : objects) {
                if (other.id == headline.id || !Doc::isTextual(other.type)
                    || other.storyId.isEmpty())
                    continue;
                const QRectF both =
                    headline.box.normalized().intersected(other.box.normalized());
                if (!both.isEmpty()) {
                    const auto where = [](const QRectF &r) {
                        return QStringLiteral("[%1,%2 %3x%4]")
                            .arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
                    };
                    QFAIL(qPrintable(
                        QStringLiteral("%1: \"%2\" %3 overlaps \"%4\" %5")
                            .arg(one.id, p->story(headline.storyId)->plainText().simplified(),
                                 where(headline.box),
                                 p->story(other.storyId)->plainText().left(30),
                                 where(other.box))));
                }
            }
        }
    }
    // And the poster's own headline is still two lines, and big.
    QScopedPointer<Doc::Publication> poster(createFromTemplate(QStringLiteral("poster-event")));
    int headlines = 0;
    for (const Doc::PageObject &o : poster->currentPage().objects) {
        if (o.type != Doc::ObjectType::ArtisticText
            || !poster->story(o.storyId)->plainText().startsWith(QLatin1String("Summer")))
            continue;
        QCOMPARE(poster->layoutFor(o.storyId).allLines().size(), 2);
        QVERIFY2(o.box.height() <= 135.0 + 1.0, qPrintable(QString::number(o.box.height())));
        QVERIFY2(o.box.height() > 100.0, qPrintable(QString::number(o.box.height())));
        ++headlines;
    }
    QCOMPARE(headlines, 1);
}

void TestAssets::aDesignScalesWholeIntoABox()
{
    Design design;
    design.box = QSizeF(200, 100);
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(20, 10, 160, 80);
    design.add(o);

    Doc::Publication p;
    // Half the width and a quarter the height: the fit is uniform, so the
    // scale is the smaller of the two and a logo is never stretched.
    const QStringList ids = place(&p, design, QPointF(0, 0), QSizeF(100, 100));
    const Doc::PageObject *placed = p.object(ids.first());
    QVERIFY(placed);
    QCOMPARE(placed->box, QRectF(10, 5, 80, 40));
}

void TestAssets::aDesignSurvivesBeingWrittenDownAndReadBack()
{
    const Design before = templateDesign(QStringLiteral("card-classic"));
    QVERIFY(!before.isEmpty());

    const Design after = fromJson(toJson(before));
    QCOMPARE(after.objects.size(), before.objects.size());
    QCOMPARE(after.box, before.box);
    QCOMPARE(after.text.size(), before.text.size());
    for (int i = 0; i < before.objects.size(); ++i) {
        QCOMPARE(after.objects.at(i).type, before.objects.at(i).type);
        QCOMPARE(after.objects.at(i).box, before.objects.at(i).box);
    }
    for (auto it = before.text.cbegin(); it != before.text.cend(); ++it)
        QCOMPARE(after.text.value(it.key()).text, it->text);
}

void TestAssets::aPageBecomesADesignAndGoesBackOnAPage()
{
    Doc::Publication source;
    const QString frame = source.addTextFrame(QRectF(40, 60, 200, 80));
    QVERIFY(!frame.isEmpty());
    Text::Story story = *source.storyForFrame(frame);
    story.paragraphs = {Text::Paragraph()};
    story.paragraphs[0].text = QStringLiteral("Captured");
    source.setStory(story);

    // A selection is captured relative to its own bounding box, so it can be
    // dropped anywhere.
    const Design captured = fromPage(&source, 0, {frame});
    QCOMPARE(captured.objects.size(), 1);
    QCOMPARE(captured.objects.first().box, QRectF(0, 0, 200, 80));
    QCOMPARE(captured.text.value(0).text, QStringLiteral("Captured"));

    Doc::Publication target;
    const QStringList ids = place(&target, captured, QPointF(10, 10));
    QCOMPARE(ids.size(), 1);
    const Doc::PageObject *placed = target.object(ids.first());
    QVERIFY(placed);
    QCOMPARE(placed->box, QRectF(10, 10, 200, 80));
    QCOMPARE(target.storyForFrame(ids.first())->plainText(), QStringLiteral("Captured"));

    // A whole page keeps its own coordinates, because a page layout's layout
    // is where things are on the page.
    const Design whole = fromPage(&source, 0);
    QCOMPARE(whole.box, source.setup().size());
    QCOMPARE(whole.objects.first().box, QRectF(40, 60, 200, 80));
}

void TestAssets::aPreviewIsDrawnByThePageRenderer()
{
    const Design design = templateDesign(QStringLiteral("poster-event"));
    QVERIFY(!design.isEmpty());

    const QImage withPaper = preview(design, QSize(90, 120), true);
    QCOMPARE(withPaper.size(), QSize(90, 120));
    QVERIFY(!withPaper.isNull());

    // And it is not a blank rectangle: something was actually drawn.
    QSet<QRgb> colours;
    for (int y = 0; y < withPaper.height(); y += 3) {
        for (int x = 0; x < withPaper.width(); x += 3)
            colours.insert(withPaper.pixel(x, y));
    }
    QVERIFY2(colours.size() > 3, qPrintable(QStringLiteral("only %1 colours").arg(colours.size())));

    // Without paper the background is transparent, which is what an asset
    // swatch wants over a panel of any colour.
    const QImage bare = preview(design, QSize(90, 120), false);
    QVERIFY(bare.hasAlphaChannel());
    QCOMPARE(qAlpha(bare.pixel(0, 0)), 0);

    // And a design painted entirely in **scheme numbers** still draws. The
    // scratch publication a preview is rendered on has to be given a scheme,
    // because a number means nothing without one — without it every generated
    // asset's swatch came out blank, which is what the first screenshots of
    // this phase showed.
    const Design graphic =
        Asset::design(Asset::item(QStringLiteral("graphics/ribbon-plain")));
    QVERIFY(!graphic.isEmpty());
    const QImage swatch = preview(graphic, QSize(72, 72), false);
    int painted = 0;
    for (int y = 0; y < swatch.height(); ++y) {
        for (int x = 0; x < swatch.width(); ++x) {
            if (qAlpha(swatch.pixel(x, y)) > 8)
                ++painted;
        }
    }
    QVERIFY2(painted > swatch.width() * swatch.height() / 10,
             qPrintable(QStringLiteral("only %1 pixels of %2 were painted")
                            .arg(painted)
                            .arg(swatch.width() * swatch.height())));
}

// ----------------------------------------------------------- asset browser

void TestAssets::everyCategoryHasItemsAndEveryItemAPack()
{
    QCOMPARE(categories().size(), 8);
    for (Category category : categories()) {
        QVERIFY(!categoryName(category).isEmpty());
        QCOMPARE(categoryFromToken(categoryToken(category)), category);
        if (isUserSupplied(category))
            continue; // whatever the user has, which may be nothing
        const QVector<Item> list = items(category);
        QVERIFY2(!list.isEmpty(), qPrintable(categoryName(category)));
        for (const Item &item : list) {
            QVERIFY2(!item.name.isEmpty(), qPrintable(item.key));
            QVERIFY2(!item.pack.isEmpty(), qPrintable(item.key));
            QCOMPARE(item.category, category);
            // The key round-trips, which is what lets a publication or a
            // preference name an asset.
            QCOMPARE(Asset::item(item.key).key, item.key);
        }
    }
    QVERIFY(packs().size() > 5);
}

void TestAssets::everyAssetResolvesToADesignOrIsAStyle()
{
    for (Category category : categories()) {
        if (isUserSupplied(category))
            continue;
        for (const Item &item : items(category)) {
            const Design one = design(item);
            QVERIFY2(!one.isEmpty(), qPrintable(item.key));
            QVERIFY2(one.box.width() > 0 && one.box.height() > 0, qPrintable(item.key));
            // And it draws *something*: a cell in the grid that came out blank
            // is a generated asset whose generator does not work, or a scheme
            // colour with no scheme to resolve it.
            const QImage cell = thumbnail(item, QSize(64, 64));
            QVERIFY2(!cell.isNull(), qPrintable(item.key));
            int painted = 0;
            for (int y = 0; y < cell.height(); y += 2) {
                for (int x = 0; x < cell.width(); x += 2) {
                    if (qAlpha(cell.pixel(x, y)) > 8)
                        ++painted;
                }
            }
            QVERIFY2(painted > 16, qPrintable(item.key));
        }
    }
}

void TestAssets::everyFrameAndStyleHasItsOwnPreview()
{
    // JAN-1117: seven of the twelve photo borders drew exactly like a frame
    // with no border, or like the plain band, and all 35 styles drew the same
    // rounded rectangle. A preview that is byte-for-byte another's is an asset
    // the user cannot tell apart from it — in the Assets panel and in the book.
    for (Category category : {Category::PictureFrames, Category::Styles}) {
        QHash<QByteArray, QString> seen;
        for (const Item &item : items(category)) {
            // Jan's own packs draw from Serif's thumbnails, not from us.
            if (item.key.section(QLatin1Char('/'), 1).startsWith(QLatin1String("pack:")))
                continue;
            const QImage cell = thumbnail(item, QSize(160, 120))
                                    .convertToFormat(QImage::Format_ARGB32);
            QVERIFY2(!cell.isNull(), qPrintable(item.key));
            const QByteArray bytes(reinterpret_cast<const char *>(cell.constBits()),
                                   int(cell.sizeInBytes()));
            const QString twin = seen.value(bytes);
            QVERIFY2(twin.isEmpty(),
                     qPrintable(item.key + QStringLiteral(" draws exactly like ") + twin));
            seen.insert(bytes, item.key);
        }
        QVERIFY(seen.size() > 10);
    }
}

void TestAssets::anAssetIsTheSameDesignEveryTime()
{
    // Nothing is a resource file, so this is the property that replaces "the
    // file on disk does not change".
    for (const Item &item : items(Category::Graphics)) {
        const QByteArray first = QJsonDocument(toJson(design(item))).toJson();
        const QByteArray second = QJsonDocument(toJson(design(item))).toJson();
        QCOMPARE(first, second);
    }
}

void TestAssets::searchFindsByNameByPackAndByKeyword()
{
    // Nothing typed is not a search.
    QVERIFY(search(QString()).isEmpty());
    QVERIFY(search(QStringLiteral("   ")).isEmpty());

    // By name.
    const QVector<Item> ribbons = search(QStringLiteral("ribbon"));
    QVERIFY(!ribbons.isEmpty());
    for (const Item &item : ribbons) {
        QVERIFY((item.name + item.pack + item.keywords.join(QString())).toLower().contains(
            QStringLiteral("ribbon")));
    }

    // By keyword that is not in the name — "pointer" is a keyword of Arrow
    // Right, which does not say "pointer" anywhere a person can see.
    bool foundArrow = false;
    for (const Item &item : search(QStringLiteral("pointer"))) {
        if (item.key == QStringLiteral("graphics/arrow-right"))
            foundArrow = true;
    }
    QVERIFY(foundArrow);

    // Every word has to match, so two words narrow rather than widen.
    QVERIFY(search(QStringLiteral("arrow badge")).size()
            < search(QStringLiteral("arrow")).size());
}

void TestAssets::aBackgroundCoversThePageAndGoesToTheBack()
{
    Doc::Publication p;
    const QString existing = p.addObject([] {
        Doc::PageObject o;
        o.type = Doc::ObjectType::Rectangle;
        o.box = QRectF(10, 10, 50, 50);
        return o;
    }());

    const Item background = Asset::item(QStringLiteral("backgrounds/gradient-wash-down"));
    QVERIFY(!background.isNull());
    const QStringList ids = insert(&p, background, QPointF(300, 300));
    QCOMPARE(ids.size(), 1);

    const Doc::PageObject *placed = p.object(ids.first());
    QVERIFY(placed);
    // Where the pointer was is irrelevant: a background is the page.
    QCOMPARE(placed->box, QRectF(QPointF(0, 0), p.setup().size()));
    QCOMPARE(p.currentPage().objects.first().id, ids.first());
    QCOMPARE(p.currentPage().objects.last().id, existing);
}

void TestAssets::aBackgroundOfSeveralObjectsIsScaledAsOne()
{
    // JAN-983, Jan's PAGE-1. A Serif pack background is a square design, a
    // base with a pattern laid over it. Only the base used to be sized to
    // the page; the pattern stayed square and was cut off down the right
    // and along the bottom of an A4 page. Now all of it is scaled by one
    // factor that covers the page.
    Design square;
    square.box = QSizeF(864, 864);
    Doc::PageObject base;
    base.type = Doc::ObjectType::Rectangle;
    base.box = QRectF(0, 0, 864, 864);
    square.add(base);
    Doc::PageObject pattern;
    pattern.type = Doc::ObjectType::Rectangle;
    pattern.box = QRectF(432, 432, 432, 432); // the bottom-right quarter
    square.add(pattern);

    Doc::Publication p;
    const QSizeF page = p.setup().size();
    QVERIFY(page.height() > page.width()); // portrait, so the square must be scaled up
    const QStringList ids = placeBackground(&p, square);
    QCOMPARE(ids.size(), 2);
    const QRectF b = p.object(ids.at(0))->box;
    const QRectF q = p.object(ids.at(1))->box;
    const double s = page.height() / 864.0;
    // Covers the page, centred, and the two objects kept their relation.
    QVERIFY(b.contains(QRectF(QPointF(0, 0), page).adjusted(0.5, 0.5, -0.5, -0.5)));
    QVERIFY(qAbs(b.center().x() - page.width() / 2) < 0.5);
    QVERIFY(qAbs(b.center().y() - page.height() / 2) < 0.5);
    QVERIFY(qAbs(b.width() - 864 * s) < 0.5);
    QVERIFY(qAbs(q.width() - 432 * s) < 0.5);
    QVERIFY(qAbs(q.bottomRight().x() - b.bottomRight().x()) < 0.5);
    QVERIFY(qAbs(q.bottomRight().y() - b.bottomRight().y()) < 0.5);
}

void TestAssets::aPlacedPictureAssetShowsTheWholeOfItself()
{
    // JAN-983, Jan's PAGE-1: a picture placed from Assets shows the whole of
    // itself even when its frame is reshaped, the way Python's JAN-754 does.
    // A picture's own default, Fill, would crop it.
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("wide.png"));
    QImage wide(200, 100, QImage::Format_ARGB32);
    wide.fill(Qt::red);
    QVERIFY(wide.save(path));

    Item picture;
    picture.category = Category::Pictures;
    picture.key = QStringLiteral("pictures/") + path;
    picture.name = QStringLiteral("wide");
    picture.payload = path;

    Doc::Publication p;
    const QStringList ids = insert(&p, picture, QPointF(50, 50));
    QCOMPARE(ids.size(), 1);
    Doc::PageObject o = *p.object(ids.first());
    QCOMPARE(o.type, Doc::ObjectType::Picture);
    QCOMPARE(o.picture.fit, Pic::Fit::ScaleToMinimum);

    // Squared up, the whole picture is still inside the frame.
    o.box.setHeight(o.box.width());
    const QRectF frame(QPointF(0, 0), o.box.size());
    const QRectF content =
        Pic::contentRect(frame, Doc::pictureNaturalSize(&p, o), o.picture);
    QVERIFY2(frame.adjusted(-0.5, -0.5, 0.5, 0.5).contains(content),
             qPrintable(QStringLiteral("content %1x%2 in a %3x%4 frame")
                            .arg(content.width())
                            .arg(content.height())
                            .arg(frame.width())
                            .arg(frame.height())));
}

void TestAssets::aPreviewKeepsTheWholeOfAnOutline()
{
    // JAN-983, Jan's PAGE-1. An outline is centred on the edge of its box,
    // and a swatch drawn on a page exactly the box's size lost the outer half
    // of it on every side. A 100pt square with a 10pt black line, drawn at
    // 1:1, has to show 10px of line down its left edge rather than 5.
    Design ring;
    ring.box = QSizeF(100, 100);
    Doc::PageObject square;
    square.type = Doc::ObjectType::Rectangle;
    square.box = QRectF(0, 0, 100, 100);
    square.line = Ink::Stroke::solidRgb(Qt::black, 10);
    ring.add(square);

    const QImage swatch = preview(ring, QSize(110, 110), /*paper=*/false);
    QVERIFY(!swatch.isNull());
    const int y = swatch.height() / 2;
    int x = 0;
    while (x < swatch.width() && qAlpha(swatch.pixel(x, y)) < 128)
        ++x;
    int run = 0;
    while (x + run < swatch.width() && qAlpha(swatch.pixel(x + run, y)) >= 128)
        ++run;
    QVERIFY2(run >= 9, qPrintable(QStringLiteral("the left side of the line is %1px").arg(run)));
}

void TestAssets::aStyleIsAppliedRatherThanPlaced()
{
    Doc::Publication p;
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(0, 0, 100, 100);
    const QString id = p.addObject(o);

    const QVector<Item> styles = items(Category::Styles);
    QVERIFY(!styles.isEmpty());
    const Item style = styles.first();

    // With nothing selected it is not an insertion and nothing is placed.
    QVERIFY(insert(&p, style, QPointF(0, 0)).isEmpty());
    QCOMPARE(p.currentPage().objects.size(), 1);

    // With a selection it applies, by name — so redefining the style would
    // repaint the object (parity H).
    const QStringList changed = insert(&p, style, QPointF(0, 0), {id});
    QCOMPARE(changed, QStringList{id});
    QCOMPARE(p.object(id)->objectStyle, style.payload);
    QCOMPARE(p.currentPage().objects.size(), 1);

    // And it looks like the style, not only carries its name (JAN-1117): the
    // preset is adopted into the publication and its attributes are applied.
    const Doc::ObjectStyle *adopted = p.objectStyle(style.payload);
    QVERIFY(adopted);
    Doc::PageObject expected = *p.object(id);
    QVERIFY(!adopted->applyTo(expected));
}

void TestAssets::myDesignsAreKeptOnDiskAndComeBack()
{
    QVERIFY(myDesigns().isEmpty());

    const Design design = galleryDesign(galleryItem(QStringLiteral("flashes/starburst-sale")));
    QVERIFY(!design.isEmpty());
    QString error;
    const QString key = addToMyDesigns(QStringLiteral("My Flash"), design, &error);
    QVERIFY2(!key.isEmpty(), qPrintable(error));

    const QVector<Item> mine = myDesigns();
    QCOMPARE(mine.size(), 1);
    QCOMPARE(mine.first().name, QStringLiteral("My Flash"));
    QCOMPARE(mine.first().key, key);
    QCOMPARE(myDesign(key).objects.size(), design.objects.size());

    // Two designs of the same name do not collide.
    const QString second = addToMyDesigns(QStringLiteral("My Flash"), design, &error);
    QVERIFY(!second.isEmpty());
    QVERIFY(second != key);
    QCOMPARE(myDesigns().size(), 2);

    QVERIFY(removeFromMyDesigns(second));
    QCOMPARE(myDesigns().size(), 1);
    QVERIFY(!removeFromMyDesigns(second));
}

void TestAssets::aPublicationCarriesItsOwnDesigns()
{
    Doc::Publication p;
    const Design design = galleryDesign(galleryItem(QStringLiteral("logos/stacked-round")));
    const QString key = addToPublication(&p, QStringLiteral("House Logo"), design);
    QVERIFY(!key.isEmpty());
    QVERIFY(isPublicationDesign(key));

    const QVector<Item> theirs = publicationDesigns(&p);
    QCOMPARE(theirs.size(), 1);
    QCOMPARE(theirs.first().name, QStringLiteral("House Logo"));
    QCOMPARE(Asset::design(theirs.first(), &p).objects.size(), design.objects.size());

    // And it travels with the file, which is what distinguishes it from My
    // Designs — the version 4 key docs/FORMATS.md §2.8 describes.
    const QString path =
        QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/designs.pagc");
    QString error;
    QVERIFY2(Doc::PagcFile::write(path, &p, &error), qPrintable(error));
    Doc::Publication read;
    QVERIFY(Doc::PagcFile::read(path, &read).ok);
    QCOMPARE(publicationDesigns(&read).size(), 1);
    QCOMPARE(Asset::design(publicationDesigns(&read).first(), &read).objects.size(),
             design.objects.size());
}

// -------------------------------------------------------------- brand kit

namespace {

/** A small logo on disk: a red disc on transparency, so it is kept as PNG. */
QString writeLogo(const QString &dir, const QString &name)
{
    QImage image(240, 120, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(QColor(200, 30, 40));
    p.setPen(Qt::NoPen);
    p.drawEllipse(QRectF(10, 10, 100, 100));
    p.end();
    const QString path = dir + QLatin1Char('/') + name + QStringLiteral(".png");
    return image.save(path) ? path : QString();
}

/** A kit with two colours, three fonts and one logo. */
BrandKit sampleKit(const QString &logoPath)
{
    BrandKit kit;
    kit.name = QStringLiteral("Ladywell Press");
    kit.colours.append({QStringLiteral("Press Red"), Ink::Colour::rgb8(200, 30, 40), false});
    kit.colours.append({QStringLiteral("Ink Blue"), Ink::Colour::rgb8(20, 40, 120), false});
    kit.headingFont = QStringLiteral("DejaVu Serif");
    kit.subheadingFont = QStringLiteral("DejaVu Sans");
    kit.bodyFont = QStringLiteral("DejaVu Sans Mono");
    QString error;
    const BrandLogo logo = logoFromFile(logoPath, &error);
    if (!logo.dataUri.isEmpty())
        kit.logos.append(logo);
    return kit;
}

QString storyText(const Doc::Publication &p, const QString &frameId)
{
    const Text::Story *story = p.storyForFrame(frameId);
    return story ? story->plainText() : QString();
}

} // namespace

void TestAssets::aBrandKitIsKeptOnDiskAndComesBack()
{
    QVERIFY(QFile::remove(brandKitsPath()) || !QFileInfo::exists(brandKitsPath()));
    QVERIFY(brandKits().isEmpty());
    // In the session's data directory, beside My Designs — and so, in this
    // test, inside the scratch home and nowhere near Jan's own.
#ifdef Q_OS_WIN
    QVERIFY2(brandKitsPath().contains(QStringLiteral("/qttest/")), qPrintable(brandKitsPath()));
#else
    QVERIFY(brandKitsPath().startsWith(m_home));
#endif
    QCOMPARE(QFileInfo(brandKitsPath()).absolutePath(), QFileInfo(myDesignsPath()).absolutePath());

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString logo = writeLogo(dir.path(), QStringLiteral("press-mark"));
    QVERIFY(!logo.isEmpty());
    BrandKit first = sampleKit(logo);
    QCOMPARE(first.logos.size(), 1);
    QCOMPARE(first.logos.first().name, QStringLiteral("press-mark"));
    // Transparency is kept, so the mark is PNG and not a JPEG on white.
    QVERIFY(first.logos.first().dataUri.startsWith(QLatin1String("data:image/png")));

    BrandKit second;
    second.name = QStringLiteral("Ladywell Press");   // the same name: a second id
    second.bodyFont = QStringLiteral("DejaVu Sans");
    QString error;
    QVERIFY2(saveBrandKits({first, second}, &error), qPrintable(error));

    const QVector<BrandKit> back = brandKits();
    QCOMPARE(back.size(), 2);
    QCOMPARE(back.at(0).id, QStringLiteral("ladywell-press"));
    QCOMPARE(back.at(1).id, QStringLiteral("ladywell-press-2"));
    first.id = back.at(0).id;
    QCOMPARE(back.at(0), first);
    QCOMPARE(back.at(1).bodyFont, QStringLiteral("DejaVu Sans"));
    QVERIFY(back.at(1).headingFont.isEmpty());
    QCOMPARE(brandKit(QStringLiteral("ladywell-press-2")).name, QStringLiteral("Ladywell Press"));
    QVERIFY(brandKit(QStringLiteral("nobody")).isNull());

    // The logo is in the file itself, so deleting the picture it came from
    // takes nothing out of the kit.
    QVERIFY(QFile::remove(logo));
    QCOMPARE(brandKits().first().logos, first.logos);

    // The kit's colours are a palette for the Swatches panel, under the
    // kit's name and not editable there.
    const Ink::Palette palette = back.first().palette();
    QCOMPARE(palette.id(), QStringLiteral("brand:ladywell-press"));
    QCOMPARE(palette.name(), QStringLiteral("Ladywell Press"));
    QVERIFY(!palette.isEditable());
    QCOMPARE(palette.swatches().size(), 2);
    QCOMPARE(palette.swatches().at(0).name, QStringLiteral("Press Red"));
    QCOMPARE(palette.swatches().at(0).colour, Ink::Colour::rgb8(200, 30, 40));

    // What the file holds that a kit cannot: a colour with no name, and a
    // "global" swatch, which would be a reference into a publication's own
    // palette that no other publication has. Both are read safely.
    QFile f(brandKitsPath());
    QVERIFY(f.open(QIODevice::ReadOnly));
    QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    QCOMPARE(root.value(QStringLiteral("version")).toInt(), 1);
    QJsonArray kits = root.value(QStringLiteral("kits")).toArray();
    QJsonObject kit = kits.at(0).toObject();
    QJsonArray colours = kit.value(QStringLiteral("colours")).toArray();
    Ink::Swatch global{QStringLiteral("Shared"), Ink::Colour::rgb8(1, 2, 3), true};
    colours.append(global.toJson());
    colours.append(Ink::Swatch{QString(), Ink::Colour::rgb8(4, 5, 6), false}.toJson());
    kit[QStringLiteral("colours")] = colours;
    kits[0] = kit;
    root[QStringLiteral("kits")] = kits;
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(QJsonDocument(root).toJson());
    f.close();
    const BrandKit edited = brandKits().first();
    QCOMPARE(edited.colours.size(), 3);
    QCOMPARE(edited.colours.last().name, QStringLiteral("Shared"));
    QVERIFY(!edited.colours.last().global);

    // An unreadable file is no kits, not a crash.
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write("{ not json");
    f.close();
    QVERIFY(brandKits().isEmpty());

    QVERIFY(saveBrandKits({}, &error));
    QVERIFY(brandKits().isEmpty());
}

void TestAssets::aBrandKitIsExportedAndImportedAsOneFile()
{
    QVERIFY(saveBrandKits({}));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    BrandKit kit = sampleKit(writeLogo(dir.path(), QStringLiteral("mark")));
    kit.id = QStringLiteral("ladywell-press");
    QCOMPARE(kit.logos.size(), 1);

    const QString file = dir.filePath(QStringLiteral("Ladywell.") + brandKitSuffix());
    QString error;
    QVERIFY2(exportBrandKit(kit, file, &error), qPrintable(error));
    // Exporting is not storing.
    QVERIFY(brandKits().isEmpty());

    // Imported twice, it is two kits: a second import never quietly replaces
    // the first, which may have been edited since.
    const BrandKit one = importBrandKit(file, &error);
    QVERIFY2(!one.isNull(), qPrintable(error));
    const BrandKit two = importBrandKit(file, &error);
    QVERIFY2(!two.isNull(), qPrintable(error));
    QCOMPARE(one.id, QStringLiteral("ladywell-press"));
    QVERIFY(two.id != one.id);
    QCOMPARE(brandKits().size(), 2);
    BrandKit expected = kit;
    QCOMPARE(brandKits().first(), expected);
    expected.id = two.id;
    QCOMPARE(brandKits().last(), expected);
    // The logo came through the file: the picture decodes.
    QVERIFY(!Pic::readDataUri(brandKits().first().logos.first().dataUri).isNull());

    // Reading without storing — the dialog's Import, which saves on OK.
    QCOMPARE(readBrandKitFile(file, &error).headingFont, kit.headingFont);
    QCOMPARE(brandKits().size(), 2);

    // Not a kit, and a kit from a newer version, are both refused and add
    // nothing.
    const QString notKit = dir.filePath(QStringLiteral("other.json"));
    QFile f(notKit);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(R"({"kits": []})");
    f.close();
    error.clear();
    QVERIFY(importBrandKit(notKit, &error).isNull());
    QVERIFY(!error.isEmpty());
    QFile g(file);
    QVERIFY(g.open(QIODevice::ReadOnly));
    QJsonObject newer = QJsonDocument::fromJson(g.readAll()).object();
    g.close();
    newer[QStringLiteral("version")] = 99;
    const QString future = dir.filePath(QStringLiteral("future.pagebrand"));
    QFile h(future);
    QVERIFY(h.open(QIODevice::WriteOnly));
    h.write(QJsonDocument(newer).toJson());
    h.close();
    error.clear();
    QVERIFY(importBrandKit(future, &error).isNull());
    QVERIFY(error.contains(QStringLiteral("newer")));
    QVERIFY(importBrandKit(dir.filePath(QStringLiteral("missing.pagebrand")), &error).isNull());
    QCOMPARE(brandKits().size(), 2);

    QVERIFY(saveBrandKits({}));
}

void TestAssets::aBrandKitIsUsedInTwoDifferentPublications()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    BrandKit kit = sampleKit(writeLogo(dir.path(), QStringLiteral("press-mark")));
    QString error;
    QVERIFY2(saveBrandKits({kit}, &error), qPrintable(error));
    kit = brandKits().first();

    // Assets ▸ Brand Kit: the three fonts, then the logo, in the kit's pack.
    QVERIFY(isUserSupplied(Category::BrandKit));
    QCOMPARE(categoryFromToken(QStringLiteral("brand")), Category::BrandKit);
    const QVector<Item> list = items(Category::BrandKit);
    QCOMPARE(list.size(), 4);
    for (const Item &item : list) {
        QCOMPARE(item.pack, QStringLiteral("Ladywell Press"));
        QCOMPARE(Asset::item(item.key).key, item.key);
        QVERIFY2(!thumbnail(item, QSize(72, 72)).isNull(), qPrintable(item.key));
    }
    QCOMPARE(list.at(0).name, QStringLiteral("Heading — DejaVu Serif"));
    const Item heading = list.at(0);
    const Item body = list.at(2);
    const Item logo = list.at(3);
    QCOMPARE(logo.name, QStringLiteral("press-mark"));
    QVERIFY(packs().contains(QStringLiteral("Ladywell Press")));
    QCOMPARE(search(QStringLiteral("logo press")).size(), 1);

    // Two publications that have nothing to do with each other.
    Doc::Publication a;
    Doc::Publication b;
    for (Doc::Publication *p : {&a, &b}) {
        // The logo is placed whole and embedded, so the file does not depend
        // on this machine's kit.
        const QStringList placed = insert(p, logo, QPointF(50, 50));
        QCOMPARE(placed.size(), 1);
        const Doc::PageObject *o = p->object(placed.first());
        QCOMPARE(o->type, Doc::ObjectType::Picture);
        QVERIFY(o->source.startsWith(QLatin1String("asset:")));
        QVERIFY(p->asset(o->source.mid(6)).startsWith(QLatin1String("data:image/png")));
        QCOMPARE(o->picture.fit, Pic::Fit::ScaleToMinimum);
        QCOMPARE(o->box.size(), QSizeF(200, 100));

        // A font with nothing selected makes new text in it.
        const QStringList made = insert(p, heading, QPointF(50, 200));
        QCOMPARE(made.size(), 1);
        QCOMPARE(storyText(*p, made.first()), QStringLiteral("Heading"));
        const QString madeStory = p->storyIdForFrame(made.first());
        QCOMPARE(p->storyCharFormat(madeStory).family, QStringLiteral("DejaVu Serif"));
        QCOMPARE(p->storyCharFormat(madeStory).size, 36.0);

        // A font with text selected sets that text in it, and only the font.
        const QString frame = p->addTextFrame(QRectF(50, 300, 300, 80));
        const QString storyId = p->storyIdForFrame(frame);
        p->setStory(Text::Story::fromPlainText(storyId, QStringLiteral("Our spring list")));
        const double sizeBefore = p->storyCharFormat(storyId).size;
        const QStringList changed = insert(p, body, QPointF(), {frame});
        QCOMPARE(changed, QStringList{frame});
        QCOMPARE(p->storyCharFormat(storyId).family, QStringLiteral("DejaVu Sans Mono"));
        QCOMPARE(p->storyCharFormat(storyId).size, sizeBefore);
        QCOMPARE(storyText(*p, frame), QStringLiteral("Our spring list"));

        // A selection with no text in it gets new text rather than nothing.
        const QStringList beside = insert(p, body, QPointF(50, 400), placed);
        QCOMPARE(beside.size(), 1);
        QVERIFY(beside.first() != placed.first());
    }

    // Saved and reopened, the logo and the fonts are the publication's own.
    const QString path = dir.filePath(QStringLiteral("branded.pagc"));
    QVERIFY2(Doc::PagcFile::write(path, &b, &error), qPrintable(error));
    QVERIFY(saveBrandKits({}));
    Doc::Publication read;
    QVERIFY(Doc::PagcFile::read(path, &read).ok);
    int pictures = 0;
    for (const Doc::PageObject &o : read.currentPage().objects) {
        if (o.type != Doc::ObjectType::Picture)
            continue;
        ++pictures;
        QVERIFY(!read.asset(o.source.mid(6)).isEmpty());
    }
    QCOMPARE(pictures, 1);
    // With the kit gone, its items go too, and a key that named one is null.
    QVERIFY(items(Category::BrandKit).isEmpty());
    QVERIFY(Asset::item(logo.key).isNull());
}

// ----------------------------------------------------------------- gallery

void TestAssets::theGalleryOffersLogosFlashesAndFrames()
{
    QCOMPARE(galleryCategories().size(), 5);
    for (GalleryCategory category : galleryCategories()) {
        QVERIFY(!galleryCategoryName(category).isEmpty());
        if (category == GalleryCategory::MyDesigns)
            continue;
        const QVector<GalleryItem> list = galleryItems(category);
        QVERIFY2(!list.isEmpty(), qPrintable(galleryCategoryName(category)));
        for (const GalleryItem &item : list) {
            QVERIFY(!item.name.isEmpty());
            QCOMPARE(galleryItem(item.key).key, item.key);
            QVERIFY2(!galleryDesign(item).isEmpty(), qPrintable(item.key));
            QVERIFY2(!galleryThumbnail(item, QSize(72, 72)).isNull(), qPrintable(item.key));
        }
    }
}

void TestAssets::aGalleryItemIsSeveralObjectsGrouped()
{
    Doc::Publication p;
    const GalleryItem frame = galleryItem(QStringLiteral("gallery-frames/plate"));
    QVERIFY(!frame.isNull());
    const QStringList ids = insertGalleryItem(&p, frame, QPointF(30, 30));
    QVERIFY(ids.size() >= 4);

    // A plate frame is a picture frame plus its furniture, so one of the
    // objects is an empty picture frame waiting for a photograph.
    int emptyFrames = 0;
    for (const QString &id : ids) {
        if (p.object(id)->isEmptyPictureFrame())
            ++emptyFrames;
    }
    QCOMPARE(emptyFrames, 1);
}

void TestAssets::theSuitesBannersAreInTheGalleryAndInsertAsAPicture()
{
    // JAN-1154: the Gallery's Banners are the suite's own, CREATORsuite first,
    // and dropping one in is the same group Insert ▸ Banner makes.
    const QVector<GalleryItem> banners = galleryItems(GalleryCategory::Banners);
    QCOMPARE(banners.size(), Asset::bannerPresets().size());
    QCOMPARE(banners.first().key, QStringLiteral("banners/creator-suite"));
    QCOMPARE(banners.first().name, QStringLiteral("just a… CREATORsuite"));
    QCOMPARE(searchGallery(QStringLiteral("creator")).first().key, banners.first().key);

    Doc::Publication p;
    const QStringList ids = insertGalleryItem(&p, banners.first(), QPointF(30, 30));
    QCOMPARE(ids.size(), 3);
    QCOMPARE(p.groups().size(), 1);
    QCOMPARE(p.groups().first().name, QStringLiteral("Banner — CREATORsuite"));
    QVERIFY(p.groups().first().keepProportions);
    // The name is set at make-banner.py's size — 145px of a 1200px banner,
    // the largest at which CREATORsuite clears the right margin (149px, the
    // most it will use, is 1008px wide in Noto Sans, past the 986 there is) —
    // and its box hugs it inside the banner.
    const Doc::PageObject *name = p.object(ids.at(2));
    const QRectF bannerBox = p.object(ids.at(0))->box;
    QVERIFY(bannerBox.contains(name->box));
    QCOMPARE(p.storyCharFormat(name->storyId).size, 145 * 0.3);

    // A name too long for the banner is set smaller, as make-banner.py does.
    Asset::Banner longer = Asset::bannerPreset(QStringLiteral("creator-suite"));
    longer.head = QStringLiteral("COLLECTIONS");
    longer.tail = QStringLiteral("ofeverything");
    Doc::Publication q;
    const QStringList longIds = Asset::insertBanner(&q, longer, QPointF(0, 0));
    QVERIFY(q.storyCharFormat(q.object(longIds.at(2))->storyId).size < 149 * 0.3);
    QVERIFY(q.object(longIds.at(0))->box.contains(q.object(longIds.at(2))->box));

    // Insert as Picture: one embedded picture at the banners' own 1200 × 320,
    // the same size on the page as the editable one.
    const QImage flat = Asset::bannerImage(Asset::bannerPreset(QStringLiteral("creator-suite")));
    QCOMPARE(flat.size(), QSize(1200, 320));
    // The slate gradient at its corners, and white letters in the name.
    const QColor corner = flat.pixelColor(2, 2);
    QVERIFY2(qAbs(corner.red() - 38) <= 3 && qAbs(corner.blue() - 50) <= 3,
             qPrintable(corner.name()));
    const QString pictureId = Asset::insertBannerPicture(
        &p, Asset::bannerPreset(QStringLiteral("creator-suite")), QPointF(30, 200));
    QVERIFY(!pictureId.isEmpty());
    const Doc::PageObject *picture = p.object(pictureId);
    QCOMPARE(picture->type, Doc::ObjectType::Picture);
    QVERIFY(picture->source.startsWith(QLatin1String("asset:")));
    QCOMPARE(picture->box.size(), Asset::bannerSize());
}

void TestAssets::theUsersOwnGalleryItemsRoundTrip()
{
    QVERIFY(myGalleryItems().isEmpty());
    const Design design = templateDesign(QStringLiteral("card-bold"));
    QString error;
    const QString key = addToGallery(QStringLiteral("House Card"), design, &error);
    QVERIFY2(!key.isEmpty(), qPrintable(error));

    const QVector<GalleryItem> mine = myGalleryItems();
    QCOMPARE(mine.size(), 1);
    QCOMPARE(mine.first().name, QStringLiteral("House Card"));
    QCOMPARE(galleryDesign(mine.first()).objects.size(), design.objects.size());
    QCOMPARE(galleryItem(key).key, key);

    QVERIFY(removeFromGallery(key));
    QVERIFY(myGalleryItems().isEmpty());
}

// --------------------------------------------------------------- templates

void TestAssets::theEighteenTemplatesAreAllThere()
{
    // The eighteen `page_templates.py` holds, every one ported.
    QCOMPARE(templates().size(), 18);
    QStringList ids;
    for (const Template &one : templates()) {
        QVERIFY(!one.id.isEmpty());
        QVERIFY(!one.name.isEmpty());
        QVERIFY(!one.family.isEmpty());
        QVERIFY(!one.kind.isEmpty());
        QVERIFY(!one.keywords.isEmpty());
        QVERIFY(one.page.width() > 0 && one.page.height() > 0);
        QVERIFY2(!ids.contains(one.id), qPrintable(one.id));
        ids.append(one.id);
        QCOMPARE(templateFor(one.id).name, one.name);
    }
    QCOMPARE(templateFamilies().size(), 5);
    QVERIFY(templateKinds().size() >= 10);
    QVERIFY(templateKinds(QStringLiteral("Stationery"))
                .contains(QStringLiteral("Business Card")));
}

void TestAssets::everyTemplateMakesAPublicationAtItsOwnSize()
{
    for (const Template &one : templates()) {
        QScopedPointer<Doc::Publication> p(createFromTemplate(one.id));
        QVERIFY2(!p.isNull(), qPrintable(one.id));
        QCOMPARE(p->pageCount(), 1);
        QCOMPARE(p->setup().size(), one.page);
        QVERIFY2(!p->currentPage().objects.isEmpty(), qPrintable(one.id));
        // A publication started from a template is unsaved: the first Ctrl+S
        // has to ask where to put it.
        QVERIFY(p->isModified());
        QCOMPARE(p->name(), one.name);
        // The words came across as stories, not as `PageObject::text`.
        int textObjects = 0;
        for (const Doc::PageObject &o : p->currentPage().objects) {
            if (!Doc::isTextual(o.type))
                continue;
            ++textObjects;
            QVERIFY2(!o.storyId.isEmpty(), qPrintable(one.id));
            QVERIFY(p->story(o.storyId));
        }
        QVERIFY2(textObjects > 0, qPrintable(one.id));
    }
}

void TestAssets::aTemplateCarriesItsOwnSchemeAndObjectsUseNumbers()
{
    const Template poster = templateFor(QStringLiteral("poster-event"));
    QVERIFY(!poster.isNull());
    QVERIFY(!poster.scheme.isEmpty());

    QScopedPointer<Doc::Publication> p(createFromTemplate(poster.id));
    QVERIFY(!p.isNull());
    QCOMPARE(p->scheme().name, poster.scheme.name);

    // The objects hold scheme *numbers*, which is the whole point: a theme
    // swap repaints them (`X9` p. 97) and a resolved colour would not be
    // reached.
    int schemeColours = 0;
    for (const Doc::PageObject &o : p->currentPage().objects) {
        for (const Ink::Colour &colour : o.colours()) {
            if (colour.space == Ink::Space::Scheme)
                ++schemeColours;
        }
    }
    QVERIFY2(schemeColours > 2, qPrintable(QStringLiteral("%1 scheme colours").arg(schemeColours)));
}

void TestAssets::templateSearchReachesNamesKindsAndPageSizes()
{
    QVERIFY(searchTemplates(QString()).isEmpty());

    // By name.
    QVERIFY(!searchTemplates(QStringLiteral("menu")).isEmpty());
    // By kind.
    QVERIFY(!searchTemplates(QStringLiteral("business card")).isEmpty());
    // By keyword.
    QVERIFY(!searchTemplates(QStringLiteral("festival")).isEmpty());
    // And by page size, which is what parity K asks for by name: A4 is
    // 210 × 297 mm, and typing the number finds the A4 layouts.
    const QVector<Template> a4 = searchTemplates(QStringLiteral("210 297"));
    QVERIFY(!a4.isEmpty());
    for (const Template &one : a4) {
        // Either way up: the landscape certificate is 297 × 210, and someone
        // typing the two numbers means A4 rather than A4 portrait.
        const int shorter = qRound(qMin(one.page.width(), one.page.height()) * 25.4 / 72.0);
        const int longer = qRound(qMax(one.page.width(), one.page.height()) * 25.4 / 72.0);
        QCOMPARE(shorter, 210);
        QCOMPARE(longer, 297);
    }
    // Orientation too.
    for (const Template &one : searchTemplates(QStringLiteral("landscape")))
        QVERIFY(one.isLandscape());
}

void TestAssets::aTemplateWithPicturesHasPlaceholdersToFill()
{
    QScopedPointer<Doc::Publication> p(createFromTemplate(QStringLiteral("flyer-sale")));
    QVERIFY(!p.isNull());

    int placeholders = 0;
    for (const Doc::PageObject &o : p->currentPage().objects) {
        if (o.isEmptyPictureFrame())
            ++placeholders;
    }
    QCOMPARE(placeholders, 2);

    // And they can be filled from files — "fill picture placeholders with your
    // own pictures". A file that is not a picture fills nothing rather than
    // leaving a frame pointing at rubbish.
    const QString notAPicture =
        QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/not-a-picture.png");
    QFile f(notAPicture);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("this is not a PNG");
    f.close();
    QCOMPARE(fillPicturePlaceholders(p.data(), {notAPicture}), 0);

    QImage real(40, 30, QImage::Format_RGB32);
    real.fill(Qt::red);
    const QString path =
        QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/placeholder.png");
    QVERIFY(real.save(path));
    QCOMPARE(fillPicturePlaceholders(p.data(), {path}), 1);

    int stillEmpty = 0;
    for (const Doc::PageObject &o : p->currentPage().objects) {
        if (o.isEmptyPictureFrame())
            ++stillEmpty;
    }
    QCOMPARE(stillEmpty, 1);
}

// ------------------------------------------------------------ theme layouts

void TestAssets::everySchemeIsAThemeWithATypePairing()
{
    QCOMPARE(themes().size(), Ink::presetSchemes().size());
    QStringList ids;
    for (const Theme &theme : themes()) {
        QVERIFY(!theme.id.isEmpty());
        QVERIFY(!theme.name.isEmpty());
        QVERIFY(!theme.scheme.isEmpty());
        QVERIFY(!theme.headingFamily.isEmpty());
        QVERIFY(!theme.bodyFamily.isEmpty());
        QVERIFY(!ids.contains(theme.id));
        ids.append(theme.id);
        QCOMPARE(themeFor(theme.id).name, theme.name);
    }

    // The layouts a theme offers can be narrowed to the publication types the
    // user picked, which is the second half of X9's theme-layout wizard.
    const Theme theme = themes().first();
    QCOMPARE(layoutsFor(theme).size(), templates().size());
    const QVector<Template> posters = layoutsFor(theme, {QStringLiteral("Poster")});
    QVERIFY(!posters.isEmpty());
    QVERIFY(posters.size() < templates().size());
    for (const Template &one : posters)
        QCOMPARE(one.kind, QStringLiteral("Poster"));
}

void TestAssets::severalLayoutsBecomeSeveralPagesInOneTheme()
{
    const Theme theme = themeFor(QStringLiteral("seagrass"));
    QVERIFY(!theme.id.isEmpty());

    const QStringList chosen = {QStringLiteral("poster-event"),
                                QStringLiteral("flyer-sale"),
                                QStringLiteral("card-classic")};
    QScopedPointer<Doc::Publication> p(createFromTheme(theme, chosen));
    QVERIFY(!p.isNull());
    QCOMPARE(p->pageCount(), 3);
    QCOMPARE(p->scheme().name, theme.scheme.name);
    QCOMPARE(p->currentPageIndex(), 0);

    // Every layout is fitted to the publication's own page, so a business
    // card in an A4 theme is the card layout bigger rather than a stamp in the
    // corner.
    for (int page = 0; page < p->pageCount(); ++page) {
        QVERIFY2(!p->page(page).objects.isEmpty(), qPrintable(QString::number(page)));
        for (const Doc::PageObject &o : p->page(page).objects) {
            QVERIFY(o.box.left() >= -1);
            QVERIFY(o.box.top() >= -1);
            QVERIFY(o.box.right() <= p->setup().width + 1);
        }
    }
    QVERIFY(createFromTheme(theme, {}) == nullptr);
}

void TestAssets::aThemeRepaintsALayoutWithoutRedrawingIt()
{
    QScopedPointer<Doc::Publication> p(createFromTemplate(QStringLiteral("menu-cafe")));
    QVERIFY(!p.isNull());

    const QJsonObject before = p->toJson();
    const Theme theme = themeFor(QStringLiteral("plum"));
    p->setScheme(theme.scheme);
    const QJsonObject after = p->toJson();

    // The scheme changed and the objects did not: that is what paint-by-
    // numbers buys, and it is why the templates hold numbers.
    QVERIFY(before != after);
    QCOMPARE(before.value(QStringLiteral("pages")), after.value(QStringLiteral("pages")));
    QVERIFY(before.value(QStringLiteral("scheme"))
            != after.value(QStringLiteral("scheme")));
}

// --------------------------------------------------------- user templates

void TestAssets::savingATemplateMakesOneThatOpens()
{
    QVERIFY(userTemplates().isEmpty());

    QScopedPointer<Doc::Publication> source(
        createFromTemplate(QStringLiteral("stationery-letterhead")));
    QVERIFY(!source.isNull());

    QString error;
    const QString path =
        saveAsTemplate(source.data(), QStringLiteral("House Letterhead"), &error);
    QVERIFY2(!path.isEmpty(), qPrintable(error));
    QVERIFY(path.startsWith(userTemplateDirectory()));

    const QVector<Template> mine = userTemplates();
    QCOMPARE(mine.size(), 1);
    QCOMPARE(mine.first().name, QStringLiteral("House Letterhead"));
    QVERIFY(isUserTemplate(mine.first().id));
    QCOMPARE(mine.first().page, source->setup().size());

    // It opens, and what comes out is a new publication rather than the
    // template file itself — the same rule the `.ppp` import follows.
    QScopedPointer<Doc::Publication> opened(createFromTemplate(mine.first().id));
    QVERIFY(!opened.isNull());
    QCOMPARE(opened->currentPage().objects.size(), source->currentPage().objects.size());
    QVERIFY(opened->isModified());

    // And it is searchable beside the built-in ones.
    QVERIFY(!searchTemplates(QStringLiteral("letterhead")).isEmpty());
    QVERIFY(!templateDesign(mine.first().id).isEmpty());
}

void TestAssets::aCategoryIsAFolderAndTheGalleryGroupsByIt()
{
    QScopedPointer<Doc::Publication> source(
        createFromTemplate(QStringLiteral("poster-event")));
    QVERIFY(!source.isNull());

    QString error;
    const QString path = saveAsTemplate(source.data(), QStringLiteral("Harvest Supper"),
                                        &error, QStringLiteral("Church"));
    QVERIFY2(!path.isEmpty(), qPrintable(error));
    QCOMPARE(path, userTemplateDirectory() + QStringLiteral("/Church/Harvest Supper")
                       + Doc::PagcFile::extension());
    QCOMPARE(userTemplateFile(QStringLiteral("Harvest Supper"), QStringLiteral("Church")), path);
    QVERIFY(userTemplateCategories().contains(QStringLiteral("Church")));
    QCOMPARE(userTemplateCategories().first(), defaultTemplateCategory());

    Template found;
    for (const Template &one : userTemplates()) {
        if (one.name == QLatin1String("Harvest Supper"))
            found = one;
    }
    QVERIFY(!found.isNull());
    QCOMPARE(found.kind, QStringLiteral("Church"));
    QCOMPARE(found.id, QStringLiteral("user:Church/Harvest Supper"));
    QCOMPARE(userTemplatePath(found.id), path);
    QCOMPARE(templateFor(found.id).name, QStringLiteral("Harvest Supper"));
    QScopedPointer<Doc::Publication> opened(createFromTemplate(found.id));
    QVERIFY(!opened.isNull());
    QVERIFY(opened->filePath().isEmpty());

    // Without a category it goes where every template before JAN-993 went —
    // the directory itself — and reads as General.
    const QString plain = saveAsTemplate(source.data(), QStringLiteral("No Category"), &error);
    QCOMPARE(QFileInfo(plain).path(), userTemplateDirectory());
    for (const Template &one : userTemplates()) {
        if (one.name == QLatin1String("No Category"))
            QCOMPARE(one.kind, defaultTemplateCategory());
    }

    // A category cannot climb out of the template directory.
    QVERIFY(userTemplateFile(QStringLiteral("x"), QStringLiteral("../../etc"))
                .startsWith(userTemplateDirectory() + QLatin1Char('/')));
    QVERIFY(!userTemplateFile(QStringLiteral("x"), QStringLiteral("../../etc"))
                 .contains(QLatin1String("..")));

    QFile::remove(path);
    QFile::remove(plain);
    QDir(userTemplateDirectory()).rmdir(QStringLiteral("Church"));
}

void TestAssets::importingATemplateCopiesItInAndLeavesTheOriginal()
{
    QTemporaryDir downloads;
    QVERIFY(downloads.isValid());

    // A `.pagc` somebody downloaded.
    QScopedPointer<Doc::Publication> source(
        createFromTemplate(QStringLiteral("menu-cafe")));
    QVERIFY(!source.isNull());
    const QString downloaded = downloads.filePath(QStringLiteral("Cafe Menu.pagc"));
    QString error;
    QVERIFY2(Doc::PagcFile::write(downloaded, source.data(), &error), qPrintable(error));
    QFile in(downloaded);
    QVERIFY(in.open(QIODevice::ReadOnly));
    const QByteArray before = in.readAll();
    in.close();

    // And something that is not a template at all.
    const QString junk = downloads.filePath(QStringLiteral("readme.pagc"));
    {
        QFile f(junk);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("not a publication");
    }

    const int was = userTemplates().size();
    QStringList problems;
    const QStringList written = importTemplates({downloaded, junk}, QStringLiteral("Imported"),
                                                &problems);
    QCOMPARE(written.size(), 1);
    QCOMPARE(problems.size(), 1);
    QVERIFY(problems.first().startsWith(QLatin1String("readme.pagc")));
    QCOMPARE(written.first(), userTemplateFile(QStringLiteral("Cafe Menu"),
                                               QStringLiteral("Imported")));
    QCOMPARE(userTemplates().size(), was + 1);

    // The original is only read.
    QVERIFY(in.open(QIODevice::ReadOnly));
    QCOMPARE(in.readAll(), before);
    in.close();

    // A second import of the same name is added beside it, not over it.
    const QStringList again = importTemplates({downloaded}, QStringLiteral("Imported"));
    QCOMPARE(again.size(), 1);
    QCOMPARE(QFileInfo(again.first()).completeBaseName(), QStringLiteral("Cafe Menu 2"));
    QCOMPARE(userTemplates().size(), was + 2);

    // And it opens as a new, untitled publication with the downloaded one's
    // objects.
    Template imported;
    for (const Template &one : userTemplates()) {
        if (one.name == QLatin1String("Cafe Menu"))
            imported = one;
    }
    QCOMPARE(imported.kind, QStringLiteral("Imported"));
    QScopedPointer<Doc::Publication> opened(createFromTemplate(imported.id));
    QVERIFY(!opened.isNull());
    QCOMPARE(opened->currentPage().objects.size(), source->currentPage().objects.size());
    QVERIFY(opened->filePath().isEmpty());

    QDir(userTemplateDirectory() + QStringLiteral("/Imported")).removeRecursively();
}

// --------------------------------------------- a folder of the user's own

void TestAssets::anUnsetMissingEmptyAndFilledFolderAreFourDifferentThings()
{
    // The four the route has to tell apart. "Missing" is the one that matters:
    // Jan keeps his libraries on an external drive, and a folder on a drive
    // that is not plugged in must read as *absent*, not as empty — otherwise
    // the route says "no templates here" about a folder holding hundreds.
    QCOMPARE(folderState(QString()), FolderState::Unset);
    QCOMPARE(folderState(QStringLiteral("   ")), FolderState::Unset);
    QCOMPARE(folderState(QStringLiteral("/mnt/no-such-drive/Templates")),
             FolderState::Missing);

    const QString empty = m_home + QStringLiteral("/empty-templates");
    QVERIFY(QDir().mkpath(empty));
    QCOMPARE(folderState(empty), FolderState::Empty);
    QVERIFY(folderTemplates(empty).isEmpty());

    // A folder with files in it that are not templates is still empty: the
    // route is about templates, not about files.
    QFile notATemplate(empty + QStringLiteral("/notes.txt"));
    QVERIFY(notATemplate.open(QIODevice::WriteOnly));
    notATemplate.write("not a template");
    notATemplate.close();
    QCOMPARE(folderState(empty), FolderState::Empty);

    const QString filled = m_home + QStringLiteral("/my-templates");
    QVERIFY(QDir().mkpath(filled));
    Doc::Publication one;
    QVERIFY(Doc::PagcFile::write(filled + QStringLiteral("/Harbour Menu.pagc"), &one, nullptr));
    QCOMPARE(folderState(filled), FolderState::Ready);
    QCOMPARE(folderTemplates(filled).size(), 1);

    // Nothing is ever returned for a state that is not Ready, so the dialog
    // cannot show a list and a sentence at the same time.
    QVERIFY(folderTemplates(QString()).isEmpty());
    QVERIFY(folderTemplates(QStringLiteral("/mnt/no-such-drive/Templates")).isEmpty());
}

void TestAssets::aFolderIsWalkedAndGroupedTheWayTheLibrariesNameTheirFiles()
{
    const QString root = m_home + QStringLiteral("/library");
    QDir(root).removeRecursively();
    QVERIFY(QDir().mkpath(root + QStringLiteral("/Menus")));

    // `Pack__Name.ppp` is how a bought library names its files, and the pack
    // is the heading. Mixed case on the suffix, because a library is as likely
    // to ship `.PPP` as `.ppp` and nobody renames 698 files to find out.
    const QStringList files = {QStringLiteral("/Brochures__Harbour_Festival.ppp"),
                               QStringLiteral("/Brochures__Spring_Fair.PPP"),
                               QStringLiteral("/Menus/Winter Set.ppp")};
    for (const QString &name : files) {
        QFile file(root + name);
        QVERIFY2(file.open(QIODevice::WriteOnly), qPrintable(file.fileName()));
        file.write("not a real publication, but it is a .ppp as far as the folder knows");
        file.close();
    }
    // A `.pagc` of this application's own, in the same folder: a person's own
    // folder holds both and the route offers both.
    Doc::Publication mine;
    QVERIFY(Doc::PagcFile::write(root + QStringLiteral("/Menus/Harbour.pagc"), &mine, nullptr));

    const QVector<FolderTemplate> found = folderTemplates(root);
    QCOMPARE(found.size(), 4);

    // Grouped and sorted: chain then name, so the list reads the same every
    // time rather than in whatever order the file system hands them over.
    QCOMPARE(found.at(0).groups, QStringList({QStringLiteral("Brochures")}));
    QCOMPARE(found.at(0).name, QStringLiteral("Harbour Festival"));
    QVERIFY(found.at(0).isPagePlus());
    QCOMPARE(found.at(1).groups, QStringList({QStringLiteral("Brochures")}));
    QCOMPARE(found.at(1).name, QStringLiteral("Spring Fair"));
    QVERIFY(found.at(1).isPagePlus());

    // No `__`, so the folder it was found in is the heading — which is what a
    // person who sorted his own library into folders expects.
    QCOMPARE(found.at(2).groups, QStringList({QStringLiteral("Menus")}));
    QCOMPARE(found.at(2).name, QStringLiteral("Harbour"));
    QVERIFY(!found.at(2).isPagePlus());
    QCOMPARE(found.at(3).groups, QStringList({QStringLiteral("Menus")}));
    QCOMPARE(found.at(3).name, QStringLiteral("Winter Set"));

    for (const FolderTemplate &one : found)
        QVERIFY2(QFileInfo(one.path).isFile(), qPrintable(one.path));

    // The walk is bounded both ways, because the folder may be on a 5.5 TB
    // drive and a dialog cannot wait for one of those.
    QVERIFY(maxFolderTemplates() > 0);
    bool capped = true;
    folderTemplates(root, &capped);
    QVERIFY(!capped);
}

void TestAssets::aPackNameIsNotRepeatedInEveryTemplateUnderIt()
{
    // Measured against Jan's own 698, which are
    // `Templates/<family>/<pack>/<pack>_<kind>.ppp` — the pack name is in the
    // file name because a file name has no folder to lean on. A tree does, so
    // "Alpine ▸ Alpine Brochure" is the pack said twice; Serif's own catalogue
    // calls that file "Alpine — Brochure".
    const QString root = m_home + QStringLiteral("/packs");
    QDir(root).removeRecursively();
    QVERIFY(QDir().mkpath(root + QStringLiteral("/Alpine")));
    QVERIFY(QDir().mkpath(root + QStringLiteral("/Hill Walk")));
    const QStringList files = {QStringLiteral("/Alpine/Alpine_Brochure.ppp"),
                               QStringLiteral("/Alpine/Alpine Letterhead.ppp"),
                               QStringLiteral("/Alpine/Alpine-Poster.ppp"),
                               // Not a prefix of the pack, so untouched.
                               QStringLiteral("/Alpine/Summer Flyer.ppp"),
                               // The pack name *is* the whole file name: there
                               // would be nothing left, so nothing is taken.
                               QStringLiteral("/Hill Walk/Hill Walk.ppp")};
    for (const QString &name : files) {
        QFile file(root + name);
        QVERIFY2(file.open(QIODevice::WriteOnly), qPrintable(file.fileName()));
        file.write("a .ppp as far as the folder knows");
        file.close();
    }

    QStringList read;
    for (const FolderTemplate &one : folderTemplates(root))
        read.append(one.groupLabel() + QStringLiteral(" / ") + one.name);
    QCOMPARE(read,
             QStringList({QStringLiteral("Alpine / Brochure"),
                          QStringLiteral("Alpine / Letterhead"),
                          QStringLiteral("Alpine / Poster"),
                          QStringLiteral("Alpine / Summer Flyer"),
                          QStringLiteral("Hill Walk / Hill Walk")}));
}

void TestAssets::theChainIsEveryFolderHeFiledItUnderAndNotJustTheLast()
{
    // Measured on Jan's real library rather than on a fixture, and the reason
    // this is a chain: his 713 sit in 98 folders across four depths, and three
    // of those folders are called `0-10`, `18-21` and `30-80`
    // (`Greeting Cards/Happy Birthday/<band>/`). Grouped by the last folder
    // alone, 21 of his templates would be headed by a bare number range, and
    // the other 692 would lose the level that says *Business Packs* rather
    // than *Greeting Cards*.
    const QString root = m_home + QStringLiteral("/deep");
    QDir(root).removeRecursively();
    const QString band = QStringLiteral("/Greeting Cards/Happy Birthday/0-10");
    QVERIFY(QDir().mkpath(root + band));
    QFile deep(root + band + QStringLiteral("/01_Today.ppp"));
    QVERIFY(deep.open(QIODevice::WriteOnly));
    deep.write("a .ppp as far as the folder knows");
    deep.close();

    // Flat at the top of the chosen folder: there is no folder under it to
    // name, so the chain is the one word that says what the route is.
    QFile flat(root + QStringLiteral("/Loose Flyer.ppp"));
    QVERIFY(flat.open(QIODevice::WriteOnly));
    flat.write("a .ppp as far as the folder knows");
    flat.close();

    // And the `__` form of the very same library — `pageplus-templates/
    // samples/` on this machine encodes those same folders into the file name.
    // Both forms must come out the same shape, which is why every segment
    // before the last joins the chain and not only the first: splitting at the
    // first `__` left this file reading "Alpine  Alpine Brochure" — two spaces
    // and the pack said twice.
    QVERIFY(QDir().mkpath(root + QStringLiteral("/Flat")));
    QFile packed(root
                 + QStringLiteral("/Flat/Business Packs__Alpine__Alpine_Brochure.ppp"));
    QVERIFY(packed.open(QIODevice::WriteOnly));
    packed.write("a .ppp as far as the folder knows");
    packed.close();

    QStringList read;
    for (const FolderTemplate &one : folderTemplates(root))
        read.append(one.groupLabel() + QStringLiteral(" / ") + one.name);
    QCOMPARE(read,
             QStringList({
                 QStringLiteral("Flat ▸ Business Packs ▸ Alpine / Brochure"),
                 QStringLiteral("Greeting Cards ▸ Happy Birthday ▸ 0-10 / 01 Today"),
                 QStringLiteral("Templates / Loose Flyer"),
             }));

    // A parent sorts above its children, which is what lets the dialog build
    // the tree in one pass over this list with no lookup table.
    QVERIFY(QDir().mkpath(root + QStringLiteral("/Greeting Cards/Wedding")));
    QFile wedding(root + QStringLiteral("/Greeting Cards/Wedding/Classic.ppp"));
    QVERIFY(wedding.open(QIODevice::WriteOnly));
    wedding.write("a .ppp as far as the folder knows");
    wedding.close();
    const QVector<FolderTemplate> sorted = folderTemplates(root);
    for (int i = 1; i < sorted.size(); ++i) {
        const QStringList &before = sorted.at(i - 1).groups;
        const QStringList &after = sorted.at(i).groups;
        int same = 0;
        while (same < before.size() && same < after.size()
               && before.at(same) == after.at(same))
            ++same;
        QVERIFY2(same == before.size() || same == after.size()
                     || before.at(same) < after.at(same),
                 qPrintable(sorted.at(i - 1).groupLabel() + QStringLiteral(" then ")
                            + sorted.at(i).groupLabel()));
    }
}

void TestAssets::aPreviewIsFoundInTheParallelGalleryTreeSerifShipped()
{
    // Jan's 698 keep no preview beside the `.ppp`: they are
    // `pageplus-templates/Templates/<family>/<pack>/x.ppp` with every preview
    // in a parallel `pageplus-templates/gallery/` tree of the same shape. A
    // lookup that only knew about "beside the file" would show him a route
    // with 698 templates and not one picture, next to a Templates route
    // showing all 698 pictures.
    const QString root = m_home + QStringLiteral("/archive");
    QDir(root).removeRecursively();
    const QString branch = QStringLiteral("/Business Packs/Alpine");
    QVERIFY(QDir().mkpath(root + QStringLiteral("/Templates") + branch));
    QVERIFY(QDir().mkpath(root + QStringLiteral("/gallery") + branch));

    QFile ppp(root + QStringLiteral("/Templates") + branch
              + QStringLiteral("/Alpine_Brochure.ppp"));
    QVERIFY(ppp.open(QIODevice::WriteOnly));
    ppp.write("never imported to draw a thumbnail");
    ppp.close();

    const QVector<FolderTemplate> found =
        folderTemplates(root + QStringLiteral("/Templates"));
    QCOMPARE(found.size(), 1);
    QCOMPARE(found.first().groups,
             QStringList({QStringLiteral("Business Packs"), QStringLiteral("Alpine")}));
    QCOMPARE(found.first().name, QStringLiteral("Brochure"));

    // No preview anywhere yet, so none — and that is said rather than faked.
    QVERIFY(folderTemplatePreview(found.first(), QSize(120, 160)).isNull());

    QImage art(64, 80, QImage::Format_RGB32);
    art.fill(Qt::darkMagenta);
    QVERIFY(art.save(root + QStringLiteral("/gallery") + branch
                     + QStringLiteral("/Alpine_Brochure.jpg")));
    const QImage shown = folderTemplatePreview(found.first(), QSize(120, 160));
    QVERIFY(!shown.isNull());
    QVERIFY(shown.width() <= 120 && shown.height() <= 160);

    // And it is found whichever of the two folders he pointed at, because
    // either is a reasonable thing to point at.
    const QVector<FolderTemplate> fromAbove = folderTemplates(root);
    QCOMPARE(fromAbove.size(), 1);
    QVERIFY(!folderTemplatePreview(fromAbove.first(), QSize(120, 160)).isNull());
}

void TestAssets::aFolderTemplatePreviewIsOnlyEverACheapOne()
{
    const QString root = m_home + QStringLiteral("/preview-library");
    QDir(root).removeRecursively();
    QVERIFY(QDir().mkpath(root));

    // A `.pagc` is this application's own format, so page one is drawn.
    QScopedPointer<Doc::Publication> source(
        createFromTemplate(QStringLiteral("stationery-letterhead")));
    QVERIFY(!source.isNull());
    const QString pagc = root + QStringLiteral("/Letterhead.pagc");
    QVERIFY(Doc::PagcFile::write(pagc, source.data(), nullptr));

    // A `.ppp` is not: importing one to draw a thumbnail costs seconds, so one
    // gets a preview only where the library ships one beside it.
    QFile ppp(root + QStringLiteral("/Pack__Flyer.ppp"));
    QVERIFY(ppp.open(QIODevice::WriteOnly));
    ppp.write("a .ppp this test will never import");
    ppp.close();

    const QSize box(120, 160);
    for (const FolderTemplate &one : folderTemplates(root)) {
        const QImage image = folderTemplatePreview(one, box);
        if (one.isPagePlus()) {
            QVERIFY2(image.isNull(), "a .ppp with no preview beside it must not be "
                                     "imported just to draw a thumbnail");
        } else {
            QVERIFY(!image.isNull());
            QVERIFY(image.width() <= box.width() && image.height() <= box.height());
        }
    }

    // Put Serif's own preview beside it and it is used.
    QImage art(64, 80, QImage::Format_RGB32);
    art.fill(Qt::darkCyan);
    QVERIFY(art.save(root + QStringLiteral("/Pack__Flyer.png")));
    for (const FolderTemplate &one : folderTemplates(root)) {
        if (one.isPagePlus())
            QVERIFY(!folderTemplatePreview(one, box).isNull());
    }
}

// ------------------------------------------------------------------- the 698

void TestAssets::thePagePlusPackIsReadFromTheArchiveAndNeverShipped()
{
    // Nothing from the pack is in the repository or in the binary
    // (docs/CLEAN-ROOM.md): it is read from the archive on disk, and the
    // search path is the whole of how it is found.
    const QStringList path = PagePlus::searchPath();
    QVERIFY(!path.isEmpty());
    for (const QString &candidate : path)
        QVERIFY2(!candidate.startsWith(QLatin1Char(':')), qPrintable(candidate));

    // Not compiled in as a resource, and not committed to the source tree —
    // the catalogue included, which is metadata but is still Serif-derived.
    QVERIFY(!QFile::exists(QStringLiteral(":/pageplus-templates.json")));
    QVERIFY(!QFile::exists(QStringLiteral(":/assets/pageplus-templates.json")));
    const QDir source(QStringLiteral(PAGEDESIGNER_SOURCE_DIR));
    QVERIFY(!source.exists(QStringLiteral("assets/pageplus-templates")));
    QVERIFY(!source.exists(QStringLiteral("assets/pageplus-templates.json")));
    QVERIFY(!source.exists(QStringLiteral("pageplus-templates.json")));

    if (!PagePlus::available()) {
        // A machine without the archive has no PagePlus section at all, which
        // is the behaviour the clean-room rules require — not a section full
        // of templates that cannot be opened.
        QVERIFY(PagePlus::archive().isEmpty());
        QVERIFY(PagePlus::entries().isEmpty());
        QVERIFY(PagePlus::families().isEmpty());
        QVERIFY(PagePlus::search(QStringLiteral("brochure")).isEmpty());
        QSKIP("the PagePlus X8 template archive is not on this machine");
    }

    QVERIFY(!PagePlus::archive().isEmpty());
    // Jan's pack is 698 (JAN-159). The assertion is that the catalogue and the
    // files agree, not the exact number — a differently restored archive is
    // still a valid archive.
    QVERIFY(PagePlus::entries().size() > 100);
    for (const PagePlus::Entry &entry : PagePlus::entries()) {
        QVERIFY(!entry.key.isEmpty());
        QVERIFY(!entry.name.isEmpty());
        QVERIFY(!entry.family.isEmpty());
        // The pulldown the combined template list files it under (JAN-1018),
        // read with the catalogue's underscore as a space.
        QVERIFY2(!entry.kind.isEmpty(), qPrintable(entry.key));
        QVERIFY2(!entry.kind.contains(QLatin1Char('_')), qPrintable(entry.kind));
        QVERIFY(!entry.ppp.isEmpty());
        QVERIFY(entry.millimetres.width() > 0);
        QCOMPARE(PagePlus::entry(entry.key).name, entry.name);
    }

    // The label inside a pack drops the pack's own name, which is the
    // difference between a readable list and "Alpine — Alpine — Brochure".
    PagePlus::Entry sample;
    sample.pack = QStringLiteral("Alpine");
    sample.name = QStringLiteral("Alpine — Brochure");
    QCOMPARE(sample.labelInPack(), QStringLiteral("Brochure"));
    sample.name = QStringLiteral("Happy Birthday Dad");
    QCOMPARE(sample.labelInPack(), QStringLiteral("Happy Birthday Dad"));
}

void TestAssets::thePagePlusCatalogueTreeAndSearchWork()
{
    if (!PagePlus::available())
        QSKIP("the PagePlus X8 template archive is not on this machine");

    const QStringList families = PagePlus::families();
    QVERIFY(!families.isEmpty());

    int reachable = 0;
    for (const QString &family : families) {
        const QStringList packs = PagePlus::packs(family);
        QVERIFY2(!packs.isEmpty(), qPrintable(family));
        for (const QString &pack : packs) {
            for (const QString &group : PagePlus::groups(family, pack))
                reachable += PagePlus::entriesIn(family, pack, group).size();
        }
    }
    // Every row in the catalogue is reachable through the tree — a template
    // the tree cannot show is a template that is not offered.
    QCOMPARE(reachable, PagePlus::entries().size());

    QVERIFY(PagePlus::search(QString()).isEmpty());
    const QVector<PagePlus::Entry> hits = PagePlus::search(families.first().toLower());
    QVERIFY(!hits.isEmpty());

    // At least one entry resolves to a file that is really there, and to its
    // preview JPEG — "with the preview already generated for every one".
    int withFiles = 0;
    int withPreviews = 0;
    for (const PagePlus::Entry &entry : PagePlus::entries()) {
        if (!PagePlus::pppPath(entry).isEmpty())
            ++withFiles;
        if (!PagePlus::previewPath(entry).isEmpty())
            ++withPreviews;
    }
    QCOMPARE(withFiles, PagePlus::entries().size());
    QCOMPARE(withPreviews, PagePlus::entries().size());
}

// ------------------------------------------------------------------ How To

void TestAssets::everyHowToTopicHasStepsAndMostHaveAnAction()
{
    QVERIFY(howToTopics().size() >= 20);
    QStringList ids;
    int withAction = 0;
    for (const HowToTopic &topic : howToTopics()) {
        QVERIFY(!topic.id.isEmpty());
        QVERIFY(!topic.title.isEmpty());
        QVERIFY(!topic.group.isEmpty());
        QVERIFY2(topic.steps.size() >= 2, qPrintable(topic.id));
        for (const QString &step : topic.steps)
            QVERIFY(!step.isEmpty());
        QVERIFY2(!ids.contains(topic.id), qPrintable(topic.id));
        ids.append(topic.id);
        QCOMPARE(howToTopic(topic.id).title, topic.title);
        if (!topic.action.isEmpty())
            ++withAction;
    }
    // The Do It button is the reason the panel is worth having over a page of
    // the manual, so most topics name the action they are about. That the
    // actions are real is asserted in tst_window, which has a window to ask.
    QVERIFY(withAction > howToTopics().size() / 2);

    const QStringList groups = howToGroups();
    QVERIFY(groups.size() >= 5);
    int reachable = 0;
    for (const QString &group : groups)
        reachable += howToTopicsIn(group).size();
    QCOMPARE(reachable, howToTopics().size());
}

void TestAssets::howToSearchFindsATopicByWhatItIsFor()
{
    QVERIFY(searchHowTo(QString()).isEmpty());

    // By a word in the steps rather than in the title: nobody looks up
    // "Fill a frame with placeholder text", they look up "lorem".
    bool found = false;
    for (const HowToTopic &topic : searchHowTo(QStringLiteral("lorem"))) {
        if (topic.id == QStringLiteral("placeholder-text"))
            found = true;
    }
    QVERIFY(found);

    QVERIFY(!searchHowTo(QStringLiteral("booklet")).isEmpty());
    QVERIFY(!searchHowTo(QStringLiteral("spot colour")).isEmpty());
}

// JAN-1003 e: How To turns to the topic about whatever was clicked, so every
// tool on the rail — each flyout member too — every Studio panel and every
// menu has to have one. A tool or panel added later without a line in
// HowTo.cpp's context table fails here, by name, rather than leaving How To
// silent when somebody clicks it.
void TestAssets::everyToolPanelAndMenuHasAHowToTopic()
{
    QString error;
    QVERIFY2(UiSpec::load(&error), qPrintable(error));
    QStringList missing;
    const auto check = [&missing](const QString &what, const QString &topic) {
        if (topic.isEmpty() || Asset::howToTopic(topic).isNull())
            missing << QStringLiteral("%1 → \"%2\"").arg(what, topic);
    };
    int tools = 0;
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.id.isEmpty())
            continue; // a separator
        ++tools;
        check(QStringLiteral("tool %1").arg(slot.id), Asset::howToTopicForTool(slot.id));
        for (const UiSpec::ToolMember &member : slot.members) {
            ++tools;
            check(QStringLiteral("tool %1/%2").arg(slot.id, member.id),
                  Asset::howToTopicForTool(member.id, slot.id));
        }
    }
    int panels = 0;
    for (const UiSpec::Panel &panel : UiSpec::panels()) {
        ++panels;
        check(QStringLiteral("panel %1").arg(panel.id), Asset::howToTopicForPanel(panel.id));
    }
    int commands = 0;
    std::function<void(const QVector<UiSpec::MenuItem> &, const QString &)> walk;
    walk = [&](const QVector<UiSpec::MenuItem> &items, const QString &prefix) {
        for (const UiSpec::MenuItem &item : items) {
            if (item.kind == QLatin1String("sep"))
                continue;
            const QString id = prefix + QLatin1Char('.') + item.id;
            if (item.kind == QLatin1String("submenu")) {
                walk(item.items, id);
                continue;
            }
            ++commands;
            check(QStringLiteral("command %1").arg(id), Asset::howToPlaceForAction(id).topic);
        }
    };
    for (const UiSpec::Menu &menu : UiSpec::menus()) {
        check(QStringLiteral("menu %1").arg(menu.id), Asset::howToTopicForMenu(menu.id));
        walk(menu.items, menu.id);
    }
    QVERIFY(tools > 60);
    QVERIFY(panels >= 22);
    QVERIFY(commands > 300);
    QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QLatin1Char('\n'))));

    // A command a topic's picture shows lands on that step, not just the topic.
    const Asset::HowToPlace print = Asset::howToPlaceForAction(QStringLiteral("file.print"));
    QCOMPARE(print.topic, QStringLiteral("print-booklet"));
    QCOMPARE(print.step, 1);
    // And a member with no line of its own takes its slot's.
    QCOMPARE(Asset::howToTopicForTool(QStringLiteral("star-5"), QStringLiteral("smart-shapes")),
             QStringLiteral("draw-shapes"));
}

void TestAssets::everyHowToTopicHasAPictureInBothThemes()
{
    // JAN-998: every topic shows the part of the application it is about, and
    // the picture is there in both themes. A topic added without one, or a
    // shot whose file was never taken, fails here rather than showing a
    // panel with a gap in it. That each target is still something the window
    // can photograph is tst_window's HowToRow, which has a window.
    static const QStringList kinds = {QStringLiteral("menu"), QStringLiteral("tool"),
                                      QStringLiteral("panel"), QStringLiteral("dialog"),
                                      QStringLiteral("textbar")};
    QStringList keys;
    for (const HowToTopic &topic : howToTopics()) {
        QVERIFY2(!topic.shots.isEmpty(), qPrintable(topic.id + QStringLiteral(" has no picture")));
        for (const HowToShot &shot : topic.shots) {
            QVERIFY2(shot.step >= 0 && shot.step < topic.steps.size(), qPrintable(shot.key));
            QVERIFY2(kinds.contains(shot.target.section(QLatin1Char(':'), 0, 0)),
                     qPrintable(shot.key + QLatin1Char(' ') + shot.target));
            QVERIFY2(!keys.contains(shot.key), qPrintable(shot.key));
            keys.append(shot.key);
            for (const bool dark : {false, true}) {
                const QString path = howToShotPath(shot.key, dark);
                QVERIFY2(QFile::exists(path),
                         qPrintable(path + QStringLiteral(" is missing — run tools/howto-shots.sh")));
                const QImage picture(path);
                QVERIFY2(!picture.isNull(), qPrintable(path));
                QVERIFY2(picture.width() >= 40 && picture.height() >= 20, qPrintable(path));
            }
        }
    }

    // And no picture is left behind by a shot that was taken out.
    const QStringList files = QDir(QStringLiteral(":/assets/howto")).entryList(QDir::Files);
    QCOMPARE(files.size(), keys.size() * 2);
}

void TestAssets::everyElementOfEveryIconDrawsSomething()
{
    // JAN-1074. The Qt the Windows build ships, 6.9.3, drew no stroke at all
    // for a class-styled element carrying `stroke-dasharray="…"` or
    // `style="stroke-width:…"` -- 55 elements in 42 icons, every guide and
    // hidden edge and every thick sample, while Jan's 6.12 drew them all. Two
    // select tools came out as the same square, which is how CI saw it.
    //
    // So: each element on its own, under the icon's own <style>, has to put
    // ink down. This runs under whatever Qt the build has, which in CI is the
    // Windows one; the icongen lint says why it failed, this says that it did.
    static const QRegularExpression tone(QStringLiteral("var\\(--icon-[a-z]+,(#[0-9a-f]+)\\)"));
    static const QRegularExpression element(QStringLiteral(
        "<(?:path|rect|circle|ellipse|line|polyline|polygon)\\b[^>]*/>"));
    const auto ink = [](const QString &svg) {
        QSvgRenderer renderer(svg.toUtf8());
        QImage img(32, 32, QImage::Format_ARGB32);
        img.fill(Qt::transparent);
        QPainter p(&img);
        renderer.render(&p, QRectF(0, 0, 32, 32));
        p.end();
        int n = 0;
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x)
                n += qAlpha(img.pixel(x, y)) > 0;
        return n;
    };

    // The negative control: a fill on an open subpath draws nothing anywhere,
    // so the harness has to see that, or a pass below proves nothing.
    const QString control = QStringLiteral(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 16 16\"><style>"
        ".bf{fill:#000;stroke:none}</style><path class=\"bf\" d=\"M2 2L14 14\"/></svg>");
    QCOMPARE(ink(control), 0);

    QStringList dead;
    int icons = 0;
    const QDir dir(QStringLiteral(":/assets/icons"));
    for (const QString &file : dir.entryList({QStringLiteral("*.svg")}, QDir::Files)) {
        if (file == QStringLiteral("sprite.svg"))
            continue;
        QFile f(dir.filePath(file));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString svg = QString::fromUtf8(f.readAll()).replace(tone, QStringLiteral("\\1"));
        QList<QRegularExpressionMatch> els;
        for (auto it = element.globalMatch(svg); it.hasNext();)
            els << it.next();
        QVERIFY2(!els.isEmpty(), qPrintable(file + QStringLiteral(" has no elements")));
        ++icons;
        const qsizetype from = els.first().capturedStart();
        const qsizetype to = els.last().capturedEnd();
        for (const auto &m : els)
            if (ink(svg.left(from) + m.captured() + svg.mid(to)) == 0)
                dead << file + QStringLiteral(": ") + m.captured();
    }
    QVERIFY2(icons > 400, qPrintable(QStringLiteral("only %1 icons in :/assets/icons").arg(icons)));
    QVERIFY2(dead.isEmpty(),
             qPrintable(QStringLiteral("%1 element(s) draw nothing under Qt %2:\n  %3")
                            .arg(dead.size())
                            .arg(QString::fromLatin1(qVersion()))
                            .arg(dead.join(QStringLiteral("\n  ")))));
}

void TestAssets::anOnlineLicenceSaysWhetherItAsksForCredit()
{
    // JAN-1097. Openverse's codes, written as people write them.
    QCOMPARE(Asset::Online::licenceName(QStringLiteral("by"), QStringLiteral("2.0")),
             QStringLiteral("CC BY 2.0"));
    QCOMPARE(Asset::Online::licenceName(QStringLiteral("by-nc-sa"), QStringLiteral("4.0")),
             QStringLiteral("CC BY-NC-SA 4.0"));
    QCOMPARE(Asset::Online::licenceName(QStringLiteral("cc0"), QStringLiteral("1.0")),
             QStringLiteral("CC0 1.0"));
    QCOMPARE(Asset::Online::licenceName(QStringLiteral("pdm"), QStringLiteral("1.0")),
             QStringLiteral("Public Domain Mark 1.0"));

    const auto asks = [](const char *licence) {
        Doc::Credit c;
        c.licence = QString::fromLatin1(licence);
        return c.requiresAttribution();
    };
    QVERIFY(asks("CC BY 2.0"));
    QVERIFY(asks("CC BY-SA 4.0"));
    QVERIFY(asks("CC-BY-4.0"));
    QVERIFY(asks("cc by-nc 3.0"));
    QVERIFY(!asks("CC0 1.0"));
    QVERIFY(!asks("Public Domain Mark 1.0"));
    QVERIFY(!asks("MIT"));
    QVERIFY(!asks("Apache 2.0"));

    // Openverse's search asks for commercial use unless told not to, and
    // never asks for more than an anonymous caller is given.
    const QUrl url = Asset::Online::searchUrl(Asset::Online::Source::Photos,
                                              QStringLiteral(" red  boat "), true);
    QCOMPARE(url.host(), QStringLiteral("api.openverse.org"));
    QVERIFY2(url.query().contains(QStringLiteral("license_type=commercial")), qPrintable(url.toString()));
    QVERIFY2(url.query().contains(QStringLiteral("q=red boat"))
                 || url.query().contains(QStringLiteral("q=red%20boat")),
             qPrintable(url.toString()));
    QVERIFY(!Asset::Online::searchUrl(Asset::Online::Source::Photos, QStringLiteral("x"), false)
                 .query()
                 .contains(QStringLiteral("license_type")));

    // A credit with no line of its own is written out of its parts.
    Doc::Credit bare;
    bare.title = QStringLiteral("Harbour");
    bare.creator = QStringLiteral("Someone");
    bare.licence = QStringLiteral("CC BY 4.0");
    bare.source = QStringLiteral("Openverse");
    QCOMPARE(Doc::creditLine(bare), QStringLiteral("“Harbour” by Someone, CC BY 4.0, via Openverse"));
    QCOMPARE(Doc::creditLine(Doc::Credit::fromJson(bare.toJson())), Doc::creditLine(bare));
}

QTEST_MAIN(TestAssets)
#include "tst_assets.moc"
