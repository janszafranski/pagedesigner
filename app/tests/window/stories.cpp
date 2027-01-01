#include "WindowTest.h"
#include "pic/SelectionMask.h"
#include "text/TextOutline.h"
#include "colour/Pipeline.h"
#include "ui/ColourPanels.h"
#include "ui/TextFloatBar.h"
#include "ui/ToolCursors.h"

#include <QClipboard>
#include <QCheckBox>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QListWidget>
#include <cmath>
#include <QInputDialog>
#include <QJsonArray>
#include <QMenu>
#include <QToolButton>
#include <QTimer>
#include <QLineEdit>
#include <QPointer>
#include <QSharedPointer>
#include <QWindow>

// JAN-1048: every tool, the way Jan would use it.
//
// JAN-1026 checked that every command *exists and opens*, and passed while
// Fill, selection and save/reopen were broken in Jan's hands. These rows check
// that a command *does the job*, end to end, the way a person does it:
//
//   1. the gesture, with real input -- a click on the rail button, a drag on
//      the canvas, the keyboard shortcut, the toolbar button -- never the
//      function behind it;
//   2. the result, read from the document *and* from the pixels on screen;
//   3. Ctrl+Z puts it back and Ctrl+Y does it again;
//   4. Ctrl+S, then a window that has never seen the publication opens the
//      file and finds the same result.
//
// A story that fails today is marked QEXPECT_FAIL with the fix card that owns
// it. When the fix lands the story passes, QTest reports XPASS, and the run
// goes red until the marker is taken out -- so a story cannot be fixed and
// then quietly break again, and a fix cannot be claimed without this row
// saying so.
//
// Set PAGEDESIGNER_STORY_SHOTS to a directory to keep a before/after
// screenshot of every story (the JAN-1048 report is built from those).

namespace {

/** The window a story is told in: a page, fitted, active, so that keyboard
 *  shortcuts reach it the way they reach Jan's. */
struct StoryWindow
{
    MainWindow w;
    QString story;

    explicit StoryWindow(const QString &name)
        : story(name)
    {
        w.resize(1200, 900);
        w.show();
        w.activateWindow();
        QTest::qWaitForWindowExposed(&w);
        QTest::qWaitForWindowActive(&w);
        w.canvas()->zoomToFitPage();
        settle();
    }

    CanvasView *canvas() const { return w.canvas(); }
    Doc::Publication *pub() const { return w.publication(); }

    static void settle()
    {
        for (int i = 0; i < 3; ++i)
            QApplication::processEvents();
    }

    /** A screenshot of the whole window into $PAGEDESIGNER_STORY_SHOTS. */
    void shot(const QString &step)
    {
        const QString dir = qEnvironmentVariable("PAGEDESIGNER_STORY_SHOTS");
        if (dir.isEmpty())
            return;
        QDir().mkpath(dir);
        settle();
        w.grab().save(QDir(dir).filePath(QStringLiteral("%1-%2.png").arg(story, step)));
    }

    QPoint at(const QPointF &page) const { return canvas()->toViewport(page).toPoint(); }

    void click(const QPointF &page, Qt::KeyboardModifiers mods = Qt::NoModifier,
               Qt::MouseButton button = Qt::LeftButton)
    {
        QTest::mouseClick(canvas()->viewport(), button, mods, at(page));
        settle();
    }

    void doubleClick(const QPointF &page)
    {
        QTest::mouseDClick(canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, at(page));
        settle();
    }

    /** A drag as a stream of moves, as WindowTest::dragOnCanvas does. */
    void drag(const QPointF &fromPage, const QPointF &toPage, int steps = 6)
    {
        const QPoint from = at(fromPage);
        const QPoint to = at(toPage);
        QWidget *vp = canvas()->viewport();
        QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, from);
        for (int step = 1; step <= steps; ++step)
            QTest::mouseMove(vp, from + (to - from) * step / steps);
        QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, to);
        settle();
    }

    /** A freehand stroke through @a points. */
    void stroke(const QVector<QPointF> &points)
    {
        QWidget *vp = canvas()->viewport();
        QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, at(points.first()));
        for (const QPointF &p : points)
            QTest::mouseMove(vp, at(p));
        QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, at(points.last()));
        settle();
    }

    /** Keys pressed with the canvas focused, which is where a person's hands
     *  are after clicking on the page. Shortcuts go through Qt's shortcut map
     *  exactly as a real key press does. */
    void keys(const QKeySequence &sequence)
    {
        // After a dialog closes the window manager hands the main window back
        // its activation; the offscreen platform has no window manager, so
        // that is done here.
        if (QApplication::activeWindow() != &w) {
            w.activateWindow();
            QTest::qWaitForWindowActive(&w);
        }
        canvas()->viewport()->setFocus();
        QWidget *target = QApplication::focusWidget() ? QApplication::focusWidget()
                                                      : canvas()->viewport();
        QTest::keySequence(target, sequence);
        settle();
    }
    void type(const QString &text)
    {
        QWidget *target = QApplication::focusWidget() ? QApplication::focusWidget()
                                                      : canvas()->viewport();
        QTest::keyClicks(target, text);
        settle();
    }
    void undo() { keys(QKeySequence(Qt::CTRL | Qt::Key_Z)); }
    void redo() { keys(QKeySequence(Qt::CTRL | Qt::Key_Y)); }

    /** Choose action @a id from the menu bar with the mouse: open the top
     *  menu, walk the submenus, click the item. */
    bool clickMenu(const QString &id)
    {
        QAction *target = w.action(id);
        if (!target)
            return false;
        QList<QAction *> path;
        const std::function<bool(QMenu *)> find = [&](QMenu *menu) -> bool {
            for (QAction *a : menu->actions()) {
                if (a == target) {
                    path << a;
                    return true;
                }
                if (a->menu() && find(a->menu())) {
                    path.prepend(a);
                    return true;
                }
            }
            return false;
        };
        QMenuBar *bar = w.menuBar();
        for (QAction *top : bar->actions()) {
            if (top->menu() && find(top->menu())) {
                path.prepend(top);
                break;
            }
        }
        if (path.size() < 2)
            return false;
        // The pointer goes to the menu's title first, as a hand does. A menu
        // ignores its items until the pointer has moved from where it was when
        // the menu opened, and offscreen only a move moves it: without this,
        // the same item clicked a second time was never reached (JAN-1069).
        const QPoint title = bar->actionGeometry(path.first()).center();
        QTest::mouseMove(bar, title);
        QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, title);
        settle();
        QMenu *menu = path.first()->menu();
        for (int i = 1; i < path.size(); ++i) {
            if (!menu->isVisible())
                return false;
            // A menu fills itself when it is about to show, so the geometry is
            // asked for after it has opened.
            const QRect r = menu->actionGeometry(path.at(i));
            if (!r.isValid())
                return false;
            if (i + 1 < path.size()) {
                QTest::mouseMove(menu, r.center());
                QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier, r.center());
                QTest::qWait(50);
                settle();
                menu = path.at(i)->menu();
            } else {
                QTest::mouseMove(menu, r.center());
                QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier, r.center());
                settle();
            }
        }
        return true;
    }

    /** Bring a Studio panel to the front of its group, as a click on its tab
     *  does. */
    void showPanel(const QString &name)
    {
        QWidget *panel = w.findChild<QWidget *>(QStringLiteral("panel:%1").arg(name));
        if (!panel)
            return;
        for (QTabWidget *tabs : w.findChildren<QTabWidget *>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->widget(i) == panel || tabs->widget(i)->isAncestorOf(panel)) {
                    QTest::mouseClick(tabs->tabBar(), Qt::LeftButton, Qt::NoModifier,
                                      tabs->tabBar()->tabRect(i).center());
                }
        settle();
    }

    /** A page point inside @a box where something dark is drawn -- where the
     *  letters are, which is where a person aims. */
    QPointF inkAt(const QRectF &box)
    {
        settle();
        const QImage image = canvas()->viewport()->grab().toImage();
        const QRect r = canvas()->toViewport(box).toRect() & image.rect().adjusted(1, 1, -1, -1);
        const auto dark = [&](int x, int y) { return qGray(image.pixel(x, y)) < 100; };
        // The darkest-surrounded pixel: the middle of a stroke, not its edge.
        QPoint best(-1, -1);
        int bestScore = 0;
        for (int y = r.top(); y <= r.bottom(); ++y)
            for (int x = r.left(); x <= r.right(); ++x) {
                if (!dark(x, y))
                    continue;
                int score = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        score += dark(x + dx, y + dy) ? 1 : 0;
                if (score > bestScore) {
                    bestScore = score;
                    best = QPoint(x, y);
                }
            }
        return best.x() < 0 ? box.center() : canvas()->toPage(QPointF(best));
    }

    /** Answer every dialog the next gesture raises, the way a person
     *  finishes it: a file dialog with @a files in turn, a message with OK,
     *  anything else with its default button. What was raised is written to
     *  @a seen, and the count of file dialogs to @a fileDialogs. */
    QTimer *answerDialogs(const QStringList &files, QStringList *seen, int *fileDialogs)
    {
        auto *timer = new QTimer(&w);
        timer->setInterval(50);
        auto last = QSharedPointer<QPointer<QWidget>>::create();
        QObject::connect(timer, &QTimer::timeout, timer, [=] {
            QWidget *modal = QApplication::activeModalWidget();
            if (!modal || modal == *last)
                return;
            *last = modal;
            *seen << QStringLiteral("%1 \"%2\"").arg(
                QString::fromLatin1(modal->metaObject()->className()), modal->windowTitle());
            if (auto *dialog = qobject_cast<QFileDialog *>(modal)) {
                // Type the name into the box, the way Jan does: selectFile() is
                // lost when the dialog opens with a suggested name already in it.
                const QString file = files.value(*fileDialogs, files.value(0));
                dialog->selectFile(file);
                if (auto *name = dialog->findChild<QLineEdit *>(QStringLiteral("fileNameEdit")))
                    name->setText(file);
                ++*fileDialogs;
                QMetaObject::invokeMethod(dialog, "accept", Qt::QueuedConnection);
                return;
            }
            if (auto *box = qobject_cast<QMessageBox *>(modal)) {
                QMetaObject::invokeMethod(box, "accept", Qt::QueuedConnection);
                return;
            }
            for (QPushButton *button : modal->findChildren<QPushButton *>())
                if (button->isVisible() && button->isDefault()) {
                    QTest::mouseClick(button, Qt::LeftButton);
                    return;
                }
            QMetaObject::invokeMethod(modal, "accept", Qt::QueuedConnection);
        });
        timer->start();
        return timer;
    }
    /** Wait until no dialog is open, then stop @a answerer. */
    static void finishDialogs(QTimer *answerer)
    {
        QTest::qWait(150);
        for (int i = 0; i < 100 && QApplication::activeModalWidget(); ++i)
            QTest::qWait(50);
        QTest::qWait(200);
        answerer->stop();
        answerer->deleteLater();
    }

    /** What is on screen at a page point. */
    QColor pixel(const QPointF &page)
    {
        settle();
        const QImage image = canvas()->viewport()->grab().toImage();
        return image.pixelColor(at(page));
    }

    /** Ctrl+S to @a file. The path is set the way Save As would have set it,
     *  so that the key press does not stop at a file dialog. */
    bool saveAs(const QString &file)
    {
        pub()->setFilePath(file);
        pub()->setModified(true);
        keys(QKeySequence(Qt::CTRL | Qt::Key_S));
        return QFileInfo::exists(file) && !pub()->isModified();
    }
};

bool near(double a, double b, double slack = 3.0) { return qAbs(a - b) <= slack; }

bool isReddish(const QColor &c) { return c.red() > 180 && c.green() < 90 && c.blue() < 90; }

QString describe(const QColor &c) { return c.name(); }

const PageObject *onlyObject(Doc::Publication *pub)
{
    return pub->objects().size() == 1 ? &pub->objects().first() : nullptr;
}

/** A story's last step: the file opens in a new window and @a check holds. */
#define REOPEN_AND(file, check)                                                              \
    do {                                                                                      \
        StoryWindow again(QStringLiteral("reopen"));                                          \
        QVERIFY2(again.w.openFile(file), qPrintable(again.w.hintText()));                     \
        Doc::Publication *pub = again.pub();                                                  \
        Q_UNUSED(pub);                                                                        \
        check;                                                                                \
    } while (false)

} // namespace

class JanStoriesRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void drawARectangleThenUndoRedoAndReopen();
    void shiftDragDrawsASquare();
    void drawAStraightLine();
    void drawFreehandWithThePencil();
    void clickToTypeArtisticText();
    void doubleClickTextToEditItAgain();
    void dragAnObjectToMoveIt();
    void arrowKeysNudgeAndUndo();
    void deleteKeyRemovesAndUndoBringsBack();
    void copyAndPasteMakesASecondObject();
    void duplicateWithCtrlD();
    void groupTwoObjectsAndMoveThemTogether();
    void ungroupGivesBackTheObjects();
    void bringToFrontPutsItOnTop();
    void sendToBackPutsItUnderneath();
    void alignLeftEdgesFromTheMenu();
    void rotateRightFromTheArrangeMenu();
    void flipHorizontalFromTheArrangeMenu();
    void lockStopsTheObjectMoving();
    void setLineWidthFromTheLinePanel();
    void colourTheOutlineFromTheColourPanel();
    void squareCropHidesPartOfThePicture();
    void zoomToolClickZoomsIn();
    void panToolDragScrollsThePage();
    void newLayerAndDrawOnIt();
    void cutRemovesAndPastePutsBack();
    void exportThePageAsAPicture();
    void eachToolsKeyPicksIt();
    void rotateToolDragTurnsTheObject();
    void tableToolDragsATable();
    void pictureFrameToolDrawsAFrame();
    void pictureToolPlacesAPictureFromFile();
    void transparencyToolDragFadesTheObject();
    void connectorJoinsTwoShapesAndFollowsThem();
    void qrCodeToolPlacesACode();
    void insertPictureFromFileMenu();
    void lassoOverThePictureLeavesAFreehandArea();
    void polygonalLassoClicksCornerToCorner();
    void fillOnAPictureHasASmoothEdgeAndFillsTransparency();
    void marqueeKeysSquareCentreMoveAndEllipse();
    void magicWandSelectsAColourInAPicture();
    void brushPaintsAPicturesPixels();
    void aSelectionHasASoftEdgeAndSelectModifyChangesIt();
    void eraserRubsOutAPicturesPixels();
    void cropWithMarchingAntsCropsToThem();
    void photoFiltersUnderTheAntsChangeOnlyTheSelection();
    void everyCropControlCropsOrSaysWhy();
    void hueSaturationTurnsAndColourisesAPicture();
    void eyedropperPicksThePicturesOwnPixels();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(JanStoriesRow, "stories/JanStoriesRow", 2500, 49);

void JanStoriesRow::drawARectangleThenUndoRedoAndReopen()
{
    // Story: "I pick the rectangle, drag a box on the page, and there it is.
    // Ctrl+Z takes it away, Ctrl+Y brings it back, and it is still there when
    // I open the file tomorrow."
    StoryWindow s(QStringLiteral("rectangle"));
    s.shot(QStringLiteral("before"));
    chooseTool(&s.w, QStringLiteral("smart-shapes"));
    s.drag(QPointF(100, 100), QPointF(300, 220));
    s.shot(QStringLiteral("after"));

    const PageObject *o = onlyObject(s.pub());
    QVERIFY(o);
    QCOMPARE(o->type, ObjectType::SmartShape);
    QVERIFY(near(o->box.width(), 200, 4) && near(o->box.height(), 120, 4));
    const QRectF drawn = o->box;
    // It is drawn: the middle of the box is not the bare page any more.
    const QColor middle = s.pixel(drawn.center());
    QVERIFY2(middle != QColor(Qt::white), qPrintable(describe(middle)));

    s.undo();
    QCOMPARE(s.pub()->objects().size(), 0);
    s.redo();
    QCOMPARE(s.pub()->objects().size(), 1);

    const QString file = m_dir.filePath(QStringLiteral("rectangle.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        QCOMPARE(pub->objects().size(), 1);
        QCOMPARE(pub->objects().first().type, ObjectType::SmartShape);
        QCOMPARE(pub->objects().first().box, drawn);
    });
}

void JanStoriesRow::shiftDragDrawsASquare()
{
    // Story: "I hold Shift while I drag the rectangle and I get a square." Every
    // reference does this: Inkscape with Ctrl, Pinta, Krita and PagePlus with
    // Shift.
    StoryWindow s(QStringLiteral("square"));
    chooseTool(&s.w, QStringLiteral("smart-shapes"));
    dragOnCanvas(s.canvas(), QPointF(100, 100), QPointF(300, 180), Qt::ShiftModifier);
    s.shot(QStringLiteral("after"));
    const PageObject *o = onlyObject(s.pub());
    QVERIFY(o);
    QVERIFY2(near(o->box.width(), o->box.height(), 2),
             qPrintable(QStringLiteral("%1 x %2").arg(o->box.width()).arg(o->box.height())));
}

void JanStoriesRow::drawAStraightLine()
{
    // Story: "I pick the line tool, drag from here to there, and get a line
    // that I can see, that undoes, and that is still a line when reopened."
    StoryWindow s(QStringLiteral("line"));
    chooseTool(&s.w, QStringLiteral("straight-line"));
    s.drag(QPointF(100, 300), QPointF(400, 300));
    s.shot(QStringLiteral("after"));
    const PageObject *o = onlyObject(s.pub());
    QVERIFY(o);
    QVERIFY2(o->line.isSet(), "the line has no stroke");
    const ObjectType drawnType = o->type;
    s.undo();
    QCOMPARE(s.pub()->objects().size(), 0);
    s.redo();
    const QString file = m_dir.filePath(QStringLiteral("line.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        QCOMPARE(pub->objects().size(), 1);
        QCOMPARE(pub->objects().first().type, drawnType);
    });
}

void JanStoriesRow::drawFreehandWithThePencil()
{
    StoryWindow s(QStringLiteral("pencil"));
    chooseTool(&s.w, QStringLiteral("pencil"));
    QVector<QPointF> squiggle;
    for (int i = 0; i <= 20; ++i)
        squiggle << QPointF(100 + i * 10, 300 + ((i % 2) ? 20 : -20));
    s.stroke(squiggle);
    s.shot(QStringLiteral("after"));
    const PageObject *o = onlyObject(s.pub());
    QVERIFY(o);
    QCOMPARE(o->type, ObjectType::Curves);
    QVERIFY(o->curve.nodeCount() >= 2);
    s.undo();
    QCOMPARE(s.pub()->objects().size(), 0);
}

void JanStoriesRow::clickToTypeArtisticText()
{
    // Story: "I pick Artistic Text, click on the page and type Hello. I see
    // Hello. It is still editable text after I save and reopen."
    StoryWindow s(QStringLiteral("artistic-text"));
    chooseTool(&s.w, QStringLiteral("artistic-text"));
    s.click(QPointF(120, 150));
    s.type(QStringLiteral("Hello"));
    s.shot(QStringLiteral("typing"));
    s.canvas()->endTextEdit();
    s.settle();
    const PageObject *o = onlyObject(s.pub());
    QVERIFY(o);
    QCOMPARE(o->type, ObjectType::ArtisticText);
    QVERIFY(s.pub()->story(o->storyId));
    QCOMPARE(s.pub()->story(o->storyId)->plainText(), QStringLiteral("Hello"));

    const QString file = m_dir.filePath(QStringLiteral("hello.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        QCOMPARE(pub->objects().size(), 1);
        QCOMPARE(pub->objects().first().type, ObjectType::ArtisticText);
        QCOMPARE(pub->story(pub->objects().first().storyId)->plainText(),
                 QStringLiteral("Hello"));
    });
}

void JanStoriesRow::doubleClickTextToEditItAgain()
{
    // Story: "I double-click my text with the pointer, the caret goes in, and
    // what I type is added to it." Inkscape and PagePlus both do this.
    StoryWindow s(QStringLiteral("edit-text"));
    Scene scene(&s.w);
    const QString id = scene.artisticText(QRectF(100, 100, 300, 80), QStringLiteral("Hello"));
    s.settle();
    chooseTool(&s.w, QStringLiteral("pointer"));
    const QRectF box = s.pub()->object(id)->box;
    // 11 pt text is a few pixels tall on a fitted page, so Jan zooms in on it
    // first -- that is setting the scene, not the gesture being tested.
    s.canvas()->setZoom(3.0, s.at(box.topLeft() + QPointF(10, 6)));
    s.settle();
    const QPointF ink = s.inkAt(box);
    s.shot(QStringLiteral("before"));
    s.doubleClick(ink);
    QVERIFY2(s.canvas()->isEditingText(), "a double-click did not open the text");
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_End);
    s.type(QStringLiteral(" Jan"));
    s.canvas()->endTextEdit();
    s.shot(QStringLiteral("after"));
    QCOMPARE(s.pub()->story(s.pub()->object(id)->storyId)->plainText(),
             QStringLiteral("Hello Jan"));
    s.undo();
    QCOMPARE(s.pub()->story(s.pub()->object(id)->storyId)->plainText(), QStringLiteral("Hello"));
}

void JanStoriesRow::dragAnObjectToMoveIt()
{
    StoryWindow s(QStringLiteral("move"));
    Scene scene(&s.w);
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 150, 100));
    s.w.undoStack()->clear();
    chooseTool(&s.w, QStringLiteral("pointer"));
    s.click(QPointF(175, 150));
    QCOMPARE(s.canvas()->selection(), QStringList{id});
    s.drag(QPointF(175, 150), QPointF(295, 210));
    s.shot(QStringLiteral("after"));
    const QRectF moved = s.pub()->object(id)->box;
    QVERIFY2(near(moved.x(), 220, 4) && near(moved.y(), 160, 4),
             qPrintable(QStringLiteral("%1,%2").arg(moved.x()).arg(moved.y())));
    s.undo();
    QVERIFY(near(s.pub()->object(id)->box.x(), 100, 0.5));
    s.redo();
    const QString file = m_dir.filePath(QStringLiteral("move.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, { QCOMPARE(pub->objects().first().box, moved); });
}

void JanStoriesRow::arrowKeysNudgeAndUndo()
{
    StoryWindow s(QStringLiteral("nudge"));
    Scene scene(&s.w);
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 150, 100));
    s.click(QPointF(175, 150));
    const double x = s.pub()->object(id)->box.x();
    s.keys(QKeySequence(Qt::Key_Right));
    s.keys(QKeySequence(Qt::Key_Right));
    QVERIFY(s.pub()->object(id)->box.x() > x);
    s.undo();
    s.undo();
    QVERIFY(near(s.pub()->object(id)->box.x(), x, 0.01));
}

void JanStoriesRow::deleteKeyRemovesAndUndoBringsBack()
{
    StoryWindow s(QStringLiteral("delete"));
    Scene scene(&s.w);
    scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 150, 100));
    s.click(QPointF(175, 150));
    s.keys(QKeySequence(Qt::Key_Delete));
    QCOMPARE(s.pub()->objects().size(), 0);
    s.undo();
    QCOMPARE(s.pub()->objects().size(), 1);
}

void JanStoriesRow::copyAndPasteMakesASecondObject()
{
    StoryWindow s(QStringLiteral("copy-paste"));
    Scene scene(&s.w);
    scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 150, 100));
    s.click(QPointF(175, 150));
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_C));
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_V));
    s.shot(QStringLiteral("after"));
    QCOMPARE(s.pub()->objects().size(), 2);
    s.undo();
    QCOMPARE(s.pub()->objects().size(), 1);
}

void JanStoriesRow::duplicateWithCtrlD()
{
    StoryWindow s(QStringLiteral("duplicate"));
    Scene scene(&s.w);
    scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 150, 100));
    s.click(QPointF(175, 150));
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_D));
    QCOMPARE(s.pub()->objects().size(), 2);
    s.undo();
    QCOMPARE(s.pub()->objects().size(), 1);
}

void JanStoriesRow::groupTwoObjectsAndMoveThemTogether()
{
    // Story: "I click one shape, Shift-click the other, press Ctrl+G. Now a
    // click on either picks up both, and dragging moves both. It is still a
    // group after I reopen."
    StoryWindow s(QStringLiteral("group"));
    Scene scene(&s.w);
    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 100, 80));
    const QString b = scene.shape(QStringLiteral("ellipse"), QRectF(300, 100, 100, 80));
    s.click(QPointF(150, 140));
    s.click(QPointF(350, 140), Qt::ShiftModifier);
    QCOMPARE(s.canvas()->selection().size(), 2);
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_G));
    QVERIFY(!s.pub()->object(a)->groupId.isEmpty());
    QCOMPARE(s.pub()->object(a)->groupId, s.pub()->object(b)->groupId);

    s.click(QPointF(500, 600));
    s.click(QPointF(150, 140));
    s.drag(QPointF(150, 140), QPointF(150, 240));
    s.shot(QStringLiteral("after"));
    QVERIFY(near(s.pub()->object(a)->box.y(), 200, 4));
    QVERIFY2(near(s.pub()->object(b)->box.y(), 200, 4), "the other member did not move");

    const QString file = m_dir.filePath(QStringLiteral("group.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        QCOMPARE(pub->objects().size(), 2);
        QVERIFY(!pub->objects().at(0).groupId.isEmpty());
        QCOMPARE(pub->objects().at(0).groupId, pub->objects().at(1).groupId);
    });
}

void JanStoriesRow::ungroupGivesBackTheObjects()
{
    StoryWindow s(QStringLiteral("ungroup"));
    Scene scene(&s.w);
    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 100, 80));
    const QString b = scene.shape(QStringLiteral("ellipse"), QRectF(300, 100, 100, 80));
    s.click(QPointF(150, 140));
    s.click(QPointF(350, 140), Qt::ShiftModifier);
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_G));
    s.click(QPointF(150, 140));
    s.keys(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_G));
    QVERIFY(s.pub()->object(a)->groupId.isEmpty());
    QVERIFY(s.pub()->object(b)->groupId.isEmpty());
    s.undo();
    QVERIFY(!s.pub()->object(a)->groupId.isEmpty());
}

void JanStoriesRow::bringToFrontPutsItOnTop()
{
    // Story: "Two shapes overlap. I click the one underneath, press Bring to
    // Front, and now I can see all of it."
    StoryWindow s(QStringLiteral("bring-to-front"));
    Scene scene(&s.w);
    const QString under = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 150));
    s.pub()->setObjectFill({under}, Ink::Fill::solidRgb(Qt::red));
    const QString over = scene.shape(QStringLiteral("rectangle"), QRectF(200, 150, 200, 150));
    s.pub()->setObjectFill({over}, Ink::Fill::solidRgb(Qt::blue));
    s.w.undoStack()->clear();
    s.settle();
    const QPointF overlap(250, 200);
    QVERIFY2(!isReddish(s.pixel(overlap)), qPrintable(describe(s.pixel(overlap))));
    s.click(QPointF(130, 120));
    QCOMPARE(s.canvas()->selection(), QStringList{under});
    s.keys(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_BracketRight));
    s.canvas()->setSelection({});
    s.shot(QStringLiteral("after"));
    QVERIFY2(isReddish(s.pixel(overlap)), qPrintable(describe(s.pixel(overlap))));
    QCOMPARE(s.pub()->objects().last().id, under);
    s.undo();
    QCOMPARE(s.pub()->objects().last().id, over);
    s.redo();
    const QString file = m_dir.filePath(QStringLiteral("front.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, { QCOMPARE(pub->objects().last().id, under); });
}

void JanStoriesRow::sendToBackPutsItUnderneath()
{
    StoryWindow s(QStringLiteral("send-to-back"));
    Scene scene(&s.w);
    const QString under = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 150));
    const QString over = scene.shape(QStringLiteral("rectangle"), QRectF(200, 150, 200, 150));
    s.click(QPointF(380, 280));
    QCOMPARE(s.canvas()->selection(), QStringList{over});
    s.keys(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_BracketLeft));
    QCOMPARE(s.pub()->objects().first().id, over);
    Q_UNUSED(under);
}

void JanStoriesRow::alignLeftEdgesFromTheMenu()
{
    // Story: "I select two shapes and choose Arrange > Align > Left Edges.
    // Their left edges line up." PagePlus aligns to the leftmost; Inkscape's
    // default anchor is the last selected. Both agree they line up.
    StoryWindow s(QStringLiteral("align-left"));
    Scene scene(&s.w);
    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 100, 80));
    const QString b = scene.shape(QStringLiteral("rectangle"), QRectF(260, 260, 100, 80));
    s.click(QPointF(150, 140));
    s.click(QPointF(310, 300), Qt::ShiftModifier);
    QCOMPARE(s.canvas()->selection().size(), 2);
    QVERIFY2(s.clickMenu(QStringLiteral("arrange.align.left-edges")),
             "Arrange > Align > Left Edges is not reachable from the menu bar");
    s.shot(QStringLiteral("after"));
    QVERIFY(near(s.pub()->object(a)->box.left(), s.pub()->object(b)->box.left(), 0.5));
    QVERIFY(near(s.pub()->object(b)->box.left(), 100, 0.5));
    s.undo();
    QVERIFY(near(s.pub()->object(b)->box.left(), 260, 0.5));
}

void JanStoriesRow::rotateRightFromTheArrangeMenu()
{
    StoryWindow s(QStringLiteral("rotate-right"));
    Scene scene(&s.w);
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 80));
    s.click(QPointF(200, 140));
    // The Arrange toolbar is hidden in a fresh window (Clean Design), so the
    // way Jan reaches it is the Arrange menu.
    QVERIFY2(s.clickMenu(QStringLiteral("arrange.rotate-right")),
             "Arrange > Rotate Right is not reachable from the menu bar");
    s.shot(QStringLiteral("after"));
    const double turned = s.pub()->object(id)->rotation;
    QVERIFY2(near(qAbs(turned), 90, 0.5) || near(turned, 270, 0.5), qPrintable(QString::number(turned)));
    s.undo();
    QVERIFY(near(s.pub()->object(id)->rotation, 0, 0.01));
    s.redo();
    const QString file = m_dir.filePath(QStringLiteral("rotate.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, { QVERIFY(near(pub->objects().first().rotation, turned, 0.01)); });
}

void JanStoriesRow::flipHorizontalFromTheArrangeMenu()
{
    StoryWindow s(QStringLiteral("flip-h"));
    Scene scene(&s.w);
    const QString id = scene.shape(QStringLiteral("right-arrow"), QRectF(100, 100, 200, 80));
    s.click(QPointF(200, 140));
    QVERIFY2(s.clickMenu(QStringLiteral("arrange.flip-horizontal")),
             "Arrange > Flip Horizontal is not reachable from the menu bar");
    QVERIFY(s.pub()->object(id)->flipH);
    s.undo();
    QVERIFY(!s.pub()->object(id)->flipH);
}

void JanStoriesRow::lockStopsTheObjectMoving()
{
    StoryWindow s(QStringLiteral("lock"));
    Scene scene(&s.w);
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 150, 100));
    s.click(QPointF(175, 150));
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_L));
    QVERIFY(s.pub()->object(id)->locked);
    s.drag(QPointF(175, 150), QPointF(300, 300));
    QVERIFY(near(s.pub()->object(id)->box.x(), 100, 0.5));
}

void JanStoriesRow::setLineWidthFromTheLinePanel()
{
    // Story: "I click my shape and type 4 in the Line panel's width box. The
    // outline gets thicker." (The Attributes bar that also has one is hidden
    // in a fresh window.)
    StoryWindow s(QStringLiteral("line-width"));
    Scene scene(&s.w);
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
    s.click(QPointF(200, 160));
    s.showPanel(QStringLiteral("line"));
    auto *width = s.w.findChild<QComboBox *>(QStringLiteral("panel:line:Width"));
    QVERIFY2(width && width->isVisible(), "no visible Width box on the Line panel");
    width->setFocus();
    width->lineEdit()->selectAll();
    QTest::keyClicks(width->lineEdit(), QStringLiteral("4"));
    QTest::keyClick(width->lineEdit(), Qt::Key_Return);
    s.settle();
    s.shot(QStringLiteral("after"));
    QVERIFY2(near(s.pub()->object(id)->line.width, 4, 0.01),
             qPrintable(QString::number(s.pub()->object(id)->line.width)));
    s.undo();
    QVERIFY(!near(s.pub()->object(id)->line.width, 4, 0.01));
}

void JanStoriesRow::colourTheOutlineFromTheColourPanel()
{
    // Story: "I click my shape, pick Line in the Colour panel and drag the
    // red channel up. The outline goes red, the fill does not change."
    StoryWindow s(QStringLiteral("outline-colour"));
    Scene scene(&s.w);
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
    s.click(QPointF(200, 160));
    const Ink::Colour fillBefore = s.pub()->object(id)->fill.colour();
    auto *lineTarget = s.w.findChild<QToolButton *>(QStringLiteral("panel:colour:Target:Line"));
    QVERIFY(lineTarget);
    QTest::mouseClick(lineTarget, Qt::LeftButton);
    auto *model = s.w.findChild<QComboBox *>(QStringLiteral("panel:colour:Model"));
    QVERIFY(model);
    model->setCurrentIndex(model->findData(int(Ink::Space::Rgb)));
    auto *red = s.w.findChild<QDoubleSpinBox *>(QStringLiteral("panel:colour:Channels:Channel 1"));
    QVERIFY(red);
    red->setFocus();
    QTest::keyClick(red, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClicks(red, QStringLiteral("255"));
    QTest::keyClick(red, Qt::Key_Return);
    s.settle();
    QVERIFY2(s.pub()->object(id)->line.colour().rgbApproximation().red() == 255,
             qPrintable(s.pub()->object(id)->line.colour().rgbApproximation().name()));
    QVERIFY(s.pub()->object(id)->fill.colour() == fillBefore);
}

void JanStoriesRow::squareCropHidesPartOfThePicture()
{
    // Story: "I pick Square Crop, drag the right edge of my picture inwards.
    // The right half is hidden, not squashed. Undo brings it back." PagePlus
    // (X9 manual p. 80), Inkscape's clip and Krita's crop all keep the pixels
    // the size they were.
    StoryWindow s(QStringLiteral("square-crop"));
    Scene scene(&s.w);
    const QString path = testPicture(QStringLiteral("crop.png"), 400, 200);
    const QString id = scene.picture(path, QRectF(100, 100, 200, 100));
    s.settle();
    s.click(QPointF(200, 150));
    QCOMPARE(s.canvas()->selection(), QStringList{id});
    chooseTool(&s.w, QStringLiteral("square-crop"));
    s.shot(QStringLiteral("before"));
    s.drag(QPointF(300, 150), QPointF(200, 150));
    s.shot(QStringLiteral("after"));
    const QRectF box = s.pub()->object(id)->box;
    QVERIFY2(near(box.width(), 100, 3), qPrintable(QString::number(box.width())));
    // Not squashed: the top-left quarter (red) still fills the top-left of
    // what is left, and nothing green from the right half is shown.
    QVERIFY2(isReddish(s.pixel(QPointF(150, 120))), qPrintable(describe(s.pixel(QPointF(150, 120)))));
    QVERIFY2(isReddish(s.pixel(QPointF(195, 120))), qPrintable(describe(s.pixel(QPointF(195, 120)))));
    s.undo();
    QVERIFY(near(s.pub()->object(id)->box.width(), 200, 0.5));
}

void JanStoriesRow::zoomToolClickZoomsIn()
{
    StoryWindow s(QStringLiteral("zoom"));
    chooseTool(&s.w, QStringLiteral("zoom"));
    const double before = s.canvas()->scale();
    // One click is one step up the zoom ladder: from the fitted page that is
    // the next stop, not a fixed factor.
    s.click(QPointF(200, 200));
    QVERIFY2(s.canvas()->scale() > before * 1.01, qPrintable(QString::number(s.canvas()->scale())));
    const double in = s.canvas()->scale();
    s.click(QPointF(200, 200), Qt::ShiftModifier);
    QVERIFY(s.canvas()->scale() < in);
}

void JanStoriesRow::panToolDragScrollsThePage()
{
    StoryWindow s(QStringLiteral("pan"));
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_Equal));
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_Equal));
    chooseTool(&s.w, QStringLiteral("pan"));
    const QPointF before = s.canvas()->toViewport(QPointF(0, 0));
    QWidget *vp = s.canvas()->viewport();
    const QPoint from(vp->width() / 2, vp->height() / 2);
    QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, from);
    for (int i = 1; i <= 6; ++i)
        QTest::mouseMove(vp, from + QPoint(i * 15, i * 10));
    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, from + QPoint(90, 60));
    s.settle();
    const QPointF after = s.canvas()->toViewport(QPointF(0, 0));
    QVERIFY2((after - before).manhattanLength() > 40,
             qPrintable(QStringLiteral("moved %1,%2").arg(after.x() - before.x()).arg(after.y() - before.y())));
}

