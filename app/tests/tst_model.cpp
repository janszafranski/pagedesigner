#include "TestEnvironment.h"

#include "doc/Publication.h"
#include "doc/UndoStack.h"

#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

using namespace Doc;

/** The publication model and the undo stack (parity A and C: "pages, spreads,
 *  objects, the unit system, and a real undo stack with coalescing"). */
class TestModel : public QObject
{
    Q_OBJECT

    PAGEDESIGNER_TEST_ENVIRONMENT

private Q_SLOTS:
    void aNewPublicationIsOnePageOfA4();
    void pagesAddAndRemove();
    void thePublicationAlwaysKeepsOnePage();
    void spreadsPairUpAfterThePlate();
    void spreadsAreOnePageWhenNotFacing();
    void objectsAddUpdateAndRemove();
    void reorderingChangesTheZOrder();
    void hitTestingFollowsTheShape();
    void rotationGrowsTheBoundingBox();
    void jsonRoundTripsEverything();
    void undoRestoresWhatWasThere();
    void undoCoalescesADragIntoOneEntry();
    void breakMergeEndsTheRun();
    void aDifferentKeyStartsANewEntry();
    void undoWithNoChangePushesNothing();
    void redoReappliesTheChange();
    void assetsAreContentAddressed();

    // --- P2: pages, masters, layers, guides and numbering ---
    void pagesDuplicateAndReorder();
    void bulkPageOperations();
    void mastersAreNamedAddedAndDeleted();
    void aPageCanCarrySeveralMasters();
    void swappingAMasterReplacesItEverywhere();
    void aPageCanOverrideOneMasterObject();
    void aDualMasterBacksLeftAndRightPages();
    void layersArePerPageAndOrderThePaint();
    void layersHideLockAndMerge();
    void mergingLayersKeepsEveryObjectInPaintOrder();
    void guidesLiveOnAPageAndOnAMaster();
    void aStickyGuideTakesItsObjectsWithIt();
    void guidesCopyAndDistribute();
    void layoutGuidesComputeRowsAndColumns();
    void pageNumbersFollowSectionsAndRestarts();
    void pageNumberFieldsReadThePage();
    void repeatedObjectsAreFoundAndPromoted();
    void landscapeTurnsTheMarginsWithThePage();
    void everythingNewSurvivesAJsonRoundTrip();
    void resizingRefitsEveryPageAndMaster();
    void resizingToAnotherShapeCentresAndKeepsProportions();
    void aPictureGridLaysItsCellsOutAndReflows();
    void aPictureCollageSpansCellsAndSurvivesAFile();

    // --- P7: the structured content (parity F) ---
    void aTableOnAPageTakesItsOwnSize();
    void typingInACellGrowsTheRow();
    void aTableFormatCanBeSavedWithThePublication();
    void frameTextBecomesATableAndComesBack();
    void aChartReadsATableElsewhereInThePublication();
    void aCalendarRebuildsWhenTheEventsChange();
    void aConnectorFollowsTheShapesItJoins();
    void connectionPointsAreTheObjectsOwn();
    void aContentsListIsCollectedFromTheHeadingStyles();
    void anIndexIsCollectedFromTheMarks();
    void generatedTextUpdatesInPlace();
    void aMergeOf500RecordsProduces500Records();
    void aMergeToLabelsTilesTheSheet();
    void theContentModelSurvivesAJsonRoundTrip();
    void contentOperationsAreUndone();
};

void TestModel::aNewPublicationIsOnePageOfA4()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    QCOMPARE(p->pageCount(), 1);
    QCOMPARE(p->masters().size(), 1);
    QCOMPARE(p->masters().first().name, QStringLiteral("Master A"));
    QVERIFY(qAbs(p->setup().width - 595.276) < 0.01);
    QVERIFY(qAbs(p->setup().height - 841.89) < 0.01);
    QCOMPARE(p->unit(), Units::Unit::Millimetres);
    // A publication nobody has touched is not modified, or every launch would
    // offer to save an empty page on the way out.
    QVERIFY(!p->isModified());
    QVERIFY(p->filePath().isEmpty());
    // The page's master is a master that exists.
    QVERIFY(p->masterForPage(0) != nullptr);
}

void TestModel::pagesAddAndRemove()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    QSignalSpy structure(p.data(), &Publication::structureChanged);

    QCOMPARE(p->addPage(), 1);
    QCOMPARE(p->addPage(0), 1); // inserted after page 1, so pushing the other down
    QCOMPARE(p->pageCount(), 3);
    QVERIFY(structure.count() >= 2);

    const QString insertedId = p->page(1).id;
    p->removePage(1);
    QCOMPARE(p->pageCount(), 2);
    for (const Page &page : p->pages())
        QVERIFY(page.id != insertedId);
}

void TestModel::thePublicationAlwaysKeepsOnePage()
{
    // A publication with no pages has nothing to be: every page-removal path
    // has to stop at one rather than leaving the canvas with nothing to draw.
    QScopedPointer<Publication> p(Publication::createDefault());
    p->removePage(0);
    QCOMPARE(p->pageCount(), 1);
}

void TestModel::spreadsPairUpAfterThePlate()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    PageSetup s = p->setup();
    s.facingPages = true;
    p->setSetup(s);
    for (int i = 0; i < 5; ++i)
        p->addPage();
    QCOMPARE(p->pageCount(), 6);

    // Page 1 stands alone on the right, then 2-3, 4-5, 6 — which is how a
    // bound publication actually reads.
    QCOMPARE(p->spread(0), QVector<int>({0}));
    QCOMPARE(p->spread(1), QVector<int>({1, 2}));
    QCOMPARE(p->spread(2), QVector<int>({3, 4}));
    QCOMPARE(p->spread(3), QVector<int>({5}));
    QCOMPARE(p->spreadOfPage(0), 0);
    QCOMPARE(p->spreadOfPage(2), 1);
    QCOMPARE(p->spreadOfPage(5), 3);
    QCOMPARE(p->spreadFor(4), QVector<int>({3, 4}));

    // Every page is in exactly one spread, and no spread names a page twice.
    QVector<int> seen;
    for (int i = 0; i < p->spreadCount(); ++i)
        seen += p->spread(i);
    std::sort(seen.begin(), seen.end());
    QCOMPARE(seen, QVector<int>({0, 1, 2, 3, 4, 5}));
}

void TestModel::spreadsAreOnePageWhenNotFacing()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    p->addPage();
    QVERIFY(!p->setup().facingPages);
    QCOMPARE(p->spreadCount(), 2);
    QCOMPARE(p->spread(1), QVector<int>({1}));
}

void TestModel::objectsAddUpdateAndRemove()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    PageObject o;
    o.type = ObjectType::TextFrame;
    o.box = QRectF(10, 20, 100, 50);
    o.text = QStringLiteral("Hello");

    const QString id = p->addObject(o);
    QVERIFY(!id.isEmpty());
    QCOMPARE(p->objects().size(), 1);
    QVERIFY(p->isModified());

    const PageObject *stored = p->object(id);
    QVERIFY(stored);
    QCOMPARE(stored->text, QStringLiteral("Hello"));

    PageObject edited = *stored;
    edited.text = QStringLiteral("Changed");
    p->updateObject(edited);
    QCOMPARE(p->object(id)->text, QStringLiteral("Changed"));

    p->removeObject(id);
    QCOMPARE(p->objects().size(), 0);
    QVERIFY(p->object(id) == nullptr);
}

void TestModel::reorderingChangesTheZOrder()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    PageObject a;
    a.box = QRectF(0, 0, 10, 10);
    PageObject b = a;
    const QString first = p->addObject(a);
    const QString second = p->addObject(b);
    QCOMPARE(p->indexOfObject(first), 0);
    QCOMPARE(p->indexOfObject(second), 1);

    p->reorderObject(first, 1);
    QCOMPARE(p->indexOfObject(first), 1);
    QCOMPARE(p->indexOfObject(second), 0);

    // Out-of-range targets clamp rather than corrupting the list.
    p->reorderObject(first, 99);
    QCOMPARE(p->objects().size(), 2);
    QCOMPARE(p->indexOfObject(first), 1);
}

void TestModel::hitTestingFollowsTheShape()
{
    PageObject rect;
    rect.type = ObjectType::Rectangle;
    rect.box = QRectF(0, 0, 100, 100);
    QVERIFY(rect.contains(QPointF(5, 5)));
    QVERIFY(rect.contains(QPointF(50, 50)));
    QVERIFY(!rect.contains(QPointF(-1, 50)));

    PageObject ellipse = rect;
    ellipse.type = ObjectType::Ellipse;
    QVERIFY(ellipse.contains(QPointF(50, 50)));
    // The corner of the bounding box is outside the ellipse, which is the
    // whole point of testing the shape rather than the box.
    QVERIFY(!ellipse.contains(QPointF(2, 2)));

    PageObject line;
    line.type = ObjectType::Line;
    line.box = QRectF(0, 0, 100, 100);
    line.line = Ink::Stroke::solid(Ink::Colour::grey(1.0), 1.0);
    QVERIFY(line.contains(QPointF(50, 50)));
    QVERIFY(!line.contains(QPointF(90, 10)));
}

void TestModel::rotationGrowsTheBoundingBox()
{
    PageObject o;
    o.box = QRectF(0, 0, 100, 20);
    QCOMPARE(o.bounds(), QRectF(0, 0, 100, 20));

    o.rotation = 90;
    const QRectF turned = o.bounds();
    QVERIFY(qAbs(turned.width() - 20) < 0.01);
    QVERIFY(qAbs(turned.height() - 100) < 0.01);
    // Turning about the centre keeps the centre.
    QVERIFY(qAbs(turned.center().x() - 50) < 0.01);
    QVERIFY(qAbs(turned.center().y() - 10) < 0.01);

    // And the hit test turns with it: a point inside the turned box is in.
    QVERIFY(o.contains(QPointF(50, 60)));
    QVERIFY(!o.contains(QPointF(5, 10)));
}

void TestModel::jsonRoundTripsEverything()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    p->setName(QStringLiteral("Round Trip"));
    p->setUnit(Units::Unit::Picas);
    p->setScale(0.5);
    PageSetup s = p->setup();
    s.facingPages = true;
    s.bleed = 9;
    p->setSetup(s);
    p->addPage();
    p->addMaster();
    p->setCurrentPageIndex(1);

    PageObject o;
    o.type = ObjectType::ArtisticText;
    o.name = QStringLiteral("Headline");
    o.box = QRectF(12.5, 24.25, 180, 42);
    o.rotation = 7.5;
    o.opacity = 0.8;
    o.locked = true;
    o.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(0, 100, 100, 0));
    o.line = Ink::Stroke::solid(Ink::Colour::rgb8(0, 255, 0), 1.5);
    o.cornerRadius = 3;
    o.text = QStringLiteral("Two\nlines");
    o.style.family = QStringLiteral("DejaVu Serif");
    o.style.size = 42;
    o.style.bold = true;
    o.style.italic = true;
    o.style.underline = true;
    o.style.lineHeight = 1.15;
    o.style.colour = Ink::Colour::rgb8(0, 0, 255);
    o.style.align = Qt::AlignHCenter;
    o.style.inset = 4;
    o.style.columns = 3;
    o.style.columnGap = 8;
    const QString id = p->addObject(o);
    const QString key = p->addAsset(QStringLiteral("data:image/png;base64,AAAA"));

    const QJsonObject json = p->toJson();

    QScopedPointer<Publication> back(new Publication());
    QString error;
    QVERIFY2(back->loadJson(json, &error), qPrintable(error));

    QCOMPARE(back->name(), p->name());
    QCOMPARE(back->unit(), Units::Unit::Picas);
    QCOMPARE(back->scale(), 0.5);
    QCOMPARE(back->setup().facingPages, true);
    QCOMPARE(back->setup().bleed, 9.0);
    QCOMPARE(back->pageCount(), 2);
    QCOMPARE(back->masters().size(), 2);
    QCOMPARE(back->currentPageIndex(), 1);
    QCOMPARE(back->asset(key), QStringLiteral("data:image/png;base64,AAAA"));

    const PageObject *r = back->object(id);
    QVERIFY(r);
    QCOMPARE(r->type, ObjectType::ArtisticText);
    QCOMPARE(r->name, o.name);
    QCOMPARE(r->box, o.box);
    QCOMPARE(r->rotation, o.rotation);
    QCOMPARE(r->opacity, o.opacity);
    QCOMPARE(r->locked, true);
    QVERIFY(r->fill == o.fill);
    QVERIFY(r->line == o.line);
    // The CMYK fill came back as CMYK, with the numbers that were typed —
    // which is the `P6` pipeline's whole claim, asserted here on the file
    // round-trip as well as in tst_colour.
    QCOMPARE(r->fill.colour().space, Ink::Space::Cmyk);
    QCOMPARE(r->fill.colour().magenta(), 1.0);
    QCOMPARE(r->line.width, 1.5);
    QCOMPARE(r->cornerRadius, o.cornerRadius);
    QCOMPARE(r->text, o.text);
    QVERIFY(r->style == o.style);

    // The object was built by hand with words in `text` and no story — which
    // is exactly the shape of a text object in a file written before `P3`.
    // Loading gives it one, taking its own TextStyle as the story's starting
    // formatting rather than throwing it away (Publication::adoptLooseText).
    QVERIFY(!r->storyId.isEmpty());
    const Text::Story *story = back->story(r->storyId);
    QVERIFY(story);
    QCOMPARE(story->plainText(), o.text);
    QCOMPARE(story->frames, QStringList{id});
    QCOMPARE(*story->paragraphs.at(0).formatAt(0).family, QStringLiteral("DejaVu Serif"));
    QCOMPARE(*story->paragraphs.at(0).formatAt(0).size, 42.0);
    QVERIFY(story->paragraphs.at(0).formatAt(0).bold.value_or(false));
    QCOMPARE(*story->paragraphs.at(0).format.align, Text::Align::Centre);

    // So the first trip normalises and the *second* is byte-identical, which
    // is what makes a `.pagc` diffable and a save idempotent.
    const QJsonObject normalised = back->toJson();
    QScopedPointer<Publication> again(new Publication());
    QVERIFY2(again->loadJson(normalised, &error), qPrintable(error));
    QCOMPARE(again->toJson(), normalised);
}

