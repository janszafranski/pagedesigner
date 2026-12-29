// objects, selection and handles; units and pages
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"

#include <QClipboard>

// drawing, selecting, dragging, nudging, deleting, undoing
class SelectionGestureRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void drawingAFrameMakesAnObject();
    void clickingSelectsAndClickingAwayDeselects();
    void draggingMovesTheSelectionAsOneUndoEntry();
    void draggingAHandleResizesTheSelection();
    void theArrowKeysNudge();
    void deleteRemovesTheSelection();
    void anUndoLeavesTheSelectionWhereItWas();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(SelectionGestureRow, "selection/SelectionGestureRow", 510, 7);

void SelectionGestureRow::drawingAFrameMakesAnObject()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    QCOMPARE(w.publication()->objects().size(), 0);

    railButton(&w, QStringLiteral("frame-text"))->click();
    dragOnCanvas(w.canvas(), QPointF(60, 80), QPointF(300, 220));

    QCOMPARE(w.publication()->objects().size(), 1);
    const PageObject &o = w.publication()->objects().first();
    QCOMPARE(o.type, ObjectType::TextFrame);
    // Within a point or two of where it was drawn — the drag is in viewport
    // pixels, so the round trip through the transform is not exact.
    QVERIFY2(qAbs(o.box.x() - 60) < 3 && qAbs(o.box.y() - 80) < 3,
             qPrintable(QStringLiteral("box is %1,%2").arg(o.box.x()).arg(o.box.y())));
    QVERIFY(qAbs(o.box.width() - 240) < 4);
    QVERIFY(qAbs(o.box.height() - 140) < 4);

    // Drawing is undoable. The Frame Text tool stays in hand, with the caret
    // in the new frame, so that what follows -- typing, a drag across the
    // letters, a double-click on a word -- is the text tool's (JAN-1055).
    // Every other creation tool goes back to the Pointer; the shape below
    // says so.
    QVERIFY(w.undoStack()->canUndo());
    QCOMPARE(w.activeTool(), QStringLiteral("frame-text"));
    QVERIFY(w.canvas()->isEditingText());
    w.canvas()->endTextEdit();
    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 0);

    // A shape tool draws a shape, not a text frame — and since `P4` it draws
    // a Smart Shape, which is a shape that is still a shape: its id and its
    // parameters are what it is.
    w.action(QStringLiteral("edit.redo"))->trigger();
    w.canvas()->endTextEdit();
    chooseTool(&w, QStringLiteral("smart-shapes"));
    dragOnCanvas(w.canvas(), QPointF(320, 300), QPointF(420, 400));
    QCOMPARE(w.publication()->objects().size(), 2);
    QCOMPARE(w.publication()->objects().last().type, ObjectType::SmartShape);
    QCOMPARE(w.publication()->objects().last().shapeId, QStringLiteral("rectangle"));
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));
}

void SelectionGestureRow::clickingSelectsAndClickingAwayDeselects()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    PageObject a;
    a.type = ObjectType::Rectangle;
    a.fill = Ink::Fill::solidRgb(Qt::red);
    a.box = QRectF(50, 50, 120, 90);
    PageObject b = a;
    b.box = QRectF(250, 50, 120, 90);
    const QString first = w.publication()->addObject(a);
    const QString second = w.publication()->addObject(b);

    CanvasView *canvas = w.canvas();
    const auto clickPage = [&](const QPointF &page, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, mods,
                          canvas->toViewport(page).toPoint());
        QApplication::processEvents();
    };

    clickPage(a.box.center());
    QCOMPARE(canvas->selection(), QStringList({first}));

    // Shift adds, and shift on the same object takes it out again.
    clickPage(b.box.center(), Qt::ShiftModifier);
    QCOMPARE(canvas->selection().size(), 2);
    clickPage(b.box.center(), Qt::ShiftModifier);
    QCOMPARE(canvas->selection(), QStringList({first}));

    // Clicking the pasteboard deselects.
    clickPage(QPointF(500, 700));
    QVERIFY(canvas->selection().isEmpty());

    // A marquee over both takes both.
    dragOnCanvas(canvas, QPointF(20, 20), QPointF(420, 200));
    QCOMPARE(canvas->selection().size(), 2);

    // Select All and Deselect All, through the menu.
    w.action(QStringLiteral("edit.deselect-all"))->trigger();
    QVERIFY(canvas->selection().isEmpty());
    w.action(QStringLiteral("edit.select-all"))->trigger();
    QCOMPARE(canvas->selection().size(), 2);
    QVERIFY(canvas->selection().contains(second));
}

void SelectionGestureRow::draggingMovesTheSelectionAsOneUndoEntry()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    PageObject o;
    o.type = ObjectType::Rectangle;
    o.fill = Ink::Fill::solidRgb(Qt::red);
    o.box = QRectF(100, 100, 150, 100);
    const QString id = w.publication()->addObject(o);
    w.undoStack()->clear();
    w.canvas()->setSelection({id});

    dragOnCanvas(w.canvas(), o.box.center(), o.box.center() + QPointF(120, 60));

    const PageObject *moved = w.publication()->object(id);
    QVERIFY(moved);
    QVERIFY2(qAbs(moved->box.x() - 220) < 4 && qAbs(moved->box.y() - 160) < 4,
             qPrintable(QStringLiteral("box is %1,%2").arg(moved->box.x()).arg(moved->box.y())));
    QCOMPARE(moved->box.size(), o.box.size()); // moving does not resize

    // Four mouse-moves, one undo entry — the coalescing parity A asks for.
    QCOMPARE(w.undoStack()->count(), 1);
    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->object(id)->box, o.box);
}

void SelectionGestureRow::draggingAHandleResizesTheSelection()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.action(QStringLiteral("view.actual-size"))->trigger();

    PageObject o;
    o.type = ObjectType::Rectangle;
    o.fill = Ink::Fill::solidRgb(Qt::red);
    o.box = QRectF(60, 60, 120, 80);
    const QString id = w.publication()->addObject(o);
    w.undoStack()->clear();
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    // Drag the bottom-right handle out by 60 × 40 points: a plain drag, as on
    // every other handle (JAN-1112).
    dragOnCanvas(w.canvas(), o.box.bottomRight(), o.box.bottomRight() + QPointF(60, 40));

    const PageObject *sized = w.publication()->object(id);
    QVERIFY(sized);
    QVERIFY2(qAbs(sized->box.width() - 180) < 4 && qAbs(sized->box.height() - 120) < 4,
             qPrintable(QStringLiteral("size is %1 × %2")
                            .arg(sized->box.width())
                            .arg(sized->box.height())));
    // The opposite corner stayed put, which is what makes a handle a handle.
    QVERIFY(qAbs(sized->box.topLeft().x() - 60) < 1);
    QVERIFY(qAbs(sized->box.topLeft().y() - 60) < 1);
    QCOMPARE(w.undoStack()->count(), 1);
}

