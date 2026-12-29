// P4: transforming, arranging and grouping the selection
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"
#include <QJsonObject>
#include <QScrollBar>

// §9.31, §9.34: the Rotate tool and the mesh warp
class RotateAndWarpRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theRotateToolTurnsAndShearsTheSelection();
    void theMeshWarpToolWarpsTheSelection();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(RotateAndWarpRow, "objects-transform/RotateAndWarpRow", 910, 2);

void RotateAndWarpRow::theRotateToolTurnsAndShearsTheSelection()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);

    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(200, 200, 200, 100));
    canvas->setSelection({id});
    chooseTool(&w, QStringLiteral("rotate"));
    QCOMPARE(canvas->tool(), QStringLiteral("rotate"));

    // Dragging from the right of the centre round to below it is a quarter
    // turn. The pivot starts at the selection's centre.
    const QPointF centre(300, 250);
    dragOnCanvas(canvas, centre + QPointF(80, 0), centre + QPointF(0, 80));
    const double angle = w.publication()->object(id)->rotation;
    QVERIFY2(qAbs(angle - 90) < 2, qPrintable(QStringLiteral("turned %1°").arg(angle)));
    QCOMPARE(w.undoStack()->count(), 1);
    // The box did not move: one object turns on the spot.
    QVERIFY(qAbs(w.publication()->object(id)->box.center().x() - 300) < 1);

    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->object(id)->rotation, 0.0);

    // A side handle shears instead of turning — the Rotate tool's other
    // gesture (`X5` p. 76).
    const QRectF box = w.publication()->object(id)->box;
    dragOnCanvas(canvas, QPointF(box.center().x(), box.top()),
                 QPointF(box.center().x() + 40, box.top()));
    QVERIFY2(qAbs(w.publication()->object(id)->shearX) > 10,
             qPrintable(QStringLiteral("sheared %1°")
                            .arg(w.publication()->object(id)->shearX)));
    QCOMPARE(w.publication()->object(id)->rotation, 0.0);
}

void RotateAndWarpRow::theMeshWarpToolWarpsTheSelection()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);

    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 200));
    canvas->setSelection({id});
    chooseTool(&w, QStringLiteral("mesh-warp"));
    QCOMPARE(canvas->warpTarget(), id);

    // The first press on an unwarped object gives it a mesh to drag.
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(QPointF(200, 200)).toPoint());
    QApplication::processEvents();
    QVERIFY(w.publication()->object(id)->mesh.isSet());
    QCOMPARE(w.publication()->object(id)->mesh.columns, 2);
    QCOMPARE(w.publication()->object(id)->mesh.points.size(), 9);
    const int afterMesh = w.undoStack()->count();

    // Dragging the middle of the top edge upwards warps the shape out of its
    // own box, which is what an envelope does.
    dragOnCanvas(canvas, QPointF(200, 100), QPointF(200, 40));
    const PageObject *warped = w.publication()->object(id);
    QVERIFY(warped->mesh.isOn());
    QCOMPARE(warped->mesh.preset, QStringLiteral("custom"));
    QVERIFY2(warped->bounds().top() < 70,
             qPrintable(QStringLiteral("top at %1").arg(warped->bounds().top())));
    QCOMPARE(w.undoStack()->count(), afterMesh + 1);

    // A preset replaces the envelope, and Remove Warp gives back exactly the
    // shape that was there.
    QVERIFY(canvas->applyWarpPreset(QStringLiteral("perspective-left")));
    QCOMPARE(w.publication()->object(id)->mesh.preset, QStringLiteral("perspective-left"));
    QVERIFY(canvas->setWarpEnabled(false));
    QVERIFY(!w.publication()->object(id)->mesh.isOn());
    QVERIFY(w.publication()->object(id)->mesh.isSet());
    // A preset the mesh does not know is refused, not applied flat. Writing
    // "bulge-out" for "bulge" otherwise gives a warp that is on and an object
    // that has not moved, which reads as working.
    QVERIFY(!canvas->applyWarpPreset(QStringLiteral("bulge-out")));
    QCOMPARE(w.publication()->object(id)->mesh.preset, QStringLiteral("perspective-left"));

    QVERIFY(canvas->removeWarp());
    QVERIFY(!w.publication()->object(id)->mesh.isSet());
    QCOMPARE(w.publication()->object(id)->bounds(), QRectF(100, 100, 200, 200));
}

// the Arrange menu: order, alignment, distribution
class ArrangeMenuRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theArrangeMenuOrdersTheSelection();
    void theArrangeMenuAlignsAndDistributes();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ArrangeMenuRow, "objects-transform/ArrangeMenuRow", 920, 2);

void ArrangeMenuRow::theArrangeMenuOrdersTheSelection()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 100, 100));
    const QString b = scene.shape(QStringLiteral("ellipse"), QRectF(150, 150, 100, 100));
    const QString c = scene.shape(QStringLiteral("triangle"), QRectF(200, 200, 100, 100));
    const auto order = [&w] {
        QStringList ids;
        for (const PageObject &o : w.publication()->objects())
            ids.append(o.id);
        return ids;
    };
    QCOMPARE(order(), QStringList({a, b, c}));

    w.canvas()->setSelection({a});
    w.action(QStringLiteral("arrange.bring-to-front"))->trigger();
    QCOMPARE(order(), QStringList({b, c, a}));
    w.action(QStringLiteral("arrange.back-one"))->trigger();
    QCOMPARE(order(), QStringList({b, a, c}));
    w.action(QStringLiteral("arrange.send-to-back"))->trigger();
    QCOMPARE(order(), QStringList({a, b, c}));
    w.action(QStringLiteral("arrange.forward-one"))->trigger();
    QCOMPARE(order(), QStringList({b, a, c}));

    // Four operations, four undo entries, and undoing them all gets the
    // original order back.
    QCOMPARE(w.undoStack()->count(), 4);
    while (w.undoStack()->canUndo())
        w.undoStack()->undo();
    QCOMPARE(order(), QStringList({a, b, c}));

    // The Arrange toolbar's buttons are the same commands, not a second copy
    // of them.
    QToolButton *front =
        w.findChild<QToolButton *>(QStringLiteral("arrangeToolbar:Bring to Front"));
    QVERIFY(front);
    QCOMPARE(front->defaultAction(), w.action(QStringLiteral("arrange.bring-to-front")));
}

