// claimsweep — press every claim the window makes and write down what happened.
//
// JAN-1026 asked whether the application does what its manual and How To pages
// say, and answered it with a throwaway driver that clicked every How To "Do
// It", every rail tool and every menu item and photographed the result. This is
// that driver made repeatable (JAN-1033), with the four things the first run
// taught:
//
//  * **One menu sweep per selection state.** With a shape selected, 126
//    commands were greyed out and so never tested. Here the whole menu bar is
//    swept once for each of: nothing, a shape, artistic text, a text frame with
//    a caret in it, a picture, a table, a table cell and a group.
//  * **"No visible change" is measured, not looked at.** Before and after every
//    command it reads the document, the undo stack, the zoom and scroll, the
//    page, the selection, the text editor, the tool, the clipboard, the hint
//    bar, the Studio's tabs and every window and dialog. A command that moves
//    none of those is reported as doing nothing, which is now a real verdict.
//  * **Menu items are found by their path every time.** Menus such as Window
//    and Open Recent rebuild their items, and a pointer kept from an earlier
//    walk is a pointer to a deleted QAction — which is what crashed the first
//    run.
//  * **The Startup Assistant is recognised.** File ▸ New from Template opens it
//    as a surface inside the window, not as a dialog, and it hung the first
//    sweep. It is rejected like any dialog and reported with its route.
//
// And a fifth, so that one command cannot cost a whole run: a command that
// hangs for `--hang` seconds, or crashes, is written down as such and the
// program starts itself again with `--resume`, which skips every row already
// on disk.
//
// It is a tool and not a mode of the application, for `surfacedump`'s reason:
// it links `pagedesigner-core`, so what it presses is this build's window. Not
// in ALL — it is an instrument, run by hand:
//
//     cmake --build build --target claimsweep        # through guarded-build.sh
//     build/app/claimsweep /tmp/sweep                 # everything, every state
//     build/app/claimsweep /tmp/sweep --sweeps menus --states shape,table
//     build/app/claimsweep /tmp/sweep --shots all     # photograph every result
//
// It runs in a sandbox it makes under the output folder: its own HOME and XDG
// folders, the offscreen platform, no session bus, and an `xdg-open` that
// writes down what it was asked to open instead of opening it. Nothing appears
// on the screen and nothing of Jan's is read or written. The document it works
// on is a fixture it builds itself, so a run does not depend on anybody's file.
//
// Output, in the folder given:
//
//     summary.md                 a verdict per command per state, and the counts
//     menus-<state>.jsonl        one row per menu command, with every measurement
//     howto-<state>.jsonl        one row per How To topic
//     tools.jsonl                one row per rail tool
//     shots/…                    the dialogs it closed, and the window after
//     claimsweep.log             what it did, in order

#include "Hints.h"
#include "Tokens.h"
#include "UiSpec.h"
#include "app/DesktopTheme.h"
#include "app/Fonts.h"
#include "asset/HowTo.h"
#include "colour/Fill.h"
#include "doc/PagcFile.h"
#include "doc/Publication.h"
#include "doc/SmartShape.h"
#include "doc/UndoStack.h"
#include "text/Story.h"
#include "ui/AssetPanels.h"
#include "ui/CanvasView.h"
#include "ui/MainWindow.h"
#include "ui/ModernStyle.h"
#include "ui/PrintPreview.h"
#include "ui/StartupAssistant.h"
#include "ui/TextEditor.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTabWidget>
#include <QTextStream>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <functional>
#include <mutex>
#include <thread>
#include <unistd.h>

namespace {

const QStringList kStates = {"nothing", "shape", "artistic-text", "text-editing",
                             "picture", "table", "table-cells", "group"};

/** Commands that are not pressed: they close the window this program is
 *  driving, go online, or start another application. The sandbox catches
 *  `xdg-open`; it cannot stop a sibling being started by its full path. */
bool leavesTheSandbox(const QString &id)
{
    static const QStringList exact = {"file.exit", "file.close", "window.close-all",
                                      "help.check-updates", "help.update-available",
                                      "tools.launch-app", "edit.paintcanvas",
                                      "insert.picture-ai", "insert.picture-scanner"};
    if (exact.contains(id))
        return true;
    for (const char *w : {"exit", "quit", "publish", "social", "scheduler", "update",
                          "paintcanvas", "launch", "-ai", "ai-", "scanner", "close"})
        if (id.contains(QLatin1String(w)))
            return true;
    return false;
}

// --- the run's settings and log ---------------------------------------------

QString OUT;
QString FIXTURE;
QFile *LOGFILE = nullptr;
MainWindow *W = nullptr;
bool SHOT_DIALOGS = true;
bool SHOT_ALL = false;
QString SHOTDIR;

QString LABEL = QStringLiteral("start");
QStringList SEEN;       // what the dismisser closed while LABEL ran
QStringList URLS;       // what the window asked to have opened

void log(const QString &s)
{
    LOGFILE->write(s.toUtf8() + '\n');
    LOGFILE->flush();
}

QString safe(QString s)
{
    s.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]")), QStringLiteral("_"));
    return s.left(90);
}