void JanStoriesRow::newLayerAndDrawOnIt()
{
    // Story: "I press New Layer in the Layers panel and draw a shape. The shape
    // is on the new layer, and still is after I reopen."
    StoryWindow s(QStringLiteral("layer"));
    auto *newLayer = s.w.findChild<QToolButton *>(QStringLiteral("panel:layers:New Layer"));
    QVERIFY(newLayer);
    const int layers = s.pub()->layers().size();
    QTest::mouseClick(newLayer, Qt::LeftButton);
    s.settle();
    // A name dialog, if there is one, is accepted as it stands.
    if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
        dialog->accept();
    s.settle();
    QCOMPARE(s.pub()->layers().size(), layers + 1);
    const QString layer = s.pub()->currentLayer();
    chooseTool(&s.w, QStringLiteral("smart-shapes"));
    s.drag(QPointF(100, 100), QPointF(200, 200));
    const PageObject *o = onlyObject(s.pub());
    QVERIFY(o);
    QCOMPARE(o->layerId, layer);
    const QString file = m_dir.filePath(QStringLiteral("layer.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        QCOMPARE(pub->layers().size(), layers + 1);
        QCOMPARE(pub->objects().first().layerId, layer);
    });
}

void JanStoriesRow::cutRemovesAndPastePutsBack()
{
    StoryWindow s(QStringLiteral("cut-paste"));
    Scene scene(&s.w);
    scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 150, 100));
    s.click(QPointF(175, 150));
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_X));
    QCOMPARE(s.pub()->objects().size(), 0);
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_V));
    QCOMPARE(s.pub()->objects().size(), 1);
}

void JanStoriesRow::exportThePageAsAPicture()
{
    // Story: "I draw a red box and choose File > Export > As Picture, save it
    // as a PNG. The PNG has my red box in it."
    StoryWindow s(QStringLiteral("export"));
    Scene scene(&s.w);
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 150));
    s.pub()->setObjectFill({id}, Ink::Fill::solidRgb(Qt::red));
    const QString png = m_dir.filePath(QStringLiteral("export.png"));
    QFile::remove(png);

    // How many dialogs one menu click raises is part of the story.
    QStringList seen;
    int saves = 0;
    QTimer *answerer = s.answerDialogs({png, png + QStringLiteral(".second.png")}, &seen, &saves);
    QVERIFY2(s.clickMenu(QStringLiteral("file.export.picture")),
             "File > Export > As Picture is not reachable from the menu bar");
    StoryWindow::finishDialogs(answerer);
    qInfo().noquote() << "dialogs raised by one Export as Picture:" << seen.join(QStringLiteral(" -> "));
    QVERIFY2(QFileInfo::exists(png), "no PNG was written");
    const QImage image(png);
    QVERIFY(!image.isNull());
    int red = 0;
    for (int y = 0; y < image.height(); y += 4)
        for (int x = 0; x < image.width(); x += 4)
            red += isReddish(image.pixelColor(x, y)) ? 1 : 0;
    QVERIFY2(red > 0, "the exported picture has no red in it");
    // One menu click, one save dialog. Two handlers answering the same action
    // ask for the file twice.
    QVERIFY2(saves == 1, qPrintable(seen.join(QStringLiteral(" -> "))));
}

void JanStoriesRow::eachToolsKeyPicksIt()
{
    // Story: "I press T and I have the text frame tool, P and I am back on the
    // pointer." Every slot on the rail names a key in the specification, the
    // way Pinta's, Krita's and Inkscape's tools all have one.
    StoryWindow s(QStringLiteral("tool-keys"));
    QStringList wrong;
    // I is the Picture tool, which asks for its picture first (JAN-1051).
    QStringList seen;
    int files = 0;
    QTimer *answerer = s.answerDialogs({testPicture(QStringLiteral("keys.png"))}, &seen, &files);
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.key.isEmpty())
            continue;
        s.keys(QKeySequence(slot.key));
        const UiSpec::ToolSlot *picked = UiSpec::slotForTool(s.w.activeTool());
        if (!picked || picked->id != slot.id)
            wrong << QStringLiteral("%1 -> %2 (wanted %3)").arg(slot.key, s.w.activeTool(), slot.id);
        s.keys(QKeySequence(Qt::Key_Escape));
    }
    StoryWindow::finishDialogs(answerer);
    QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(QStringLiteral("; "))));
}

void JanStoriesRow::rotateToolDragTurnsTheObject()
{
    // Story: "I pick the Rotate tool, drag round my shape and it turns."
    StoryWindow s(QStringLiteral("rotate-tool"));
    Scene scene(&s.w);
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(150, 150, 200, 100));
    s.click(QPointF(250, 200));
    chooseTool(&s.w, QStringLiteral("rotate"));
    // From the right of the centre, a quarter turn round to below it.
    QVector<QPointF> arc;
    for (int i = 0; i <= 8; ++i) {
        const double a = qDegreesToRadians(i * 90.0 / 8);
        arc << QPointF(250, 200) + QPointF(qCos(a), qSin(a)) * 140;
    }
    s.stroke(arc);
    s.shot(QStringLiteral("after"));
    const double turned = s.pub()->object(id)->rotation;
    QVERIFY2(qAbs(turned) > 30, qPrintable(QString::number(turned)));
    s.undo();
    QVERIFY(near(s.pub()->object(id)->rotation, 0, 0.01));
}

void JanStoriesRow::tableToolDragsATable()
{
    // Story: "I pick the Table tool, drag a box, pick a format, and get a
    // table I can type in. It is still a table when I reopen."
    StoryWindow s(QStringLiteral("table"));
    chooseTool(&s.w, QStringLiteral("table"));
    QStringList seen;
    int files = 0;
    QTimer *answerer = s.answerDialogs({}, &seen, &files);
    s.drag(QPointF(80, 80), QPointF(380, 260));
    StoryWindow::finishDialogs(answerer);
    s.shot(QStringLiteral("after"));
    const PageObject *o = onlyObject(s.pub());
    QVERIFY2(o, qPrintable(seen.join(QStringLiteral(" -> "))));
    QCOMPARE(o->type, ObjectType::Table);
    s.canvas()->endTextEdit();
    const QString file = m_dir.filePath(QStringLiteral("table.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, { QCOMPARE(pub->objects().first().type, ObjectType::Table); });
}

void JanStoriesRow::pictureFrameToolDrawsAFrame()
{
    StoryWindow s(QStringLiteral("picture-frame"));
    chooseTool(&s.w, QStringLiteral("ellipse-frame"));
    s.drag(QPointF(100, 100), QPointF(260, 220));
    s.shot(QStringLiteral("after"));
    const PageObject *o = onlyObject(s.pub());
    QVERIFY(o);
    QCOMPARE(o->type, ObjectType::Picture);
    s.undo();
    QCOMPARE(s.pub()->objects().size(), 0);
}

void JanStoriesRow::pictureToolPlacesAPictureFromFile()
{
    // Story: "I pick the Picture tool, choose my photo in the file box, drag
    // where I want it, and there it is. It is still there after I reopen."
    StoryWindow s(QStringLiteral("picture"));
    const QString path = testPicture(QStringLiteral("place.png"), 400, 200);
    QStringList seen;
    int files = 0;
    QTimer *answerer = s.answerDialogs({path}, &seen, &files);
    chooseTool(&s.w, QStringLiteral("picture"));
    QTest::qWait(200);
    s.drag(QPointF(100, 100), QPointF(300, 200));
    StoryWindow::finishDialogs(answerer);
    s.shot(QStringLiteral("after"));
    const PageObject *o = onlyObject(s.pub());
    QVERIFY2(o, qPrintable(seen.join(QStringLiteral(" -> "))));
    QCOMPARE(o->type, ObjectType::Picture);
    QVERIFY2(isReddish(s.pixel(o->box.topLeft() + QPointF(10, 10))),
             qPrintable(describe(s.pixel(o->box.topLeft() + QPointF(10, 10)))));
    const QString file = m_dir.filePath(QStringLiteral("picture.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        QCOMPARE(pub->objects().size(), 1);
        QCOMPARE(pub->objects().first().type, ObjectType::Picture);
    });
}

void JanStoriesRow::transparencyToolDragFadesTheObject()
{
    // Story: "I pick the Transparency tool and drag across my shape. It fades
    // from solid to see-through." (Inkscape's gradient tool on opacity; Krita's
    // transparency mask.)
    StoryWindow s(QStringLiteral("transparency"));
    Scene scene(&s.w);
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 300, 150));
    s.pub()->setObjectFill({id}, Ink::Fill::solidRgb(Qt::red));
    s.w.undoStack()->clear();
    s.click(QPointF(250, 175));
    chooseTool(&s.w, QStringLiteral("transparency"));
    s.drag(QPointF(110, 175), QPointF(390, 175));
    s.shot(QStringLiteral("after"));
    QVERIFY(!s.pub()->object(id)->transparency.isNone());
    const QColor left = s.pixel(QPointF(120, 175));
    const QColor right = s.pixel(QPointF(380, 175));
    QVERIFY2(left != right, qPrintable(describe(left) + QStringLiteral(" / ") + describe(right)));
    s.undo();
    QVERIFY(s.pub()->object(id)->transparency.isNone());
}

void JanStoriesRow::connectorJoinsTwoShapesAndFollowsThem()
{
    // Story: "I pick the Connector, drag from one box to the other. When I
    // move a box, the line stays joined." That is what connectors are for in
    // PagePlus (X9 p. 63) and Inkscape's connector tool.
    StoryWindow s(QStringLiteral("connector"));
    Scene scene(&s.w);
    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 100, 80));
    const QString b = scene.shape(QStringLiteral("rectangle"), QRectF(350, 300, 100, 80));
    chooseTool(&s.w, QStringLiteral("connector"));
    s.drag(QPointF(150, 140), QPointF(400, 340));
    s.shot(QStringLiteral("after"));
    QCOMPARE(s.pub()->objects().size(), 3);
    const PageObject connector = s.pub()->objects().last();
    QCOMPARE(connector.type, ObjectType::Connector);
    const QRectF before = connector.box;
    QCOMPARE(connector.connector.startObject, a);
    QCOMPARE(connector.connector.endObject, b);
    chooseTool(&s.w, QStringLiteral("pointer"));
    // The far corner of the second box, clear of the connector that now lies
    // over its middle.
    s.click(QPointF(440, 372));
    QCOMPARE(s.canvas()->selection(), QStringList{b});
    s.drag(QPointF(440, 372), QPointF(440, 532));
    QVERIFY(near(s.pub()->object(b)->box.top(), 460, 4));
    s.shot(QStringLiteral("moved"));
    const QRectF after = s.pub()->object(connector.id)->box;
    QVERIFY2(after.bottom() > before.bottom() + 100,
             qPrintable(QStringLiteral("connector bottom %1 -> %2").arg(before.bottom()).arg(after.bottom())));
    // The arrow keys move the box too, and the line goes with it.
    s.keys(QKeySequence(Qt::Key_Down));
    QVERIFY2(s.pub()->object(connector.id)->box.bottom() > after.bottom(),
             qPrintable(QStringLiteral("connector bottom %1 -> %2 after a nudge")
                            .arg(after.bottom())
                            .arg(s.pub()->object(connector.id)->box.bottom())));
    // And undoing both puts the line back where it was drawn.
    s.undo();
    s.undo();
    QVERIFY(near(s.pub()->object(b)->box.top(), 300, 1));
    QCOMPARE(s.pub()->object(connector.id)->box, before);
}

void JanStoriesRow::qrCodeToolPlacesACode()
{
    StoryWindow s(QStringLiteral("qr-code"));
    chooseTool(&s.w, QStringLiteral("qr-code"));
    QStringList seen;
    int files = 0;
    QTimer *answerer = s.answerDialogs({}, &seen, &files);
    s.click(QPointF(200, 200));
    StoryWindow::finishDialogs(answerer);
    s.shot(QStringLiteral("after"));
    const PageObject *o = onlyObject(s.pub());
    QVERIFY2(o, qPrintable(seen.join(QStringLiteral(" -> "))));
    QCOMPARE(o->type, ObjectType::QrCode);
    s.undo();
    QCOMPARE(s.pub()->objects().size(), 0);
}

void JanStoriesRow::insertPictureFromFileMenu()
{
    // Story: "Insert > Picture > From File, I pick my photo, and it is on the
    // page, and still there after I reopen."
    StoryWindow s(QStringLiteral("insert-picture"));
    const QString path = testPicture(QStringLiteral("insert.png"), 400, 200);
    QStringList seen;
    int files = 0;
    QTimer *answerer = s.answerDialogs({path}, &seen, &files);
    QVERIFY(s.clickMenu(QStringLiteral("insert.picture.from-file")));
    StoryWindow::finishDialogs(answerer);
    // Some applications arm the pointer and wait for a click to place.
    if (s.pub()->objects().isEmpty())
        s.click(QPointF(150, 150));
    s.shot(QStringLiteral("after"));
    const PageObject *o = onlyObject(s.pub());
    QVERIFY2(o, qPrintable(seen.join(QStringLiteral(" -> "))));
    QCOMPARE(o->type, ObjectType::Picture);
    const QPointF inside = o->box.topLeft() + QPointF(o->box.width() / 4, o->box.height() / 4);
    QVERIFY2(isReddish(s.pixel(inside)), qPrintable(describe(s.pixel(inside))));
    s.undo();
    QCOMPARE(s.pub()->objects().size(), 0);
    s.redo();
    const QString file = m_dir.filePath(QStringLiteral("insert.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        QCOMPARE(pub->objects().size(), 1);
        QCOMPARE(pub->objects().first().type, ObjectType::Picture);
    });
}

void JanStoriesRow::lassoOverThePictureLeavesAFreehandArea()
{
    // Story (JAN-1054): "I pick the Lasso and draw a loop round part of the
    // banner, starting above it on the big 6. The ants follow my loop and stay
    // when I let go. Fill changes only inside it. Esc clears it." PhotoCraft's
    // Lasso selects the outline wherever the drag starts and keeps the part on
    // the canvas (engine-core selection_cmds.rs, lasso() -> polygon_selection()).
    StoryWindow s(QStringLiteral("lasso-pixels"));
    Scene scene(&s.w);
    s.canvas()->setViewOption(QStringLiteral("snapping"), false);
    // Jan's cover: a "6" whose box is far bigger than the page, and the banner
    // picture across the page. One point is one pixel of the banner: red top
    // left, blue bottom left.
    const QString six = scene.artisticText(QRectF(-300, -350, 1200, 1700), QStringLiteral("6"));
    QVERIFY(!six.isEmpty());
    const QString path = testPicture(QStringLiteral("banner.png"), 600, 200);
    const QString banner = scene.picture(path, QRectF(0, 500, 600, 200));
    s.settle();
    chooseTool(&s.w, QStringLiteral("lasso"));
    s.shot(QStringLiteral("before"));
    // An irregular loop that starts on the 6, above the banner.
    s.stroke({QPointF(100, 450), QPointF(175, 505), QPointF(250, 560), QPointF(215, 600),
              QPointF(180, 640), QPointF(120, 620), QPointF(60, 600), QPointF(80, 525),
              QPointF(100, 452)});
    s.shot(QStringLiteral("after"));

    CanvasView *canvas = s.canvas();
    QVERIFY2(canvas->hasPixelSelection(), qPrintable(canvas->selection().join(u',')));
    QCOMPARE(canvas->pixelSelectionPicture(), banner);
    QCOMPARE(canvas->selection(), QStringList{banner});
    const QPainterPath ants = canvas->pixelSelection();
    QVERIFY(ants.contains(QPointF(150, 580)));    // inside the loop
    QVERIFY(!ants.contains(QPointF(240, 630)));   // in its box, outside the loop
    QVERIFY(!ants.contains(QPointF(200, 520)));   // likewise
    QVERIFY(!ants.contains(QPointF(120, 480)));   // inside the loop, off the banner

    // Fill: green, only inside the loop.
    chooseTool(&s.w, QStringLiteral("fill"));
    QVERIFY(canvas->hasPixelSelection());
    canvas->setFillForeground(Ink::Colour::fromQColor(QColor(0, 200, 0)));
    s.w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Tolerance"))->setValue(0);
    s.click(QPointF(150, 560));
    s.shot(QStringLiteral("filled"));
    const auto bannerPixel = [&](const QPointF &page) {
        const PageObject *o = s.pub()->object(banner);
        return Doc::pictureBits(s.pub(), *o).image.pixelColor((page - o->box.topLeft()).toPoint());
    };
    QCOMPARE(bannerPixel(QPointF(150, 560)), QColor(0, 200, 0));
    QCOMPARE(bannerPixel(QPointF(120, 520)), QColor(0, 200, 0));
    QCOMPARE(bannerPixel(QPointF(200, 520)), QColor(255, 0, 0));   // in the box, not the loop
    QCOMPARE(bannerPixel(QPointF(40, 560)), QColor(255, 0, 0));    // left of the loop
    QVERIFY2(!isReddish(s.pixel(QPointF(150, 560))), qPrintable(describe(s.pixel(QPointF(150, 560)))));
    QVERIFY2(isReddish(s.pixel(QPointF(200, 520))), qPrintable(describe(s.pixel(QPointF(200, 520)))));
    s.undo();
    QCOMPARE(bannerPixel(QPointF(150, 560)), QColor(255, 0, 0));

    // Esc clears the ants.
    s.keys(QKeySequence(Qt::Key_Escape));
    s.shot(QStringLiteral("cleared"));
    QVERIFY(!canvas->hasPixelSelection());
}

void JanStoriesRow::polygonalLassoClicksCornerToCorner()
{
    // Story (JAN-1060): "I pick the Polygonal Lasso from the Pointer flyout and
    // click from corner to corner round part of the banner, starting above it
    // on the big 6. I put one corner in the wrong place and Backspace takes it
    // back. When I come back to the first corner the cursor shows a ring, and
    // that click closes it. The ants have straight sides and Fill changes only
    // inside them. A half-drawn outline goes with Esc and leaves nothing to
    // undo." PhotoCraft's Polygonal Lasso, craft-libs polygon.rs and draft.rs.
    StoryWindow s(QStringLiteral("polygonal-lasso"));
    Scene scene(&s.w);
    s.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QString six = scene.artisticText(QRectF(-300, -350, 1200, 1700), QStringLiteral("6"));
    QVERIFY(!six.isEmpty());
    const QString path = testPicture(QStringLiteral("banner.png"), 600, 200);
    const QString banner = scene.picture(path, QRectF(0, 500, 600, 200));
    s.settle();
    chooseTool(&s.w, QStringLiteral("polygonal-lasso"));
    CanvasView *canvas = s.canvas();
    s.shot(QStringLiteral("before"));

    // Four corners, the first on the 6 above the banner, and one mistake.
    s.click(QPointF(100, 450));
    s.click(QPointF(250, 560));
    s.click(QPointF(400, 520));                  // wrong
    s.keys(QKeySequence(Qt::Key_Backspace));
    QCOMPARE(canvas->polygonCorners().size(), 2);
    QVERIFY(s.pub()->object(banner) && s.pub()->object(six));
    s.click(QPointF(180, 640));
    s.click(QPointF(60, 600));
    QCOMPARE(canvas->polygonCorners().size(), 4);
    const QPoint first = s.at(QPointF(100, 450)) + QPoint(1, 1);
    QTest::mouseMove(canvas->viewport(), first);
    s.settle();
    QCOMPARE(canvas->cursorName(), QStringLiteral("polygonal-lasso-close"));
    s.shot(QStringLiteral("closing"));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, first);
    s.settle();
    s.shot(QStringLiteral("after"));

    QVERIFY(canvas->polygonCorners().isEmpty());
    QVERIFY2(canvas->hasPixelSelection(), qPrintable(canvas->selection().join(u',')));
    QCOMPARE(canvas->pixelSelectionPicture(), banner);
    const QPainterPath ants = canvas->pixelSelection();
    QVERIFY(ants.contains(QPointF(150, 580)));    // inside the outline
    QVERIFY(!ants.contains(QPointF(240, 630)));   // in its box, outside it
    QVERIFY(!ants.contains(QPointF(200, 520)));   // above its top side
    QVERIFY(!ants.contains(QPointF(120, 480)));   // inside it, off the banner
    QVERIFY(!ants.contains(QPointF(275, 570)));   // what the wrong corner would have taken

    // Fill: green, only inside.
    chooseTool(&s.w, QStringLiteral("fill"));
    canvas->setFillForeground(Ink::Colour::fromQColor(QColor(0, 200, 0)));
    s.w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Tolerance"))->setValue(0);
    s.click(QPointF(150, 560));
    s.shot(QStringLiteral("filled"));
    const auto bannerPixel = [&](const QPointF &page) {
        const PageObject *o = s.pub()->object(banner);
        return Doc::pictureBits(s.pub(), *o).image.pixelColor((page - o->box.topLeft()).toPoint());
    };
    QCOMPARE(bannerPixel(QPointF(150, 560)), QColor(0, 200, 0));
    QCOMPARE(bannerPixel(QPointF(120, 520)), QColor(0, 200, 0));
    QCOMPARE(bannerPixel(QPointF(200, 520)), QColor(255, 0, 0));
    QCOMPARE(bannerPixel(QPointF(40, 560)), QColor(255, 0, 0));
    QVERIFY2(!isReddish(s.pixel(QPointF(150, 560))), qPrintable(describe(s.pixel(QPointF(150, 560)))));
    QVERIFY2(isReddish(s.pixel(QPointF(200, 520))), qPrintable(describe(s.pixel(QPointF(200, 520)))));
    s.undo();
    QCOMPARE(bannerPixel(QPointF(150, 560)), QColor(255, 0, 0));

    // A half-drawn outline: Esc drops it, the ants stay, nothing to undo.
    chooseTool(&s.w, QStringLiteral("polygonal-lasso"));
    const int steps = s.w.undoStack()->count();
    s.click(QPointF(300, 520));
    s.click(QPointF(450, 520));
    s.keys(QKeySequence(Qt::Key_Escape));
    QVERIFY(canvas->polygonCorners().isEmpty());
    QVERIFY(canvas->hasPixelSelection());
    QCOMPARE(s.w.undoStack()->count(), steps);

    // And a second Esc clears the ants.
    s.keys(QKeySequence(Qt::Key_Escape));
    s.shot(QStringLiteral("cleared"));
    QVERIFY(!canvas->hasPixelSelection());
}

void JanStoriesRow::fillOnAPictureHasASmoothEdgeAndFillsTransparency()
{
    // Story (JAN-1058): "I fill round a drawing in a picture and the new
    // colour has a smooth edge against the line, not a jagged one. I click
    // the see-through part and all of it fills, not just a patch." The rules
    // are PhotoCraft's paint bucket (algo selection.rs fringe_coverage and
    // MatchRule::Bucket, paint.rs bucket_find and rim_ring).
    StoryWindow s(QStringLiteral("fill-antialias"));
    Scene scene(&s.w);
    s.canvas()->setViewOption(QStringLiteral("snapping"), false);
    // 200×100 pixels at one point each. The left half is white round an
    // anti-aliased black disc; the right half is transparent, hiding red in
    // its first 50 columns and blue in its last 50, as an erased picture does.
    QImage drawn(200, 100, QImage::Format_ARGB32);
    for (int y = 0; y < 100; ++y)
        for (int x = 0; x < 200; ++x)
            drawn.setPixel(x, y, x < 100 ? qRgb(255, 255, 255)
                                 : x < 150 ? qRgba(255, 0, 0, 0)
                                           : qRgba(0, 0, 255, 0));
    {
        QPainter p(&drawn);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::black);
        p.drawEllipse(QPointF(50, 50), 30.5, 30.5);
    }
    const QString path = m_dir.filePath(QStringLiteral("drawing.png"));
    QVERIFY(drawn.save(path));
    const QString id = scene.picture(path, QRectF(50, 50, 200, 100));
    QVERIFY(!id.isEmpty());
    s.settle();
    const auto bits = [&] { return Doc::pictureBits(s.pub(), *s.pub()->object(id)).image; };
    const QImage before = bits().convertToFormat(QImage::Format_ARGB32);
    // The disc's soft edge: grey pixels touching the white, light enough
    // (above 39) for the fringe to reach.
    QVector<QPoint> edge;
    for (int y = 1; y < 99; ++y)
        for (int x = 1; x < 99; ++x) {
            const QRgb c = before.pixel(x, y);
            if (qRed(c) <= 39 || qRed(c) >= 255)
                continue;
            bool touchesWhite = false;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    touchesWhite = touchesWhite || before.pixel(x + dx, y + dy) == qRgb(255, 255, 255);
            if (touchesWhite)
                edge.append(QPoint(x, y));
        }
    QVERIFY2(edge.size() > 20, qPrintable(QString::number(edge.size())));

    chooseTool(&s.w, QStringLiteral("fill"));
    auto *antiAlias = s.w.findChild<QToolButton *>(QStringLiteral("context:Anti-alias"));
    QVERIFY(antiAlias);
    QVERIFY(antiAlias->isCheckable() && antiAlias->isChecked()); // on by default
    QVERIFY(s.canvas()->fillAntiAlias());
    s.canvas()->setFillForeground(Ink::Colour::fromQColor(QColor(0, 200, 0)));
    s.w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Tolerance"))->setValue(0);
    s.shot(QStringLiteral("before"));

    // Fill the white: every grey edge pixel is blended toward the green, the
    // disc's black middle is not touched.
    s.click(QPointF(55, 55));
    s.shot(QStringLiteral("smooth"));
    QImage after = bits().convertToFormat(QImage::Format_ARGB32);
    QCOMPARE(after.pixelColor(5, 5), QColor(0, 200, 0));
    QCOMPARE(after.pixel(50, 50), qRgb(0, 0, 0));
    int blended = 0;
    for (const QPoint &pt : edge) {
        const QRgb was = before.pixel(pt);
        const QRgb now = after.pixel(pt);
        if (now != was && qGreen(now) > qRed(now) && now != qRgb(0, 200, 0))
            ++blended;
    }
    QCOMPARE(blended, edge.size());
    s.undo();
    QVERIFY(bits().convertToFormat(QImage::Format_ARGB32) == before);

    // With Anti-alias off the same click leaves the old stair-step.
    antiAlias->click();
    QVERIFY(!s.canvas()->fillAntiAlias());
    s.click(QPointF(55, 55));
    s.shot(QStringLiteral("jagged"));
    after = bits().convertToFormat(QImage::Format_ARGB32);
    for (const QPoint &pt : edge)
        QCOMPARE(after.pixel(pt), before.pixel(pt));
    s.undo();
    antiAlias->click();
    QVERIFY(s.canvas()->fillAntiAlias());

    // The hidden colours are really there to trip over.
    QCOMPARE(before.pixel(120, 50), qRgba(255, 0, 0, 0));
    QCOMPARE(before.pixel(175, 50), qRgba(0, 0, 255, 0));

    // Not selected, the picture's transparency is a window onto the page
    // under it, and a click there is not the picture's.
    s.canvas()->setSelection({});
    QCOMPARE(s.canvas()->fillTargetAt(QPointF(50 + 120, 50 + 50)).part,
             CanvasView::FillTarget::Part::Page);

    // Selected — the picture being worked on, as the earlier click made it —
    // a click on the transparent half fills all of it, across the line where
    // the hidden red turns to hidden blue; the white beside it stays white.
    s.canvas()->setSelection({id});
    QCOMPARE(s.canvas()->fillTargetAt(QPointF(50 + 120, 50 + 50)).part,
             CanvasView::FillTarget::Part::Picture);
    s.click(QPointF(50 + 120, 50 + 50));
    s.shot(QStringLiteral("transparent"));
    after = bits().convertToFormat(QImage::Format_ARGB32);
    QCOMPARE(after.pixelColor(120, 50), QColor(0, 200, 0));
    QCOMPARE(after.pixelColor(175, 50), QColor(0, 200, 0));
    QCOMPARE(after.pixelColor(199, 99), QColor(0, 200, 0));
    QCOMPARE(after.pixel(99, 50), qRgb(255, 255, 255));
    s.undo();
    QVERIFY(bits().convertToFormat(QImage::Format_ARGB32) == before);
}

// JAN-1055: Jan, 28 Dec, *"the text box is way too flakey and incomplete. Fix
// it."* One story per thing he found, told the way he did it -- the Artistic
// Text tool, a click, typing -- and then each of the five checked against
// Ctrl+Z, Ctrl+Y and a save and reopen.

namespace {

/** The story the one text object on the page holds. */
const Text::Story *onlyStory(Doc::Publication *pub)
{
    const PageObject *o = onlyObject(pub);
    return o ? pub->story(o->storyId) : nullptr;
}

/** Where on the page the character at @a offset of paragraph @a paragraph is
 *  drawn: half-way along it, half-way up its line. Where a person aims. */
QPointF letterAt(Doc::Publication *pub, const QString &storyId, int paragraph, int offset)
{
    const Text::Result &laid = pub->layoutFor(storyId);
    const QRectF left = Text::caretRect(laid, Text::Caret{paragraph, offset});
    const QRectF right = Text::caretRect(laid, Text::Caret{paragraph, offset + 1});
    return QPointF((left.center().x() + right.center().x()) / 2, left.center().y());
}

QString selectedText(CanvasView *canvas, Doc::Publication *pub)
{
    TextEditor *text = canvas->textEditor();
    if (!text || !text->isActive())
        return QStringLiteral("<not editing>");
    const Text::Story *story = pub->story(text->storyId());
    return story ? story->textOf(text->selection()) : QStringLiteral("<no story>");
}

/** @a clicks clicks at @a page, close enough together to be one burst --
 *  sent through the window, because only clicks that go out through QPA are
 *  turned into double-clicks by QGuiApplication, as a real mouse's are. 10 ms
 *  apart on QTest's synthetic clock (see text.cpp's click ladder, JAN-931). */
void clickBurst(StoryWindow &s, const QPointF &page, int clicks)
{
    QWindow *window = s.w.windowHandle();
    const QPoint at = window->mapFromGlobal(s.canvas()->viewport()->mapToGlobal(s.at(page)));
    for (int i = 0; i < clicks; ++i) {
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, at, 9);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, at, 1);
        QApplication::processEvents();
    }
    // And a pause the length of a burst, so the next gesture starts afresh.
    QTest::mouseMove(window, at, QApplication::doubleClickInterval() + 100);
    s.settle();
}

/** The height of the first line @a id's text is set in, or -1. */
double firstLineHeight(Doc::Publication *pub, const QString &id)
{
    const PageObject *o = pub->object(id);
    const Text::FrameResult *laid = o ? pub->layoutFor(o->storyId).frame(id) : nullptr;
    return laid && !laid->lines.isEmpty() ? laid->lines.first().rect().height() : -1.0;
}

/** Pick Artistic Text, click on the page and type @a words -- Jan's way in. */
QString typeArtisticText(StoryWindow &s, WindowTest *t, const QString &words)
{
    Q_UNUSED(t);
    s.w.setTool(QStringLiteral("artistic-text"));
    s.click(QPointF(120, 150));
    s.type(words);
    const PageObject *o = onlyObject(s.pub());
    return o ? o->id : QString();
}

} // namespace

class JanTextBoxRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void shiftArrowsSelectTheLettersBeforeTheCaret();
    void doubleClickSelectsAWordTripleClickTheLine();
    void theCharacterPanelSizeResizesTheText();
    void dragMovesArtisticTextWithThePointer();
    void aPressInALettersHoleTakesTheText();
    void theFrameTextToolDrawsAFrameThatWraps();
    void convertAFrameToArtisticTextAndBack();
    void anArtisticTextLeftEmptyIsNotLeftOnThePage();
    void cutCopyAndPasteWordsInsideTheText();
    void alignTheLinesFromTheParagraphPanelAndTheMenu();
    void lineSpacingFromTheParagraphPanelSpreadsTheLines();
    void aSwatchColoursOnlyTheSelectedLetters();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(JanTextBoxRow, "stories/JanTextBoxRow", 2510, 12);

void JanTextBoxRow::shiftArrowsSelectTheLettersBeforeTheCaret()
{
    // Story: "I type Hello world, hold Shift and press Left five times, and
    // world is selected. Ctrl+Shift+Left takes a word at a time, Shift+Home
    // the whole line. What I type next replaces the selection."
    StoryWindow s(QStringLiteral("jan1055-shift-select"));
    QVERIFY(!typeArtisticText(s, this, QStringLiteral("Hello world")).isEmpty());
    QVERIFY(s.canvas()->isEditingText());
    // The tool's 28 pt (a click is a 40 pt high box, and the type is 0.7 of
    // it) and not the 11 pt body default.
    {
        const Text::Story *story = onlyStory(s.pub());
        QCOMPARE(s.pub()->textStyles().resolve(*story, story->paragraphs.at(0),
                                               story->paragraphs.at(0).formatAt(0)).size,
                 28.0);
    }
    // And still the Artistic Text tool: the caret is in the text.
    QCOMPARE(s.w.activeTool(), QStringLiteral("artistic-text"));

    for (int i = 0; i < 5; ++i)
        s.keys(QKeySequence(Qt::SHIFT | Qt::Key_Left));
    s.shot(QStringLiteral("shift-left"));
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("world"));
    s.keys(QKeySequence(Qt::SHIFT | Qt::Key_Right));
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("orld"));

    s.keys(QKeySequence(Qt::Key_End));
    s.keys(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Left));
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("world"));
    s.keys(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Left));
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("Hello world"));

    s.keys(QKeySequence(Qt::Key_Home));
    s.keys(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Right));
    QVERIFY2(selectedText(s.canvas(), s.pub()).startsWith(QStringLiteral("Hello")),
             qPrintable(selectedText(s.canvas(), s.pub())));
    s.keys(QKeySequence(Qt::SHIFT | Qt::Key_End));
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("Hello world"));
    s.keys(QKeySequence(Qt::Key_End));
    s.keys(QKeySequence(Qt::SHIFT | Qt::Key_Home));
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("Hello world"));

    // Shift+Backspace selects all the text and deletes nothing: Jan asked for
    // it as his way to select while typing (JAN-1150).
    s.keys(QKeySequence(Qt::Key_End));
    s.keys(QKeySequence(Qt::SHIFT | Qt::Key_Backspace));
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello world"));
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("Hello world"));
    // Backspace on its own still deletes, one undo.
    s.keys(QKeySequence(Qt::Key_End));
    s.keys(QKeySequence(Qt::Key_Backspace));
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello worl"));
    s.undo();
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello world"));
    // Ctrl+Z while typing leaves the caret in the text, as every editor does.
    QVERIFY2(s.canvas()->isEditingText(), "Ctrl+Z threw the caret out of the text");
    // And Ctrl+Backspace takes the whole word, as Ctrl+Left walks over it.
    s.keys(QKeySequence(Qt::Key_End));
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_Backspace));
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello "));
    s.undo();
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello world"));

    // Two lines, and Shift+Up reaches the first.
    s.keys(QKeySequence(Qt::Key_End));
    s.keys(QKeySequence(Qt::Key_Return));
    s.type(QStringLiteral("again"));
    s.keys(QKeySequence(Qt::SHIFT | Qt::Key_Up));
    TextEditor *text = s.canvas()->textEditor();
    QCOMPARE(text->selection().from.paragraph, 0);
    QCOMPARE(text->selection().to.paragraph, 1);
    s.keys(QKeySequence(Qt::SHIFT | Qt::Key_Down));
    QVERIFY(!text->hasSelection());

    // Select "world" and type over it; Ctrl+Z gives it back, Ctrl+Y takes it
    // away again.
    s.keys(QKeySequence(Qt::Key_Up));
    s.keys(QKeySequence(Qt::Key_End));
    s.keys(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Left));
    s.type(QStringLiteral("Jan"));
    s.shot(QStringLiteral("typed-over"));
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello Jan\nagain"));
    s.keys(QKeySequence(Qt::Key_Escape));
    s.undo();
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello world\nagain"));
    s.redo();
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello Jan\nagain"));

    const QString file = m_dir.filePath(QStringLiteral("jan1055-shift.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        QCOMPARE(pub->objects().size(), 1);
        QCOMPARE(pub->story(pub->objects().first().storyId)->plainText(),
                 QStringLiteral("Hello Jan\nagain"));
    });
}