void ArrangeMenuRow::theArrangeMenuAlignsAndDistributes()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 60, 40));
    const QString b = scene.shape(QStringLiteral("rectangle"), QRectF(240, 300, 60, 40));
    const QString c = scene.shape(QStringLiteral("rectangle"), QRectF(500, 200, 60, 40));
    w.canvas()->setSelection({a, b, c});

    w.action(QStringLiteral("arrange.align.top-edges"))->trigger();
    QCOMPARE(w.publication()->object(b)->box.top(), 100.0);
    QCOMPARE(w.publication()->object(c)->box.top(), 100.0);

    w.action(QStringLiteral("arrange.distribute.space-evenly-across"))->trigger();
    const double left = w.publication()->object(a)->box.right();
    const double gapOne = w.publication()->object(b)->box.left() - left;
    const double gapTwo = w.publication()->object(c)->box.left()
        - w.publication()->object(b)->box.right();
    QVERIFY2(qAbs(gapOne - gapTwo) < 0.5,
             qPrintable(QStringLiteral("%1 then %2").arg(gapOne).arg(gapTwo)));

    // Centre on Page moves the selection to the middle of the page and keeps
    // the objects' places within it.
    const double spread = w.publication()->boundsOf({a, b, c}).width();
    w.action(QStringLiteral("arrange.align.centre-on-page"))->trigger();
    const QRectF whole = w.publication()->boundsOf({a, b, c});
    QVERIFY(qAbs(whole.width() - spread) < 0.5);
    QVERIFY(qAbs(whole.center().x() - w.publication()->setup().width / 2) < 0.5);
    QVERIFY(qAbs(whole.center().y() - w.publication()->setup().height / 2) < 0.5);

    // Three operations, three undo entries.
    QCOMPARE(w.undoStack()->count(), 3);

    // Flip mirrors the arrangement: what was leftmost is now rightmost.
    const double wasLeft = w.publication()->object(a)->box.left();
    w.action(QStringLiteral("arrange.flip-horizontal"))->trigger();
    QVERIFY(w.publication()->object(a)->box.left() > wasLeft);
    QVERIFY(w.publication()->object(a)->flipH);
}

// §9.33: a group, entered and left
class GroupRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aGroupSelectsAsOneAndIsEnteredAndLeft();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(GroupRow, "objects-transform/GroupRow", 930, 1);

void GroupRow::aGroupSelectsAsOneAndIsEnteredAndLeft()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();

    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 80, 80));
    const QString b = scene.shape(QStringLiteral("ellipse"), QRectF(220, 100, 80, 80));
    canvas->setSelection({a, b});
    w.action(QStringLiteral("arrange.group"))->trigger();
    QCOMPARE(w.publication()->groups().size(), 1);
    QCOMPARE(canvas->selection().size(), 2);

    // Clicking one member selects the group: a group is one thing on the page.
    canvas->clearSelection();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(QPointF(140, 140)).toPoint());
    QApplication::processEvents();
    QCOMPARE(canvas->selection().size(), 2);

    // Entering the group narrows it to the member that was clicked.
    w.action(QStringLiteral("arrange.enter-group"))->trigger();
    QVERIFY(!canvas->groupContext().isEmpty());
    QCOMPARE(canvas->selection().size(), 1);
    canvas->clearSelection();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(QPointF(140, 140)).toPoint());
    QApplication::processEvents();
    QCOMPARE(canvas->selection(), QStringList({a}));

    w.action(QStringLiteral("arrange.leave-group"))->trigger();
    QVERIFY(canvas->groupContext().isEmpty());
    QCOMPARE(canvas->selection().size(), 2);

    // Moving the group moves both members as one drag and one undo entry.
    const int before = w.undoStack()->count();
    canvas->setViewOption(QStringLiteral("snapping"), false);
    dragOnCanvas(canvas, QPointF(140, 140), QPointF(190, 190));
    QCOMPARE(w.undoStack()->count(), before + 1);
    QVERIFY(qAbs(w.publication()->object(a)->box.left() - 150) < 4);
    QVERIFY(qAbs(w.publication()->object(b)->box.left() - 270) < 4);

    // Ungrouping leaves the objects where they are and the group gone.
    w.action(QStringLiteral("arrange.ungroup"))->trigger();
    QVERIFY(w.publication()->groups().isEmpty());
    QCOMPARE(canvas->selection().size(), 2);
}

// the Transform and Align panels
class TransformPanelRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theTransformPanelMovesAndSizesTheSelection();
    void theTransformPanelPositionsTheSelectedGuides();
    void theAlignPanelAlignsTheSelection();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(TransformPanelRow, "objects-transform/TransformPanelRow", 940, 3);

void TransformPanelRow::theTransformPanelMovesAndSizesTheSelection()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 100));
    w.canvas()->setSelection({id});

    auto *panel = w.findChild<QWidget *>(QStringLiteral("panel:transform"));
    QVERIFY(panel);
    auto *x = panel->findChild<QDoubleSpinBox *>(
        QStringLiteral("panel:transform:Position and Size:X"));
    auto *width = panel->findChild<QDoubleSpinBox *>(
        QStringLiteral("panel:transform:Position and Size:Width"));
    auto *rotation =
        panel->findChild<QDoubleSpinBox *>(QStringLiteral("panel:transform:Rotation"));
    auto *apply = panel->findChild<QPushButton *>(QStringLiteral("panel:transform:Apply"));
    QVERIFY(x && width && rotation && apply);

    // The panel reads the selection in the publication's own unit.
    const Units::Unit unit = w.publication()->unit();
    QVERIFY(qAbs(x->value() - Units::fromPoints(100, unit)) < 0.05);
    QVERIFY(qAbs(width->value() - Units::fromPoints(200, unit)) < 0.05);

    // And writes it back.
    x->setValue(Units::fromPoints(250, unit));
    rotation->setValue(30);
    apply->click();
    QVERIFY2(qAbs(w.publication()->object(id)->box.left() - 250) < 0.5,
             qPrintable(QStringLiteral("left is %1")
                            .arg(w.publication()->object(id)->box.left())));
    QCOMPARE(w.publication()->object(id)->rotation, 30.0);
    QCOMPARE(w.undoStack()->count(), 1);

    // The lock keeps the aspect: a width of 400 on a 200 × 100 box gives 200
    // of height.
    rotation->setValue(0);
    width->setValue(Units::fromPoints(400, unit));
    apply->click();
    const QRectF box = w.publication()->object(id)->box;
    QVERIFY2(qAbs(box.width() - 400) < 1 && qAbs(box.height() - 200) < 1,
             qPrintable(QStringLiteral("%1 × %2").arg(box.width()).arg(box.height())));

    // Undo takes the whole transform back in one step.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QVERIFY(qAbs(w.publication()->object(id)->box.width() - 200) < 1);
}