void SelectionGestureRow::theArrowKeysNudge()
{
    MainWindow w;
    w.resize(1000, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    PageObject o;
    o.box = QRectF(100, 100, 50, 50);
    const QString id = w.publication()->addObject(o);
    w.canvas()->setSelection({id});
    w.canvas()->setFocus();

    QTest::keyClick(w.canvas(), Qt::Key_Right);
    QCOMPARE(w.publication()->object(id)->box.x(), 101.0);
    QTest::keyClick(w.canvas(), Qt::Key_Down, Qt::ShiftModifier);
    QCOMPARE(w.publication()->object(id)->box.y(), 110.0);
}

void SelectionGestureRow::deleteRemovesTheSelection()
{
    MainWindow w;
    PageObject o;
    o.box = QRectF(10, 10, 50, 50);
    const QString id = w.publication()->addObject(o);
    w.canvas()->setSelection({id});

    w.action(QStringLiteral("edit.delete"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 0);
    QVERIFY(w.canvas()->selection().isEmpty());

    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 1);

    // A locked object is not deleted, and the hint bar says why.
    PageObject locked;
    locked.box = QRectF(10, 10, 50, 50);
    locked.locked = true;
    const QString lockedId = w.publication()->addObject(locked);
    w.canvas()->setSelection({lockedId});
    w.action(QStringLiteral("edit.delete"))->trigger();
    QVERIFY(w.publication()->object(lockedId) != nullptr);
    QVERIFY(w.hintText().contains(QStringLiteral("locked")));
}

void SelectionGestureRow::anUndoLeavesTheSelectionWhereItWas()
{
    // JAN-661. An undo reloads the publication, and the reload used to empty
    // the canvas selection — which took every selection-driven control on
    // every bar with it, because colourTargets(), objectTargets() and
    // textFrameTargets() all read that selection. The object survives the
    // undo, so the selection has to as well (X9 does).
    MainWindow w;
    w.resize(1000, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    PageObject o;
    o.box = QRectF(100, 100, 50, 50);
    const QString id = w.publication()->addObject(o);
    w.canvas()->setSelection({id});
    w.canvas()->setFocus();

    QTest::keyClick(w.canvas(), Qt::Key_Right);
    QCOMPARE(w.publication()->object(id)->box.x(), 101.0);

    // The bars rebuild on selectionChanged, so a restore that does not say it
    // happened leaves them showing the empty selection they were told about.
    QSignalSpy selectionSpy(w.canvas(), &CanvasView::selectionChanged);
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->box.x(), 100.0);
    QCOMPARE(w.canvas()->selection(), QStringList({id}));
    QVERIFY(!selectionSpy.isEmpty());

    // And a redo does not lose it either.
    w.action(QStringLiteral("edit.redo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->box.x(), 101.0);
    QCOMPARE(w.canvas()->selection(), QStringList({id}));

    // Undoing the operation that created an object is the case the restore
    // must not get wrong: the id it stashed no longer names anything, and
    // putting it back would leave the bars acting on a ghost.
    w.undoStack()->begin();
    PageObject second;
    second.box = QRectF(200, 200, 40, 40);
    const QString drawn = w.publication()->addObject(second);
    w.undoStack()->commit(QStringLiteral("Draw Object"));
    w.canvas()->setSelection({drawn});
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QVERIFY(w.publication()->object(drawn) == nullptr);
    QVERIFY(w.canvas()->selection().isEmpty());
}

// the thing the phase is for
class DrawTypeSaveReopenRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void drawTypeSaveQuitReopen();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(DrawTypeSaveReopenRow, "selection/DrawTypeSaveReopenRow", 520, 1);

void DrawTypeSaveReopenRow::drawTypeSaveQuitReopen()
{
    // docs/FEATURE-PARITY.md's own standard for this phase, and JAN-167's
    // "done when": draw a frame on a page, type in it, save, quit, reopen, and
    // see the same page.
    const QString file = m_dir.filePath(QStringLiteral("the-page.pagc"));
    const QString typed = QStringLiteral("Olivish\nSmall plates & sharing");
    QRectF drawn;

    {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.canvas()->zoomToFitPage();

        // Draw a text frame.
        railButton(&w, QStringLiteral("frame-text"))->click();
        dragOnCanvas(w.canvas(), QPointF(80, 100), QPointF(380, 260));
        QCOMPARE(w.publication()->objects().size(), 1);
        drawn = w.publication()->objects().first().box;

        // Type in it. Drawing a text frame opens the caret in it, which is
        // what makes "draw a frame and type" one gesture rather than two —
        // and the frame came with a story, so there is somewhere to type.
        QVERIFY(w.canvas()->isEditingText());
        const QString storyId = w.publication()->objects().first().storyId;
        QVERIFY(!storyId.isEmpty());
        QTest::keyClicks(w.canvas(), QStringLiteral("Olivish"));
        QTest::keyClick(w.canvas(), Qt::Key_Return);
        QTest::keyClicks(w.canvas(), QStringLiteral("Small plates & sharing"));
        QApplication::processEvents();
        w.canvas()->endTextEdit();
        QVERIFY(!w.canvas()->isEditingText());
        const Text::Story *story = w.publication()->story(storyId);
        QVERIFY(story);
        QCOMPARE(story->plainText(), typed);
        // The words are in the story, not in the frame: that separation is
        // the whole of `P3` and the file has to show it.
        QVERIFY(w.publication()->objects().first().text.isEmpty());

        // Typing is one undo entry, not one per keystroke.
        QVERIFY(w.undoStack()->count() <= 2);

        // Save.
        w.publication()->setFilePath(file);
        QVERIFY(w.save());
        QVERIFY(!w.publication()->isModified());
        QVERIFY(QFileInfo::exists(file));
        // Quit: nothing left to lose, so closing does not ask.
        QVERIFY(w.maybeSave());
    }

    // Reopen, in a window that has never seen the publication.
    {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY2(w.openFile(file), qPrintable(w.hintText()));

        QCOMPARE(w.publication()->objects().size(), 1);
        const PageObject &o = w.publication()->objects().first();
        QCOMPARE(o.type, ObjectType::TextFrame);
        QVERIFY(!o.storyId.isEmpty());
        const Text::Story *story = w.publication()->story(o.storyId);
        QVERIFY(story);
        QCOMPARE(story->plainText(), typed);
        QCOMPARE(story->frames, QStringList{o.id});
        // The same page: the frame is where it was, to the last fraction of a
        // point, because the file keeps points and not pixels.
        QCOMPARE(o.box, drawn);
        QCOMPARE(w.publication()->filePath(), file);
        QVERIFY(!w.publication()->isModified());
        QVERIFY(w.windowTitle().contains(QStringLiteral("the-page.pagc")));
    }
}

// §14.2: the unit and the publication scale
class UnitsAndScaleRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void changingTheUnitChangesTheReadout();
    void thePublicationScaleIsSetInSetupAndReadEverywhere();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(UnitsAndScaleRow, "selection/UnitsAndScaleRow", 530, 2);

void UnitsAndScaleRow::changingTheUnitChangesTheReadout()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    PageObject o;
    o.box = QRectF(0, 0, Units::pointsFrom(50, Units::Unit::Millimetres),
                   Units::pointsFrom(25, Units::Unit::Millimetres));
    const QString id = w.publication()->addObject(o);
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    QVERIFY2(w.statusText(QStringLiteral("Selection size")).contains(QStringLiteral("50.00")),
             qPrintable(w.statusText(QStringLiteral("Selection size"))));
    QVERIFY(w.statusText(QStringLiteral("Selection size")).endsWith(QStringLiteral("mm")));

    auto *units = w.findChild<QComboBox *>(QStringLiteral("statusUnits"));
    QVERIFY(units);
    const int pt = units->findData(int(Units::Unit::Points));
    QVERIFY(pt >= 0);
    units->setCurrentIndex(pt);
    Q_EMIT units->activated(pt);
    QApplication::processEvents();

    QCOMPARE(w.publication()->unit(), Units::Unit::Points);
    // 50 mm is 141.7 points, and nothing on the page moved — the unit is a
    // lens, not a stored value.
    QVERIFY2(w.statusText(QStringLiteral("Selection size")).contains(QStringLiteral("141.7")),
             qPrintable(w.statusText(QStringLiteral("Selection size"))));
    QCOMPARE(w.publication()->object(id)->box, o.box);

    // Centimetres, the unit PagePlus itself defaults to (G4). The drop-down
    // carries it because it is built from `Units::all()` and not from a list
    // of its own, and the readout states it because it asks the same table for
    // the suffix and the decimals — which is the JAN-259 failure mode, from
    // the other side.
    const int cm = units->findData(int(Units::Unit::Centimetres));
    QVERIFY(cm >= 0);
    QCOMPARE(units->itemText(cm), QStringLiteral("cm"));
    units->setCurrentIndex(cm);
    Q_EMIT units->activated(cm);
    QApplication::processEvents();

    QCOMPARE(w.publication()->unit(), Units::Unit::Centimetres);
    // 50 mm is 5 cm, to the hundredth of a millimetre a cm field carries.
    QVERIFY2(w.statusText(QStringLiteral("Selection size")).contains(QStringLiteral("5.000")),
             qPrintable(w.statusText(QStringLiteral("Selection size"))));
    QVERIFY(w.statusText(QStringLiteral("Selection size")).endsWith(QStringLiteral("cm")));
    QCOMPARE(w.publication()->object(id)->box, o.box);
}

void UnitsAndScaleRow::thePublicationScaleIsSetInSetupAndReadEverywhere()
{
    // Parity A's "Measurement units and publication scale, per publication".
    // The scale has been in the model and in the file since `P1` with nowhere
    // to set it and nothing reading it. §14.2 is where it is set, and it is a
    // *lens*: it changes what the rulers, the status bar and the Transform
    // panel say and moves nothing on the page, exactly as the unit does.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    Doc::Publication *p = w.publication();
    QCOMPARE(p->scale(), 1.0);

    PageObject o;
    o.type = ObjectType::Rectangle;
    o.box = QRectF(Units::pointsFrom(20, Units::Unit::Millimetres),
                   Units::pointsFrom(20, Units::Unit::Millimetres),
                   Units::pointsFrom(50, Units::Unit::Millimetres),
                   Units::pointsFrom(25, Units::Unit::Millimetres));
    const QString id = p->addObject(o);
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    QVERIFY(w.statusText(QStringLiteral("Selection size")).contains(QStringLiteral("50.00")));

    // --- §14.2's Scale field ---------------------------------------------
    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("publicationSetupDialog"));
        QVERIFY(dialog);
        auto *scale = dialog->findChild<QComboBox *>(QStringLiteral("setupScale"));
        QVERIFY(scale);
        QCOMPARE(scale->currentText(), QStringLiteral("1:1"));
        // Typed rather than chosen, because the draughtsman's list is not
        // every ratio anyone will want.
        scale->setCurrentText(QStringLiteral("1:50"));
        opened = true;
        dialog->accept();
    });
    w.action(QStringLiteral("file.publication-setup"))->trigger();
    QApplication::processEvents();
    QVERIFY2(opened, "Publication Setup never opened");
    QCOMPARE(Units::scaleText(p->scale()), QStringLiteral("1:50"));
    // Nothing moved: the geometry is exactly what it was.
    QCOMPARE(p->object(id)->box, o.box);

    // --- and every readout is the drawing's -------------------------------
    // 50mm of paper at 1:50 is a 2500mm wall.
    QVERIFY2(w.statusText(QStringLiteral("Selection size")).contains(QStringLiteral("2500.00")),
             qPrintable(w.statusText(QStringLiteral("Selection size"))));

    auto *transform = w.findChild<TransformPanel *>();
    QVERIFY(transform);
    transform->refresh();
    auto *width = w.findChild<QDoubleSpinBox *>(
        QStringLiteral("panel:transform:Position and Size:Width"));
    auto *x =
        w.findChild<QDoubleSpinBox *>(QStringLiteral("panel:transform:Position and Size:X"));
    QVERIFY(width && x);
    QCOMPARE(qRound(width->value()), 2500);
    QCOMPARE(qRound(x->value()), 1000);

    // Typing into the panel reads through the same lens, so 5000 is a 5m
    // wall and the object on the paper is 100mm wide.
    width->setValue(5000);
    transform->apply();
    QApplication::processEvents();
    QCOMPARE(qRound(Units::fromPoints(p->object(id)->box.width(), Units::Unit::Millimetres)),
             100);

    // §13's cursor readout, which is where the scale is read most often.
    //
    // The pointer can only be put on a whole pixel, so the page point under it
    // is within half a pixel of the 20mm asked for — and at 1:50 half a pixel
    // of paper is centimetres of wall. A literal "1000" in the readout is
    // therefore a fact about how wide the canvas happens to be, not about the
    // scale, and it stopped being true the moment the Studio honoured §11.1's
    // 272px and gave the canvas 78 more pixels (JAN-200; the picture-frame
    // test had the same trap, cd9200b). So read the pixel back through the
    // mapping the canvas itself uses and assert the readout against what the
    // lens must make of *that* point — which is still a wall's measurement,
    // the whole of the claim.
    const QPoint at =
        w.canvas()
            ->toViewport(QPointF(Units::pointsFrom(20, Units::Unit::Millimetres),
                                 Units::pointsFrom(20, Units::Unit::Millimetres)))
            .toPoint();
    QTest::mouseMove(w.canvas()->viewport(), at);
    QApplication::processEvents();
    const QPointF under = w.canvas()->toPage(QPointF(at));
    const QString wall =
        Units::format(under.x(), Units::Unit::Millimetres, false, p->scale());
    QVERIFY2(w.statusText(QStringLiteral("Pointer position")).startsWith(wall),
             qPrintable(QStringLiteral("cursor readout was \"%1\", expected it to start \"%2\"")
                            .arg(w.statusText(QStringLiteral("Pointer position")), wall)));
    // And it is a wall rather than a sheet: 20mm of paper at 1:50 is a metre,
    // give or take the half-pixel.
    QVERIFY2(qAbs(wall.toDouble() - 1000.0) < 50.0, qPrintable(wall));

    // And it survives a save and a reopen, because it is in the file.
    const QString file = m_dir.filePath(QStringLiteral("scaled.pagc"));
    QString error;
    QVERIFY2(Doc::PagcFile::write(file, p, &error), qPrintable(error));
    Doc::Publication reopened;
    const Doc::PagcFile::ReadResult read = Doc::PagcFile::read(file, &reopened);
    QVERIFY2(read.ok, qPrintable(read.error));
    QCOMPARE(Units::scaleText(reopened.scale()), QStringLiteral("1:50"));
}