void JanTextBoxRow::doubleClickSelectsAWordTripleClickTheLine()
{
    // Story: "I double-click a word and it is selected; three clicks take the
    // line; a drag takes what I drag over." With the text tool still in hand
    // straight after typing, and again after picking the tool afresh.
    StoryWindow s(QStringLiteral("jan1055-double-click"));
    const QString id = typeArtisticText(s, this, QStringLiteral("Hello world"));
    QVERIFY(!id.isEmpty());
    const QString storyId = s.pub()->object(id)->storyId;
    const QPointF w = letterAt(s.pub(), storyId, 0, 8); // the r of world
    const QPointF h = letterAt(s.pub(), storyId, 0, 1); // the e of Hello

    clickBurst(s, w, 2);
    s.shot(QStringLiteral("double"));
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("world"));

    // Three clicks take the line.
    clickBurst(s, w, 3);
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("Hello world"));

    // Finish, then come back with the Artistic Text tool: the same again --
    // the first click of the two is the one that puts the caret in.
    s.keys(QKeySequence(Qt::Key_Escape));
    QVERIFY(!s.canvas()->isEditingText());
    s.w.setTool(QStringLiteral("artistic-text"));
    clickBurst(s, h, 2);
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("Hello"));

    // A drag with the text tool selects what it crosses -- and does not move
    // the box. From a caret: a press inside a selection drags the selected
    // text instead, as it does in every editor.
    clickBurst(s, w, 1);
    const QRectF box = s.pub()->object(id)->box;
    s.drag(letterAt(s.pub(), storyId, 0, 0) - QPointF(1, 0), letterAt(s.pub(), storyId, 0, 3));
    s.shot(QStringLiteral("drag-range"));
    QVERIFY2(selectedText(s.canvas(), s.pub()).startsWith(QStringLiteral("Hel")),
             qPrintable(selectedText(s.canvas(), s.pub())));
    QCOMPARE(s.pub()->object(id)->box, box);

    // And a single click is a caret again.
    clickBurst(s, w, 1);
    QVERIFY(!s.canvas()->textEditor()->hasSelection());
}

void JanTextBoxRow::theCharacterPanelSizeResizesTheText()
{
    // Story: "I pick a new size in the text panel and the text changes size --
    // the letters I selected, or all of it when I have the box selected."
    StoryWindow s(QStringLiteral("jan1055-size"));
    const QString id = typeArtisticText(s, this, QStringLiteral("Hello world"));
    QVERIFY(!id.isEmpty());
    const QString storyId = s.pub()->object(id)->storyId;
    s.showPanel(QStringLiteral("character"));
    auto *size = s.w.findChild<QDoubleSpinBox *>(QStringLiteral("panel:character:Size"));
    QVERIFY(size);
    const auto setSize = [&](double points) {
        QVERIFY(size->isEnabled());
        size->setFocus();
        size->selectAll();
        QTest::keyClicks(size, QString::number(points));
        QTest::keyClick(size, Qt::Key_Return);
        s.settle();
    };
    const auto sizeAt = [&](int offset) {
        const Text::Story *story = s.pub()->story(storyId);
        return s.pub()->textStyles().resolve(*story, story->paragraphs.at(0),
                                             story->paragraphs.at(0).formatAt(offset)).size;
    };

    // Letters first: "Hello" selected, 60 pt.
    s.canvas()->viewport()->setFocus();
    s.keys(QKeySequence(Qt::Key_Home));
    s.keys(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Right));
    QVERIFY(s.canvas()->isEditingText());
    const double was = sizeAt(8);
    setSize(60);
    s.shot(QStringLiteral("selected-60"));
    QCOMPARE(sizeAt(0), 60.0);
    QCOMPARE(sizeAt(8), was);

    // Then the box: Escape, click it with the Pointer, 30 pt for all of it.
    s.keys(QKeySequence(Qt::Key_Escape));
    s.w.setTool(QStringLiteral("pointer"));
    s.canvas()->setSelection({id});
    s.settle();
    QVERIFY(!s.canvas()->isEditingText());
    const double lineBefore = firstLineHeight(s.pub(), id);
    QVERIFY(lineBefore > 0);
    setSize(30);
    s.shot(QStringLiteral("box-30"));
    QCOMPARE(sizeAt(0), 30.0);
    QCOMPARE(sizeAt(8), 30.0);
    const double lineAfter = firstLineHeight(s.pub(), id);
    QVERIFY2(lineAfter < lineBefore, qPrintable(QStringLiteral("%1 -> %2").arg(lineBefore).arg(lineAfter)));
    QCOMPARE(size->value(), 30.0);

    s.undo();
    QCOMPARE(sizeAt(0), 60.0);
    s.redo();
    QCOMPARE(sizeAt(8), 30.0);
    const QString file = m_dir.filePath(QStringLiteral("jan1055-size.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        const Text::Story *story = pub->story(pub->objects().first().storyId);
        QCOMPARE(pub->textStyles().resolve(*story, story->paragraphs.at(0),
                                           story->paragraphs.at(0).formatAt(8)).size, 30.0);
    });
}

void JanTextBoxRow::dragMovesArtisticTextWithThePointer()
{
    // Story: "I type my headline, take the Pointer and drag it somewhere
    // else." Straight after typing -- the caret still in it -- and again
    // later when it is just an object on the page.
    StoryWindow s(QStringLiteral("jan1055-drag"));
    const QString id = typeArtisticText(s, this, QStringLiteral("Hello"));
    QVERIFY(!id.isEmpty());
    const QString storyId = s.pub()->object(id)->storyId;
    s.w.undoStack()->breakMerge();
    s.w.setTool(QStringLiteral("pointer"));
    const QRectF start = s.pub()->object(id)->box;
    s.drag(letterAt(s.pub(), storyId, 0, 1), letterAt(s.pub(), storyId, 0, 1) + QPointF(80, 60));
    s.shot(QStringLiteral("moved-while-editing"));
    QRectF moved = s.pub()->object(id)->box;
    QVERIFY2(near(moved.x(), start.x() + 80, 4) && near(moved.y(), start.y() + 60, 4),
             qPrintable(QStringLiteral("%1,%2 -> %3,%4")
                            .arg(start.x()).arg(start.y()).arg(moved.x()).arg(moved.y())));
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello"));

    s.keys(QKeySequence(Qt::Key_Escape));
    s.keys(QKeySequence(Qt::Key_Escape));
    const QRectF second = s.pub()->object(id)->box;
    // On the stem of the first l: artistic text is picked up by its letters,
    // not by the hole in an e (JAN-1031).
    s.drag(letterAt(s.pub(), storyId, 0, 2), letterAt(s.pub(), storyId, 0, 2) + QPointF(-40, 30));
    moved = s.pub()->object(id)->box;
    QVERIFY2(near(moved.x(), second.x() - 40, 4) && near(moved.y(), second.y() + 30, 4),
             qPrintable(QStringLiteral("%1,%2").arg(moved.x()).arg(moved.y())));

    s.undo();
    QCOMPARE(s.pub()->object(id)->box, second);
    s.redo();
    QCOMPARE(s.pub()->object(id)->box, moved);
    const QString file = m_dir.filePath(QStringLiteral("jan1055-drag.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, { QCOMPARE(pub->objects().first().box, moved); });
}

void JanTextBoxRow::aPressInALettersHoleTakesTheText()
{
    // Story: "I type my headline and want to pick it up again. I press in the
    // middle of the o, or between two letters, and that is the text -- I do
    // not have to find a stroke of a letter." (JAN-1072). Jan's 1322pt "6"
    // still lets a click through its hole: that is JAN-1031's test in
    // text.cpp, and the line there is far taller than an inch on screen.
    StoryWindow s(QStringLiteral("jan1072-letter-hole"));
    const QString id = typeArtisticText(s, this, QStringLiteral("Hello"));
    QVERIFY(!id.isEmpty());
    const QString storyId = s.pub()->object(id)->storyId;
    s.keys(QKeySequence(Qt::Key_Escape));
    s.keys(QKeySequence(Qt::Key_Escape));
    s.w.undoStack()->breakMerge();
    QVERIFY(!s.canvas()->isEditingText());

    // The hole of the o: half-way between its top and bottom strokes, down
    // the middle of the letter. Not ink -- by the letters alone it misses.
    const PageObject *o = s.pub()->object(id);
    const Text::FrameResult *laid = s.pub()->layoutFor(storyId).frame(id);
    QVERIFY(laid && laid->lines.size() == 1);
    const Text::Line &line = laid->lines.first();
    const QPainterPath letters = Text::glyphOutline(line);
    const double ox = letterAt(s.pub(), storyId, 0, 4).x();
    const QRectF stroke =
        letters.intersected(QPainterPath([&] {
                   QPainterPath p;
                   p.addRect(QRectF(ox - 0.25, line.top, 0.5, line.height));
                   return p;
               }()))
            .boundingRect();
    QVERIFY(!stroke.isEmpty());
    const QPointF hole(ox, stroke.center().y());
    QVERIFY2(!s.pub()->hits(*o, hole), "the middle of the o is on its ink");
    // Between the l and the o, on the line.
    const QPointF gap(Text::caretRect(s.pub()->layoutFor(storyId), Text::Caret{0, 4}).center().x(),
                      hole.y());

    s.w.setTool(QStringLiteral("pointer"));
    s.canvas()->setSelection({});
    s.click(hole);
    s.shot(QStringLiteral("pointer-in-the-o"));
    QCOMPARE(s.canvas()->selection(), QStringList{id});
    // That click handed over to the Text tool (JAN-1150): the Pointer again.
    s.w.setTool(QStringLiteral("pointer"));
    s.canvas()->setSelection({});
    s.click(gap);
    QCOMPARE(s.canvas()->selection(), QStringList{id});

    // Dragged from the hole, it moves.
    s.w.setTool(QStringLiteral("pointer"));
    s.canvas()->setSelection({});
    const QRectF start = s.pub()->object(id)->box;
    s.drag(hole, hole + QPointF(60, 40));
    s.shot(QStringLiteral("dragged-by-the-o"));
    const QRectF moved = s.pub()->object(id)->box;
    QVERIFY2(near(moved.x(), start.x() + 60, 4) && near(moved.y(), start.y() + 40, 4),
             qPrintable(QStringLiteral("%1,%2 -> %3,%4")
                            .arg(start.x()).arg(start.y()).arg(moved.x()).arg(moved.y())));

    // The Artistic Text tool in the same hole edits this text, and does not
    // start a second one.
    s.canvas()->setSelection({});
    s.w.setTool(QStringLiteral("artistic-text"));
    s.click(hole + QPointF(60, 40));
    QVERIFY(s.canvas()->isEditingText());
    QCOMPARE(s.pub()->objects().size(), 1);
    QCOMPARE(s.canvas()->textEditor()->storyId(), storyId);
    s.keys(QKeySequence(Qt::Key_Escape));
    s.keys(QKeySequence(Qt::Key_Escape));

    s.undo();
    QCOMPARE(s.pub()->object(id)->box, start);
    s.redo();
    QCOMPARE(s.pub()->object(id)->box, moved);
}

void JanTextBoxRow::theFrameTextToolDrawsAFrameThatWraps()
{
    // Story: "I click the Frame Text tool on the left, drag a frame, type a
    // long sentence and it wraps inside the frame. Dragging a side handle
    // makes the frame wider and the lines longer."
    StoryWindow s(QStringLiteral("jan1055-frame-text"));
    QToolButton *rail = railButton(&s.w, QStringLiteral("frame-text"));
    QVERIFY(rail);
    QVERIFY2(rail->isEnabled(), "the Frame Text tool is greyed out");
    QTest::mouseClick(rail, Qt::LeftButton);
    s.settle();
    QCOMPARE(s.w.activeTool(), QStringLiteral("frame-text"));
    s.drag(QPointF(100, 100), QPointF(260, 300));
    QVERIFY(s.canvas()->isEditingText());
    const QString words = QStringLiteral(
        "The quick brown fox jumps over the lazy dog and keeps on running");
    s.type(words);
    s.shot(QStringLiteral("typed"));
    const PageObject *o = onlyObject(s.pub());
    QVERIFY(o);
    QCOMPARE(o->type, ObjectType::TextFrame);
    const QString id = o->id;
    const QString storyId = o->storyId;
    QCOMPARE(s.pub()->story(storyId)->plainText(), words);
    const int narrowLines = s.pub()->layoutFor(storyId).frame(id)->lines.size();
    QVERIFY2(narrowLines >= 2, qPrintable(QString::number(narrowLines)));
    for (const Text::Line &line : s.pub()->layoutFor(storyId).frame(id)->lines)
        QVERIFY(line.rect().right() <= o->box.right() + 0.5);

    // The right-hand side handle, dragged out with the Pointer.
    s.keys(QKeySequence(Qt::Key_Escape));
    s.w.setTool(QStringLiteral("pointer"));
    s.canvas()->setSelection({id});
    s.settle();
    const QRectF box = s.pub()->object(id)->box;
    s.drag(QPointF(box.right(), box.center().y()), QPointF(box.right() + 250, box.center().y()));
    s.shot(QStringLiteral("wider"));
    const QRectF wider = s.pub()->object(id)->box;
    QVERIFY2(near(wider.width(), box.width() + 250, 4), qPrintable(QString::number(wider.width())));
    QVERIFY(s.pub()->layoutFor(storyId).frame(id)->lines.size() < narrowLines);

    s.undo();
    QCOMPARE(s.pub()->object(id)->box, box);
    s.redo();
    QCOMPARE(s.pub()->object(id)->box, wider);
    const QString file = m_dir.filePath(QStringLiteral("jan1055-frame.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        QCOMPARE(pub->objects().first().type, ObjectType::TextFrame);
        QCOMPARE(pub->story(pub->objects().first().storyId)->plainText(), words);
        QCOMPARE(pub->objects().first().box, wider);
    });
}

void JanTextBoxRow::convertAFrameToArtisticTextAndBack()
{
    // Story (JAN-1070): "I have a frame of text and want it as artistic text,
    // so I pick Convert To on the bar and choose Artistic Text. The lines stay
    // where they were. Then Tools > Convert to > Text Frame turns it back, and
    // nothing wraps that did not wrap before."
    StoryWindow s(QStringLiteral("jan1070-convert"));
    s.w.setTool(QStringLiteral("frame-text"));
    s.drag(QPointF(100, 100), QPointF(260, 300));
    const QString words = QStringLiteral(
        "The quick brown fox jumps over the lazy dog and keeps on running");
    s.type(words);
    const PageObject *o = onlyObject(s.pub());
    QVERIFY(o);
    QCOMPARE(o->type, ObjectType::TextFrame);
    const QString id = o->id;
    const QString storyId = o->storyId;
    const int lines = s.pub()->layoutFor(storyId).frame(id)->lines.size();
    QVERIFY2(lines >= 3, qPrintable(QString::number(lines)));
    const double firstBaseline = s.pub()->layoutFor(storyId).frame(id)->lines.first().baseline;
    s.keys(QKeySequence(Qt::Key_Escape));
    s.w.setTool(QStringLiteral("pointer"));
    s.canvas()->setSelection({id});
    s.settle();
    s.shot(QStringLiteral("frame"));

    // §9.2's Convert To on the bar, which drops down Tools > Convert to.
    QToolButton *convert =
        s.w.findChild<QToolButton *>(QStringLiteral("context:Convert To"));
    QVERIFY2(convert && convert->isVisible() && convert->isEnabled(),
             "Convert To is not on the bar for a selected frame");
    QAction *toArtistic = s.w.action(QStringLiteral("tools.convert-to.artistic-text"));
    QVERIFY(toArtistic);
    QVERIFY(convert->menu() && convert->menu()->actions().contains(toArtistic));
    bool picked = false;
    QTimer pick;
    pick.setInterval(20);
    QObject::connect(&pick, &QTimer::timeout, [&] {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu)
            return;
        pick.stop();
        picked = true;
        QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier,
                          menu->actionGeometry(toArtistic).center());
    });
    pick.start();
    QTest::mouseClick(convert, Qt::LeftButton);
    QTRY_VERIFY(picked);
    s.settle();
    s.shot(QStringLiteral("artistic"));

    o = s.pub()->object(id);
    QCOMPARE(o->type, ObjectType::ArtisticText);
    QCOMPARE(o->storyId, storyId);
    QString text = s.pub()->story(storyId)->plainText();
    QCOMPARE(text.count(Text::lineBreak()), lines - 1);
    QCOMPARE(QString(text).replace(Text::lineBreak(), QLatin1Char(' ')), words);
    QCOMPARE(s.pub()->layoutFor(storyId).frame(id)->lines.size(), lines);
    QVERIFY(near(s.pub()->layoutFor(storyId).frame(id)->lines.first().baseline, firstBaseline, 0.6));
    const QRectF artistic = o->box;

    s.undo();
    QCOMPARE(s.pub()->object(id)->type, ObjectType::TextFrame);
    QCOMPARE(s.pub()->story(storyId)->plainText(), words);
    s.redo();
    QCOMPARE(s.pub()->object(id)->type, ObjectType::ArtisticText);
    QCOMPARE(s.pub()->story(storyId)->plainText(), text);

    // And back, from the Tools menu.
    QVERIFY2(s.clickMenu(QStringLiteral("tools.convert-to.text-frame")),
             "Tools > Convert to > Text Frame is not reachable from the menu bar");
    s.shot(QStringLiteral("frame-again"));
    o = s.pub()->object(id);
    QCOMPARE(o->type, ObjectType::TextFrame);
    QCOMPARE(o->storyId, storyId);
    QVERIFY(near(o->box.width(), artistic.width() + 2 * o->style.inset, 0.01));
    QCOMPARE(s.pub()->layoutFor(storyId).frame(id)->lines.size(), lines);
    QVERIFY(!s.pub()->storyOverflows(storyId));
    const QRectF frame = o->box;
    s.undo();
    QCOMPARE(s.pub()->object(id)->type, ObjectType::ArtisticText);
    s.redo();
    QCOMPARE(s.pub()->object(id)->box, frame);

    const QString file = m_dir.filePath(QStringLiteral("jan1070-convert.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        const PageObject &back = pub->objects().first();
        QCOMPARE(back.type, ObjectType::TextFrame);
        QCOMPARE(back.box, frame);
        QCOMPARE(pub->story(back.storyId)->plainText(), text);
        QCOMPARE(pub->layoutFor(back.storyId).frame(back.id)->lines.size(), lines);
    });
}

void JanTextBoxRow::anArtisticTextLeftEmptyIsNotLeftOnThePage()
{
    // Story (JAN-1071): "I pick Artistic Text, click on the page, change my
    // mind and press Escape. Nothing is left behind -- no invisible box to
    // hit later, and Ctrl+Z does not bring one back." Jan's cover had one,
    // ba6657f5, at (264, 703). PhotoCraft drops an empty point-text layer the
    // same way when its edit ends.
    StoryWindow s(QStringLiteral("jan1071-empty-artistic"));
    Doc::UndoStack *undo = s.w.undoStack();
    QVERIFY(undo);
    const int entries = undo->count();

    // Click, Escape: gone, and not as a Delete that Ctrl+Z undoes.
    s.w.setTool(QStringLiteral("artistic-text"));
    s.click(QPointF(120, 150));
    QVERIFY(s.canvas()->isEditingText());
    QCOMPARE(s.pub()->objects().size(), 1);
    s.keys(QKeySequence(Qt::Key_Escape));
    QVERIFY(!s.canvas()->isEditingText());
    QCOMPARE(s.pub()->objects().size(), 0);
    QVERIFY(s.canvas()->selection().isEmpty());
    QCOMPARE(undo->count(), entries);
    QVERIFY(!undo->canRedo());
    s.undo();
    QCOMPARE(s.pub()->objects().size(), 0);
    s.redo();
    QCOMPARE(s.pub()->objects().size(), 0);

    // Something done before it stays done: a shape, then an empty text.
    // Ctrl+Z after the Escape undoes the shape, not a text nobody typed.
    s.w.setTool(QStringLiteral("rectangle"));
    s.drag(QPointF(300, 300), QPointF(400, 380));
    QCOMPARE(s.pub()->objects().size(), 1);
    const QString shape = s.pub()->objects().first().id;
    const int withShape = undo->count();
    s.w.setTool(QStringLiteral("artistic-text"));
    s.click(QPointF(120, 150));
    QCOMPARE(s.pub()->objects().size(), 2);
    s.keys(QKeySequence(Qt::Key_Escape));
    QCOMPARE(s.pub()->objects().size(), 1);
    QCOMPARE(s.pub()->objects().first().id, shape);
    QCOMPARE(undo->count(), withShape);
    s.undo();
    QCOMPARE(s.pub()->objects().size(), 0);
    s.redo();
    QCOMPARE(s.pub()->objects().size(), 1);
    QCOMPARE(s.pub()->objects().first().id, shape);

    // A click away with the tool still in hand finishes the edit (JAN-1055)
    // and takes the empty text with it.
    s.w.setTool(QStringLiteral("artistic-text"));
    s.click(QPointF(120, 150));
    QCOMPARE(s.pub()->objects().size(), 2);
    s.click(QPointF(150, 500));
    QCOMPARE(s.pub()->objects().size(), 1);
    QCOMPARE(undo->count(), withShape);

    // Typed into, it stays -- and typed into and rubbed out again, it goes,
    // with its typing: the Draw, the letters and the Backspaces came to
    // nothing, so none of them is left for Ctrl+Z to walk back through.
    s.w.setTool(QStringLiteral("artistic-text"));
    s.click(QPointF(120, 150));
    s.type(QStringLiteral("Hi"));
    s.keys(QKeySequence(Qt::Key_Escape));
    QCOMPARE(s.pub()->objects().size(), 2);
    const int withHi = undo->count();
    s.w.setTool(QStringLiteral("artistic-text"));
    s.click(QPointF(120, 600));
    s.type(QStringLiteral("No"));
    s.keys(QKeySequence(Qt::Key_Backspace));
    s.keys(QKeySequence(Qt::Key_Backspace));
    QCOMPARE(s.pub()->objects().size(), 3);
    s.keys(QKeySequence(Qt::Key_Escape));
    QCOMPARE(s.pub()->objects().size(), 2);
    QCOMPARE(undo->count(), withHi);
    QVERIFY(!undo->canRedo());
    s.undo();
    s.redo();
    QCOMPARE(s.pub()->objects().size(), 2);
    for (const PageObject &o : s.pub()->objects())
        QVERIFY(o.id == shape || s.pub()->story(o.storyId)->plainText() == QStringLiteral("Hi"));
    // No story is left behind in the file for the box that went.
    QCOMPARE(s.pub()->storyIds().size(), 1);

    const QString file = m_dir.filePath(QStringLiteral("jan1071-empty.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, { QCOMPARE(pub->objects().size(), 2); });
}

// JAN-1073: the four text actions JAN-1055 found with unit tests and no story.

namespace {

/** The resolved character format at @a offset of paragraph @a paragraph. */
Text::ResolvedChar charAt(Doc::Publication *pub, const QString &storyId, int paragraph, int offset)
{
    const Text::Story *story = pub->story(storyId);
    const Text::Paragraph &para = story->paragraphs.at(paragraph);
    return pub->textStyles().resolve(*story, para, para.formatAt(offset));
}

/** Where the line holding paragraph @a paragraph starts, on the page. */
double lineStartX(Doc::Publication *pub, const QString &storyId, int paragraph)
{
    return Text::caretRect(pub->layoutFor(storyId), Text::Caret{paragraph, 0}).center().x();
}

} // namespace

void JanTextBoxRow::cutCopyAndPasteWordsInsideTheText()
{
    // Story: "I type Hello world, select world and press Ctrl+X: it goes. I
    // put the caret at the start and Ctrl+V puts it there. I copy Hello with
    // Ctrl+C and paste it at the end from the Edit menu. Each one is a single
    // Ctrl+Z, and Ctrl+Y does it again."
    StoryWindow s(QStringLiteral("jan1073-clipboard"));
    const QString id = typeArtisticText(s, this, QStringLiteral("Hello world"));
    QVERIFY(!id.isEmpty());
    QApplication::clipboard()->clear();

    s.keys(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Left));
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("world"));
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_X));
    s.shot(QStringLiteral("cut"));
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello "));
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("world"));
    QCOMPARE(s.pub()->objects().size(), 1);
    QVERIFY2(s.canvas()->isEditingText(), "Ctrl+X threw the caret out of the text");

    s.keys(QKeySequence(Qt::Key_Home));
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_V));
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("worldHello "));
    // Pasted text, not a second object.
    QCOMPARE(s.pub()->objects().size(), 1);

    s.undo();
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello "));
    s.undo();
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello world"));
    s.redo();
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello "));
    s.redo();
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("worldHello "));
    QVERIFY(s.canvas()->isEditingText());

    // Copy "world" (it is the first five letters now) and paste it at the end
    // from Edit > Paste, with the mouse.
    s.keys(QKeySequence(Qt::Key_Home));
    for (int i = 0; i < 5; ++i)
        s.keys(QKeySequence(Qt::SHIFT | Qt::Key_Right));
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("world"));
    QApplication::clipboard()->clear();
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_C));
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("world"));
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("worldHello "));
    s.keys(QKeySequence(Qt::Key_End));
    QVERIFY2(s.clickMenu(QStringLiteral("edit.paste")), "Edit > Paste is not on the menu bar");
    s.shot(QStringLiteral("pasted-from-the-menu"));
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("worldHello world"));
    QCOMPARE(s.pub()->objects().size(), 1);
    QVERIFY2(s.canvas()->isEditingText(), "Edit > Paste threw the caret out of the text");

    s.undo();
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("worldHello "));
    s.redo();
    QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("worldHello world"));

    const QString file = m_dir.filePath(QStringLiteral("jan1073-clipboard.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        QCOMPARE(pub->objects().size(), 1);
        QCOMPARE(pub->story(pub->objects().first().storyId)->plainText(),
                 QStringLiteral("worldHello world"));
    });
}

void JanTextBoxRow::alignTheLinesFromTheParagraphPanelAndTheMenu()
{
    // Story: "I draw a text frame and type two short lines. With the caret in
    // the second I click Centre in the Paragraph panel and only that line
    // moves to the middle. Then Format > Align Right sends it to the right."
    StoryWindow s(QStringLiteral("jan1073-align"));
    s.w.setTool(QStringLiteral("frame-text"));
    s.drag(QPointF(100, 100), QPointF(400, 300));
    QVERIFY(s.canvas()->isEditingText());
    s.type(QStringLiteral("Title"));
    s.keys(QKeySequence(Qt::Key_Return));
    s.type(QStringLiteral("Second"));
    const PageObject *o = onlyObject(s.pub());
    QVERIFY(o);
    const QString id = o->id;
    const QString storyId = o->storyId;
    const QRectF box = o->box;
    const double left0 = lineStartX(s.pub(), storyId, 0);
    const double left1 = lineStartX(s.pub(), storyId, 1);
    QVERIFY2(near(left0, left1, 0.5), qPrintable(QStringLiteral("%1 %2").arg(left0).arg(left1)));

    s.showPanel(QStringLiteral("paragraph"));
    auto *centre = s.w.findChild<QToolButton *>(QStringLiteral("panel:paragraph:Alignment:Centre"));
    QVERIFY(centre);
    QVERIFY2(centre->isEnabled(), "the Paragraph panel is greyed out with the caret in text");
    QTest::mouseClick(centre, Qt::LeftButton);
    s.settle();
    s.shot(QStringLiteral("centred"));
    QVERIFY2(s.canvas()->isEditingText(), "clicking Centre threw the caret out of the text");
    QCOMPARE(charAt(s.pub(), storyId, 0, 0).size, charAt(s.pub(), storyId, 1, 0).size);
    QCOMPARE(s.pub()->story(storyId)->paragraphs.size(), 2);
    const auto alignOf = [&](int paragraph) {
        const Text::Story *story = s.pub()->story(storyId);
        return s.pub()->textStyles().resolve(*story, story->paragraphs.at(paragraph)).align;
    };
    QCOMPARE(alignOf(1), Text::Align::Centre);
    QCOMPARE(alignOf(0), Text::Align::Left);
    const double centred = lineStartX(s.pub(), storyId, 1);
    QVERIFY2(centred > left1 + 40, qPrintable(QString::number(centred)));
    QVERIFY(near(lineStartX(s.pub(), storyId, 0), left0, 0.5));
    QVERIFY(centre->isChecked());

    QVERIFY2(s.clickMenu(QStringLiteral("format.align-right")),
             "Format > Align Right is not reachable from the menu bar");
    s.shot(QStringLiteral("right"));
    QCOMPARE(alignOf(1), Text::Align::Right);
    const double right = lineStartX(s.pub(), storyId, 1);
    QVERIFY2(right > centred + 20, qPrintable(QString::number(right)));
    QVERIFY(right < box.right());
    QVERIFY(s.w.action(QStringLiteral("format.align-right"))->isChecked());

    s.undo();
    QCOMPARE(alignOf(1), Text::Align::Centre);
    s.undo();
    QCOMPARE(alignOf(1), Text::Align::Left);
    s.redo();
    s.redo();
    QCOMPARE(alignOf(1), Text::Align::Right);
    QCOMPARE(alignOf(0), Text::Align::Left);

    const QString file = m_dir.filePath(QStringLiteral("jan1073-align.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        const PageObject &back = pub->objects().first();
        const Text::Story *story = pub->story(back.storyId);
        QCOMPARE(pub->textStyles().resolve(*story, story->paragraphs.at(1)).align,
                 Text::Align::Right);
        QCOMPARE(pub->textStyles().resolve(*story, story->paragraphs.at(0)).align,
                 Text::Align::Left);
        QVERIFY(near(lineStartX(pub, back.storyId, 1), right, 0.5));
    });
    Q_UNUSED(id);
}

void JanTextBoxRow::lineSpacingFromTheParagraphPanelSpreadsTheLines()
{
    // Story: "I type two lines, select them and double the number in the
    // Paragraph panel's line spacing. The second line moves down, twice as
    // far from the first."
    StoryWindow s(QStringLiteral("jan1073-line-spacing"));
    const QString id = typeArtisticText(s, this, QStringLiteral("First line"));
    QVERIFY(!id.isEmpty());
    s.keys(QKeySequence(Qt::Key_Return));
    s.type(QStringLiteral("Second line"));
    const QString storyId = s.pub()->object(id)->storyId;
    // The line after Return is in the headline's size, not the 11 pt body
    // default (JAN-1073).
    QCOMPARE(charAt(s.pub(), storyId, 1, 0).size, charAt(s.pub(), storyId, 0, 0).size);
    QCOMPARE(charAt(s.pub(), storyId, 1, 0).size, 28.0);
    const auto gap = [&] {
        const Text::FrameResult *laid = s.pub()->layoutFor(storyId).frame(id);
        return laid && laid->lines.size() == 2 ? laid->lines.at(1).baseline - laid->lines.at(0).baseline
                                               : -1.0;
    };
    const double before = gap();
    QVERIFY2(before > 0, qPrintable(QString::number(before)));
    const QRectF boxBefore = s.pub()->object(id)->box;
    // Both paragraphs, as a person selects them: Ctrl+A with the caret in the
    // text is all of the text, not every object on the page (JAN-1073).
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_A));
    QVERIFY(s.canvas()->isEditingText());
    QCOMPARE(selectedText(s.canvas(), s.pub()), onlyStory(s.pub())->plainText());

    s.showPanel(QStringLiteral("paragraph"));
    auto *mode = s.w.findChild<QComboBox *>(QStringLiteral("panel:paragraph:Line Spacing Mode"));
    auto *spacing = s.w.findChild<QDoubleSpinBox *>(QStringLiteral("panel:paragraph:Line Spacing"));
    QVERIFY(mode && spacing);
    QVERIFY2(spacing->isEnabled(), "the line spacing box is greyed out with the caret in text");
    QCOMPARE(mode->currentData().toInt(), int(Text::LineSpacing::Multiple));
    // Twice whatever it is now, which is twice as far apart.
    const double was = spacing->value();
    QVERIFY(was > 0);
    spacing->setFocus();
    spacing->selectAll();
    QTest::keyClicks(spacing, QString::number(2 * was));
    QTest::keyClick(spacing, Qt::Key_Return);
    s.settle();
    s.shot(QStringLiteral("double"));
    QVERIFY2(s.canvas()->isEditingText(), "the line spacing box threw the caret out of the text");
    const double after = gap();
    QVERIFY2(near(after, 2 * before, 0.6),
             qPrintable(QStringLiteral("%1 -> %2").arg(before).arg(after)));
    // The artistic text's box grows to hold the spread lines.
    QVERIFY(s.pub()->object(id)->box.height() > boxBefore.height());
    QCOMPARE(spacing->value(), 2 * was);

    s.undo();
    QVERIFY2(near(gap(), before, 0.01), qPrintable(QString::number(gap())));
    s.redo();
    QVERIFY(near(gap(), after, 0.01));

    const QString file = m_dir.filePath(QStringLiteral("jan1073-spacing.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        const PageObject &back = pub->objects().first();
        const Text::FrameResult *laid = pub->layoutFor(back.storyId).frame(back.id);
        QVERIFY(laid && laid->lines.size() == 2);
        QVERIFY(near(laid->lines.at(1).baseline - laid->lines.at(0).baseline, after, 0.01));
    });
}

void JanTextBoxRow::aSwatchColoursOnlyTheSelectedLetters()
{
    // Story: "I type Hello world, select world, pick Text on the Swatches
    // panel and click the red swatch. world goes red, Hello stays black, and
    // the box itself does not change."
    StoryWindow s(QStringLiteral("jan1073-text-colour"));
    const QString id = typeArtisticText(s, this, QStringLiteral("Hello world"));
    QVERIFY(!id.isEmpty());
    const QString storyId = s.pub()->object(id)->storyId;
    const Ink::Fill boxFill = s.pub()->object(id)->fill;
    const QColor helloWas = charAt(s.pub(), storyId, 0, 1).colour.rgbApproximation();
    s.keys(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Left));
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("world"));

    s.showPanel(QStringLiteral("swatches"));
    auto *textTarget = s.w.findChild<QToolButton *>(QStringLiteral("panel:swatches:Target:Text"));
    auto *palette = s.w.findChild<QComboBox *>(QStringLiteral("panel:swatches:Palette"));
    auto *grid = s.w.findChild<QListWidget *>(QStringLiteral("panel:swatches:Swatches"));
    QVERIFY(textTarget && palette && grid);
    // Text on the panel's switch, clicked as a person does. The switch is
    // shared and remembers Line from an outline coloured earlier -- only Fill
    // gives way to Text by itself (JAN-1027) -- so it is not assumed.
    QTest::mouseClick(textTarget, Qt::LeftButton);
    s.settle();
    QVERIFY(textTarget->isChecked());
    QVERIFY2(s.canvas()->isEditingText(), "the Text switch threw the caret out of the text");
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("world"));
    palette->setCurrentIndex(palette->findData(QStringLiteral("standard-rgb")));
    s.settle();
    QListWidgetItem *red = nullptr;
    for (int i = 0; i < grid->count(); ++i)
        if (grid->item(i)->toolTip() == QLatin1String("Red"))
            red = grid->item(i);
    QVERIFY(red);
    const QRect cell = grid->visualItemRect(red);
    QVERIFY(cell.isValid());
    QTest::mouseClick(grid->viewport(), Qt::LeftButton, Qt::NoModifier, cell.center());
    s.settle();
    s.shot(QStringLiteral("red"));

    QVERIFY2(s.canvas()->isEditingText(), "the swatch click threw the caret out of the text");
    const auto colourAt = [&](int offset) {
        return charAt(s.pub(), storyId, 0, offset).colour.rgbApproximation();
    };
    QCOMPARE(colourAt(8), QColor(255, 0, 0));
    QCOMPARE(colourAt(6), QColor(255, 0, 0));
    QCOMPARE(colourAt(1), helloWas);
    QCOMPARE(colourAt(5), helloWas);
    QVERIFY(s.pub()->object(id)->fill == boxFill);
    // And on screen: the r of world is red, the e of Hello is not.
    s.keys(QKeySequence(Qt::Key_Escape));
    s.keys(QKeySequence(Qt::Key_Escape));
    const QRectF worldBox(letterAt(s.pub(), storyId, 0, 6) - QPointF(4, 10), QSizeF(60, 20));
    const QRectF helloBox(letterAt(s.pub(), storyId, 0, 0) - QPointF(4, 10), QSizeF(60, 20));
    const QImage screen = s.canvas()->viewport()->grab().toImage();
    const auto anyRed = [&](const QRectF &page) {
        const QRect r = s.canvas()->toViewport(page).toRect() & screen.rect();
        for (int y = r.top(); y <= r.bottom(); ++y)
            for (int x = r.left(); x <= r.right(); ++x)
                if (isReddish(screen.pixelColor(x, y)))
                    return true;
        return false;
    };
    QVERIFY2(anyRed(worldBox), "no red on screen where world is drawn");
    QVERIFY2(!anyRed(helloBox), "Hello went red too");

    s.undo();
    QCOMPARE(colourAt(8), helloWas);
    s.redo();
    QCOMPARE(colourAt(8), QColor(255, 0, 0));

    const QString file = m_dir.filePath(QStringLiteral("jan1073-colour.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        const PageObject &back = pub->objects().first();
        QCOMPARE(charAt(pub, back.storyId, 0, 8).colour.rgbApproximation(), QColor(255, 0, 0));
        QCOMPARE(charAt(pub, back.storyId, 0, 1).colour.rgbApproximation(), helloWas);
    });
}