void wait(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

void shot(const QString &name, QWidget *w = nullptr)
{
    if (!w)
        w = W;
    w->grab().save(SHOTDIR + QLatin1Char('/') + safe(name) + QStringLiteral(".png"));
}

// --- hangs and crashes: write it down and start again -----------------------
//
// The label being pressed is copied into a fixed buffer so the signal handler
// can read it without allocating. The watchdog is a thread because a command
// that hangs is a main thread that never returns to its event loop, and no
// timer on that thread will fire.

char g_label[512] = "start";
char g_hangFile[1024];
char g_crashFile[1024];
std::atomic<long long> g_deadline{0};
int g_hangSeconds = 90;
char **g_argv = nullptr;
std::vector<std::string> g_restartArgs;
std::mutex g_restartMutex;

void setLabel(const QString &label)
{
    LABEL = label;
    const QByteArray b = label.toUtf8().left(sizeof g_label - 1);
    std::memcpy(g_label, b.constData(), b.size());
    g_label[b.size()] = 0;
}

long long nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

void arm() { g_deadline = nowMs() + g_hangSeconds * 1000LL; }
void disarm() { g_deadline = 0; }

[[noreturn]] void restart()
{
    std::vector<char *> argv;
    for (auto &a : g_restartArgs)
        argv.push_back(a.data());
    argv.push_back(nullptr);
    execv("/proc/self/exe", argv.data());
    _exit(4);
}

void appendLine(const char *file, const char *what)
{
    const int fd = ::open(file, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0)
        return;
    (void)!::write(fd, g_label, std::strlen(g_label));
    (void)!::write(fd, "\t", 1);
    (void)!::write(fd, what, std::strlen(what));
    (void)!::write(fd, "\n", 1);
    ::close(fd);
}

void onCrash(int sig)
{
    appendLine(g_crashFile, sig == SIGSEGV ? "SIGSEGV" : sig == SIGABRT ? "SIGABRT" : "signal");
    restart();
}

void watchdog()
{
    for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        const long long d = g_deadline;
        if (d && nowMs() > d) {
            std::lock_guard<std::mutex> lock(g_restartMutex);
            appendLine(g_hangFile, "hung");
            restart();
        }
    }
}

// --- input ------------------------------------------------------------------