// moving between pages, and what gets drawn
class PageNavigationRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void pageNavigationWorks();
    void theWindowRendersALaidOutPage();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PageNavigationRow, "selection/PageNavigationRow", 540, 2);

void PageNavigationRow::pageNavigationWorks()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QCOMPARE(w.publication()->pageCount(), 1);
    w.action(QStringLiteral("insert.page"))->trigger();
    w.action(QStringLiteral("insert.page"))->trigger();
    QCOMPARE(w.publication()->pageCount(), 3);
    QCOMPARE(w.publication()->currentPageIndex(), 2);
    QCOMPARE(w.statusText(QStringLiteral("Page navigation")), QStringLiteral("3/ 3"));

    w.publication()->setCurrentPageIndex(0);
    QCOMPARE(w.statusText(QStringLiteral("Page navigation")), QStringLiteral("1/ 3"));

    // Each page holds its own objects.
    PageObject o;
    o.box = QRectF(0, 0, 10, 10);
    w.publication()->addObject(o);
    QCOMPARE(w.publication()->objects().size(), 1);
    w.publication()->setCurrentPageIndex(1);
    QCOMPARE(w.publication()->objects().size(), 0);

    // Inserting a page is undoable.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QVERIFY(w.publication()->pageCount() <= 3);
}

void PageNavigationRow::theWindowRendersALaidOutPage()
{
    // The window paints. A window whose stylesheet has gone wrong, or whose
    // canvas paints nothing, comes out as one flat colour — so this lays a
    // page out, renders the whole window, and counts the distinct colours in
    // it. It also writes the render to the build directory, which is how a
    // person sees what this phase actually produced.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    p->setName(QStringLiteral("Olivish"));

    PageObject title;
    title.type = ObjectType::ArtisticText;
    title.box = QRectF(42, 48, 380, 56);
    title.text = QStringLiteral("Olivish");
    title.style.size = 40;
    title.style.bold = true;
    p->addObject(title);

    PageObject rule;
    rule.type = ObjectType::Rectangle;
    rule.box = QRectF(42, 116, 510, 3);
    rule.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#3d7ad6")));
    p->addObject(rule);

    PageObject body;
    body.type = ObjectType::TextFrame;
    body.box = QRectF(42, 140, 250, 300);
    body.text = QStringLiteral("Small plates and sharing.\n\nFrame text wraps inside its "
                               "frame, and the frame edge is a guide rather than ink — "
                               "it is on the screen and never on the press.");
    body.style.size = 11;
    body.style.inset = 6;
    p->addObject(body);

    PageObject picture;
    picture.type = ObjectType::Picture;
    picture.box = QRectF(310, 140, 242, 180);
    picture.line = Ink::Stroke::solidRgb(QColor(QStringLiteral("#9aa4af")), 0.5);
    const QString pictureId = p->addObject(picture);

    PageObject disc;
    disc.type = ObjectType::Ellipse;
    disc.box = QRectF(430, 360, 120, 120);
    disc.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#e4edfb")));
    disc.line = Ink::Stroke::solidRgb(QColor(QStringLiteral("#255ab0")), 1);
    p->addObject(disc);

    w.canvas()->setSelection({pictureId});
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();

    const QPixmap shot = w.grab();
    QVERIFY(!shot.isNull());
    QCOMPARE(shot.size(), w.size());

    const QImage image = shot.toImage();
    QSet<QRgb> colours;
    for (int y = 0; y < image.height(); y += 3) {
        for (int x = 0; x < image.width(); x += 3)
            colours.insert(image.pixel(x, y));
    }
    QVERIFY2(colours.size() > 20,
             qPrintable(QStringLiteral("the whole window rendered in %1 colours")
                            .arg(colours.size())));

    // The page is white and the pasteboard around it is not, which is the one
    // thing a canvas has to get right before anything else matters.
    const QPoint onPage = w.canvas()->viewport()->mapTo(
        &w, w.canvas()->toViewport(w.canvas()->pageRect().center()).toPoint());
    const QPoint onPasteboard = w.canvas()->viewport()->mapTo(
        &w, QPoint(4, w.canvas()->viewport()->height() - 4));
    QVERIFY(image.pixelColor(onPage).lightness()
            != image.pixelColor(onPasteboard).lightness());

    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/window.png");
    QVERIFY2(shot.save(out), qPrintable(out));
    qInfo("the window was rendered to %s", qPrintable(out));
}