void JanStoriesRow::magicWandSelectsAColourInAPicture()
{
    // Story (JAN-1061): "I pick the Magic Wand and click the red in a
    // picture. The ants go round the red and nothing else. Shift-click adds
    // the green, Alt-click takes it away again. Delete, Copy and Fill then
    // work on what I picked." PhotoCraft's Magic Wand (ui-egui
    // tools/selection.rs wand_click, engine-core selection_cmds.rs
    // magic_wand, algo selection.rs wand_region_on).
    StoryWindow s(QStringLiteral("magic-wand"));
    Scene scene(&s.w);
    s.canvas()->setViewOption(QStringLiteral("snapping"), false);
    // 300×200 pixels at one point each: red on the left with a green square
    // in it, blue on the right with a red island and a one-pixel black speck.
    const QRgb red = qRgb(220, 30, 30), blue = qRgb(30, 30, 220), green = qRgb(30, 200, 30);
    QImage drawn(300, 200, QImage::Format_ARGB32);
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 300; ++x) {
            QRgb c = x < 150 ? red : blue;
            if (x >= 20 && x < 60 && y >= 20 && y < 60)
                c = green;
            if (x >= 200 && x < 220 && y >= 20 && y < 40)
                c = red;
            drawn.setPixel(x, y, c);
        }
    drawn.setPixel(250, 150, qRgb(0, 0, 0));
    const QString path = m_dir.filePath(QStringLiteral("wand.png"));
    QVERIFY(drawn.save(path));
    const QString id = scene.picture(path, QRectF(50, 50, 300, 200));
    QVERIFY(!id.isEmpty());
    s.settle();
    CanvasView *canvas = s.canvas();
    const auto pixelAt = [&](const QPointF &page) {
        const PageObject *o = s.pub()->object(id);
        return Doc::pictureBits(s.pub(), *o).image.pixelColor((page - o->box.topLeft()).toPoint());
    };
    const QPointF onRed(150, 200), onGreen(90, 90), onBlue(320, 220), onIsland(260, 80),
        onSpeck(300.5, 200.5);

    // The tool is on the Pointer flyout, and its bar has PhotoCraft's
    // defaults: Tolerance 32, Contiguous and Anti-alias on, Point Sample.
    chooseTool(&s.w, QStringLiteral("magic-wand"));
    QCOMPARE(s.w.activeTool(), QStringLiteral("magic-wand"));
    auto *tolerance = s.w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Tolerance"));
    auto *contiguous = s.w.findChild<QToolButton *>(QStringLiteral("context:Contiguous"));
    auto *antiAlias = s.w.findChild<QToolButton *>(QStringLiteral("context:Anti-alias"));
    auto *sampleSize = s.w.findChild<QComboBox *>(QStringLiteral("context:Sample Size"));
    QVERIFY(tolerance && contiguous && antiAlias && sampleSize);
    QCOMPARE(tolerance->maximum(), 255.0);
    QCOMPARE(tolerance->value(), 32.0);
    QVERIFY(contiguous->isChecked() && antiAlias->isChecked());
    QCOMPARE(sampleSize->currentText(), QStringLiteral("Point Sample"));
    s.shot(QStringLiteral("before"));

    // A click on the red: the ants go round the red, not the green inside it,
    // the blue beside it or the red island in the blue.
    s.click(onRed);
    s.shot(QStringLiteral("red"));
    QVERIFY(canvas->hasPixelSelection());
    QCOMPARE(canvas->pixelSelectionPicture(), id);
    QPainterPath ants = canvas->pixelSelection();
    QVERIFY(ants.contains(onRed));
    QVERIFY(ants.contains(QPointF(55, 245)));
    QVERIFY(!ants.contains(onGreen));
    QVERIFY(!ants.contains(onBlue));
    QVERIFY(!ants.contains(onIsland));
    QCOMPARE(ants.boundingRect(), QRectF(50, 50, 150, 200));

    // Shift adds the green; Alt takes it away again.
    s.click(onGreen, Qt::ShiftModifier);
    QVERIFY(canvas->pixelSelection().contains(onGreen));
    QVERIFY(canvas->pixelSelection().contains(onRed));
    s.click(onGreen, Qt::AltModifier);
    s.shot(QStringLiteral("added-and-taken"));
    QVERIFY(!canvas->pixelSelection().contains(onGreen));
    QVERIFY(canvas->pixelSelection().contains(onRed));

    // Contiguous off: every red in the picture, the island too.
    contiguous->click();
    QVERIFY(!canvas->wandContiguous());
    s.click(onRed);
    QVERIFY(canvas->pixelSelection().contains(onIsland));
    QVERIFY(!canvas->pixelSelection().contains(onBlue));
    contiguous->click();
    QVERIFY(canvas->wandContiguous());
    s.click(onRed);
    QVERIFY(!canvas->pixelSelection().contains(onIsland));

    // Delete clears the red and nothing else.
    QTest::keyClick(canvas, Qt::Key_Delete);
    s.shot(QStringLiteral("deleted"));
    QCOMPARE(pixelAt(onRed).alpha(), 0);
    QCOMPARE(pixelAt(onGreen), QColor(green));
    QCOMPARE(pixelAt(onBlue), QColor(blue));
    s.undo();
    QCOMPARE(pixelAt(onRed), QColor(red));

    // Copy puts just the red on the clipboard: its 150 × 200 box, the green
    // hole in it transparent.
    QVERIFY(canvas->hasPixelSelection());
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_C));
    const QImage copied = QGuiApplication::clipboard()->image();
    QCOMPARE(copied.size(), QSize(150, 200));
    QCOMPARE(copied.pixelColor(10, 10), QColor(red));
    QCOMPARE(copied.pixelColor(40, 40).alpha(), 0);

    // The Fill tool, at full Tolerance, still keeps inside the ants.
    chooseTool(&s.w, QStringLiteral("fill"));
    QVERIFY(canvas->hasPixelSelection());
    canvas->setFillForeground(Ink::Colour::fromQColor(QColor(255, 255, 255)));
    s.w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Tolerance"))->setValue(100);
    s.click(onRed);
    s.shot(QStringLiteral("filled"));
    QCOMPARE(pixelAt(onRed), QColor(255, 255, 255));
    QCOMPARE(pixelAt(onGreen), QColor(green));
    QCOMPARE(pixelAt(onBlue), QColor(blue));
    s.undo();
    QCOMPARE(pixelAt(onRed), QColor(red));

    // A click that finds nothing says so: the 3 by 3 average round the black
    // speck is blue, too far from the speck at Tolerance 0 to start a region.
    chooseTool(&s.w, QStringLiteral("magic-wand"));
    tolerance = s.w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Tolerance"));
    sampleSize = s.w.findChild<QComboBox *>(QStringLiteral("context:Sample Size"));
    tolerance->setValue(0);
    sampleSize->setCurrentIndex(sampleSize->findData(3));
    QCOMPARE(canvas->wandSampleSize(), 3);
    QSignalSpy hints(canvas, &CanvasView::hint);
    s.click(onSpeck);
    QVERIFY(!canvas->hasPixelSelection());
    QVERIFY(!hints.isEmpty());
    QCOMPARE(hints.last().at(0).toString(), QStringLiteral("No pixels are selected."));
    // At Point Sample the speck is a region of its own.
    sampleSize->setCurrentIndex(0);
    s.click(onSpeck);
    QVERIFY(canvas->pixelSelection().contains(onSpeck));
    QCOMPARE(canvas->pixelSelection().boundingRect(), QRectF(300, 200, 1, 1));

    // A click off the picture deselects.
    s.click(QPointF(450, 450));
    s.shot(QStringLiteral("cleared"));
    QVERIFY(!canvas->hasPixelSelection());
}

void JanStoriesRow::aSelectionHasASoftEdgeAndSelectModifyChangesIt()
{
    // Story (JAN-1063): "I set Feather to 6, drag an ellipse over the sky
    // and fill it with white: the edge fades into the sky, it is not a hard
    // ring. I cut it out, the ants go, and Reselect brings them back. A box
    // in the sky, Modify Selection ▸ Expand by 10 makes it bigger, Contract
    // brings it back, Border makes a ring, and Grow takes in the whole sky."
    // PhotoCraft's mask (select_menu.rs select.rect, selection_cmds.rs
    // modify and grow_similar, extra_cmds.rs select.reselect, edit_cmds.rs
    // edit.cut).
    StoryWindow s(QStringLiteral("soft-selection"));
    Scene scene(&s.w);
    s.canvas()->setViewOption(QStringLiteral("snapping"), false);
    // 300 × 200 pixels at one point each: sky over grass.
    const QRgb sky = qRgb(100, 150, 230), grass = qRgb(40, 160, 40);
    QImage drawn(300, 200, QImage::Format_ARGB32);
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 300; ++x)
            drawn.setPixel(x, y, y < 100 ? sky : grass);
    const QString path = m_dir.filePath(QStringLiteral("sky.png"));
    QVERIFY(drawn.save(path));
    const QString id = scene.picture(path, QRectF(50, 50, 300, 200));
    QVERIFY(!id.isEmpty());
    s.settle();
    CanvasView *canvas = s.canvas();
    const auto pixel = [&](int x, int y) {
        return Doc::pictureBits(s.pub(), *s.pub()->object(id)).image.pixelColor(x, y);
    };
    const auto level = [&](int x, int y) {
        return int(canvas->pixelSelectionMask().constScanLine(y)[x]);
    };
    // A Modify item asks for its radius; the answer is typed into the dialog.
    const auto answer = [](double radius) {
        auto *poll = new QTimer;
        QObject::connect(poll, &QTimer::timeout, poll, [poll, radius] {
            if (auto *d = qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
                d->setDoubleValue(radius);
                d->accept();
                poll->deleteLater();
            }
        });
        poll->start(20);
    };

    // The selection tools' bar: Anti-alias on and Feather 0 to begin with.
    chooseTool(&s.w, QStringLiteral("ellipse-select"));
    auto *antiAlias = s.w.findChild<QToolButton *>(QStringLiteral("context:Anti-alias"));
    auto *feather = s.w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Feather"));
    QVERIFY(antiAlias && feather);
    QVERIFY(antiAlias->isChecked());
    QCOMPARE(feather->value(), 0.0);
    feather->setValue(6);
    QCOMPARE(canvas->selectFeather(), 6.0);

    // An ellipse over the sky, 100 × 80 pixels round (100, 90).
    s.drag(QPointF(100, 100), QPointF(200, 180));
    s.shot(QStringLiteral("feathered"));
    QVERIFY(canvas->hasPixelSelection());
    QCOMPARE(level(100, 90), 255);
    QVERIFY2(qAbs(level(50, 90) - 128) < 30, qPrintable(QString::number(level(50, 90))));
    QVERIFY(level(44, 90) > 0 && level(44, 90) < level(50, 90));
    QCOMPARE(level(25, 90), 0);
    // The ants go round the pixels at least half selected.
    QVERIFY(canvas->pixelSelection().contains(QPointF(150, 140)));
    QVERIFY(!canvas->pixelSelection().contains(QPointF(96, 140)));

    // White fills the middle in full and fades into the sky at the edge.
    QVERIFY(canvas->fillPixelSelection(Ink::Colour::fromQColor(Qt::white)));
    s.shot(QStringLiteral("filled"));
    QCOMPARE(pixel(100, 90), QColor(Qt::white));
    QVERIFY2(pixel(50, 90).red() > 130 && pixel(50, 90).red() < 230,
             qPrintable(pixel(50, 90).name()));
    QCOMPARE(pixel(25, 90), QColor(sky));
    s.undo();
    QCOMPARE(pixel(100, 90), QColor(sky));

    // Cut takes the pixels by how much they are selected, and deselects.
    const QImage before = canvas->pixelSelectionMask();
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_X));
    s.shot(QStringLiteral("cut"));
    QVERIFY(!canvas->hasPixelSelection());
    QCOMPARE(pixel(100, 90).alpha(), 0);
    QVERIFY(pixel(50, 90).alpha() > 60 && pixel(50, 90).alpha() < 200);
    QCOMPARE(pixel(25, 90).alpha(), 255);
    // Reselect brings back the same ants, feather and all.
    QVERIFY(s.clickMenu(QStringLiteral("edit.select.reselect")));
    QVERIFY(canvas->hasPixelSelection());
    QCOMPARE(canvas->pixelSelectionMask(), before);
    s.undo();
    QCOMPARE(pixel(100, 90), QColor(sky));

    // A hard box in the sky, 60 × 40 pixels at (50, 30).
    // (The bar is built again as the selection changes, so it is found again.)
    s.w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Feather"))->setValue(0);
    QCOMPARE(canvas->selectFeather(), 0.0);
    chooseTool(&s.w, QStringLiteral("rectangle-select"));
    s.drag(QPointF(100, 80), QPointF(160, 120));
    // The drag snaps outwards to whole pixels, as PhotoCraft's marquee does
    // (craft-libs behavior geometry/marquee.rs `marquee_pixels`), so it is
    // 60 × 40 give or take the pixel the pointer landed in.
    const QRect box = Pic::maskBounds(canvas->pixelSelectionMask());
    QVERIFY2(qAbs(box.left() - 50) <= 1 && qAbs(box.top() - 30) <= 1
                 && qAbs(box.width() - 60) <= 1 && qAbs(box.height() - 40) <= 1,
             qPrintable(QStringLiteral("%1,%2 %3x%4").arg(box.left()).arg(box.top())
                            .arg(box.width()).arg(box.height())));

    // Modify Selection ▸ Expand by 10, from the menu.
    answer(10);
    QVERIFY(s.clickMenu(QStringLiteral("edit.modify-selection.expand")));
    s.shot(QStringLiteral("expanded"));
    QCOMPARE(Pic::maskBounds(canvas->pixelSelectionMask()), box.adjusted(-10, -10, 10, 10));
    QCOMPARE(level(box.left() - 10, 50), 255);
    QCOMPARE(level(box.left() - 10, box.top() - 10), 0);  // the octagon cuts the corner
    answer(10);
    QVERIFY(s.clickMenu(QStringLiteral("edit.modify-selection.contract")));
    QCOMPARE(Pic::maskBounds(canvas->pixelSelectionMask()), box);
    // Border 3: a ring, full on the edge and empty in the middle.
    answer(3);
    QVERIFY(s.clickMenu(QStringLiteral("edit.modify-selection.border")));
    s.shot(QStringLiteral("border"));
    QCOMPARE(level(box.left(), 50), 255);
    QCOMPARE(level(box.left() - 1, 50), 255);
    QCOMPARE(level(80, 50), 0);
    QVERIFY(!canvas->pixelSelection().contains(QPointF(130, 100)));

    // Grow takes in every sky pixel joined to the box, not the grass. (Esc
    // first: a drag that starts on the ring would move it.)
    s.keys(QKeySequence(Qt::Key_Escape));
    QVERIFY(!canvas->hasPixelSelection());
    s.drag(QPointF(100, 80), QPointF(160, 120));
    QVERIFY(s.clickMenu(QStringLiteral("edit.select.grow")));
    s.shot(QStringLiteral("grown"));
    QCOMPARE(Pic::maskBounds(canvas->pixelSelectionMask()), QRect(0, 0, 300, 100));
    // And Similar, from a box in the grass, every grass pixel.
    s.drag(QPointF(100, 200), QPointF(120, 220));
    QVERIFY(s.clickMenu(QStringLiteral("edit.select.similar")));
    QCOMPARE(Pic::maskBounds(canvas->pixelSelectionMask()), QRect(0, 100, 300, 100));

    // With Anti-alias off an ellipse's edge is hard.
    chooseTool(&s.w, QStringLiteral("ellipse-select"));
    antiAlias = s.w.findChild<QToolButton *>(QStringLiteral("context:Anti-alias"));
    antiAlias->click();
    QVERIFY(!canvas->selectAntiAlias());
    s.drag(QPointF(100, 100), QPointF(200, 180));
    const QImage hard = canvas->pixelSelectionMask();
    for (int y = 0; y < hard.height(); ++y)
        for (int x = 0; x < hard.width(); ++x)
            QVERIFY(hard.constScanLine(y)[x] == 0 || hard.constScanLine(y)[x] == 255);
}

void JanStoriesRow::cropWithMarchingAntsCropsToThem()
{
    // Story (JAN-1066): "I box part of the photograph with Rectangle Select
    // and choose Square Crop: the frame closes in on the ants, the pixels stay
    // where they were, the ants go, and I can still drag the left edge back
    // out. With a lasso loop, Irregular Crop takes the loop's shape. Arrange ▸
    // Crop to Selection does it from any tool." PhotoCraft: with a selection
    // the Crop tool's frame is its bounds (craft-libs crop/tool.rs `CropTool`,
    // image_cmds.rs `crop_with`).
    StoryWindow s(QStringLiteral("crop-to-ants"));
    Scene scene(&s.w);
    s.canvas()->setViewOption(QStringLiteral("snapping"), false);
    // 300 × 200 pixels at one point each: red, green and blue thirds.
    QImage drawn(300, 200, QImage::Format_ARGB32);
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 300; ++x)
            drawn.setPixel(x, y, x < 100 ? qRgb(220, 30, 30)
                                         : (x < 200 ? qRgb(30, 200, 30) : qRgb(30, 30, 220)));
    const QString path = m_dir.filePath(QStringLiteral("thirds.png"));
    QVERIFY(drawn.save(path));
    const QRectF placed(50, 50, 300, 200);
    const QString id = scene.picture(path, placed);
    QVERIFY(!id.isEmpty());
    s.settle();
    CanvasView *canvas = s.canvas();
    const auto object = [&] { return s.pub()->object(id); };
    const auto contentOnPage = [&] {
        const PageObject *o = object();
        const QRectF box = o->box.normalized();
        return Pic::contentRect(QRectF(QPointF(0, 0), box.size()),
                                Doc::pictureNaturalSize(s.pub(), *o), o->picture)
            .translated(box.topLeft());
    };
    const auto nearRect = [](const QRectF &a, const QRectF &b, double slack) {
        return near(a.left(), b.left(), slack) && near(a.top(), b.top(), slack)
            && near(a.width(), b.width(), slack) && near(a.height(), b.height(), slack);
    };
    const auto text = [](const QRectF &r) {
        return QStringLiteral("%1,%2 %3x%4").arg(r.left()).arg(r.top()).arg(r.width()).arg(r.height());
    };
    const QImage pixelsBefore = Doc::pictureBits(s.pub(), *object()).image;

    // A box across the red and green thirds, then Square Crop.
    chooseTool(&s.w, QStringLiteral("rectangle-select"));
    s.drag(QPointF(120, 80), QPointF(220, 140));
    QVERIFY(canvas->hasPixelSelection());
    s.shot(QStringLiteral("ants"));
    chooseTool(&s.w, QStringLiteral("square-crop"));
    s.shot(QStringLiteral("cropped"));
    QVERIFY(!canvas->hasPixelSelection());
    QCOMPARE(canvas->selection(), QStringList{id});
    QVERIFY2(nearRect(object()->box, QRectF(120, 80, 100, 60), 1.5), qPrintable(text(object()->box)));
    QVERIFY(object()->clip.isEmpty());
    // Non-destructive: the same pixels, in the same place on the page.
    QCOMPARE(Doc::pictureBits(s.pub(), *object()).image, pixelsBefore);
    QVERIFY2(nearRect(contentOnPage(), placed, 0.01), qPrintable(text(contentOnPage())));
    QVERIFY2(isReddish(s.pixel(QPointF(135, 110))), qPrintable(describe(s.pixel(QPointF(135, 110)))));
    QVERIFY(s.pixel(QPointF(200, 110)).green() > 150);
    QVERIFY2(!isReddish(s.pixel(QPointF(100, 110))), qPrintable(describe(s.pixel(QPointF(100, 110)))));
    QVERIFY(near(canvas->cropAmount(Qt::LeftEdge), 70, 1.5));

    // Still a crop the handles adjust, out as well as in.
    s.drag(QPointF(object()->box.left(), 110), QPointF(70, 110));
    s.shot(QStringLiteral("handle"));
    QVERIFY2(near(object()->box.left(), 70, 1.5), qPrintable(text(object()->box)));
    QVERIFY2(nearRect(contentOnPage(), placed, 0.01), qPrintable(text(contentOnPage())));
    QVERIFY2(isReddish(s.pixel(QPointF(80, 110))), qPrintable(describe(s.pixel(QPointF(80, 110)))));
    // But not past the picture: that would be a resize.
    s.drag(QPointF(object()->box.left(), 110), QPointF(10, 110));
    QVERIFY2(near(object()->box.left(), 50, 0.5), qPrintable(text(object()->box)));
    s.undo();
    s.undo();
    QVERIFY2(nearRect(object()->box, QRectF(120, 80, 100, 60), 1.5), qPrintable(text(object()->box)));
    s.undo();
    QVERIFY2(nearRect(object()->box, placed, 0.01), qPrintable(text(object()->box)));
    s.redo();
    QVERIFY2(nearRect(object()->box, QRectF(120, 80, 100, 60), 1.5), qPrintable(text(object()->box)));
    s.undo();

    // A lasso triangle, then Irregular Crop: the frame is the triangle's
    // bounds and the outline is the triangle.
    chooseTool(&s.w, QStringLiteral("lasso"));
    s.stroke({QPointF(100, 70), QPointF(175, 70), QPointF(250, 70), QPointF(212, 145),
              QPointF(175, 220), QPointF(137, 145), QPointF(100, 71)});
    QVERIFY(canvas->hasPixelSelection());
    chooseTool(&s.w, QStringLiteral("irregular-crop"));
    s.shot(QStringLiteral("lasso-cropped"));
    QVERIFY(!canvas->hasPixelSelection());
    QVERIFY2(nearRect(object()->box, QRectF(100, 70, 150, 150), 2.5), qPrintable(text(object()->box)));
    QVERIFY(!object()->clip.isEmpty());
    const QPainterPath outline = object()->clip.path();
    QVERIFY(outline.contains(QPointF(75, 30)));     // inside the triangle
    QVERIFY(!outline.contains(QPointF(10, 140)));   // the bounds' bottom left
    QVERIFY(!outline.contains(QPointF(140, 140)));  // and bottom right
    QVERIFY2(nearRect(contentOnPage(), placed, 0.01), qPrintable(text(contentOnPage())));
    QVERIFY2(!isReddish(s.pixel(QPointF(106, 210))), qPrintable(describe(s.pixel(QPointF(106, 210)))));
    s.undo();
    QVERIFY2(nearRect(object()->box, placed, 0.01), qPrintable(text(object()->box)));
    QVERIFY(object()->clip.isEmpty());

    // Arrange ▸ Crop to Selection, from the selection tool itself.
    chooseTool(&s.w, QStringLiteral("rectangle-select"));
    s.drag(QPointF(60, 60), QPointF(160, 160));
    QVERIFY(canvas->hasPixelSelection());
    QVERIFY(s.clickMenu(QStringLiteral("arrange.crop-to-selection")));
    QVERIFY(!canvas->hasPixelSelection());
    QVERIFY2(nearRect(object()->box, QRectF(60, 60, 100, 100), 1.5), qPrintable(text(object()->box)));
    QVERIFY(object()->clip.isEmpty());
    QCOMPARE(Doc::pictureBits(s.pub(), *object()).image, pixelsBefore);
    // Without ants it says what to do and changes nothing.
    const QRectF cropped = object()->box;
    QVERIFY(s.clickMenu(QStringLiteral("arrange.crop-to-selection")));
    QCOMPARE(object()->box, cropped);
}

void JanStoriesRow::photoFiltersUnderTheAntsChangeOnlyTheSelection()
{
    // Story (JAN-1068): "I put feathered ants round the left of the
    // photograph and choose Edit in Photo Filters. The Brightness I add
    // lightens only inside the ants, fading at their edge, in the preview and
    // then on the page, and I can still brush it on somewhere else. Without
    // ants a filter does the whole picture, as before." PhotoCraft: the
    // adjustment's mask is the selection (adjust_preview.rs base_document,
    // adjust_params.rs destructive_adjust).
    StoryWindow s(QStringLiteral("filters-in-ants"));
    Scene scene(&s.w);
    s.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QRgb grey = qRgb(120, 120, 120);
    QImage drawn(300, 200, QImage::Format_ARGB32);
    drawn.fill(grey);
    const QString path = m_dir.filePath(QStringLiteral("grey.png"));
    QVERIFY(drawn.save(path));
    const QString id = scene.picture(path, QRectF(50, 50, 300, 200));
    QVERIFY(!id.isEmpty());
    s.settle();
    CanvasView *canvas = s.canvas();
    // The picture as drawn, its filters applied, at its own pixels.
    const auto shown = [&](int x, int y) {
        const PageObject *o = s.pub()->object(id);
        return QColor(o->picture.filters.apply(Doc::pictureBits(s.pub(), *o).image).pixel(x, y));
    };

    // Feathered ants over pixels 20 … 120 across, 20 … 180 down.
    chooseTool(&s.w, QStringLiteral("rectangle-select"));
    s.w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Feather"))->setValue(6);
    s.drag(QPointF(70, 70), QPointF(170, 230));
    QVERIFY(canvas->hasPixelSelection());
    const QImage ants = canvas->pixelSelectionMask();
    QCOMPARE(int(ants.constScanLine(100)[60]), 255);
    QVERIFY(ants.constScanLine(100)[120] > 0 && ants.constScanLine(100)[120] < 255);
    QCOMPARE(int(ants.constScanLine(100)[250]), 0);

    // Photo Filters: Brightness to full, a dab of the brush at the right.
    // What the preview shows is read off the widget, where the picture is
    // fitted into it.
    struct Seen {
        bool opened = false, note = false, brushOn = false;
        QString row;
        QColor inside, outside, edge;
    };
    const auto filters = [&](Seen *seen, bool dab) {
        auto *poll = new QTimer;
        QObject::connect(poll, &QTimer::timeout, poll, [poll, seen, dab] {
            auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!d || d->objectName() != QLatin1String("photoFiltersDialog"))
                return;
            poll->deleteLater();
            seen->opened = true;
            seen->note = d->findChild<QLabel *>(QStringLiteral("filterSelectionNote"));
            d->findChild<QListWidget *>(QStringLiteral("filterCatalogue"))->setCurrentRow(0);
            d->findChild<QPushButton *>(QStringLiteral("filterAdd"))->click();
            d->findChild<QDoubleSpinBox *>(QStringLiteral("filterValue0"))->setValue(100);
            seen->brushOn = d->findChild<QCheckBox *>(QStringLiteral("filterBrushOn"))->isChecked();
            seen->row = d->findChild<QListWidget *>(QStringLiteral("filterStack"))->item(0)->text();
            QWidget *preview = d->findChild<QWidget *>(QStringLiteral("brushPreview"));
            QSizeF size(300, 200);
            size.scale(preview->size(), Qt::KeepAspectRatio);
            QRectF fit(QPointF(0, 0), size);
            fit.moveCenter(QRectF(preview->rect()).center());
            const auto atPixel = [&](double x, double y) {
                return QPointF(fit.left() + x / 300 * fit.width(), fit.top() + y / 200 * fit.height())
                    .toPoint();
            };
            // Painted first, as on a screen: the brush lands where the
            // picture was last drawn.
            preview->grab();
            if (dab)
                QTest::mouseClick(preview, Qt::LeftButton, Qt::NoModifier, atPixel(250, 100));
            QApplication::processEvents();
            const QImage grabbed = preview->grab().toImage();
            seen->inside = grabbed.pixelColor(atPixel(60, 100));
            seen->outside = grabbed.pixelColor(atPixel(200, 100));
            seen->edge = grabbed.pixelColor(atPixel(120, 100));
            d->accept();
        });
        poll->start(20);
    };

    Seen seen;
    filters(&seen, true);
    QVERIFY(s.clickMenu(QStringLiteral("edit.edit-in-photo-filters")));
    QTRY_VERIFY(seen.opened);
    s.settle();
    s.shot(QStringLiteral("filtered"));
    QVERIFY2(seen.note, "the dialog says a filter goes inside the ants");
    QVERIFY(seen.brushOn);
    QVERIFY2(seen.row.contains(QLatin1String("selection")), qPrintable(seen.row));
    // The preview: lighter inside, the same grey outside, between on the edge.
    QCOMPARE(seen.inside, QColor(255, 255, 255));
    QCOMPARE(seen.outside, QColor(grey));
    QVERIFY2(seen.edge.red() > 120 && seen.edge.red() < 255, qPrintable(seen.edge.name()));

    // On the page: the same, with the brushed dab lit as well.
    const PageObject *o = s.pub()->object(id);
    QCOMPARE(o->picture.filters.filters.size(), 1);
    QCOMPARE(o->picture.filters.filters.first().mask.rasterise(ants.size()).constScanLine(100)[60],
             uchar(255));
    QCOMPARE(shown(60, 100), QColor(255, 255, 255));
    QCOMPARE(shown(200, 100), QColor(grey));
    QCOMPARE(shown(250, 100), QColor(255, 255, 255));
    QVERIFY2(shown(120, 100).red() > 120 && shown(120, 100).red() < 255,
             qPrintable(shown(120, 100).name()));
    QVERIFY2(s.pixel(QPointF(110, 150)).red() > s.pixel(QPointF(250, 150)).red() + 60,
             qPrintable(describe(s.pixel(QPointF(110, 150)))));
    QVERIFY(canvas->hasPixelSelection());  // the ants are still there

    // Saved now, opened again at the end.
    const QString file = m_dir.filePath(QStringLiteral("filters-in-ants.pagc"));
    QVERIFY(s.saveAs(file));

    // One undo puts the picture back.
    s.undo();
    QVERIFY(s.pub()->object(id)->picture.filters.isEmpty());
    QCOMPARE(shown(60, 100), QColor(grey));

    // Without ants, the filter does the whole picture.
    s.keys(QKeySequence(Qt::Key_Escape));
    QVERIFY(!canvas->hasPixelSelection());
    canvas->setSelection({id});
    s.settle();
    Seen whole;
    filters(&whole, false);
    // The pointer goes back to the page first: a menu ignores a click from
    // a pointer that has not moved since it opened under it.
    QTest::mouseMove(canvas->viewport(), s.at(QPointF(400, 400)));
    QVERIFY(s.clickMenu(QStringLiteral("edit.edit-in-photo-filters")));
    QTRY_VERIFY(whole.opened);
    s.settle();
    QVERIFY(!whole.note);
    QVERIFY(!whole.brushOn);
    QCOMPARE(whole.outside, QColor(255, 255, 255));
    QVERIFY(s.pub()->object(id)->picture.filters.filters.first().mask.isWholePicture());
    QCOMPARE(shown(200, 100), QColor(255, 255, 255));

    // The file saved under the ants has the ants' mask, and the dab.
    REOPEN_AND(file, {
        const Pic::Filter &f = pub->objects().first().picture.filters.filters.first();
        QVERIFY(!f.mask.coverage.isEmpty());
        QCOMPARE(f.mask.rasterise(QSize(300, 200)).constScanLine(100)[60], uchar(255));
        QCOMPARE(f.mask.rasterise(QSize(300, 200)).constScanLine(100)[250], uchar(255));
        QCOMPARE(f.mask.rasterise(QSize(300, 200)).constScanLine(100)[200], uchar(0));
    });
}