void TestModel::undoRestoresWhatWasThere()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    UndoStack undo(p.data());

    PageObject o;
    o.box = QRectF(0, 0, 50, 50);
    undo.begin();
    const QString id = p->addObject(o);
    undo.commit(QStringLiteral("Draw Rectangle"));

    QVERIFY(undo.canUndo());
    QCOMPARE(undo.undoText(), QStringLiteral("Draw Rectangle"));
    QCOMPARE(p->objects().size(), 1);

    undo.undo();
    QCOMPARE(p->objects().size(), 0);
    QVERIFY(!undo.canUndo());
    QVERIFY(undo.canRedo());

    undo.redo();
    QCOMPARE(p->objects().size(), 1);
    QVERIFY(p->object(id) != nullptr);
}

void TestModel::undoCoalescesADragIntoOneEntry()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    UndoStack undo(p.data());

    PageObject o;
    o.box = QRectF(0, 0, 50, 50);
    undo.begin();
    const QString id = p->addObject(o);
    undo.commit(QStringLiteral("Draw Rectangle"));
    undo.breakMerge();
    QCOMPARE(undo.count(), 1);

    // Twenty mouse-move events during one drag, all carrying the same key.
    for (int i = 1; i <= 20; ++i) {
        PageObject moved = *p->object(id);
        moved.box.moveTo(i, i);
        undo.begin();
        p->updateObject(moved);
        undo.commit(QStringLiteral("Move Object"), QStringLiteral("move:") + id);
    }

    // One entry for the whole drag, not twenty — which is the difference
    // between an undo stack and a keystroke log.
    QCOMPARE(undo.count(), 2);
    QCOMPARE(p->object(id)->box.topLeft(), QPointF(20, 20));

    // And undoing it goes back to where the drag started, not to step 19.
    undo.undo();
    QCOMPARE(p->object(id)->box.topLeft(), QPointF(0, 0));
    QCOMPARE(p->objects().size(), 1);
}

void TestModel::breakMergeEndsTheRun()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    UndoStack undo(p.data());
    PageObject o;
    o.box = QRectF(0, 0, 50, 50);
    undo.begin();
    const QString id = p->addObject(o);
    undo.commit(QStringLiteral("Draw"));
    undo.breakMerge();

    const auto drag = [&](double to) {
        PageObject moved = *p->object(id);
        moved.box.moveTo(to, to);
        undo.begin();
        p->updateObject(moved);
        undo.commit(QStringLiteral("Move Object"), QStringLiteral("move:") + id);
    };

    drag(10);
    drag(20);
    QCOMPARE(undo.count(), 2);

    // The mouse came up: the next drag of the same object is its own entry.
    undo.breakMerge();
    drag(30);
    QCOMPARE(undo.count(), 3);

    undo.undo();
    QCOMPARE(p->object(id)->box.topLeft(), QPointF(20, 20));
}

void TestModel::aDifferentKeyStartsANewEntry()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    UndoStack undo(p.data());
    PageObject o;
    o.box = QRectF(0, 0, 50, 50);
    undo.begin();
    const QString id = p->addObject(o);
    undo.commit(QStringLiteral("Draw"));

    PageObject moved = *p->object(id);
    moved.box.moveTo(10, 10);
    undo.begin();
    p->updateObject(moved);
    undo.commit(QStringLiteral("Move Object"), QStringLiteral("move:") + id);

    PageObject sized = *p->object(id);
    sized.box.setWidth(80);
    undo.begin();
    p->updateObject(sized);
    undo.commit(QStringLiteral("Resize Object"), QStringLiteral("resize:") + id);

    // A move then a resize is two entries, even though both carried a key.
    QCOMPARE(undo.count(), 3);
    undo.undo();
    QCOMPARE(p->object(id)->box.width(), 50.0);
    QCOMPARE(p->object(id)->box.topLeft(), QPointF(10, 10));
}

void TestModel::undoWithNoChangePushesNothing()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    UndoStack undo(p.data());
    undo.begin();
    // Setting a value to what it already is is not a change.
    p->setUnit(p->unit());
    undo.commit(QStringLiteral("Change Nothing"));
    QCOMPARE(undo.count(), 0);
    QVERIFY(!undo.canUndo());
}

void TestModel::redoReappliesTheChange()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    UndoStack undo(p.data());
    undo.begin();
    p->setName(QStringLiteral("After"));
    undo.commit(QStringLiteral("Rename"));

    undo.undo();
    QCOMPARE(p->name(), QStringLiteral("Untitled Publication"));
    undo.redo();
    QCOMPARE(p->name(), QStringLiteral("After"));
}

void TestModel::assetsAreContentAddressed()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->addAsset(QStringLiteral("data:image/png;base64,ONE"));
    const QString b = p->addAsset(QStringLiteral("data:image/png;base64,ONE"));
    const QString c = p->addAsset(QStringLiteral("data:image/png;base64,TWO"));
    QCOMPARE(a, b);
    QVERIFY(a != c);
    QCOMPARE(p->assets().size(), 2);
}

// ------------------------------- P2: pages, masters, layers, guides, numbers

namespace {

/** A plain rectangle at @a box, for the tests that only need something to be
 *  on a page. */
PageObject rect(const QRectF &box, const QString &text = {})
{
    PageObject o;
    o.type = ObjectType::Rectangle;
    o.box = box;
    o.text = text;
    return o;
}

} // namespace

void TestModel::pagesDuplicateAndReorder()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    p->addObject(rect(QRectF(10, 10, 40, 20), QStringLiteral("one")));
    const QString layer = p->currentLayer();
    QVERIFY(!layer.isEmpty());

    const int copy = p->duplicatePage(0);
    QCOMPARE(copy, 1);
    QCOMPARE(p->pageCount(), 2);
    // The copy has the objects, with ids of its own — the two pages are not
    // two views of one set of objects.
    QCOMPARE(p->objectsOfPage(1).size(), 1);
    QVERIFY(p->objectsOfPage(1).first().id != p->objectsOfPage(0).first().id);
    QCOMPARE(p->objectsOfPage(1).first().box, QRectF(10, 10, 40, 20));
    // And layers of its own, with the objects on them.
    QVERIFY(p->page(1).layers.first().id != p->page(0).layers.first().id);
    QCOMPARE(p->objectsOfPage(1).first().layerId, p->page(1).layers.first().id);
    QCOMPARE(p->objectsInPaintOrder(1).size(), 1);

    // The copy's text is a story of its own (JAN-1116). Shared, the two pages
    // were one chain: the copy's frames showed what the original's left over,
    // which was nothing, and editing one page edited the other.
    {
        QScopedPointer<Publication> t(Publication::createDefault());
        const QString first = t->addTextFrame(QRectF(20, 20, 120, 40));
        const QString second = t->addTextFrame(QRectF(20, 200, 120, 400));
        QVERIFY(t->linkFrames(first, second));
        const QString storyId = t->object(first)->storyId;
        QCOMPARE(t->object(second)->storyId, storyId);
        Text::Story words = *t->story(storyId);
        QString long_;
        for (int i = 0; i < 40; ++i)
            long_ += QStringLiteral("Words enough to run into the second frame. ");
        words.insert(words.begin(), long_);
        t->setStory(words);
        const int storiesBefore = t->storyIds().size();

        QCOMPARE(t->duplicatePage(0), 1);
        const QVector<PageObject> copies = t->objectsOfPage(1);
        QCOMPARE(copies.size(), 2);
        const QString copyStory = copies.at(0).storyId;
        QVERIFY(!copyStory.isEmpty());
        QVERIFY(copyStory != storyId);
        QCOMPARE(copies.at(1).storyId, copyStory); // the chain stays a chain
        QCOMPARE(t->storyIds().size(), storiesBefore + 1);
        QCOMPARE(t->story(copyStory)->frames,
                 (QStringList{copies.at(0).id, copies.at(1).id}));
        QCOMPARE(t->story(storyId)->frames, (QStringList{first, second}));
        QCOMPARE(t->story(copyStory)->plainText(), t->story(storyId)->plainText());
        // Both pages show all of it, from the first frame on.
        for (const QString &frame : {first, second, copies.at(0).id, copies.at(1).id}) {
            const QString shown = t->storyIdForFrame(frame);
            const Text::FrameResult *laid = t->layoutFor(shown).frame(frame);
            QVERIFY2(laid && !laid->lines.isEmpty(), qPrintable(frame));
        }
        // And they are separate pieces of writing.
        Text::Story edited = *t->story(copyStory);
        edited.insert(edited.begin(), QStringLiteral("Only on the copy. "));
        t->setStory(edited);
        QVERIFY(!t->story(storyId)->plainText().startsWith(QStringLiteral("Only")));
    }

    // Reordering moves the page and takes the current page with it.
    p->addPage();
    QCOMPARE(p->pageCount(), 3);
    p->setCurrentPageIndex(2);
    const QString wasCurrent = p->page(2).id;
    p->movePage(2, 0);
    QCOMPARE(p->page(0).id, wasCurrent);
    QCOMPARE(p->currentPageIndex(), 0);
}

void TestModel::bulkPageOperations()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    QCOMPARE(p->addPages(5), 1);
    QCOMPARE(p->pageCount(), 6);

    // Deleting several at once deletes those pages, not the ones that happen
    // to be at those indices after the first removal.
    for (int i = 0; i < p->pageCount(); ++i)
        p->setPageTitle(i, QStringLiteral("page-%1").arg(i));
    p->removePages({1, 3, 4});
    QCOMPARE(p->pageCount(), 3);
    QCOMPARE(p->page(0).title, QStringLiteral("page-0"));
    QCOMPARE(p->page(1).title, QStringLiteral("page-2"));
    QCOMPARE(p->page(2).title, QStringLiteral("page-5"));

    // And it still refuses to take the last page.
    p->removePages({0, 1, 2});
    QCOMPARE(p->pageCount(), 1);
}

void TestModel::mastersAreNamedAddedAndDeleted()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    QCOMPARE(p->masters().first().name, QStringLiteral("Master A"));
    const QString b = p->addMaster();
    QCOMPARE(p->master(b)->name, QStringLiteral("Master B"));
    const QString named = p->addMaster(QStringLiteral("Chapter opener"));
    QCOMPARE(p->master(named)->name, QStringLiteral("Chapter opener"));

    p->setMasterName(named, QStringLiteral("Opener"));
    QCOMPARE(p->master(named)->name, QStringLiteral("Opener"));

    // A duplicate takes the objects and the guides, with ids of its own.
    p->setEditingMaster(b);
    p->addObject(rect(QRectF(0, 0, 10, 10)));
    p->addGuide(Qt::Vertical, 100);
    p->setEditingMaster(QString());
    const QString copy = p->duplicateMaster(b);
    QCOMPARE(p->master(copy)->objects.size(), 1);
    QCOMPARE(p->master(copy)->guides.size(), 1);
    QVERIFY(p->master(copy)->objects.first().id != p->master(b)->objects.first().id);

    // Deleting a master unassigns it; a page is never left naming a master
    // that is gone.
    p->setPageMaster(0, b);
    QCOMPARE(p->masterForPage(0)->id, b);
    p->removeMaster(b);
    QVERIFY(p->master(b) == nullptr);
    QVERIFY(p->masterForPage(0) != nullptr);

    // And the last one cannot be deleted.
    while (p->masters().size() > 1)
        p->removeMaster(p->masters().last().id);
    p->removeMaster(p->masters().first().id);
    QCOMPARE(p->masters().size(), 1);
}

void TestModel::aPageCanCarrySeveralMasters()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->masters().first().id;
    const QString b = p->addMaster();

    p->setEditingMaster(a);
    p->addObject(rect(QRectF(0, 0, 10, 10), QStringLiteral("from A")));
    p->setEditingMaster(b);
    p->addObject(rect(QRectF(20, 20, 10, 10), QStringLiteral("from B")));
    p->setEditingMaster(QString());

    QCOMPARE(p->masterObjectsForPage(0).size(), 1);
    // X9's "add additional master": B goes under the masters the page has
    // rather than replacing them.
    p->addMasterToPages({0}, b);
    QCOMPARE(p->page(0).masterIds.size(), 2);
    QCOMPARE(p->masterObjectsForPage(0).size(), 2);
    QCOMPARE(p->masterObjectsForPage(0).at(0).text, QStringLiteral("from A"));
    QCOMPARE(p->masterObjectsForPage(0).at(1).text, QStringLiteral("from B"));
    // Twice is still once.
    p->addMasterToPages({0}, b);
    QCOMPARE(p->page(0).masterIds.size(), 2);

    // Bulk assignment replaces them, on every page named, in one operation.
    p->addPages(3);
    p->assignMaster({0, 1, 2, 3}, b);
    for (int i = 0; i < 4; ++i) {
        QCOMPARE(p->page(i).masterIds, QStringList{b});
        QCOMPARE(p->masterForPage(i)->id, b);
    }
}