void mouse(QWidget *w, QEvent::Type t, QPointF at, Qt::MouseButton b, Qt::MouseButtons bs)
{
    QMouseEvent e(t, at, w->mapToGlobal(at), b, bs, Qt::NoModifier);
    QApplication::sendEvent(w, &e);
}
void click(QWidget *w, QPointF at)
{
    mouse(w, QEvent::MouseMove, at, Qt::NoButton, Qt::NoButton);
    mouse(w, QEvent::MouseButtonPress, at, Qt::LeftButton, Qt::LeftButton);
    mouse(w, QEvent::MouseButtonRelease, at, Qt::LeftButton, Qt::NoButton);
}
void drag(QWidget *w, QPointF a, QPointF b)
{
    mouse(w, QEvent::MouseMove, a, Qt::NoButton, Qt::NoButton);
    mouse(w, QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
    for (int i = 1; i <= 8; ++i)
        mouse(w, QEvent::MouseMove, a + (b - a) * (i / 8.0), Qt::NoButton, Qt::LeftButton);
    mouse(w, QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
}
QPointF onPage(double x, double y) { return W->canvas()->toViewport(QPointF(x, y)); }

// --- the dismisser: photograph whatever opens, then close it ----------------

QString describe(QWidget *w)
{
    return QStringLiteral("%1 \"%2\"").arg(QString::fromLatin1(w->metaObject()->className()),
                                          w->windowTitle());
}

void dismissTick()
{
    // The Startup Assistant is a QDialog turned into a widget inside the
    // canvas area (MainWindow::showStartupAssistant), so it is neither modal
    // nor a window and the checks below would never see it.
    for (auto *a : W->findChildren<StartupAssistant *>()) {
        if (!a->isVisible())
            continue;
        SEEN << QStringLiteral("Startup Assistant on %1").arg(a->route());
        if (SHOT_DIALOGS)
            shot(LABEL + QStringLiteral("__assistant"), W);
        a->reject();
        return;
    }
    for (auto *d : W->findChildren<QDialog *>()) {
        if (!d->isVisible() || d->isWindow())
            continue;
        SEEN << QStringLiteral("in-window dialog %1").arg(describe(d));
        if (SHOT_DIALOGS)
            shot(LABEL + QStringLiteral("__inwindow"), W);
        d->reject();
        return;
    }
    if (QWidget *m = QApplication::activePopupWidget()) {
        SEEN << QStringLiteral("popup %1 (%2 items)")
                    .arg(QString::fromLatin1(m->metaObject()->className()))
                    .arg(m->actions().size());
        if (SHOT_DIALOGS)
            shot(LABEL + QStringLiteral("__popup"), m);
        m->close();
        return;
    }
    if (QWidget *m = QApplication::activeModalWidget()) {
        SEEN << QStringLiteral("dialog %1").arg(describe(m));
        if (SHOT_DIALOGS)
            shot(LABEL + QStringLiteral("__dialog"), m);
        if (auto *d = qobject_cast<QDialog *>(m))
            d->reject();
        else
            m->close();
        return;
    }
    // Modal by flag but not the active modal widget — offscreen has no window
    // manager to make it active, and left open it blocks the next command.
    for (auto *t : QApplication::topLevelWidgets()) {
        if (t == W || !t->isVisible() || t->windowModality() == Qt::NonModal)
            continue;
        SEEN << QStringLiteral("dialog %1").arg(describe(t));
        if (SHOT_DIALOGS)
            shot(LABEL + QStringLiteral("__dialog"), t);
        if (auto *d = qobject_cast<QDialog *>(t))
            d->reject();
        else
            t->close();
        return;
    }
}

// --- measuring --------------------------------------------------------------

QByteArray documentBytes()
{
    const QString p = OUT + QStringLiteral("/sandbox/state.pagc");
    Doc::PagcFile::write(p, W->publication(), nullptr);
    QFile f(p);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha1);
}

QString clipboardSummary()
{
    const QMimeData *m = QGuiApplication::clipboard()->mimeData();
    if (!m)
        return QStringLiteral("(empty)");
    QCryptographicHash h(QCryptographicHash::Sha1);
    for (const QString &f : m->formats()) {
        h.addData(f.toUtf8());
        h.addData(m->data(f));
    }
    return m->formats().join(QLatin1Char(',')) + QLatin1Char('#')
           + QString::fromLatin1(h.result().toHex().left(10));
}

QString panelsSummary()
{
    QStringList out;
    for (auto *d : W->findChildren<QDockWidget *>())
        if (d->isVisible())
            out << QStringLiteral("dock:") + d->windowTitle();
    for (auto *t : W->findChildren<QTabWidget *>())
        if (t->isVisible() && t->currentIndex() >= 0)
            out << QStringLiteral("tab:") + t->tabText(t->currentIndex()).remove(QLatin1Char('&'));
    for (auto *t : W->findChildren<QToolBar *>())
        if (t->isVisible())
            out << QStringLiteral("bar:") + t->objectName();
    if (W->statusBar() && W->statusBar()->isVisible())
        out << QStringLiteral("status bar");
    if (W->isFullScreen())
        out << QStringLiteral("full screen");
    return out.join(QLatin1Char('|'));
}

/** What the page looks like on screen, as a hash of the canvas's pixels. */
QByteArray canvasPixels()
{
    const QImage image = W->canvas()->viewport()->grab().toImage();
    return QCryptographicHash::hash(
        QByteArrayView(image.constBits(), image.sizeInBytes()), QCryptographicHash::Sha1);
}

/** The looks the canvas has in the state with nobody touching it — more than
 *  one when a caret is blinking — so a blink is not read as a change. */
QSet<QByteArray> STILL;
void learnStill()
{
    STILL.clear();
    for (int i = 0; i < 6; ++i) {
        STILL.insert(canvasPixels());
        wait(200);
    }
}

struct Probe
{
    Doc::Publication *pub = nullptr;
    QByteArray doc;
    int undo = 0;
    double zoom = 0;
    QPoint scroll;
    int page = 0, pages = 0;
    QStringList selection;
    bool editing = false;
    bool previewing = false;
    QString tool, clipboard, hint, panels;
    QByteArray pixels;
    QSet<QWidget *> windows;
};

Probe probe()
{
    Probe p;
    CanvasView *c = W->canvas();
    p.pub = W->publication();
    p.doc = documentBytes();
    p.undo = W->undoStack()->count();
    p.zoom = c->zoom();
    p.scroll = QPoint(c->horizontalScrollBar()->value(), c->verticalScrollBar()->value());
    p.page = p.pub->currentPageIndex();
    p.pages = p.pub->pageCount();
    p.selection = c->selection();
    p.editing = c->isEditingText();
    if (auto *pv = W->findChild<PrintPreview *>())
        p.previewing = pv->isVisible();
    p.tool = W->activeTool();
    p.clipboard = clipboardSummary();
    p.hint = W->hintText();
    p.panels = panelsSummary();
    p.pixels = canvasPixels();
    for (auto *t : QApplication::topLevelWidgets())
        if (t->isVisible())
            p.windows.insert(t);
    return p;
}

QString listOrNone(const QStringList &l)
{
    return l.isEmpty() ? QStringLiteral("none") : l.join(QLatin1Char(','));
}

/** What moved between @a a and @a b. The order is the order a person would
 *  ask in: did it change my work, my view, what I have selected. */
QStringList changes(const Probe &a, const Probe &b)
{
    QStringList r;
    if (a.pub != b.pub)
        r << QStringLiteral("publication replaced");
    else if (a.doc != b.doc)
        r << QStringLiteral("document changed");
    if (a.undo != b.undo)
        r << QStringLiteral("undo %1→%2 \"%3\"").arg(a.undo).arg(b.undo).arg(W->undoStack()->undoText());
    if (a.pages != b.pages)
        r << QStringLiteral("pages %1→%2").arg(a.pages).arg(b.pages);
    if (a.page != b.page)
        r << QStringLiteral("page %1→%2").arg(a.page + 1).arg(b.page + 1);
    if (qAbs(a.zoom - b.zoom) > 1e-6)
        r << QStringLiteral("zoom %1→%2").arg(a.zoom, 0, 'f', 3).arg(b.zoom, 0, 'f', 3);
    else if (a.scroll != b.scroll)
        r << QStringLiteral("scrolled");
    if (a.selection != b.selection)
        r << QStringLiteral("selection %1→%2").arg(listOrNone(a.selection), listOrNone(b.selection));
    if (a.previewing != b.previewing)
        r << (b.previewing ? QStringLiteral("print preview shown") : QStringLiteral("print preview left"));
    if (a.editing != b.editing)
        r << (b.editing ? QStringLiteral("text editing began") : QStringLiteral("text editing ended"));
    if (a.tool != b.tool)
        r << QStringLiteral("tool %1→%2").arg(a.tool, b.tool);
    if (a.clipboard != b.clipboard)
        r << QStringLiteral("clipboard %1").arg(b.clipboard);
    if (a.panels != b.panels)
        r << QStringLiteral("panels and bars now %1").arg(b.panels);
    if (a.pixels != b.pixels && !(STILL.contains(a.pixels) && STILL.contains(b.pixels)))
        r << QStringLiteral("the page looks different");
    return r;
}

/** Changes that mean the fixture is no longer the fixture, so the next command
 *  would be pressed in a different state from the one the row says. */
bool disturbed(const Probe &a, const Probe &b)
{
    return a.previewing != b.previewing || a.pub != b.pub || a.doc != b.doc || a.pages != b.pages || a.page != b.page
           || qAbs(a.zoom - b.zoom) > 1e-6 || a.scroll != b.scroll;
}

// --- the fixture and the states ---------------------------------------------

struct Fixture
{
    QString shape, art, frame, picture, table, groupA, groupB;
} FX;

QString smartShape(const QString &id, const QRectF &box, const QColor &colour)
{
    Doc::PageObject o;
    o.type = Doc::ObjectType::SmartShape;
    o.shapeId = id;
    o.shapeParameters = Doc::Shapes::defaults(id);
    o.box = box;
    o.fill = Ink::Fill::solidRgb(colour);
    return W->publication()->addObject(o);
}

QString withText(const QString &id, const QString &words)
{
    Doc::Publication *p = W->publication();
    const Doc::PageObject *o = p->object(id);
    if (!o || o->storyId.isEmpty())
        return id;
    Text::Story story = *p->story(o->storyId);
    story.insert(story.begin(), words);
    p->setStory(story);
    return id;
}

/** One A4 page with one of everything a state needs, laid out so the lower
 *  third of the page is empty for the tools to draw on, and a second page so
 *  the page commands have somewhere to go. Written to disk and read back, so
 *  that every reset is the same file. */
bool buildFixture()
{
    Doc::Publication *p = W->publication();
    const QString png = OUT + QStringLiteral("/sandbox/fixture.png");
    {
        QImage image(320, 240, QImage::Format_RGB32);
        QPainter g(&image);
        QLinearGradient grad(0, 0, 320, 240);
        grad.setColorAt(0, QColor(QStringLiteral("#2a6fdb")));
        grad.setColorAt(1, QColor(QStringLiteral("#f2b134")));
        g.fillRect(image.rect(), grad);
        g.end();
        image.save(png);
    }
    FX.shape = smartShape(QStringLiteral("rectangle"), QRectF(60, 60, 160, 100), QColor("#e4edfb"));
    FX.art = withText(p->addTextFrame(QRectF(60, 200, 280, 80), Doc::ObjectType::ArtisticText),
                      QStringLiteral("Claims"));
    FX.frame = withText(p->addTextFrame(QRectF(60, 320, 220, 140)),
                        QStringLiteral("A text frame for the claims sweep, with enough words "
                                       "in it to wrap onto a second line."));
    QString error;
    FX.picture = p->placePicture(QRectF(360, 60, 180, 135), png, true, &error);
    FX.table = p->addTable(QRectF(300, 320, 240, 120), 3, 3);
    FX.groupA = smartShape(QStringLiteral("ellipse"), QRectF(360, 480, 80, 80), QColor("#fbe4e4"));
    FX.groupB = smartShape(QStringLiteral("ellipse"), QRectF(460, 500, 60, 70), QColor("#e4fbe8"));
    p->groupObjects({FX.groupA, FX.groupB});
    p->addPage();
    p->setCurrentPageIndex(0);
    for (const QString &id : {FX.shape, FX.art, FX.frame, FX.picture, FX.table, FX.groupA})
        if (id.isEmpty()) {
            log(QStringLiteral("fixture: an object was not made (%1)").arg(error));
            return false;
        }
    FIXTURE = OUT + QStringLiteral("/sandbox/fixture.pagc");
    QString err;
    if (!Doc::PagcFile::write(FIXTURE, p, &err)) {
        log(QStringLiteral("fixture: could not write %1: %2").arg(FIXTURE, err));
        return false;
    }
    return true;
}

Probe BASE; // the view a reset returns to

void reload()
{
    // Out of Print/PDF Preview first: the preview keeps the publication it was
    // shown and openFile() deletes that one (JAN-1033 found this crash).
    if (auto *pv = W->findChild<PrintPreview *>(); pv && pv->isVisible()) {
        emit pv->closed();
        wait(50);
    }
    if (W->canvas()->isEditingText())
        W->canvas()->endTextEdit();
    W->publication()->setModified(false);
    if (!W->openFile(FIXTURE))
        log(QStringLiteral("reload: openFile refused %1").arg(FIXTURE));
    wait(300);
    W->publication()->setCurrentPageIndex(0);
    if (auto *a = W->action(QStringLiteral("view.fit-page")))
        a->trigger();
    wait(150);
}

void enterState(const QString &state)
{
    CanvasView *c = W->canvas();
    if (c->isEditingText())
        c->endTextEdit();
    c->clearCellSelection();
    W->setTool(QStringLiteral("pointer"));
    if (state == QLatin1String("nothing"))
        c->clearSelection();
    else if (state == QLatin1String("shape"))
        c->setSelection({FX.shape});
    else if (state == QLatin1String("artistic-text"))
        c->setSelection({FX.art});
    else if (state == QLatin1String("picture"))
        c->setSelection({FX.picture});
    else if (state == QLatin1String("table"))
        c->setSelection({FX.table});
    else if (state == QLatin1String("table-cells")) {
        c->setSelection({FX.table});
        c->setCellSelection(0, 0);
    } else if (state == QLatin1String("group"))
        c->setSelection({FX.groupA, FX.groupB});
    else if (state == QLatin1String("text-editing")) {
        c->setSelection({FX.frame});
        c->beginTextEdit(FX.frame);
        if (TextEditor *t = c->textEditor())
            t->selectAll();
    }
    // Something to paste, and something for Copy and Cut to visibly replace.
    QGuiApplication::clipboard()->setText(QStringLiteral("claimsweep clipboard"));
    wait(60);
}

/** Back to the fixture in @a state, reading the file again only when the last
 *  command changed something a selection cannot put back. */
void reset(const QString &state, const Probe &before, const Probe &after)
{
    if (disturbed(before, after) || W->publication()->object(FX.shape) == nullptr)
        reload();
    enterState(state);
}

// --- one press --------------------------------------------------------------

struct Pressed
{
    QStringList what;
    QString verdict;
    qint64 ms = 0;
    Probe before, after;
};

/** Press @a press under the dismisser, and say what moved. The verdict is one
 *  word for the summary table; `what` has the detail. */
Pressed measure(const QString &label, const std::function<void()> &press, int settleMs)
{
    Pressed r;
    setLabel(label);
    SEEN.clear();
    URLS.clear();
    r.before = probe();
    QElapsedTimer clock;
    clock.start();
    arm();
    press();
    wait(settleMs);
    disarm();
    r.ms = clock.elapsed();
    QStringList windows;
    for (auto *t : QApplication::topLevelWidgets()) {
        if (t->isVisible() && !r.before.windows.contains(t) && t != W) {
            windows << QStringLiteral("window %1").arg(describe(t));
            if (SHOT_DIALOGS)
                shot(label + QStringLiteral("__window"), t);
            t->close();
        }
    }
    wait(30);
    r.after = probe();
    const QStringList moved = changes(r.before, r.after);
    QStringList urls;
    for (const QString &u : URLS)
        urls << QStringLiteral("asked to open %1").arg(u);
    const QString hint = r.after.hint != r.before.hint ? QStringLiteral("hint: ") + r.after.hint : QString();

    r.what << SEEN << windows << urls << moved;
    if (!hint.isEmpty())
        r.what << hint;
    if (!SEEN.isEmpty() || !windows.isEmpty())
        r.verdict = QStringLiteral("opens");
    else if (!urls.isEmpty())
        r.verdict = QStringLiteral("hands off");
    else if (!moved.isEmpty())
        r.verdict = QStringLiteral("changes");
    else if (!hint.isEmpty())
        r.verdict = QStringLiteral("says");
    else {
        r.verdict = QStringLiteral("nothing");
        r.what << QStringLiteral("nothing measurable moved");
    }
    if (SHOT_ALL || (SHOT_DIALOGS && disturbed(r.before, r.after)))
        shot(label + QStringLiteral("__after"));
    return r;
}

// --- resumable rows ---------------------------------------------------------

QHash<QString, QString> readMarks(const QString &file)
{
    QHash<QString, QString> out;
    QFile f(file);
    if (f.open(QIODevice::ReadOnly))
        for (const QByteArray &line : f.readAll().split('\n')) {
            const int tab = line.indexOf('\t');
            if (tab > 0)
                out.insert(QString::fromUtf8(line.left(tab)), QString::fromUtf8(line.mid(tab + 1)));
        }
    return out;
}

struct Rows
{
    QString path;
    QSet<QString> done;
    explicit Rows(const QString &name) : path(OUT + QLatin1Char('/') + name)
    {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly))
            for (const QByteArray &line : f.readAll().split('\n'))
                if (!line.trimmed().isEmpty())
                    done.insert(QJsonDocument::fromJson(line).object().value("key").toString());
    }
    void add(QJsonObject row)
    {
        QFile f(path);
        if (f.open(QIODevice::WriteOnly | QIODevice::Append))
            f.write(QJsonDocument(row).toJson(QJsonDocument::Compact) + '\n');
        done.insert(row.value("key").toString());
    }
    /** A label the last run died on: written down as hung or crashed, so the
     *  run that follows steps past it rather than into it again. */
    bool settle(const QString &key, QJsonObject row)
    {
        if (done.contains(key))
            return true;
        static const QHash<QString, QString> hung = readMarks(QString::fromLocal8Bit(g_hangFile));
        static const QHash<QString, QString> crashed = readMarks(QString::fromLocal8Bit(g_crashFile));
        QString verdict;
        if (hung.contains(key))
            verdict = QStringLiteral("hangs");
        else if (crashed.contains(key))
            verdict = QStringLiteral("crashes");
        else
            return false;
        row["key"] = key;
        row["verdict"] = verdict;
        row["result"] = verdict == QLatin1String("hangs")
                            ? QStringLiteral("did not return within %1 s").arg(g_hangSeconds)
                            : QStringLiteral("the program died: %1").arg(crashed.value(key));
        add(row);
        log(key + QStringLiteral(" -> ") + verdict + QStringLiteral(" (from the last run)"));
        return true;
    }
};