void JanStoriesRow::everyCropControlCropsOrSaysWhy()
{
    // Story (JAN-1076): "on PAGE... the crop button does nothing." Every way
    // in to a crop — the Crop button's menu, the crop bars' buttons, the
    // selection bar's Crop to Selection and Arrange ▸ Crop to Selection —
    // with ants and without, with the picture selected and with nothing:
    // each one crops, or is disabled, or says on the hint line why it cannot.
    StoryWindow s(QStringLiteral("crop-entry-points"));
    Scene scene(&s.w);
    s.canvas()->setViewOption(QStringLiteral("snapping"), false);
    QImage drawn(300, 200, QImage::Format_ARGB32);
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 300; ++x)
            drawn.setPixel(x, y, x < 100 ? qRgb(220, 30, 30)
                                         : (x < 200 ? qRgb(30, 200, 30) : qRgb(30, 30, 220)));
    const QString path = m_dir.filePath(QStringLiteral("thirds-entry.png"));
    QVERIFY(drawn.save(path));
    const QRectF placed(50, 50, 300, 200);
    const QString id = scene.picture(path, placed);
    QVERIFY(!id.isEmpty());
    s.settle();
    CanvasView *canvas = s.canvas();
    const auto box = [&] { return s.pub()->object(id)->box.normalized(); };
    const auto cropped = [&] { return box().width() < placed.width() - 1; };
    const auto hint = [&] { return s.w.hintText(); };

    auto *crop = s.w.findChild<QToolButton *>(QStringLiteral("attributesToolbar:Crop"));
    QVERIFY(crop && crop->isEnabled() && crop->menu());
    const auto item = [&](const QString &text) -> QAction * {
        for (QAction *a : crop->menu()->actions())
            if (a->text() == text)
                return a;
        return nullptr;
    };
    for (const char *text :
         {"Square Crop", "Irregular Crop", "Crop to Shape", "Crop to Selection", "Remove Crop"})
        QVERIFY2(item(QLatin1String(text)), text);
    const auto bar = [&](const QString &label) {
        return s.w.findChild<QToolButton *>(QStringLiteral("context:") + label);
    };

    // Nothing selected. Square Crop arms the tool and says to click a picture;
    // the bar's numbers have nothing to change, so they are off.
    canvas->setSelection({});
    s.settle();
    item(QStringLiteral("Square Crop"))->trigger();
    s.settle();
    QVERIFY2(hint().contains(QStringLiteral("Click a picture")), qPrintable(hint()));
    auto *left = s.w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Crop Left"));
    QVERIFY(left);
    QVERIFY(!left->isEnabled());
    QVERIFY(bar(QStringLiteral("Crop to Selection")));
    QVERIFY(!bar(QStringLiteral("Crop to Selection"))->isEnabled());
    bar(QStringLiteral("Remove Crop"))->click();
    QCOMPARE(hint(), QStringLiteral("Select a picture first."));
    bar(QStringLiteral("Edit Wrap Outline"))->click();
    QCOMPARE(hint(), QStringLiteral("Select a picture first."));
    item(QStringLiteral("Remove Crop"))->trigger();
    QCOMPARE(hint(), QStringLiteral("Select a picture first."));
    // Crop to Shape and Crop to Selection need a selection, and are greyed.
    QVERIFY(!item(QStringLiteral("Crop to Shape"))->isEnabled());
    QVERIFY(!item(QStringLiteral("Crop to Selection"))->isEnabled());
    item(QStringLiteral("Irregular Crop"))->trigger();
    s.settle();
    QVERIFY2(hint().contains(QStringLiteral("Click a picture")), qPrintable(hint()));
    bar(QStringLiteral("Reset Outline"))->click();
    QCOMPARE(hint(), QStringLiteral("Select a picture first."));
    bar(QStringLiteral("Copy to Wrap Outline"))->click();
    QCOMPARE(hint(), QStringLiteral("Select a picture first."));
    QCOMPARE(box(), placed);

    // The picture, no ants. A click with the crop tool selects it and the
    // bar comes alive; what cannot act still says why.
    item(QStringLiteral("Square Crop"))->trigger();
    s.click(QPointF(200, 150));
    QCOMPARE(canvas->selection(), QStringList{id});
    left = s.w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Crop Left"));
    QVERIFY(left && left->isEnabled());
    bar(QStringLiteral("Remove Crop"))->click();
    QVERIFY2(hint().contains(QStringLiteral("not cropped")), qPrintable(hint()));
    bar(QStringLiteral("Edit Wrap Outline"))->click();
    QVERIFY2(hint().contains(QStringLiteral("no wrap outline")), qPrintable(hint()));
    QVERIFY(!bar(QStringLiteral("Crop to Selection"))->isEnabled());
    item(QStringLiteral("Crop to Selection"))->trigger();
    QVERIFY2(hint().contains(QStringLiteral("Select part of a picture")), qPrintable(hint()));
    QCOMPARE(box(), placed);
    // Crop Left crops the frame's left edge in, the pixels staying put, even
    // though this picture exactly fills its frame and has nothing to pan.
    left->setValue(40);
    s.settle();
    // 40 in the publication's unit; the right edge does not move.
    const double cut = canvas->cropAmount(Qt::LeftEdge);
    QVERIFY2(cut > 1 && near(box().left(), placed.left() + cut, 0.5)
                 && near(box().right(), placed.right(), 0.5),
             qPrintable(QStringLiteral("%1 %2").arg(cut).arg(box().width())));
    s.shot(QStringLiteral("bar-crop-left"));
    QCOMPARE(s.w.undoStack()->undoText(), QStringLiteral("Crop Picture"));
    s.undo();
    QCOMPARE(box(), placed);
    // In Content mode the same box has nothing to slide, and says so.
    auto *mode = bar(QStringLiteral("Crop Mode"));
    QVERIFY(mode);
    mode->click();
    QCOMPARE(canvas->cropMode(), CanvasView::CropMode::Content);
    left = s.w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Crop Left"));
    left->setValue(40);
    s.settle();
    QVERIFY2(hint().contains(QStringLiteral("nothing to slide")), qPrintable(hint()));
    QVERIFY(near(left->value(), 0, 0.01));
    QCOMPARE(box(), placed);
    mode->click();
    QCOMPARE(canvas->cropMode(), CanvasView::CropMode::Frame);
    // The picture bar's Crop to Shape gives it an elliptical outline, and
    // the Crop menu's Remove Crop takes that off again.
    s.w.setTool(QStringLiteral("pointer"));
    s.settle();
    bar(QStringLiteral("Crop to Shape"))->click();
    QVERIFY(!s.pub()->object(id)->clip.isEmpty());
    item(QStringLiteral("Remove Crop"))->trigger();
    QVERIFY(s.pub()->object(id)->clip.isEmpty());

    // Ants, then the Crop button's Square Crop: cropped to them at once.
    chooseTool(&s.w, QStringLiteral("rectangle-select"));
    s.drag(QPointF(120, 80), QPointF(220, 140));
    QVERIFY(canvas->hasPixelSelection());
    QVERIFY(bar(QStringLiteral("Crop to Selection")));
    QVERIFY(bar(QStringLiteral("Crop to Selection"))->isEnabled());
    s.shot(QStringLiteral("ants"));
    item(QStringLiteral("Square Crop"))->trigger();
    s.settle();
    s.shot(QStringLiteral("menu-square-crop"));
    QVERIFY(!canvas->hasPixelSelection());
    QVERIFY2(near(box().left(), 120, 1.5) && near(box().width(), 100, 1.5),
             qPrintable(QString::number(box().width())));
    QVERIFY2(hint().contains(QStringLiteral("Cropped to the selection")), qPrintable(hint()));
    s.undo();
    QCOMPARE(box(), placed);

    // Ants, then the selection bar's own Crop to Selection button.
    chooseTool(&s.w, QStringLiteral("rectangle-select"));
    s.drag(QPointF(120, 80), QPointF(220, 140));
    QVERIFY(canvas->hasPixelSelection());
    QToolButton *toSelection = bar(QStringLiteral("Crop to Selection"));
    QVERIFY(toSelection && toSelection->isEnabled());
    toSelection->click();
    s.settle();
    s.shot(QStringLiteral("bar-crop-to-selection"));
    QVERIFY(!canvas->hasPixelSelection());
    QVERIFY(!toSelection->isEnabled());
    QVERIFY2(near(box().left(), 120, 1.5) && near(box().width(), 100, 1.5),
             qPrintable(QString::number(box().width())));
    s.undo();
    QCOMPARE(box(), placed);

    // Ants brought back while Square Crop is already the tool: the bar's
    // Crop to Selection lights up, and choosing Square Crop again crops too.
    item(QStringLiteral("Square Crop"))->trigger();
    canvas->setSelection({});
    s.settle();
    QVERIFY(s.clickMenu(QStringLiteral("edit.select.reselect")));
    QVERIFY(canvas->hasPixelSelection());
    QVERIFY(bar(QStringLiteral("Crop to Selection"))->isEnabled());
    item(QStringLiteral("Square Crop"))->trigger();
    s.settle();
    QVERIFY(!canvas->hasPixelSelection());
    QVERIFY2(cropped(), qPrintable(QString::number(box().width())));
    QCOMPARE(s.w.undoStack()->undoText(), QStringLiteral("Crop to Selection"));
    s.undo();
    QCOMPARE(box(), placed);
}

void JanStoriesRow::hueSaturationTurnsAndColourisesAPicture()
{
    // Story (JAN-1069): "I click the photograph, open Edit in Photo Filters,
    // add Hue/Saturation and turn the Hue to +120: the orange goes green.
    // Then I tick Colourise, the Saturation starts at 25%, the Hue I turned
    // greys out and the Colourise hue is the one I set: 240 makes it blue.
    // Undo brings the green back, and it is still blue when I open the file
    // again."
    // PhotoCraft: compose/src/adjust/color.rs `hue_saturation_in`.
    StoryWindow s(QStringLiteral("hue-saturation"));
    Scene scene(&s.w);
    QImage drawn(120, 80, QImage::Format_ARGB32);
    drawn.fill(QColor(200, 100, 50));
    const QString path = m_dir.filePath(QStringLiteral("orange.png"));
    QVERIFY(drawn.save(path));
    const QRectF placed(100, 100, 240, 160);
    const QString id = scene.picture(path, placed);
    QVERIFY(!id.isEmpty());
    s.settle();
    // The colour is read a quarter of the way in, not in the middle: a
    // selected picture has its centre-of-rotation marker there (JAN-1103).
    const QPointF look = placed.topLeft() + QPointF(placed.width() / 4, placed.height() / 4);
    QVERIFY2(s.pixel(look).red() > 150, qPrintable(describe(s.pixel(look))));

    chooseTool(&s.w, QStringLiteral("pointer"));
    s.click(placed.center());
    QCOMPARE(s.canvas()->selection(), QStringList{id});
    s.w.undoStack()->clear();

    // Type into a spin box the way a person does: select it all, type, Tab
    // on. (Return would press the dialog's OK while the spin box still has
    // the key.)
    const auto typeInto = [](QDoubleSpinBox *spin, const QString &text) {
        spin->setFocus();
        spin->selectAll();
        QTest::keyClicks(spin, text);
        QTest::keyClick(spin, Qt::Key_Tab);
    };
    // Do @a fill once the Photo Filters dialog is on screen. A zero timer is
    // not enough: clickMenu() settles while the menu is still open, so the
    // timer would fire before the dialog exists.
    const auto whenOpen = [&s](std::function<void(QDialog *)> fill) {
        auto *poll = new QTimer(&s.w);
        poll->setInterval(50);
        QObject::connect(poll, &QTimer::timeout, poll, [poll, fill, &s] {
            auto *dialog = s.w.findChild<QDialog *>(QStringLiteral("photoFiltersDialog"));
            if (!dialog || !dialog->isVisible())
                return;
            poll->stop();
            poll->deleteLater();
            fill(dialog);
            // A check that failed in @a fill left it open; close it so the
            // story reports the failure instead of hanging on exec().
            if (dialog->isVisible())
                dialog->reject();
        });
        poll->start();
    };
    const auto clickOk = [](QDialog *dialog) {
        auto *buttons = dialog->findChild<QDialogButtonBox *>();
        QVERIFY(buttons);
        QTest::mouseClick(buttons->button(QDialogButtonBox::Ok), Qt::LeftButton);
    };

    // Add Hue/Saturation from the Adjustments and turn the hue +120°.
    bool added = false;
    whenOpen([&](QDialog *dialog) {
        auto *catalogue = dialog->findChild<QListWidget *>(QStringLiteral("filterCatalogue"));
        QVERIFY(catalogue);
        const QList<QListWidgetItem *> found =
            catalogue->findItems(QStringLiteral("Hue/Saturation"), Qt::MatchExactly);
        QCOMPARE(found.size(), 1);
        catalogue->scrollToItem(found.first());
        QTest::mouseClick(catalogue->viewport(), Qt::LeftButton, Qt::NoModifier,
                          catalogue->visualItemRect(found.first()).center());
        QTest::mouseClick(dialog->findChild<QPushButton *>(QStringLiteral("filterAdd")),
                          Qt::LeftButton);
        auto *hue = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("filterValue0"));
        auto *colourise = dialog->findChild<QCheckBox *>(QStringLiteral("filterValue3"));
        auto *colourHue = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("filterValue4"));
        QVERIFY(hue && colourise && colourHue);
        QVERIFY(!colourise->isChecked());
        QVERIFY(hue->isEnabled());
        QVERIFY2(!colourHue->isEnabled(), "the Colourise hue waits for Colourise");
        typeInto(hue, QStringLiteral("120"));
        QCOMPARE(hue->value(), 120.0);
        added = true;
        clickOk(dialog);
    });
    QVERIFY(s.clickMenu(QStringLiteral("edit.edit-in-photo-filters")));
    s.settle();
    QVERIFY2(added, "the Photo Filters dialog never opened");
    s.shot(QStringLiteral("turned"));

    const auto filters = [&](Doc::Publication *pub) { return pub->object(id)->picture.filters.filters; };
    QCOMPARE(filters(s.pub()).size(), 1);
    QCOMPARE(filters(s.pub()).first().kind, Pic::FilterKind::HueSaturation);
    QCOMPARE(filters(s.pub()).first().value(0), 120.0);
    QCOMPARE(s.w.undoStack()->count(), 1);
    const auto isGreen = [](const QColor &c) {
        return c.green() > 150 && c.red() < 110 && c.blue() < 150 && c.blue() > c.red();
    };
    const auto isBlue = [](const QColor &c) {
        return c.blue() > 150 && c.red() < 110 && c.green() < 110;
    };
    QVERIFY2(isGreen(s.pixel(look)), qPrintable(describe(s.pixel(look))));

    // Colourise: click the picture again, open the dialog again, pick the
    // filter in the stack, tick it.
    s.click(placed.center());
    QCOMPARE(s.canvas()->selection(), QStringList{id});
    bool colourised = false;
    whenOpen([&](QDialog *dialog) {
        auto *stack = dialog->findChild<QListWidget *>(QStringLiteral("filterStack"));
        QVERIFY(stack && stack->count() == 1);
        QTest::mouseClick(stack->viewport(), Qt::LeftButton, Qt::NoModifier,
                          stack->visualItemRect(stack->item(0)).center());
        auto *hue = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("filterValue0"));
        auto *saturation = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("filterValue1"));
        auto *colourise = dialog->findChild<QCheckBox *>(QStringLiteral("filterValue3"));
        auto *colourHue = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("filterValue4"));
        QVERIFY(hue && saturation && colourise && colourHue);
        QCOMPARE(hue->value(), 120.0);
        QTest::mouseClick(colourise, Qt::LeftButton, Qt::NoModifier,
                          QPoint(8, colourise->height() / 2));
        QVERIFY(colourise->isChecked());
        // Shown as the percentage it is, not the 0.25 it is stored as (JAN-1079).
        QCOMPARE(saturation->value(), 25.0);
        QCOMPARE(saturation->text(), QStringLiteral("25 %"));
        QVERIFY2(!hue->isEnabled(), "the turn is not used while Colourise is on");
        QVERIFY(colourHue->isEnabled());
        typeInto(colourHue, QStringLiteral("240"));
        typeInto(saturation, QStringLiteral("60"));
        QCOMPARE(saturation->text(), QStringLiteral("60 %"));
        colourised = true;
        clickOk(dialog);
    });
    QVERIFY(s.clickMenu(QStringLiteral("edit.edit-in-photo-filters")));
    s.settle();
    QVERIFY2(colourised, "the Photo Filters dialog never opened the second time");
    s.shot(QStringLiteral("colourised"));
    QCOMPARE(filters(s.pub()).first().value(3), 1.0);
    QCOMPARE(filters(s.pub()).first().value(4), 240.0);
    QCOMPARE(filters(s.pub()).first().value(1), 0.6);
    // The turn is kept for when Colourise goes off again.
    QCOMPARE(filters(s.pub()).first().value(0), 120.0);
    QVERIFY2(isBlue(s.pixel(look)), qPrintable(describe(s.pixel(look))));

    s.undo();
    QCOMPARE(filters(s.pub()).first().value(3), 0.0);
    QVERIFY2(isGreen(s.pixel(look)), qPrintable(describe(s.pixel(look))));
    s.redo();
    QVERIFY2(isBlue(s.pixel(look)), qPrintable(describe(s.pixel(look))));

    // Saved and opened again, it is the same filter with the same values --
    // Colourise on, and the +120 turn kept underneath -- and still blue.
    const QString file = m_dir.filePath(QStringLiteral("hue-saturation.pagc"));
    QVERIFY(s.saveAs(file));
    const QList<Pic::Filter> saved = filters(s.pub());
    REOPEN_AND(file, {
        const QList<Pic::Filter> back = filters(pub);
        QCOMPARE(back.size(), 1);
        QCOMPARE(back.first().kind, Pic::FilterKind::HueSaturation);
        QCOMPARE(back.first().values, saved.first().values);
        again.settle();
        QVERIFY2(isBlue(again.pixel(placed.center())),
                 qPrintable(describe(again.pixel(placed.center()))));
    });
}

// JAN-1106: Jan, 29 Dec 2026, *"when I select text and draw a box... the text
// should be the height of the box... not normal text in a box. If I want the
// icon to just be a text field... I just click on the canvas and a flashing
// text cursor line appears, and the box around the text appears when I click
// away/finish text. Also the text should have a right button click
// 'properties' that show its font, font size, Colour (inside and outline)"*.
class JanTextToolRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aDrawnBoxIsTheHeightOfTheLettersAndAResizeRescalesThem();
    void aClickTypesAtABlinkingCaretAndTheBoxComesAfter();
    void propertiesSetsFontSizeFillAndOutlineOneUndoEach();
    void anOutlineIsDrawnRoundTheLettersAndSaved();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(JanTextToolRow, "stories/JanTextToolRow", 2520, 4);

namespace {

/** The ink of @a id's first line of letters, in page coordinates. */
QRectF letterInk(Doc::Publication *pub, const QString &id)
{
    const PageObject *o = pub->object(id);
    if (!o)
        return {};
    const Text::FrameResult *laid = pub->layoutFor(o->storyId).frame(id);
    if (!laid || laid->lines.isEmpty())
        return {};
    return Text::glyphOutline(laid->lines.first()).boundingRect();
}

/** Pixels in @a image inside @a area within @a tolerance of @a colour. */
int pixelsNear(const QImage &image, const QRect &area, const QColor &colour, int tolerance = 40)
{
    int count = 0;
    const QRect inside = area.intersected(image.rect());
    for (int y = inside.top(); y <= inside.bottom(); ++y)
        for (int x = inside.left(); x <= inside.right(); ++x) {
            const QColor c = image.pixelColor(x, y);
            if (qAbs(c.red() - colour.red()) < tolerance
                && qAbs(c.green() - colour.green()) < tolerance
                && qAbs(c.blue() - colour.blue()) < tolerance)
                ++count;
        }
    return count;
}

/** The text's first character's format, as the story holds it. */
Text::ResolvedChar firstChar(Doc::Publication *pub, const QString &id)
{
    return pub->storyCharFormat(pub->object(id)->storyId);
}

/** Right-click @a id's letters and choose Properties…; the dialog it opens. */
QDialog *openProperties(StoryWindow &s, const QString &id)
{
    const QRectF ink = letterInk(s.pub(), id);
    QPointF onInk;
    const PageObject *o = s.pub()->object(id);
    for (double y = ink.top(); y < ink.bottom() && onInk.isNull(); y += 0.5)
        for (double x = ink.left(); x < ink.right() && onInk.isNull(); x += 0.5)
            if (s.pub()->hits(*o, QPointF(x, y)))
                onInk = QPointF(x, y);
    if (onInk.isNull())
        return nullptr;
    const QPoint at = s.at(onInk);
    QTest::mousePress(s.canvas()->viewport(), Qt::RightButton, Qt::NoModifier, at);
    QTest::mouseRelease(s.canvas()->viewport(), Qt::RightButton, Qt::NoModifier, at);
    s.settle();
    auto *menu = s.w.findChild<QMenu *>(QStringLiteral("canvas:contextMenu"));
    if (!menu || !menu->isVisible())
        return nullptr;
    QAction *properties = nullptr;
    for (QAction *a : menu->actions())
        if (a->text() == QStringLiteral("Properties…"))
            properties = a;
    menu->close();
    if (!properties || properties->toolTip().isEmpty())
        return nullptr;
    properties->trigger();
    s.settle();
    return s.w.findChild<QDialog *>(QStringLiteral("textPropertiesDialog"));
}

/** Press swatch @a key in @a dialog and choose @a colour in its picker. */
bool pickColour(StoryWindow &s, QDialog *dialog, const QString &key, const QColor &colour)
{
    auto *button = dialog->findChild<QToolButton *>(QStringLiteral("textProperties:") + key);
    if (!button)
        return false;
    button->click();
    s.settle();
    auto *picker = dialog->findChild<QColorDialog *>(QStringLiteral("textProperties:") + key
                                                     + QStringLiteral("Picker"));
    if (!picker || !picker->isVisible())
        return false;
    picker->setCurrentColor(colour);
    picker->accept();
    s.settle();
    return true;
}

} // namespace

void JanTextToolRow::aDrawnBoxIsTheHeightOfTheLettersAndAResizeRescalesThem()
{
    // Story: "I pick Artistic Text and drag a box 120pt tall, and type HELLO.
    // The capitals run from the top of my box to the bottom of it. I drag the
    // bottom handle down and the letters grow with the box."
    StoryWindow s(QStringLiteral("jan1106-box"));
    chooseTool(&s.w, QStringLiteral("artistic-text"));
    s.drag(QPointF(100, 200), QPointF(400, 320));
    QVERIFY(s.canvas()->isEditingText());
    s.type(QStringLiteral("HELLO"));
    s.shot(QStringLiteral("typed"));
    s.canvas()->endTextEdit();
    s.settle();
    const PageObject *o = onlyObject(s.pub());
    QVERIFY(o);
    const QString id = o->id;
    QCOMPARE(o->type, ObjectType::ArtisticText);

    // To within the overshoot a round letter has past the capital's line
    // and the baseline in any face: the O of HELLO is a couple of points
    // proud at this size.
    const QRectF ink = letterInk(s.pub(), id);
    QVERIFY2(qAbs(ink.top() - 200) < 4.0 && qAbs(ink.bottom() - 320) < 4.0,
             qPrintable(QStringLiteral("drew 200..320, the capitals are %1..%2")
                            .arg(ink.top()).arg(ink.bottom())));
    // Not ordinary type in a frame: well over the 0.7 × height it used to be.
    const double size = firstChar(s.pub(), id).size;
    QVERIFY2(size > 120.0, qPrintable(QStringLiteral("size %1pt").arg(size)));
    // The width followed the text, which is longer than the box drawn.
    QVERIFY(qAbs(s.pub()->object(id)->box.width() - (ink.right() - o->box.left())) < size * 0.2);

    // Resized from the bottom handle: the letters scale with the box.
    chooseTool(&s.w, QStringLiteral("pointer"));
    s.canvas()->setSelection({id});
    s.settle();
    const QRectF box = s.pub()->object(id)->box;
    s.drag(QPointF(box.center().x(), box.bottom()), QPointF(box.center().x(), box.bottom() + 90));
    const QRectF grown = s.pub()->object(id)->box;
    const double factor = grown.height() / box.height();
    QVERIFY2(factor > 1.3, qPrintable(QStringLiteral("the box went %1 -> %2")
                                          .arg(box.height()).arg(grown.height())));
    QVERIFY(qAbs(firstChar(s.pub(), id).size - size * factor) < size * factor * 0.02);
    const QRectF grownInk = letterInk(s.pub(), id);
    QVERIFY(qAbs(grownInk.height() - ink.height() * factor) < 3.0);
    s.shot(QStringLiteral("resized"));
}

void JanTextToolRow::aClickTypesAtABlinkingCaretAndTheBoxComesAfter()
{
    // Story: "I pick Artistic Text and click on the page. A cursor blinks
    // there and no box. I type, then click away, and the box is round it. A
    // click and a click away with nothing typed leaves nothing."
    StoryWindow s(QStringLiteral("jan1106-click"));
    chooseTool(&s.w, QStringLiteral("artistic-text"));
    // The box is a line round the object's bounds in the selection's colour,
    // so that is where it is looked for: along the top and bottom edges,
    // which the caret -- one upright pixel -- cannot fill, whatever colour a
    // machine's theme draws it in.
    const auto boxEdges = [&](const QString &objectId) {
        const QImage image = s.canvas()->viewport()->grab().toImage();
        const QRect r = s.canvas()->toViewport(s.pub()->object(objectId)->bounds()).toRect();
        // Blue enough to be the selection's line, antialiased into the page
        // or not.
        int count = 0;
        for (int y : {r.top(), r.bottom()})
            for (int dy = -1; dy <= 1; ++dy)
                for (int x = r.left(); x <= r.right(); ++x) {
                    if (!image.rect().contains(x, y + dy))
                        continue;
                    const QColor c = image.pixelColor(x, y + dy);
                    if (c.blue() - c.red() > 40 && c.blue() - c.green() > 20)
                        ++count;
                }
        return std::pair<int, int>(count, r.width());
    };
    s.click(QPointF(120, 150));
    QVERIFY(s.canvas()->isEditingText());
    QVERIFY(s.canvas()->textEditor()->isCaretBlinking());
    s.type(QStringLiteral("Plain text"));
    const QString id = onlyObject(s.pub())->id;
    s.shot(QStringLiteral("typing"));
    const auto typing = boxEdges(id);
    // A caret's ends may touch the two edges; a box would run along them.
    QVERIFY2(typing.first * 4 < typing.second,
             qPrintable(QStringLiteral("%1 pixels of box edge while typing, box %2 wide")
                            .arg(typing.first).arg(typing.second)));

    s.click(QPointF(500, 600));
    QVERIFY(!s.canvas()->isEditingText());
    QCOMPARE(s.pub()->objects().size(), 1);
    QCOMPARE(s.canvas()->selection(), QStringList{id});
    s.shot(QStringLiteral("finished"));
    const auto finished = boxEdges(id);
    QVERIFY2(finished.first > finished.second,
             qPrintable(QStringLiteral("%1 pixels of box edge once finished, box %2 wide")
                            .arg(finished.first).arg(finished.second)));

    // Finishing keeps the Text tool in hand, box and knob on show (JAN-1150;
    // JAN-1142 went back to the Pointer here). Empty: nothing is left.
    QCOMPARE(s.w.activeTool(), QStringLiteral("artistic-text"));
    chooseTool(&s.w, QStringLiteral("artistic-text"));
    s.click(QPointF(120, 500));
    QVERIFY(s.canvas()->isEditingText());
    QCOMPARE(s.pub()->objects().size(), 2);
    s.click(QPointF(500, 700));
    QCOMPARE(s.pub()->objects().size(), 1);
    QCOMPARE(s.pub()->objects().first().id, id);

    // A drawn box shows while it is typed into: that one is a size.
    chooseTool(&s.w, QStringLiteral("artistic-text"));
    s.drag(QPointF(100, 300), QPointF(300, 360));
    QVERIFY(s.canvas()->isEditingText());
    s.type(QStringLiteral("Big"));
    const QString big = s.pub()->objects().last().id;
    const auto drawn = boxEdges(big);
    QVERIFY(drawn.first > drawn.second);
}

void JanTextToolRow::propertiesSetsFontSizeFillAndOutlineOneUndoEach()
{
    // Story: "I right-click my headline and choose Properties. I change the
    // font, the size, the inside colour and the outline, and each one shows
    // at once. Ctrl+Z takes back one change at a time."
    StoryWindow s(QStringLiteral("jan1106-properties"));
    chooseTool(&s.w, QStringLiteral("artistic-text"));
    s.drag(QPointF(100, 200), QPointF(400, 260));
    s.type(QStringLiteral("HEADLINE"));
    s.canvas()->endTextEdit();
    s.settle();
    const QString id = onlyObject(s.pub())->id;
    chooseTool(&s.w, QStringLiteral("pointer"));

    QDialog *dialog = openProperties(s, id);
    QVERIFY2(dialog && dialog->isVisible(), "right-click > Properties… opened no dialog");
    Doc::UndoStack *undo = s.w.undoStack();
    const Text::ResolvedChar was = firstChar(s.pub(), id);
    int entries = undo->count();

    // Font.
    auto *font = dialog->findChild<QComboBox *>(QStringLiteral("textProperties:font"));
    QVERIFY(font);
    QCOMPARE(font->currentText(), was.family);
    int other = -1;
    for (int i = 0; i < font->count() && other < 0; ++i)
        if (font->itemText(i) != was.family)
            other = i;
    QVERIFY(other >= 0);
    font->setCurrentIndex(other);
    Q_EMIT font->activated(other);
    s.settle();
    QCOMPARE(firstChar(s.pub(), id).family, font->itemText(other));
    QCOMPARE(undo->count(), ++entries);

    // Size, typed.
    auto *size = dialog->findChild<QComboBox *>(QStringLiteral("textProperties:size"));
    QVERIFY(size);
    const QRectF before = s.pub()->object(id)->box;
    size->lineEdit()->setText(QStringLiteral("96"));
    Q_EMIT size->lineEdit()->editingFinished();
    s.settle();
    QCOMPARE(firstChar(s.pub(), id).size, 96.0);
    QCOMPARE(undo->count(), ++entries);
    QVERIFY2(s.pub()->object(id)->box.height() != before.height(),
             "the box did not follow the new size");

    // Fill.
    QVERIFY(pickColour(s, dialog, QStringLiteral("fill"), QColor(QStringLiteral("#ffd400"))));
    QCOMPARE(Ink::display(firstChar(s.pub(), id).colour, s.pub()->inkContext()).name(),
             QStringLiteral("#ffd400"));
    QCOMPARE(undo->count(), ++entries);

    // Outline: the colour, which gives it a point of width, then the width.
    QVERIFY(pickColour(s, dialog, QStringLiteral("outline"), QColor(QStringLiteral("#c00000"))));
    Text::ResolvedChar now = firstChar(s.pub(), id);
    QCOMPARE(Ink::display(now.outline, s.pub()->inkContext()).name(), QStringLiteral("#c00000"));
    QCOMPARE(now.outlineWidth, 1.0);
    QCOMPARE(undo->count(), ++entries);
    auto *width = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("textProperties:outlineWidth"));
    QVERIFY(width);
    QCOMPARE(width->value(), 1.0);
    width->setValue(4.0);
    s.settle();
    QCOMPARE(firstChar(s.pub(), id).outlineWidth, 4.0);
    QCOMPARE(undo->count(), ++entries);

    // Bold, alignment and line spacing are there too.
    QVERIFY(dialog->findChild<QCheckBox *>(QStringLiteral("textProperties:bold")));
    QVERIFY(dialog->findChild<QCheckBox *>(QStringLiteral("textProperties:italic")));
    QVERIFY(dialog->findChild<QComboBox *>(QStringLiteral("textProperties:align")));
    QVERIFY(dialog->findChild<QDoubleSpinBox *>(QStringLiteral("textProperties:lineSpacing")));
    s.shot(QStringLiteral("dialog"));
    dialog->close();
    s.settle();

    // One Undo per change, newest first.
    s.undo();
    QCOMPARE(firstChar(s.pub(), id).outlineWidth, 1.0);
    s.undo();
    QVERIFY(!firstChar(s.pub(), id).hasOutline());
    s.undo();
    QCOMPARE(firstChar(s.pub(), id).colour, was.colour);
    s.undo();
    QCOMPARE(firstChar(s.pub(), id).size, was.size);
    s.undo();
    QCOMPARE(firstChar(s.pub(), id).family, was.family);
}

void JanTextToolRow::anOutlineIsDrawnRoundTheLettersAndSaved()
{
    // Story: "White letters with a red outline show red round every letter on
    // the page, and are still outlined after I save and reopen."
    StoryWindow s(QStringLiteral("jan1106-outline"));
    chooseTool(&s.w, QStringLiteral("artistic-text"));
    s.drag(QPointF(100, 200), QPointF(400, 280));
    s.type(QStringLiteral("OUTLINE"));
    s.canvas()->endTextEdit();
    s.settle();
    const QString id = onlyObject(s.pub())->id;
    chooseTool(&s.w, QStringLiteral("pointer"));
    s.canvas()->setSelection({});
    s.settle();
    const QColor red(QStringLiteral("#d01010"));
    const QRect area = s.canvas()->toViewport(s.pub()->object(id)->box).toRect();
    QCOMPARE(pixelsNear(s.canvas()->viewport()->grab().toImage(), area, red), 0);

    QDialog *dialog = openProperties(s, id);
    QVERIFY(dialog);
    QVERIFY(pickColour(s, dialog, QStringLiteral("fill"), Qt::white));
    QVERIFY(pickColour(s, dialog, QStringLiteral("outline"), red));
    dialog->findChild<QDoubleSpinBox *>(QStringLiteral("textProperties:outlineWidth"))
        ->setValue(3.0);
    dialog->close();
    s.canvas()->setSelection({});
    s.settle();
    const QImage shown = s.canvas()->viewport()->grab().toImage();
    QVERIFY2(pixelsNear(shown, area, red) > 200,
             qPrintable(QStringLiteral("%1 red pixels round the letters")
                            .arg(pixelsNear(shown, area, red))));
    s.shot(QStringLiteral("outlined"));

    const QString file = m_dir.filePath(QStringLiteral("jan1106-outline.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        const PageObject &o = pub->objects().first();
        const Text::ResolvedChar back = pub->storyCharFormat(o.storyId);
        QCOMPARE(back.outlineWidth, 3.0);
        QCOMPARE(Ink::display(back.outline, pub->inkContext()).name(), red.name());
    });
}

// JAN-1142: Jan, 31 Dec 2026, *"The text feature is too buggy. First time I
// selected it and made the box, as soon as I typed the box vanished and
// default text typed. This new box wouldn't move nor resize... and when I
// clicked elsewhere could not be reselected. I had to control+z to make it go
// away. I then had to choose another icon before re-choosing the text one.
// This time the text fit the box I drew... but again could not be moved,
// resized, rotated etc"*. Every case starts from a fresh window and reaches
// the tool the way a hand does — resting on the rail and clicking — and
// never picks the Pointer itself: Jan did not.
class JanTextToolBugsRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theFirstBoxDrawnFillsWithLettersAndStays();
    void finishedTextIsReselectedByAClick();
    void finishedTextMovesResizesAndTurns();
    void theTextToolWorksTwiceInARow();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(JanTextToolBugsRow, "stories/JanTextToolBugsRow", 2530, 4);

namespace {

/** Choose @a id from the Tools rail as a hand does: the pointer rests on
 *  the slot, long enough for its flyout, then clicks. */
void handPicksTool(StoryWindow &s, const QString &id)
{
    auto *slot = s.w.findChild<QToolButton *>(QStringLiteral("tool:%1").arg(id));
    QVERIFY2(slot, qPrintable(id));
    const QPoint middle = slot->rect().center();
    QTest::mouseMove(slot, middle);
    QTest::qWait(ToolFlyout::kOpenDelayMs + 100);
    QTest::mouseClick(slot, Qt::LeftButton, Qt::NoModifier, middle);
    s.settle();
    QCOMPARE(s.w.activeTool(), id);
    // And over to the page, hovering on the way as a pointer does.
    for (const QPointF page : {QPointF(30, 30), QPointF(60, 80), QPointF(90, 150)})
        QTest::mouseMove(s.canvas()->viewport(), s.at(page));
    s.settle();
}

/** Somewhere on @a id's letters that hits it, in page coordinates. */
QPointF onLetters(Doc::Publication *pub, const QString &id)
{
    const QRectF ink = letterInk(pub, id);
    const PageObject *o = pub->object(id);
    for (double y = ink.center().y(); y < ink.bottom(); y += 0.5)
        for (double x = ink.left(); x < ink.right(); x += 0.5)
            if (pub->hits(*o, QPointF(x, y)))
                return QPointF(x, y);
    return {};
}

} // namespace

void JanTextToolBugsRow::theFirstBoxDrawnFillsWithLettersAndStays()
{
    // Story: "I open the app, pick Artistic Text for the first time and drag a
    // box. I type, and the letters fill the box I drew. The box stays round
    // them."
    StoryWindow s(QStringLiteral("jan1142-first"));
    handPicksTool(s, QStringLiteral("artistic-text"));
    s.drag(QPointF(100, 200), QPointF(400, 300));
    QVERIFY(s.canvas()->isEditingText());
    // The pointer comes off the page after the drag before a key is pressed.
    QTest::mouseMove(s.canvas()->viewport(), s.at(QPointF(420, 320)));
    s.settle();
    s.type(QStringLiteral("HELLO"));
    s.shot(QStringLiteral("typed"));
    const PageObject *o = onlyObject(s.pub());
    QVERIFY(o);
    const QString id = o->id;
    const double size = firstChar(s.pub(), id).size;
    QVERIFY2(size > 100.0, qPrintable(QStringLiteral("a 100pt-tall box typed at %1pt").arg(size)));
    const QRectF ink = letterInk(s.pub(), id);
    QVERIFY2(qAbs(ink.top() - 200) < 4.0 && qAbs(ink.bottom() - 300) < 4.0,
             qPrintable(QStringLiteral("drew 200..300, the capitals are %1..%2")
                            .arg(ink.top()).arg(ink.bottom())));
    // The box is shown round what is typed: it is selected and drawn.
    QCOMPARE(s.canvas()->selection(), QStringList{id});
    QVERIFY(s.canvas()->selectionBoxShown());

    // And its handles work while it is typed into: the bottom one, dragged
    // down, makes the letters bigger, and the typing carries on.
    const QRectF box = s.pub()->object(id)->box;
    const QPointF bottom(box.center().x(), box.bottom());
    s.drag(bottom, bottom + QPointF(0, 60));
    QVERIFY2(s.pub()->object(id)->box.height() > box.height() * 1.3,
             qPrintable(QStringLiteral("the box went %1 -> %2 tall")
                            .arg(box.height()).arg(s.pub()->object(id)->box.height())));
    QVERIFY(firstChar(s.pub(), id).size > size * 1.3);
    QVERIFY(s.canvas()->isEditingText());
    QCOMPARE(s.pub()->objects().size(), 1);
}

