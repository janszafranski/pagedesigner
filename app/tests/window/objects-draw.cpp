// P4: the drawing tools and the rows they draw with
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"

// §9.21-§9.23: the Pencil, the Pen and the line tools
class PencilAndPenRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void thePencilDrawsACurveItFits();
    void thePenPlacesNodesAndClosesTheCurve();
    void theStraightLineToolConstrainsItsAngle();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PencilAndPenRow, "objects-draw/PencilAndPenRow", 810, 3);

void PencilAndPenRow::thePencilDrawsACurveItFits()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    chooseTool(&w, QStringLiteral("pencil"));
    QCOMPARE(w.canvas()->tool(), QStringLiteral("pencil"));

    // A freehand arc, drawn as a stream of moves the way a hand would.
    CanvasView *canvas = w.canvas();
    const QPoint from = canvas->toViewport(QPointF(80, 400)).toPoint();
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, from);
    for (int i = 1; i <= 40; ++i) {
        const double x = 80 + i * 6.0;
        const double y = 400 - 60 * qSin(M_PI * i / 40.0);
        QTest::mouseMove(canvas->viewport(), canvas->toViewport(QPointF(x, y)).toPoint());
    }
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                        canvas->toViewport(QPointF(320, 400)).toPoint());
    QApplication::processEvents();

    QCOMPARE(w.publication()->objects().size(), 1);
    const PageObject &drawn = w.publication()->objects().first();
    QCOMPARE(drawn.type, ObjectType::Curves);
    // The fit keeps the shape and drops the samples: forty moves do not become
    // forty nodes.
    QVERIFY2(drawn.curve.nodeCount() >= 3 && drawn.curve.nodeCount() <= 20,
             qPrintable(QStringLiteral("%1 nodes").arg(drawn.curve.nodeCount())));
    QVERIFY(drawn.curve.subpaths.first().nodes.first().type == Doc::NodeType::Smooth);
    QVERIFY(drawn.box.width() > 180);
    // The arc rose off the line it started on, so the curve has height.
    QVERIFY(drawn.box.height() > 20);

    // One undo entry, and the tool went back to Pointer as every creation
    // tool does.
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));
    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 0);
}

void PencilAndPenRow::thePenPlacesNodesAndClosesTheCurve()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();

    chooseTool(&w, QStringLiteral("pen"));
    QCOMPARE(canvas->tool(), QStringLiteral("pen"));

    const auto click = [&](const QPointF &at) {
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                          canvas->toViewport(at).toPoint());
        QApplication::processEvents();
    };
    click(QPointF(100, 500));
    QVERIFY(canvas->isDrawingCurve());
    // Nothing is on the page yet: the curve is being drawn, not drawn.
    QCOMPARE(w.publication()->objects().size(), 0);
    click(QPointF(220, 440));
    click(QPointF(300, 540));

    // Clicking the first node again closes the curve and finishes it.
    click(QPointF(100, 500));
    QVERIFY(!canvas->isDrawingCurve());
    QCOMPARE(w.publication()->objects().size(), 1);
    const PageObject &pen = w.publication()->objects().first();
    QCOMPARE(pen.type, ObjectType::Curves);
    QCOMPARE(pen.curve.nodeCount(), 3);
    QVERIFY(pen.curve.subpaths.first().closed);
    QCOMPARE(w.undoStack()->count(), 1);

    // Escape throws an unfinished curve away rather than leaving a stub.
    chooseTool(&w, QStringLiteral("pen"));
    click(QPointF(400, 500));
    click(QPointF(460, 560));
    QVERIFY(canvas->isDrawingCurve());
    QTest::keyClick(canvas, Qt::Key_Escape);
    QApplication::processEvents();
    QVERIFY(!canvas->isDrawingCurve());
    QCOMPARE(w.publication()->objects().size(), 1);
    QCOMPARE(w.undoStack()->count(), 1);
}