// X9's "for precision placement, use the Transform tab to position guides" —
// docs/FEATURE-PARITY.md line 486, which was open because the wiring was there
// and nothing drove it. §9.8's own Position spin is the Guide tool's; this
// field is the same measurement reached from §11.3's panel, over whatever the
// guide selection happens to be.
void TransformPanelRow::theTransformPanelPositionsTheSelectedGuides()
{
    // No `Scene`: this case needs no objects at all, which is half of what it
    // is checking — the Guide field is live over an empty page.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *panel = w.findChild<QWidget *>(QStringLiteral("panel:transform"));
    QVERIFY(panel);
    auto *guide =
        panel->findChild<QDoubleSpinBox *>(QStringLiteral("panel:transform:Guide Position"));
    QVERIFY(guide);

    // Centimetres at 1:50, because the field is read and typed through both
    // lenses: in the default millimetres at full size a conversion that had
    // dropped the unit or the scale would still read right.
    Publication *p = w.publication();
    p->setUnit(Units::Unit::Centimetres);
    p->setScale(0.02);
    const Units::Unit unit = p->unit();
    const double scale = p->scale();

    const QString a = p->addGuide(Qt::Horizontal, 100);
    const QString b = p->addGuide(Qt::Horizontal, 160);
    QVERIFY(!a.isEmpty() && !b.isEmpty());
    QApplication::processEvents();

    // Inert with nothing selected: the field answers to the *guide* selection
    // and not to the object selection the rest of the panel reads.
    QVERIFY(w.canvas()->guideSelection().isEmpty());
    QVERIFY2(!guide->isEnabled(), "the Guide field is live with no guide selected");

    // One guide selected: the field shows where that guide is.
    w.canvas()->setGuideSelection({a});
    QApplication::processEvents();
    QVERIFY(guide->isEnabled());
    QCOMPARE(guide->suffix().trimmed(), Units::suffix(unit));
    QVERIFY2(qAbs(guide->value() - Units::fromPoints(100, unit, scale)) < 0.01,
             qPrintable(QStringLiteral("the field reads %1 %2, not %3")
                            .arg(guide->value())
                            .arg(Units::suffix(unit))
                            .arg(Units::fromPoints(100, unit, scale))));

    // And typing one moves it, in one undo entry.
    const int before = w.undoStack()->count();
    guide->setValue(Units::fromPoints(240, unit, scale));
    Q_EMIT guide->editingFinished();
    QApplication::processEvents();
    QVERIFY2(qAbs(p->guide(a)->position - 240) < 0.5,
             qPrintable(QStringLiteral("typed 240 pt worth, the guide is at %1 pt")
                            .arg(p->guide(a)->position)));
    QCOMPARE(p->guide(b)->position, 160.0);
    QCOMPARE(w.undoStack()->count(), before + 1);

    // Two guides selected go to the typed position together, and still in one
    // entry — a field that wrote one entry per member would be an undo the
    // person has to press as many times as they happened to have selected.
    w.canvas()->setGuideSelection({a, b});
    QApplication::processEvents();
    guide->setValue(Units::fromPoints(300, unit, scale));
    Q_EMIT guide->editingFinished();
    QApplication::processEvents();
    QVERIFY2(qAbs(p->guide(a)->position - 300) < 0.5 && qAbs(p->guide(b)->position - 300) < 0.5,
             qPrintable(QStringLiteral("the two guides are at %1 and %2 pt, not both at 300")
                            .arg(p->guide(a)->position)
                            .arg(p->guide(b)->position)));
    QCOMPARE(w.undoStack()->count(), before + 2);

    // So one undo puts both back where they were.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QVERIFY2(qAbs(p->guide(a)->position - 240) < 0.5 && qAbs(p->guide(b)->position - 160) < 0.5,
             qPrintable(QStringLiteral("undo left them at %1 and %2 pt, not at 240 and 160")
                            .arg(p->guide(a)->position)
                            .arg(p->guide(b)->position)));
}

void TransformPanelRow::theAlignPanelAlignsTheSelection()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 60, 40));
    const QString b = scene.shape(QStringLiteral("rectangle"), QRectF(300, 300, 60, 40));
    w.canvas()->setSelection({a, b});

    auto *panel = w.findChild<QWidget *>(QStringLiteral("panel:align"));
    QVERIFY(panel);
    auto *left =
        panel->findChild<QToolButton *>(QStringLiteral("panel:align:Horizontal:Left Edges"));
    auto *relative = panel->findChild<QComboBox *>(QStringLiteral("panel:align:Relative To"));
    auto *apply = panel->findChild<QPushButton *>(QStringLiteral("panel:align:Apply"));
    QVERIFY(left && relative && apply);

    left->setChecked(true);
    apply->click();
    QCOMPARE(w.publication()->object(b)->box.left(), 100.0);
    QCOMPARE(w.undoStack()->count(), 1);

    // Relative To ▸ Margins measures against the margins instead, so the same
    // alignment lands somewhere else.
    relative->setCurrentIndex(3);
    apply->click();
    QVERIFY(qAbs(w.publication()->object(a)->box.left()
                 - w.publication()->setup().marginRect().left())
            < 0.5);

    // Spacing sets an explicit gap rather than evening out what there is.
    auto *spacing = panel->findChild<QDoubleSpinBox *>(QStringLiteral("panel:align:Spacing"));
    QVERIFY(spacing);
    spacing->setValue(Units::fromPoints(20, w.publication()->unit()));
    auto *across =
        panel->findChild<QPushButton *>(QStringLiteral("panel:align:Space Evenly Across"));
    QVERIFY(across);
    across->click();
    const double gap =
        w.publication()->object(b)->box.left() - w.publication()->object(a)->box.right();
    QVERIFY2(qAbs(gap - 20) < 0.5, qPrintable(QStringLiteral("gap %1").arg(gap)));
}

// Tab, through the objects
class ObjectKeyboardRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void tabStepsThroughTheObjects();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ObjectKeyboardRow, "objects-transform/ObjectKeyboardRow", 950, 1);

void ObjectKeyboardRow::tabStepsThroughTheObjects()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 60, 40));
    const QString b = scene.shape(QStringLiteral("rectangle"), QRectF(300, 300, 60, 40));

    w.action(QStringLiteral("edit.select.next-object"))->trigger();
    QCOMPARE(w.canvas()->selection(), QStringList({a}));
    w.action(QStringLiteral("edit.select.next-object"))->trigger();
    QCOMPARE(w.canvas()->selection(), QStringList({b}));
    // And round the end, which is what makes Tab a way through the page
    // rather than a way off it.
    w.action(QStringLiteral("edit.select.next-object"))->trigger();
    QCOMPARE(w.canvas()->selection(), QStringList({a}));
    w.action(QStringLiteral("edit.select.previous-object"))->trigger();
    QCOMPARE(w.canvas()->selection(), QStringList({b}));

    // Stepping through a selection is not an edit.
    QCOMPARE(w.undoStack()->count(), 0);
}

// §13.4: the tool feedback segment
class ToolFeedbackRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theToolFeedbackReportsLiveValues();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ToolFeedbackRow, "objects-transform/ToolFeedbackRow", 960, 1);

void ToolFeedbackRow::theToolFeedbackReportsLiveValues()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);

    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 100));
    canvas->setSelection({id});
    QVERIFY(canvas->toolFeedback().isEmpty());

    // Resizing reports the size as it changes (X9's tool feedback, §13.4).
    const QPoint handle = canvas->toViewport(QPointF(300, 200)).toPoint();
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, handle);
    QTest::mouseMove(canvas->viewport(), canvas->toViewport(QPointF(360, 240)).toPoint());
    QApplication::processEvents();
    const QString sizing = canvas->toolFeedback();
    QVERIFY2(sizing.contains(QChar(0x00D7)), qPrintable(sizing));
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                        canvas->toViewport(QPointF(360, 240)).toPoint());
    QApplication::processEvents();
    // And stops when the drag does.
    QVERIFY(canvas->toolFeedback().isEmpty());

    // Rotating reports the angle.
    chooseTool(&w, QStringLiteral("rotate"));
    const QRectF box = w.publication()->object(id)->box;
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(box.center() + QPointF(60, 0)).toPoint());
    QTest::mouseMove(canvas->viewport(),
                     canvas->toViewport(box.center() + QPointF(40, 40)).toPoint());
    QApplication::processEvents();
    QVERIFY2(canvas->toolFeedback().endsWith(QStringLiteral("°")),
             qPrintable(canvas->toolFeedback()));
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                        canvas->toViewport(box.center() + QPointF(40, 40)).toPoint());
    QApplication::processEvents();
    QVERIFY(canvas->toolFeedback().isEmpty());
}