void JanTextToolBugsRow::finishedTextIsReselectedByAClick()
{
    // Story: "I type a headline and click away. Its outline and turn knob stay
    // while the Text tool is in hand. I pick another tool and the box goes;
    // I click on the text and it comes back, and the tool is Text again."
    // (JAN-1142, as JAN-1150 changed it.)
    StoryWindow s(QStringLiteral("jan1142-reselect"));
    handPicksTool(s, QStringLiteral("artistic-text"));
    s.drag(QPointF(100, 200), QPointF(400, 260));
    s.type(QStringLiteral("HELLO"));
    const QString id = onlyObject(s.pub())->id;
    s.click(QPointF(500, 700));
    QVERIFY(!s.canvas()->isEditingText());
    QCOMPARE(s.pub()->objects().size(), 1);
    QCOMPARE(s.w.activeTool(), QStringLiteral("artistic-text"));
    QCOMPARE(s.canvas()->selection(), QStringList{id});
    QVERIFY(s.canvas()->selectionBoxShown());
    QVERIFY(s.canvas()->showsTurnHandle());
    s.shot(QStringLiteral("kept"));

    // Another tool, and a click away, lets it go.
    s.w.setTool(QStringLiteral("pointer"));
    s.click(QPointF(500, 700));
    QVERIFY(s.canvas()->selection().isEmpty());
    QCOMPARE(s.pub()->objects().size(), 1);

    const QPointF letter = onLetters(s.pub(), id);
    QVERIFY(!letter.isNull());
    s.click(letter);
    QCOMPARE(s.canvas()->selection(), QStringList{id});
    QCOMPARE(s.w.activeTool(), QStringLiteral("artistic-text"));
    QVERIFY(s.canvas()->isEditingText());
    QVERIFY(s.canvas()->selectionBoxShown());
    QCOMPARE(s.pub()->objects().size(), 1);
    s.shot(QStringLiteral("reselected"));
}

void JanTextToolBugsRow::finishedTextMovesResizesAndTurns()
{
    // Story: "I type a headline and click away. I drag it somewhere else by
    // its outline, drag its corner to make it bigger, and turn it by its knob
    // -- all with the Text tool still in hand." (JAN-1150)
    StoryWindow s(QStringLiteral("jan1142-transform"));
    s.canvas()->setViewOption(QStringLiteral("snapping"), false);
    handPicksTool(s, QStringLiteral("artistic-text"));
    s.drag(QPointF(100, 200), QPointF(400, 260));
    s.type(QStringLiteral("HELLO"));
    const QString id = onlyObject(s.pub())->id;
    s.click(QPointF(500, 700));
    QVERIFY(!s.canvas()->isEditingText());

    // Moved by its outline: just above the top edge, a quarter of the way
    // along, clear of the handles and the knob.
    const QRectF before = s.pub()->object(id)->box;
    const QPointF edge(before.left() + before.width() / 4.0, before.top() - 1.0);
    s.drag(edge, edge + QPointF(60, 120));
    const QRectF moved = s.pub()->object(id)->box;
    QVERIFY2(QLineF(moved.topLeft(), before.topLeft() + QPointF(60, 120)).length() < 2.0,
             qPrintable(QStringLiteral("dragged by (60,120), the box went from (%1,%2) to (%3,%4)")
                            .arg(before.left()).arg(before.top())
                            .arg(moved.left()).arg(moved.top())));
    QCOMPARE(moved.size(), before.size());
    QCOMPARE(s.canvas()->selection(), QStringList{id});
    QCOMPARE(s.w.activeTool(), QStringLiteral("artistic-text"));

    // Resized from its bottom handle: the letters grow with it.
    const double size = firstChar(s.pub(), id).size;
    const QPointF bottom(moved.center().x(), moved.bottom());
    s.drag(bottom, bottom + QPointF(0, 60));
    const QRectF grown = s.pub()->object(id)->box;
    QVERIFY2(grown.height() > moved.height() * 1.3,
             qPrintable(QStringLiteral("the box went %1 -> %2 tall")
                            .arg(moved.height()).arg(grown.height())));
    QVERIFY(firstChar(s.pub(), id).size > size * 1.3);

    // Turned by its knob.
    QVERIFY(s.canvas()->showsTurnHandle());
    const QPointF knob = s.canvas()->turnKnob();
    const QPointF centre = grown.center();
    const QPointF arm = knob - centre;
    const QPointF quarter(-arm.y(), arm.x());
    s.drag(knob, centre + quarter, 8);
    const double turned = s.pub()->object(id)->rotation;
    QVERIFY2(qAbs(qAbs(turned) - 90) < 5,
             qPrintable(QStringLiteral("turned %1°").arg(turned)));
    QCOMPARE(s.pub()->objects().size(), 1);
    s.shot(QStringLiteral("turned"));
}

void JanTextToolBugsRow::theTextToolWorksTwiceInARow()
{
    // Story: "I type one headline, click away, pick Artistic Text again and
    // drag another box: it fills with letters too. I take the second back with
    // Ctrl+Z, pick Artistic Text again and drag a third, and that works."
    StoryWindow s(QStringLiteral("jan1142-twice"));
    handPicksTool(s, QStringLiteral("artistic-text"));
    s.drag(QPointF(100, 100), QPointF(400, 160));
    s.type(QStringLiteral("ONE"));
    s.click(QPointF(500, 700));
    QCOMPARE(s.pub()->objects().size(), 1);

    const auto drawAndType = [&](double top, const QString &word) -> QString {
        handPicksTool(s, QStringLiteral("artistic-text"));
        const int was = s.pub()->objects().size();
        s.drag(QPointF(100, top), QPointF(400, top + 80));
        if (!s.canvas()->isEditingText() || s.pub()->objects().size() != was + 1)
            return {};
        s.type(word);
        return s.pub()->objects().last().id;
    };

    const QString two = drawAndType(300, QStringLiteral("TWO"));
    QVERIFY2(!two.isEmpty(), "the second drag with the tool picked again drew nothing");
    QVERIFY2(firstChar(s.pub(), two).size > 80.0,
             qPrintable(QStringLiteral("an 80pt box typed at %1pt")
                            .arg(firstChar(s.pub(), two).size)));
    QCOMPARE(s.pub()->objects().size(), 2);

    // Jan's way out: Ctrl+Z while typing, and the tool chosen again.
    s.undo();
    s.settle();
    const QString three = drawAndType(500, QStringLiteral("THREE"));
    QVERIFY2(!three.isEmpty(), "after Ctrl+Z the tool picked again drew nothing");
    QVERIFY2(firstChar(s.pub(), three).size > 80.0,
             qPrintable(QStringLiteral("an 80pt box typed at %1pt")
                            .arg(firstChar(s.pub(), three).size)));
    QVERIFY(s.canvas()->selectionBoxShown());
    s.shot(QStringLiteral("third"));
}

// --------------------------------------------------------------------------
// JAN-1143: the bar that floats over highlighted text, from Jan's screenshots
// of a notes editor's selection bar. Each case runs on Artistic Text and on
// frame text, because those are the two ways text is typed on a PAGE page.

class JanTextBarRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theBarShowsOverAHighlightAndHidesWhenItCollapses();
    void theToggleButtonsEachApplyAndUndoInOneStep();
    void eachPulldownAppliesAndUndoesInOneStep();
    void aStyleTheFileLacksIsAddedInTheSameUndo();
    void theRightClickMenuOnHighlightedText();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(JanTextBarRow, "stories/JanTextBarRow", 2540, 5);

namespace {

/** Draw a frame with the Frame Text tool and type @a words into it. */
QString typeFrameText(StoryWindow &s, const QString &words)
{
    s.w.setTool(QStringLiteral("frame-text"));
    s.drag(QPointF(100, 160), QPointF(420, 360));
    s.type(words);
    const PageObject *o = onlyObject(s.pub());
    return o ? o->id : QString();
}

/** The two kinds of text a case is told on, each in its own window. */
QString typeKind(StoryWindow &s, WindowTest *t, bool frame, const QString &words)
{
    return frame ? typeFrameText(s, words) : typeArtisticText(s, t, words);
}

/** Highlight the last word typed, with the keys a person uses. */
void highlightLastWord(StoryWindow &s)
{
    s.keys(QKeySequence(Qt::Key_End));
    s.keys(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Left));
}

/** The resolved formatting of the letter at @a offset of the first paragraph. */
Text::ResolvedChar charAt(Doc::Publication *pub, int offset)
{
    const Text::Story *story = onlyStory(pub);
    const Text::Paragraph &p = story->paragraphs.at(0);
    return pub->textStyles().resolve(*story, p, p.formatAt(offset));
}

/** Right-click the letter at @a offset of the first paragraph and return the
 *  canvas menu that opens, or null. */
QMenu *rightClickAt(StoryWindow &s, const QString &storyId, int offset)
{
    s.click(letterAt(s.pub(), storyId, 0, offset), Qt::NoModifier, Qt::RightButton);
    auto *menu = s.w.findChild<QMenu *>(QStringLiteral("canvas:contextMenu"));
    return menu && menu->isVisible() ? menu : nullptr;
}

bool sameColour(const QColor &a, const QColor &b)
{
    return qAbs(a.red() - b.red()) <= 2 && qAbs(a.green() - b.green()) <= 2
        && qAbs(a.blue() - b.blue()) <= 2;
}

QAction *barAction(TextFloatBar *bar, const QString &name)
{
    return bar->findChild<QAction *>(name);
}

/** Open the pulldown behind @a key as the button does, so its about-to-show
 *  sync runs; `popup` rather than the button's own `exec`, which would be a
 *  nested event loop nobody under the offscreen platform can close. */
QMenu *openPulldown(StoryWindow &s, TextFloatBar *bar, const QString &key)
{
    QMenu *menu = bar->menu(key);
    QToolButton *b = bar->button(key);
    if (!menu || !b)
        return nullptr;
    menu->popup(b->mapToGlobal(QPoint(0, b->height())));
    s.settle();
    return menu;
}

} // namespace

void JanTextBarRow::theBarShowsOverAHighlightAndHidesWhenItCollapses()
{
    // Story: "I highlight a word and a little bar comes up just above it, not
    // over it. I press an arrow key and the highlight goes, and so does the
    // bar. Same in a text frame. Escape finishes and the bar is gone."
    for (const bool frame : {false, true}) {
        StoryWindow s(frame ? QStringLiteral("jan1143-bar-frame")
                            : QStringLiteral("jan1143-bar-artistic"));
        QVERIFY(!typeKind(s, this, frame, QStringLiteral("Hello world")).isEmpty());
        TextFloatBar *bar = s.canvas()->textBar();
        QVERIFY(bar);
        QVERIFY2(!bar->isVisible(), "the bar is up with only a caret");

        highlightLastWord(s);
        QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("world"));
        QVERIFY2(bar->isVisible(), "a highlight brought no bar");
        s.shot(QStringLiteral("shown"));
        const QVector<QRectF> letters = s.canvas()->textSelectionOnScreen();
        QVERIFY(!letters.isEmpty());
        for (const QRectF &r : letters) {
            QVERIFY2(!QRectF(bar->geometry()).intersects(r),
                     qPrintable(QStringLiteral("the bar covers the highlight")));
            // Just above it: its bottom edge within a few rows of the letters.
            QVERIFY2(bar->geometry().bottom() <= r.top()
                             && r.top() - bar->geometry().bottom() < 40,
                     qPrintable(QStringLiteral("bar bottom %1, letters top %2")
                                        .arg(bar->geometry().bottom())
                                        .arg(r.top())));
        }
        // Every control in the screenshot order, each with its hint.
        for (const char *key : {"style", "bold", "italic", "underline", "strikethrough", "colour",
                                "align", "more"}) {
            QToolButton *b = bar->button(QLatin1String(key));
            QVERIFY2(b && b->isVisible(), key);
            QVERIFY2(!b->toolTip().isEmpty(), key);
            QCOMPARE(b->focusPolicy(), Qt::NoFocus);
        }

        s.keys(QKeySequence(Qt::Key_Right));
        QVERIFY2(!bar->isVisible(), "the highlight collapsed and the bar stayed");

        highlightLastWord(s);
        QVERIFY(bar->isVisible());
        s.keys(QKeySequence(Qt::Key_Escape));
        QVERIFY(!s.canvas()->isEditingText());
        QVERIFY2(!bar->isVisible(), "editing ended and the bar stayed");

        // And it follows the theme: the bar's own surface is the raised
        // surface of whichever theme is on.
        if (frame) {
            s.canvas()->beginTextEdit(onlyObject(s.pub())->id);
            highlightLastWord(s);
            for (const Tokens::Theme theme : {Tokens::Theme::Light, Tokens::Theme::Dark}) {
                Tokens::setTheme(theme);
                qApp->setStyleSheet(Tokens::stylesheet());
                s.settle();
                const QImage image = bar->grab().toImage();
                const QColor inside = image.pixelColor(image.width() / 2, 2 * image.devicePixelRatio());
                const QColor wanted = Tokens::colour(QStringLiteral("surface-raised"));
                QVERIFY2(qAbs(inside.lightness() - wanted.lightness()) < 24,
                         qPrintable(QStringLiteral("%1 bar is %2, raised surface %3")
                                            .arg(theme == Tokens::Theme::Dark ? "dark" : "light")
                                            .arg(inside.name(), wanted.name())));
                s.shot(theme == Tokens::Theme::Dark ? QStringLiteral("dark")
                                                    : QStringLiteral("light"));
            }
            Tokens::setTheme(Tokens::Theme::Light);
            qApp->setStyleSheet(Tokens::stylesheet());
            s.settle();
        }
    }
}

void JanTextBarRow::theToggleButtonsEachApplyAndUndoInOneStep()
{
    // Story: "I highlight world and press B on the bar: it goes bold, and one
    // Ctrl+Z takes it back. I, U and S the same. The button shows which are
    // on. I keep typing afterwards without clicking back into the text."
    for (const bool frame : {false, true}) {
        StoryWindow s(frame ? QStringLiteral("jan1143-toggles-frame")
                            : QStringLiteral("jan1143-toggles-artistic"));
        QVERIFY(!typeKind(s, this, frame, QStringLiteral("Hello world")).isEmpty());
        highlightLastWord(s);
        TextFloatBar *bar = s.canvas()->textBar();
        struct Toggle { const char *key; bool Text::ResolvedChar::*field; const char *undo; };
        const Toggle toggles[] = {
            {"bold", &Text::ResolvedChar::bold, "Bold"},
            {"italic", &Text::ResolvedChar::italic, "Italic"},
            {"underline", &Text::ResolvedChar::underline, "Underline"},
            {"strikethrough", &Text::ResolvedChar::strikethrough, "Strikethrough"},
        };
        for (const Toggle &t : toggles) {
            QToolButton *b = bar->button(QLatin1String(t.key));
            QVERIFY(b && b->isVisible());
            const int was = s.w.undoStack()->stack()->index();
            QTest::mouseClick(b, Qt::LeftButton);
            s.settle();
            QVERIFY2(charAt(s.pub(), 8).*(t.field), t.key);
            QVERIFY2(!(charAt(s.pub(), 0).*(t.field)), "Hello took it too");
            QCOMPARE(s.w.undoStack()->stack()->index(), was + 1);
            QCOMPARE(s.w.undoStack()->undoText(), QLatin1String(t.undo));
            QVERIFY2(b->isChecked(), t.key);
            QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("world"));
            s.undo();
            QVERIFY2(!(charAt(s.pub(), 8).*(t.field)), t.key);
            QCOMPARE(s.w.undoStack()->stack()->index(), was);
            highlightLastWord(s);
        }
        // Bold once more, then type: the keys still reach the story.
        QTest::mouseClick(bar->button(QStringLiteral("bold")), Qt::LeftButton);
        s.settle();
        s.shot(QStringLiteral("bold"));
        s.keys(QKeySequence(Qt::Key_End));
        s.type(QStringLiteral("!"));
        QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello world!"));
    }
}

void JanTextBarRow::eachPulldownAppliesAndUndoesInOneStep()
{
    // Story: "From the bar's pulldowns I make the line a Heading 2, colour
    // the word orange, put a yellow highlight behind it, pick a pair, centre
    // it, indent it, make it a bulleted list, mark it as code and clear it
    // again, add a paragraph below, copy it and delete it. Every one of those
    // is one Ctrl+Z."
    for (const bool frame : {false, true}) {
        StoryWindow s(frame ? QStringLiteral("jan1143-pulldowns-frame")
                            : QStringLiteral("jan1143-pulldowns-artistic"));
        QVERIFY(!typeKind(s, this, frame, QStringLiteral("Hello world")).isEmpty());
        TextFloatBar *bar = s.canvas()->textBar();
        Doc::UndoStack *undo = s.w.undoStack();
        const QString before = onlyStory(s.pub())->plainText();

        // Run @a step from a highlighted "world", check it with @a check, and
        // check one Ctrl+Z puts the story back exactly as it was.
        const auto oneStep = [&](const QString &what, const std::function<void()> &step,
                                 const std::function<bool()> &check) {
            highlightLastWord(s);
            QVERIFY2(bar->isVisible(), qPrintable(what));
            const QJsonObject was = onlyStory(s.pub())->toJson();
            const int count = undo->stack()->index();
            step();
            s.settle();
            QVERIFY2(check(), qPrintable(what + QStringLiteral(" did nothing")));
            QVERIFY2(undo->stack()->index() == count + 1,
                     qPrintable(QStringLiteral("%1 made %2 undo entries")
                                        .arg(what).arg(undo->stack()->index() - count)));
            s.undo();
            QVERIFY2(onlyStory(s.pub())->toJson() == was,
                     qPrintable(what + QStringLiteral(": one Ctrl+Z did not put it back")));
        };
        const auto trigger = [&](const QString &key, const QString &name) {
            QMenu *menu = openPulldown(s, bar, key);
            QVERIFY(menu && menu->isVisible());
            QAction *a = barAction(bar, name);
            QVERIFY2(a, qPrintable(name));
            a->trigger();
            menu->close();
        };
        const auto paragraphStyle = [&] { return onlyStory(s.pub())->paragraphs.at(0).style; };

        // Block type: the list and its order are the reference's.
        {
            QMenu *menu = openPulldown(s, bar, QStringLiteral("style"));
            QVERIFY(menu);
            QStringList shown;
            for (QAction *a : menu->actions())
                if (!a->isSeparator())
                    shown << a->text();
            QCOMPARE(shown, TextFloatBar::blockStyles());
            s.shot(QStringLiteral("style-menu"));
            menu->close();
        }
        for (const QString &style : TextFloatBar::blockStyles()) {
            if (style == QLatin1String("Normal"))
                continue;
            oneStep(style, [&] { trigger(QStringLiteral("style"), QStringLiteral("textBar:style:") + style); },
                    [&] { return paragraphStyle() == style; });
        }

        oneStep(QStringLiteral("Orange letters"),
                [&] {
                    QMenu *menu = openPulldown(s, bar, QStringLiteral("colour"));
                    s.shot(QStringLiteral("colour-menu"));
                    auto *b = menu->findChild<QToolButton *>(QStringLiteral("textBar:colour:text:3"));
                    QVERIFY(b && b->isVisible());
                    QTest::mouseClick(b, Qt::LeftButton);
                },
                [&] { return sameColour(charAt(s.pub(), 8).colour.rgbApproximation(),
                                        QColor(0xd9, 0x73, 0x0d))
                          && charAt(s.pub(), 0).colour == Ink::Colour::defaultInk(); });
        oneStep(QStringLiteral("Yellow highlight"),
                [&] {
                    QMenu *menu = openPulldown(s, bar, QStringLiteral("colour"));
                    QTest::mouseClick(menu->findChild<QToolButton *>(
                                              QStringLiteral("textBar:colour:highlight:0:4")),
                                      Qt::LeftButton);
                },
                [&] { return charAt(s.pub(), 8).highlight.isSet()
                          && !charAt(s.pub(), 0).highlight.isSet(); });
        oneStep(QStringLiteral("A recommended pair"),
                [&] {
                    QMenu *menu = openPulldown(s, bar, QStringLiteral("colour"));
                    QTest::mouseClick(menu->findChild<QToolButton *>(
                                              QStringLiteral("textBar:colour:pair:1:7")),
                                      Qt::LeftButton);
                },
                [&] { const Text::ResolvedChar c = charAt(s.pub(), 8);
                      return c.highlight.isSet()
                          && sameColour(c.colour.rgbApproximation(), QColor(Qt::white)); });

        {
            QMenu *menu = openPulldown(s, bar, QStringLiteral("align"));
            s.shot(QStringLiteral("align-menu"));
            menu->close();
        }
        oneStep(QStringLiteral("Centre"),
                [&] { trigger(QStringLiteral("align"), QStringLiteral("textBar:align:Centre")); },
                [&] { return s.canvas()->textEditor()->resolvedParaFormat().align
                          == Text::Align::Centre; });
        oneStep(QStringLiteral("Increase Indent"),
                [&] { trigger(QStringLiteral("align"),
                              QStringLiteral("textBar:align:Increase Indent")); },
                [&] { return s.canvas()->textEditor()->resolvedParaFormat().indentLeft >= 18.0; });

        {
            QMenu *menu = openPulldown(s, bar, QStringLiteral("more"));
            s.shot(QStringLiteral("more-menu"));
            menu->close();
        }
        oneStep(QStringLiteral("Bulleted List"),
                [&] { barAction(bar, QStringLiteral("textBar:more:bullets"))->trigger(); },
                [&] { return !s.canvas()->textEditor()->resolvedParaFormat().list.isEmpty(); });
        oneStep(QStringLiteral("Mark as Code"),
                [&] { trigger(QStringLiteral("more"), QStringLiteral("textBar:more:code")); },
                [&] { return charAt(s.pub(), 8).family == QLatin1String("Noto Sans Mono")
                          && charAt(s.pub(), 0).family != QLatin1String("Noto Sans Mono"); });
        // Clear Formatting takes bold off that the bar put on.
        highlightLastWord(s);
        QTest::mouseClick(bar->button(QStringLiteral("bold")), Qt::LeftButton);
        s.settle();
        QVERIFY(charAt(s.pub(), 8).bold);
        oneStep(QStringLiteral("Clear Formatting"),
                [&] { trigger(QStringLiteral("more"), QStringLiteral("textBar:more:clear")); },
                [&] { return !charAt(s.pub(), 8).bold; });
        s.undo(); // the bold, too
        QVERIFY(!charAt(s.pub(), 8).bold);
        oneStep(QStringLiteral("Insert Below"),
                [&] { trigger(QStringLiteral("more"), QStringLiteral("textBar:more:insert-below")); },
                [&] { return onlyStory(s.pub())->paragraphCount() == 2
                          && onlyStory(s.pub())->paragraphs.at(0).text == before; });
        oneStep(QStringLiteral("Insert Above"),
                [&] { trigger(QStringLiteral("more"), QStringLiteral("textBar:more:insert-above")); },
                [&] { return onlyStory(s.pub())->paragraphCount() == 2
                          && onlyStory(s.pub())->paragraphs.at(1).text == before; });
        oneStep(QStringLiteral("Delete"),
                [&] { trigger(QStringLiteral("more"), QStringLiteral("textBar:more:delete")); },
                [&] { return onlyStory(s.pub())->plainText() == QStringLiteral("Hello "); });

        // Copy changes nothing and so is no undo entry; it is on the clipboard.
        highlightLastWord(s);
        QApplication::clipboard()->clear();
        const int count = undo->stack()->index();
        trigger(QStringLiteral("more"), QStringLiteral("textBar:more:copy"));
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("world"));
        QCOMPARE(undo->stack()->index(), count);
        QCOMPARE(onlyStory(s.pub())->plainText(), before);
    }
}

void JanTextBarRow::aStyleTheFileLacksIsAddedInTheSameUndo()
{
    // Story: "In a publication saved before Heading 4 existed I pick Heading 4
    // from the bar. The style turns up in the Text Styles list and the text is
    // in it; one Ctrl+Z and both are gone."
    StoryWindow s(QStringLiteral("jan1143-old-file"));
    QVERIFY(!typeFrameText(s, QStringLiteral("Hello world")).isEmpty());
    Text::StyleSheet old = s.pub()->textStyles();
    for (const QString &name : {QStringLiteral("Heading 4"), QStringLiteral("Quote")})
        QVERIFY(old.contains(name));
    // A sheet without the four new styles, as an older file reads in.
    QJsonObject json = old.toJson();
    QJsonArray kept;
    for (const QJsonValue &v : json.value(QStringLiteral("styles")).toArray()) {
        const QString name = v.toObject().value(QStringLiteral("name")).toString();
        if (name != QLatin1String("Heading 4") && name != QLatin1String("Code")
            && name != QLatin1String("Callout") && name != QLatin1String("Quote"))
            kept.append(v);
    }
    json[QStringLiteral("styles")] = kept;
    s.pub()->setTextStyles(Text::StyleSheet::fromJson(json));
    QVERIFY(!s.pub()->textStyles().contains(QStringLiteral("Heading 4")));
    s.w.undoStack()->stack()->clear();

    highlightLastWord(s);
    TextFloatBar *bar = s.canvas()->textBar();
    QMenu *menu = openPulldown(s, bar, QStringLiteral("style"));
    barAction(bar, QStringLiteral("textBar:style:Heading 4"))->trigger();
    menu->close();
    s.settle();
    QVERIFY(s.pub()->textStyles().contains(QStringLiteral("Heading 4")));
    QCOMPARE(onlyStory(s.pub())->paragraphs.at(0).style, QStringLiteral("Heading 4"));
    QCOMPARE(charAt(s.pub(), 0).size, 11.0);
    QCOMPARE(s.w.undoStack()->stack()->index(), 1);
    s.undo();
    QVERIFY(!s.pub()->textStyles().contains(QStringLiteral("Heading 4")));
    QVERIFY(onlyStory(s.pub())->paragraphs.at(0).style != QStringLiteral("Heading 4"));
}

void JanTextBarRow::theRightClickMenuOnHighlightedText()
{
    // Story: "I right-click the highlighted word and get Cut, Copy, Paste,
    // Paste Unformatted Text and Delete — about the words, not the frame.
    // Paste keeps the bold I copied; Paste Unformatted Text does not."
    for (const bool frame : {false, true}) {
        StoryWindow s(frame ? QStringLiteral("jan1143-rightclick-frame")
                            : QStringLiteral("jan1143-rightclick-artistic"));
        const QString id = typeKind(s, this, frame, QStringLiteral("Hello world"));
        QVERIFY(!id.isEmpty());
        const QString storyId = onlyObject(s.pub())->storyId;
        TextFloatBar *bar = s.canvas()->textBar();
        highlightLastWord(s);
        QTest::mouseClick(bar->button(QStringLiteral("bold")), Qt::LeftButton);
        s.settle();

        const auto rightClick = [&] { return rightClickAt(s, storyId, 8); };
        QMenu *menu = rightClick();
        QVERIFY2(menu, "no menu on the highlighted text");
        QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("world"));
        QStringList items;
        for (QAction *a : menu->actions())
            if (!a->isSeparator())
                items << a->text().remove(QLatin1Char('&'));
        QCOMPARE(items, (QStringList{QStringLiteral("Cut"), QStringLiteral("Copy"),
                                     QStringLiteral("Paste"),
                                     QStringLiteral("Paste Unformatted Text"),
                                     QStringLiteral("Delete")}));
        s.shot(QStringLiteral("menu"));
        const auto pick = [&](QMenu *m, const QString &label) {
            if (!m)
                return false;
            for (QAction *a : m->actions()) {
                if (a->text().remove(QLatin1Char('&')) == label) {
                    m->close();
                    a->trigger();
                    s.settle();
                    return true;
                }
            }
            return false;
        };

        // Copy, then Paste at the start keeps the bold; Paste Unformatted
        // Text at the start does not.
        QVERIFY(pick(menu, QStringLiteral("Copy")));
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("world"));
        s.keys(QKeySequence(Qt::Key_Home));
        s.keys(QKeySequence(Qt::SHIFT | Qt::Key_Right));
        QVERIFY(pick(rightClickAt(s, storyId, 0), QStringLiteral("Paste")));
        QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("worldello world"));
        QVERIFY2(charAt(s.pub(), 0).bold, "Paste dropped the bold it copied");
        QCOMPARE(s.w.undoStack()->undoText(), QStringLiteral("Paste Text"));
        s.undo();
        QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello world"));

        s.keys(QKeySequence(Qt::Key_Home));
        s.keys(QKeySequence(Qt::SHIFT | Qt::Key_Right));
        QVERIFY(pick(rightClickAt(s, storyId, 0), QStringLiteral("Paste Unformatted Text")));
        QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("worldello world"));
        QVERIFY2(!charAt(s.pub(), 0).bold, "Paste Unformatted Text kept the bold");
        s.undo();

        // Cut takes the word to the clipboard; Delete takes it and not the
        // frame; each one Ctrl+Z.
        highlightLastWord(s);
        QApplication::clipboard()->clear();
        QVERIFY(pick(rightClick(), QStringLiteral("Cut")));
        QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello "));
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("world"));
        s.undo();
        QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello world"));
        highlightLastWord(s);
        QVERIFY(pick(rightClick(), QStringLiteral("Delete")));
        QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello "));
        QCOMPARE(s.pub()->objects().size(), 1);
        s.undo();
        QCOMPARE(onlyStory(s.pub())->plainText(), QStringLiteral("Hello world"));
    }
}

// ---------------------------------------------------------------------------
// JAN-1150: Jan, 1 January 2027, after JAN-1142 and JAN-1143 — "I still cannot
// cleanly select text": a drag showed no highlight, a double-click did not
// take the text, the floating bar waited for the button to come up and its
// pulldowns wanted a click; the box and its turn knob went away at a click
// beside the text, the Pointer could not hand back to the Text tool, and the
// knob and its cursor were still the old turn picture.

class JanTextSelectionRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aDragIsHighlightedAsItGoesEvenOnAFilledBox();
    void doubleClickTheWordTripleClickAndShiftBackspaceTheWholeText();
    void theBarsPulldownsOpenOnHoverAndCloseWhenThePointerLeaves();
    void theBoxAndItsKnobStayWhileTheTextToolIsInHand();
    void theKnobAndItsCursorAreTheRotateToolsArch();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(JanTextSelectionRow, "stories/JanTextSelectionRow", 2550, 5);

namespace {

/** The share of @a rect's pixels in @a image that are bluer than they are
 *  red — the selection's wash over a yellow box and black letters. The wash
 *  over the yellow comes out at about (182, 198, 196), so the margin is small
 *  on purpose; unwashed yellow is 65 the other way. */
double washedShare(const QImage &image, const QRectF &rect)
{
    const QRect box = rect.toAlignedRect().adjusted(1, 1, -1, -1) & image.rect();
    int washed = 0, all = 0;
    for (int y = box.top(); y <= box.bottom(); ++y)
        for (int x = box.left(); x <= box.right(); ++x) {
            const QColor c = image.pixelColor(x, y);
            ++all;
            if (c.blue() > c.red() + 5)
                ++washed;
        }
    return all ? double(washed) / all : 0.0;
}

/** The pointer moving onto @a button with no mouse button held — what opens
 *  a pulldown since JAN-1151, where an Enter alone no longer does. */
void hoverOnto(QToolButton *button)
{
    // From somewhere else: a pulldown opens once per arrival on its button.
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(button, &leave);
    const QPointF at(button->width() / 2.0, button->height() / 2.0);
    QHoverEvent move(QEvent::HoverMove, at, button->mapToGlobal(at), at - QPointF(3, 0));
    QApplication::sendEvent(button, &move);
}

/** The cursor the canvas wears with the pointer at @a page. */
QString hoverAt(CanvasView *canvas, const QPointF &page)
{
    const QPoint at = canvas->toViewport(page).toPoint();
    QMouseEvent move(QEvent::MouseMove, QPointF(at), canvas->viewport()->mapToGlobal(QPointF(at)),
                     Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(canvas->viewport(), &move);
    return canvas->cursorName();
}

/** The viewport as it is drawn, at one image pixel to one viewport pixel. */
QImage viewportImage(StoryWindow &s)
{
    s.settle();
    QImage image = s.canvas()->viewport()->grab().toImage();
    return image.scaled(s.canvas()->viewport()->size());
}

} // namespace

void JanTextSelectionRow::aDragIsHighlightedAsItGoesEvenOnAFilledBox()
{
    // Story: "My text box has a pale yellow background. I drag across Hello
    // and it goes blue under my pointer while I am still dragging, and the
    // little bar is already there above it. I let go and it stays."
    for (const bool frame : {false, true}) {
        StoryWindow s(frame ? QStringLiteral("jan1150-drag-frame")
                            : QStringLiteral("jan1150-drag-artistic"));
        const QString id = typeKind(s, this, frame, QStringLiteral("Hello world"));
        QVERIFY(!id.isEmpty());
        {
            PageObject o = *s.pub()->object(id);
            o.fill = Ink::Fill::solid(Ink::Colour::rgb8(255, 246, 190));
            s.pub()->updateObject(o);
        }
        const QString storyId = s.pub()->object(id)->storyId;
        s.keys(QKeySequence(Qt::Key_End));
        // Close enough that a line is tens of pixels tall, so one pixel of
        // the box's outline or a font a pixel off cannot tip the measure.
        // After End, whose reveal of the caret would scroll the start away.
        {
            const Text::Result &laid = s.pub()->layoutFor(storyId);
            const QRectF line = Text::caretRect(laid, Text::Caret{0, 0})
                                    .united(Text::caretRect(laid, Text::Caret{0, 11}));
            s.canvas()->zoomToRect(line.adjusted(-20, -20, 20, 20));
        }
        s.settle();
        TextFloatBar *bar = s.canvas()->textBar();

        QWidget *vp = s.canvas()->viewport();
        const Text::Result &laid = s.pub()->layoutFor(storyId);
        // A third of the way into the H: still before its middle, and clear
        // of the box's side handle, which sits on a one-line box's first
        // letter.
        const QPointF h0 = Text::caretRect(laid, Text::Caret{0, 0}).center();
        const QPointF h1 = Text::caretRect(laid, Text::Caret{0, 1}).center();
        const QPoint from = s.at(h0 + (h1 - h0) / 3.0);
        const QPoint to = s.at(Text::caretRect(laid, Text::Caret{0, 4}).center());
        QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, from);
        for (int step = 1; step <= 6; ++step)
            QTest::mouseMove(vp, from + (to - from) * step / 6);
        s.settle();
        // Still dragging.
        QVERIFY(s.canvas()->isPointerDown());
        QVERIFY2(selectedText(s.canvas(), s.pub()) == QLatin1String("Hell"),
                 qPrintable(QStringLiteral("%1: dragged over \"%2\"")
                                    .arg(frame ? "frame" : "artistic",
                                         selectedText(s.canvas(), s.pub()))));
        QVERIFY2(bar->isVisible(), "the bar waited for the button to come up");
        const QVector<QRectF> lit = s.canvas()->textSelectionOnScreen();
        QCOMPARE(lit.size(), 1);
        const QImage during = viewportImage(s);
        s.shot(QStringLiteral("dragging"));
        QVERIFY2(washedShare(during, lit.first()) > 0.6,
                 qPrintable(QStringLiteral("%1 of the dragged-over letters are blue")
                                    .arg(washedShare(during, lit.first()))));
        QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, to);
        s.settle();

        // The rest of the line is not.
        const QPointF restFrom = s.canvas()->toViewport(letterAt(s.pub(), storyId, 0, 6));
        const QPointF restTo = s.canvas()->toViewport(letterAt(s.pub(), storyId, 0, 10));
        // The middle half of the line: clear of the box's outline above and
        // below the letters.
        const QRectF line = lit.first();
        const QRectF rest(QPointF(restFrom.x(), line.top() + line.height() / 4),
                          QPointF(restTo.x(), line.bottom() - line.height() / 4));
        const double restShare = washedShare(viewportImage(s), rest);
        QVERIFY2(restShare < 0.1,
                 qPrintable(QStringLiteral("%1: %2 of the rest of the line is blue")
                                    .arg(frame ? "frame" : "artistic").arg(restShare)));
        QVERIFY(bar->isVisible());
        QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("Hell"));
    }
}