void PencilAndPenRow::theStraightLineToolConstrainsItsAngle()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    chooseTool(&w, QStringLiteral("straight-line"));
    QCOMPARE(w.canvas()->tool(), QStringLiteral("straight-line"));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);

    // A free drag follows the pointer.
    dragOnCanvas(w.canvas(), QPointF(100, 100), QPointF(300, 170));
    QCOMPARE(w.publication()->objects().size(), 1);
    const PageObject &free = w.publication()->objects().first();
    QCOMPARE(free.type, ObjectType::Curves);
    QCOMPARE(free.curve.nodeCount(), 2);
    QVERIFY(qAbs(free.box.height() - 70) < 6);

    // Shift constrains to the 15° increment the bar's Constrain field names,
    // so a drag that is nearly horizontal comes out exactly horizontal.
    chooseTool(&w, QStringLiteral("straight-line"));
    dragOnCanvas(w.canvas(), QPointF(100, 300), QPointF(300, 310), Qt::ShiftModifier);
    QCOMPARE(w.publication()->objects().size(), 2);
    QVERIFY2(w.publication()->objects().last().box.height() < 1.5,
             qPrintable(QStringLiteral("height %1")
                            .arg(w.publication()->objects().last().box.height())));

    // Free lets the same drag be what it was.
    w.canvas()->setConstrainAngle(0);
    chooseTool(&w, QStringLiteral("straight-line"));
    dragOnCanvas(w.canvas(), QPointF(100, 500), QPointF(300, 510), Qt::ShiftModifier);
    QVERIFY(w.publication()->objects().last().box.height() > 5);
}

// §9.21-§9.24: what a drawing row sets, and how far it carries
class DrawingBarRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void everyDrawingBarSetsTheLineAndFillItDrawsWith();
    void onlyTheFieldsADrawingRowSetCrossToAnotherTool();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(DrawingBarRow, "objects-draw/DrawingBarRow", 820, 2);