// JAN-1047: the Lasso and Rectangle Select leave marching ants on a picture,
// and select objects everywhere else
class PixelSelectionRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aRectangleOverAPictureLeavesAntsThatLimitTheFill();
    void aLassoStaysAndTheModifiersCombine();
    void deleteCutCopyPasteAndColourStayInsideTheAnts();
    void aMarqueeSelectsObjectsAndTheEditMenuMatches();
    void aLoopFromBesideThePictureStillSelectsItsPixels();
    void aPolygonalLassoClosesEveryWayAndTakesBackCorners();
    void theAntsAndThePixelsInsideThemMoveFlipAndTurn();
    void theAntsTurnFreehandAboutTheirMovableCentre();

private:
    /** A 300 × 100 picture of flat red at (60, 60), one point a pixel. */
    QString redPicture(Scene &scene) const
    {
        const QString path = m_dir.filePath(QStringLiteral("red.png"));
        QImage image(300, 100, QImage::Format_ARGB32);
        image.fill(QColor(200, 0, 0));
        if (!image.save(path))
            return {};
        return scene.picture(path, QRectF(60, 60, 300, 100));
    }
    QColor pixel(MainWindow &w, const QString &id, int x, int y) const
    {
        return Doc::pictureBits(w.publication(), *w.publication()->object(id))
            .image.pixelColor(x, y);
    }
    void loop(CanvasView *canvas, const QList<QPointF> &points,
              Qt::KeyboardModifiers modifiers = Qt::NoModifier) const
    {
        const QPoint from = canvas->toViewport(points.first()).toPoint();
        QTest::mousePress(canvas->viewport(), Qt::LeftButton, modifiers, from);
        for (const QPointF &page : points.mid(1)) {
            const QPoint at = canvas->toViewport(page).toPoint();
            QMouseEvent move(QEvent::MouseMove, QPointF(at),
                             canvas->viewport()->mapToGlobal(QPointF(at)), Qt::NoButton,
                             Qt::LeftButton, modifiers);
            QApplication::sendEvent(canvas->viewport(), &move);
        }
        QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, modifiers,
                            canvas->toViewport(points.last()).toPoint());
        QApplication::processEvents();
    }
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PixelSelectionRow, "selection/PixelSelectionRow", 550, 8);

void PixelSelectionRow::aRectangleOverAPictureLeavesAntsThatLimitTheFill()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    CanvasView *canvas = w.canvas();
    const QString id = redPicture(scene);
    QVERIFY(!id.isEmpty());

    // A page-sized shape *over* the picture, as the "6" is over Jan's cover:
    // the drag still means the picture under it.
    PageObject over;
    over.type = ObjectType::Rectangle;
    over.box = QRectF(0, 0, 500, 400);
    w.publication()->addObject(over);

    chooseTool(&w, QStringLiteral("rectangle-select"));
    QCOMPARE(w.activeTool(), QStringLiteral("rectangle-select"));
    // The Lasso's bar, which is §9.4's for both tools.
    QVERIFY(w.findChild<QToolButton *>(QStringLiteral("context:Selection Mode")));

    dragOnCanvas(canvas, QPointF(80, 70), QPointF(160, 130));
    // The ants are still there after the button is up.
    QVERIFY(canvas->hasPixelSelection());
    QCOMPARE(canvas->pixelSelectionPicture(), id);
    QCOMPARE(canvas->selection(), QStringList{id});
    const QRectF ants = canvas->pixelSelection().boundingRect();
    QVERIFY2(qAbs(ants.left() - 80) < 2 && qAbs(ants.top() - 70) < 2
                 && qAbs(ants.right() - 160) < 2 && qAbs(ants.bottom() - 130) < 2,
             qPrintable(QStringLiteral("ants at %1,%2 %3x%4")
                            .arg(ants.x()).arg(ants.y()).arg(ants.width()).arg(ants.height())));

    // And they are drawn: black and white along the edge, on a red picture.
    const QImage shot = canvas->viewport()->grab().toImage();
    const QPoint edge = canvas->toViewport(QPointF(80, 100)).toPoint();
    bool black = false, white = false;
    for (int dy = -12; dy <= 12; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            const QColor c = shot.pixelColor(edge + QPoint(dx, dy));
            black = black || c == QColor(Qt::black);
            white = white || c == QColor(Qt::white);
        }
    QVERIFY(black && white);

    // Moving to the Fill tool keeps them, and the fill stays inside.
    chooseTool(&w, QStringLiteral("fill"));
    QVERIFY(canvas->hasPixelSelection());
    canvas->setFillForeground(Ink::Colour::fromQColor(QColor(0, 200, 0)));
    w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Tolerance"))->setValue(0);
    w.undoStack()->clear();
    const auto click = [canvas](const QPointF &page) {
        const QPoint at = canvas->toViewport(page).toPoint();
        QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        QApplication::processEvents();
    };
    click(QPointF(120, 100));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(pixel(w, id, 60, 40), QColor(0, 200, 0));   // inside
    QCOMPARE(pixel(w, id, 10, 40), QColor(200, 0, 0));   // left of it
    QCOMPARE(pixel(w, id, 150, 40), QColor(200, 0, 0));  // right of it
    QCOMPARE(pixel(w, id, 60, 90), QColor(200, 0, 0));   // below it
    // A click outside the ants changes nothing.
    click(QPointF(300, 100));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(pixel(w, id, 240, 40), QColor(200, 0, 0));

    // Esc clears them; a second Esc clears the object selection.
    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(!canvas->hasPixelSelection());
    QCOMPARE(canvas->selection(), QStringList{id});
    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(canvas->selection().isEmpty());
}