QJsonObject rowOf(const Pressed &p)
{
    QJsonObject r;
    r["verdict"] = p.verdict;
    r["result"] = p.what.join(QStringLiteral("; "));
    r["ms"] = p.ms;
    r["zoom"] = QJsonArray{p.before.zoom, p.after.zoom};
    r["selection"] = QJsonArray{listOrNone(p.before.selection), listOrNone(p.after.selection)};
    r["clipboard"] = QJsonArray{p.before.clipboard, p.after.clipboard};
    return r;
}

// --- the menus --------------------------------------------------------------

/** Every leaf of the menu bar by its path. Menus are told they are about to
 *  show first, so the ones that fill themselves then (Window, Open Recent)
 *  have their items — which is also what makes every QAction from an earlier
 *  call stale, and why nothing here keeps one. */
QList<QPair<QString, QAction *>> menuLeaves(const QString &stopAt = {})
{
    QList<QPair<QString, QAction *>> out;
    bool found = false;
    std::function<void(QMenu *, const QString &)> walk = [&](QMenu *m, const QString &pre) {
        emit m->aboutToShow();
        for (QAction *a : m->actions()) {
            if (found)
                return;
            if (a->isSeparator() || !a->isVisible())
                continue;
            const QString path = pre + QStringLiteral(" ▸ ")
                                 + a->text().remove(QLatin1Char('&')).split(QLatin1Char('\t')).first();
            if (a->menu()) {
                walk(a->menu(), path);
            } else {
                out.append({path, a});
                found = path == stopAt;
            }
        }
    };
    for (QAction *a : W->menuBar()->actions())
        if (!found && a->menu() && a->isVisible())
            walk(a->menu(), a->text().remove(QLatin1Char('&')));
    return out;
}