// §9.2, §9.3: the object rows
class ObjectBarsRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theContextToolbarSwapsToTheObjectBars();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ObjectBarsRow, "objects-transform/ObjectBarsRow", 970, 1);

void ObjectBarsRow::theContextToolbarSwapsToTheObjectBars()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);
    const auto title = [bar] { return bar->windowTitle(); };

    const QString shape = scene.shape(QStringLiteral("star-5"), QRectF(100, 100, 120, 120));
    w.canvas()->setSelection({shape});
    QCOMPARE(title(), QStringLiteral("Pointer — one object selected"));

    // §9.24: the Smart Shapes bar, with the shape's own parameter slider live.
    chooseTool(&w, QStringLiteral("smart-shapes"));
    QCOMPARE(title(), QStringLiteral("Smart Shapes"));
    auto *parameter = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Shape "
                                                                      "Parameter 1"));
    QVERIFY(parameter);
    QVERIFY(parameter->isEnabled());
    parameter->setValue(20);
    QVERIFY(qAbs(w.publication()->object(shape)->shapeParameters.value(0) - 0.2) < 0.01);

    // §9.21–§9.23: a bar per drawing tool, each with its own live control.
    chooseTool(&w, QStringLiteral("pencil"));
    QCOMPARE(title(), QStringLiteral("Pencil"));
    auto *smoothness = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Smoothness"));
    QVERIFY(smoothness && smoothness->isEnabled());
    smoothness->setValue(80);
    QVERIFY(qAbs(w.canvas()->pencilSmoothness() - 0.8) < 0.01);

    chooseTool(&w, QStringLiteral("straight-line"));
    QCOMPARE(title(), QStringLiteral("Straight Line"));
    chooseTool(&w, QStringLiteral("pen"));
    QCOMPARE(title(), QStringLiteral("Pen"));
    chooseTool(&w, QStringLiteral("rotate"));
    QCOMPARE(title(), QStringLiteral("Rotate"));
    chooseTool(&w, QStringLiteral("mesh-warp"));
    QCOMPARE(title(), QStringLiteral("Mesh Warp"));
    auto *enable = bar->findChild<QToolButton *>(QStringLiteral("context:Enable Warp"));
    QVERIFY(enable && enable->isEnabled());

    // §9.25: the Curve bar, under the Pointer, with a node selected.
    chooseTool(&w, QStringLiteral("pointer"));
    const QString curve = scene.curve(QRectF(300, 300, 100, 100));
    w.canvas()->setSelection({curve});
    w.canvas()->setNodeSelection({0});
    w.canvas()->setTool(QStringLiteral("pointer"));
    QVERIFY(!w.canvas()->nodeEditTarget().isEmpty());
}

// cut, copy and paste
class ClipboardRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theClipboardCutsCopiesAndPastesObjects();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ClipboardRow, "objects-transform/ClipboardRow", 980, 1);