void TestModel::swappingAMasterReplacesItEverywhere()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->masters().first().id;
    const QString b = p->addMaster();
    p->addPages(4);
    p->assignMaster({0, 1, 2, 3, 4}, a);

    QCOMPARE(p->swapMaster(a, b), 5);
    for (int i = 0; i < 5; ++i)
        QCOMPARE(p->masterForPage(i)->id, b);
    // Swapping for one the page already has leaves one, not two.
    QCOMPARE(p->swapMaster(b, b), 5);
    QCOMPARE(p->page(0).masterIds.size(), 1);
}

void TestModel::aPageCanOverrideOneMasterObject()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->masters().first().id;
    p->setEditingMaster(a);
    const QString onMaster = p->addObject(rect(QRectF(5, 5, 50, 20),
                                               QStringLiteral("folio")));
    p->setEditingMaster(QString());
    p->addPage();

    QCOMPARE(p->masterObjectsForPage(0).size(), 1);
    const QString copy = p->overrideMasterObject(0, onMaster);
    QVERIFY(!copy.isEmpty());
    // The page has its own copy and the master's is hidden *here only*.
    QCOMPARE(p->masterObjectsForPage(0).size(), 0);
    QCOMPARE(p->objectsOfPage(0).size(), 1);
    QCOMPARE(p->objectsOfPage(0).first().text, QStringLiteral("folio"));
    QVERIFY(p->isMasterObjectOverridden(0, onMaster));
    // The other page still shows the master's own, untouched.
    QCOMPARE(p->masterObjectsForPage(1).size(), 1);
    QCOMPARE(p->master(a)->objects.size(), 1);
    // Overriding twice does nothing more.
    QVERIFY(p->overrideMasterObject(0, onMaster).isEmpty());
}

void TestModel::aDualMasterBacksLeftAndRightPages()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    PageSetup setup = p->setup();
    setup.facingPages = true;
    p->setSetup(setup);
    p->addPages(3);

    const QString a = p->masters().first().id;
    p->setMasterDual(a, true);
    // The left-hand component is the master's own objects; the right-hand one
    // is the second list.
    PageObject left = rect(QRectF(0, 0, 10, 10), QStringLiteral("verso"));
    PageObject right = rect(QRectF(0, 0, 10, 10), QStringLiteral("recto"));
    left.id = QStringLiteral("l");
    right.id = QStringLiteral("r");
    const int at = p->indexOfMaster(a);
    QVERIFY(at >= 0);

    // Page 1 stands alone on the right; page 2 is the left of its spread.
    QVERIFY(p->isRightHandPage(0));
    QVERIFY(!p->isRightHandPage(1));
    QVERIFY(p->isRightHandPage(2));

    Publication *raw = p.data();
    QJsonObject json = raw->toJson();
    QJsonArray masters = json.value(QStringLiteral("masters")).toArray();
    QJsonObject master = masters.at(at).toObject();
    master[QStringLiteral("dual")] = true;
    QJsonArray own;
    own.append(left.toJson());
    master[QStringLiteral("objects")] = own;
    QJsonArray other;
    other.append(right.toJson());
    master[QStringLiteral("rightObjects")] = other;
    masters.replace(at, master);
    json[QStringLiteral("masters")] = masters;
    QVERIFY(raw->loadJson(json));

    QCOMPARE(raw->masterObjectsForPage(0).first().text, QStringLiteral("recto"));
    QCOMPARE(raw->masterObjectsForPage(1).first().text, QStringLiteral("verso"));
    QCOMPARE(raw->masterObjectsForPage(2).first().text, QStringLiteral("recto"));
}

void TestModel::layersArePerPageAndOrderThePaint()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    QCOMPARE(p->layers().size(), 1);
    const QString bottom = p->layers().first().id;
    QCOMPARE(p->currentLayer(), bottom);

    const QString back = p->addObject(rect(QRectF(0, 0, 10, 10), QStringLiteral("back")));
    const QString top = p->addLayer(QStringLiteral("Top"));
    QCOMPARE(p->layers().size(), 2);
    QCOMPARE(p->currentLayer(), top);
    const QString front = p->addObject(rect(QRectF(0, 0, 10, 10), QStringLiteral("front")));
    QCOMPARE(p->object(front)->layerId, top);

    // Paint order is the layers bottom to top, whatever order the objects were
    // added in.
    QVector<PageObject> order = p->objectsInPaintOrder(0);
    QCOMPARE(order.size(), 2);
    QCOMPARE(order.at(0).id, back);
    QCOMPARE(order.at(1).id, front);

    // Moving the top layer to the bottom turns the paint order over.
    p->moveLayer(top, 0);
    order = p->objectsInPaintOrder(0);
    QCOMPARE(order.at(0).id, front);
    QCOMPARE(order.at(1).id, back);

    // Layers are per page: a new page has its own single layer.
    const int second = p->addPage();
    p->setCurrentPageIndex(second);
    QCOMPARE(p->layers().size(), 1);
    QVERIFY(p->layers().first().id != bottom);

    // Moving an object between layers.
    p->setCurrentPageIndex(0);
    p->moveObjectsToLayer({front}, bottom);
    QCOMPARE(p->object(front)->layerId, bottom);
}

void TestModel::layersHideLockAndMerge()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString bottom = p->layers().first().id;
    const QString id = p->addObject(rect(QRectF(0, 0, 10, 10)));
    const QString notes = p->addLayer(QStringLiteral("Notes"));
    const QString note = p->addObject(rect(QRectF(20, 20, 10, 10)));

    // A hidden layer's objects are not painted and not selectable.
    p->setLayerVisible(notes, false);
    QCOMPARE(p->objectsInPaintOrder(0).size(), 1);
    QVERIFY(!p->isSelectable(*p->object(note)));
    QVERIFY(p->isSelectable(*p->object(id)));
    p->setLayerVisible(notes, true);

    // A locked layer's objects are visible and inert.
    p->setLayerLocked(notes, true);
    QCOMPARE(p->objectsInPaintOrder(0).size(), 2);
    QVERIFY(!p->isSelectable(*p->object(note)));
    p->setLayerLocked(notes, false);

    // Edit All Layers off: only the current layer can be picked.
    p->setCurrentLayer(notes);
    p->setEditAllLayers(false);
    QVERIFY(p->isSelectable(*p->object(note)));
    QVERIFY(!p->isSelectable(*p->object(id)));
    p->setEditAllLayers(true);
    QVERIFY(p->isSelectable(*p->object(id)));

    // A layer's opacity multiplies its objects' own.
    p->setLayerOpacity(notes, 0.5);
    for (const PageObject &o : p->objectsInPaintOrder(0)) {
        if (o.id == note)
            QVERIFY(qAbs(o.opacity - 0.5) < 0.001);
    }

    // Merging down keeps both sets of objects and loses the layer.
    p->mergeLayerDown(notes);
    QCOMPARE(p->layers().size(), 1);
    QCOMPARE(p->objectsOfPage(0).size(), 2);
    QCOMPARE(p->object(note)->layerId, bottom);

    // Deleting a layer takes its objects; the last layer cannot be deleted.
    const QString extra = p->addLayer();
    p->addObject(rect(QRectF(0, 0, 5, 5)));
    QCOMPARE(p->objectsOfPage(0).size(), 3);
    p->removeLayer(extra);
    QCOMPARE(p->objectsOfPage(0).size(), 2);
    p->removeLayer(bottom);
    QCOMPARE(p->layers().size(), 1);
}

void TestModel::mergingLayersKeepsEveryObjectInPaintOrder()
{
    // JAN-1108: Flatten merges layers into the topmost of them. The page's
    // object list does not run in paint order once objects are drawn on one
    // layer and then another, so reassigning layerId alone — what Merge Down
    // did — put a lower layer's later object in front of a higher layer's
    // earlier one.
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString back = p->layers().first().id;
    const QString mid = p->addLayer(QStringLiteral("Middle"));
    const QString top = p->addLayer(QStringLiteral("Headlines"));
    QStringList ids;
    const auto drawOn = [&](const QString &layer) {
        p->setCurrentLayer(layer);
        ids.append(p->addObject(rect(QRectF(ids.size() * 5, 0, 10, 10))));
    };
    drawOn(top);
    drawOn(back);
    drawOn(mid);
    drawOn(back);
    drawOn(top);
    // One with no layer named, as a file from before layers has: the bottom.
    PageObject legacy = rect(QRectF(0, 40, 10, 10));
    legacy.id = QStringLiteral("legacy");
    legacy.layerId.clear();
    p->mutableObjects().prepend(legacy);
    ids.prepend(p->objects().first().id);

    const auto paintOrder = [&] {
        QStringList out;
        for (const PageObject &o : p->objectsInPaintOrder(0))
            out.append(o.id);
        return out;
    };
    const QStringList before = paintOrder();
    QCOMPARE(before.size(), 6);

    p->setLayerOpacity(mid, 0.5);
    p->setLayerLocked(back, true);

    // Fewer than two layers, or a target outside them, is nothing.
    QVERIFY(p->mergeLayers({top}, top).isEmpty());
    QVERIFY(p->mergeLayers({back, mid}, top).isEmpty());
    QCOMPARE(p->layers().size(), 3);

    QCOMPARE(p->mergeLayers({top, back, mid}, top), top);
    QCOMPARE(p->layers().size(), 1);
    const Layer &merged = p->layers().first();
    QCOMPARE(merged.id, top);
    QCOMPARE(merged.name, QStringLiteral("Headlines"));
    QVERIFY(merged.visible && !merged.locked);
    QCOMPARE(merged.opacity, 1.0);
    QCOMPARE(p->currentLayer(), top);

    // Every object kept, in the order it painted in, and where it was.
    QCOMPARE(paintOrder(), before);
    QCOMPARE(p->objects().size(), 6);
    for (const PageObject &o : p->objects())
        QCOMPARE(o.layerId, top);
    QCOMPARE(p->object(ids.at(2))->box, QRectF(5, 0, 10, 10));
    // The layer's opacity and lock are the objects' own now.
    QVERIFY(qAbs(p->object(ids.at(3))->opacity - 0.5) < 1e-9);
    QVERIFY(p->object(ids.at(2))->locked && p->object(ids.at(0))->locked);
    QVERIFY(!p->object(ids.at(1))->locked);

    // Two of three, with one between them: the middle one ends up behind.
    QScopedPointer<Publication> q(Publication::createDefault());
    const QString a = q->layers().first().id;
    const QString a1 = q->addObject(rect(QRectF(0, 0, 10, 10)));
    const QString b = q->addLayer();
    const QString b1 = q->addObject(rect(QRectF(0, 0, 10, 10)));
    const QString c = q->addLayer(QStringLiteral("C"));
    const QString c1 = q->addObject(rect(QRectF(0, 0, 10, 10)));
    q->setCurrentLayer(a);
    const QString a2 = q->addObject(rect(QRectF(0, 0, 10, 10)));
    q->setLayerPrintable(c, false);
    QCOMPARE(q->mergeLayers({c, a}, c), c);
    QCOMPARE(q->layers().size(), 2);
    QCOMPARE(q->layers().last().id, c);
    // A merged layer prints if any of them did.
    QVERIFY(q->layers().last().printable);
    QStringList order;
    for (const PageObject &o : q->objectsInPaintOrder(0))
        order.append(o.id);
    QCOMPARE(order, (QStringList{b1, a1, a2, c1}));
}

void TestModel::guidesLiveOnAPageAndOnAMaster()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    QSignalSpy spy(p.data(), &Publication::guidesChanged);

    const QString h = p->addGuide(Qt::Horizontal, 100);
    const QString v = p->addGuide(Qt::Vertical, 60);
    QCOMPARE(p->guides().size(), 2);
    QVERIFY(spy.count() >= 2);
    QCOMPARE(p->guide(h)->orientation, Qt::Horizontal);
    QCOMPARE(p->guide(h)->position, 100.0);

    p->moveGuide(h, 150);
    QCOMPARE(p->guide(h)->position, 150.0);
    p->removeGuide(v);
    QCOMPARE(p->guides().size(), 1);

    // Locked guides do not move and do not go.
    p->setGuidesLocked(true);
    p->moveGuide(h, 200);
    QCOMPARE(p->guide(h)->position, 150.0);
    p->removeGuide(h);
    QCOMPARE(p->guides().size(), 1);
    p->setGuidesLocked(false);

    // A second page has its own guides, and so does a master.
    const int second = p->addPage();
    p->setCurrentPageIndex(second);
    QCOMPARE(p->guides().size(), 0);

    p->setEditingMaster(p->masters().first().id);
    QCOMPARE(p->guides().size(), 0);
    p->addGuide(Qt::Vertical, 42);
    QCOMPARE(p->guides().size(), 1);
    QCOMPARE(p->master(p->masters().first().id)->guides.size(), 1);
    p->setEditingMaster(QString());
    QCOMPARE(p->guides().size(), 0);
}

void TestModel::aStickyGuideTakesItsObjectsWithIt()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString guide = p->addGuide(Qt::Vertical, 100);
    PageObject o = rect(QRectF(100, 50, 40, 20));
    o.stuckTo = {guide};
    const QString id = p->addObject(o);
    const QString loose = p->addObject(rect(QRectF(100, 200, 40, 20)));

    // Not sticky: the guide moves and nothing follows.
    p->moveGuide(guide, 140);
    QCOMPARE(p->object(id)->box.left(), 100.0);

    p->setGuideSticky(guide, true);
    QVERIFY(p->guide(guide)->sticky);
    p->moveGuide(guide, 180);
    QCOMPARE(p->object(id)->box.left(), 140.0);
    // And an object that was never stuck to it stays where it was.
    QCOMPARE(p->object(loose)->box.left(), 100.0);

    // Removing the guide unsticks what was stuck to it, rather than leaving a
    // reference to a guide that is gone.
    p->removeGuide(guide);
    QVERIFY(p->object(id)->stuckTo.isEmpty());
}