/** The item at @a path, found by a walk that stops there: telling a later
 *  menu it is about to show can rebuild an earlier one, so the walk must not
 *  go past the item it is about to hand back. */
QAction *leaf(const QString &path)
{
    const auto leaves = menuLeaves(path);
    return !leaves.isEmpty() && leaves.last().first == path ? leaves.last().second : nullptr;
}

QString idOf(QAction *a)
{
    for (const QString &i : W->actionIds())
        if (W->action(i) == a)
            return i;
    return {};
}

void sweepMenus(const QString &state)
{
    Rows rows(QStringLiteral("menus-%1.jsonl").arg(state));
    SHOTDIR = OUT + QStringLiteral("/shots/menus/") + state;
    QDir().mkpath(SHOTDIR);
    reload();
    enterState(state);
    learnStill();
    QStringList order;
    for (const auto &l : menuLeaves())
        order << l.first;
    order.removeDuplicates();
    log(QStringLiteral("## menus in state %1: %2 items").arg(state).arg(order.size()));
    for (const QString &path : order) {
        const QString key = state + QStringLiteral(" | ") + path;
        QJsonObject row{{"state", state}, {"menu", path}};
        if (rows.settle(key, row))
            continue;
        row["key"] = key;
        QAction *a = leaf(path);
        if (!a) {
            row["verdict"] = "vanished";
            row["result"] = "the item was not in the menu when its turn came";
            rows.add(row);
            continue;
        }
        const QString id = idOf(a);
        row["id"] = id;
        row["enabled"] = a->isEnabled();
        if (!id.isEmpty())
            row["implemented"] = W->isImplemented(id);
        if (id.isEmpty() || leavesTheSandbox(id)) {
            row["verdict"] = "skipped";
            row["result"] = id.isEmpty() ? "a generated item with no command id"
                                         : "not pressed: closes the window, goes online or starts another application";
        } else if (!a->isEnabled()) {
            row["verdict"] = "disabled";
            row["result"] = "greyed out in this state";
        } else {
            QPointer<QAction> guard(a);
            const bool checkable = a->isCheckable();
            const bool was = a->isChecked();
            const Pressed p = measure(QStringLiteral("%1 | %2").arg(state, path),
                                      [guard] { if (guard) guard->trigger(); }, 450);
            QJsonObject full = rowOf(p);
            for (auto it = full.begin(); it != full.end(); ++it)
                row[it.key()] = it.value();
            if (checkable && guard) {
                row["toggled"] = QJsonArray{was, guard->isChecked()};
                if (p.verdict == QLatin1String("nothing") && guard->isChecked() != was) {
                    row["verdict"] = "toggles only";
                    row["result"] = QStringLiteral("its tick went %1; nothing else measurable moved")
                                        .arg(guard->isChecked() ? "on" : "off");
                }
                if (guard->isChecked() != was) {
                    // Put a view toggle back, so it does not colour every row after it.
                    setLabel(key + QStringLiteral(" (toggling back)"));
                    arm();
                    guard->trigger();
                    wait(150);
                    disarm();
                }
            }
            reset(state, p.before, probe());
        }
        log(key + QStringLiteral(" [") + id + QStringLiteral("] -> ")
            + row.value("verdict").toString() + QStringLiteral(": ") + row.value("result").toString());
        rows.add(row);
        enterState(state);
    }
}

