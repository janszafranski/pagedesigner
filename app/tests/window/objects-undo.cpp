// P4: the undo history and its census
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"

// the Undo History panel
class UndoHistoryRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theUndoHistoryListsEveryNamedStep();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(UndoHistoryRow, "objects-undo/UndoHistoryRow", 1010, 1);

void UndoHistoryRow::theUndoHistoryListsEveryNamedStep()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 100, 100));
    w.canvas()->setSelection({id});
    w.action(QStringLiteral("arrange.rotate-right"))->trigger();
    w.action(QStringLiteral("arrange.flip-horizontal"))->trigger();
    QCOMPARE(w.undoStack()->count(), 2);
    // Each entry is named, which is what makes the history worth showing.
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Flip Horizontal"));

    // The dialog is modal, so it is closed from a timer the way a person
    // would close it.
    QTimer::singleShot(0, &w, [&w] {
        auto *dialog = w.findChild<QDialog *>(QStringLiteral("undoHistoryDialog"));
        QVERIFY(dialog);
        auto *list = dialog->findChild<QUndoView *>(QStringLiteral("undoHistoryList"));
        QVERIFY(list);
        QVERIFY(list->model());
        // Two changes plus the "<empty>" row the view puts at the top.
        QCOMPARE(list->model()->rowCount(), 3);
        dialog->accept();
    });
    w.action(QStringLiteral("edit.undo-history"))->trigger();
    QVERIFY(!w.findChild<QDialog *>(QStringLiteral("undoHistoryDialog")));
}

// one entry per operation, counted
class UndoCensusRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theUndoCensusCoversEveryObjectOperation();
    void everyCanvasGestureIsOneUndoEntry();
    void theModalObjectDialogsAreOneUndoEntryEach();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(UndoCensusRow, "objects-undo/UndoCensusRow", 1020, 3);

