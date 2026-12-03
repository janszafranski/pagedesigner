#include "doc/Publication.h"
#include "doc/UndoStack.h"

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
    line.lineWidth = 1;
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
    o.fill = QColor(QStringLiteral("#ff0000"));
    o.line = QColor(QStringLiteral("#00ff00"));
    o.lineWidth = 1.5;
    o.cornerRadius = 3;
    o.text = QStringLiteral("Two\nlines");
    o.style.family = QStringLiteral("DejaVu Serif");
    o.style.size = 42;
    o.style.bold = true;
    o.style.italic = true;
    o.style.underline = true;
    o.style.lineHeight = 1.15;
    o.style.colour = QColor(QStringLiteral("#0000ff"));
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
    QCOMPARE(r->fill, o.fill);
    QCOMPARE(r->line, o.line);
    QCOMPARE(r->lineWidth, o.lineWidth);
    QCOMPARE(r->cornerRadius, o.cornerRadius);
    QCOMPARE(r->text, o.text);
    QVERIFY(r->style == o.style);

    // And the second trip is byte-identical, which is what makes a `.pagc`
    // diffable and a save idempotent.
    QCOMPARE(back->toJson(), json);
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

QTEST_APPLESS_MAIN(TestModel)
#include "tst_model.moc"