// --- How To -----------------------------------------------------------------

QAbstractButton *doItButton(QWidget *root)
{
    for (auto *b : root->findChildren<QAbstractButton *>())
        if (b->isVisible() && b->text().remove(QLatin1Char('&')) == QLatin1String("Do It"))
            return b;
    return nullptr;
}

void sweepHowTo(const QString &state)
{
    Rows rows(QStringLiteral("howto-%1.jsonl").arg(state));
    SHOTDIR = OUT + QStringLiteral("/shots/howto/") + state;
    QDir().mkpath(SHOTDIR);
    reload();
    enterState(state);
    learnStill();
    auto *panel = W->findChild<HowToPanel *>();
    log(QStringLiteral("## How To in state %1").arg(state));
    for (const Asset::HowToTopic &t : Asset::howToTopics()) {
        const QString key = state + QStringLiteral(" | ") + t.id;
        QJsonObject row{{"state", state}, {"topic", t.id}, {"title", t.title}, {"action", t.action}};
        if (rows.settle(key, row))
            continue;
        row["key"] = key;
        W->showHowTo(t.id);
        wait(150);
        QAbstractButton *doIt = panel ? doItButton(panel) : nullptr;
        if (t.action.isEmpty()) {
            row["verdict"] = "read only";
            row["result"] = "the topic has no Do It";
        } else if (!doIt) {
            row["verdict"] = "missing";
            row["result"] = "the topic names an action and there is no Do It button";
        } else if (!doIt->isEnabled()) {
            row["verdict"] = "disabled";
            row["result"] = "Do It is greyed out in this state";
        } else if (leavesTheSandbox(t.action)) {
            row["verdict"] = "skipped";
            row["result"] = "not pressed: closes the window, goes online or starts another application";
        } else {
            QPointer<QAbstractButton> guard(doIt);
            const Pressed p = measure(key, [guard] { if (guard) click(guard, guard->rect().center()); }, 600);
            QJsonObject full = rowOf(p);
            for (auto it = full.begin(); it != full.end(); ++it)
                row[it.key()] = it.value();
            reset(state, p.before, probe());
        }
        log(key + QStringLiteral(" [") + t.action + QStringLiteral("] -> ")
            + row.value("verdict").toString() + QStringLiteral(": ") + row.value("result").toString());
        rows.add(row);
        enterState(state);
    }
}

// --- the rail ---------------------------------------------------------------

void sweepTools()
{
    Rows rows(QStringLiteral("tools.jsonl"));
    SHOTDIR = OUT + QStringLiteral("/shots/tools");
    QDir().mkpath(SHOTDIR);
    // The tools that act on an object are given the rectangle and dragged
    // across it; the rest click and drag on the empty lower third of page 1.
    static const QStringList onObject = {"square-crop", "irregular-crop", "fill", "transparency",
                                         "shadow", "mesh-warp", "connector", "hyperlink"};
    QStringList ids;
    for (auto *b : W->findChildren<QAbstractButton *>())
        if (b->objectName().startsWith(QLatin1String("tool:")))
            ids << b->objectName().mid(5);
    ids.removeDuplicates();
    log(QStringLiteral("## tools: %1 rail buttons").arg(ids.size()));
    for (const QString &id : ids) {
        const QString key = QStringLiteral("tool | ") + id;
        QJsonObject row{{"tool", id}};
        if (rows.settle(key, row))
            continue;
        row["key"] = key;
        reload();
        const bool object = onObject.contains(id) || id == QLatin1String("square-crop");
        enterState(object ? (id.contains(QLatin1String("crop")) ? QStringLiteral("picture")
                                                                 : QStringLiteral("shape"))
                          : QStringLiteral("nothing"));
        learnStill();
        QAbstractButton *btn = nullptr;
        for (auto *b : W->findChildren<QAbstractButton *>())
            if (b->objectName() == QLatin1String("tool:") + id && b->isVisible())
                btn = b;
        if (btn)
            click(btn, btn->rect().center());
        else
            W->setTool(id);
        wait(150);
        row["active"] = W->activeTool();
        QPointF a = onPage(80, 640), b = onPage(260, 760);
        if (object) {
            a = id.contains(QLatin1String("crop")) ? onPage(380, 80) : onPage(70, 110);
            b = id.contains(QLatin1String("crop")) ? onPage(500, 170) : onPage(210, 110);
        }
        QWidget *vp = W->canvas()->viewport();
        const Pressed c = measure(key + QStringLiteral(" click"), [&] { click(vp, a); }, 400);
        const Pressed d = measure(key + QStringLiteral(" drag"), [&] { drag(vp, a, b); }, 500);
        shot(QStringLiteral("tool-") + id);
        row["click"] = c.verdict + QStringLiteral(": ") + c.what.join(QStringLiteral("; "));
        row["drag"] = d.verdict + QStringLiteral(": ") + d.what.join(QStringLiteral("; "));
        row["verdict"] = c.verdict == QLatin1String("nothing") ? d.verdict : c.verdict;
        log(key + QStringLiteral(" (active ") + row.value("active").toString() + QStringLiteral(") click: ")
            + row.value("click").toString() + QStringLiteral(" | drag: ") + row.value("drag").toString());
        rows.add(row);
    }
}

