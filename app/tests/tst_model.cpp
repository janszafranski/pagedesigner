#include "doc/Publication.h"
#include "doc/UndoStack.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>

using namespace Doc;

/** The publication model and the undo stack (parity A and C: "pages, spreads,
 *  objects, the unit system, and a real undo stack with coalescing"). */
class TestModel : public QObject
{
    Q_OBJECT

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
    void guidesLiveOnAPageAndOnAMaster();
    void aStickyGuideTakesItsObjectsWithIt();
    void guidesCopyAndDistribute();
    void layoutGuidesComputeRowsAndColumns();
    void pageNumbersFollowSectionsAndRestarts();
    void pageNumberFieldsReadThePage();
    void repeatedObjectsAreFoundAndPromoted();
    void landscapeTurnsTheMarginsWithThePage();
    void everythingNewSurvivesAJsonRoundTrip();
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

QTEST_APPLESS_MAIN(TestModel)
#include "tst_model.moc"