void JanTextSelectionRow::doubleClickTheWordTripleClickAndShiftBackspaceTheWholeText()
{
    // Story: "I double-click world and it is selected; three clicks and it is
    // the whole text. Typing, I press Shift+Backspace and everything in the
    // box is selected, and nothing is deleted. Ctrl+A still does it too."
    for (const bool frame : {false, true}) {
        StoryWindow s(frame ? QStringLiteral("jan1150-clicks-frame")
                            : QStringLiteral("jan1150-clicks-artistic"));
        const QString id = typeKind(s, this, frame, QStringLiteral("Hello world"));
        QVERIFY(!id.isEmpty());
        s.keys(QKeySequence(Qt::Key_Return));
        s.type(QStringLiteral("Second line"));
        const QString storyId = s.pub()->object(id)->storyId;
        const QString all = s.pub()->story(storyId)->plainText();
        TextFloatBar *bar = s.canvas()->textBar();

        clickBurst(s, letterAt(s.pub(), storyId, 0, 8), 2);
        QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("world"));
        QVERIFY(bar->isVisible());
        clickBurst(s, letterAt(s.pub(), storyId, 0, 8), 3);
        QCOMPARE(selectedText(s.canvas(), s.pub()), all);
        QVERIFY(bar->isVisible());

        s.keys(QKeySequence(Qt::Key_End));
        QVERIFY(!s.canvas()->textEditor()->hasSelection());
        const int was = s.w.undoStack()->stack()->index();
        s.keys(QKeySequence(Qt::SHIFT | Qt::Key_Backspace));
        QCOMPARE(selectedText(s.canvas(), s.pub()), all);
        QCOMPARE(s.pub()->story(storyId)->plainText(), all);
        QCOMPARE(s.w.undoStack()->stack()->index(), was);
        QVERIFY2(bar->isVisible(), "Shift+Backspace selected the text and brought no bar");
        s.shot(QStringLiteral("shift-backspace"));

        s.keys(QKeySequence(Qt::Key_End));
        s.keys(QKeySequence(Qt::CTRL | Qt::Key_A));
        QCOMPARE(selectedText(s.canvas(), s.pub()), all);
    }
}

void JanTextSelectionRow::theBarsPulldownsOpenOnHoverAndCloseWhenThePointerLeaves()
{
    // Story: "I rest the pointer on the Style button and its menu opens; I
    // slide along to Align and that one opens instead; I move away from the
    // bar and, a moment later, it closes. Clicking the button still works."
    StoryWindow s(QStringLiteral("jan1150-hover"));
    QVERIFY(!typeFrameText(s, QStringLiteral("Hello world")).isEmpty());
    highlightLastWord(s);
    TextFloatBar *bar = s.canvas()->textBar();
    QVERIFY(bar->isVisible());
    QToolButton *style = bar->button(QStringLiteral("style"));
    QToolButton *align = bar->button(QStringLiteral("align"));
    QMenu *styleMenu = bar->menu(QStringLiteral("style"));
    QMenu *alignMenu = bar->menu(QStringLiteral("align"));

    hoverOnto(style);
    QTRY_VERIFY_WITH_TIMEOUT(styleMenu->isVisible(), TextFloatBar::kHoverOpenMs + 500);
    s.shot(QStringLiteral("style-open"));

    const auto moveTo = [&](QMenu *menu, const QPoint &global) {
        QMouseEvent move(QEvent::MouseMove, QPointF(menu->mapFromGlobal(global)),
                         QPointF(global), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(menu, &move);
        s.settle();
    };
    // Along the bar to Align.
    moveTo(styleMenu, align->mapToGlobal(align->rect().center()));
    QTRY_VERIFY_WITH_TIMEOUT(alignMenu->isVisible(), 500);
    QVERIFY(!styleMenu->isVisible());

    // Into the open menu and back: it stays.
    moveTo(alignMenu, alignMenu->geometry().center());
    QTest::qWait(TextFloatBar::kHoverCloseMs + 150);
    QVERIFY(alignMenu->isVisible());

    // Away from the bar and the menu: it goes, after the grace.
    const QPoint away = bar->mapToGlobal(QPoint(bar->width() / 2, bar->height() + 300));
    moveTo(alignMenu, away);
    QVERIFY2(alignMenu->isVisible(), "it closed with no grace at all");
    QTRY_VERIFY_WITH_TIMEOUT(!alignMenu->isVisible(), TextFloatBar::kHoverCloseMs + 500);
    // The highlight is still there, and so is the bar.
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("world"));
    QVERIFY(bar->isVisible());
}

void JanTextSelectionRow::theBoxAndItsKnobStayWhileTheTextToolIsInHand()
{
    // Story: "I type into a text frame and click beside it. The outline and
    // the turn knob stay, and the Text tool is still in my hand. I drag the
    // outline and the box moves — no Move tool needed. I turn it by its knob,
    // and one Ctrl+Z puts it straight again. I pick the Pointer and click the
    // text: the Text tool comes back and the caret is where I clicked."
    StoryWindow s(QStringLiteral("jan1150-box"));
    const QString id = typeFrameText(s, QStringLiteral("Hello world"));
    QVERIFY(!id.isEmpty());
    CanvasView *canvas = s.canvas();

    s.click(QPointF(500, 650));
    QVERIFY(!canvas->isEditingText());
    QCOMPARE(s.w.activeTool(), QStringLiteral("frame-text"));
    QCOMPARE(canvas->selection(), QStringList{id});
    QVERIFY(canvas->selectionBoxShown());
    QVERIFY2(canvas->showsTurnHandle(), "the turn knob went with the caret");
    QCOMPARE(s.pub()->objects().size(), 1);
    s.shot(QStringLiteral("kept"));

    // The left edge, a quarter of the way down — clear of the handle in the
    // middle of it: a move, not a caret.
    const QRectF before = s.pub()->object(id)->box.normalized();
    const QPointF edge(before.left() - 1.0, before.top() + before.height() / 4);
    QCOMPARE(hoverAt(canvas, edge), QStringLiteral("move"));
    s.drag(edge, edge + QPointF(40, 30));
    const QRectF moved = s.pub()->object(id)->box.normalized();
    QVERIFY2(qAbs(moved.left() - before.left() - 40) < 3 && qAbs(moved.top() - before.top() - 30) < 3,
             qPrintable(QStringLiteral("the box went from %1,%2 to %3,%4")
                                .arg(before.left()).arg(before.top())
                                .arg(moved.left()).arg(moved.top())));
    QCOMPARE(moved.size(), before.size());
    QCOMPARE(s.w.activeTool(), QStringLiteral("frame-text"));

    // The knob turns it.
    const QPointF knob = canvas->turnKnob();
    QVERIFY(!knob.isNull());
    QCOMPARE(hoverAt(canvas, knob), QStringLiteral("rotate-handle"));
    const int beforeTurn = s.w.undoStack()->stack()->index();
    const QPointF centre = moved.center();
    s.drag(knob, centre + QPointF(moved.height(), -moved.height()) * 2);
    QVERIFY2(!qFuzzyIsNull(s.pub()->object(id)->rotation), "the knob did not turn the text");
    QCOMPARE(s.w.activeTool(), QStringLiteral("frame-text"));
    s.shot(QStringLiteral("turned"));
    s.undo();
    QVERIFY(qFuzzyIsNull(s.pub()->object(id)->rotation));
    QCOMPARE(s.w.undoStack()->stack()->index(), beforeTurn);

    // The Pointer's click on the text hands back to the Text tool.
    s.w.setTool(QStringLiteral("pointer"));
    QCOMPARE(s.w.activeTool(), QStringLiteral("pointer"));
    const QString storyId = s.pub()->object(id)->storyId;
    s.click(Text::caretRect(s.pub()->layoutFor(storyId), Text::Caret{0, 7}).center());
    QCOMPARE(s.w.activeTool(), QStringLiteral("frame-text"));
    QVERIFY(canvas->isEditingText());
    QCOMPARE(canvas->textEditor()->caret(), (Text::Caret{0, 7}));
    QVERIFY(canvas->selectionBoxShown());
    // And a Pointer drag on text still moves it, tool and all.
    s.w.setTool(QStringLiteral("pointer"));
    const QRectF atRest = s.pub()->object(id)->box.normalized();
    s.drag(letterAt(s.pub(), storyId, 0, 7), letterAt(s.pub(), storyId, 0, 7) + QPointF(0, 50));
    QVERIFY(qAbs(s.pub()->object(id)->box.normalized().top() - atRest.top() - 50) < 3);
    QCOMPARE(s.w.activeTool(), QStringLiteral("pointer"));
}

void JanTextSelectionRow::theKnobAndItsCursorAreTheRotateToolsArch()
{
    // Story: "The turn knob over my text and the cursor I get on it are the
    // half-circle arch the Rotate tool wears, not the old arrows."
    //
    // The arch's crown is straight above its middle; the old picture, a
    // quarter circle round the top-left, had nothing there.
    const QCursor cursor = ToolCursors::cursor(QStringLiteral("rotate-handle"));
    const QImage image = cursor.pixmap().toImage();
    const qreal dpr = cursor.pixmap().devicePixelRatio();
    const QColor crown = image.pixelColor(QPointF(13.0 * dpr, 5.0 * dpr).toPoint());
    QVERIFY2(crown.alpha() > 128 && crown.lightness() < 100,
             qPrintable(QStringLiteral("the cursor's crown is %1").arg(crown.name(QColor::HexArgb))));
    // Both ends, level with each other, either side of the hot spot.
    const QPoint spot = ToolCursors::hotSpot(QStringLiteral("rotate-handle"));
    QCOMPARE(spot, QPoint(13, 13));

    StoryWindow s(QStringLiteral("jan1150-knob"));
    const QString id = typeFrameText(s, QStringLiteral("Hello world"));
    QVERIFY(!id.isEmpty());
    QVERIFY(s.canvas()->showsTurnHandle());
    const QPoint knob = s.canvas()->toViewport(s.canvas()->turnKnob()).toPoint();
    const QImage shot = viewportImage(s);
    int ink = 0;
    for (int dy = -3; dy <= 1; ++dy)
        for (int dx = -4; dx <= 4; ++dx) {
            const QColor c = shot.pixelColor(knob + QPoint(dx, dy));
            if (c.blue() > c.red() + 40)
                ++ink;
        }
    QVERIFY2(ink >= 4, qPrintable(QStringLiteral("%1 arch pixels in the knob").arg(ink)));
    s.shot(QStringLiteral("knob"));
}

// --------------------------------------------------------------------------
// JAN-1151: Jan on the JAN-1150 build. The bar's colour pulldown read as two
// rows that both coloured the background, a Ctrl+Z of the colour left the
// text unselectable, and the bar had to be got out of the way of the text.

class JanFloatBarRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theColourPulldownSaysWhichRowColoursWhat();
    void afterCtrlZOfEachBarActionTheTextStillSelects();
    void theBarAndItsPulldownsNeverCoverTheHighlight();
    void aPulldownOpensForAMovingPointerNotAStillOne();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(JanFloatBarRow, "stories/JanFloatBarRow", 2560, 4);

namespace {

/** Drag with the mouse from letter @a from to letter @a to of the first
 *  paragraph, the way Jan selects, and return what is selected. */
QString dragSelect(StoryWindow &s, const QString &storyId, int from, int to)
{
    QWidget *vp = s.canvas()->viewport();
    const Text::Result &laid = s.pub()->layoutFor(storyId);
    const QPointF c0 = Text::caretRect(laid, Text::Caret{0, from}).center();
    const QPointF c1 = Text::caretRect(laid, Text::Caret{0, from + 1}).center();
    // A third of the way into the first letter, and to the caret before the
    // last: both clear of the middle of a letter, where a pixel tips it.
    const QPoint a = s.at(c0 + (c1 - c0) / 3.0);
    const QPoint b = s.at(Text::caretRect(laid, Text::Caret{0, to}).center());
    QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, a);
    for (int step = 1; step <= 3; ++step)
        QTest::mouseMove(vp, a + (b - a) * step / 3);
    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, b);
    s.settle();
    return selectedText(s.canvas(), s.pub());
}

} // namespace

void JanFloatBarRow::afterCtrlZOfEachBarActionTheTextStillSelects()
{
    // Story: "I drag over world, pick a colour from the bar, press Ctrl+Z —
    // and I can still drag, double-click, triple-click and Shift+Backspace
    // the text. The same after undoing anything else the bar does."
    for (const bool frame : {false, true}) {
        StoryWindow s(frame ? QStringLiteral("jan1151-undo-frame")
                            : QStringLiteral("jan1151-undo-artistic"));
        const QString id = typeKind(s, this, frame, QStringLiteral("Hello world"));
        QVERIFY(!id.isEmpty());
        s.keys(QKeySequence(Qt::Key_Return));
        s.type(QStringLiteral("Second line"));
        const QString storyId = s.pub()->object(id)->storyId;
        const QString all = s.pub()->story(storyId)->plainText();
        TextFloatBar *bar = s.canvas()->textBar();
        // Close enough that a letter is tens of pixels wide, as in
        // aDragIsHighlightedAsItGoesEvenOnAFilledBox.
        {
            const Text::Result &laid = s.pub()->layoutFor(storyId);
            const QRectF lines = Text::caretRect(laid, Text::Caret{0, 0})
                                     .united(Text::caretRect(laid, Text::Caret{1, 11}));
            s.canvas()->zoomToRect(lines.adjusted(-40, -40, 40, 40));
            s.settle();
        }

        const auto clickIn = [&](QMenu *menu, const QString &name) {
            auto *b = menu->findChild<QToolButton *>(name);
            QVERIFY2(b && b->isVisible(), qPrintable(name));
            QTest::mouseClick(b, Qt::LeftButton);
        };
        const auto trigger = [&](const QString &key, const QString &name) {
            QMenu *menu = openPulldown(s, bar, key);
            QVERIFY(menu);
            QAction *a = barAction(bar, name);
            QVERIFY2(a, qPrintable(name));
            a->trigger();
            menu->close();
        };
        const QList<QPair<QString, std::function<void()>>> actions = {
            {QStringLiteral("text colour"),
             [&] { clickIn(openPulldown(s, bar, QStringLiteral("colour")),
                           QStringLiteral("textBar:colour:text:3")); }},
            {QStringLiteral("highlight"),
             [&] { clickIn(openPulldown(s, bar, QStringLiteral("colour")),
                           QStringLiteral("textBar:colour:highlight:0:4")); }},
            {QStringLiteral("bold"),
             [&] { QTest::mouseClick(bar->button(QStringLiteral("bold")), Qt::LeftButton); }},
            {QStringLiteral("italic"),
             [&] { QTest::mouseClick(bar->button(QStringLiteral("italic")), Qt::LeftButton); }},
            {QStringLiteral("underline"),
             [&] { QTest::mouseClick(bar->button(QStringLiteral("underline")), Qt::LeftButton); }},
            {QStringLiteral("strikethrough"),
             [&] { QTest::mouseClick(bar->button(QStringLiteral("strikethrough")),
                                     Qt::LeftButton); }},
            {QStringLiteral("type"),
             [&] { trigger(QStringLiteral("style"), QStringLiteral("textBar:style:Heading 2")); }},
            {QStringLiteral("align"),
             [&] { trigger(QStringLiteral("align"), QStringLiteral("textBar:align:Centre")); }},
            {QStringLiteral("list"),
             [&] { barAction(bar, QStringLiteral("textBar:more:bullets"))->trigger(); }},
            {QStringLiteral("clear formatting"),
             [&] { trigger(QStringLiteral("more"), QStringLiteral("textBar:more:clear")); }},
        };
        for (const auto &[what, run] : actions) {
            const QString where = QStringLiteral("%1, %2").arg(frame ? "frame" : "artistic", what);
            // From a caret: a drag that starts inside a highlight moves it.
            s.keys(QKeySequence(Qt::Key_End));
            const QString first = dragSelect(s, storyId, 6, 10);
            QVERIFY2(first == QLatin1String("worl"),
                     qPrintable(QStringLiteral("%1: the first drag selected \"%2\"")
                                        .arg(where, first)));
            QVERIFY2(bar->isVisible(), qPrintable(where));
            const int before = s.w.undoStack()->stack()->index();
            run();
            s.settle();
            if (what != QLatin1String("clear formatting"))
                QVERIFY2(s.w.undoStack()->stack()->index() == before + 1,
                         qPrintable(where + QStringLiteral(": nothing to undo")));
            if (s.w.undoStack()->stack()->index() > before)
                s.undo();
            s.settle();
            // The same letters are still highlighted, ready for the next try.
            if (what != QLatin1String("clear formatting"))
                QVERIFY2(selectedText(s.canvas(), s.pub()) == QLatin1String("worl"),
                         qPrintable(QStringLiteral("%1: after Ctrl+Z \"%2\" was highlighted")
                                            .arg(where, selectedText(s.canvas(), s.pub()))));

            const QString dragged = dragSelect(s, storyId, 0, 4);
            QVERIFY2(dragged == QLatin1String("Hell"),
                     qPrintable(QStringLiteral("%1: after Ctrl+Z a drag selected \"%2\"")
                                        .arg(where, dragged)));
            clickBurst(s, letterAt(s.pub(), storyId, 0, 8), 2);
            QVERIFY2(selectedText(s.canvas(), s.pub()) == QLatin1String("world"),
                     qPrintable(QStringLiteral("%1: after Ctrl+Z a double-click selected \"%2\"")
                                        .arg(where, selectedText(s.canvas(), s.pub()))));
            // The rest of the ways in after the one Jan tried — the ladder
            // and the keys are one code path whatever was undone.
            if (what != QLatin1String("text colour"))
                continue;
            clickBurst(s, letterAt(s.pub(), storyId, 0, 8), 3);
            QVERIFY2(selectedText(s.canvas(), s.pub()) == all,
                     qPrintable(where + QStringLiteral(": triple-click")));
            s.keys(QKeySequence(Qt::Key_End));
            s.keys(QKeySequence(Qt::SHIFT | Qt::Key_Backspace));
            QVERIFY2(selectedText(s.canvas(), s.pub()) == all,
                     qPrintable(where + QStringLiteral(": Shift+Backspace")));
        }
    }
}

namespace {

/** The bar's pulldown swatch called @a name, in the open colour pulldown. */
QToolButton *colourSwatch(QMenu *menu, const QString &name)
{
    auto *b = menu->findChild<QToolButton *>(QStringLiteral("textBar:colour:") + name);
    return b && b->isVisible() ? b : nullptr;
}

/** How many of @a icon's pixels are near @a colour. */
int pixelsNear(const QIcon &icon, const QColor &colour)
{
    const QImage image = icon.pixmap(QSize(24, 24), 2.0).toImage();
    int n = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            if (c.alpha() > 200 && qAbs(c.red() - colour.red()) < 24
                && qAbs(c.green() - colour.green()) < 24 && qAbs(c.blue() - colour.blue()) < 24)
                ++n;
        }
    return n;
}

} // namespace

void JanFloatBarRow::theColourPulldownSaysWhichRowColoursWhat()
{
    // Story: "I open the A pulldown. The first row says Text colour and its
    // swatches are coloured A's: orange makes the letters orange and leaves
    // what is behind them alone. The next says Highlight and its swatches
    // are boxes: yellow goes behind the letters and the letters keep their
    // colour. The pairs say they do both. The A button shows both too."
    for (const bool frame : {false, true}) {
        StoryWindow s(frame ? QStringLiteral("jan1151-colour-frame")
                            : QStringLiteral("jan1151-colour-artistic"));
        QVERIFY(!typeKind(s, this, frame, QStringLiteral("Hello world")).isEmpty());
        TextFloatBar *bar = s.canvas()->textBar();
        highlightLastWord(s);
        QVERIFY(bar->isVisible());

        QMenu *menu = openPulldown(s, bar, QStringLiteral("colour"));
        QVERIFY(menu && menu->isVisible());
        QStringList headings;
        for (QLabel *l : menu->findChildren<QLabel *>(QStringLiteral("textBarColourHeading")))
            if (l->isVisible())
                headings << l->text();
        QCOMPARE(headings, (QStringList{QStringLiteral("Text colour \u2014 the letters"),
                                        QStringLiteral("Highlight \u2014 behind the letters"),
                                        QStringLiteral("Both \u2014 letters and highlight together")}));
        const QString shots = qEnvironmentVariable("PAGEDESIGNER_STORY_SHOTS");
        if (!shots.isEmpty())
            menu->grab().save(QDir(shots).filePath(
                    QStringLiteral("jan1151-colour-%1-pulldown.png")
                            .arg(frame ? QStringLiteral("frame") : QStringLiteral("artistic"))));
        s.shot(QStringLiteral("menu-open"));

        // The text row draws its colour as letters on nothing, the highlight
        // row as a fill: orange is a handful of pixels of the A and its bar,
        // the yellow box is mostly yellow.
        const QColor orange(0xd9, 0x73, 0x0d);
        const QColor yellow(0xfb, 0xf3, 0xcf);
        QToolButton *orangeLetters = colourSwatch(menu, QStringLiteral("text:3"));
        QToolButton *yellowBehind = colourSwatch(menu, QStringLiteral("highlight:0:4"));
        QVERIFY(orangeLetters && yellowBehind);
        const int area = 48 * 48;
        QVERIFY2(pixelsNear(orangeLetters->icon(), orange) > 20
                     && pixelsNear(orangeLetters->icon(), orange) < area / 2,
                 qPrintable(QStringLiteral("%1 orange pixels in the orange A")
                                    .arg(pixelsNear(orangeLetters->icon(), orange))));
        QVERIFY2(pixelsNear(yellowBehind->icon(), yellow) > area / 2,
                 qPrintable(QStringLiteral("%1 yellow pixels in the yellow box")
                                    .arg(pixelsNear(yellowBehind->icon(), yellow))));

        // Text colour: the letters, and only the letters.
        QTest::mouseClick(orangeLetters, Qt::LeftButton);
        s.settle();
        QVERIFY(sameColour(charAt(s.pub(), 8).colour.rgbApproximation(), orange));
        QVERIFY2(!charAt(s.pub(), 8).highlight.isSet(), "the text colour row set a highlight");
        QCOMPARE(charAt(s.pub(), 0).colour, Ink::Colour::defaultInk());
        // The A button wears it: orange in its bar.
        QVERIFY2(pixelsNear(bar->button(QStringLiteral("colour"))->icon(), orange) > 10,
                 "the A button does not show the letters' orange");

        // Highlight: behind the letters, and they stay orange.
        menu = openPulldown(s, bar, QStringLiteral("colour"));
        QTest::mouseClick(colourSwatch(menu, QStringLiteral("highlight:0:4")), Qt::LeftButton);
        s.settle();
        QVERIFY(charAt(s.pub(), 8).highlight.isSet());
        QVERIFY(sameColour(charAt(s.pub(), 8).highlight.rgbApproximation(), yellow));
        QVERIFY2(sameColour(charAt(s.pub(), 8).colour.rgbApproximation(), orange),
                 "the highlight row changed the letters' colour");
        QVERIFY(!charAt(s.pub(), 0).highlight.isSet());
        QVERIFY2(pixelsNear(bar->button(QStringLiteral("colour"))->icon(), yellow) > 10,
                 "the A button does not show the highlight");

        // No highlight takes it away and leaves the letters.
        menu = openPulldown(s, bar, QStringLiteral("colour"));
        QCOMPARE(colourSwatch(menu, QStringLiteral("highlight:0:0"))->toolTip(),
                 QStringLiteral("No highlight"));
        QTest::mouseClick(colourSwatch(menu, QStringLiteral("highlight:0:0")), Qt::LeftButton);
        s.settle();
        QVERIFY(!charAt(s.pub(), 8).highlight.isSet());
        QVERIFY(sameColour(charAt(s.pub(), 8).colour.rgbApproximation(), orange));

        // A pair says it does both, and does.
        menu = openPulldown(s, bar, QStringLiteral("colour"));
        QToolButton *pair = colourSwatch(menu, QStringLiteral("pair:0:7"));
        QCOMPARE(pair->toolTip(), QStringLiteral("Blue letters on Blue highlight"));
        QTest::mouseClick(pair, Qt::LeftButton);
        s.settle();
        QVERIFY(sameColour(charAt(s.pub(), 8).colour.rgbApproximation(), QColor(0x2f, 0x6f, 0xd0)));
        QVERIFY(sameColour(charAt(s.pub(), 8).highlight.rgbApproximation(), QColor(0xdd, 0xe9, 0xfb)));
        s.shot(QStringLiteral("applied"));
    }
}

void JanFloatBarRow::theBarAndItsPulldownsNeverCoverTheHighlight()
{
    // Story: "I highlight two lines, then the whole of a box that fills the
    // view from the top, then the text of a turned box. Each time the bar is
    // beside the highlight — above it, below it or to one side — and never on
    // it, and the pulldowns open away from it."
    StoryWindow s(QStringLiteral("jan1151-clear"));
    // The left-hand docks away, so the canvas is ~780 pixels rather than ~360:
    // since JAN-1155 put the Font pulldown on the bar it is ~310 wide, and a
    // 360-pixel view has no room for it beside a column at the view's edge —
    // a squeeze of this 1200-pixel window on an 800-pixel test screen, not of
    // any window a person works in. The view still ends inside the screen.
    for (QDockWidget *dock : s.w.findChildren<QDockWidget *>())
        if (s.w.dockWidgetArea(dock) == Qt::LeftDockWidgetArea)
            dock->hide();
    StoryWindow::settle();
    const QString id = typeFrameText(s, QStringLiteral("Hello world"));
    QVERIFY(!id.isEmpty());
    s.keys(QKeySequence(Qt::Key_Return));
    s.type(QStringLiteral("Second line of it"));
    s.keys(QKeySequence(Qt::Key_Return));
    s.type(QStringLiteral("Third"));
    const QString storyId = s.pub()->object(id)->storyId;
    CanvasView *canvas = s.canvas();
    TextFloatBar *bar = canvas->textBar();
    QWidget *vp = canvas->viewport();

    const auto check = [&](const QString &what) {
        s.settle();
        const QVector<QRectF> lit = canvas->textSelectionOnScreen();
        QVERIFY2(!lit.isEmpty(), qPrintable(what));
        QVERIFY2(bar->isVisible(), qPrintable(what + QStringLiteral(": no bar")));
        const QRect box = bar->geometry();
        QVERIFY2(vp->rect().contains(box),
                 qPrintable(QStringLiteral("%1: the bar at %2,%3 %4x%5 is off the view")
                                    .arg(what).arg(box.x()).arg(box.y())
                                    .arg(box.width()).arg(box.height())));
        for (const QRectF &r : lit)
            QVERIFY2(!r.intersects(QRectF(box)),
                     qPrintable(QStringLiteral("%1: the bar %2,%3 %4x%5 covers the line at "
                                               "%6,%7 %8x%9")
                                        .arg(what).arg(box.x()).arg(box.y()).arg(box.width())
                                        .arg(box.height()).arg(r.x()).arg(r.y())
                                        .arg(r.width()).arg(r.height())));
        // And a pulldown, open, is off the highlight too.
        QMenu *menu = bar->menu(QStringLiteral("colour"));
        hoverOnto(bar->button(QStringLiteral("colour")));
        QTRY_VERIFY_WITH_TIMEOUT(menu->isVisible(), TextFloatBar::kHoverOpenMs + 500);
        for (const QRectF &r : lit) {
            const QRect onScreen(vp->mapToGlobal(r.topLeft().toPoint()), r.size().toSize());
            QVERIFY2(!menu->geometry().intersects(onScreen),
                     qPrintable(what + QStringLiteral(": the open pulldown covers the highlight")));
        }
        s.shot(what);
        menu->close();
        s.settle();
    };

    // Two lines, at a size where the bar is smaller than the text.
    {
        const Text::Result &laid = s.pub()->layoutFor(storyId);
        const QRectF lines = Text::caretRect(laid, Text::Caret{0, 0})
                                 .united(Text::caretRect(laid, Text::Caret{2, 5}));
        canvas->zoomToRect(lines.adjusted(-60, -200, 60, 200));
    }
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_Home));
    s.keys(QKeySequence(Qt::SHIFT | Qt::Key_Down));
    s.keys(QKeySequence(Qt::SHIFT | Qt::Key_End));
    QVERIFY2(selectedText(canvas, s.pub()).contains(QLatin1String("Second line")),
             qPrintable(selectedText(canvas, s.pub())));
    check(QStringLiteral("two-lines"));

    // A column of short lines filling the view from its top edge nearly to
    // its bottom: no room above or below, so beside it. Before JAN-1151 the
    // bar went to the top of the view here, over the first lines.
    {
        s.keys(QKeySequence(Qt::CTRL | Qt::Key_A));
        s.type(QStringLiteral("A"));
        for (const char *line : {"B", "C", "D", "E"}) {
            s.keys(QKeySequence(Qt::Key_Return));
            s.type(QString::fromLatin1(line));
        }
        const Text::Result &laid = s.pub()->layoutFor(storyId);
        const QRectF lines = Text::caretRect(laid, Text::Caret{0, 0})
                                 .united(Text::caretRect(laid, Text::Caret{4, 1}));
        canvas->setZoom(canvas->zoom() * (vp->height() - 12)
                        / (canvas->toViewport(lines).height()));
        s.settle();
        const QRectF shown = canvas->toViewport(lines);
        canvas->verticalScrollBar()->setValue(canvas->verticalScrollBar()->value()
                                              + qRound(shown.top()) - 4);
        // Against the right of the view, so the bar goes to its left — the
        // test screen is 800 pixels wide, and a pulldown that runs off its
        // right edge is pushed back by Qt whatever the bar asks for.
        canvas->horizontalScrollBar()->setValue(canvas->horizontalScrollBar()->value()
                                                + qRound(shown.right()) - vp->width() + 20);
        s.settle();
        s.keys(QKeySequence(Qt::CTRL | Qt::Key_A));
        const QRectF lit = canvas->toViewport(lines);
        // Too little room for the bar above it, or below it.
        const int room = bar->sizeHint().height() + 8;
        QVERIFY2(lit.top() < room && lit.bottom() > vp->height() - room,
                 qPrintable(QStringLiteral("the column is %1 to %2 of %3")
                                    .arg(lit.top()).arg(lit.bottom()).arg(vp->height())));
    }
    check(QStringLiteral("no-room-above-or-below"));

    // The box turned a third of the way round, and all of it highlighted.
    {
        PageObject o = *s.pub()->object(id);
        o.rotation = 30.0;
        s.pub()->updateObject(o);
    }
    {
        const QRectF box = s.pub()->object(id)->transform().mapRect(
                s.pub()->object(id)->box.normalized());
        canvas->zoomToRect(box.adjusted(-80, -80, 80, 80));
    }
    s.keys(QKeySequence(Qt::Key_End));
    s.keys(QKeySequence(Qt::CTRL | Qt::Key_A));
    check(QStringLiteral("turned"));
}

void JanFloatBarRow::aPulldownOpensForAMovingPointerNotAStillOne()
{
    // Story: "I finish a drag with the pointer where the bar then appears.
    // Nothing drops down over my text; the next press on the text selects.
    // When I move onto the A it opens, and a click on it opens it too."
    StoryWindow s(QStringLiteral("jan1151-still"));
    QVERIFY(!typeFrameText(s, QStringLiteral("Hello world")).isEmpty());
    highlightLastWord(s);
    TextFloatBar *bar = s.canvas()->textBar();
    QVERIFY(bar->isVisible());
    QToolButton *colour = bar->button(QStringLiteral("colour"));
    QMenu *menu = bar->menu(QStringLiteral("colour"));

    // What Qt sends when the bar appears under a pointer standing still.
    const QPointF in(colour->width() / 2.0, colour->height() / 2.0);
    QEnterEvent enter(in, colour->mapTo(colour->window(), in), colour->mapToGlobal(in));
    QApplication::sendEvent(colour, &enter);
    QHoverEvent arrive(QEvent::HoverEnter, in, colour->mapToGlobal(in), QPointF(-1, -1));
    QApplication::sendEvent(colour, &arrive);
    QTest::qWait(TextFloatBar::kHoverOpenMs + 200);
    QVERIFY2(!menu->isVisible(), "the pulldown opened under a pointer that had not moved");

    hoverOnto(colour);
    QTRY_VERIFY_WITH_TIMEOUT(menu->isVisible(), TextFloatBar::kHoverOpenMs + 500);
    menu->close();
    s.settle();
    QTest::qWait(400); // past the clock that stops the closing click reopening it
    QTest::mouseClick(colour, Qt::LeftButton);
    s.settle();
    QVERIFY2(menu->isVisible(), "a click on the A did not open it");
    menu->close();
    s.settle();
    QCOMPARE(selectedText(s.canvas(), s.pub()), QStringLiteral("world"));
}

#include "stories.moc"