void ClipboardRow::theClipboardCutsCopiesAndPastesObjects()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString id = scene.shape(QStringLiteral("star-5"), QRectF(100, 100, 120, 90));
    w.canvas()->setSelection({id});

    w.action(QStringLiteral("edit.copy"))->trigger();
    // Copying is not an edit, so it pushes nothing.
    QCOMPARE(w.undoStack()->count(), 0);

    w.action(QStringLiteral("edit.paste"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 2);
    const PageObject &pasted = w.publication()->objects().last();
    QCOMPARE(pasted.type, ObjectType::SmartShape);
    QCOMPARE(pasted.shapeId, QStringLiteral("star-5"));
    QVERIFY(pasted.id != id);
    QVERIFY(qAbs(pasted.box.left() - 110) < 0.5);
    QCOMPARE(w.canvas()->selection(), QStringList({pasted.id}));
    QCOMPARE(w.undoStack()->count(), 1);

    // Pasting twice gives two objects, not one object twice over.
    w.action(QStringLiteral("edit.paste"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 3);
    QVERIFY(w.publication()->objects().at(1).id != w.publication()->objects().at(2).id);

    // Cut takes it off the page and leaves it on the clipboard.
    w.canvas()->setSelection({id});
    w.action(QStringLiteral("edit.cut"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 2);
    QVERIFY(!w.publication()->object(id));
    w.action(QStringLiteral("edit.paste"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 3);

    // A copied text frame pastes with its words and a story of its own, not a
    // second frame of the same story.
    const QString frame = w.publication()->addTextFrame(QRectF(100, 400, 200, 80));
    Text::Story story = *w.publication()->story(w.publication()->object(frame)->storyId);
    story.insert(story.begin(), QStringLiteral("Olivish"));
    w.publication()->setStory(story);
    w.canvas()->setSelection({frame});
    w.action(QStringLiteral("edit.copy"))->trigger();
    w.action(QStringLiteral("edit.paste"))->trigger();
    const PageObject &copyOfFrame = w.publication()->objects().last();
    QVERIFY(!copyOfFrame.storyId.isEmpty());
    QVERIFY(copyOfFrame.storyId != w.publication()->object(frame)->storyId);
    const Text::Story *pastedStory = w.publication()->story(copyOfFrame.storyId);
    QVERIFY(pastedStory);
    QCOMPARE(pastedStory->plainText(), QStringLiteral("Olivish"));
    QCOMPARE(pastedStory->frames, QStringList({copyOfFrame.id}));

    // Two frames of one linked story paste as two frames of *one* story: the
    // chain survives the copy, and the words do not arrive twice.
    const QString second = w.publication()->addTextFrame(QRectF(100, 500, 200, 80));
    QVERIFY(w.publication()->linkFrames(frame, second));
    const QString chain = w.publication()->object(frame)->storyId;
    QCOMPARE(w.publication()->object(second)->storyId, chain);
    const int storiesBefore = w.publication()->storyIds().size();
    w.canvas()->setSelection({frame, second});
    w.action(QStringLiteral("edit.copy"))->trigger();
    w.action(QStringLiteral("edit.paste"))->trigger();
    QCOMPARE(w.publication()->storyIds().size(), storiesBefore + 1);
    const QStringList pastedPair = w.canvas()->selection();
    QCOMPARE(pastedPair.size(), 2);
    const QString pastedChain = w.publication()->object(pastedPair.at(0))->storyId;
    QVERIFY(!pastedChain.isEmpty());
    QVERIFY(pastedChain != chain);
    QCOMPARE(w.publication()->object(pastedPair.at(1))->storyId, pastedChain);
    const Text::Story *linked = w.publication()->story(pastedChain);
    QVERIFY(linked);
    QCOMPARE(linked->frames, pastedPair);
    QCOMPARE(linked->plainText(), w.publication()->story(chain)->plainText());
}


// JAN-1085: Arrange ▸ Lock Position — fixed where it sits, still editable
class LockPositionRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void lockPositionRefusesTheMouseTheKeysAndTheTransformPanel();
    void lockPositionLeavesTheObjectSelectableAndEditable();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(LockPositionRow, "objects-transform/LockPositionRow", 945, 2);

void LockPositionRow::lockPositionRefusesTheMouseTheKeysAndTheTransformPanel()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QRectF box(150, 150, 200, 100);
    const QString id = scene.shape(QStringLiteral("rectangle"), box);
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    QAction *pin = w.action(QStringLiteral("arrange.lock-position"));
    QVERIFY(pin && pin->isCheckable() && pin->isEnabled());
    QVERIFY(!pin->isChecked());
    w.undoStack()->clear();
    pin->trigger();
    QVERIFY(w.publication()->object(id)->positionLocked);
    QVERIFY(!w.publication()->object(id)->locked);
    QVERIFY(pin->isChecked());
    QVERIFY(!w.action(QStringLiteral("arrange.lock-object"))->isChecked());
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Lock Position"));

    const auto fixed = [&] {
        const PageObject *o = w.publication()->object(id);
        return o->box == box && qFuzzyIsNull(o->rotation) && qFuzzyIsNull(o->shearX);
    };

    // The badge says which lock it is: pin-coloured handles, not the grey of
    // Lock Object.
    const QColor pinColour = Tokens::colour(QStringLiteral("position-locked-handle"));
    const QColor fullColour = Tokens::colour(QStringLiteral("locked-handle"));
    QVERIFY(pinColour.isValid() && fullColour.isValid() && pinColour != fullColour);
    const auto handleColour = [&] {
        w.canvas()->viewport()->update();
        QApplication::processEvents();
        const QImage shot = w.canvas()->viewport()->grab().toImage();
        const QPoint at = w.canvas()->toViewport(box.bottomLeft()).toPoint();
        return shot.pixelColor(at * shot.devicePixelRatio()).rgb();
    };
    QCOMPARE(handleColour(), pinColour.rgb());

    // The mouse: a drag on the body, a drag on a handle.
    dragOnCanvas(w.canvas(), box.center(), box.center() + QPointF(120, 60));
    QVERIFY(fixed());
    dragOnCanvas(w.canvas(), box.bottomRight(), box.bottomRight() + QPointF(60, 40));
    QVERIFY(fixed());

    // The arrow keys.
    w.canvas()->setSelection({id});
    w.canvas()->setFocus();
    QTest::keyClick(w.canvas(), Qt::Key_Right);
    QTest::keyClick(w.canvas(), Qt::Key_Down, Qt::ShiftModifier);
    QVERIFY(fixed());

    // The Transform panel: position, size and angle.
    auto *panel = w.findChild<QWidget *>(QStringLiteral("panel:transform"));
    QVERIFY(panel);
    auto *x = panel->findChild<QDoubleSpinBox *>(
        QStringLiteral("panel:transform:Position and Size:X"));
    auto *width = panel->findChild<QDoubleSpinBox *>(
        QStringLiteral("panel:transform:Position and Size:Width"));
    auto *rotation =
        panel->findChild<QDoubleSpinBox *>(QStringLiteral("panel:transform:Rotation"));
    auto *apply = panel->findChild<QPushButton *>(QStringLiteral("panel:transform:Apply"));
    QVERIFY(x && width && rotation && apply);
    const Units::Unit unit = w.publication()->unit();
    x->setValue(Units::fromPoints(300, unit));
    width->setValue(Units::fromPoints(400, unit));
    rotation->setValue(30);
    apply->click();
    QVERIFY(fixed());

    // The Arrange menu's turns and flips.
    w.action(QStringLiteral("arrange.rotate-right"))->trigger();
    w.action(QStringLiteral("arrange.flip-horizontal"))->trigger();
    QVERIFY(fixed());
    QVERIFY(!w.publication()->object(id)->flipH);

    // Lock Object over it shows the grey badge, which is the other lock.
    w.action(QStringLiteral("arrange.lock-object"))->trigger();
    QCOMPARE(handleColour(), fullColour.rgb());
    w.action(QStringLiteral("arrange.lock-object"))->trigger();

    // Off again, it moves.
    pin->trigger();
    QVERIFY(!w.publication()->object(id)->positionLocked);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Unlock Position"));
    w.canvas()->setFocus();
    QTest::keyClick(w.canvas(), Qt::Key_Right);
    QCOMPARE(w.publication()->object(id)->box.left(), box.left() + 1);
}

void LockPositionRow::lockPositionLeavesTheObjectSelectableAndEditable()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *p = w.publication();
    const QRectF box(150, 150, 300, 120);
    const QString id = scene.artisticText(box, QStringLiteral("Menu"));
    QVERIFY(!id.isEmpty());
    p->setObjectsPositionLocked({id}, true);
    const QRectF pinnedBox = p->object(id)->box;

    // Selected by a click, as anything is — which Lock Object allows too,
    // and a lasso does not take a fully locked object, but does take this.
    const QRectF shapeBox(150, 400, 120, 80);
    const QString shape = scene.shape(QStringLiteral("rectangle"), shapeBox);
    p->setObjectsPositionLocked({shape}, true);
    w.canvas()->clearSelection();
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(shapeBox.center()).toPoint());
    QApplication::processEvents();
    QCOMPARE(w.canvas()->selection(), QStringList({shape}));
    w.canvas()->clearSelection();
    dragOnCanvas(w.canvas(), shapeBox.topLeft() - QPointF(20, 20),
                 shapeBox.bottomRight() + QPointF(20, 20));
    QCOMPARE(w.canvas()->selection(), QStringList({shape}));
    QCOMPARE(p->object(shape)->box, shapeBox);

    // Retyped.
    w.canvas()->beginTextEdit(id);
    QVERIFY(w.canvas()->isEditingText());
    QTest::keyClicks(w.canvas(), QStringLiteral("Lunch "));
    w.canvas()->endTextEdit();
    QVERIFY2(p->story(p->object(id)->storyId)->plainText().contains(QStringLiteral("Lunch")),
             qPrintable(p->story(p->object(id)->storyId)->plainText()));

    // Recoloured, through the Swatches panel.
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    auto *swatchFill = w.findChild<QToolButton *>(QStringLiteral("panel:swatches:Target:Fill"));
    auto *palette = w.findChild<QComboBox *>(QStringLiteral("panel:swatches:Palette"));
    auto *swatches = w.findChild<QListWidget *>(QStringLiteral("panel:swatches:Swatches"));
    QVERIFY(swatchFill && palette && swatches);
    QWidget *swatchPanel = w.findChild<QWidget *>(QStringLiteral("panel:swatches"));
    QVERIFY(swatchPanel);
    for (QTabWidget *tabs : w.findChildren<QTabWidget *>()) {
        for (int i = 0; i < tabs->count(); ++i) {
            if (tabs->widget(i) == swatchPanel || tabs->widget(i)->isAncestorOf(swatchPanel))
                tabs->setCurrentIndex(i);
        }
    }
    QApplication::processEvents();
    swatchFill->click();
    palette->setCurrentIndex(palette->findData(QStringLiteral("standard-cmyk")));
    QApplication::processEvents();
    QVERIFY(swatches->count() > 5);
    swatches->setCurrentRow(1); // Cyan
    Q_EMIT swatches->itemClicked(swatches->item(1));
    QApplication::processEvents();
    QCOMPARE(p->object(id)->fill.colour().cyan(), 1.0);

    // Given an effect, through the Attributes toolbar.
    auto *instant =
        w.findChild<QToolButton *>(QStringLiteral("attributesToolbar:Instant 3D"));
    QVERIFY(instant && instant->isEnabled());
    instant->click();
    QApplication::processEvents();
    QVERIFY(p->object(id)->effects.threeD.instant);

    // And through all of it, it has not moved, and it is still pinned.
    QVERIFY(p->object(id)->positionLocked);
    QCOMPARE(p->object(id)->box.topLeft(), pinnedBox.topLeft());
}