void DrawingBarRow::everyDrawingBarSetsTheLineAndFillItDrawsWith()
{
    // JAN-629, off JAN-617's per-control census. Five rows draw — §9.21
    // Pencil, §9.22 Pen, §9.23 Straight Line, §9.24 Smart Shapes and §9.30
    // Connector — and on every one of them the stroke and fill group was
    // built, shown, and then disabled by `refreshContextToolbar`'s
    // `if (!wired)`. The tools drew; what they drew with was greyed out. It
    // was one gap five times over, so this is one test over the five rows.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);

    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    // The group's membership, which each section shows the part of that suits
    // it: §9.23 has the end scale, §9.30 has an ending control for each end
    // and no fill, and the other three have one ending control and a fill. So
    // the expectation is read off the specification per row rather than
    // assumed to be the same eight everywhere.
    const QStringList group = {
        QStringLiteral("Line Colour"), QStringLiteral("Line Width"),
        QStringLiteral("Line Style"),  QStringLiteral("Line Ends"),
        QStringLiteral("Line End Scale"), QStringLiteral("Start End"),
        QStringLiteral("End End"),     QStringLiteral("Fill")};

    const QStringList rows = {QStringLiteral("pencil"), QStringLiteral("pen"),
                              QStringLiteral("straight-line"),
                              QStringLiteral("smart-shapes"),
                              QStringLiteral("connector")};
    for (const QString &rowId : rows) {
        chooseTool(&w, rowId);
        QApplication::processEvents();
        QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(rowId)->title);

        const UiSpec::ContextToolbar *spec = UiSpec::contextToolbarFor(rowId);
        QVERIFY2(spec, qPrintable(rowId));
        QStringList expected;
        for (const UiSpec::Control &c : spec->controls) {
            if (!c.separator && group.contains(c.label))
                expected.append(c.label);
        }
        // Every one of these rows has some of the group; a row that had none
        // would mean the specification moved and this test went quiet.
        QVERIFY2(!expected.isEmpty(), qPrintable(rowId));

        QStringList dead;
        for (const QString &label : expected) {
            QWidget *widget =
                bar->findChild<QWidget *>(QStringLiteral("context:%1").arg(label));
            if (!widget)
                dead.append(label + QStringLiteral(" (missing)"));
            else if (!widget->isEnabled())
                dead.append(label);
        }
        QVERIFY2(dead.isEmpty(),
                 qPrintable(QStringLiteral("%1: %2").arg(rowId, dead.join(QStringLiteral("; ")))));
    }

    // --- and each one does the thing it names ---------------------------
    // First with nothing selected, which is the case the card is about: pick
    // the tool, set the line, *then* draw.
    chooseTool(&w, QStringLiteral("straight-line"));
    w.canvas()->setSelection({});
    QApplication::processEvents();

    auto *width = bar->findChild<QComboBox *>(QStringLiteral("context:Line Width"));
    QVERIFY(width);
    width->setCurrentText(QStringLiteral("3 pt"));
    Q_EMIT width->lineEdit()->editingFinished();

    auto *style = bar->findChild<QComboBox *>(QStringLiteral("context:Line Style"));
    QVERIFY(style);
    const int dash = style->findData(int(Ink::LineStyle::Dash));
    QVERIFY(dash >= 0);
    style->setCurrentIndex(dash);
    Q_EMIT style->activated(dash);

    auto *ends = bar->findChild<QComboBox *>(QStringLiteral("context:Line Ends"));
    QVERIFY(ends);
    const int arrow = ends->findData(int(Ink::Ending::Arrow));
    QVERIFY(arrow >= 0);
    ends->setCurrentIndex(arrow);
    Q_EMIT ends->activated(arrow);

    auto *scale = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Line End Scale"));
    QVERIFY(scale);
    QCOMPARE(qRound(scale->minimum()), 10);
    QCOMPARE(qRound(scale->maximum()), 400);
    scale->setValue(250);
    Q_EMIT scale->editingFinished();

    // Nothing was selected, so nothing was edited and there is nothing to
    // undo — the four went into what the tool draws with.
    QCOMPARE(w.undoStack()->count(), 0);
    const Ink::Stroke pending = w.canvas()->toolLine();
    QCOMPARE(pending.width, 3.0);
    QCOMPARE(pending.style, Ink::LineStyle::Dash);
    QCOMPARE(pending.endEnding, Ink::Ending::Arrow);
    QCOMPARE(pending.endingScale, 250.0);

    const int before = w.publication()->objects().size();
    dragOnCanvas(w.canvas(), QPointF(100, 100), QPointF(300, 170));
    QCOMPARE(w.publication()->objects().size(), before + 1);
    const PageObject drawn = w.publication()->objects().last();
    QCOMPARE(drawn.line.width, 3.0);
    QCOMPARE(drawn.line.style, Ink::LineStyle::Dash);
    QCOMPARE(drawn.line.endEnding, Ink::Ending::Arrow);
    QCOMPARE(drawn.line.endingScale, 250.0);

    // And then with a selection. A finished gesture puts the Pointer back, so
    // the way to be on a drawing bar with something selected is to select it
    // and then pick the tool — which is also how a person reaches for the Pen
    // meaning to restyle what is already there. The control then shows what
    // the selection has rather than what the tool holds, and changing it is
    // one undo entry.
    const QString shape = scene.shape(QStringLiteral("rectangle"), QRectF(400, 300, 160, 120));
    w.canvas()->setSelection({shape});
    chooseTool(&w, QStringLiteral("smart-shapes"));
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("smart-shapes"))->title);

    const int entries = w.undoStack()->count();
    auto *again = bar->findChild<QComboBox *>(QStringLiteral("context:Line Width"));
    QVERIFY(again);
    QCOMPARE(again->currentText(),
             QStringLiteral("%1 pt").arg(w.publication()->object(shape)->line.width));
    again->setCurrentText(QStringLiteral("6 pt"));
    Q_EMIT again->lineEdit()->editingFinished();
    QCOMPARE(w.publication()->object(shape)->line.width, 6.0);
    QCOMPARE(w.undoStack()->count(), entries + 1);
    w.undoStack()->undo();
    QVERIFY(w.publication()->object(shape)->line.width != 6.0);

    // §9.30's row is the same group against the same pending line, which is
    // the whole point of there being one helper: a connector drawn after the
    // bar has been used comes out the way the bar was set. The fields set on
    // §9.23's row above cross to it — that carrying is the convenience the
    // group exists for, and JAN-654 kept it while stopping it from reaching
    // the fields nobody set (`onlyTheFieldsADrawingRowSetCrossToAnotherTool`).
    chooseTool(&w, QStringLiteral("connector"));
    w.canvas()->setSelection({});
    QApplication::processEvents();
    auto *startEnd = bar->findChild<QComboBox *>(QStringLiteral("context:Start End"));
    QVERIFY(startEnd);
    const int quill = startEnd->findData(int(Ink::Ending::Quill));
    QVERIFY(quill >= 0);
    startEnd->setCurrentIndex(quill);
    Q_EMIT startEnd->activated(quill);
    QCOMPARE(w.canvas()->toolLine().startEnding, Ink::Ending::Quill);

    const int wasThere = w.publication()->objects().size();
    dragOnCanvas(w.canvas(), QPointF(120, 600), QPointF(400, 650));
    QCOMPARE(w.publication()->objects().size(), wasThere + 1);
    const PageObject connector = w.publication()->objects().last();
    QCOMPARE(connector.type, ObjectType::Connector);
    QCOMPARE(connector.line.startEnding, Ink::Ending::Quill);
    QCOMPARE(connector.line.style, Ink::LineStyle::Dash);
    QCOMPARE(connector.line.endingScale, 250.0);
    // 6 pt and not the 3 pt set on §9.23's row: the step above set a width on
    // §9.24's row as well, and a control sets the pending line whether or not
    // there is a selection for it to edit at the same time. The undo there put
    // the *object* back, which is a different thing from the pending line.
    QCOMPARE(connector.line.width, 6.0);
    // Drawing it is still one undo entry, not a draw plus a recolour.
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Draw Connector"));
}