void TestModel::guidesCopyAndDistribute()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->addGuide(Qt::Vertical, 0);
    const QString b = p->addGuide(Qt::Vertical, 10);
    const QString c = p->addGuide(Qt::Vertical, 300);
    p->addPage();
    const QString master = p->masters().first().id;

    // Spaced evenly between the outermost two.
    p->distributeGuides({a, b, c});
    QCOMPARE(p->guide(a)->position, 0.0);
    QCOMPARE(p->guide(b)->position, 150.0);
    QCOMPARE(p->guide(c)->position, 300.0);

    // Copied to another page, with ids of their own.
    p->copyGuidesTo({a, b, c}, 1);
    QCOMPARE(p->page(1).guides.size(), 3);
    QVERIFY(p->page(1).guides.first().id != a);
    QCOMPARE(p->page(1).guides.at(1).position, 150.0);

    // And to a master.
    p->copyGuidesTo({a}, -1, master);
    QCOMPARE(p->master(master)->guides.size(), 1);
}

namespace {

/** Where each line of @a storyId starts and how long it is — what "the words
 *  fall on the same lines" means, as something a test can compare. */
QVector<QPair<int, int>> lineBreaks(const Publication &p, const QString &storyId)
{
    QVector<QPair<int, int>> out;
    for (const Text::Line *line : p.layoutFor(storyId).allLines())
        out.append({line->paragraph * 100000 + line->start, line->length});
    return out;
}

/** A small real design on A4 portrait: a background running into the bleed,
 *  a band and a picture banner across the page, a heading, body text, a photograph, a guide each on the page and on its
 *  master, and a folio on the master. */
struct Design
{
    QScopedPointer<Publication> p{Publication::createDefault()};
    QString background, band, banner, heading, body, photo, folio;
    QString headingStory, bodyStory;

    Design()
    {
        PageSetup setup = p->setup();
        setup.bleed = 9;
        setup.rows = 2;
        setup.columns = 3;
        setup.columnGutter = 12;
        p->setSetup(setup);
        const QSizeF page = setup.size();

        PageObject bg;
        bg.type = ObjectType::Rectangle;
        bg.box = QRectF(-9, -9, page.width() + 18, page.height() + 18);
        bg.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#203040")));
        background = p->addObject(bg);

        PageObject strip;
        strip.type = ObjectType::Rectangle;
        strip.box = QRectF(-9, 600, page.width() + 18, 60);
        band = p->addObject(strip);

        // A picture across the page is artwork, not a band: it may have words
        // in it, and is scaled in proportion like any other picture.
        PageObject art;
        art.type = ObjectType::Picture;
        art.box = QRectF(-9, 700, page.width() + 18, 90);
        banner = p->addObject(art);

        heading = p->addTextFrame(QRectF(60, 80, 475, 70), ObjectType::ArtisticText);
        Text::Story words = *p->storyForFrame(heading);
        words.insert(words.begin(), QStringLiteral("Summer Fair"));
        Text::CharFormat big;
        big.size = 48.0;
        words.applyCharFormat(Text::Range(words.begin(), words.end()), big);
        p->setStory(words);
        headingStory = p->object(heading)->storyId;

        body = p->addTextFrame(QRectF(60, 180, 300, 200));
        Text::Story text = *p->storyForFrame(body);
        text.insert(text.begin(),
                    QStringLiteral("Stalls, music and a raffle on the green from ten "
                                   "until four. Bring the family, bring a friend, and "
                                   "bring a cake for the cake stall if you can."));
        Text::CharFormat eleven;
        eleven.size = 11.0;
        text.applyCharFormat(Text::Range(text.begin(), text.end()), eleven);
        p->setStory(text);
        bodyStory = p->object(body)->storyId;

        PageObject pic;
        pic.type = ObjectType::Picture;
        pic.box = QRectF(380, 180, 160, 120);
        pic.line.width = 2;
        photo = p->addObject(pic);

        p->addGuide(Qt::Horizontal, 400);
        p->addGuide(Qt::Vertical, 60);

        p->setEditingMaster(p->masters().first().id);
        PageObject f;
        f.type = ObjectType::Rectangle;
        f.box = QRectF(270, 800, 55, 20);
        folio = p->addObject(f);
        p->addGuide(Qt::Horizontal, 790);
        p->setEditingMaster(QString());
    }

    const PageObject &onPage(const QString &id) const
    {
        for (const PageObject &o : p->page(0).objects)
            if (o.id == id)
                return o;
        static const PageObject none;
        return none;
    }
    const PageObject &onMaster(const QString &id) const
    {
        for (const PageObject &o : p->masters().first().objects)
            if (o.id == id)
                return o;
        static const PageObject none;
        return none;
    }
};

double runSize(const Publication &p, const QString &storyId)
{
    const Text::Story *story = p.story(storyId);
    return story->paragraphs.first().runs.first().format.size.value_or(0);
}

} // namespace

void TestModel::resizingRefitsEveryPageAndMaster()
{
    // A4 to A5 is the same shape at 70.7%: everything scales by that and
    // nothing moves off its proportion of the page.
    Design d;
    const PageSetup was = d.p->setup();
    const QVector<QPair<int, int>> bodyLines = lineBreaks(*d.p, d.bodyStory);
    QVERIFY(bodyLines.size() > 2);
    const QJsonObject before = d.p->toJson();

    const QSizeF a5(Units::pointsFrom(148, Units::Unit::Millimetres),
                    Units::pointsFrom(210, Units::Unit::Millimetres));
    UndoStack undo(d.p.data());
    undo.begin();
    const Publication::ResizeResult r = d.p->resizePublication(a5, QStringLiteral("a5"));
    undo.commit(QStringLiteral("Resize Publication"));
    QVERIFY(r.ok);
    const double s = r.scale;
    QVERIFY(qAbs(s - a5.width() / was.width) < 1e-9);
    QVERIFY(qAbs(r.offset.x()) < 0.5 && qAbs(r.offset.y()) < 1.0);

    const PageSetup now = d.p->setup();
    QCOMPARE(now.size(), a5);
    QCOMPARE(now.stockId, QStringLiteral("a5"));
    QVERIFY(qFuzzyCompare(now.marginLeft, was.marginLeft * s));
    QVERIFY(qFuzzyCompare(now.columnGutter, was.columnGutter * s));
    QCOMPARE(now.bleed, was.bleed); // a printer's allowance, not a proportion
    QCOMPARE(now.columns, 3);

    // The background still runs 9pt into the bleed on every side.
    QCOMPARE(r.stretched, 2);
    QCOMPARE(d.onPage(d.background).box, QRectF(-9, -9, a5.width() + 18, a5.height() + 18));

    // The photograph keeps its proportions and its line scales with it.
    const PageObject &photo = d.onPage(d.photo);
    QVERIFY(qAbs(photo.box.width() / photo.box.height() - 160.0 / 120.0) < 1e-9);
    QVERIFY(qAbs(photo.box.left() - (380 * s + r.offset.x())) < 1e-6);
    QVERIFY(qFuzzyCompare(photo.line.width, 2 * s));

    // The text frame is refitted, not stretched: its type scales with it, so
    // the same words land on the same lines.
    QVERIFY(qAbs(d.onPage(d.body).box.width() - 300 * s) < 1e-6);
    QVERIFY(qAbs(runSize(*d.p, d.bodyStory) - 11 * s) < 1e-6);
    QCOMPARE(lineBreaks(*d.p, d.bodyStory), bodyLines);
    QVERIFY(!d.p->layoutFor(d.bodyStory).overflows);
    QVERIFY(qAbs(runSize(*d.p, d.headingStory) - 48 * s) < 1e-6);

    // Guides and the master follow.
    QCOMPARE(d.p->page(0).guides.size(), 2);
    for (const Guide &g : d.p->page(0).guides)
        QVERIFY(qAbs(g.position - (g.orientation == Qt::Horizontal ? 400 * s + r.offset.y()
                                                                     : 60 * s + r.offset.x()))
                < 1e-6);
    QVERIFY(qAbs(d.p->masters().first().guides.first().position - (790 * s + r.offset.y()))
            < 1e-6);
    const PageObject &folio = d.onMaster(d.folio);
    QVERIFY(qAbs(folio.box.center().x() - a5.width() / 2) < 0.5);

    // One undo entry puts all of it back.
    undo.undo();
    QCOMPARE(d.p->toJson(), before);
}

void TestModel::resizingToAnotherShapeCentresAndKeepsProportions()
{
    // Letter, a square and landscape: whatever the new shape, nothing is
    // distorted — the design is scaled to fit and centred — and the
    // background still covers the page.
    const QSizeF letter(612, 792);
    const QSizeF square(595.28, 595.28);
    const QSizeF landscape(841.89, 595.28);
    for (const QSizeF &size : {letter, square, landscape}) {
        Design d;
        const PageSetup was = d.p->setup();
        const PageObject heading = d.onPage(d.heading);
        const QVector<QPair<int, int>> bodyLines = lineBreaks(*d.p, d.bodyStory);
        const Publication::ResizeResult r = d.p->resizePublication(size);
        QVERIFY(r.ok);
        const double s = qMin(size.width() / was.width, size.height() / was.height);
        QVERIFY(qAbs(r.scale - s) < 1e-9);

        // The old page, scaled, sits in the middle of the new one.
        const QRectF placed(r.offset, was.size() * s);
        QVERIFY2(qAbs(placed.center().x() - size.width() / 2) < 1e-6
                     && qAbs(placed.center().y() - size.height() / 2) < 1e-6,
                 qPrintable(QStringLiteral("%1×%2").arg(size.width()).arg(size.height())));
        QVERIFY(placed.left() >= -1e-6 && placed.top() >= -1e-6);

        const PageObject &h = d.onPage(d.heading);
        QVERIFY(qAbs(h.box.width() / h.box.height()
                     - heading.box.width() / heading.box.height())
                < 1e-9);
        QVERIFY(qAbs(h.box.left() - (heading.box.left() * s + r.offset.x())) < 1e-6);
        QCOMPARE(lineBreaks(*d.p, d.bodyStory), bodyLines);

        QCOMPARE(d.onPage(d.background).box,
                 QRectF(-9, -9, size.width() + 18, size.height() + 18));
        // A band from edge to edge still reaches both edges; down the page it
        // is scaled and placed like everything else.
        const QRectF band = d.onPage(d.band).box;
        QVERIFY(qAbs(band.left() + 9) < 1e-6 && qAbs(band.right() - size.width() - 9) < 1e-6);
        QVERIFY(qAbs(band.top() - (600 * s + r.offset.y())) < 1e-6);
        QVERIFY(qAbs(band.height() - 60 * s) < 1e-6);
        const QRectF banner = d.onPage(d.banner).box;
        QVERIFY(qAbs(banner.width() / banner.height() - (was.width + 18) / 90) < 1e-9);
        QVERIFY(qAbs(banner.left() - (-9 * s + r.offset.x())) < 1e-6);
        QVERIFY(qAbs(d.onMaster(d.folio).box.center().x() - size.width() / 2) < 0.5);
        QCOMPARE(d.p->setup().stockId, QString());
    }
}

namespace {

/** The cells of grid @a groupId on the current page, in reading order. */
QVector<PageObject> gridCells(const Publication &p, const QString &groupId)
{
    QVector<PageObject> out;
    for (const PageObject &o : p.objects())
        if (o.groupId == groupId && !o.gridCell.isNull())
            out.append(o);
    std::stable_sort(out.begin(), out.end(), [](const PageObject &a, const PageObject &b) {
        return a.gridCell.y() != b.gridCell.y() ? a.gridCell.y() < b.gridCell.y()
                                                : a.gridCell.x() < b.gridCell.x();
    });
    return out;
}

bool near(const QRectF &a, const QRectF &b)
{
    return qAbs(a.left() - b.left()) < 1e-6 && qAbs(a.top() - b.top()) < 1e-6
        && qAbs(a.right() - b.right()) < 1e-6 && qAbs(a.bottom() - b.bottom()) < 1e-6;
}

} // namespace