// JAN-1103, JAN-1112: the knob on a stalk above the selection turns it about
// a centre marker that can be dragged somewhere else.
class TurnHandleRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theKnobOnTheStalkTurnsAboutTheCentre();
    void theStalkTurnsWithTheObjectAndReachesPastSmallOnes();
    void aMovedCentreIsWhatItTurnsAboutAndIsSaved();
    void aLockedObjectSaysWhyItWillNotTurn();
    void aTurnCatchesOnTheQuarters();

private:
    /** @a from dragged round @a pivot by @a degrees, in four steps on the
     *  circle, so the drag never passes over the pivot itself. With a
     *  @a radius the steps after the press are that many screen pixels out
     *  from the pivot instead, so a pixel is a small angle when the angle has
     *  to be aimed closely. */
    void turnOnCanvas(CanvasView *canvas, const QPointF &pivot, const QPointF &from,
                      double degrees, Qt::KeyboardModifiers modifiers = Qt::NoModifier,
                      double radius = 0) const
    {
        const QPointF arm = from - pivot;
        const auto at = [&](double turn) {
            const QTransform r = QTransform().rotate(turn);
            if (turn == 0 || radius <= 0)
                return canvas->toViewport(pivot + r.map(arm)).toPoint();
            // From the pixel actually pressed, which is where the turn's
            // angle is measured from.
            const QPointF onScreen = QPointF(canvas->toViewport(from).toPoint())
                - canvas->toViewport(pivot);
            const QPointF unit = onScreen / std::hypot(onScreen.x(), onScreen.y());
            return (canvas->toViewport(pivot) + r.map(unit * radius)).toPoint();
        };
        QTest::mousePress(canvas->viewport(), Qt::LeftButton, modifiers, at(0));
        for (int step = 1; step <= 4; ++step) {
            const QPoint to = at(degrees * step / 4.0);
            QMouseEvent move(QEvent::MouseMove, QPointF(to),
                             canvas->viewport()->mapToGlobal(QPointF(to)), Qt::NoButton,
                             Qt::LeftButton, modifiers);
            QApplication::sendEvent(canvas->viewport(), &move);
            QApplication::processEvents();
        }
        QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, modifiers, at(degrees));
        QApplication::processEvents();
    }
    QString hoverAt(CanvasView *canvas, const QPointF &page,
                    Qt::KeyboardModifiers modifiers = Qt::NoModifier) const
    {
        const QPoint at = canvas->toViewport(page).toPoint();
        QMouseEvent move(QEvent::MouseMove, QPointF(at), canvas->viewport()->mapToGlobal(QPointF(at)),
                         Qt::NoButton, Qt::NoButton, modifiers);
        QApplication::sendEvent(canvas->viewport(), &move);
        return canvas->cursorName();
    }
};

PAGEDESIGNER_WINDOW_ROW_GROUP(TurnHandleRow, "objects-transform/TurnHandleRow", 915, 5);

void TurnHandleRow::theKnobOnTheStalkTurnsAboutTheCentre()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);
    const QRectF box(200, 200, 200, 100);
    const QString id = scene.shape(QStringLiteral("rectangle"), box);
    canvas->setSelection({id});
    QApplication::processEvents();
    QCOMPARE(canvas->tool(), QStringLiteral("pointer"));
    QVERIFY(canvas->showsTurnHandle());
    w.undoStack()->clear();

    // The knob is straight up from the centre, 24 screen pixels past the top
    // edge, clear of the top-middle handle.
    const QPointF knob = canvas->turnKnob();
    QVERIFY(qAbs(knob.x() - box.center().x()) < 0.01);
    const double past = canvas->toViewport(QPointF(0, box.top())).y()
        - canvas->toViewport(knob).y();
    QVERIFY2(qAbs(past - 24) < 0.5, qPrintable(QStringLiteral("%1 px past the top").arg(past)));

    // The knob wears the turn cursor and the middle is still a move; all
    // four corners resize again, the bottom right with no Ctrl; with Ctrl
    // the middle is the centre marker's crosshair.
    QCOMPARE(hoverAt(canvas, knob), QStringLiteral("rotate-handle"));
    QCOMPARE(hoverAt(canvas, box.center()), QStringLiteral("move"));
    QCOMPARE(hoverAt(canvas, box.center(), Qt::ControlModifier), QStringLiteral("cross"));
    QCOMPARE(hoverAt(canvas, box.bottomRight()), QStringLiteral("resize-fdiag"));
    QCOMPARE(hoverAt(canvas, box.topLeft()), QStringLiteral("resize-fdiag"));
    QCOMPARE(hoverAt(canvas, QPointF(box.center().x(), box.top())), QStringLiteral("resize-ver"));

    // A quarter turn from the knob, about the middle: the box turns on the
    // spot and does not travel.
    turnOnCanvas(canvas, box.center(), knob, 90);
    const PageObject *o = w.publication()->object(id);
    QVERIFY2(qAbs(o->rotation - 90) < 2, qPrintable(QStringLiteral("turned %1°").arg(o->rotation)));
    QVERIFY(QLineF(o->box.center(), box.center()).length() < 0.5);
    QCOMPARE(o->box.size(), box.size());
    // The Transform panel says the angle the drag left.
    auto *panel = w.findChild<QWidget *>(QStringLiteral("panel:transform"));
    QVERIFY(panel);
    QDoubleSpinBox *rotation = nullptr;
    for (QDoubleSpinBox *s : panel->findChildren<QDoubleSpinBox *>()) {
        if (s->objectName().endsWith(QStringLiteral(":Rotation")))
            rotation = s;
    }
    QVERIFY(rotation);
    QCOMPARE(qRound(rotation->value()), qRound(o->rotation));
    // One drag, one undo.
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Rotate Object"));
    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->object(id)->rotation, 0.0);

    // Shift snaps to 15°: 40° of drag is 45°.
    canvas->setSelection({id});
    turnOnCanvas(canvas, box.center(), canvas->turnKnob(), 40, Qt::ShiftModifier);
    QCOMPARE(w.publication()->object(id)->rotation, 45.0);
    w.action(QStringLiteral("edit.undo"))->trigger();

    // A plain drag on the bottom-right corner resizes, and does not turn.
    canvas->setSelection({id});
    dragOnCanvas(canvas, box.bottomRight(), box.bottomRight() + QPointF(40, 20));
    o = w.publication()->object(id);
    QCOMPARE(o->rotation, 0.0);
    QVERIFY2(o->box.width() > box.width() + 30,
             qPrintable(QStringLiteral("width %1").arg(o->box.width())));
    QVERIFY2(o->box.height() > box.height() + 10,
             qPrintable(QStringLiteral("height %1").arg(o->box.height())));
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Resize Object"));
}