void DrawingBarRow::onlyTheFieldsADrawingRowSetCrossToAnotherTool()
{
    // JAN-654, on top of JAN-629, and Jan's answer on JAN-655. The group above
    // carries what one drawing row sets to the next four, which is what it is
    // for. JAN-629 carried it as one whole `Ink::Stroke`, and that carried the
    // fields nobody had touched as well: `defaultToolLine()` is per tool —
    // §9.30's connector is the one line that starts with an arrowhead, and
    // §9.24's Smart Shape outline is half a point where a drawn curve's is one
    // — and the first use of any one control on any one of the five rows
    // replaced all of it. One ending picked on the Pencil cost every later
    // connector `Colour::defaultInk()` and every later Smart Shape its 0.5 pt.
    //
    // The rule now is the field, not the stroke: using a control sets that
    // control's field everywhere and leaves every other field to the tool. So
    // this case uses exactly one control on §9.21's row and then reads what the
    // other two rows would draw with, field by field.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);

    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    // §9.21's row, nothing selected: Line Ends, and nothing else. Circle and
    // not Arrow, because Arrow is the connector's own default and would let the
    // old bleed through unnoticed — which is exactly how the JAN-629 case
    // missed this.
    chooseTool(&w, QStringLiteral("pencil"));
    w.canvas()->setSelection({});
    QApplication::processEvents();

    auto *ends = bar->findChild<QComboBox *>(QStringLiteral("context:Line Ends"));
    QVERIFY(ends);
    const int circle = ends->findData(int(Ink::Ending::Circle));
    QVERIFY(circle >= 0);
    ends->setCurrentIndex(circle);
    Q_EMIT ends->activated(circle);
    QCOMPARE(w.canvas()->toolLine().endEnding, Ink::Ending::Circle);
    // Nothing was selected, so that was not an edit of anything.
    QCOMPARE(w.undoStack()->count(), 0);

    // §9.30. The ending crosses — it is the control the person used, and
    // "set it once and every tool draws that way" is the whole point of the
    // group. Every other field is the connector's own, and the colour is the
    // one that moved: it was the Pencil's `#1b2026` under JAN-629 and is
    // `Colour::defaultInk()` again.
    chooseTool(&w, QStringLiteral("connector"));
    w.canvas()->setSelection({});
    QApplication::processEvents();
    const Ink::Stroke forConnector = w.canvas()->toolLine();
    QCOMPARE(forConnector.endEnding, Ink::Ending::Circle);
    QVERIFY(forConnector.colour() == Ink::Colour::defaultInk());
    QCOMPARE(forConnector.width, 1.0);
    QCOMPARE(forConnector.style, Ink::LineStyle::Single);
    QCOMPARE(forConnector.startEnding, Ink::Ending::None);
    QCOMPARE(forConnector.endingScale, 100.0);

    dragOnCanvas(w.canvas(), QPointF(120, 600), QPointF(400, 650));
    const PageObject connector = w.publication()->objects().last();
    QCOMPARE(connector.type, ObjectType::Connector);
    QVERIFY(connector.line.colour() == Ink::Colour::defaultInk());
    QCOMPARE(connector.line.endEnding, Ink::Ending::Circle);

    // §9.24, the other half of the same sentence: no width was ever set, so the
    // Smart Shape's own half point is still what it draws with. Under JAN-629
    // the Line Ends above levelled this to the Pencil's one point.
    chooseTool(&w, QStringLiteral("smart-shapes"));
    w.canvas()->setSelection({});
    QApplication::processEvents();
    QCOMPARE(w.canvas()->toolLine().width, 0.5);

    dragOnCanvas(w.canvas(), QPointF(100, 100), QPointF(260, 220));
    const PageObject shape = w.publication()->objects().last();
    QCOMPARE(shape.type, ObjectType::SmartShape);
    QCOMPARE(shape.line.width, 0.5);

    // --- and the convenience the group exists for, still there -----------
    // A colour, set once, reaches every drawing tool. Through the canvas rather
    // than through the bar's Line Colour button because that button opens a
    // modal colour dialog — which is why no case here drives it — and the field
    // named here is the field the button names.
    const Ink::Colour red = Ink::Colour::cmykPercent(0, 100, 100, 0);
    Ink::Stroke picked = w.canvas()->toolLine();
    picked.setColour(red);
    w.canvas()->setToolLine(picked, CanvasView::LineField::Colour);

    chooseTool(&w, QStringLiteral("connector"));
    w.canvas()->setSelection({});
    QApplication::processEvents();
    QVERIFY(w.canvas()->toolLine().colour() == red);
    // Crossing with it, and still not dragging the width across.
    chooseTool(&w, QStringLiteral("smart-shapes"));
    QApplication::processEvents();
    QVERIFY(w.canvas()->toolLine().colour() == red);
    QCOMPARE(w.canvas()->toolLine().width, 0.5);

    // A width, once somebody does set one, is what levels the 0.5/1 pt
    // difference — then, and not before.
    chooseTool(&w, QStringLiteral("pencil"));
    w.canvas()->setSelection({});
    QApplication::processEvents();
    QCOMPARE(w.canvas()->toolLine().width, 1.0);

    auto *width = bar->findChild<QComboBox *>(QStringLiteral("context:Line Width"));
    QVERIFY(width);
    width->setCurrentText(QStringLiteral("4 pt"));
    Q_EMIT width->lineEdit()->editingFinished();
    chooseTool(&w, QStringLiteral("smart-shapes"));
    QApplication::processEvents();
    QCOMPARE(w.canvas()->toolLine().width, 4.0);
}