void TestModel::aPictureGridLaysItsCellsOutAndReflows()
{
    // JAN-1083: Insert ▸ Picture Grid. A 2 × 2 grid in a 410 × 310 box with a
    // 10pt gap and a 5pt margin: each cell is (400 − 10) / 2 = 195 wide and
    // (300 − 10) / 2 = 145 high.
    Publication p;
    UndoStack undo(&p);
    const QRectF box(100, 100, 410, 310);
    undo.begin();
    const QString grid = p.insertPictureGrid(box, uniformPictureGrid(2, 2), 10, 5);
    undo.commit(QStringLiteral("Insert Picture Grid"));
    QVERIFY(!grid.isEmpty());
    QVERIFY(p.pictureGrid(grid));
    QCOMPARE(p.objectsInGroup(grid).size(), 4);
    QVector<PageObject> cells = gridCells(p, grid);
    QCOMPARE(cells.size(), 4);
    for (const PageObject &c : cells)
        QVERIFY(c.isEmptyPictureFrame());
    QVERIFY(near(cells.at(0).box, QRectF(105, 105, 195, 145)));
    QVERIFY(near(cells.at(1).box, QRectF(310, 105, 195, 145)));
    QVERIFY(near(cells.at(2).box, QRectF(105, 260, 195, 145)));
    QVERIFY(near(cells.at(3).box, QRectF(310, 260, 195, 145)));

    // A picture dropped on the second cell fills it, cropped to it: the frame
    // keeps the cell's size rather than taking the picture's shape, and the
    // picture fills it. Two more go into the empty cells after it.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QStringList paths;
    for (int i = 0; i < 4; ++i) {
        QImage image(i % 2 ? 300 : 120, i % 2 ? 100 : 240, QImage::Format_RGB32);
        image.fill(QColor::fromHsv(i * 80, 200, 200));
        paths.append(dir.filePath(QStringLiteral("p%1.png").arg(i)));
        QVERIFY(image.save(paths.last()));
    }
    QStringList unplaced;
    undo.begin();
    QCOMPARE(p.fillPictureGrid(grid, paths.mid(0, 3), cells.at(1).id, &unplaced), 3);
    undo.commit(QStringLiteral("Drop Pictures"));
    QVERIFY(unplaced.isEmpty());
    cells = gridCells(p, grid);
    QVERIFY(cells.at(0).isEmptyPictureFrame());
    QCOMPARE(cells.at(1).source, QFileInfo(paths.at(0)).absoluteFilePath());
    QCOMPARE(cells.at(2).source, QFileInfo(paths.at(1)).absoluteFilePath());
    QCOMPARE(cells.at(3).source, QFileInfo(paths.at(2)).absoluteFilePath());
    QVERIFY(near(cells.at(1).box, QRectF(310, 105, 195, 145)));
    QCOMPARE(cells.at(1).picture.fit, Pic::Fit::ScaleToMaximum);
    const QRectF shown = cells.at(1).contentRect(QSizeF(120, 240));
    QVERIFY(shown.adjusted(-1e-6, -1e-6, 1e-6, 1e-6).contains(cells.at(1).box));
    QVERIFY(shown.height() > cells.at(1).box.height() + 1); // cropped top and bottom
    // The last picture goes into the one cell left, and a fifth has nowhere.
    QCOMPARE(p.fillPictureGrid(grid, {paths.at(3), paths.at(0)}, QString(), &unplaced), 1);
    QCOMPARE(unplaced, QStringList{paths.at(0)});
    QCOMPARE(gridCells(p, grid).at(0).source, QFileInfo(paths.at(3)).absoluteFilePath());

    // A pan inside a cell is the frame's own and survives a reflow.
    PageObject panned = gridCells(p, grid).at(1);
    panned.picture.pan = QPointF(0, 12);
    p.updateObject(panned);

    // Changing the gap reflows the cells inside the same outer edge.
    undo.begin();
    QVERIFY(p.setPictureGridSpacing(grid, 20, 5));
    undo.commit(QStringLiteral("Picture Grid Gap"));
    cells = gridCells(p, grid);
    QCOMPARE(p.pictureGrid(grid)->gap, 20.0);
    QVERIFY(near(cells.at(0).box, QRectF(105, 105, 190, 140)));
    QVERIFY(near(cells.at(3).box, QRectF(315, 265, 190, 140)));
    // The pan scales with the cell, as a resize scales it, so the same part
    // of the picture stays in view.
    QVERIFY(qAbs(cells.at(1).picture.pan.y() - 12.0 * 140 / 145) < 1e-6);
    QCOMPARE(cells.at(1).source, QFileInfo(paths.at(0)).absoluteFilePath());

    // One undo puts the gap back, and redo brings it again.
    undo.undo();
    QCOMPARE(p.pictureGrid(grid)->gap, 10.0);
    QVERIFY(near(gridCells(p, grid).at(0).box, QRectF(105, 105, 195, 145)));
    undo.redo();
    QCOMPARE(p.pictureGrid(grid)->gap, 20.0);

    // Moved, the grid reflows where it now is, not where it was made.
    for (const QString &id : p.objectsInGroup(grid)) {
        PageObject o = *p.object(id);
        o.box.translate(-50, 30);
        p.updateObject(o);
    }
    QVERIFY(p.setPictureGridSpacing(grid, 20, 0));
    cells = gridCells(p, grid);
    QVERIFY(near(cells.at(0).box, QRectF(50, 130, 195, 145)));
    QVERIFY(near(cells.at(3).box, QRectF(265, 295, 195, 145)));

    // Ungrouped, the cells are ordinary picture frames and keep their pictures.
    const QStringList freed = p.ungroup(grid);
    QCOMPARE(freed.size(), 4);
    for (const QString &id : freed) {
        QVERIFY(p.object(id)->gridCell.isNull());
        QVERIFY(p.object(id)->groupId.isEmpty());
    }
    QVERIFY(!p.pictureGrid(grid));
}

void TestModel::aPictureCollageSpansCellsAndSurvivesAFile()
{
    // "Big picture left, two on the right": the big one is two columns' worth
    // of three and both rows, the gap included.
    const PictureGridLayout *layout = nullptr;
    for (const PictureGridLayout &l : pictureGridCollages())
        if (l.id == QLatin1String("feature-left-2"))
            layout = &l;
    QVERIFY(layout);
    QCOMPARE(layout->cells.size(), 3);
    QVERIFY(pictureGridCollages().size() >= 3);

    Publication p;
    const QString grid = p.insertPictureGrid(QRectF(0, 0, 310, 210), *layout, 10, 0);
    QVector<PageObject> cells = gridCells(p, grid);
    QCOMPARE(cells.size(), 3);
    // 300 across shared 2:1 is 200 and 100; 200 down is 95 and 95.
    QVERIFY(near(cells.at(0).box, QRectF(0, 0, 200, 210)));
    QVERIFY(near(cells.at(1).box, QRectF(210, 0, 100, 100)));
    QVERIFY(near(cells.at(2).box, QRectF(210, 110, 100, 100)));

    // Every layout's cells tile its box with nothing overlapping.
    for (const PictureGridLayout &l : pictureGridCollages()) {
        PictureGrid g;
        g.columns = l.columns;
        g.rows = l.rows;
        g.gap = 8;
        const QVector<QRectF> rects = pictureGridRects(QRectF(0, 0, 600, 400), g, l.cells);
        QCOMPARE(rects.size(), l.cells.size());
        for (int i = 0; i < rects.size(); ++i) {
            QVERIFY2(rects.at(i).width() > 50 && rects.at(i).height() > 50, qPrintable(l.id));
            for (int j = i + 1; j < rects.size(); ++j)
                QVERIFY2(!rects.at(i).intersects(rects.at(j)), qPrintable(l.id));
        }
    }

    // Saved and read back: the grid, its spacing and each cell's slot.
    Publication back;
    QString error;
    QVERIFY2(back.loadJson(p.toJson(), &error), qPrintable(error));
    const PictureGrid *read = back.pictureGrid(grid);
    QVERIFY(read);
    QCOMPARE(read->columns, (QVector<double>{2, 1}));
    QCOMPARE(read->rows, (QVector<double>{1, 1}));
    QCOMPARE(read->gap, 10.0);
    QCOMPARE(back.toJson(), p.toJson());
    // And it still reflows after the round trip.
    QVERIFY(back.setPictureGridSpacing(grid, 0, 0));
    cells = gridCells(back, grid);
    QVERIFY(near(cells.at(0).box, QRectF(0, 0, 206.6666666666667, 210)));
    QVERIFY(near(cells.at(2).box, QRectF(206.6666666666667, 105, 103.3333333333333, 105)));

    // A duplicated grid is a grid of its own: same slots, new group.
    const QStringList copies = back.duplicateObjects(back.objectsInGroup(grid), QPointF(0, 300));
    QCOMPARE(copies.size(), 3);
    const QString copyGrid = back.object(copies.first())->groupId;
    QVERIFY(!copyGrid.isEmpty() && copyGrid != grid);
    QVERIFY(back.pictureGrid(copyGrid));
    QVERIFY(back.setPictureGridSpacing(copyGrid, 20, 0));
    QCOMPARE(gridCells(back, grid).at(0).box.width(), cells.at(0).box.width());
}

void TestModel::layoutGuidesComputeRowsAndColumns()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    PageSetup setup = p->setup();
    setup.marginLeft = setup.marginRight = 50;
    setup.marginTop = setup.marginBottom = 50;
    setup.width = 450;
    setup.height = 650;
    setup.columns = 3;
    setup.columnGutter = 10;
    setup.rows = 2;
    setup.rowGutter = 0;
    p->setSetup(setup);

    // Three columns across 350pt with two 10pt gutters: 110pt each, so the
    // gutters are at 160–170 and 280–290.
    const QVector<double> columns = p->setup().columnGuides();
    QCOMPARE(columns.size(), 4);
    QCOMPARE(columns.at(0), 160.0);
    QCOMPARE(columns.at(1), 170.0);
    QCOMPARE(columns.at(2), 280.0);
    QCOMPARE(columns.at(3), 290.0);

    // Two rows across 550pt with no gutter: one line, at the middle.
    const QVector<double> rows = p->setup().rowGuides();
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows.at(0), 325.0);

    // One column is no grid.
    setup.columns = 1;
    setup.rows = 0;
    p->setSetup(setup);
    QVERIFY(p->setup().columnGuides().isEmpty());
    QVERIFY(p->setup().rowGuides().isEmpty());
}

void TestModel::pageNumbersFollowSectionsAndRestarts()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    p->addPages(7); // eight pages
    QCOMPARE(p->pageCount(), 8);
    for (int i = 0; i < 8; ++i)
        QCOMPARE(p->pageNumber(i), i + 1);

    // Front matter in lower-case roman, the body restarting at 1.
    Section front;
    front.start = true;
    front.continueNumbering = false;
    front.startNumber = 1;
    front.style = NumberStyle::RomanLower;
    p->setPageSection(0, front);

    Section body;
    body.start = true;
    body.continueNumbering = false;
    body.startNumber = 1;
    body.name = QStringLiteral("Body");
    p->setPageSection(4, body);

    QCOMPARE(p->pageNumberText(0), QStringLiteral("i"));
    QCOMPARE(p->pageNumberText(3), QStringLiteral("iv"));
    QCOMPARE(p->pageNumber(4), 1);
    QCOMPARE(p->pageNumberText(4), QStringLiteral("1"));
    QCOMPARE(p->pageNumberText(7), QStringLiteral("4"));
    QCOMPARE(p->sectionStartOfPage(6), 4);
    QCOMPARE(p->sectionStartOfPage(2), 0);

    // An appendix that continues the count, with a prefix and a style.
    Section appendix;
    appendix.start = true;
    appendix.continueNumbering = false;
    appendix.startNumber = 1;
    appendix.style = NumberStyle::AlphaUpper;
    appendix.prefix = QStringLiteral("A-");
    p->setPageSection(6, appendix);
    QCOMPARE(p->pageNumberText(6), QStringLiteral("A-A"));
    QCOMPARE(p->pageNumberText(7), QStringLiteral("A-B"));

    // The number styles themselves.
    QCOMPARE(formatNumber(4, NumberStyle::Arabic), QStringLiteral("4"));
    QCOMPARE(formatNumber(4, NumberStyle::RomanUpper), QStringLiteral("IV"));
    QCOMPARE(formatNumber(1984, NumberStyle::RomanUpper), QStringLiteral("MCMLXXXIV"));
    QCOMPARE(formatNumber(27, NumberStyle::AlphaLower), QStringLiteral("aa"));
    QCOMPARE(formatNumber(0, NumberStyle::Arabic), QStringLiteral("1"));
}

void TestModel::pageNumberFieldsReadThePage()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    p->addPages(3);

    PageObject folio = rect(QRectF(0, 0, 40, 16));
    folio.type = ObjectType::ArtisticText;
    folio.field = Field::PageNumber;
    const QString master = p->masters().first().id;
    p->setEditingMaster(master);
    const QString id = p->addObject(folio);
    // On the master there is no page, so the field shows the placeholder.
    QCOMPARE(p->fieldText(Field::PageNumber, -1), QStringLiteral("#"));
    p->setEditingMaster(QString());

    // One object on the master, a different number on every page.
    QCOMPARE(p->masterObjectsForPage(0).size(), 1);
    QCOMPARE(p->masterObjectsForPage(0).first().id, id);
    QCOMPARE(p->fieldText(Field::PageNumber, 0), QStringLiteral("1"));
    QCOMPARE(p->fieldText(Field::PageNumber, 3), QStringLiteral("4"));
    QCOMPARE(p->fieldText(Field::PageCount, 0), QStringLiteral("4"));

    // The header-and-footer wizard puts them on the master, not on the page.
    const QStringList made =
        p->addHeaderFooter(master, QStringLiteral("just a... PAGEdesigner"), QString(), true);
    QCOMPARE(made.size(), 2);
    QCOMPARE(p->master(master)->objects.size(), 3);
    QCOMPARE(p->objectsOfPage(0).size(), 0);
    int fields = 0;
    for (const PageObject &o : p->master(master)->objects) {
        if (o.field == Field::PageNumber)
            ++fields;
    }
    QCOMPARE(fields, 2);
}

void TestModel::repeatedObjectsAreFoundAndPromoted()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    p->addPages(3);

    // The same rule in the same place on every page, and one thing that is
    // only on page 1.
    for (int i = 0; i < 4; ++i) {
        p->setCurrentPageIndex(i);
        p->addObject(rect(QRectF(50, 780, 500, 1), QStringLiteral("rule")));
        if (i == 0)
            p->addObject(rect(QRectF(50, 50, 100, 100), QStringLiteral("cover")));
    }

    QVector<Publication::Repeated> repeats = p->repeatedObjects(2);
    QCOMPARE(repeats.size(), 1);
    QCOMPARE(repeats.first().pages.size(), 4);
    QCOMPARE(repeats.first().object.text, QStringLiteral("rule"));

    // Nothing repeats on three pages if it is only on two.
    QCOMPARE(p->repeatedObjects(5).size(), 0);

    const QString master = p->masters().first().id;
    QCOMPARE(p->promoteToMaster(repeats, master), 4);
    // The rule is on the master once, and off the pages.
    QCOMPARE(p->master(master)->objects.size(), 1);
    QCOMPARE(p->master(master)->objects.first().text, QStringLiteral("rule"));
    for (int i = 0; i < 4; ++i)
        QCOMPARE(p->objectsOfPage(i).size(), i == 0 ? 1 : 0);
    // And it shows through on every page, because the master was assigned.
    for (int i = 0; i < 4; ++i)
        QCOMPARE(p->masterObjectsForPage(i).size(), 1);
    QVERIFY(p->repeatedObjects(2).isEmpty());
}