void UndoCensusRow::theUndoCensusCoversEveryObjectOperation()
{
    // The census: every object operation the window has, performed on the
    // running window, each one asserted to push exactly one undo entry whose
    // undo restores the publication **byte for byte** and whose redo puts it
    // back the same way.
    //
    // The list is not hand-maintained. It is checked against the actions the
    // window reports as live, so an operation that is added without a census
    // case fails this test — which is what "no operation is missing from the
    // stack" has to mean to be worth asserting.
    enum Setup {
        TwoShapes,   //!< two Smart Shapes, both selected
        ThreeShapes, //!< three, unevenly spaced — a distribution needs a middle
        OneShape,    //!< one Smart Shape
        AGroup,      //!< two shapes grouped, the group selected
        ACombined,   //!< one curve of two subpaths
        Locked,      //!< one locked shape
        Copied,      //!< one shape, already on the clipboard
        Ants,        //!< a picture with marching ants on part of it
    };
    struct Case
    {
        const char *id;
        Setup setup;
    };
    static const Case cases[] = {
        {"arrange.bring-to-front", TwoShapes},
        {"arrange.forward-one", TwoShapes},
        {"arrange.back-one", TwoShapes},
        {"arrange.send-to-back", TwoShapes},
        {"arrange.align.left-edges", TwoShapes},
        {"arrange.align.centres-horizontally", TwoShapes},
        {"arrange.align.right-edges", TwoShapes},
        {"arrange.align.top-edges", TwoShapes},
        {"arrange.align.middles-vertically", TwoShapes},
        {"arrange.align.bottom-edges", TwoShapes},
        {"arrange.align.centre-on-page", TwoShapes},
        {"arrange.distribute.space-evenly-across", ThreeShapes},
        {"arrange.distribute.space-evenly-down", ThreeShapes},
        {"arrange.tidy-up", ThreeShapes},
        {"arrange.group", TwoShapes},
        {"arrange.ungroup", AGroup},
        {"arrange.lock-object", OneShape},
        {"arrange.lock-position", OneShape},
        {"arrange.unlock-all", Locked},
        {"arrange.rotate-left", OneShape},
        {"arrange.rotate-right", OneShape},
        {"arrange.rotate-180", OneShape},
        {"arrange.flip-horizontal", TwoShapes},
        {"arrange.flip-vertical", TwoShapes},
        {"arrange.convert-to-curves", OneShape},
        {"arrange.combine-curves", TwoShapes},
        {"arrange.join-outlines.add", TwoShapes},
        {"arrange.join-outlines.subtract", TwoShapes},
        {"arrange.join-outlines.intersect", TwoShapes},
        {"arrange.join-outlines.exclude", TwoShapes},
        {"arrange.crop-to-shape", TwoShapes},
        {"arrange.split", ACombined},
        {"arrange.crop-to-selection", Ants},
        {"edit.duplicate", OneShape},
        {"edit.delete", OneShape},
        {"edit.cut", OneShape},
        {"edit.paste", Copied},
    };

    // The commands that are deliberately *not* in the census, each with the
    // reason. A command may only be here because it does not change the
    // document or because it cannot be driven without a modal window.
    static const char *const kNotDocumentChanges[] = {
        "arrange.align-and-distribute", // shows the Align panel
        "arrange.enter-group",          // changes the selection
        "arrange.leave-group",          // changes the selection
        "edit.select.objects-on-page",  // changes the selection
        "edit.select.objects-on-layer", //      "
        "edit.select.within-group",     //      "
        "edit.select.next-object",      //      "
        "edit.select.previous-object",  //      "
        "edit.select.grow",             // changes the pixel selection (JAN-1063)
        "edit.select.similar",          //      "
        "edit.select.reselect",         //      "
        "edit.copy",                   // puts the selection on the clipboard
    };
    // The commands this loop cannot drive, because it triggers an action and
    // reads the document straight back and a window waiting on exec() never
    // returns from that. The two that change the document are proven to the
    // same bar by theModalObjectDialogsAreOneUndoEntryEach instead; they are
    // asserted live at the end of this test so neither can quietly disappear.
    static const char *const kModal[] = {
        "edit.replicate",                            // §14.31, driven there
        "arrange.rotate-and-shear",                  // §14.32, driven there
        "arrange.move-repeated-objects-to-master-page", // P2's own dialog
        "edit.undo-history",                            // shows the history
    };

    int ran = 0;
    for (const Case &one : cases) {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString id = QLatin1String(one.id);
        QAction *action = w.action(id);
        QVERIFY2(action, qPrintable(id));
        QVERIFY2(w.isImplemented(id), qPrintable(QStringLiteral("%1 is not wired").arg(id)));

        QStringList selection;
        switch (one.setup) {
        case TwoShapes:
            // A shape below and another above, so that the four order
            // commands all have somewhere to move the selection to.
            scene.shape(QStringLiteral("rectangle"), QRectF(40, 40, 60, 60));
            selection << scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 150, 120));
            selection << scene.shape(QStringLiteral("ellipse"), QRectF(180, 160, 150, 120));
            scene.shape(QStringLiteral("rectangle"), QRectF(420, 420, 60, 60));
            break;
        case ThreeShapes:
            // Unevenly spaced on both axes: the outermost two of a
            // distribution stay where they are, so with only two there is
            // nothing between them to even out.
            selection << scene.shape(QStringLiteral("rectangle"), QRectF(60, 60, 60, 40));
            selection << scene.shape(QStringLiteral("rectangle"), QRectF(200, 300, 60, 40));
            selection << scene.shape(QStringLiteral("rectangle"), QRectF(460, 420, 60, 40));
            break;
        case OneShape:
            selection << scene.shape(QStringLiteral("star-5"), QRectF(100, 100, 150, 120));
            break;
        case AGroup: {
            const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 80, 80));
            const QString b = scene.shape(QStringLiteral("ellipse"), QRectF(220, 100, 80, 80));
            w.publication()->groupObjects({a, b});
            selection << a << b;
            break;
        }
        case ACombined: {
            const QString a = scene.shape(QStringLiteral("ellipse"), QRectF(100, 100, 80, 80));
            const QString b = scene.shape(QStringLiteral("ellipse"), QRectF(260, 100, 80, 80));
            selection << w.publication()->combineCurves({a, b});
            break;
        }
        case Locked:
            selection << scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 80, 80));
            w.publication()->setObjectsLocked(selection, true);
            break;
        case Copied:
            selection << scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 80, 80));
            w.canvas()->setSelection(selection);
            w.action(QStringLiteral("edit.copy"))->trigger();
            break;
        case Ants: {
            const QString picture = scene.picture(testPicture(QStringLiteral("census.png")),
                                                  QRectF(100, 100, 200, 100));
            selection << picture;
            QPainterPath part;
            part.addRect(QRectF(140, 120, 60, 40));
            w.canvas()->selectPixels(picture, part, CanvasView::SelectionMode::Replace);
            break;
        }
        }
        w.canvas()->setSelection(selection);
        w.undoStack()->clear();

        const QJsonObject before = w.publication()->toJson();
        // A checkable action toggles itself when it is triggered, so it is
        // not set first: that would turn it on and then straight back off.
        action->trigger();
        QApplication::processEvents();

        const QJsonObject after = w.publication()->toJson();
        QVERIFY2(after != before,
                 qPrintable(QStringLiteral("%1 changed nothing").arg(id)));
        QVERIFY2(w.undoStack()->count() == 1,
                 qPrintable(QStringLiteral("%1 pushed %2 undo entries, not one")
                                .arg(id)
                                .arg(w.undoStack()->count())));
        QVERIFY2(!w.undoStack()->undoText().isEmpty(),
                 qPrintable(QStringLiteral("%1 pushed an unnamed entry").arg(id)));

        w.undoStack()->undo();
        QVERIFY2(w.publication()->toJson() == before,
                 qPrintable(QStringLiteral("undoing %1 did not restore the publication")
                                .arg(id)));
        w.undoStack()->redo();
        QVERIFY2(w.publication()->toJson() == after,
                 qPrintable(QStringLiteral("redoing %1 did not reapply it").arg(id)));
        ++ran;
    }
    QCOMPARE(ran, int(std::size(cases)));

    // Zero gaps: every live Arrange or object-editing action is either in the
    // census or declared above with its reason.
    MainWindow probe;
    probe.resize(1200, 900);
    probe.show();
    QStringList missing;
    for (const QString &id : probe.actionIds()) {
        static const QStringList kEditCommands = {
            QStringLiteral("edit.duplicate"),    QStringLiteral("edit.replicate"),
            QStringLiteral("edit.delete"),       QStringLiteral("edit.cut"),
            QStringLiteral("edit.copy"),         QStringLiteral("edit.paste"),
            QStringLiteral("edit.undo-history"),
        };
        const bool isObjectCommand = id.startsWith(QLatin1String("arrange."))
            || kEditCommands.contains(id) || id.startsWith(QLatin1String("edit.select."));
        if (!isObjectCommand || !probe.isImplemented(id))
            continue;
        bool covered = false;
        for (const Case &one : cases)
            covered = covered || QLatin1String(one.id) == id;
        for (const char *const excluded : kNotDocumentChanges)
            covered = covered || QLatin1String(excluded) == id;
        for (const char *const excluded : kModal)
            covered = covered || QLatin1String(excluded) == id;
        if (!covered)
            missing.append(id);
    }
    QVERIFY2(missing.isEmpty(),
             qPrintable(QStringLiteral("not in the undo census: %1")
                            .arg(missing.join(QStringLiteral(", ")))));

    // And the two modal ones are there and live, so the census knows about
    // them even though it cannot drive a modal window.
    for (const char *const id : kModal) {
        QVERIFY2(probe.action(QLatin1String(id)), id);
        QVERIFY2(probe.isImplemented(QLatin1String(id)), id);
    }
}