// §9.25: the Curve bar and the nodes on the canvas
class CurveNodeRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void nodesDragOnTheCanvas();
    void theCurveBarEditsTheNodes();
    void aNodeSnapsToAGuide();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(CurveNodeRow, "objects-draw/CurveNodeRow", 830, 3);

void CurveNodeRow::nodesDragOnTheCanvas()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);

    const QString id = scene.curve(QRectF(100, 100, 200, 200));
    canvas->setSelection({id});
    // One selected curve puts its nodes on the canvas — §7.1's decision that
    // the Pointer does node editing, so there is nothing to switch into.
    QCOMPARE(canvas->nodeEditTarget(), id);

    // Click the top-left node, then drag it out to the left.
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(QPointF(100, 100)).toPoint());
    QApplication::processEvents();
    QCOMPARE(canvas->nodeSelection().size(), 1);
    QCOMPARE(canvas->nodeSelection().first(), 0);

    const int before = w.undoStack()->count();
    dragOnCanvas(canvas, QPointF(100, 100), QPointF(40, 60));
    const PageObject *edited = w.publication()->object(id);
    QVERIFY(edited);
    // The box followed the node, because the box is the curve's bounding box.
    QVERIFY2(qAbs(edited->box.left() - 40) < 4 && qAbs(edited->box.top() - 60) < 4,
             qPrintable(QStringLiteral("box at %1,%2")
                            .arg(edited->box.left())
                            .arg(edited->box.top())));
    QCOMPARE(edited->curve.nodeCount(), 4);
    // One drag, one undo entry — the whole drag coalesces.
    QCOMPARE(w.undoStack()->count(), before + 1);
    w.action(QStringLiteral("edit.undo"))->trigger();
    QVERIFY(qAbs(w.publication()->object(id)->box.left() - 100) < 1);

    // A double-click on a segment adds a node where it landed.
    canvas->setSelection({id});
    QTest::mouseDClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                       canvas->toViewport(QPointF(200, 100)).toPoint());
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->curve.nodeCount(), 5);
}