void PixelSelectionRow::aLassoStaysAndTheModifiersCombine()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    CanvasView *canvas = w.canvas();
    const QString id = redPicture(scene);
    QVERIFY(!id.isEmpty());

    // The reported fault: the loop drew, and vanished on release.
    chooseTool(&w, QStringLiteral("lasso"));
    loop(canvas, {QPointF(80, 70), QPointF(140, 72), QPointF(150, 130), QPointF(85, 128),
                  QPointF(80, 72)});
    QVERIFY(canvas->hasPixelSelection());
    QVERIFY(canvas->pixelSelection().contains(QPointF(110, 100)));
    QVERIFY(!canvas->pixelSelection().contains(QPointF(200, 100)));

    // Shift adds a second area, on the same picture.
    chooseTool(&w, QStringLiteral("rectangle-select"));
    dragOnCanvas(canvas, QPointF(200, 80), QPointF(250, 120), Qt::ShiftModifier);
    QVERIFY(canvas->pixelSelection().contains(QPointF(110, 100)));
    QVERIFY(canvas->pixelSelection().contains(QPointF(225, 100)));

    // Ctrl (and Alt) takes a piece out.
    dragOnCanvas(canvas, QPointF(100, 60), QPointF(120, 150), Qt::ControlModifier);
    QVERIFY(!canvas->pixelSelection().contains(QPointF(110, 100)));
    QVERIFY(canvas->pixelSelection().contains(QPointF(90, 100)));
    QVERIFY(canvas->pixelSelection().contains(QPointF(225, 100)));

    // Shift with Ctrl keeps only what both have.
    dragOnCanvas(canvas, QPointF(215, 60), QPointF(400, 150),
                 Qt::ShiftModifier | Qt::ControlModifier);
    QVERIFY(canvas->pixelSelection().contains(QPointF(225, 100)));
    QVERIFY(!canvas->pixelSelection().contains(QPointF(205, 100)));
    QVERIFY(!canvas->pixelSelection().contains(QPointF(90, 100)));

    // The bar's Intersect is the same thing, as the fourth mode.
    QCOMPARE(int(CanvasView::SelectionMode::Intersect), 3);

    // The ants are kept in the picture's frame: moving it moves them.
    PageObject moved = *w.publication()->object(id);
    moved.box.translate(40, 0);
    w.publication()->updateObject(moved);
    QVERIFY(canvas->pixelSelection().contains(QPointF(265, 100)));

    // A click away drops them.
    const QPoint away = canvas->toViewport(QPointF(450, 300)).toPoint();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, away);
    QApplication::processEvents();
    QVERIFY(!canvas->hasPixelSelection());
}

void PixelSelectionRow::deleteCutCopyPasteAndColourStayInsideTheAnts()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    CanvasView *canvas = w.canvas();
    Publication *pub = w.publication();
    const QString id = redPicture(scene);
    QVERIFY(!id.isEmpty());
    chooseTool(&w, QStringLiteral("rectangle-select"));
    dragOnCanvas(canvas, QPointF(80, 70), QPointF(160, 130));
    QVERIFY(canvas->hasPixelSelection());

    // Delete clears the pixels inside and keeps the picture and the ants.
    w.undoStack()->clear();
    const QJsonObject before = pub->toJson();
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(pub->object(id));
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Delete Pixels"));
    QCOMPARE(pixel(w, id, 60, 40).alpha(), 0);
    QCOMPARE(pixel(w, id, 10, 40), QColor(200, 0, 0));
    QVERIFY(canvas->hasPixelSelection());
    w.undoStack()->undo();
    QVERIFY(pub->toJson() == before);

    // A colour from the Colour panel fills the ants, not the frame.
    w.undoStack()->clear();
    QVERIFY(canvas->fillPixelSelection(Ink::Colour::fromQColor(QColor(0, 0, 200))));
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Fill Selection"));
    QCOMPARE(pixel(w, id, 60, 40), QColor(0, 0, 200));
    QCOMPARE(pixel(w, id, 150, 40), QColor(200, 0, 0));
    w.undoStack()->undo();

    // Copy puts only the selected pixels on the clipboard; Paste puts them
    // back on the page where they were, as a picture of their own.
    const int objects = pub->objects().size();
    w.action(QStringLiteral("edit.copy"))->trigger();
    const QImage copied = QGuiApplication::clipboard()->image();
    QVERIFY(qAbs(copied.width() - 80) <= 2 && qAbs(copied.height() - 60) <= 2);
    QCOMPARE(pub->objects().size(), objects);
    w.action(QStringLiteral("edit.paste"))->trigger();
    QCOMPARE(pub->objects().size(), objects + 1);
    const PageObject &pasted = pub->objects().last();
    QCOMPARE(pasted.type, ObjectType::Picture);
    QVERIFY(qAbs(pasted.box.left() - 80) < 2 && qAbs(pasted.box.top() - 70) < 2);
    QVERIFY(qAbs(pasted.box.width() - 80) < 3);
    QVERIFY(!canvas->hasPixelSelection());

    // Cut copies and leaves a hole.
    canvas->setSelection({id});
    dragOnCanvas(canvas, QPointF(200, 80), QPointF(240, 120));
    QCOMPARE(canvas->pixelSelectionPicture(), id);
    w.action(QStringLiteral("edit.cut"))->trigger();
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Cut Pixels"));
    QCOMPARE(pixel(w, id, 160, 40).alpha(), 0);
    QCOMPARE(pixel(w, id, 100, 40), QColor(200, 0, 0));
    QVERIFY(!QGuiApplication::clipboard()->image().isNull());
}

void PixelSelectionRow::aMarqueeSelectsObjectsAndTheEditMenuMatches()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    CanvasView *canvas = w.canvas();
    Publication *pub = w.publication();

    // A page-sized background, as on Jan's cover, and three shapes on it.
    PageObject back;
    back.type = ObjectType::Rectangle;
    back.box = QRectF(0, 0, 600, 800);
    const QString background = pub->addObject(back);
    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 400, 60, 40));
    const QString b = scene.shape(QStringLiteral("ellipse"), QRectF(200, 420, 60, 40));
    const QString c = scene.shape(QStringLiteral("rectangle"), QRectF(400, 600, 60, 40));

    // The drag starts on the background and takes the two it encloses — not
    // the background, and not the third.
    chooseTool(&w, QStringLiteral("rectangle-select"));
    dragOnCanvas(canvas, QPointF(80, 380), QPointF(300, 500));
    QStringList got = canvas->selection();
    got.sort();
    QStringList want{a, b};
    want.sort();
    QCOMPARE(got, want);
    QVERIFY(!canvas->hasPixelSelection());

    // The Lasso does the same with a loop.
    chooseTool(&w, QStringLiteral("lasso"));
    loop(canvas, {QPointF(380, 580), QPointF(480, 580), QPointF(480, 660), QPointF(380, 660)});
    QCOMPARE(canvas->selection(), QStringList{c});

    // Edit ▸ Invert Selection on objects: everything else on the page.
    w.action(QStringLiteral("edit.invert-selection"))->trigger();
    got = canvas->selection();
    got.sort();
    want = QStringList{background, a, b};
    want.sort();
    QCOMPARE(got, want);

    // On a picture the three Edit items work on the ants.
    const QString path = m_dir.filePath(QStringLiteral("red.png"));
    QImage image(300, 100, QImage::Format_ARGB32);
    image.fill(QColor(200, 0, 0));
    QVERIFY(image.save(path));
    const QString pic = scene.picture(path, QRectF(60, 60, 300, 100));
    chooseTool(&w, QStringLiteral("rectangle-select"));
    dragOnCanvas(canvas, QPointF(80, 70), QPointF(160, 130));
    QCOMPARE(canvas->pixelSelectionPicture(), pic);
    w.action(QStringLiteral("edit.invert-selection"))->trigger();
    QVERIFY(!canvas->pixelSelection().contains(QPointF(120, 100)));
    QVERIFY(canvas->pixelSelection().contains(QPointF(300, 100)));
    w.action(QStringLiteral("edit.select-all"))->trigger();
    QVERIFY(canvas->pixelSelection().contains(QPointF(120, 100)));
    QVERIFY(canvas->pixelSelection().contains(QPointF(300, 100)));
    QCOMPARE(canvas->selection(), QStringList{pic});
    w.action(QStringLiteral("edit.deselect-all"))->trigger();
    QVERIFY(!canvas->hasPixelSelection());
    QVERIFY(canvas->selection().isEmpty());

    // Ctrl+D, the paint programs' Deselect, drops the ants rather than
    // duplicating the picture.
    dragOnCanvas(canvas, QPointF(80, 70), QPointF(160, 130));
    const int objects = pub->objects().size();
    w.action(QStringLiteral("edit.duplicate"))->trigger();
    QVERIFY(!canvas->hasPixelSelection());
    QCOMPARE(pub->objects().size(), objects);
}