void TestModel::landscapeTurnsTheMarginsWithThePage()
{
    PageSetup setup = PageSetup::a4Portrait();
    setup.marginBottom = 100; // a deep foot
    QVERIFY(!setup.isLandscape());

    const double width = setup.width;
    const double height = setup.height;
    setup.setLandscape(true);
    QVERIFY(setup.isLandscape());
    QCOMPARE(setup.width, height);
    QCOMPARE(setup.height, width);
    // The deep foot becomes a deep left side rather than a foot too deep for
    // the page it is now on.
    QCOMPARE(setup.marginLeft, 100.0);
    QVERIFY(qAbs(setup.marginBottom - Units::pointsFrom(15, Units::Unit::Millimetres))
            < 0.01);

    // Turning it back puts everything where it was.
    setup.setLandscape(false);
    QCOMPARE(setup.width, width);
    QCOMPARE(setup.marginBottom, 100.0);
}

void TestModel::everythingNewSurvivesAJsonRoundTrip()
{
    QScopedPointer<Publication> p(Publication::createDefault());

    PageSetup setup = p->setup();
    setup.facingPages = true;
    setup.dualMasters = true;
    setup.rows = 2;
    setup.columns = 3;
    setup.rowGutter = 8;
    setup.columnGutter = 12;
    setup.gridSpacing = 10;
    setup.baselineSpacing = 14;
    setup.baselineStart = 42;
    const Impose::Stock *card = Impose::stock(QStringLiteral("business-card"));
    QVERIFY(card);
    setup.applyStock(*card);
    p->setSetup(setup);

    const QString second = p->addMaster(QStringLiteral("Opener"));
    p->setMasterDual(second, true);
    p->addPages(2);
    p->addMasterToPages({1}, second);

    p->setCurrentPageIndex(1);
    const QString layer = p->addLayer(QStringLiteral("Notes"));
    p->setLayerVisible(layer, false);
    p->setLayerLocked(layer, true);
    p->setLayerPrintable(layer, false);
    p->setLayerOpacity(layer, 0.4);
    PageObject note = rect(QRectF(5, 6, 7, 8), QStringLiteral("note"));
    note.field = Field::PageCount;
    note.type = ObjectType::ArtisticText;
    const QString noteId = p->addObject(note);

    const QString guide = p->addGuide(Qt::Vertical, 33);
    p->setGuideSticky(guide, true);
    PageObject stuck = rect(QRectF(33, 0, 10, 10));
    stuck.stuckTo = {guide};
    const QString stuckId = p->addObject(stuck);

    Section section;
    section.start = true;
    section.continueNumbering = false;
    section.startNumber = 7;
    section.style = NumberStyle::RomanUpper;
    section.prefix = QStringLiteral("B-");
    section.name = QStringLiteral("Second");
    p->setPageSection(1, section);

    Publication reopened;
    QString error;
    QVERIFY2(reopened.loadJson(p->toJson(), &error), qPrintable(error));

    QCOMPARE(reopened.setup().stockId, QStringLiteral("business-card"));
    QCOMPARE(reopened.setup().kind, Impose::Kind::Small);
    QCOMPARE(reopened.setup().imposition, Impose::Mode::NUp);
    QCOMPARE(reopened.setup().across, 2);
    QCOMPARE(reopened.setup().down, 5);
    QVERIFY(reopened.setup().facingPages);
    QVERIFY(reopened.setup().dualMasters);
    QCOMPARE(reopened.setup().rows, 2);
    QCOMPARE(reopened.setup().columns, 3);
    QCOMPARE(reopened.setup().rowGutter, 8.0);
    QCOMPARE(reopened.setup().columnGutter, 12.0);
    QCOMPARE(reopened.setup().gridSpacing, 10.0);
    QCOMPARE(reopened.setup().baselineSpacing, 14.0);
    QCOMPARE(reopened.setup().baselineStart, 42.0);

    QCOMPARE(reopened.masters().size(), 2);
    QVERIFY(reopened.master(second)->dual);
    QCOMPARE(reopened.page(1).masterIds.size(), 2);

    reopened.setCurrentPageIndex(1);
    QCOMPARE(reopened.layers().size(), 2);
    const Layer *notes = reopened.layer(layer);
    QVERIFY(notes);
    QCOMPARE(notes->name, QStringLiteral("Notes"));
    QVERIFY(!notes->visible);
    QVERIFY(notes->locked);
    QVERIFY(!notes->printable);
    QVERIFY(qAbs(notes->opacity - 0.4) < 0.001);
    QCOMPARE(reopened.object(noteId)->layerId, layer);
    QCOMPARE(reopened.object(noteId)->field, Field::PageCount);

    QCOMPARE(reopened.guides().size(), 1);
    QVERIFY(reopened.guide(guide)->sticky);
    QCOMPARE(reopened.guide(guide)->position, 33.0);
    QCOMPARE(reopened.object(stuckId)->stuckTo, QStringList{guide});

    QCOMPARE(reopened.pageNumberText(1), QStringLiteral("B-VII"));

    // And a file written before any of this existed still opens: the page gets
    // a layer, its objects go onto it, and the single `master` key is read.
    QJsonObject old;
    old[QStringLiteral("name")] = QStringLiteral("Old");
    QJsonObject masterJson;
    masterJson[QStringLiteral("id")] = QStringLiteral("m1");
    masterJson[QStringLiteral("name")] = QStringLiteral("Master A");
    QJsonArray masters;
    masters.append(masterJson);
    old[QStringLiteral("masters")] = masters;
    QJsonObject pageJson;
    pageJson[QStringLiteral("id")] = QStringLiteral("p1");
    pageJson[QStringLiteral("master")] = QStringLiteral("m1");
    QJsonArray objects;
    objects.append(rect(QRectF(1, 2, 3, 4)).toJson());
    pageJson[QStringLiteral("objects")] = objects;
    QJsonArray pages;
    pages.append(pageJson);
    old[QStringLiteral("pages")] = pages;
    QJsonObject page;
    page[QStringLiteral("width")] = 595.0;
    page[QStringLiteral("height")] = 842.0;
    old[QStringLiteral("page")] = page;

    Publication legacy;
    QVERIFY2(legacy.loadJson(old, &error), qPrintable(error));
    QCOMPARE(legacy.layers().size(), 1);
    QCOMPARE(legacy.objects().size(), 1);
    QCOMPARE(legacy.objects().first().layerId, legacy.layers().first().id);
    QCOMPARE(legacy.page(0).masterIds, QStringList{QStringLiteral("m1")});
    QCOMPARE(legacy.objectsInPaintOrder(0).size(), 1);
    QVERIFY(legacy.setup().gridSpacing > 0);
}

// ---------------------------------------------- P7: the structured content ---

namespace {

/** A publication with one page and nothing on it, for the content tests. */
Publication *freshPublication()
{
    return Publication::createDefault();
}

} // namespace

void TestModel::aTableOnAPageTakesItsOwnSize()
{
    QScopedPointer<Publication> doc(freshPublication());
    // A click rather than a drag: the table comes out at its natural size,
    // and the object's box is that size rather than the click's zero one.
    const QString id = doc->addTable(QRectF(QPointF(40, 50), QSizeF()), 4, 3);
    QVERIFY(!id.isEmpty());
    const PageObject *object = doc->object(id);
    QVERIFY(object);
    QCOMPARE(object->type, ObjectType::Table);
    QVERIFY(object->hasTable());
    QCOMPARE(object->table.rows(), 4);
    QCOMPARE(object->table.columns(), 3);
    QCOMPARE(object->box.topLeft(), QPointF(40, 50));
    QCOMPARE(object->box.size(), object->table.size());
    // A table carries no object fill or line: its cells carry both, and an
    // object-level one would print twice.
    QVERIFY(!object->fill.isSet());
    QVERIFY(!object->line.isSet());
    QCOMPARE(typeName(ObjectType::Table), QStringLiteral("Table"));

    // A drag scales the table into the box it was dragged out as.
    const QString dragged = doc->addTable(QRectF(0, 0, 200, 100), 2, 2);
    QCOMPARE(doc->object(dragged)->box.size(), QSizeF(200, 100));
    QCOMPARE(doc->object(dragged)->table.size(), QSizeF(200, 100));
}

void TestModel::typingInACellGrowsTheRow()
{
    QScopedPointer<Publication> doc(freshPublication());
    const QString id = doc->addTable(QRectF(0, 0, 180, 60), 2, 2);
    const double before = doc->object(id)->box.height();
    QVERIFY(doc->setCellText(id, 0, 0, QStringLiteral("Heading")));
    QCOMPARE(doc->tableOf(id)->cell(0, 0).text(), QStringLiteral("Heading"));

    // More text than the row is tall grows the row, and the object's box with
    // it — otherwise the handles would be round a table that has outgrown
    // them.
    QVERIFY(doc->setCellText(id, 1, 0,
                             QStringLiteral("a good deal more text than one short row of a "
                                            "narrow column can hold on a single line")));
    QVERIFY(doc->object(id)->box.height() > before);
    QCOMPARE(doc->object(id)->box.size(), doc->tableOf(id)->size());

    // A formula gets its `=` whether or not it was typed.
    QVERIFY(doc->setCellText(id, 0, 1, QStringLiteral("12")));
    QVERIFY(doc->setCellFormula(id, 1, 1, QStringLiteral("B1*3")));
    QCOMPARE(doc->tableOf(id)->cell(1, 1).formula, QStringLiteral("=B1*3"));
    QCOMPARE(doc->tableOf(id)->value(1, 1).number, 36.0);
    QCOMPARE(doc->recalculateTables(), 0);
    // Cells and tables that are not there are refused rather than crashed on.
    QVERIFY(!doc->setCellText(id, 99, 0, QStringLiteral("x")));
    QVERIFY(!doc->setCellText(QStringLiteral("nope"), 0, 0, QStringLiteral("x")));
}

void TestModel::aTableFormatCanBeSavedWithThePublication()
{
    QScopedPointer<Publication> doc(freshPublication());
    const QString id = doc->addTable(QRectF(0, 0, 200, 100), 4, 2);
    QVERIFY(doc->applyTableFormat(id, QStringLiteral("Blue Banded")));
    QCOMPARE(doc->tableOf(id)->formatName, QStringLiteral("Blue Banded"));
    QVERIFY(doc->tableOf(id)->cell(0, 0).fill.isSet());

    // §9.13's Save Format: a format taken from this table, kept with the
    // publication and offered beside the presets.
    Content::TableFormat mine =
        Content::formatFromTable(*doc->tableOf(id), QStringLiteral("House Style"));
    QVERIFY(doc->saveTableFormat(mine));
    QVERIFY(doc->tableFormat(QStringLiteral("House Style")) != nullptr);
    bool offered = false;
    for (const Content::TableFormat &f : doc->tableFormats())
        if (f.name == QLatin1String("House Style"))
            offered = true;
    QVERIFY(offered);
    // A preset's name cannot be taken, and an unnamed format is refused.
    mine.name = QStringLiteral("Ledger");
    QVERIFY(!doc->saveTableFormat(mine));
    mine.name.clear();
    QVERIFY(!doc->saveTableFormat(mine));
    QVERIFY(doc->removeTableFormat(QStringLiteral("House Style")));
    QVERIFY(!doc->removeTableFormat(QStringLiteral("House Style")));
}

void TestModel::frameTextBecomesATableAndComesBack()
{
    QScopedPointer<Publication> doc(freshPublication());
    const QString frameId = doc->addTextFrame(QRectF(30, 30, 300, 120));
    {
        Text::Story story = *doc->storyForFrame(frameId);
        story.paragraphs.clear();
        for (const QString &line : {QStringLiteral("Name\tTown"), QStringLiteral("Alice\tLeeds"),
                                    QStringLiteral("Bob\tHull")}) {
            Text::Paragraph p;
            p.text = line;
            Text::Run run;
            run.length = line.size();
            p.runs.append(run);
            p.normalise();
            story.paragraphs.append(p);
        }
        doc->setStory(story);
    }
    const QString storyId = doc->object(frameId)->storyId;

    const QString tableId = doc->convertTextToTable(frameId, Content::Delimiter::Tab);
    QVERIFY(!tableId.isEmpty());
    QVERIFY(!doc->object(frameId));              // the frame has gone
    QVERIFY(!doc->story(storyId));               // and its story with it
    QCOMPARE(doc->tableOf(tableId)->rows(), 3);
    QCOMPARE(doc->tableOf(tableId)->columns(), 2);
    QCOMPARE(doc->tableOf(tableId)->cell(1, 1).text(), QStringLiteral("Leeds"));
    QCOMPARE(doc->object(tableId)->box.topLeft(), QPointF(30, 30));

    // And back the other way — §9.13's Convert Table to Text.
    const QString backId = doc->convertTableToText(tableId, Content::Delimiter::Tab);
    QVERIFY(!backId.isEmpty());
    QVERIFY(!doc->object(tableId));
    const Text::Story *back = doc->storyForFrame(backId);
    QVERIFY(back);
    QCOMPARE(back->plainText(), QStringLiteral("Name\tTown\nAlice\tLeeds\nBob\tHull"));

    // An empty frame has nothing to convert.
    const QString empty = doc->addTextFrame(QRectF(0, 0, 100, 40));
    QVERIFY(doc->convertTextToTable(empty, Content::Delimiter::Tab).isEmpty());
}