void CurveNodeRow::theCurveBarEditsTheNodes()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();

    const QString id = scene.curve(QRectF(100, 100, 200, 200));
    canvas->setSelection({id});
    canvas->setNodeSelection({0});

    // Every operation on §9.25's zone C, through the canvas's own API — which
    // is what the Curve bar's buttons call.
    QVERIFY(canvas->setSelectedNodeType(Doc::NodeType::Smooth));
    QCOMPARE(w.publication()->object(id)->curve.node(0)->type, Doc::NodeType::Smooth);
    QVERIFY(canvas->setSelectedNodeType(Doc::NodeType::Symmetric));
    QCOMPARE(w.publication()->object(id)->curve.node(0)->type, Doc::NodeType::Symmetric);

    QVERIFY(canvas->addNodeToSelectedSegment());
    QCOMPARE(w.publication()->object(id)->curve.nodeCount(), 5);
    QCOMPARE(canvas->nodeSelection(), QVector<int>({1}));

    QVERIFY(canvas->deleteSelectedNodes());
    QCOMPARE(w.publication()->object(id)->curve.nodeCount(), 4);

    // Breaking a closed curve opens it at the node; reversing and closing put
    // it back together.
    canvas->setNodeSelection({1});
    QVERIFY(canvas->breakSelectedCurve());
    QVERIFY(!w.publication()->object(id)->curve.subpaths.first().closed);
    QVERIFY(canvas->reverseSelectedCurve());
    QVERIFY(canvas->closeSelectedCurve());
    QVERIFY(w.publication()->object(id)->curve.subpaths.first().closed);

    QVERIFY(canvas->smoothSelectedNodes());
    QVERIFY(w.publication()->object(id)->curve.node(1)->hasOut());

    // Node X and Y move the node to a page position.
    canvas->setNodeSelection({0});
    const QPointF was = canvas->selectedNodePosition();
    QVERIFY(canvas->moveSelectedNode(was + QPointF(0, -30)));
    QVERIFY(qAbs(canvas->selectedNodePosition().y() - (was.y() - 30)) < 0.5);

    canvas->selectAllNodes();
    QCOMPARE(canvas->nodeSelection().size(),
             w.publication()->object(id)->curve.nodeCount());

    // Every one of those was its own undo entry, and undoing the lot gets
    // back to the four-node square it started as.
    while (w.undoStack()->canUndo())
        w.undoStack()->undo();
    QCOMPARE(w.publication()->object(id)->curve.nodeCount(), 4);
    QVERIFY(w.publication()->object(id)->curve.subpaths.first().closed);
}