void UndoCensusRow::everyCanvasGestureIsOneUndoEntry()
{
    // The other half of the census: the operations that are gestures rather
    // than commands. Each is driven on the canvas and each has to be one
    // entry that undoes exactly.
    struct Gesture
    {
        const char *name;
        /** What has to be on the page first. The snapshot is taken after this
         *  and before the gesture, or an operation on an object would be
         *  compared against a page that did not have the object on it. */
        std::function<QString(MainWindow &, Scene &)> setup;
        std::function<void(MainWindow &, const QString &)> run;
    };
    const Gesture gestures[] = {
        {"draw a shape", nullptr,
         [this](MainWindow &w, const QString &) {
             chooseTool(&w, QStringLiteral("smart-shapes"));
             dragOnCanvas(w.canvas(), QPointF(100, 100), QPointF(240, 220));
         }},
        {"draw with the Pencil", nullptr,
         [this](MainWindow &w, const QString &) {
             chooseTool(&w, QStringLiteral("pencil"));
             dragOnCanvas(w.canvas(), QPointF(100, 400), QPointF(300, 480));
         }},
        {"draw a straight line", nullptr,
         [this](MainWindow &w, const QString &) {
             chooseTool(&w, QStringLiteral("straight-line"));
             dragOnCanvas(w.canvas(), QPointF(100, 600), QPointF(300, 660));
         }},
        {"move an object",
         [](MainWindow &w, Scene &scene) {
             const QString id =
                 scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 120, 80));
             w.canvas()->setSelection({id});
             return id;
         },
         [this](MainWindow &w, const QString &) {
             dragOnCanvas(w.canvas(), QPointF(160, 140), QPointF(260, 240));
         }},
        {"resize an object",
         [](MainWindow &w, Scene &scene) {
             const QString id =
                 scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 120, 80));
             w.canvas()->setSelection({id});
             return id;
         },
         [this](MainWindow &w, const QString &) {
             dragOnCanvas(w.canvas(), QPointF(220, 180), QPointF(320, 260));
         }},
        {"drag a node",
         [](MainWindow &w, Scene &scene) {
             const QString id = scene.curve(QRectF(100, 100, 200, 200));
             w.canvas()->setSelection({id});
             w.canvas()->setNodeSelection({0});
             return id;
         },
         [this](MainWindow &w, const QString &) {
             dragOnCanvas(w.canvas(), QPointF(100, 100), QPointF(60, 70));
         }},
        {"drag a shape's slider",
         [](MainWindow &w, Scene &scene) {
             const QString id =
                 scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 160));
             w.canvas()->setSelection({id});
             return id;
         },
         [this](MainWindow &w, const QString &) {
             dragOnCanvas(w.canvas(), QPointF(100, 100), QPointF(150, 100));
         }},
        {"rotate by dragging",
         [this](MainWindow &w, Scene &scene) {
             const QString id =
                 scene.shape(QStringLiteral("rectangle"), QRectF(200, 200, 200, 100));
             w.canvas()->setSelection({id});
             chooseTool(&w, QStringLiteral("rotate"));
             return id;
         },
         [this](MainWindow &w, const QString &) {
             dragOnCanvas(w.canvas(), QPointF(380, 250), QPointF(300, 330));
         }},
        {"warp by dragging a mesh node",
         [this](MainWindow &w, Scene &scene) {
             const QString id =
                 scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 200));
             w.canvas()->setSelection({id});
             chooseTool(&w, QStringLiteral("mesh-warp"));
             w.canvas()->applyWarpPreset(QString(), 2, 2);
             return id;
         },
         [this](MainWindow &w, const QString &) {
             dragOnCanvas(w.canvas(), QPointF(200, 100), QPointF(200, 50));
         }},
    };

    for (const Gesture &gesture : gestures) {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.canvas()->setViewOption(QStringLiteral("snapping"), false);
        QString subject;
        if (gesture.setup)
            subject = gesture.setup(w, scene);
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

        gesture.run(w, subject);
        QApplication::processEvents();

        QVERIFY2(w.publication()->toJson() != before,
                 qPrintable(QStringLiteral("%1 changed nothing").arg(gesture.name)));
        QVERIFY2(w.undoStack()->count() == 1,
                 qPrintable(QStringLiteral("%1 pushed %2 undo entries, not one")
                                .arg(QLatin1String(gesture.name))
                                .arg(w.undoStack()->count())));
        w.undoStack()->undo();
        QVERIFY2(w.publication()->toJson() == before,
                 qPrintable(QStringLiteral("undoing \"%1\" did not restore the publication")
                                .arg(gesture.name)));
    }
}