void TurnHandleRow::theStalkTurnsWithTheObjectAndReachesPastSmallOnes()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);
    const QRectF box(200, 200, 200, 100);
    const QString id = scene.shape(QStringLiteral("rectangle"), box);
    canvas->setSelection({id});
    QApplication::processEvents();

    // Turned a quarter clockwise, the object's top faces right, and so does
    // its stalk: the knob is right of the centre, past what was the top edge.
    canvas->setSelection({id});
    turnOnCanvas(canvas, box.center(), canvas->turnKnob(), 90, Qt::ShiftModifier);
    QCOMPARE(w.publication()->object(id)->rotation, 90.0);
    const QPointF knob = canvas->turnKnob();
    QVERIFY(qAbs(knob.y() - box.center().y()) < 0.01);
    const double past = canvas->toViewport(knob).x()
        - canvas->toViewport(QPointF(box.center().x() + box.height() / 2, 0)).x();
    QVERIFY2(qAbs(past - 24) < 0.5, qPrintable(QStringLiteral("%1 px past the edge").arg(past)));
    QCOMPARE(hoverAt(canvas, knob), QStringLiteral("rotate-handle"));

    // A tiny object still has its knob the same 24 px out, where it can be
    // taken hold of, and it turns.
    const QRectF tiny(500, 400, 4, 4);
    const QString small = scene.shape(QStringLiteral("rectangle"), tiny);
    canvas->setSelection({small});
    QApplication::processEvents();
    const QPointF tinyKnob = canvas->turnKnob();
    const double out = canvas->toViewport(QPointF(0, tiny.top())).y()
        - canvas->toViewport(tinyKnob).y();
    QVERIFY2(qAbs(out - 24) < 0.5, qPrintable(QStringLiteral("%1 px out").arg(out)));
    turnOnCanvas(canvas, tiny.center(), tinyKnob, 30, Qt::ShiftModifier);
    QCOMPARE(w.publication()->object(small)->rotation, 30.0);

    // Several objects have the page's up.
    canvas->setSelection({id, small});
    QApplication::processEvents();
    const QRectF both = canvas->selectionBounds();
    const QPointF several = canvas->turnKnob();
    QVERIFY(qAbs(several.x() - both.center().x()) < 0.01);
    QVERIFY(several.y() < both.top());

    // Scrolled so the top of the object is at the top of the canvas, there
    // is no room for the knob above it, and it goes below instead.
    PageObject upright = *w.publication()->object(id);
    upright.rotation = 0.0;
    w.publication()->updateObject(upright);
    canvas->setSelection({id});
    QApplication::processEvents();
    // Close in, so the page is taller than the canvas and can be scrolled.
    canvas->setZoom(2.0);
    QApplication::processEvents();
    QScrollBar *bar = canvas->verticalScrollBar();
    bar->setValue(bar->value() + qRound(canvas->toViewport(box.topLeft()).y()) - 8);
    QApplication::processEvents();
    QVERIFY2(canvas->toViewport(box.topLeft()).y() < 20,
             qPrintable(QStringLiteral("top at %1 px").arg(canvas->toViewport(box.topLeft()).y())));
    const QPointF below = canvas->turnKnob();
    QVERIFY2(below.y() > box.bottom(),
             qPrintable(QStringLiteral("knob at %1, box bottom %2").arg(below.y()).arg(box.bottom())));
    QVERIFY(canvas->viewport()->rect().contains(canvas->toViewport(below).toPoint()));
    turnOnCanvas(canvas, box.center(), below, 90, Qt::ShiftModifier);
    QCOMPARE(w.publication()->object(id)->rotation, 90.0);
}

void TurnHandleRow::aMovedCentreIsWhatItTurnsAboutAndIsSaved()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);
    const QRectF box(200, 200, 200, 100);
    const QString id = scene.shape(QStringLiteral("rectangle"), box);
    canvas->setSelection({id});
    QApplication::processEvents();
    w.undoStack()->clear();
    QCOMPARE(canvas->rotationCentre(), box.center());
    QVERIFY(!canvas->isRotationCentreMoved());

    // A plain drag from the middle moves the object, as it always has.
    dragOnCanvas(canvas, box.center(), box.center() + QPointF(30, 0));
    // Within a screen pixel of where it was aimed, which at this zoom is
    // more than a point.
    QVERIFY(QLineF(w.publication()->object(id)->box.center(), box.center() + QPointF(30, 0))
                .length()
            < 2);
    QVERIFY(!w.publication()->object(id)->pivot.has_value());
    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->object(id)->box, box);
    canvas->setSelection({id});
    w.undoStack()->clear();

    // Ctrl-drag the marker from the middle to (220, 210).
    const QPointF pivot(220, 210);
    dragOnCanvas(canvas, box.center(), pivot, Qt::ControlModifier);
    const PageObject *o = w.publication()->object(id);
    QCOMPARE(o->box, box); // the marker moved, the object did not
    QVERIFY(o->pivot.has_value());
    QVERIFY(canvas->isRotationCentreMoved());
    QVERIFY2(QLineF(canvas->rotationCentre(), pivot).length() < 2,
             qPrintable(QStringLiteral("centre at %1, %2")
                            .arg(canvas->rotationCentre().x())
                            .arg(canvas->rotationCentre().y())));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Move Rotation Centre"));
    const QPointF at = canvas->rotationCentre();

    // The stalk now rises from the marker.
    QVERIFY(qAbs(canvas->turnKnob().x() - at.x()) < 0.01);
    QVERIFY(canvas->turnKnob().y() < box.top());
    // A quarter turn now swings the box's middle round the marker: it was
    // (300, 250), so it lands at the marker plus (80, 40) turned clockwise.
    turnOnCanvas(canvas, at, canvas->turnKnob(), 90);
    o = w.publication()->object(id);
    QVERIFY2(qAbs(o->rotation - 90) < 2, qPrintable(QStringLiteral("turned %1°").arg(o->rotation)));
    const QPointF arm = box.center() - at;
    const QPointF want = at + QTransform().rotate(o->rotation).map(arm);
    QVERIFY2(QLineF(o->box.center(), want).length() < 0.5,
             qPrintable(QStringLiteral("centre went to %1, %2, not %3, %4")
                            .arg(o->box.center().x())
                            .arg(o->box.center().y())
                            .arg(want.x())
                            .arg(want.y())));
    // The marker stayed where it was put: it is what everything turned about.
    QVERIFY(QLineF(canvas->rotationCentre(), at).length() < 0.01);
    QVERIFY(QLineF(o->pivotOnPage(), at).length() < 0.01);

    // It is saved with the object, and read back.
    const PageObject reread = PageObject::fromJson(o->toJson());
    QVERIFY(reread.pivot.has_value());
    QVERIFY(QLineF(*reread.pivot, *o->pivot).length() < 1e-9);
    QVERIFY(QLineF(reread.pivotOnPage(), at).length() < 0.01);

    // And it survives the selection going and coming back.
    canvas->setSelection({});
    canvas->setSelection({id});
    QVERIFY(QLineF(canvas->rotationCentre(), at).length() < 0.01);

    // A double-click on the marker puts it back in the middle, as one step.
    const int before = w.undoStack()->count();
    QTest::mouseDClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                       canvas->toViewport(at).toPoint());
    QApplication::processEvents();
    o = w.publication()->object(id);
    QVERIFY(!o->pivot.has_value());
    QVERIFY(!canvas->isRotationCentreMoved());
    QVERIFY(QLineF(canvas->rotationCentre(), o->box.center()).length() < 0.01);
    QCOMPARE(w.undoStack()->count(), before + 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Reset Rotation Centre"));
}