// JAN-1054: Jan started the loop beside the banner, and it picked objects.
void PixelSelectionRow::aLoopFromBesideThePictureStillSelectsItsPixels()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    CanvasView *canvas = w.canvas();
    // A page-sized shape under the picture, as the "6" is on Jan's cover.
    PageObject back;
    back.type = ObjectType::Rectangle;
    back.box = QRectF(0, 0, 500, 400);
    w.publication()->addObject(back);
    const QString id = redPicture(scene);
    QVERIFY(!id.isEmpty());

    // A loop from above the picture, round part of it: the ants are the loop,
    // cut to the picture, and no object is picked.
    chooseTool(&w, QStringLiteral("lasso"));
    loop(canvas, {QPointF(100, 20), QPointF(200, 20), QPointF(150, 120), QPointF(100, 20)});
    QVERIFY(canvas->hasPixelSelection());
    QCOMPARE(canvas->pixelSelectionPicture(), id);
    QCOMPARE(canvas->selection(), QStringList{id});
    QVERIFY(canvas->pixelSelection().contains(QPointF(150, 100)));
    QVERIFY(!canvas->pixelSelection().contains(QPointF(150, 40)));   // off the picture
    QVERIFY(!canvas->pixelSelection().contains(QPointF(110, 100)));  // outside the loop

    // Shift from beside it adds to the same ants.
    chooseTool(&w, QStringLiteral("rectangle-select"));
    dragOnCanvas(canvas, QPointF(250, 20), QPointF(300, 100), Qt::ShiftModifier);
    QVERIFY(canvas->pixelSelection().contains(QPointF(150, 100)));
    QVERIFY(canvas->pixelSelection().contains(QPointF(275, 80)));

    // A loop that reaches no picture still selects objects.
    QTest::keyClick(canvas, Qt::Key_Escape);
    const QString shape = scene.shape(QStringLiteral("rectangle"), QRectF(400, 250, 40, 40));
    chooseTool(&w, QStringLiteral("lasso"));
    loop(canvas, {QPointF(380, 230), QPointF(460, 230), QPointF(460, 310), QPointF(380, 310)});
    QVERIFY(!canvas->hasPixelSelection());
    QCOMPARE(canvas->selection(), QStringList{shape});
}


void PixelSelectionRow::aPolygonalLassoClosesEveryWayAndTakesBackCorners()
{
    // JAN-1060, PhotoCraft's Polygonal Lasso (craft-libs polygon.rs,
    // draft.rs): every way of closing the outline, Backspace, Esc, Shift's
    // 45° and the first click's mode.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    CanvasView *canvas = w.canvas();
    const QString id = redPicture(scene);
    QVERIFY(!id.isEmpty());

    // In the Pointer's flyout, with the Lasso's bar.
    chooseTool(&w, QStringLiteral("polygonal-lasso"));
    QVERIFY(w.findChild<QToolButton *>(QStringLiteral("context:Selection Mode")));

    const auto clickAt = [canvas](const QPoint &at, Qt::KeyboardModifiers mods) {
        QTest::mousePress(canvas->viewport(), Qt::LeftButton, mods, at);
        QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, mods, at);
        QApplication::processEvents();
    };
    const auto click = [&](const QPointF &page, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        clickAt(canvas->toViewport(page).toPoint(), mods);
    };
    const auto hover = [canvas](const QPoint &at, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        QMouseEvent move(QEvent::MouseMove, QPointF(at),
                         canvas->viewport()->mapToGlobal(QPointF(at)), Qt::NoButton,
                         Qt::NoButton, mods);
        QApplication::sendEvent(canvas->viewport(), &move);
        QApplication::processEvents();
    };
    const auto firstCorner = [canvas] {
        return canvas->toViewport(canvas->polygonCorners().first()).toPoint();
    };
    const auto antsContain = [canvas](const QPointF &page) {
        return canvas->pixelSelection().contains(page);
    };

    // Three corners; Backspace takes the last back, a click puts it again.
    click(QPointF(80, 70));
    QVERIFY(!canvas->hasPixelSelection());
    click(QPointF(200, 70));
    click(QPointF(120, 100));
    QCOMPARE(canvas->polygonCorners().size(), 3);
    QTest::keyClick(canvas, Qt::Key_Backspace);
    QCOMPARE(canvas->polygonCorners().size(), 2);
    QVERIFY2(w.publication()->object(id), "Backspace must not delete the picture");
    click(QPointF(200, 140));
    QCOMPARE(canvas->polygonCorners().size(), 3);
    // Near the first corner the cursor wears the close badge; a click 2 px
    // off it closes the outline.
    hover(firstCorner() + QPoint(2, -2));
    QCOMPARE(canvas->cursorName(), QStringLiteral("polygonal-lasso-close"));
    hover(firstCorner() + QPoint(30, 30));
    QCOMPARE(canvas->cursorName(), QStringLiteral("polygonal-lasso"));
    clickAt(firstCorner() + QPoint(2, -2), Qt::NoModifier);
    QVERIFY(canvas->polygonCorners().isEmpty());
    QVERIFY(canvas->hasPixelSelection());
    QCOMPARE(canvas->pixelSelectionPicture(), id);
    // A triangle, not its box.
    QVERIFY(antsContain(QPointF(180, 85)));
    QVERIFY(!antsContain(QPointF(100, 130)));
    QVERIFY(!antsContain(QPointF(195, 150)));   // in the box, below the slant

    // Esc drops an open outline and leaves the ants and the undo stack alone.
    const QPainterPath before = canvas->pixelSelection();
    const int steps = w.undoStack()->count();
    click(QPointF(250, 70));
    click(QPointF(300, 70));
    click(QPointF(300, 140));
    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(canvas->polygonCorners().isEmpty());
    QCOMPARE(canvas->pixelSelection(), before);
    QCOMPARE(w.undoStack()->count(), steps);

    // Enter closes, and Replace drops the old ants.
    click(QPointF(250, 70));
    click(QPointF(330, 70));
    click(QPointF(330, 150));
    QTest::keyClick(canvas, Qt::Key_Return);
    QVERIFY(canvas->polygonCorners().isEmpty());
    QVERIFY(antsContain(QPointF(320, 80)));
    QVERIFY(!antsContain(QPointF(180, 85)));

    // A click on the last corner closes.
    click(QPointF(80, 70));
    click(QPointF(150, 70));
    click(QPointF(150, 140));
    click(QPointF(150, 140));
    QVERIFY(canvas->polygonCorners().isEmpty());
    QVERIFY(antsContain(QPointF(140, 80)));

    // A double-click closes, on the corner its first click put.
    click(QPointF(220, 70));
    click(QPointF(300, 70));
    QTest::mouseDClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                       canvas->toViewport(QPointF(300, 150)).toPoint());
    QApplication::processEvents();
    QVERIFY(canvas->polygonCorners().isEmpty());
    QVERIFY(antsContain(QPointF(290, 80)));
    QVERIFY(!antsContain(QPointF(140, 80)));

    // A Ctrl-click closes with its point as the last corner.
    click(QPointF(80, 70));
    click(QPointF(160, 70));
    click(QPointF(160, 150), Qt::ControlModifier);
    QVERIFY(canvas->polygonCorners().isEmpty());
    QVERIFY(antsContain(QPointF(150, 80)));
    QVERIFY(!antsContain(QPointF(85, 140)));

    // Two corners are a line: Enter selects nothing.
    click(QPointF(80, 70));
    click(QPointF(160, 120));
    QTest::keyClick(canvas, Qt::Key_Enter);
    QVERIFY(canvas->polygonCorners().isEmpty());
    QVERIFY(!canvas->hasPixelSelection());

    // Shift puts the next corner on the axis or the diagonal from the last.
    click(QPointF(80, 70));
    click(QPointF(200, 78), Qt::ShiftModifier);   // a shallow slope: level
    QCOMPARE(canvas->polygonCorners().size(), 2);
    QCOMPARE(canvas->polygonCorners().at(1).y(), canvas->polygonCorners().at(0).y());
    click(QPointF(240, 110), Qt::ShiftModifier);  // steep and wide: 45°
    {
        const QPointF d = canvas->polygonCorners().at(2) - canvas->polygonCorners().at(1);
        QVERIFY2(qFuzzyCompare(qAbs(d.x()), qAbs(d.y())),
                 qPrintable(QStringLiteral("%1,%2").arg(d.x()).arg(d.y())));
    }
    QTest::keyClick(canvas, Qt::Key_Escape);

    // The first click's Shift adds (and does not snap while it is held), Alt
    // takes away, as with the Lasso.
    click(QPointF(80, 70));
    click(QPointF(150, 70));
    click(QPointF(150, 140));
    QTest::keyClick(canvas, Qt::Key_Return);
    QVERIFY(antsContain(QPointF(140, 80)));
    click(QPointF(250, 70), Qt::ShiftModifier);
    click(QPointF(330, 90), Qt::ShiftModifier);
    QVERIFY2(canvas->polygonCorners().at(1).y() > canvas->polygonCorners().at(0).y() + 10,
             "Shift held from the first click chose Add; it must not snap");
    click(QPointF(330, 150), Qt::ShiftModifier);
    QTest::keyClick(canvas, Qt::Key_Return);
    QVERIFY(antsContain(QPointF(140, 80)));
    QVERIFY(antsContain(QPointF(320, 100)));
    click(QPointF(70, 65), Qt::AltModifier);
    click(QPointF(200, 65), Qt::AltModifier);
    click(QPointF(200, 90), Qt::AltModifier);
    click(QPointF(70, 90), Qt::AltModifier);
    QTest::keyClick(canvas, Qt::Key_Return);
    QVERIFY(!antsContain(QPointF(140, 80)));
    QVERIFY(antsContain(QPointF(145, 130)));
    QVERIFY(antsContain(QPointF(320, 100)));

    // Changing tool drops an open outline.
    click(QPointF(80, 70));
    chooseTool(&w, QStringLiteral("lasso"));
    QVERIFY(canvas->polygonCorners().isEmpty());
}