void JanStoriesRow::marqueeKeysSquareCentreMoveAndEllipse()
{
    // Story (JAN-1059): "With nothing selected I hold Shift and drag a box on
    // the banner and get a square; Alt grows it from where I pressed. With
    // ants already there Shift adds and Alt takes away instead. Holding Space
    // while I drag moves the box. Ellipse Select, on the Pointer flyout, does
    // the same with a circle, and its edge is smooth." PhotoCraft's marquee
    // (craft-libs imaging ui/select/marquee.rs MarqueeTool, behavior geometry
    // marquee.rs MarqueeGesture; photocraft tools/selection.rs run_commit).
    StoryWindow s(QStringLiteral("marquee-keys"));
    Scene scene(&s.w);
    s.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QString path = testPicture(QStringLiteral("banner.png"), 600, 200);
    const QString banner = scene.picture(path, QRectF(0, 500, 600, 200));
    s.settle();
    CanvasView *canvas = s.canvas();
    QWidget *vp = canvas->viewport();
    // The keys are held through the moves, as the window system reports them.
    const auto moveTo = [&](const QPointF &page, Qt::KeyboardModifiers mods) {
        const QPoint at = s.at(page);
        QMouseEvent move(QEvent::MouseMove, QPointF(at), vp->mapToGlobal(QPointF(at)),
                         Qt::NoButton, Qt::LeftButton, mods);
        QApplication::sendEvent(vp, &move);
    };
    const auto drag = [&](const QPointF &from, const QPointF &to, Qt::KeyboardModifiers mods) {
        QTest::mousePress(vp, Qt::LeftButton, mods, s.at(from));
        for (int step = 1; step <= 4; ++step)
            moveTo(from + (to - from) * step / 4, mods);
        QTest::mouseRelease(vp, Qt::LeftButton, mods, s.at(to));
        s.settle();
    };
    const auto ants = [&] { return canvas->pixelSelection(); };

    chooseTool(&s.w, QStringLiteral("rectangle-select"));
    s.shot(QStringLiteral("before"));

    // Shift, nothing selected: a square of the drag's shorter side, 90 x 90.
    drag(QPointF(100, 550), QPointF(260, 640), Qt::ShiftModifier);
    s.shot(QStringLiteral("shift-square"));
    QVERIFY(canvas->hasPixelSelection());
    QCOMPARE(canvas->pixelSelectionPicture(), banner);
    QVERIFY(ants().contains(QPointF(185, 630)));
    QVERIFY(!ants().contains(QPointF(220, 600)));   // the drag's box, past the square
    s.keys(QKeySequence(Qt::Key_Escape));
    QVERIFY(!canvas->hasPixelSelection());

    // Alt, nothing selected: from the centre, so the box reaches back past the press.
    drag(QPointF(300, 600), QPointF(340, 630), Qt::AltModifier);
    s.shot(QStringLiteral("alt-centre"));
    QVERIFY(canvas->hasPixelSelection());
    QVERIFY(ants().contains(QPointF(270, 580)));
    QVERIFY(ants().contains(QPointF(330, 620)));
    QVERIFY(!ants().contains(QPointF(350, 600)));

    // With ants on show Shift at the press adds — the 100 x 20 box is not squared.
    drag(QPointF(400, 520), QPointF(500, 540), Qt::ShiftModifier);
    s.shot(QStringLiteral("shift-adds"));
    QVERIFY(ants().contains(QPointF(270, 580)));
    QVERIFY(ants().contains(QPointF(490, 535)));
    // ... and Alt takes away, from the corner it was pressed at.
    drag(QPointF(265, 575), QPointF(300, 600), Qt::AltModifier);
    s.shot(QStringLiteral("alt-subtracts"));
    QVERIFY(!ants().contains(QPointF(280, 590)));
    QVERIFY(ants().contains(QPointF(330, 620)));
    QVERIFY(ants().contains(QPointF(490, 535)));
    s.keys(QKeySequence(Qt::Key_Escape));

    // Space held moves the box: 50 x 50, carried 100 to the right, then 10 more of drag.
    QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, s.at(QPointF(100, 550)));
    moveTo(QPointF(125, 575), Qt::NoModifier);
    moveTo(QPointF(150, 600), Qt::NoModifier);
    QTest::keyPress(canvas, Qt::Key_Space);
    moveTo(QPointF(200, 600), Qt::NoModifier);
    moveTo(QPointF(250, 600), Qt::NoModifier);
    QTest::keyRelease(canvas, Qt::Key_Space);
    moveTo(QPointF(260, 610), Qt::NoModifier);
    s.shot(QStringLiteral("space-moving"));
    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, s.at(QPointF(260, 610)));
    s.settle();
    s.shot(QStringLiteral("space-moved"));
    QVERIFY(canvas->hasPixelSelection());
    QVERIFY(ants().contains(QPointF(230, 580)));
    QVERIFY(ants().contains(QPointF(255, 605)));
    QVERIFY(!ants().contains(QPointF(120, 560)));   // where the drag began
    s.keys(QKeySequence(Qt::Key_Escape));

    // Ellipse Select from the Pointer flyout; Shift makes a circle, radius 85.
    chooseTool(&s.w, QStringLiteral("ellipse-select"));
    QCOMPARE(s.w.activeTool(), QStringLiteral("ellipse-select"));
    drag(QPointF(100, 520), QPointF(300, 690), Qt::ShiftModifier);
    s.shot(QStringLiteral("circle"));
    QVERIFY(canvas->hasPixelSelection());
    QVERIFY(canvas->pixelSelectionIsSmooth());
    QVERIFY(ants().contains(QPointF(185, 605)));    // the centre
    QVERIFY(ants().contains(QPointF(105, 605)));    // just inside the left edge
    QVERIFY(!ants().contains(QPointF(110, 530)));   // the box's corner, outside the circle
    QVERIFY(!ants().contains(QPointF(280, 605)));   // past the circle, inside the drag

    // Delete clears inside it, and the edge is anti-aliased: some pixels on
    // the row through the centre are only partly cleared.
    s.keys(QKeySequence(Qt::Key_Delete));
    s.shot(QStringLiteral("circle-deleted"));
    const QImage image = Doc::pictureBits(s.pub(), *s.pub()->object(banner))
                             .image.convertToFormat(QImage::Format_ARGB32);
    QCOMPARE(qAlpha(image.pixel(185, 105)), 0);
    QCOMPARE(qAlpha(image.pixel(40, 105)), 255);
    int partial = 0;
    // Row 50 is 55 above the centre: the edge crosses it at x = 185 - 64.8.
    for (int x = 110; x < 130; ++x) {
        const int a = qAlpha(image.pixel(x, 50));
        partial += a > 0 && a < 255;
    }
    QVERIFY2(partial > 0, "no anti-aliased pixel on the ellipse's edge");
    s.undo();
    QCOMPARE(qAlpha(Doc::pictureBits(s.pub(), *s.pub()->object(banner)).image.pixel(185, 105)), 255);

    // An ellipse that reaches no picture selects the objects inside it.
    s.keys(QKeySequence(Qt::Key_Escape));
    const QString box = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 100, 80));
    QVERIFY(!box.isEmpty());
    s.settle();
    drag(QPointF(60, 60), QPointF(240, 220), Qt::NoModifier);
    QVERIFY(!canvas->hasPixelSelection());
    QCOMPARE(canvas->selection(), QStringList{box});
}

void JanStoriesRow::brushPaintsAPicturesPixels()
{
    // Story (JAN-1064): "I pick the Brush from the Pencil's flyout and paint
    // on a photograph. The ring round the pointer is the size of the brush;
    // [ and ] make it smaller and bigger. A drag paints in my colour, and one
    // Undo takes the whole stroke back. Shift-click draws a straight line on
    // from where I stopped and Shift-drag keeps it level. With marching ants
    // the paint stays inside them. Pixel paints hard whole pixels. On the bare
    // page it tells me to pick a picture." PhotoCraft's Brush and Pencil
    // (paint_tool.rs begin, stroke_constraint.rs constrain, brush_cursor.rs
    // build, brush_key_cmds.rs size_step, crates/paint).
    StoryWindow s(QStringLiteral("brush"));
    Scene scene(&s.w);
    s.canvas()->setViewOption(QStringLiteral("snapping"), false);
    // 200 × 100 white pixels at one point each, at (50, 50) on the page.
    QImage drawn(200, 100, QImage::Format_ARGB32);
    drawn.fill(Qt::white);
    const QString path = m_dir.filePath(QStringLiteral("brush.png"));
    QVERIFY(drawn.save(path));
    const QString id = scene.picture(path, QRectF(50, 50, 200, 100));
    QVERIFY(!id.isEmpty());
    s.settle();
    CanvasView *canvas = s.canvas();
    QWidget *vp = canvas->viewport();
    const auto pixelAt = [&](const QPointF &page) {
        const PageObject *o = s.pub()->object(id);
        const QPointF local = page - o->box.topLeft();
        return Doc::pictureBits(s.pub(), *o).image.pixelColor(
            QPoint(int(std::floor(local.x())), int(std::floor(local.y()))));
    };
    const QColor white(Qt::white);
    const auto spin = [&](const char *label) {
        return s.w.findChild<QDoubleSpinBox *>(QStringLiteral("context:") + QLatin1String(label));
    };

    // On the Pencil's flyout, with PhotoCraft's defaults on its bar: 20 px,
    // hardness and opacity 100%, Pixel off, and the Fill tool's colour.
    chooseTool(&s.w, QStringLiteral("brush"));
    QCOMPARE(s.w.activeTool(), QStringLiteral("brush"));
    auto *pixel = s.w.findChild<QToolButton *>(QStringLiteral("context:Pixel"));
    QVERIFY(spin("Brush Size") && spin("Hardness") && spin("Brush Opacity") && pixel);
    auto *swatch = s.w.findChild<QToolButton *>(QStringLiteral("context:Foreground Colour"));
    QVERIFY(swatch && swatch->isEnabled() && !swatch->icon().isNull());
    QCOMPARE(spin("Brush Size")->value(), 20.0);
    QCOMPARE(spin("Hardness")->value(), 100.0);
    QCOMPARE(spin("Brush Opacity")->value(), 100.0);
    QVERIFY(!pixel->isChecked());
    canvas->setFillForeground(Ink::Colour::fromQColor(QColor(220, 30, 30)));
    const QColor paint = Ink::display(canvas->fillForeground(), s.pub()->inkContext());

    // The ring: the pointer over the picture with no button down carries a
    // circle the size of the tip (`brush_cursor.rs`: a hard 20 px tip's ring
    // is at 0.98 of its radius).
    const QPointF hover(150, 120);
    QTest::mouseMove(vp, s.at(hover));
    s.settle();
    {
        const QImage screen = vp->grab().toImage();
        const double r = 9.8 * canvas->scale();
        const QPoint c = s.at(hover);
        int darkest = 255;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                darkest = qMin(darkest, qGray(screen.pixel(c.x() + qRound(r) + dx, c.y() + dy)));
        QVERIFY2(darkest < 160, qPrintable(QString::number(darkest)));
        QCOMPARE(qGray(screen.pixel(c)), 255);
        QCOMPARE(qGray(screen.pixel(c.x() + qRound(r * 2), c.y())), 255);
    }
    s.shot(QStringLiteral("ring"));

    // A drag paints, and one Undo takes the whole stroke back.
    const int before = s.w.undoStack()->count();
    s.drag(QPointF(70.5, 80.5), QPointF(200.5, 80.5), 12);
    s.shot(QStringLiteral("stroke"));
    QCOMPARE(s.w.undoStack()->count(), before + 1);
    QCOMPARE(pixelAt(QPointF(70.5, 80.5)), paint);
    QCOMPARE(pixelAt(QPointF(135.5, 80.5)), paint);
    QCOMPARE(pixelAt(QPointF(200.5, 80.5)), paint);
    QCOMPARE(pixelAt(QPointF(135.5, 88.5)), paint);
    QCOMPARE(pixelAt(QPointF(135.5, 96.5)), white);
    s.undo();
    QCOMPARE(pixelAt(QPointF(70.5, 80.5)), white);
    QCOMPARE(pixelAt(QPointF(200.5, 80.5)), white);
    s.redo();
    QCOMPARE(pixelAt(QPointF(135.5, 80.5)), paint);

    // Shift-click: a straight line on from where that stroke ended.
    s.click(QPointF(200.5, 135.5), Qt::ShiftModifier);
    s.shot(QStringLiteral("shift-click"));
    QCOMPARE(pixelAt(QPointF(200.5, 108.5)), paint);
    QCOMPARE(pixelAt(QPointF(220.5, 108.5)), white);
    s.undo();
    QCOMPARE(pixelAt(QPointF(200.5, 108.5)), white);

    // Shift-drag: once the pointer has gone 3 screen pixels the stroke holds
    // the axis it went along, level here, however the hand wanders.
    {
        const auto move = [&](const QPointF &page, Qt::KeyboardModifiers mods) {
            const QPointF v = s.at(page);
            QMouseEvent e(QEvent::MouseMove, v, vp->mapToGlobal(v), Qt::NoButton, Qt::LeftButton,
                          mods);
            QApplication::sendEvent(vp, &e);
        };
        QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, s.at(QPointF(70.5, 120.5)));
        move(QPointF(110.5, 128.5), Qt::ShiftModifier);
        move(QPointF(190.5, 140.5), Qt::ShiftModifier);
        QTest::mouseRelease(vp, Qt::LeftButton, Qt::ShiftModifier, s.at(QPointF(190.5, 140.5)));
        s.settle();
    }
    s.shot(QStringLiteral("shift-drag"));
    QCOMPARE(pixelAt(QPointF(190.5, 120.5)), paint);
    QCOMPARE(pixelAt(QPointF(190.5, 140.5)), white);
    s.undo();

    // [ and ] step the size, the bar following; with Shift, the hardness.
    s.keys(QKeySequence(Qt::Key_BracketRight));
    QCOMPARE(canvas->brushSize(), 25.0);
    s.settle();
    QCOMPARE(spin("Brush Size")->value(), 25.0);
    s.keys(QKeySequence(Qt::Key_BracketLeft));
    s.keys(QKeySequence(Qt::Key_BracketLeft));
    QCOMPARE(canvas->brushSize(), 15.0);
    s.keys(QKeySequence(Qt::SHIFT | Qt::Key_BracketLeft));
    QCOMPARE(canvas->brushHardness(), 0.75);
    s.settle();
    QCOMPARE(spin("Hardness")->value(), 75.0);
    spin("Hardness")->setValue(100);
    spin("Brush Size")->setValue(20);
    QCOMPARE(canvas->brushHardness(), 1.0);
    QCOMPARE(canvas->brushSize(), 20.0);

    // With marching ants on the left half the paint stays inside them, and a
    // stroke wholly outside them paints nothing and says so.
    QPainterPath left;
    left.addRect(QRectF(50, 50, 100, 100));
    canvas->selectPixels(id, left, CanvasView::SelectionMode::Replace);
    QVERIFY(canvas->hasPixelSelection());
    s.drag(QPointF(70.5, 125.5), QPointF(200.5, 125.5), 12);
    s.shot(QStringLiteral("ants"));
    QCOMPARE(pixelAt(QPointF(120.5, 125.5)), paint);
    QCOMPARE(pixelAt(QPointF(149.5, 125.5)), paint);
    QCOMPARE(pixelAt(QPointF(150.5, 125.5)), white);
    QCOMPARE(pixelAt(QPointF(190.5, 125.5)), white);
    QVERIFY(canvas->hasPixelSelection());
    s.undo();
    {
        QSignalSpy hints(canvas, &CanvasView::hint);
        const int was = s.w.undoStack()->count();
        s.drag(QPointF(175.5, 130.5), QPointF(230.5, 130.5), 6);
        QCOMPARE(s.w.undoStack()->count(), was);
        QCOMPARE(pixelAt(QPointF(200.5, 130.5)), white);
        QVERIFY(!hints.isEmpty());
        QVERIFY(hints.last().at(0).toString().startsWith(QStringLiteral("That is outside the selection")));
    }
    canvas->clearPixelSelection();

    // Pixel: whole, hard pixels on the grid. A 1 px click is the one pixel
    // under the pointer, in full, and none of its neighbours.
    pixel->click();
    QVERIFY(canvas->brushPixel());
    spin("Brush Size")->setValue(1);
    s.click(QPointF(60.3, 60.7));
    s.shot(QStringLiteral("pixel"));
    QCOMPARE(pixelAt(QPointF(60.5, 60.5)), paint);
    QCOMPARE(pixelAt(QPointF(61.5, 60.5)), white);
    QCOMPARE(pixelAt(QPointF(60.5, 61.5)), white);
    QCOMPARE(pixelAt(QPointF(59.5, 59.5)), white);
    s.undo();
    pixel->click();
    QVERIFY(!canvas->brushPixel());

    // On bare page it paints nothing, adds nothing, and says there is no
    // picture there and what will colour the page instead (JAN-1102).
    {
        QSignalSpy hints(canvas, &CanvasView::hint);
        const int objects = s.pub()->objects().size();
        const int was = s.w.undoStack()->count();
        s.drag(QPointF(300.5, 300.5), QPointF(350.5, 320.5), 6);
        QCOMPARE(s.pub()->objects().size(), objects);
        QCOMPARE(s.w.undoStack()->count(), was);
        QVERIFY(!hints.isEmpty());
        QVERIFY(hints.last().at(0).toString().startsWith(QStringLiteral("No picture here")));
        QVERIFY(hints.last().at(0).toString().contains(QStringLiteral("Fill tool")));
    }

    // The Pencil still draws a vector line object, not pixels.
    chooseTool(&s.w, QStringLiteral("pencil"));
    const int objects = s.pub()->objects().size();
    s.stroke({QPointF(300, 300), QPointF(330, 310), QPointF(360, 330), QPointF(390, 360)});
    QCOMPARE(s.pub()->objects().size(), objects + 1);
    QCOMPARE(pixelAt(QPointF(70.5, 80.5)), paint);
}

void JanStoriesRow::eraserRubsOutAPicturesPixels()
{
    // Story (JAN-1065): "I pick the Eraser from the Pencil's flyout and rub
    // out part of a photograph, and the page shows through. One Undo puts the
    // whole stroke back. Its size is its own, not the Brush's. Half opacity
    // takes half away. With marching ants only the inside goes. Pencil rubs
    // out whole pixels and Block a square that stays 16 screen pixels
    // whatever I set. It is still rubbed out after I save and reopen."
    // PhotoCraft's Eraser (eraser_ui.rs pencil_mode, block_mode,
    // block_mode_ignores_key; render.rs composite's erase branch,
    // block_square; brush_cmds.rs block_brush).
    StoryWindow s(QStringLiteral("eraser"));
    Scene scene(&s.w);
    s.canvas()->setViewOption(QStringLiteral("snapping"), false);
    // 200 × 100 opaque red pixels at one point each, at (50, 50) on the page.
    QImage drawn(200, 100, QImage::Format_ARGB32);
    drawn.fill(QColor(200, 30, 30));
    const QString path = m_dir.filePath(QStringLiteral("eraser.png"));
    QVERIFY(drawn.save(path));
    const QString id = scene.picture(path, QRectF(50, 50, 200, 100));
    QVERIFY(!id.isEmpty());
    s.settle();
    CanvasView *canvas = s.canvas();
    QWidget *vp = canvas->viewport();
    const auto pixels = [&] {
        return Doc::pictureBits(s.pub(), *s.pub()->object(id)).image.convertToFormat(
            QImage::Format_ARGB32);
    };
    const auto alphaAt = [&](const QPointF &page) {
        const QPointF local = page - s.pub()->object(id)->box.topLeft();
        return qAlpha(pixels().pixel(QPoint(int(std::floor(local.x())), int(std::floor(local.y())))));
    };
    const auto transparent = [](const QImage &image) {
        int n = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                n += qAlpha(image.pixel(x, y)) == 0;
        return n;
    };
    const auto spin = [&](const char *label) {
        return s.w.findChild<QDoubleSpinBox *>(QStringLiteral("context:") + QLatin1String(label));
    };
    const auto mode = [&] { return s.w.findChild<QComboBox *>(QStringLiteral("context:Eraser Mode")); };

    // On the Pencil's flyout, with PhotoCraft's defaults on its bar: Brush
    // mode, 20 px, hardness and opacity 100%. No colour: it paints none.
    chooseTool(&s.w, QStringLiteral("eraser"));
    QCOMPARE(s.w.activeTool(), QStringLiteral("eraser"));
    QVERIFY(mode() && spin("Brush Size") && spin("Hardness") && spin("Brush Opacity"));
    QCOMPARE(mode()->currentText(), QStringLiteral("Brush"));
    QCOMPARE(canvas->eraserMode(), QStringLiteral("brush"));
    QVERIFY(!s.w.findChild<QToolButton *>(QStringLiteral("context:Foreground Colour")));
    QCOMPARE(spin("Brush Size")->value(), 20.0);
    QCOMPARE(spin("Hardness")->value(), 100.0);
    QCOMPARE(spin("Brush Opacity")->value(), 100.0);

    // The ring, as the Brush's. The pointer goes somewhere else first: a
    // move to where the last story left it is not delivered.
    const QPointF hover(150, 120);
    QTest::mouseMove(vp, s.at(QPointF(20, 20)));
    QTest::mouseMove(vp, s.at(hover));
    s.settle();
    {
        const QImage screen = vp->grab().toImage();
        const double r = 9.8 * canvas->scale();
        const QPoint c = s.at(hover);
        int darkest = 255;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                darkest = qMin(darkest, qGray(screen.pixel(c.x() + qRound(r) + dx, c.y() + dy)));
        QVERIFY2(darkest < 60, qPrintable(QString::number(darkest)));
    }
    s.shot(QStringLiteral("ring"));

    // A drag rubs the pixels out to transparent, and the page shows through;
    // one Undo puts the whole stroke back.
    const int before = s.w.undoStack()->count();
    s.drag(QPointF(70.5, 80.5), QPointF(200.5, 80.5), 12);
    s.shot(QStringLiteral("stroke"));
    QCOMPARE(s.w.undoStack()->count(), before + 1);
    QCOMPARE(s.w.undoStack()->undoText(), QStringLiteral("Eraser Stroke"));
    QCOMPARE(alphaAt(QPointF(70.5, 80.5)), 0);
    QCOMPARE(alphaAt(QPointF(135.5, 80.5)), 0);
    QCOMPARE(alphaAt(QPointF(200.5, 80.5)), 0);
    QCOMPARE(alphaAt(QPointF(135.5, 88.5)), 0);
    QCOMPARE(alphaAt(QPointF(135.5, 96.5)), 255);
    QCOMPARE(qGray(s.pixel(QPointF(135.5, 80.5)).rgb()), 255);
    QVERIFY(isReddish(s.pixel(QPointF(135.5, 110.5))));
    s.undo();
    QCOMPARE(alphaAt(QPointF(135.5, 80.5)), 255);
    s.redo();
    QCOMPARE(alphaAt(QPointF(135.5, 80.5)), 0);

    // Shift-click: a straight line on from where that stroke ended.
    s.click(QPointF(200.5, 135.5), Qt::ShiftModifier);
    QCOMPARE(alphaAt(QPointF(200.5, 108.5)), 0);
    QCOMPARE(alphaAt(QPointF(220.5, 108.5)), 255);
    s.undo();

    // Half opacity takes half the alpha.
    spin("Brush Opacity")->setValue(50);
    s.drag(QPointF(70.5, 120.5), QPointF(120.5, 120.5), 6);
    QVERIFY(qAbs(alphaAt(QPointF(95.5, 120.5)) - 128) <= 1);
    s.undo();
    spin("Brush Opacity")->setValue(100);

    // Its tip is its own: ] makes the Eraser 25 px and leaves the Brush at 20.
    s.keys(QKeySequence(Qt::Key_BracketRight));
    QCOMPARE(canvas->brushSize(), 25.0);
    chooseTool(&s.w, QStringLiteral("brush"));
    QCOMPARE(canvas->brushSize(), 20.0);
    chooseTool(&s.w, QStringLiteral("eraser"));
    QCOMPARE(canvas->brushSize(), 25.0);
    QCOMPARE(spin("Brush Size")->value(), 25.0);
    spin("Brush Size")->setValue(20);

    // With marching ants on the left half only the inside goes.
    QPainterPath left;
    left.addRect(QRectF(50, 50, 100, 100));
    canvas->selectPixels(id, left, CanvasView::SelectionMode::Replace);
    s.drag(QPointF(70.5, 125.5), QPointF(200.5, 125.5), 12);
    s.shot(QStringLiteral("ants"));
    QCOMPARE(alphaAt(QPointF(149.5, 125.5)), 0);
    QCOMPARE(alphaAt(QPointF(150.5, 125.5)), 255);
    QCOMPARE(alphaAt(QPointF(190.5, 125.5)), 255);
    s.undo();
    canvas->clearPixelSelection();

    // Pencil: a 1 px click takes the one pixel under the pointer and none of
    // its neighbours.
    mode()->setCurrentIndex(mode()->findData(QStringLiteral("pencil")));
    QCOMPARE(canvas->eraserMode(), QStringLiteral("pencil"));
    s.settle();
    spin("Brush Size")->setValue(1);
    // The first stroke is still there, redone above.
    const int erased = transparent(pixels());
    s.click(QPointF(60.3, 60.7));
    QCOMPARE(alphaAt(QPointF(60.5, 60.5)), 0);
    QCOMPARE(alphaAt(QPointF(61.5, 60.5)), 255);
    QCOMPARE(alphaAt(QPointF(59.5, 59.5)), 255);
    QCOMPARE(transparent(pixels()), erased + 1);
    s.undo();
    spin("Brush Size")->setValue(20);

    // Block: a hard square of 16 screen pixels, whatever the size says. The
    // tip's controls are greyed and [ ] leave them alone.
    mode()->setCurrentIndex(mode()->findData(QStringLiteral("block")));
    s.settle();
    QCOMPARE(canvas->eraserMode(), QStringLiteral("block"));
    QVERIFY(!spin("Brush Size")->isEnabled());
    QVERIFY(!spin("Brush Opacity")->isEnabled());
    s.keys(QKeySequence(Qt::Key_BracketRight));
    QCOMPARE(canvas->brushSize(), 20.0);
    s.click(QPointF(100.5, 100.5));
    s.shot(QStringLiteral("block"));
    {
        const double edge = Pic::blockEdge(canvas->scale());
        const int gone = transparent(pixels()) - erased;
        QVERIFY2(gone >= int(std::floor(edge)) * int(std::floor(edge))
                     && gone <= int(std::ceil(edge) + 1) * int(std::ceil(edge) + 1),
                 qPrintable(QStringLiteral("%1 pixels for an edge of %2").arg(gone).arg(edge)));
        QCOMPARE(alphaAt(QPointF(100.5, 100.5)), 0);
    }
    s.undo();
    // Zoomed in twice as far, the square takes a quarter as many pixels.
    {
        const double was = canvas->scale();
        canvas->setZoom(canvas->zoom() * 2);
        s.settle();
        QVERIFY(qAbs(canvas->scale() - 2 * was) < 1e-6);
        s.click(QPointF(100.5, 100.5));
        const double edge = Pic::blockEdge(canvas->scale());
        const int gone = transparent(pixels()) - erased;
        QVERIFY2(gone >= int(std::floor(edge)) * int(std::floor(edge))
                     && gone <= int(std::ceil(edge) + 1) * int(std::ceil(edge) + 1),
                 qPrintable(QStringLiteral("%1 pixels for an edge of %2").arg(gone).arg(edge)));
        s.undo();
        canvas->setZoom(canvas->zoom() / 2);
        s.settle();
    }
    mode()->setCurrentIndex(mode()->findData(QStringLiteral("brush")));
    s.settle();
    QVERIFY(spin("Brush Size")->isEnabled());

    // On bare page it erases nothing, adds nothing and says to pick a picture.
    {
        QSignalSpy hints(canvas, &CanvasView::hint);
        const int was = s.w.undoStack()->count();
        s.drag(QPointF(300.5, 300.5), QPointF(350.5, 320.5), 6);
        QCOMPARE(s.w.undoStack()->count(), was);
        QVERIFY(!hints.isEmpty());
        QVERIFY(hints.last().at(0).toString().startsWith(QStringLiteral("Pick a picture to erase")));
    }

    // Rubbed out, saved, reopened: still rubbed out.
    s.drag(QPointF(70.5, 80.5), QPointF(200.5, 80.5), 12);
    QCOMPARE(alphaAt(QPointF(135.5, 80.5)), 0);
    const QString file = m_dir.filePath(QStringLiteral("eraser.pagc"));
    QVERIFY(s.saveAs(file));
    REOPEN_AND(file, {
        const PageObject *o = pub->object(id);
        QVERIFY(o);
        const QImage image = Doc::pictureBits(pub, *o).image.convertToFormat(QImage::Format_ARGB32);
        QCOMPARE(qAlpha(image.pixel(85, 30)), 0);
        QCOMPARE(qAlpha(image.pixel(85, 46)), 255);
        QCOMPARE(qRed(image.pixel(85, 46)), 200);
    });
}

void JanStoriesRow::eyedropperPicksThePicturesOwnPixels()
{
    // Story (JAN-1067): "I pick the Eyedropper from the Fill tool's flyout
    // and click on a photograph. I get the colour of its pixel, not the blend
    // the screen shows at this zoom, and the same colour at any zoom. The
    // rectangle I had selected takes it as its fill, in one Undo, or as its
    // line when the Colour panel says Line. 3 by 3 Average averages the
    // pixels round it. Over a shape I get the shape's own colour, CMYK and
    // all. Alt-click picks the background colour and changes nothing. A drag
    // keeps picking. With marching ants on the photograph nothing is
    // painted. With the Fill tool, Alt-click picks without leaving it."
    // PhotoCraft's Eyedropper (eyedropper_tool.rs press, drag, apply,
    // set_color, with_press_alt, stand_in_tool; sampling.rs eyedropper_pick;
    // sample_cmds.rs sample_rect, average, SAMPLE_SIZES).
    StoryWindow s(QStringLiteral("eyedropper"));
    Scene scene(&s.w);
    s.canvas()->setViewOption(QStringLiteral("snapping"), false);
    CanvasView *canvas = s.canvas();
    const QColor red(220, 20, 20), blue(20, 40, 220);
    // 400 × 200 pixels in a 200 × 100 pt frame at (50, 50): two pixels to a
    // point. The left half is red; the right half is one-pixel columns of
    // red and blue, which no screen at fit-page zoom can show as they are.
    QImage drawn(400, 200, QImage::Format_ARGB32);
    for (int y = 0; y < drawn.height(); ++y)
        for (int x = 0; x < drawn.width(); ++x)
            drawn.setPixelColor(x, y, x < 200 || x % 2 == 0 ? red : blue);
    // A clear corner, to pick nothing from.
    for (int y = 0; y < 20; ++y)
        for (int x = 0; x < 20; ++x)
            drawn.setPixel(x, y, qRgba(0, 0, 0, 0));
    const QString path = m_dir.filePath(QStringLiteral("eyedropper.png"));
    QVERIFY(drawn.save(path));
    const QString picture = scene.picture(path, QRectF(50, 50, 200, 100));
    QVERIFY(!picture.isEmpty());
    const QString target = scene.shape(QStringLiteral("rectangle"), QRectF(300, 50, 100, 80));
    const QString cmyk = scene.shape(QStringLiteral("rectangle"), QRectF(300, 200, 100, 80));
    const Ink::Colour process = Ink::Colour::cmykPercent(10, 70, 0, 5);
    {
        Doc::PageObject o = *s.pub()->object(cmyk);
        o.fill = Ink::Fill::solid(process);
        s.pub()->updateObject(o);
    }
    s.settle();
    // Column c of the picture, in the middle of its row band, in page points.
    const auto column = [](int c) { return QPointF(50 + (c + 0.5) / 2.0, 100.25); };
    const auto rgb = [](const QColor &c) { return Ink::Colour::fromQColor(c); };

    // The Colour panel on show, with its target on Fill.
    {
        QWidget *panel = s.w.findChild<QWidget *>(QStringLiteral("panel:colour"));
        QVERIFY(panel);
        for (QTabWidget *tabs : s.w.findChildren<QTabWidget *>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->widget(i) == panel || tabs->widget(i)->isAncestorOf(panel))
                    tabs->setCurrentIndex(i);
        s.settle();
    }
    auto *fillTarget = s.w.findChild<QToolButton *>(QStringLiteral("panel:colour:Target:Fill"));
    auto *lineTarget = s.w.findChild<QToolButton *>(QStringLiteral("panel:colour:Target:Line"));
    QVERIFY(fillTarget && lineTarget);

    // On the Fill tool's flyout, with PhotoCraft's default Sample Size and
    // the two colours it picks into on its bar.
    canvas->setSelection({target});
    s.settle();
    fillTarget->click();
    chooseTool(&s.w, QStringLiteral("eyedropper"));
    QCOMPARE(canvas->selection(), QStringList{target});
    QCOMPARE(canvas->cursorName(), QStringLiteral("eyedropper"));
    auto *size = s.w.findChild<QComboBox *>(QStringLiteral("context:Sample Size"));
    QVERIFY(size);
    QCOMPARE(size->currentText(), QStringLiteral("Point Sample"));
    QCOMPARE(size->count(), 7);
    QCOMPARE(size->itemText(6), QStringLiteral("101 by 101 Average"));
    QVERIFY(s.w.findChild<QToolButton *>(QStringLiteral("context:Foreground Colour")));
    QVERIFY(s.w.findChild<QToolButton *>(QStringLiteral("context:Background Colour")));

    // A click on the red half: the foreground, the panel and the selected
    // rectangle's fill are that red, in one undo step.
    const int before = s.w.undoStack()->count();
    s.click(QPointF(100, 100));
    s.shot(QStringLiteral("picked"));
    QCOMPARE(canvas->fillForeground(), rgb(red));
    QCOMPARE(s.pub()->object(target)->fill.colour(), rgb(red));
    QCOMPARE(s.w.undoStack()->count(), before + 1);
    QCOMPARE(s.w.undoStack()->undoText(), QStringLiteral("Fill Colour"));
    QCOMPARE(s.w.findChild<InkColourPanel *>()->colour(), rgb(red));
    // The eyedropper does not change what is selected.
    QCOMPARE(canvas->selection(), QStringList{target});
    s.undo();
    QVERIFY(s.pub()->object(target)->fill.colour() != rgb(red));

    // The stripes: on screen a blend, picked as a pixel. Every column the
    // pointer can land on is pure red or pure blue, never what the screen
    // shows, and at 400% it is the same pixel's colour.
    const QColor shown = s.pixel(QPointF(200, 100));
    qInfo("the screen shows the stripes at %s", qPrintable(shown.name()));
    s.click(QPointF(200, 100));
    QVERIFY(canvas->fillForeground() == rgb(red) || canvas->fillForeground() == rgb(blue));
    s.undo();
    QCOMPARE(canvas->sampleColourAt(column(250)), rgb(red));
    QCOMPARE(canvas->sampleColourAt(column(251)), rgb(blue));
    canvas->setZoom(4.0);
    s.settle();
    QCOMPARE(canvas->sampleColourAt(column(250)), rgb(red));
    QCOMPARE(canvas->sampleColourAt(column(251)), rgb(blue));
    canvas->zoomToFitPage();
    s.settle();

    // 3 by 3 Average: the column and the two beside it, rounded half to even.
    size->setCurrentIndex(size->findData(3));
    QCOMPARE(canvas->eyedropperSampleSize(), 3);
    QCOMPARE(canvas->sampleColourAt(column(250)), rgb(QColor(87, 33, 153)));
    QCOMPARE(canvas->sampleColourAt(column(251)), rgb(QColor(153, 27, 87)));
    // On the red half, red is red at any size.
    size->setCurrentIndex(size->findData(101));
    QCOMPARE(canvas->sampleColourAt(column(100)), rgb(red));
    size->setCurrentIndex(0);
    QCOMPARE(canvas->eyedropperSampleSize(), 1);

    // A clear pixel picks nothing and keeps the colour picked so far.
    s.click(QPointF(100, 100));
    s.undo();
    {
        const int was = s.w.undoStack()->count();
        QSignalSpy hints(canvas, &CanvasView::hint);
        canvas->setSelection({picture});
        s.click(QPointF(52, 52));
        QCOMPARE(canvas->fillForeground(), rgb(red));
        QCOMPARE(s.w.undoStack()->count(), was);
        QVERIFY(!hints.isEmpty());
        QVERIFY(hints.last().at(0).toString().startsWith(QStringLiteral("Nothing to pick")));
        canvas->setSelection({target});
    }

    // Over a shape, the shape's own colour: CMYK stays CMYK.
    s.click(QPointF(350, 240));
    QCOMPARE(canvas->fillForeground(), process);
    QCOMPARE(s.pub()->object(target)->fill.colour(), process);
    s.undo();

    // With the panel on Line, the pick goes to the rectangle's line.
    lineTarget->click();
    s.settle();
    s.click(QPointF(100, 100));
    QCOMPARE(s.pub()->object(target)->line.colour(), rgb(red));
    QVERIFY(s.pub()->object(target)->fill.colour() != rgb(red));
    s.undo();
    fillTarget->click();
    s.settle();

    // Alt-click: the background colour, and nothing else changes.
    {
        const int was = s.w.undoStack()->count();
        const Ink::Colour foreground = canvas->fillForeground();
        s.click(QPointF(350, 240), Qt::AltModifier);
        QCOMPARE(canvas->fillBackground(), process);
        QCOMPARE(canvas->fillForeground(), foreground);
        QCOMPARE(s.w.undoStack()->count(), was);
    }

    // A drag keeps picking, and is one change: from the CMYK rectangle onto
    // the red half, the rectangle ends red.
    {
        // One Undo puts the fill from before the drag back. (Not count():
        // the Line pick above was undone, and this change takes its place.)
        const Ink::Colour was = s.pub()->object(target)->fill.colour();
        QVERIFY(was != rgb(red) && was != process);
        s.drag(QPointF(350, 240), QPointF(100, 100), 8);
        QCOMPARE(canvas->fillForeground(), rgb(red));
        QCOMPARE(s.pub()->object(target)->fill.colour(), rgb(red));
        QCOMPARE(s.w.undoStack()->undoText(), QStringLiteral("Fill Colour"));
        s.undo();
        QCOMPARE(s.pub()->object(target)->fill.colour(), was);
    }

    // Marching ants on the photograph: a pick from inside them paints
    // nothing, the pixels or the rectangle.
    {
        QPainterPath area;
        area.addRect(QRectF(60, 60, 80, 80));
        canvas->selectPixels(picture, area, CanvasView::SelectionMode::Replace);
        QVERIFY(canvas->hasPixelSelection());
        const QImage pixels = Doc::pictureBits(s.pub(), *s.pub()->object(picture)).image;
        const int was = s.w.undoStack()->count();
        s.click(QPointF(350, 240));
        QCOMPARE(canvas->fillForeground(), process);
        QCOMPARE(s.w.undoStack()->count(), was);
        QCOMPARE(Doc::pictureBits(s.pub(), *s.pub()->object(picture)).image, pixels);
        canvas->clearPixelSelection();
    }

    // The Fill tool: Alt-click picks the foreground without leaving the
    // tool or filling anything; the next plain click fills with it.
    chooseTool(&s.w, QStringLiteral("fill"));
    {
        const int was = s.w.undoStack()->count();
        s.click(QPointF(350, 240), Qt::AltModifier);
        QCOMPARE(s.w.activeTool(), QStringLiteral("fill"));
        QCOMPARE(canvas->fillForeground(), process);
        QCOMPARE(s.w.undoStack()->count(), was);
        s.click(QPointF(350, 100));
        QCOMPARE(s.pub()->object(target)->fill.colour(), process);
    }
}