void TurnHandleRow::aLockedObjectSaysWhyItWillNotTurn()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    const QRectF box(200, 200, 200, 100);
    const QString id = scene.shape(QStringLiteral("rectangle"), box);
    canvas->setSelection({id});
    w.action(QStringLiteral("arrange.lock-object"))->trigger();
    QVERIFY(w.publication()->object(id)->locked);
    QVERIFY(!canvas->showsTurnHandle());

    // No knob, and no turn cursor where it would be; a press there says why
    // instead of doing nothing.
    QVERIFY(canvas->turnKnob().isNull());
    const QPointF where =
        canvas->toPage(canvas->toViewport(QPointF(box.center().x(), box.top())) - QPointF(0, 24));
    QVERIFY(hoverAt(canvas, where) != QStringLiteral("rotate-handle"));
    dragOnCanvas(canvas, where, where + QPointF(80, 40));
    QCOMPARE(w.publication()->object(id)->rotation, 0.0);
    QVERIFY2(w.hintText().contains(QStringLiteral("locked")), qPrintable(w.hintText()));

    // Lock Position says its own reason.
    w.action(QStringLiteral("arrange.lock-object"))->trigger();
    w.action(QStringLiteral("arrange.lock-position"))->trigger();
    QVERIFY(w.publication()->object(id)->positionLocked);
    dragOnCanvas(canvas, where, where + QPointF(80, 40));
    QCOMPARE(w.publication()->object(id)->rotation, 0.0);
    QVERIFY2(w.hintText().contains(QStringLiteral("position is locked")),
             qPrintable(w.hintText()));
}

void TurnHandleRow::aTurnCatchesOnTheQuarters()
{
    // JAN-1112: within a degree of 0°, 90°, 180° and 270° a turn is caught.
    QCOMPARE(CanvasView::softSnapAngle(89.2), 90.0);
    QCOMPARE(CanvasView::softSnapAngle(0.8), 0.0);
    QCOMPARE(CanvasView::softSnapAngle(-0.4), 0.0);
    QCOMPARE(CanvasView::softSnapAngle(271.0), 270.0);
    QCOMPARE(CanvasView::softSnapAngle(179.1), 180.0);
    QCOMPARE(CanvasView::softSnapAngle(88.5), 88.5);
    QCOMPARE(CanvasView::softSnapAngle(45.0), 45.0);

    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);
    const QRectF box(200, 200, 200, 100);
    const QString id = scene.shape(QStringLiteral("rectangle"), box);
    canvas->setSelection({id});
    QApplication::processEvents();

    // A drag that lands at about 89.2° (to the nearest screen pixel, far out
    // so a pixel is a small angle) leaves it at exactly 90°, the pointer says
    // so, and the file says 90.
    QPointF knob = canvas->turnKnob();
    const QPoint press = canvas->toViewport(knob).toPoint();
    const QPointF up = QPointF(press) - canvas->toViewport(box.center());
    const QPointF unit = up / std::hypot(up.x(), up.y());
    const auto movedTo = [&](double degrees) {
        return (canvas->toViewport(box.center()) + QTransform().rotate(degrees).map(unit * 250))
            .toPoint();
    };
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, press);
    for (double d : {30.0, 60.0, 89.2}) {
        const QPoint to = movedTo(d);
        QMouseEvent move(QEvent::MouseMove, QPointF(to), canvas->viewport()->mapToGlobal(QPointF(to)),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(canvas->viewport(), &move);
        QApplication::processEvents();
    }
    QCOMPARE(canvas->toolFeedback(), QStringLiteral("90°"));
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, movedTo(89.2));
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->rotation, 90.0);
    const QJsonObject saved = w.publication()->object(id)->toJson();
    QCOMPARE(saved.value(QStringLiteral("rotation")).toDouble(), 90.0);
    QCOMPARE(QString::number(saved.value(QStringLiteral("rotation")).toDouble(), 'f', 3),
             QStringLiteral("90.000"));
    w.action(QStringLiteral("edit.undo"))->trigger();

    // Outside the band it turns freely: 88.5° is not caught.
    canvas->setSelection({id});
    knob = canvas->turnKnob();
    turnOnCanvas(canvas, box.center(), knob, 88.5, Qt::NoModifier, 250);
    double got = w.publication()->object(id)->rotation;
    QVERIFY2(got != 90.0 && qAbs(got - 88.5) < 0.4, qPrintable(QStringLiteral("%1°").arg(got)));
    w.action(QStringLiteral("edit.undo"))->trigger();

    // The catch is on the object's own angle, not on the turn: from 10° a
    // turn of about 79.4° lands on exactly 90°.
    const auto setAngle = [&](double degrees) {
        PageObject next = *w.publication()->object(id);
        next.rotation = degrees;
        w.publication()->updateObject(next);
        canvas->setSelection({id});
        QApplication::processEvents();
    };
    setAngle(10.0);
    turnOnCanvas(canvas, box.center(), canvas->turnKnob(), 79.4, Qt::NoModifier, 250);
    QCOMPARE(w.publication()->object(id)->rotation, 90.0);

    // 0.8° from zero is caught on zero, and a drag to just short of 271° on
    // 270° (271° exactly is the edge of the band, checked above: a drag can
    // only aim to within a screen pixel).
    setAngle(0.0);
    turnOnCanvas(canvas, box.center(), canvas->turnKnob(), 3, Qt::NoModifier, 250);
    QVERIFY(w.publication()->object(id)->rotation > 2);
    setAngle(0.0);
    turnOnCanvas(canvas, box.center(), canvas->turnKnob(), 0.8, Qt::NoModifier, 250);
    QCOMPARE(w.publication()->object(id)->rotation, 0.0);
    setAngle(180.0);
    turnOnCanvas(canvas, box.center(), canvas->turnKnob(), 90.7, Qt::NoModifier, 250);
    QCOMPARE(w.publication()->object(id)->rotation, 270.0);

    // Shift is the 15° steps, as it was.
    setAngle(0.0);
    turnOnCanvas(canvas, box.center(), canvas->turnKnob(), 50, Qt::ShiftModifier);
    QCOMPARE(w.publication()->object(id)->rotation, 45.0);
}

#include "objects-transform.moc"