void CurveNodeRow::aNodeSnapsToAGuide()
{
    // P2's snapping model applies to every operation this phase adds, which is
    // the parity line's own wording. A node is the hardest case: it is not the
    // object's box, so nothing else would have made it snap.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();

    const QString id = scene.curve(QRectF(100, 100, 200, 200));
    const QString guide = w.publication()->addGuide(Qt::Vertical, 180);
    QVERIFY(!guide.isEmpty());
    canvas->setViewOption(QStringLiteral("snapping"), true);
    canvas->setViewOption(QStringLiteral("snap-guides"), true);
    canvas->setSelection({id});
    canvas->setNodeSelection({0});

    // Dragged to within a few points of the guide, the node lands on it.
    dragOnCanvas(canvas, QPointF(100, 100), QPointF(177, 60));
    const Doc::CurveNode *node = w.publication()->object(id)->curve.node(0);
    QVERIFY(node);
    const double x = node->point.x() + w.publication()->object(id)->box.normalized().left();
    QVERIFY2(qAbs(x - 180) < 0.6, qPrintable(QStringLiteral("node at %1, guide at 180").arg(x)));
}

// §9.24: a Smart Shape's slider handles
class SmartShapeRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aSmartShapeSliderHandleChangesTheShape();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(SmartShapeRow, "objects-draw/SmartShapeRow", 840, 1);

void SmartShapeRow::aSmartShapeSliderHandleChangesTheShape()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);

    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 160));
    canvas->setSelection({id});
    QCOMPARE(w.publication()->object(id)->shapeParameters.value(0), 0.0);

    // The corner-radius handle starts at the box's top left and slides half
    // way across it. Dragging it a quarter of the way is a quarter of the
    // parameter.
    QPointF handle;
    QVERIFY(Doc::Shapes::handle(QStringLiteral("rectangle"), QSizeF(200, 160),
                                w.publication()->object(id)->shapeParameters, 0, &handle));
    const QPointF origin(100, 100);
    dragOnCanvas(canvas, origin + handle, origin + QPointF(50, 0));
    const double value = w.publication()->object(id)->shapeParameters.value(0);
    QVERIFY2(qAbs(value - 0.5) < 0.06, qPrintable(QStringLiteral("parameter %1").arg(value)));
    QCOMPARE(w.undoStack()->count(), 1);

    // The gallery swaps a selected shape in place, keeping its box — §9.24's
    // own note, and the reason the shape stays a shape.
    const QRectF box = w.publication()->object(id)->box;
    QVERIFY(canvas->swapShape(QStringLiteral("star-5")));
    QCOMPARE(w.publication()->object(id)->shapeId, QStringLiteral("star-5"));
    QCOMPARE(w.publication()->object(id)->box, box);
    // And the new shape's own parameters came with it.
    QCOMPARE(w.publication()->object(id)->shapeParameters,
             Doc::Shapes::defaults(QStringLiteral("star-5")));
}

#include "objects-draw.moc"