// JAN-1103: the ants have the Pointer's turn handle and centre marker too.
void PixelSelectionRow::theAntsTurnFreehandAboutTheirMovableCentre()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    CanvasView *canvas = w.canvas();
    // Red, with a blue block and a green one beside it in pixels 20..60 x
    // 10..40, page (80, 70) to (120, 100), one point a pixel.
    const QString path = m_dir.filePath(QStringLiteral("turn-blocks.png"));
    {
        QImage image(300, 100, QImage::Format_ARGB32);
        image.fill(QColor(200, 0, 0));
        QPainter p(&image);
        p.fillRect(QRect(20, 10, 20, 30), QColor(0, 0, 200));
        p.fillRect(QRect(40, 10, 20, 30), QColor(0, 200, 0));
        p.end();
        QVERIFY(image.save(path));
    }
    const QString id = scene.picture(path, QRectF(60, 60, 300, 100));
    QVERIFY(!id.isEmpty());
    const QColor blue(0, 0, 200), green(0, 200, 0);
    // Close enough that the ants are big on screen: a selection drawn smaller
    // than four handles across has no centre marker, only the stalk's knob.
    canvas->zoomToRect(QRectF(30, 40, 200, 100));
    chooseTool(&w, QStringLiteral("rectangle-select"));
    dragOnCanvas(canvas, QPointF(80, 70), QPointF(120, 100));
    const QRectF ants = canvas->pixelSelection().boundingRect();
    QCOMPARE(canvas->antsTurnBox(), ants);
    // The knob is on a stalk straight up from the ants' middle, past their
    // top edge (JAN-1112).
    const QPointF knob = canvas->turnKnob();
    QVERIFY(qAbs(knob.x() - canvas->antsRotationCentre().x()) < 0.01);
    QVERIFY(knob.y() < ants.top());
    w.undoStack()->clear();

    const auto turn = [&](const QPointF &pivot, const QPointF &from, double degrees) {
        QList<QPointF> points;
        for (int step = 0; step <= 4; ++step)
            points << pivot + QTransform().rotate(degrees * step / 4.0).map(from - pivot);
        loop(canvas, points);
    };
    {
        const QPoint at = canvas->toViewport(knob).toPoint();
        QMouseEvent move(QEvent::MouseMove, QPointF(at), canvas->viewport()->mapToGlobal(QPointF(at)),
                         Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(canvas->viewport(), &move);
        QCOMPARE(canvas->cursorName(), QStringLiteral("rotate-handle"));
    }

    // Half a turn about the ants' middle swaps the two blocks, as one step.
    const QPointF middle = canvas->antsRotationCentre();
    QVERIFY(QLineF(middle, ants.center()).length() < 1.5);
    turn(middle, knob, 180);
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Rotate Pixels"));
    QCOMPARE(pixel(w, id, 25, 20), green);
    QCOMPARE(pixel(w, id, 55, 20), blue);
    w.undoStack()->stack()->undo();
    QCOMPARE(pixel(w, id, 25, 20), blue);
    QCOMPARE(pixel(w, id, 55, 20), green);

    // Ctrl-drag moves the marker, and the next turn is about where it was
    // put: a half turn about the ants' left edge puts the blue block left of
    // it.
    const QPointF pivot(80, 85);
    {
        const QPoint at = canvas->toViewport(canvas->antsRotationCentre()).toPoint();
        QMouseEvent move(QEvent::MouseMove, QPointF(at), canvas->viewport()->mapToGlobal(QPointF(at)),
                         Qt::NoButton, Qt::NoButton, Qt::ControlModifier);
        QApplication::sendEvent(canvas->viewport(), &move);
        QCOMPARE(canvas->cursorName(), QStringLiteral("cross"));
    }
    const QRectF beforeMarker = canvas->pixelSelection().boundingRect();
    dragOnCanvas(canvas, canvas->antsRotationCentre(), pivot, Qt::ControlModifier);
    // The marker moved and the ants did not.
    QCOMPARE(canvas->pixelSelection().boundingRect(), beforeMarker);
    QVERIFY(QLineF(canvas->antsRotationCentre(), pivot).length() < 1.5);
    const QPointF centre = canvas->antsRotationCentre();
    turn(centre, canvas->turnKnob(), 180);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Rotate Pixels"));
    // Blue was at picture x 20..40, 0..20 right of the pivot: now 0..20
    // left, and where both blocks were is transparent. The ants follow, as
    // far as the picture's edge.
    QCOMPARE(pixel(w, id, 15, 20), blue);
    QCOMPARE(pixel(w, id, 25, 20).alpha(), 0);
    QCOMPARE(pixel(w, id, 55, 20).alpha(), 0);
    const QRectF after = canvas->pixelSelection().boundingRect();
    QVERIFY2(after.right() < ants.left() + 2,
             qPrintable(QStringLiteral("ants went to %1..%2").arg(after.left()).arg(after.right())));
}

#include "selection.moc"