// --- the summary ------------------------------------------------------------

QList<QJsonObject> readRows(const QString &name)
{
    QList<QJsonObject> out;
    QFile f(OUT + QLatin1Char('/') + name);
    if (f.open(QIODevice::ReadOnly))
        for (const QByteArray &line : f.readAll().split('\n'))
            if (!line.trimmed().isEmpty())
                out << QJsonDocument::fromJson(line).object();
    return out;
}

QString cell(QString s)
{
    return s.replace(QLatin1Char('|'), QStringLiteral("\\|")).replace(QLatin1Char('\n'), QLatin1Char(' '));
}

/** One table, a row per command and a column per state, then the counts. */
void matrix(QTextStream &md, const QString &prefix, const QString &field, const QStringList &states)
{
    QStringList order;
    QHash<QString, QHash<QString, QString>> verdict;
    QHash<QString, QHash<QString, int>> counts;
    for (const QString &s : states)
        for (const QJsonObject &r : readRows(prefix + s + QStringLiteral(".jsonl"))) {
            const QString k = r.value(field).toString();
            if (!verdict.contains(k))
                order << k;
            verdict[k][s] = r.value("verdict").toString();
            ++counts[s][r.value("verdict").toString()];
        }
    if (order.isEmpty())
        return;
    QStringList all;
    for (const QString &s : states)
        for (auto it = counts[s].begin(); it != counts[s].end(); ++it)
            if (!all.contains(it.key()))
                all << it.key();
    all.sort();
    md << "| verdict | " << states.join(" | ") << " |\n|---|" << QString("---|").repeated(states.size()) << "\n";
    for (const QString &v : all) {
        md << "| " << v;
        for (const QString &s : states)
            md << " | " << counts[s].value(v);
        md << " |\n";
    }
    md << "\n| " << field << " | " << states.join(" | ") << " |\n|---|"
       << QString("---|").repeated(states.size()) << "\n";
    for (const QString &k : order) {
        md << "| " << cell(k);
        for (const QString &s : states)
            md << " | " << verdict[k].value(s, QStringLiteral("—"));
        md << " |\n";
    }
    md << "\n";
}

void writeSummary(const QStringList &states)
{
    QFile f(OUT + QStringLiteral("/summary.md"));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    QTextStream md(&f);
    md << "# claimsweep\n\n"
          "Verdicts: **opens** a dialog, window, popup or the Startup Assistant (closed again "
          "by the sweep); **hands off** to another program through xdg-open; **changes** the "
          "document, zoom, scroll, page, selection, text editing, tool, clipboard, Studio, "
          "bars or the pixels of the page; **says** something on the hint bar and nothing "
          "else; **toggles only** flips its tick and nothing else measurable moved; "
          "**nothing** measurable moved; **disabled** greyed out; "
          "**skipped** not pressed (closes the window, goes online or starts another "
          "application); **hangs** / **crashes** the program. The detail of each is in the "
          ".jsonl beside this file.\n\n";
    md << "## Menus\n\n";
    matrix(md, QStringLiteral("menus-"), QStringLiteral("menu"), states);
    md << "## How To\n\n";
    matrix(md, QStringLiteral("howto-"), QStringLiteral("topic"), states);
    const QList<QJsonObject> tools = readRows(QStringLiteral("tools.jsonl"));
    if (!tools.isEmpty()) {
        md << "## Tools\n\n| tool | active | click | drag |\n|---|---|---|---|\n";
        for (const QJsonObject &r : tools)
            md << "| " << r.value("tool").toString() << " | " << r.value("active").toString()
               << " | " << cell(r.value("click").toString()) << " | "
               << cell(r.value("drag").toString()) << " |\n";
    }
}

// --- the sandbox ------------------------------------------------------------

/** Its own home and XDG folders, no session bus, the offscreen platform unless
 *  one is asked for, and an `xdg-open` that writes down what it was handed. */