void TestModel::aChartReadsATableElsewhereInThePublication()
{
    QScopedPointer<Publication> doc(freshPublication());
    const QString tableId = doc->addTable(QRectF(0, 0, 200, 80), 2, 3);
    doc->setCellText(tableId, 0, 0, QStringLiteral("Sales"));
    doc->setCellText(tableId, 0, 1, QStringLiteral("10"));
    doc->setCellText(tableId, 0, 2, QStringLiteral("20"));
    doc->setCellText(tableId, 1, 0, QStringLiteral("Costs"));
    doc->setCellText(tableId, 1, 1, QStringLiteral("4"));
    doc->setCellText(tableId, 1, 2, QStringLiteral("6"));

    const QString chartId =
        doc->addChart(QRectF(0, 200, 300, 200), Content::ChartType::Column, tableId);
    QVERIFY(!chartId.isEmpty());
    {
        Content::Chart chart = *doc->chartOf(chartId);
        chart.firstRowIsHeader = false;
        QVERIFY(doc->setChart(chartId, chart));
    }
    QCOMPARE(doc->chartSeries(chartId).size(), 2);
    QCOMPARE(doc->chartSeries(chartId).at(0).name, QStringLiteral("Sales"));
    QCOMPARE(doc->chartSeries(chartId).at(0).values, QVector<double>({10, 20}));

    // Change the table and the chart changes with it — with no signal, no
    // synchronisation and no copy of the figures anywhere.
    doc->setCellText(tableId, 0, 1, QStringLiteral("50"));
    QCOMPARE(doc->chartSeries(chartId).at(0).values, QVector<double>({50, 20}));

    // The table is offered to the Chart Data panel's Source drop-down.
    const QVector<QPair<QString, QString>> tables = doc->tableObjects();
    QCOMPARE(tables.size(), 1);
    QCOMPARE(tables.first().first, tableId);
    QVERIFY(!tables.first().second.isEmpty());

    // A chart with no source table starts on the placeholder data.
    const QString own = doc->addChart(QRectF(0, 0, 200, 150));
    QCOMPARE(doc->chartSeries(own).size(), 3);
    QCOMPARE(doc->chartCategories(own).size(), 4);
}

void TestModel::aCalendarRebuildsWhenTheEventsChange()
{
    QScopedPointer<Publication> doc(freshPublication());
    Content::CalendarSettings settings;
    settings.year = 2026;
    settings.month = 3;
    const QString id = doc->addCalendar(QRectF(20, 20, 360, 260), settings);
    QVERIFY(!id.isEmpty());
    QCOMPARE(doc->object(id)->type, ObjectType::Calendar);
    QVERIFY(doc->object(id)->hasTable());
    QCOMPARE(doc->calendarOf(id)->resolvedMonth(), 3);
    int row = -1;
    int column = -1;
    QVERIFY(doc->object(id)->builtCalendar().cellFor(QDate(2026, 3, 14), &row, &column));
    QCOMPARE(doc->object(id)->table.cell(row, column).text(), QStringLiteral("14"));

    // Adding an event to the publication rebuilds every calendar in it, as
    // one operation.
    Content::EventStore events = doc->events();
    Content::Event one;
    one.date = QDate(2026, 3, 14);
    one.text = QStringLiteral("Deadline");
    one.type = QStringLiteral("Business");
    events.addEvent(one);
    doc->setEvents(events);
    QCOMPARE(doc->object(id)->table.cell(row, column).text(), QStringLiteral("14\nDeadline"));

    // Changing the month carries nothing across and renumbers the grid.
    Content::CalendarSettings april = *doc->calendarOf(id);
    april.month = 4;
    QVERIFY(doc->setCalendarSettings(id, april));
    QVERIFY(doc->object(id)->builtCalendar().cellFor(QDate(2026, 4, 1), &row, &column));
    QCOMPARE(doc->rebuildCalendars(), 1);
}

void TestModel::aConnectorFollowsTheShapesItJoins()
{
    QScopedPointer<Publication> doc(freshPublication());
    PageObject a;
    a.type = ObjectType::Rectangle;
    a.box = QRectF(50, 50, 100, 50);
    const QString aId = doc->addObject(a);
    PageObject b;
    b.type = ObjectType::Rectangle;
    b.box = QRectF(300, 200, 100, 50);
    const QString bId = doc->addObject(b);

    Content::Connector connector;
    connector.startObject = aId;
    connector.startPoint = 1; // the right edge
    connector.endObject = bId;
    connector.endPoint = 3;   // the left edge
    const QString id = doc->addConnector(connector);
    QVERIFY(!id.isEmpty());
    QCOMPARE(doc->object(id)->type, ObjectType::Connector);

    // The route starts on A's right edge and ends on B's left edge.
    const QPainterPath path = doc->connectorPath(id);
    QVERIFY(path.elementCount() >= 2);
    QCOMPARE(path.elementAt(0).x, 150.0);
    QCOMPARE(path.elementAt(0).y, 75.0);
    const QRectF boxBefore = doc->object(id)->box;
    QVERIFY(!doc->object(id)->connectorRoute.isEmpty());

    // Move B. The connector follows, with nothing to maintain: its box and its
    // route are derived from the two shapes, and moving B re-derives them, so
    // a sync afterwards finds nothing left to do (JAN-1052).
    PageObject moved = *doc->object(bId);
    moved.box.translate(120, 60);
    doc->updateObject(moved);
    QCOMPARE(doc->syncConnectors(), 0);
    QVERIFY(doc->object(id)->box != boxBefore);
    const QPainterPath after = doc->connectorPath(id);
    QCOMPARE(after.currentPosition().x(), 420.0);
    QCOMPARE(after.currentPosition().y(), 285.0);

    // A connector's outline is its route and not its bounding box, so the hit
    // test follows the line a person can see.
    QVERIFY(doc->object(id)->contains(QPointF(150, 75)));
    QVERIFY(!doc->object(id)->contains(doc->object(id)->box.bottomLeft() + QPointF(2, -2)));

    // Detach, and the ends stay where they were.
    Content::Connector detached = *doc->connectorOf(id);
    detached.detach(QPointF(10, 10), QPointF(90, 90));
    QVERIFY(doc->setConnector(id, detached));
    QVERIFY(!doc->connectorOf(id)->isAttachedAtStart());
    QCOMPARE(doc->connectorPath(id).elementAt(0).x, 10.0);
}

void TestModel::connectionPointsAreTheObjectsOwn()
{
    QScopedPointer<Publication> doc(freshPublication());
    PageObject shape;
    shape.type = ObjectType::Rectangle;
    shape.box = QRectF(100, 100, 200, 100);
    const QString id = doc->addObject(shape);

    // Four points without anyone adding one, and none of them stored.
    QCOMPARE(doc->connectionPointsOf(id).size(), 4);
    QVERIFY(doc->object(id)->connectionPoints.isEmpty());

    QVector<Content::ConnectionPoint> mine = Content::defaultPoints();
    mine.append(Content::ConnectionPoint{0.25, 0.0, Content::PointDirection::Up});
    QVERIFY(doc->setConnectionPoints(id, mine));
    QCOMPARE(doc->connectionPointsOf(id).size(), 5);
    QCOMPARE(doc->object(id)->connectionPoints.size(), 5);

    // Reset is a deletion rather than a stored copy of the defaults.
    QVERIFY(doc->setConnectionPoints(id, Content::defaultPoints()));
    QVERIFY(doc->object(id)->connectionPoints.isEmpty());

    // Dragging a connector end onto the shape finds it and its nearest point.
    QString target;
    int pointIndex = -1;
    QVERIFY(doc->connectionTargetAt(QPointF(290, 150), &target, &pointIndex));
    QCOMPARE(target, id);
    QCOMPARE(pointIndex, 1); // the right edge
    QVERIFY(!doc->connectionTargetAt(QPointF(5, 5), &target, &pointIndex));
}

namespace {

/** A page of headings and body text, for the contents and index tests.
 *  Returns the story's id — read while the page is still the current one,
 *  because `Publication::object()` looks on the current page. */
QString addHeadingFrame(Publication *doc, int pageIndex, const QString &heading,
                        const QString &body)
{
    doc->setCurrentPageIndex(pageIndex);
    const QString id = doc->addTextFrame(QRectF(40, 40, 400, 300));
    Text::Story story = *doc->storyForFrame(id);
    story.paragraphs.clear();
    const auto add = [&story](const QString &text, const QString &style) {
        Text::Paragraph p;
        p.text = text;
        p.style = style;
        Text::Run run;
        run.length = text.size();
        p.runs.append(run);
        p.normalise();
        story.paragraphs.append(p);
    };
    add(heading, QStringLiteral("Heading 1"));
    add(body, QString());
    doc->setStory(story);
    return story.id;
}

} // namespace

void TestModel::aContentsListIsCollectedFromTheHeadingStyles()
{
    QScopedPointer<Publication> doc(freshPublication());
    doc->setTextStyles(Text::StyleSheet::withDefaults());
    doc->addPage();
    doc->addPage();
    addHeadingFrame(doc.data(), 0, QStringLiteral("The first chapter"),
                    QStringLiteral("Some words."));
    addHeadingFrame(doc.data(), 1, QStringLiteral("The second chapter"),
                    QStringLiteral("More words."));
    addHeadingFrame(doc.data(), 2, QStringLiteral("The third chapter"),
                    QStringLiteral("Yet more."));

    Content::TocSettings settings = Content::TocSettings::forStyles(doc->textStyles());
    QVERIFY(settings.levels.contains(QStringLiteral("Heading 1")));
    const QVector<Content::TocEntry> entries = doc->collectContents(settings);
    QCOMPARE(entries.size(), 3);
    QCOMPARE(entries.at(0).text, QStringLiteral("The first chapter"));
    QCOMPARE(entries.at(0).level, 1);
    QCOMPARE(entries.at(0).pageNumber, QStringLiteral("1"));
    // In publication order, which is the order the frames appear on the pages.
    QCOMPARE(entries.at(2).pageNumber, QStringLiteral("3"));

    doc->setCurrentPageIndex(0);
    const QString tocId = doc->insertContents(QRectF(), settings);
    QVERIFY(!tocId.isEmpty());
    QCOMPARE(doc->object(tocId)->generated, PageObject::Generated::Contents);
    const Text::Story *story = doc->storyForFrame(tocId);
    QVERIFY(story);
    QVERIFY(story->plainText().contains(QStringLiteral("The second chapter")));
    // The `Contents-*` styles were added so the generated paragraphs resolve
    // to something.
    QVERIFY(doc->textStyles().contains(Content::contentsStyle(1)));
    // A contents list does not collect itself.
    QCOMPARE(doc->collectContents(settings).size(), 3);
}

void TestModel::anIndexIsCollectedFromTheMarks()
{
    QScopedPointer<Publication> doc(freshPublication());
    doc->setTextStyles(Text::StyleSheet::withDefaults());
    doc->addPage();
    const QString firstStory = addHeadingFrame(doc.data(), 0, QStringLiteral("Cats"),
                                               QStringLiteral("Cats are good."));
    const QString secondStory = addHeadingFrame(doc.data(), 1, QStringLiteral("Dogs"),
                                                QStringLiteral("Cats again, and dogs."));

    QVERIFY(doc->setIndexMark(firstStory, Text::Range({1, 0}, {1, 4}),
                              QStringLiteral("Cats")));
    QVERIFY(doc->setIndexMark(secondStory, Text::Range({1, 0}, {1, 4}),
                              QStringLiteral("Cats")));
    QVERIFY(doc->setIndexMark(secondStory, Text::Range({1, 16}, {1, 20}),
                              QStringLiteral("Dogs:terriers")));
    QVERIFY(!doc->setIndexMark(QStringLiteral("nope"), Text::Range(), QString()));

    const QVector<Content::IndexEntry> entries = doc->collectIndex();
    QCOMPARE(entries.size(), 3);
    int cats = 0;
    for (const Content::IndexEntry &entry : entries)
        if (entry.main == QLatin1String("Cats"))
            ++cats;
    QCOMPARE(cats, 2);

    doc->setCurrentPageIndex(1);
    const QString indexId = doc->insertIndex(QRectF(), Content::IndexSettings());
    QVERIFY(!indexId.isEmpty());
    QCOMPARE(doc->object(indexId)->generated, PageObject::Generated::Index);
    const Text::Story *story = doc->storyForFrame(indexId);
    QVERIFY(story);
    // The two Cats marks combine into one entry over two pages.
    QVERIFY(story->plainText().contains(QStringLiteral("Cats  1, 2")));
    QVERIFY(story->plainText().contains(QStringLiteral("terriers")));
}

void TestModel::generatedTextUpdatesInPlace()
{
    QScopedPointer<Publication> doc(freshPublication());
    doc->setTextStyles(Text::StyleSheet::withDefaults());
    doc->addPage();
    addHeadingFrame(doc.data(), 0, QStringLiteral("One"), QStringLiteral("Body."));
    doc->setCurrentPageIndex(1);
    const QString tocId =
        doc->insertContents(QRectF(), Content::TocSettings::forStyles(doc->textStyles()));
    QVERIFY(doc->storyForFrame(tocId)->plainText().contains(QStringLiteral("One")));
    QVERIFY(!doc->storyForFrame(tocId)->plainText().contains(QStringLiteral("Two")));

    // A new heading, then Update: the same frame, new contents.
    addHeadingFrame(doc.data(), 0, QStringLiteral("Two"), QStringLiteral("More body."));
    QCOMPARE(doc->updateGeneratedText(), 1);
    // Back to the page the contents list is on: `object()` looks on the
    // current page, and the heading above was added to page 1.
    doc->setCurrentPageIndex(1);
    QVERIFY(doc->storyForFrame(tocId)->plainText().contains(QStringLiteral("Two")));
    QCOMPARE(doc->object(tocId)->generated, PageObject::Generated::Contents);

    // A publication with nothing generated in it has nothing to update.
    QScopedPointer<Publication> plain(freshPublication());
    QCOMPARE(plain->updateGeneratedText(), 0);
}