void UndoCensusRow::theModalObjectDialogsAreOneUndoEntryEach()
{
    // The last corner of the census. The two object operations that live in a
    // modal window — Replicate (§14.31) and Rotate and Shear (§14.32) — are
    // excluded from theUndoCensusCoversEveryObjectOperation's loop because
    // that loop triggers an action and reads the result straight back, which a
    // window waiting on exec() never returns from. They are not excluded from
    // being proven: each is driven here from a timer, the way
    // theUndoHistoryListsEveryNamedStep closes its dialog, and then held to
    // exactly the same bar as every other operation — one named entry, an undo
    // that restores the publication byte for byte, and a redo that reapplies
    // it.
    struct Dialog
    {
        const char *action;  //!< the command that opens it
        const char *name;    //!< the dialog's objectName
        const char *entry;   //!< the undo entry it has to push
        /** Fills the form in with something that actually changes the page —
         *  accepting a dialog unedited is correctly *not* an undo entry,
         *  because UndoStack::commit drops a snapshot that did not change. */
        std::function<void(QDialog *)> fill;
    };
    const Dialog dialogs[] = {
        {"edit.replicate", "replicateDialog", "Replicate",
         [](QDialog *d) {
             auto *across = d->findChild<QSpinBox *>(QStringLiteral("replicateAcross"));
             auto *down = d->findChild<QSpinBox *>(QStringLiteral("replicateDown"));
             auto *stagger = d->findChild<QCheckBox *>(QStringLiteral("replicateStagger"));
             QVERIFY(across && down && stagger);
             // A grid rather than a row, and staggered, so that the step, the
             // row count and the stagger all have to have been read.
             across->setValue(3);
             down->setValue(2);
             stagger->setChecked(true);
         }},
        {"arrange.rotate-and-shear", "rotateAndShearDialog", "Rotate and Shear",
         [](QDialog *d) {
             auto *angle = d->findChild<QDoubleSpinBox *>(QStringLiteral("rotateAngle"));
             auto *centre = d->findChild<QComboBox *>(QStringLiteral("rotateCentre"));
             auto *shearX = d->findChild<QDoubleSpinBox *>(QStringLiteral("shearX"));
             QVERIFY(angle && centre && shearX);
             angle->setValue(30);
             centre->setCurrentIndex(1); // Top Left, so the pivot is not the default
             shearX->setValue(12);
         }},
    };

    for (const Dialog &one : dialogs) {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString action = QLatin1String(one.action);
        QVERIFY2(w.action(action), one.action);
        QVERIFY2(w.isImplemented(action), one.action);

        w.canvas()->setSelection({scene.shape(QStringLiteral("rectangle"),
                                              QRectF(100, 100, 80, 60))});
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QLatin1String(one.name));
            QVERIFY(dialog);
            one.fill(dialog);
            opened = true;
            dialog->accept();
        });
        w.action(action)->trigger();
        QApplication::processEvents();

        QVERIFY2(opened, qPrintable(QStringLiteral("%1 never opened its dialog").arg(action)));
        QVERIFY2(!w.findChild<QDialog *>(QLatin1String(one.name)),
                 qPrintable(QStringLiteral("%1 left its dialog open").arg(action)));

        const QJsonObject after = w.publication()->toJson();
        QVERIFY2(after != before,
                 qPrintable(QStringLiteral("%1 changed nothing").arg(action)));
        QVERIFY2(w.undoStack()->count() == 1,
                 qPrintable(QStringLiteral("%1 pushed %2 undo entries, not one")
                                .arg(action)
                                .arg(w.undoStack()->count())));
        QCOMPARE(w.undoStack()->undoText(), QLatin1String(one.entry));

        w.undoStack()->undo();
        QVERIFY2(w.publication()->toJson() == before,
                 qPrintable(QStringLiteral("undoing %1 did not restore the publication")
                                .arg(action)));
        w.undoStack()->redo();
        QVERIFY2(w.publication()->toJson() == after,
                 qPrintable(QStringLiteral("redoing %1 did not reapply it").arg(action)));
    }
}

#include "objects-undo.moc"