void enterSandbox()
{
    const QString box = OUT + QStringLiteral("/sandbox");
    for (const char *d : {"home", "config", "data", "cache", "run", "bin"})
        QDir().mkpath(box + QLatin1Char('/') + QLatin1String(d));
    QFile::setPermissions(box + QStringLiteral("/run"),
                          QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const QString opener = box + QStringLiteral("/bin/xdg-open");
    QFile o(opener);
    if (o.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        o.write("#!/bin/sh\nprintf '%s\\n' \"$*\" >> \"" + (box + QStringLiteral("/opened.txt")).toUtf8()
                + "\"\n");
        o.close();
        o.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    qputenv("HOME", (box + QStringLiteral("/home")).toLocal8Bit());
    qputenv("XDG_CONFIG_HOME", (box + QStringLiteral("/config")).toLocal8Bit());
    qputenv("XDG_DATA_HOME", (box + QStringLiteral("/data")).toLocal8Bit());
    qputenv("XDG_CACHE_HOME", (box + QStringLiteral("/cache")).toLocal8Bit());
    qputenv("XDG_RUNTIME_DIR", (box + QStringLiteral("/run")).toLocal8Bit());
    qputenv("PATH", (box + QStringLiteral("/bin:/usr/bin")).toLocal8Bit());
    qunsetenv("DBUS_SESSION_BUS_ADDRESS");
    qunsetenv("WAYLAND_DISPLAY");
    qunsetenv("DISPLAY");
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
}

QString argAfter(const QStringList &args, const QString &flag, const QString &fallback)
{
    const int i = args.indexOf(flag);
    return i >= 0 && i + 1 < args.size() ? args.at(i + 1) : fallback;
}

} // namespace

int main(int argc, char *argv[])
{
    // The arguments before QApplication, because the sandbox has to be in the
    // environment before Qt reads it.
    QStringList args;
    for (int i = 0; i < argc; ++i)
        args << QString::fromLocal8Bit(argv[i]);
    if (args.size() < 2 || args.at(1).startsWith(QLatin1Char('-'))) {
        fprintf(stderr,
                "usage: claimsweep <out-dir> [--sweeps menus,howto,tools] [--states %s]\n"
                "                  [--shots none|dialogs|all] [--hang <seconds>] [--resume]\n",
                qPrintable(kStates.join(QLatin1Char(','))));
        return 64;
    }
    OUT = QDir(args.at(1)).absolutePath();
    const bool resume = args.contains(QStringLiteral("--resume"));
    if (!resume && QDir(OUT).exists() && !QDir(OUT).isEmpty()) {
        fprintf(stderr, "claimsweep: %s is not empty; pass --resume to carry on in it\n", qPrintable(OUT));
        return 64;
    }
    const QStringList sweeps = argAfter(args, QStringLiteral("--sweeps"), QStringLiteral("menus,howto,tools"))
                                   .split(QLatin1Char(','), Qt::SkipEmptyParts);
    const QStringList states = argAfter(args, QStringLiteral("--states"), kStates.join(QLatin1Char(',')))
                                   .split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &s : states)
        if (!kStates.contains(s)) {
            fprintf(stderr, "claimsweep: no state called %s\n", qPrintable(s));
            return 64;
        }
    const QString shots = argAfter(args, QStringLiteral("--shots"), QStringLiteral("dialogs"));
    SHOT_DIALOGS = shots != QLatin1String("none");
    SHOT_ALL = shots == QLatin1String("all");
    g_hangSeconds = qMax(5, argAfter(args, QStringLiteral("--hang"), QStringLiteral("90")).toInt());

    QDir().mkpath(OUT);
    enterSandbox();

    // Restarting is this program again with --resume, at most a dozen times, so
    // a command that always hangs cannot loop for ever.
    const int restarts = qEnvironmentVariableIntValue("CLAIMSWEEP_RESTARTS");
    qputenv("CLAIMSWEEP_RESTARTS", QByteArray::number(restarts + 1));
    for (int i = 0; i < argc; ++i)
        g_restartArgs.emplace_back(argv[i]);
    if (!resume)
        g_restartArgs.emplace_back("--resume");
    g_argv = argv;
    std::strncpy(g_hangFile, qPrintable(OUT + QStringLiteral("/hung.txt")), sizeof g_hangFile - 1);
    std::strncpy(g_crashFile, qPrintable(OUT + QStringLiteral("/crashed.txt")), sizeof g_crashFile - 1);
    if (restarts < 12) {
        // A restart is an execv from inside the handler, and the new image
        // inherits the signal mask — with the signal being handled still
        // blocked, the next crash would kill it outright. So: not deferred,
        // and unblocked again here.
        struct sigaction sa = {};
        sa.sa_handler = onCrash;
        sa.sa_flags = SA_NODEFER | SA_RESETHAND;
        sigaction(SIGSEGV, &sa, nullptr);
        sigaction(SIGABRT, &sa, nullptr);
        sigset_t set;
        sigemptyset(&set);
        sigaddset(&set, SIGSEGV);
        sigaddset(&set, SIGABRT);
        sigprocmask(SIG_UNBLOCK, &set, nullptr);
        std::thread(watchdog).detach();
    }

    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner"));
    QFile logf(OUT + QStringLiteral("/claimsweep.log"));
    (void)logf.open(QIODevice::WriteOnly | QIODevice::Append);
    LOGFILE = &logf;
    log(QStringLiteral("# claimsweep %1, run %2").arg(args.mid(1).join(QLatin1Char(' '))).arg(restarts + 1));

    QString error;
    if (!Tokens::load(&error) || !UiSpec::load(&error) || !Hints::load(&error)) {
        log(QStringLiteral("incomplete build: ") + error);
        fprintf(stderr, "claimsweep: incomplete build: %s\n", qPrintable(error));
        return 2;
    }
    App::Fonts::loadBundled();
    ModernStyle::install();
    app.setStyleSheet(Tokens::stylesheet());
    DesktopTheme::install();

    QTimer dismisser;
    QObject::connect(&dismisser, &QTimer::timeout, &dismissTick);
    dismisser.start(150);

    W = new MainWindow();
    W->urlOpener = [](const QString &url) {
        URLS << url;
        return true;
    };
    W->resize(1600, 1000);
    W->show();
    wait(1200);

    if (!buildFixture())
        return 3;
    reload();
    BASE = probe();

    // The window may have opened the Startup Assistant on launch; anything the
    // dismisser closed before the first command is not that command's.
    SEEN.clear();
    if (sweeps.contains(QStringLiteral("tools")))
        sweepTools();
    for (const QString &s : states) {
        if (sweeps.contains(QStringLiteral("howto")))
            sweepHowTo(s);
        if (sweeps.contains(QStringLiteral("menus")))
            sweepMenus(s);
    }
    disarm();
    writeSummary(states);
    log(QStringLiteral("## done"));
    fprintf(stdout, "claimsweep: done; %s/summary.md\n", qPrintable(OUT));
    fflush(stdout); // std::_Exit below does not flush
    W->publication()->setModified(false);
    std::_Exit(0);
}