void TestModel::aMergeOf500RecordsProduces500Records()
{
    // The phase's acceptance test: "a merge of 500 records produces 500
    // correct records with pictures and QR codes".
    QScopedPointer<Publication> doc(freshPublication());

    QString csv = QStringLiteral("Name,Town,Photo,Code\n");
    for (int i = 1; i <= 500; ++i)
        csv += QStringLiteral("Person %1,Town %1,/pictures/photo-%1.png,https://example.test/%1\n")
                   .arg(i);
    Content::MergeData data = Content::parseDelimited(csv, Content::Delimiter::Comma);
    QCOMPARE(data.recordCount(), 500);
    doc->setMergeData(data);

    // A template page: a letter with two text fields, a picture frame with a
    // merge source, and a QR code whose content is a field.
    const QString frameId = doc->addTextFrame(QRectF(40, 40, 300, 100));
    {
        Text::Story story = *doc->storyForFrame(frameId);
        story.paragraphs.clear();
        Text::Paragraph p;
        p.text = QStringLiteral("Dear «Name» of «Town»,");
        Text::Run run;
        run.length = p.text.size();
        p.runs.append(run);
        p.normalise();
        story.paragraphs.append(p);
        doc->setStory(story);
    }
    PageObject picture;
    picture.type = ObjectType::Picture;
    picture.box = QRectF(40, 160, 120, 90);
    picture.source = Content::mergeSource(QStringLiteral("Photo"));
    const QString pictureId = doc->addObject(picture);
    Pic::QrSettings qr;
    qr.content.type = Pic::QrType::InternetPage;
    qr.content.fields.insert(Pic::QrContent::fieldsFor(Pic::QrType::InternetPage).first(),
                             Content::fieldToken(QStringLiteral("Code")));
    const QString qrId = doc->addQrCode(QRectF(200, 160, 72, 72), qr);
    QVERIFY(!qrId.isEmpty());

    // Every field the template uses is reported, which is what the dialog
    // checks the data against before it merges.
    const QStringList used = doc->mergeFieldsUsed();
    QCOMPARE(used.size(), 4);
    for (const QString &field : {QStringLiteral("Name"), QStringLiteral("Town"),
                                 QStringLiteral("Photo"), QStringLiteral("Code")})
        QVERIFY2(used.contains(field), qPrintable(field));

    QString error;
    QScopedPointer<Publication> merged(doc->merge(Publication::MergeOptions(), &error));
    QVERIFY2(merged, qPrintable(error));
    QCOMPARE(merged->pageCount(), 500);
    // The template is untouched: a merge produces a new publication.
    QCOMPARE(doc->pageCount(), 1);
    QCOMPARE(doc->storyForFrame(frameId)->plainText(),
             QStringLiteral("Dear «Name» of «Town»,"));

    // Every record, correct: the text, the picture and the QR code.
    for (int page = 0; page < merged->pageCount(); ++page) {
        const QVector<PageObject> &objects = merged->objectsOfPage(page);
        QCOMPARE(objects.size(), 3);
        bool sawText = false;
        bool sawPicture = false;
        bool sawQr = false;
        for (const PageObject &object : objects) {
            if (isTextual(object.type)) {
                const Text::Story *story = merged->story(object.storyId);
                QVERIFY(story);
                QCOMPARE(story->plainText(),
                         QStringLiteral("Dear Person %1 of Town %1,").arg(page + 1));
                sawText = true;
            } else if (object.type == ObjectType::Picture) {
                QCOMPARE(object.source,
                         QStringLiteral("/pictures/photo-%1.png").arg(page + 1));
                sawPicture = true;
            } else if (object.type == ObjectType::QrCode) {
                QCOMPARE(object.qr.content.encoded(),
                         QStringLiteral("https://example.test/%1").arg(page + 1));
                // And it really encodes: a QR code that said the right thing
                // but would not scan would not be a correct record.
                QVERIFY(object.qr.code().isValid());
                sawQr = true;
            }
        }
        QVERIFY(sawText && sawPicture && sawQr);
    }
    // Each record's objects and stories are its own, so editing one merged
    // letter cannot change another.
    QCOMPARE(merged->storyIds().size(), 500);

    // Only the selected records merge.
    Content::MergeData filtered = data;
    filtered.selectAll(false);
    filtered.selected[0] = true;
    filtered.selected[7] = true;
    doc->setMergeData(filtered);
    QScopedPointer<Publication> two(doc->merge(Publication::MergeOptions(), &error));
    QVERIFY2(two, qPrintable(error));
    QCOMPARE(two->pageCount(), 2);
    // The second page is the eighth record, not the second: the merge walks
    // the records that are selected and not the first however many.
    for (const PageObject &object : two->objectsOfPage(1)) {
        if (!isTextual(object.type))
            continue;
        QCOMPARE(two->story(object.storyId)->plainText(),
                 QStringLiteral("Dear Person 8 of Town 8,"));
    }

    // No records at all is said rather than merged into nothing.
    filtered.selectAll(false);
    doc->setMergeData(filtered);
    error.clear();
    QVERIFY(!doc->merge(Publication::MergeOptions(), &error));
    QVERIFY(!error.isEmpty());
    // And neither is a publication with no data source.
    QScopedPointer<Publication> bare(freshPublication());
    error.clear();
    QVERIFY(!bare->merge(Publication::MergeOptions(), &error));
    QVERIFY(!error.isEmpty());
}

void TestModel::aMergeToLabelsTilesTheSheet()
{
    QScopedPointer<Publication> doc(freshPublication());
    QString csv = QStringLiteral("Name\n");
    for (int i = 1; i <= 50; ++i)
        csv += QStringLiteral("Person %1\n").arg(i);
    doc->setMergeData(Content::parseDelimited(csv, Content::Delimiter::Comma));

    const QString frameId = doc->addTextFrame(QRectF(40, 40, 140, 40));
    {
        Text::Story story = *doc->storyForFrame(frameId);
        story.paragraphs.clear();
        Text::Paragraph p;
        p.text = QStringLiteral("«Name»");
        Text::Run run;
        run.length = p.text.size();
        p.runs.append(run);
        p.normalise();
        story.paragraphs.append(p);
        doc->setStory(story);
    }

    Publication::MergeOptions options;
    options.target = Publication::MergeTarget::Labels;
    options.across = 3;
    options.down = 8;
    QString error;
    QScopedPointer<Publication> labels(doc->merge(options, &error));
    QVERIFY2(labels, qPrintable(error));
    // 50 records at 24 to a sheet is three sheets.
    QCOMPARE(labels->pageCount(), 3);
    QCOMPARE(labels->objectsOfPage(0).size(), 24);
    QCOMPARE(labels->objectsOfPage(2).size(), 2);
    // Each label is its own record, and no two share a story.
    const QVector<PageObject> &sheet = labels->objectsOfPage(0);
    QCOMPARE(labels->story(sheet.at(0).storyId)->plainText(), QStringLiteral("Person 1"));
    QCOMPARE(labels->story(sheet.at(23).storyId)->plainText(), QStringLiteral("Person 24"));
    QVERIFY(sheet.at(0).storyId != sheet.at(1).storyId);
    // And they are laid out across and down rather than on top of each other.
    QVERIFY(sheet.at(1).box.left() > sheet.at(0).box.left());
    QVERIFY(sheet.at(3).box.top() > sheet.at(0).box.top());
}

void TestModel::theContentModelSurvivesAJsonRoundTrip()
{
    QScopedPointer<Publication> doc(freshPublication());
    const QString tableId = doc->addTable(QRectF(10, 10, 200, 100), 3, 3);
    doc->setCellText(tableId, 0, 0, QStringLiteral("Heading"));
    doc->setCellFormula(tableId, 2, 0, QStringLiteral("=1+1"));
    doc->applyTableFormat(tableId, QStringLiteral("Blue Heading"));
    const QString chartId =
        doc->addChart(QRectF(10, 200, 250, 150), Content::ChartType::Pie, tableId);
    Content::CalendarSettings calendar;
    calendar.year = 2026;
    calendar.month = 5;
    calendar.weekNumbers = true;
    const QString calendarId = doc->addCalendar(QRectF(300, 10, 300, 220), calendar);

    PageObject shape;
    shape.type = ObjectType::Rectangle;
    shape.box = QRectF(400, 400, 80, 40);
    const QString shapeId = doc->addObject(shape);
    doc->setConnectionPoints(shapeId,
                             {Content::ConnectionPoint{0.5, 0.0, Content::PointDirection::Up},
                              Content::ConnectionPoint{0.1, 0.9,
                                                       Content::PointDirection::Down}});
    Content::Connector connector;
    connector.startObject = shapeId;
    connector.startPoint = 0;
    connector.endFree = QPointF(500, 500);
    connector.kind = Content::ConnectorKind::Curved;
    const QString connectorId = doc->addConnector(connector);

    Content::EventStore events = doc->events();
    Content::Event event;
    event.date = QDate(2026, 5, 20);
    event.text = QStringLiteral("Something");
    event.type = QStringLiteral("Personal");
    events.addEvent(event);
    doc->setEvents(events);
    doc->saveTableFormat(
        Content::formatFromTable(*doc->tableOf(tableId), QStringLiteral("Mine")));
    doc->setMergeData(
        Content::parseDelimited(QStringLiteral("A,B\n1,2\n"), Content::Delimiter::Comma));

    Publication read;
    QString error;
    QVERIFY2(read.loadJson(doc->toJson(), &error), qPrintable(error));
    QCOMPARE(read.tableOf(tableId)->cell(0, 0).text(), QStringLiteral("Heading"));
    QCOMPARE(read.tableOf(tableId)->value(2, 0).number, 2.0);
    QCOMPARE(read.tableOf(tableId)->formatName, QStringLiteral("Blue Heading"));
    QCOMPARE(read.chartOf(chartId)->type, Content::ChartType::Pie);
    QCOMPARE(read.chartOf(chartId)->sourceTable, tableId);
    QCOMPARE(read.calendarOf(calendarId)->resolvedMonth(), 5);
    QVERIFY(read.calendarOf(calendarId)->weekNumbers);
    int row = -1;
    int column = -1;
    QVERIFY(read.object(calendarId)->builtCalendar().cellFor(QDate(2026, 5, 20), &row, &column));
    QVERIFY(read.object(calendarId)->table.cell(row, column).text()
                .contains(QStringLiteral("Something")));
    QCOMPARE(read.connectionPointsOf(shapeId).size(), 2);
    QCOMPARE(read.connectorOf(connectorId)->kind, Content::ConnectorKind::Curved);
    QCOMPARE(read.connectorOf(connectorId)->startObject, shapeId);
    QVERIFY(!read.object(connectorId)->connectorRoute.isEmpty());
    QCOMPARE(read.events().events().size(), 1);
    QVERIFY(read.tableFormat(QStringLiteral("Mine")) != nullptr);
    QCOMPARE(read.mergeData().recordCount(), 1);
    // And the geometry came back the same, which is what "no drift on reopen"
    // means for a table.
    QCOMPARE(read.object(tableId)->box, doc->object(tableId)->box);
    QCOMPARE(read.object(connectorId)->box, doc->object(connectorId)->box);
}

void TestModel::contentOperationsAreUndone()
{
    QScopedPointer<Publication> doc(freshPublication());
    UndoStack undo(doc.data());

    undo.begin();
    const QString tableId = doc->addTable(QRectF(10, 10, 200, 100), 3, 2);
    undo.commit(QStringLiteral("Insert Table"));
    QCOMPARE(doc->objects().size(), 1);

    undo.begin();
    doc->setCellText(tableId, 0, 0, QStringLiteral("typed"));
    undo.commit(QStringLiteral("Type in Cell"));
    QCOMPARE(doc->tableOf(tableId)->cell(0, 0).text(), QStringLiteral("typed"));

    undo.undo();
    QVERIFY(doc->tableOf(tableId)->cell(0, 0).text().isEmpty());
    undo.undo();
    QCOMPARE(doc->objects().size(), 0);
    undo.redo();
    QCOMPARE(doc->objects().size(), 1);

    // The events are the publication's, so changing them is undoable too —
    // and the calendars that show them come back with them.
    const QString calendarId = doc->addCalendar(QRectF(0, 200, 300, 220));
    undo.begin();
    Content::EventStore events = doc->events();
    Content::Event event;
    event.date = QDate::currentDate();
    event.text = QStringLiteral("Today");
    events.addEvent(event);
    doc->setEvents(events);
    undo.commit(QStringLiteral("Add Event"));
    QCOMPARE(doc->events().events().size(), 1);
    int row = -1;
    int column = -1;
    QVERIFY(doc->object(calendarId)->builtCalendar().cellFor(QDate::currentDate(), &row,
                                                             &column));
    QVERIFY(doc->object(calendarId)->table.cell(row, column).text()
                .contains(QStringLiteral("Today")));
    undo.undo();
    QCOMPARE(doc->events().events().size(), 0);
    QVERIFY(!doc->object(calendarId)->table.cell(row, column).text()
                 .contains(QStringLiteral("Today")));
}

// A QGuiApplication rather than none: `P7`'s tables lay their cells out with
// Text::layout(), which measures real fonts, and a test of a table that could
// not measure one would be a test of nothing. The suite runs offscreen, so
// this needs no display — tst_text and tst_colour do the same.
QTEST_MAIN(TestModel)
#include "tst_model.moc"