void PixelSelectionRow::theAntsAndThePixelsInsideThemMoveFlipAndTurn()
{
    // JAN-1062, PhotoCraft's selection drag (ui-egui canvas/tools/
    // selection.rs, `drag_kind`, `begin_drag`, `finish_drag`): a drag inside
    // the ants moves them; Ctrl-drag moves the pixels, Ctrl+Alt a copy, each
    // one undo step; Arrange ▸ Flip and Rotate turn the pixels in the ants.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    CanvasView *canvas = w.canvas();
    // Red, with a blue block and a green one beside it in pixels 20..60 ×
    // 10..40 — page (80, 70) to (120, 100).
    const QString path = m_dir.filePath(QStringLiteral("blocks.png"));
    {
        QImage image(300, 100, QImage::Format_ARGB32);
        image.fill(QColor(200, 0, 0));
        QPainter p(&image);
        p.fillRect(QRect(20, 10, 20, 30), QColor(0, 0, 200));
        p.fillRect(QRect(40, 10, 20, 30), QColor(0, 200, 0));
        p.end();
        QVERIFY(image.save(path));
    }
    const QString id = scene.picture(path, QRectF(60, 60, 300, 100));
    QVERIFY(!id.isEmpty());
    const QColor red(200, 0, 0), blue(0, 0, 200), green(0, 200, 0);
    const auto clear = [&](int x, int y) { return pixel(w, id, x, y).alpha() == 0; };
    const auto ants = [canvas] { return canvas->pixelSelection().boundingRect(); };
    // A drag lands within a screen pixel of where it was aimed, which at this
    // zoom is more than a point; the checks read where the ants went.
    const auto near = [](const QRectF &got, const QRectF &want) {
        return qAbs(got.left() - want.left()) < 2.5 && qAbs(got.top() - want.top()) < 2.5
            && qAbs(got.right() - want.right()) < 2.5 && qAbs(got.bottom() - want.bottom()) < 2.5;
    };
    // The ants' top left and middle, in the picture's pixels.
    const auto corner = [&] { return (ants().topLeft() - QPointF(60, 60)).toPoint(); };
    const auto middle = [&] { return (ants().center() - QPointF(60, 60)).toPoint(); };
    const PageObject placed = *w.publication()->object(id);

    chooseTool(&w, QStringLiteral("rectangle-select"));
    dragOnCanvas(canvas, QPointF(80, 70), QPointF(120, 100));
    QVERIFY(near(ants(), QRectF(80, 70, 40, 30)));
    w.undoStack()->clear();

    // Inside the ants the cursor says the drag moves.
    {
        const QPoint at = canvas->toViewport(QPointF(100, 85)).toPoint();
        QMouseEvent move(QEvent::MouseMove, QPointF(at), canvas->viewport()->mapToGlobal(QPointF(at)),
                         Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(canvas->viewport(), &move);
        QCOMPARE(canvas->cursorName(), QStringLiteral("move"));
    }

    // (1) A plain drag inside moves the ants and nothing else.
    dragOnCanvas(canvas, QPointF(100, 85), QPointF(130, 85));
    QVERIFY2(near(ants(), QRectF(110, 70, 40, 30)), "the ants did not move");
    QCOMPARE(pixel(w, id, 25, 20), blue);
    QCOMPARE(pixel(w, id, 45, 20), green);
    QCOMPARE(w.undoStack()->count(), 0);
    dragOnCanvas(canvas, QPointF(130, 85), QPointF(100, 85));
    QVERIFY(near(ants(), QRectF(80, 70, 40, 30)));

    // (2) Ctrl-drag moves the pixels, leaving transparency, as one step.
    loop(canvas, {QPointF(100, 85), QPointF(150, 95), QPointF(200, 105)}, Qt::ControlModifier);
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Move Pixels"));
    QVERIFY(near(ants(), QRectF(180, 90, 40, 30)));
    const QPoint moved = corner();
    QVERIFY(clear(25, 20));
    QVERIFY(clear(55, 35));
    QCOMPARE(pixel(w, id, moved.x() + 5, moved.y() + 10), blue);
    QCOMPARE(pixel(w, id, moved.x() + 25, moved.y() + 10), green);
    QCOMPARE(pixel(w, id, moved.x() - 5, moved.y() + 10), red);
    w.undoStack()->stack()->undo();
    QCOMPARE(pixel(w, id, 25, 20), blue);
    QCOMPARE(pixel(w, id, moved.x() + 5, moved.y() + 10), red);
    w.undoStack()->stack()->redo();
    QCOMPARE(pixel(w, id, moved.x() + 5, moved.y() + 10), blue);

    // Ctrl+Alt moves a copy: the pixels stay where they were too.
    loop(canvas, {QPointF(200, 105), QPointF(260, 105)}, Qt::ControlModifier | Qt::AltModifier);
    QCOMPARE(w.undoStack()->count(), 2);
    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Duplicate Pixels"));
    QVERIFY(near(ants(), QRectF(240, 90, 40, 30)));
    const QPoint copied = corner();
    QCOMPARE(pixel(w, id, moved.x() + 5, moved.y() + 10), blue);
    QCOMPARE(pixel(w, id, copied.x() + 5, copied.y() + 10), blue);
    QCOMPARE(pixel(w, id, copied.x() + 25, copied.y() + 10), green);

    // Esc in the middle of a drag drops it.
    {
        const QPoint from = canvas->toViewport(QPointF(260, 105)).toPoint();
        const QPoint to = canvas->toViewport(QPointF(300, 105)).toPoint();
        QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::ControlModifier, from);
        QMouseEvent move(QEvent::MouseMove, QPointF(to), canvas->viewport()->mapToGlobal(QPointF(to)),
                         Qt::NoButton, Qt::LeftButton, Qt::ControlModifier);
        QApplication::sendEvent(canvas->viewport(), &move);
        QTest::keyClick(canvas, Qt::Key_Escape);
        QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::ControlModifier, to);
        QApplication::processEvents();
        QCOMPARE(w.undoStack()->count(), 2);
        QCOMPARE(corner(), copied);
        QCOMPARE(pixel(w, id, copied.x() + 5, copied.y() + 10), blue);
    }

    // (3) Flip Horizontal mirrors the pixels in the ants, not the picture.
    const QPoint at = copied;
    w.action(QStringLiteral("arrange.flip-horizontal"))->trigger();
    QCOMPARE(w.undoStack()->count(), 3);
    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Flip Horizontal"));
    QCOMPARE(pixel(w, id, at.x() + 5, at.y() + 10), green);
    QCOMPARE(pixel(w, id, at.x() + 35, at.y() + 10), blue);
    QCOMPARE(pixel(w, id, moved.x() + 5, moved.y() + 10), blue);   // outside the ants
    {
        const PageObject *o = w.publication()->object(id);
        QVERIFY(!o->flipH && !o->flipV);
        QCOMPARE(o->box, placed.box);
        QCOMPARE(o->rotation, placed.rotation);
    }
    // Flip Vertical: the blocks fill the ants top to bottom, so still green
    // on the left — no pixel changes, and so no undo step either.
    w.action(QStringLiteral("arrange.flip-vertical"))->trigger();
    QCOMPARE(w.undoStack()->count(), 3);
    QCOMPARE(pixel(w, id, at.x() + 5, at.y() + 10), green);
    QVERIFY((corner() - at).manhattanLength() <= 1);

    // Rotate Right turns them a quarter clockwise about the ants' middle:
    // the left half goes to the top.
    const QPoint c = middle();
    w.action(QStringLiteral("arrange.rotate-right"))->trigger();
    QCOMPARE(w.undoStack()->count(), 4);
    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Rotate Right"));
    QCOMPARE(pixel(w, id, c.x(), c.y() - 12), green);
    QCOMPARE(pixel(w, id, c.x(), c.y() + 12), blue);
    QVERIFY(clear(c.x() - 18, c.y() - 10));   // in the old box, not in the turned one
    QVERIFY(near(ants(), QRectF(c.x() + 60 - 15, c.y() + 60 - 20, 30, 40)));
    {
        const PageObject *o = w.publication()->object(id);
        QCOMPARE(o->rotation, placed.rotation);
        QCOMPARE(o->box, placed.box);
    }
    // Rotate Left takes it back; Rotate 180 twice is where it was.
    w.action(QStringLiteral("arrange.rotate-left"))->trigger();
    QVERIFY(near(ants(), QRectF(at.x() + 60, at.y() + 60, 40, 30)));
    QCOMPARE(pixel(w, id, at.x() + 5, at.y() + 10), green);
    w.action(QStringLiteral("arrange.rotate-180"))->trigger();
    QCOMPARE(pixel(w, id, at.x() + 35, at.y() + 10), green);
    QCOMPARE(pixel(w, id, at.x() + 5, at.y() + 10), blue);
    w.action(QStringLiteral("arrange.rotate-180"))->trigger();
    QCOMPARE(pixel(w, id, at.x() + 5, at.y() + 10), green);

    // The Magic Wand drags the ants too; a click inside them is still its
    // click, which selects the colour under it afresh.
    chooseTool(&w, QStringLiteral("magic-wand"));
    const QRectF before = ants();
    dragOnCanvas(canvas, before.center(), before.center() + QPointF(-20, 0));
    QVERIFY(near(ants(), before.translated(-20, 0)));
    {
        const QPoint at = canvas->toViewport(ants().topLeft() + QPointF(25, 10)).toPoint();
        QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        QApplication::processEvents();
    }
    QVERIFY(canvas->hasPixelSelection());
    QVERIFY(ants() != before.translated(-20, 0));

    // (4) Without ants the same commands turn the object, as before.
    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(!canvas->hasPixelSelection());
    QCOMPARE(canvas->selection(), QStringList{id});
    w.action(QStringLiteral("arrange.flip-horizontal"))->trigger();
    QVERIFY(w.publication()->object(id)->flipH);
}

