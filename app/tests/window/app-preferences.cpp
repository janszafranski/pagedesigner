// preferences, layouts, shortcuts and the look
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"
#include "../TestEnvironment.h"
#include "ui/GuideWindow.h"
#include "ui/OutputDialogs.h"
#include "app/Versions.h"

#include <QDirIterator>
#include <QListWidget>
#include <QScopeGuard>

#include <algorithm>

#include <QPrintDialog>
#include <QPrinter>
#include <QTextBrowser>

// the flat style, and the scroll bar it draws
class FlatStyleRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theFlatStyleDrawsTheGlyphsAStylesheetCannotReach();
    void aScrollBarIsALineUntilItIsPointedAt();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(FlatStyleRow, "app-preferences/FlatStyleRow", 1810, 2);

void FlatStyleRow::theFlatStyleDrawsTheGlyphsAStylesheetCannotReach()
{
    // app.qss owns the box; it cannot own the tick inside it. The style is
    // exercised directly rather than installed, because installing a different
    // style half way through this suite would change the metrics every later
    // test measures.
    ModernStyle style;
    QCOMPARE(style.pixelMetric(QStyle::PM_IndicatorWidth, nullptr, nullptr),
             Tokens::px(QStringLiteral("indicator")));
    QCOMPARE(style.pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, nullptr),
             Tokens::px(QStringLiteral("scrollbar")));

    const auto paint = [&style](QStyle::State state) {
        QImage canvas(32, 32, QImage::Format_ARGB32);
        canvas.fill(Qt::transparent);
        QStyleOptionButton opt;
        opt.rect = QRect(0, 0, 32, 32);
        opt.state = state;
        QPainter p(&canvas);
        style.drawPrimitive(QStyle::PE_IndicatorCheckBox, &opt, &p, nullptr);
        p.end();
        return canvas;
    };

    const auto count = [](const QImage &image, const QColor &colour) {
        int n = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                if (image.pixelColor(x, y).rgb() == colour.rgb())
                    ++n;
        return n;
    };

    const QColor accent = Tokens::colour(QStringLiteral("accent"));

    const QImage on = paint(QStyle::State_Enabled | QStyle::State_On);
    const QImage off = paint(QStyle::State_Enabled);
    const QImage partial = paint(QStyle::State_Enabled | QStyle::State_NoChange);

    // On is an accent-filled box; off is the field tone. If the platform style
    // were painting this, the box would be its own grey and no accent would
    // appear at all — which is the whole thing this test is here to catch.
    QVERIFY(count(on, accent) > 0);
    QCOMPARE(count(off, accent), 0);
    QVERIFY(count(off, Tokens::colour(QStringLiteral("surface-field"))) > 0);

    // And the box has a tick in it. Counting the tick's colour would not say
    // so: in the light theme `--text-on-accent` and `--surface-field` are both
    // #ffffff, so an *empty* box scores full marks for whiteness.
    //
    // What separates a ticked box from an unticked one without reference to
    // any particular tone is that something is drawn *inside* it. So look only
    // at the box's interior, clear of its rounded border, and ask how many
    // tones are in there.
    const auto interior = [](const QImage &image) {
        // glyphBox() centres the 14px indicator in the 32px rect, so the box
        // is (8.5, 8.5, 13, 13); this is well inside it.
        return image.copy(11, 11, 9, 9);
    };
    const auto tones = [](const QImage &image) {
        QSet<QRgb> seen;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                seen.insert(image.pixelColor(x, y).rgb());
        return seen;
    };

    // Ticked: accent fill *and* something over it. An accent box with nothing
    // drawn in it would be one tone, and would be a swatch rather than a tick.
    const QSet<QRgb> inked = tones(interior(on));
    QVERIFY(inked.contains(accent.rgb()));
    QVERIFY(inked.size() > 1);

    // Unticked: one flat tone, the field. Nothing is drawn inside an empty
    // box — and if the platform style were painting it, its bevel would be in
    // here as a second tone.
    QCOMPARE(tones(interior(off)), QSet<QRgb>{off.pixelColor(12, 12).rgb()});
    QCOMPARE(off.pixelColor(12, 12), Tokens::colour(QStringLiteral("surface-field")));

    // Partially checked is a bar, not a half-drawn tick — a different glyph,
    // so a different picture.
    QVERIFY(partial != on);
    QVERIFY(partial != off);
}

// JAN-351, and in pixels, because "too wide" was a measurement and not a taste.
// Three things have to hold at once, and the stylesheet can satisfy any two of
// them while breaking the third:
//
//   * the bar reserves `--scrollbar` in both states, so growing the thumb under
//     the pointer cannot reflow the view being scrolled;
//   * at rest the thumb is that less twice `--scrollbar-inset` — a 4px line —
//     and nothing at all is painted in the strip either side of it, which is
//     where this application's `--surface-sunken` track used to be;
//   * the pointer anywhere over the bar fills the full width, including over a
//     part of the bar the thumb is nowhere near. That last clause is the whole
//     reason the inset is the bar's padding rather than the thumb's margin:
//     `QScrollBar:hover::handle` is not a selector Qt honours, and
//     `QScrollBar::handle:hover` wants the pointer inside a 4px rect.
//
// The hover is sent rather than pointed. WA_UnderMouse plus a QHoverEvent is
// what a real pointer over the bar leaves behind, and it is the only form of it
// a headless run has.
void FlatStyleRow::aScrollBarIsALineUntilItIsPointedAt()
{
    QString error;
    const QString qss = Tokens::stylesheet(&error);
    QVERIFY2(!qss.isEmpty(), qPrintable(error));

    const int extent = Tokens::px(QStringLiteral("scrollbar"));
    const int inset = Tokens::px(QStringLiteral("scrollbar-inset"));
    const int atRest = extent - 2 * inset;
    QCOMPARE(atRest, 4);

    // What is behind the bar is the scroll area itself, which app.qss paints
    // @surface-panel. "The track is not drawn" and "the gutter is the panel it
    // runs down" are the same statement, so that tone is what the strip either
    // side of the thumb has to measure.
    const QColor behind = Tokens::colour(QStringLiteral("surface-panel"));
    QVERIFY(behind.isValid());
    QVERIFY(behind != Tokens::colour(QStringLiteral("border-strong")));

    QWidget host;
    host.setStyleSheet(qss);                // the sheet main.cpp puts on the app
    host.resize(240, 180);

    auto *area = new QScrollArea(&host);
    area->setFrameShape(QFrame::NoFrame);
    area->setGeometry(10, 10, 220, 160);
    area->setWidget(new QLabel(QStringLiteral("x\n").repeated(200)));
    host.show();
    QVERIFY(QTest::qWaitForWindowExposed(&host));

    QScrollBar *bar = area->verticalScrollBar();
    QVERIFY(bar->isVisible());
    QCOMPARE(bar->width(), extent);

    // The widest run of pixels across the bar that is not the host showing
    // through, and whether the inset strips are clear of all of them.
    const auto thumb = [&](bool *gutterClear) {
        const QImage shot = host.grab().toImage();
        const QPoint at = bar->mapTo(&host, QPoint());
        int widest = 0;
        if (gutterClear)
            *gutterClear = true;
        for (int y = at.y(); y < at.y() + bar->height(); ++y) {
            int run = 0;
            for (int x = at.x(); x < at.x() + bar->width(); ++x) {
                if (shot.pixelColor(x, y) == behind)
                    continue;
                ++run;
                const int into = x - at.x();
                if (gutterClear && (into < inset || into >= extent - inset))
                    *gutterClear = false;
            }
            widest = qMax(widest, run);
        }
        return widest;
    };

    bool gutterClear = false;
    QCOMPARE(thumb(&gutterClear), atRest);
    QVERIFY2(gutterClear, "something is painted in the strip either side of the "
                          "resting line — the track is back");

    // Over the bar near its foot, which is page area and not the thumb: the
    // thumb is at the top, 24px of a 160px bar.
    bar->setAttribute(Qt::WA_UnderMouse, true);
    const QPointF spot(bar->width() / 2.0, bar->height() - 4.0);
    QHoverEvent entered(QEvent::HoverEnter, spot, bar->mapToGlobal(spot), QPointF(-1, -1));
    qApp->sendEvent(bar, &entered);
    QHoverEvent moved(QEvent::HoverMove, spot, bar->mapToGlobal(spot),
                      spot - QPointF(0, 1));
    qApp->sendEvent(bar, &moved);

    QCOMPARE(bar->width(), extent);         // nothing reflowed
    QCOMPARE(thumb(nullptr), extent);
    bar->setAttribute(Qt::WA_UnderMouse, false);
}

// the Help menu
class HelpMenuRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theHelpMenuIsItemForItemTheOneCarriedOver();
    void theGuidesOpenInAWindowThatPrintsZoomsAndFillsTheScreen();
    void theAboutBoxAndTheCoffeeGoThroughTheOpener();
    void nothingElseInTheWindowGoesToQDesktopServices();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(HelpMenuRow, "app-preferences/HelpMenuRow", 1820, 4);

void HelpMenuRow::theHelpMenuIsItemForItemTheOneCarriedOver()
{
    MainWindow w;
    // docs/CARRY-OVER.md §1: "The whole menu carries, item for item, in that
    // order", Buy Me a Coffee last.
    const char *const items[] = {
        "help.welcome-screen",   "help.user-guide",   "help.quick-start-guide",
        "help.how-to-panel",     "help.update-available", "help.check-for-updates",
        "help.settings",         "help.about-just-a-pagedesigner",
        "help.buy-me-a-coffee",
    };
    for (const char *id : items) {
        QAction *action = w.action(QString::fromLatin1(id));
        QVERIFY2(action, id);
        QVERIFY2(w.isImplemented(QString::fromLatin1(id)), id);
    }
    // The coffee link is Jan's own, carried over unchanged.
    QCOMPARE(App::Collection::coffeeUrl(),
             QStringLiteral("https://buymeacoffee.com/IryQXWM5Id"));

    // And the *button* on the tool rail deliberately does not come across
    // (parity L's "Deliberately not carried over").
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail())
        QVERIFY(!slot.id.contains(QStringLiteral("coffee")));

    // F1 is the User Guide, which is the one shortcut in the Help menu.
    QCOMPARE(w.action(QStringLiteral("help.user-guide"))->shortcut(),
             QKeySequence(QStringLiteral("F1")));
}

// All-2 (JAN-976, JAN-980): the guides used to go to QDesktopServices, which
// opens nothing on Jan's desktop. They open in a window of the application's
// own now, with Close, Print…, Full Screen and a zoom, and a key for each.
void HelpMenuRow::theGuidesOpenInAWindowThatPrintsZoomsAndFillsTheScreen()
{
#ifdef Q_OS_WIN
    QSKIP("on Windows QPrintDialog is the system's own print dialog, not a widget this "
          "can find and close (JAN-1145)");
#endif
    using App::Collection::Guide;
    MainWindow w;
    QStringList asked;
    w.urlOpener = [&asked](const QString &url) {
        asked << url;
        return true;
    };
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const auto windowFor = [&w](Guide guide) -> QDialog * {
        for (QDialog *d : w.findChildren<QDialog *>(QStringLiteral("guideWindow"))) {
            if (d->windowTitle() == GuideWindow::title(guide))
                return d;
        }
        return nullptr;
    };

    // Both guides are in the source tree, so a build out of it finds them.
    for (Guide guide : {Guide::UserGuide, Guide::QuickStart})
        QVERIFY2(!App::Collection::guideHtmlPath(guide).isEmpty(),
                 qPrintable(App::Collection::guideTitle(guide)));

    w.action(QStringLiteral("help.quick-start-guide"))->trigger();
    QDialog *quick = windowFor(Guide::QuickStart);
    QVERIFY2(quick, "Help ▸ Quick Start Guide opened no window");
    QVERIFY(!quick->isModal());
    auto *quickView = quick->findChild<QTextBrowser *>(QStringLiteral("guideView"));
    QVERIFY(quickView);
    // Sites-3: the Quick Start carries the keyboard too, out of the same
    // register as the User Guide.
    QVERIFY2(quickView->toPlainText().contains(QStringLiteral("Keyboard shortcuts")),
             "the Quick Start has no shortcuts chapter");
    QVERIFY(quickView->toPlainText().contains(QStringLiteral("Ctrl+W")));
    QVERIFY(asked.isEmpty());
    quick->close();

    w.action(QStringLiteral("help.user-guide"))->trigger();
    QDialog *win = windowFor(Guide::UserGuide);
    QVERIFY2(win, "Help ▸ User Guide opened no window");
    // F1 twice raises the one that is open rather than stacking another.
    w.action(QStringLiteral("help.user-guide"))->trigger();
    QCOMPARE(w.findChildren<QDialog *>(QStringLiteral("guideWindow")).size(), 2);
    // Waited on as QApplication sees it, not as the platform window does:
    // qWaitForWindowActive() returns when the QWindow is active, a turn of the
    // event loop before QApplication::activeWindow() follows — and a window
    // shortcut goes to the window QApplication thinks is active.
    win->activateWindow();
    QTRY_COMPARE(QApplication::activeWindow(), win);

    auto *view = win->findChild<QTextBrowser *>(QStringLiteral("guideView"));
    QVERIFY(view);
    QVERIFY(view->toPlainText().contains(QStringLiteral("PAGEdesigner")));
    for (const char *name : {"guideBack", "guideContents", "guideZoomOut", "guideZoomIn",
                             "guidePrint", "guideFullScreen", "guideClose"})
        QVERIFY2(win->findChild<QPushButton *>(QString::fromLatin1(name)), name);
    auto *readout = win->findChild<QLabel *>(QStringLiteral("guideZoom"));
    QVERIFY(readout);
    QCOMPARE(readout->text(), QStringLiteral("100%"));

    // Zoom makes the page bigger, not just the readout.
    const qreal before = view->document()->size().height();
    QTest::keyClick(win, Qt::Key_Equal, Qt::ControlModifier);
    QCOMPARE(readout->text(), QStringLiteral("125%"));
    QVERIFY2(view->document()->size().height() > before * 1.1,
             qPrintable(QStringLiteral("%1 -> %2").arg(before).arg(
                 view->document()->size().height())));
    QTest::keyClick(win, Qt::Key_Minus, Qt::ControlModifier);
    QTest::keyClick(win, Qt::Key_Minus, Qt::ControlModifier);
    QCOMPARE(readout->text(), QStringLiteral("80%"));
    QTest::keyClick(win, Qt::Key_0, Qt::ControlModifier);
    QCOMPARE(readout->text(), QStringLiteral("100%"));

    // F11 fills the screen; Esc leaves full screen and keeps the guide open.
    QTest::keyClick(win, Qt::Key_F11);
    QVERIFY(QTest::qWaitFor([win] { return win->isFullScreen(); }, 2000));
    QTest::keyClick(win, Qt::Key_Escape);
    QVERIFY(QTest::qWaitFor([win] { return !win->isFullScreen(); }, 2000));
    QVERIFY(win->isVisible());

    // Ctrl+P opens the print dialog, without blocking.
    QTest::keyClick(win, Qt::Key_P, Qt::ControlModifier);
    QPrintDialog *print = nullptr;
    QVERIFY(QTest::qWaitFor([&] {
        print = win->findChild<QPrintDialog *>(QStringLiteral("guidePrintDialog"));
        return print && print->isVisible();
    }, 2000));
    QCOMPARE(print->printer()->docName(), GuideWindow::title(Guide::UserGuide));
    print->reject();
    QCoreApplication::processEvents();

    // Open as PDF goes to the opener — xdg-open in the application — and to
    // the PDF, when there is one.
    if (auto *asPdf = win->findChild<QPushButton *>(QStringLiteral("guideOpenPdf"))) {
        asPdf->click();
        QCOMPARE(asked, QStringList{App::Collection::guidePath(Guide::UserGuide)});
    }

    // Ctrl+W closes the guide and not the publication behind it.
    win->activateWindow();
    QTRY_COMPARE(QApplication::activeWindow(), win);
    QSignalSpy closed(w.action(QStringLiteral("file.close")), &QAction::triggered);
    QTest::keyClick(win, Qt::Key_W, Qt::ControlModifier);
    QVERIFY(QTest::qWaitFor([win] { return !win->isVisible(); }, 2000));
    QCOMPARE(closed.count(), 0);
    QVERIFY(w.isVisible());
}

// All-3: About names the collection's page and the coffee, and both links go
// to the opener rather than to QMessageBox's own handling (QDesktopServices).
// Buy Me a Coffee does too, and a link that does not open says so.
void HelpMenuRow::theAboutBoxAndTheCoffeeGoThroughTheOpener()
{
    MainWindow w;
    QStringList asked;
    bool opens = true;
    w.urlOpener = [&](const QString &url) {
        asked << url;
        return opens;
    };
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    w.action(QStringLiteral("help.buy-me-a-coffee"))->trigger();
    QCOMPARE(asked, QStringList{App::Collection::coffeeUrl()});
    QVERIFY(!w.findChild<QMessageBox *>(QStringLiteral("openUrlFailed")));

    struct
    {
        bool found = false;
        bool external = true;
        QString text;
    } seen;
    QTimer::singleShot(0, &w, [&] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box || box->objectName() != QLatin1String("aboutDialog"))
            return;
        seen.found = true;
        if (auto *label = box->findChild<QLabel *>(QStringLiteral("qt_msgbox_label"))) {
            seen.text = label->text();
            seen.external = label->openExternalLinks();
            Q_EMIT label->linkActivated(App::Collection::onlineGuideUrl());
            Q_EMIT label->linkActivated(App::Collection::coffeeUrl());
        }
        box->reject();
    });
    asked.clear();
    w.action(QStringLiteral("help.about-just-a-pagedesigner"))->trigger();
    QVERIFY2(seen.found, "About did not open");
    QVERIFY(seen.text.contains(App::Collection::onlineGuideUrl()));
    QVERIFY(seen.text.contains(App::Collection::coffeeUrl()));
    QVERIFY2(!seen.external, "About still opens its links with QDesktopServices");
    QCOMPARE(asked,
             (QStringList{App::Collection::onlineGuideUrl(), App::Collection::coffeeUrl()}));

    // Nothing answered: a box with the address in it, not silence.
    opens = false;
    w.action(QStringLiteral("help.buy-me-a-coffee"))->trigger();
    auto *failed = w.findChild<QMessageBox *>(QStringLiteral("openUrlFailed"));
    QVERIFY2(failed, "a link that did not open said nothing");
    QVERIFY(failed->text().contains(App::Collection::coffeeUrl()));
    failed->close();
}

// JAN-984: Check for Updates ▸ Open, Edit in PAINTcanvas's offer of the
// collection's page, Export ▸ Show the Folder and Send by Email's mailto: all
// went to QDesktopServices::openUrl, which returns true and opens nothing on
// Jan's desktop (JAN-196/197). Every one now goes through MainWindow::openUrl.
// The source is read rather than trusted: the only call left is
// App::Collection::openExternal's own last resort, after xdg-open.
void HelpMenuRow::nothingElseInTheWindowGoesToQDesktopServices()
{
    QStringList callers;
    QDirIterator it(QStringLiteral(PAGEDESIGNER_SOURCE_DIR "/app/src"),
                    {QStringLiteral("*.cpp"), QStringLiteral("*.h")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        // Code, not the comments that say why it was taken out.
        const QList<QByteArray> lines = file.readAll().split('\n');
        const bool calls = std::any_of(lines.begin(), lines.end(), [](const QByteArray &l) {
            const QByteArray code = l.trimmed();
            return !code.startsWith("//") && !code.startsWith('*') && !code.startsWith("/*")
                   && code.contains("QDesktopServices::openUrl(");
        });
        if (calls)
            callers << QDir(QStringLiteral(PAGEDESIGNER_SOURCE_DIR)).relativeFilePath(path);
    }
    QCOMPARE(callers, QStringList{QStringLiteral("app/src/app/Collection.cpp")});

    // Show the Folder hands the folder to the opener, and a folder that does
    // not open says where it is.
    MainWindow w;
    QStringList asked;
    w.urlOpener = [&asked](const QString &url) {
        asked << url;
        return false;
    };
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = dir.filePath(QStringLiteral("out.pdf"));
    bool clicked = false;
    QTimer::singleShot(0, &w, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog || dialog->objectName() != QLatin1String("exportReportDialog"))
            return;
        if (auto *show = dialog->findChild<QPushButton *>(QStringLiteral("exportShowFolder"))) {
            show->click();
            clicked = true;
        }
        dialog->reject();
    });
    OutputDialogs::reportResult(
        &w, [&w](const QString &url) { return w.openUrl(url); },
        QStringLiteral("Publish PDF"), {file}, {});
    QVERIFY2(clicked, "the export report had no Show the Folder");
    QCOMPARE(asked, QStringList{dir.path()});
    auto *failed = w.findChild<QMessageBox *>(QStringLiteral("openUrlFailed"));
    QVERIFY2(failed, "a folder that did not open said nothing");
    QVERIFY(failed->text().contains(dir.path()));
    failed->close();
}

// §14.26: the Options dialog and the wheel over it
class OptionsDialogRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theOptionsDialogEditsACopyAndCancelIsCancel();
    void theWheelDoesNotRewriteAFieldThePointerIsOnlyPassingOver();
    void theLayoutPagesTwoCanvasPreferencesReachTheCanvas();
    void theOptionsDialogFitsTheScreen();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(OptionsDialogRow, "app-preferences/OptionsDialogRow", 1830, 4);

void OptionsDialogRow::theOptionsDialogFitsTheScreen()
{
    // JAN-981: the dialog opens at its own size, never more than 0.8 of the
    // screen, and its buttons are on the screen.
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QSize opened;
    QSize room;
    QSize hint;
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        opened = dialog->size();
        hint = dialog->sizeHint();
        room = dialog->screen()->availableGeometry().size();
        dialog->reject();
    });
    w.action(QStringLiteral("tools.options"))->trigger();
    QVERIFY(opened.isValid());
    qInfo() << "Options opened at" << opened << "hint" << hint << "screen" << room;
    QVERIFY2(opened.width() <= room.width() * 0.8 + 1, qPrintable(QString::number(opened.width())));
    QVERIFY2(opened.height() <= room.height() * 0.8 + 1,
             qPrintable(QString::number(opened.height())));
}

void OptionsDialogRow::theOptionsDialogEditsACopyAndCancelIsCancel()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.isImplemented(QStringLiteral("tools.options")));

    const App::Preferences before = App::preferences();

    // Cancel: the dialog is opened, a control is changed, and the preferences
    // are untouched.
    bool checked = false;
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto *interval = dialog->findChild<QSpinBox *>(QStringLiteral("optionsAutosaveMinutes"));
        auto *tabs = dialog->findChild<QTabWidget *>(QStringLiteral("optionsTabs"));
        if (interval && tabs) {
            checked = tabs->count() >= 8;
            interval->setValue(7);
        }
        dialog->reject();
    });
    w.action(QStringLiteral("tools.options"))->trigger();
    QVERIFY(checked);
    QCOMPARE(App::preferences(), before);

    // OK: it is written, and it is written to the session's own config file
    // rather than to $HOME/.config — the JAN-78 fix.
    QTimer::singleShot(0, [] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        if (auto *interval =
                dialog->findChild<QSpinBox *>(QStringLiteral("optionsAutosaveMinutes")))
            interval->setValue(7);
        dialog->accept();
    });
    w.action(QStringLiteral("tools.options"))->trigger();
    QCOMPARE(App::preferences().autosaveMinutes, 7);
    QCOMPARE(App::loadPreferences().autosaveMinutes, 7);
    QVERIFY(App::preferencesPath().startsWith(m_dir.path()));

    App::setPreferences(before);
}

void OptionsDialogRow::theWheelDoesNotRewriteAFieldThePointerIsOnlyPassingOver()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const App::Preferences defaults;
    App::setPreferences(defaults);
    QCOMPARE(App::preferences().uiScale, 1.0);
    QCOMPARE(App::preferences().iconSize, 20);

    // The page a control is on, brought to the front — the two fields the
    // fault was measured in are on different tabs, and a control on a tab
    // nobody has turned to is not visible, cannot hold the focus, and would
    // make either half of this test pass for the wrong reason.
    const auto turnTo = [](QWidget *field) {
        auto *tabs = field->window()->findChild<QTabWidget *>(QStringLiteral("optionsTabs"));
        if (!tabs)
            return;
        for (int i = 0; i < tabs->count(); ++i) {
            if (tabs->widget(i)->isAncestorOf(field)) {
                tabs->setCurrentIndex(i);
                break;
            }
        }
        QApplication::processEvents();
    };

    // What the two controls looked like while the dialog was up. Read inside
    // the dialog's own event loop and checked out here, because an assertion
    // that fails in there leaves a modal dialog with nobody to close it.
    struct Fields
    {
        bool found = false;
        double scale = 0;
        int iconSize = 0;
        bool scaleHadFocus = true;
        bool iconSizeHadFocus = true;
        Qt::FocusPolicy scalePolicy = Qt::NoFocus;
        Qt::FocusPolicy iconSizePolicy = Qt::NoFocus;
    } seen;

    // --- §14.26's two fields, the ones the fault was measured in -----------
    // The flick that set Jan's window to 2× and his icons to 24 px: four
    // notches up the Interface scale and one down the Icon size, with neither
    // control clicked into (JAN-501, app/src/ui/WheelGuard.h). Before the
    // guard this reached `uiScale=2` and `iconSize=24` — the maximum of both,
    // because the scale clamps at it — and OK wrote them to the file.
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto *scale = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("optionsUiScale"));
        auto *iconSize = dialog->findChild<QComboBox *>(QStringLiteral("optionsIconSize"));
        if (scale && iconSize) {
            turnTo(scale);
            const bool scaleHadFocus = scale->hasFocus();
            wheelOver(scale, 4);
            turnTo(iconSize);
            const bool iconSizeHadFocus = iconSize->hasFocus();
            wheelOver(iconSize, -1);
            seen = {true,
                    scale->value(),
                    iconSize->currentData().toInt(),
                    scaleHadFocus,
                    iconSizeHadFocus,
                    scale->focusPolicy(),
                    iconSize->focusPolicy()};
        }
        dialog->accept(); // OK, so anything the wheel had done would be saved
    });
    // If a notch ever does get through again, the window reports the new scale
    // in a modal box of its own (JAN-456) and there is nobody here to click it.
    // Dismissed as it appears, so that a regression fails on the comparisons
    // below rather than wedging the suite until its timeout.
    QTimer sweep;
    sweep.setInterval(10);
    connect(&sweep, &QTimer::timeout, [] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            box->accept();
    });
    sweep.start();
    w.action(QStringLiteral("tools.options"))->trigger();
    sweep.stop();
    QVERIFY2(seen.found, "the Options dialog never opened");
    // Turning to a tab does not click into a field on it, so neither control
    // is addressed by the wheel.
    QVERIFY2(!seen.scaleHadFocus, "the scale had the focus, so this proves nothing");
    QVERIFY2(!seen.iconSizeHadFocus, "the icon size had the focus, so this proves nothing");
    QCOMPARE(seen.scale, 1.0);
    QCOMPARE(seen.iconSize, 20);
    // And neither can be focused *by* the wheel, which is the other half of
    // it: Qt's default policy for both classes is Qt::WheelFocus, so a guard
    // that only asked hasFocus() would stop the first notch of a flick and
    // let the rest of it through.
    QCOMPARE(seen.scalePolicy, Qt::StrongFocus);
    QCOMPARE(seen.iconSizePolicy, Qt::StrongFocus);
    // Through to the file, which is what the dialog's OK does with them.
    QCOMPARE(App::preferences().uiScale, 1.0);
    QCOMPARE(App::preferences().iconSize, 20);
    QCOMPARE(App::loadPreferences().uiScale, 1.0);
    QCOMPARE(App::loadPreferences().iconSize, 20);

    // --- the same two controls, clicked into, still take the wheel ---------
    // Through AppDialogs::options rather than the action: the window reports a
    // changed scale in a modal box of its own (JAN-456) and this half changes
    // it on purpose.
    App::Preferences p = App::preferences();
    seen = Fields();
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto *scale = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("optionsUiScale"));
        auto *iconSize = dialog->findChild<QComboBox *>(QStringLiteral("optionsIconSize"));
        if (scale && iconSize) {
            turnTo(scale);
            scale->setFocus();
            QApplication::processEvents();
            const bool scaleHadFocus = scale->hasFocus();
            wheelOver(scale, 1);
            turnTo(iconSize);
            iconSize->setFocus();
            QApplication::processEvents();
            const bool iconSizeHadFocus = iconSize->hasFocus();
            wheelOver(iconSize, -1);
            seen = {true,
                    scale->value(),
                    iconSize->currentData().toInt(),
                    scaleHadFocus,
                    iconSizeHadFocus,
                    scale->focusPolicy(),
                    iconSize->focusPolicy()};
        }
        dialog->accept();
    });
    QVERIFY(AppDialogs::options(&w, &p));
    QVERIFY2(seen.found, "the Options dialog never opened");
    QVERIFY2(seen.scaleHadFocus, "the scale never took the focus, so this proves nothing");
    QVERIFY2(seen.iconSizeHadFocus, "the icon size never took the focus, so this proves nothing");
    QCOMPARE(seen.scale, 1.25);
    QCOMPARE(seen.iconSize, 24);
    QCOMPARE(p.uiScale, 1.25);
    QCOMPARE(p.iconSize, 24);

    // --- and the Studio's own fields, which is where it matters most -------
    // §12's panels are columns of these controls and they sit directly under
    // the pointer while the canvas is being scrolled, so a notch that landed
    // on one of them changed a font size or a colour channel.
    auto *fontSize = w.findChild<QDoubleSpinBox *>(QStringLiteral("panel:character:Size"));
    auto *channel =
        w.findChild<QDoubleSpinBox *>(QStringLiteral("panel:colour:Channels:Channel 1"));
    auto *slider = w.findChild<QSlider *>(QStringLiteral("panel:colour:Channels:Slider 1"));
    QVERIFY(fontSize);
    QVERIFY(channel);
    QVERIFY(slider);
    const double fontSizeWas = fontSize->value();
    const double channelWas = channel->value();
    const int sliderWas = slider->value();
    for (QWidget *field : {static_cast<QWidget *>(fontSize), static_cast<QWidget *>(channel),
                           static_cast<QWidget *>(slider)}) {
        QVERIFY(!field->hasFocus());
        QCOMPARE(field->focusPolicy(), Qt::StrongFocus);
    }
    wheelOver(fontSize, -3);
    wheelOver(channel, 3);
    wheelOver(slider, -3);
    QCOMPARE(fontSize->value(), fontSizeWas);
    QCOMPARE(channel->value(), channelWas);
    QCOMPARE(slider->value(), sliderWas);

    App::setPreferences(defaults);
}

// JAN-880. The Layout page's two canvas preferences, as a pair, because only
// one of them was wrong and the other sat beside it working — which is what
// made the dead line read as live code.
//
// `applyPreferences()` spelled dynamic guides `snap-to.dynamic-guides`, the
// *menu* id; the canvas option is `snap-dynamic-guides`, and
// `CanvasView::setViewOption()` returns without a word on a name it does not
// hold. So the preference did nothing, every time, and could not be caught by
// asking whether dynamic guides were on: §13.3 opens them on, so the broken
// preference and a working one agree until somebody turns it off.
void OptionsDialogRow::theLayoutPagesTwoCanvasPreferencesReachTheCanvas()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const App::Preferences before = App::preferences();

    // §13.3's opening state, which is the half of the fault that hid it.
    QVERIFY(w.canvas()->viewOption(QStringLiteral("snap-dynamic-guides")));
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("crosshair")));

    // Through the dialog, because the dialog is what claimed to own these: both
    // controls are moved away from their defaults, OK is pressed, and the
    // canvas is asked.
    QTimer::singleShot(0, [] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        if (auto *dynamic =
                dialog->findChild<QCheckBox *>(QStringLiteral("optionsDynamicGuides")))
            dynamic->setChecked(false);
        if (auto *crosshair = dialog->findChild<QCheckBox *>(QStringLiteral("optionsCrosshair")))
            crosshair->setChecked(true);
        dialog->accept();
    });
    w.action(QStringLiteral("tools.options"))->trigger();

    QCOMPARE(App::preferences().dynamicGuides, false);
    QCOMPARE(App::preferences().crosshairCursor, true);
    QCOMPARE(w.canvas()->viewOption(QStringLiteral("snap-dynamic-guides")), false);
    QCOMPARE(w.canvas()->viewOption(QStringLiteral("crosshair")), true);

    // And back the other way, which is the direction a reopened application
    // takes: `applyPreferences()` runs at construction too, so the pair has to
    // follow the preference rather than merely be moved once by the dialog.
    App::Preferences p = App::preferences();
    p.dynamicGuides = true;
    p.crosshairCursor = false;
    App::setPreferences(p);
    w.applyPreferences();
    QCOMPARE(w.canvas()->viewOption(QStringLiteral("snap-dynamic-guides")), true);
    QCOMPARE(w.canvas()->viewOption(QStringLiteral("crosshair")), false);

    App::setPreferences(before);
}

// the Insert items that read a preference or a variable
class InsertItemsRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theInsertItemsThatReadAPreferenceOrAVariableWork();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(InsertItemsRow, "app-preferences/InsertItemsRow", 1840, 1);

void InsertItemsRow::theInsertItemsThatReadAPreferenceOrAVariableWork()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // A user detail, set in the preferences, inserted by name.
    App::Preferences p = App::preferences();
    p.details.fields.insert(QStringLiteral("Company"), QStringLiteral("Harbour & Co."));
    App::setPreferences(p);

    QAction *detail = w.action(QStringLiteral("insert.user-detail"));
    QVERIFY(detail);
    QVERIFY(w.isImplemented(QStringLiteral("insert.user-detail")));
    QVERIFY(detail->menu());
    // Opened the way a person opens it: the submenu is built from the
    // preferences every time, because either they or the publication's
    // variables may have changed since it was last looked at.
    detail->menu()->popup(QPoint(0, 0));
    detail->menu()->close();
    QAction *company = nullptr;
    for (QAction *item : detail->menu()->actions()) {
        if (item->text().startsWith(QStringLiteral("Company")))
            company = item;
    }
    QVERIFY(company);
    QVERIFY(company->isEnabled());
    const int before = w.publication()->currentPage().objects.size();
    company->trigger();
    QCOMPARE(w.publication()->currentPage().objects.size(), before + 1);
    const Doc::PageObject &inserted = w.publication()->currentPage().objects.last();
    QVERIFY(!inserted.storyId.isEmpty());
    QCOMPARE(w.publication()->story(inserted.storyId)->plainText(),
             QStringLiteral("Harbour & Co."));

    // A field nobody filled in is in the menu and disabled rather than
    // inserting nothing.
    QAction *web = nullptr;
    for (QAction *item : detail->menu()->actions()) {
        if (item->text() == QStringLiteral("Web"))
            web = item;
    }
    QVERIFY(web);
    QVERIFY(!web->isEnabled());

    // A publication variable beats a global detail of the same name, and
    // travels with the file.
    w.publication()->setVariable(QStringLiteral("Company"), QStringLiteral("Theirs"));
    QCOMPARE(App::expandFields(QStringLiteral("«Company»"), w.publication()),
             QStringLiteral("Theirs"));
    QVERIFY(w.isImplemented(QStringLiteral("insert.variable")));
    QVERIFY(w.isImplemented(QStringLiteral("insert.symbol")));
    QVERIFY(w.isImplemented(QStringLiteral("insert.date-and-time")));
    QVERIFY(w.isImplemented(QStringLiteral("insert.cross-reference")));
    QVERIFY(w.isImplemented(QStringLiteral("tools.launch-another-just-a-app")));

    p.details.fields.clear();
    App::setPreferences(p);
}

// autosave, and the recovery copy
class AutosaveRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void autosaveLeavesARecoveryCopyAndSavingTakesItAway();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(AutosaveRow, "app-preferences/AutosaveRow", 1850, 1);

void AutosaveRow::autosaveLeavesARecoveryCopyAndSavingTakesItAway()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Nothing to recover is the normal state.
    for (const App::Session::Recovery &one : App::Session::pendingRecoveries())
        App::Session::discardRecovery(one.path);
    QVERIFY(!App::Session::hasPendingRecoveries());

    // An unmodified publication has nothing worth copying.
    QVERIFY(w.writeRecoveryCopy().isEmpty());

    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(10, 10, 50, 50);
    w.publication()->addObject(o);
    QVERIFY(w.publication()->isModified());

    const QString recovery = w.writeRecoveryCopy();
    QVERIFY(!recovery.isEmpty());
    QVERIFY(App::Session::hasPendingRecoveries());
    // The copy is a publication and nothing else, so recovering is opening.
    Doc::Publication read;
    QVERIFY(Doc::PagcFile::read(recovery, &read).ok);
    QCOMPARE(read.currentPage().objects.size(), 1);

    // Saving takes it away: saved work needs no recovery copy.
    const QString path = m_dir.path() + QStringLiteral("/recovered.pagc");
    w.publication()->setFilePath(path);
    QVERIFY(w.save());
    QVERIFY(!App::Session::hasPendingRecoveries());
}

// File ▸ Version History (JAN-1096)
class VersionHistoryRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void everySaveIsKeptAndRestoresAsACopyAfterARename();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(VersionHistoryRow, "app-preferences/VersionHistoryRow", 1855, 1);

void VersionHistoryRow::everySaveIsKeptAndRestoresAsACopyAfterARename()
{
    // The versions are kept in the data directory, so it is pointed into this
    // test's own scratch directory for the length of the case.
    const QByteArray dataHome = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", m_dir.filePath(QStringLiteral("share")).toUtf8());
    const auto restoreHome = qScopeGuard([&dataHome] {
        if (dataHome.isEmpty())
            qunsetenv("XDG_DATA_HOME");
        else
            qputenv("XDG_DATA_HOME", dataHome);
    });
    QVERIFY(TestEnvironment::dataInScratch(App::Versions::directory(), m_dir.path()));
    QVERIFY(App::preferences().keepVersions);

    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString path = m_dir.filePath(QStringLiteral("Poster.pagc"));
    w.publication()->setFilePath(path);
    QVERIFY(w.save());
    const QString history = w.publication()->historyId();
    QVERIFY(!history.isEmpty());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(20, 20, 80, 40);
    w.publication()->addObject(o);
    QVERIFY(w.save());
    QCOMPARE(w.publication()->historyId(), history);
    QCOMPARE(App::Versions::list(history).size(), 2);

    QAction *action = w.action(QStringLiteral("file.version-history"));
    QVERIFY(action);
    QCOMPARE(action->text(), QStringLiteral("Version History…"));

    // The dialog lists both, newest first with a preview, and Restore opens
    // the older one as a copy in a new window.
    int listed = 0;
    const auto choose = [&](int row) {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        QCOMPARE(dialog->objectName(), QStringLiteral("versionHistoryDialog"));
        auto *list = dialog->findChild<QListWidget *>(QStringLiteral("versionHistoryList"));
        QVERIFY(list);
        listed = list->count();
        QVERIFY(!list->item(0)->icon().isNull());
        QVERIFY(list->item(0)->text().startsWith(QStringLiteral("Today, ")));
        if (row < 0) {
            dialog->reject();
            return;
        }
        list->setCurrentRow(row);
        dialog->findChild<QPushButton *>(QStringLiteral("versionHistoryRestore"))->click();
    };
    const QWidgetList tops = QApplication::topLevelWidgets();
    const QSet<QWidget *> windowsBefore(tops.cbegin(), tops.cend());
    QTimer::singleShot(0, &w, [&] { choose(1); });
    action->trigger();
    QApplication::processEvents();
    QCOMPARE(listed, 2);
    MainWindow *copyWindow = nullptr;
    for (QWidget *top : QApplication::topLevelWidgets())
        if (!windowsBefore.contains(top))
            if (auto *mw = qobject_cast<MainWindow *>(top))
                copyWindow = mw;
    QVERIFY2(copyWindow, "no window opened for the restored version");
    QScopedPointer<MainWindow> closeCopy(copyWindow);
    Publication *copy = copyWindow->publication();
    QVERIFY(copy->currentPage().objects.isEmpty());
    QVERIFY(copy->filePath().isEmpty());
    QVERIFY(copy->historyId().isEmpty());
    QVERIFY(copy->isModified());
    // Nothing was written over.
    QCOMPARE(w.publication()->currentPage().objects.size(), 1);
    Publication onDisk;
    QVERIFY(Doc::PagcFile::read(path, &onDisk).ok);
    QCOMPARE(onDisk.currentPage().objects.size(), 1);
    QCOMPARE(App::Versions::list(history).size(), 2);
    copy->setModified(false);
    closeCopy.reset();

    // Renamed and moved, the file still has its history.
    QVERIFY(QDir().mkpath(m_dir.filePath(QStringLiteral("moved"))));
    const QString moved = m_dir.filePath(QStringLiteral("moved/Big Poster.pagc"));
    QVERIFY(QFile::rename(path, moved));
    MainWindow reopened;
    reopened.show();
    QVERIFY(QTest::qWaitForWindowExposed(&reopened));
    QVERIFY(reopened.openFile(moved));
    QCOMPARE(reopened.publication()->historyId(), history);
    listed = 0;
    QTimer::singleShot(0, &reopened, [&] { choose(-1); });
    reopened.action(QStringLiteral("file.version-history"))->trigger();
    QApplication::processEvents();
    QCOMPARE(listed, 2);
}

// a workspace layout, applied and remembered
class WorkspaceLayoutRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aWorkspaceLayoutIsAppliedAndRemembered();
    void theWindowComesBackTheWayItWasClosed();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(WorkspaceLayoutRow, "app-preferences/WorkspaceLayoutRow", 1860, 2);

void WorkspaceLayoutRow::theWindowComesBackTheWayItWasClosed()
{
    // JAN-981: closing writes down the window's size and its docks, and the
    // next window can be put back that way.
    App::Session::forgetWindow();
    QSize closedAt;
    {
        MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.resize(w.size() - QSize(40, 30));
        auto *bar = w.findChild<QToolBar *>(QStringLiteral("standardToolbar"));
        QVERIFY(bar && !bar->isHidden());
        bar->hide();
        closedAt = w.size();
        QVERIFY(w.close());
    }
    QVERIFY(!App::Session::lastWindow().isNull());
    {
        MainWindow w;
        QVERIFY(w.restoreLastWindow());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QCOMPARE(w.size(), closedAt);
        QVERIFY(w.findChild<QToolBar *>(QStringLiteral("standardToolbar"))->isHidden());
    }

    // A blob Qt cannot read leaves the default window and is forgotten, so it
    // is not tried again on every launch.
    App::Session::WindowState junk;
    junk.geometry = QByteArrayLiteral("not a geometry");
    junk.state = QByteArrayLiteral("not a state");
    App::Session::rememberWindow(junk);
    {
        MainWindow w;
        QVERIFY(!w.restoreLastWindow());
        QVERIFY(!w.findChild<QToolBar *>(QStringLiteral("standardToolbar"))->isHidden());
        QVERIFY(App::Session::lastWindow().isNull());
    }

    // And so is one written by an older arrangement of the docks.
    {
        MainWindow w;
        App::Session::WindowState old;
        old.state = w.saveState(MainWindow::kWindowStateVersion - 1);
        App::Session::rememberWindow(old);
        QVERIFY(!w.restoreLastWindow());
        QVERIFY(App::Session::lastWindow().isNull());
    }
}

void WorkspaceLayoutRow::aWorkspaceLayoutIsAppliedAndRemembered()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    for (const QString &name : App::Session::builtInLayouts()) {
        const QString id = QStringLiteral("view.workspace.%1").arg(name.toLower());
        QVERIFY2(w.isImplemented(id), qPrintable(id));
        w.action(id)->trigger();
        QCOMPARE(w.workspaceLayout(), name);
        QCOMPARE(App::Session::currentLayout(), name);
    }
    QVERIFY(w.isImplemented(QStringLiteral("view.workspace.save-layout")));
    QVERIFY(w.isImplemented(QStringLiteral("view.workspace.manage-layouts")));

    // One of the user's own: saved, applied, and gone again.
    App::Session::Layout mine;
    mine.name = QStringLiteral("Window Layout");
    mine.state = w.saveState();
    mine.geometry = w.saveGeometry();
    QString error;
    QVERIFY2(App::Session::saveLayout(mine, &error), qPrintable(error));
    w.applyWorkspaceLayout(mine.name);
    QCOMPARE(w.workspaceLayout(), mine.name);
    QVERIFY(App::Session::removeLayout(mine.name));
    QCOMPARE(App::Session::currentLayout(), QStringLiteral("Default"));

    // The toolbars can be hidden and shown, which is the other half of the
    // View menu's workspace block. The assertion is that the tick and the bar
    // agree after every change — a menu that said one thing while the window
    // showed another is the fault worth catching.
    const struct
    {
        const char *id;
        const char *bar;
    } bars[] = {
        {"view.toolbars.standard", "standardToolbar"},
        {"view.toolbars.attributes", "attributesToolbar"},
        {"view.toolbars.arrange", "arrangeToolbar"},
        {"view.toolbars.context", "contextToolbar"},
        {"view.toolbars.tools", "toolsRail"},
    };
    for (const auto &one : bars) {
        QAction *action = w.action(QString::fromLatin1(one.id));
        QVERIFY2(action && action->isCheckable(), one.id);
        QVERIFY2(w.isImplemented(QString::fromLatin1(one.id)), one.id);
        auto *bar = w.findChild<QToolBar *>(QString::fromLatin1(one.bar));
        QVERIFY2(bar, one.bar);
        const bool was = action->isChecked();
        action->trigger();
        QCOMPARE(action->isChecked(), !was);
        QCOMPARE(!bar->isHidden(), action->isChecked());
        action->trigger();
        QCOMPARE(action->isChecked(), was);
        QCOMPARE(!bar->isHidden(), action->isChecked());
    }
}

// §15: every shortcut, and every action's phase
class ShortcutCensusRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void everySpecifiedShortcutIsBoundExactlyOnce();
    void everyActionIsEitherLiveOrSaysWhichPhaseOwnsIt();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ShortcutCensusRow, "app-preferences/ShortcutCensusRow", 1870, 2);

void ShortcutCensusRow::everySpecifiedShortcutIsBoundExactlyOnce()
{
    MainWindow w;

    // Parity A's "Full keyboard shortcut parity": every shortcut the
    // specification registers is on its action, and no two commands claim the
    // same keys. A conflict is the thing that cannot be noticed by using the
    // application, which is why it is asserted rather than tried.
    QHash<QString, QString> claimed;
    int bound = 0;

    const std::function<void(const QString &, const QVector<UiSpec::MenuItem> &)> walk =
        [&](const QString &prefix, const QVector<UiSpec::MenuItem> &items) {
            for (const UiSpec::MenuItem &item : items) {
                if (item.kind == QLatin1String("sep"))
                    continue;
                const QString id = prefix + QLatin1Char('.') + item.id;
                if (!item.items.isEmpty()) {
                    walk(id, item.items);
                    continue;
                }
                if (item.shortcut.isEmpty())
                    continue;
                QAction *action = w.action(id);
                QVERIFY2(action, qPrintable(id));
                const QKeySequence expected(item.shortcut);
                QVERIFY2(!expected.isEmpty(), qPrintable(item.shortcut));
                QCOMPARE(action->shortcut(), expected);
                const QString key = expected.toString(QKeySequence::PortableText);
                QVERIFY2(!claimed.contains(key),
                         qPrintable(QStringLiteral("%1 is claimed by both %2 and %3")
                                        .arg(key, claimed.value(key), id)));
                claimed.insert(key, id);
                ++bound;
            }
        };
    for (const UiSpec::Menu &menu : UiSpec::menus())
        walk(menu.id, menu.items);

    // The specification's own register, and it is not a short one.
    QVERIFY2(bound >= 60, qPrintable(QString::number(bound)));

    // The Tools rail's single-key shortcuts are bound too, and do not collide
    // with each other or with a menu binding.
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.key.isEmpty())
            continue;
        const QString key = QKeySequence(slot.key).toString(QKeySequence::PortableText);
        QVERIFY2(!claimed.contains(key),
                 qPrintable(QStringLiteral("%1 is claimed by both %2 and the %3 tool")
                                .arg(key, claimed.value(key), slot.id)));
        claimed.insert(key, slot.id);
    }

    // And the three UI-SPEC §3 calls out as deliberate departures are the way
    // it says, because they are the ones a reasonable person would "fix".
    QCOMPARE(claimed.value(QStringLiteral("Ctrl+L")), QStringLiteral("arrange.lock-object"));
    QCOMPARE(claimed.value(QStringLiteral("F9")), QStringLiteral("table.recalculate"));
    QCOMPARE(claimed.value(QStringLiteral("F5")), QStringLiteral("insert.placeholder-text"));
    QCOMPARE(claimed.value(QStringLiteral("F7")), QStringLiteral("text.spell-check"));
    QCOMPARE(claimed.value(QStringLiteral("Ctrl+F9")),
             QStringLiteral("file.preflight-check"));
}

void ShortcutCensusRow::everyActionIsEitherLiveOrSaysWhichPhaseOwnsIt()
{
    MainWindow w;

    // The rule the window has followed since `P1`: an action the
    // specification names and this build does not implement is **disabled**
    // and says so. Section M closed the last of them, so the list is now
    // **empty** — every command `spec/ui-spec.json` names does something.
    //
    // The list stays here rather than being deleted along with its last
    // entry: it is what the next unbuilt command goes in, and an empty list
    // that is asserted against is the only way "nothing is owed" can be a
    // test rather than a claim.
    const QStringList owed = {};

    QStringList dead;
    for (const QString &id : w.actionIds()) {
        if (w.isImplemented(id))
            continue;
        QAction *action = w.action(id);
        if (action->menu())
            continue; // a submenu, which its own items speak for
        dead.append(id);
        // Disabled, and the tooltip says what it is waiting for rather than
        // being a button that does nothing.
        QVERIFY2(!action->isEnabled(), qPrintable(id));
        QVERIFY2(!action->toolTip().isEmpty(), qPrintable(id));
    }
    // Format ▸ OpenType Features is a submenu rather than a command, and it is
    // live since section M — see
    // theOpenTypeMenuOffersWhatTheFontActuallyHas. With no text to show it
    // for it says that rather than being empty, which is the same promise the
    // disabled commands keep a different way.
    QAction *openType = w.action(QStringLiteral("format.opentype-features"));
    QVERIFY(openType && openType->menu());
    QCOMPARE(openType->menu()->actions().size(), 1);
    QVERIFY(!openType->menu()->actions().first()->isEnabled());

    dead.sort();
    QStringList expected = owed;
    expected.sort();
    QVERIFY2(dead == expected,
             qPrintable(QStringLiteral("still disabled: %1\nexpected: %2")
                            .arg(dead.join(QStringLiteral(", ")),
                                 expected.join(QStringLiteral(", ")))));
}

// the OpenType menu, against the font
class OpenTypeMenuRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theOpenTypeMenuOffersWhatTheFontActuallyHas();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(OpenTypeMenuRow, "app-preferences/OpenTypeMenuRow", 1880, 1);

void OpenTypeMenuRow::theOpenTypeMenuOffersWhatTheFontActuallyHas()
{
    // Format ▸ OpenType Features (§3, §11.3's Character panel). The submenu
    // said "not in this build" until section M; now it lists the features the
    // **font under the caret** actually does something with, and ticking one
    // changes the text.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QAction *action = w.action(QStringLiteral("format.opentype-features"));
    QVERIFY(action);
    QMenu *menu = action->menu();
    QVERIFY(menu);

    // With no text to show them for, the menu says so rather than being an
    // empty submenu that looks broken.
    Q_EMIT menu->aboutToShow();
    QCOMPARE(menu->actions().size(), 1);
    QVERIFY(!menu->actions().first()->isEnabled());

    if (!Text::featuresAvailable())
        QSKIP("this build has no QFont::setFeature — Qt 6.7");

    // A frame, and a face that offers something. Which faces are installed is
    // not this test's business, so it looks for one.
    Doc::Publication *p = w.publication();
    const QString frame = p->addTextFrame(QRectF(60, 60, 360, 120));
    const QString storyId = p->object(frame)->storyId;
    QString family;
    QString tag;
    for (const QString &candidate : QFontDatabase::families()) {
        QFont probe(candidate);
        probe.setPixelSize(32);
        const QStringList offered = Text::featuresOffered(probe);
        if (offered.isEmpty())
            continue;
        family = candidate;
        tag = offered.first();
        break;
    }
    if (family.isEmpty())
        QSKIP("no installed face offers an OpenType feature this table knows");

    {
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), QStringLiteral("Affiliated offices, 1/2 of 0123456789"));
        Text::CharFormat format;
        format.family = family;
        format.size = 24.0;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        p->setStory(story);
    }
    w.canvas()->setSelection({frame});
    w.canvas()->beginTextEdit(frame);
    QVERIFY(w.canvas()->textEditor()->isActive());
    // The whole story selected: with a bare caret a character command sets
    // what is typed *next*, which is right and is not what this asserts.
    w.canvas()->textEditor()->selectAll();
    QApplication::processEvents();

    Q_EMIT menu->aboutToShow();
    QVERIFY2(menu->actions().size() >= 1, "the submenu did not fill from the caret's font");
    QAction *item = menu->findChild<QAction *>(QStringLiteral("opentype:%1").arg(tag));
    if (!item) {
        for (QAction *a : menu->actions())
            if (a->objectName() == QStringLiteral("opentype:%1").arg(tag))
                item = a;
    }
    QVERIFY2(item, qPrintable(QStringLiteral("no menu item for %1").arg(tag)));
    QVERIFY(item->isCheckable());
    QVERIFY(item->isEnabled());
    // §9.12's hover preview: the sample the feature changes, in the hint bar.
    QVERIFY(!item->statusTip().isEmpty());

    // Every item is a feature this font offers, and nothing else.
    const QStringList offered =
        Text::featuresOffered(w.canvas()->textEditor()->resolvedCharFormat().font());
    for (QAction *a : menu->actions()) {
        QVERIFY(a->objectName().startsWith(QStringLiteral("opentype:")));
        QVERIFY2(offered.contains(a->objectName().mid(9)), qPrintable(a->objectName()));
    }

    // Ticking it writes the feature onto the run, as one named undo entry.
    const bool was = item->isChecked();
    w.undoStack()->clear();
    item->setChecked(!was);
    Q_EMIT item->triggered(!was);
    QApplication::processEvents();

    const Text::Story *story = p->story(storyId);
    QVERIFY(story);
    const std::optional<QStringList> onRun =
        story->paragraphs.at(0).runs.at(0).format.features;
    QVERIFY2(onRun.has_value(), "no feature list reached the run");
    QCOMPARE(onRun->contains(tag), !was);
    QCOMPARE(w.undoStack()->count(), 1);
    QVERIFY(!w.undoStack()->undoText().isEmpty());
    QVERIFY(w.hintText().contains(QStringLiteral("%1").arg(
        Text::openTypeFeature(tag)->name)));

    // And the menu reads it back: reopening shows the state the text is in.
    Q_EMIT menu->aboutToShow();
    for (QAction *a : menu->actions()) {
        if (a->objectName() == QStringLiteral("opentype:%1").arg(tag))
            QCOMPARE(a->isChecked(), !was);
    }

    // Undo takes it off the run again.
    w.undoStack()->undo();
    const std::optional<QStringList> back =
        p->story(storyId)->paragraphs.at(0).runs.at(0).format.features;
    QVERIFY(!back.has_value() || back->contains(tag) == was);
}

// a hundred pages, still responsive
class LongBookRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aHundredPageBookStaysResponsive();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(LongBookRow, "app-preferences/LongBookRow", 1890, 1);

void LongBookRow::aHundredPageBookStaysResponsive()
{
    // Parity K's last line: "a 100-page publication stays responsive;
    // off-screen culling; large-picture handling".
    //
    // The numbers are deliberately loose — this runs on whatever machine the
    // suite runs on — but they are the right *shape*: drawing one page must
    // not get slower as the publication gets longer, which is what culling
    // means and what a renderer that walked every page would fail.
    MainWindow w;
    w.resize(1280, 860);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    QElapsedTimer timer;
    timer.start();
    const int first = p->addPages(99);
    QVERIFY(first > 0);
    QCOMPARE(p->pageCount(), 100);

    // Something on every page, so there is work to cull.
    for (int page = 0; page < p->pageCount(); ++page) {
        p->setCurrentPageIndex(page);
        const QString frame = p->addTextFrame(QRectF(60, 60, 400, 200));
        Text::Story story = *p->storyForFrame(frame);
        Text::Paragraph paragraph;
        paragraph.text = QStringLiteral("Page %1 of the long book. ").arg(page + 1).repeated(8);
        story.paragraphs = {paragraph};
        p->setStory(story);
        Doc::PageObject shape;
        shape.type = Doc::ObjectType::Rectangle;
        shape.box = QRectF(60, 300, 200, 120);
        p->addObject(shape);
    }
    const qint64 build = timer.elapsed();
    QVERIFY2(build < 30000, qPrintable(QStringLiteral("building took %1 ms").arg(build)));

    // Turning to a page is not proportional to how many there are.
    p->setCurrentPageIndex(0);
    timer.restart();
    for (int page = 0; page < 20; ++page) {
        p->setCurrentPageIndex(page);
        w.canvas()->repaint();
    }
    const qint64 early = timer.elapsed();
    timer.restart();
    for (int page = 80; page < 100; ++page) {
        p->setCurrentPageIndex(page);
        w.canvas()->repaint();
    }
    const qint64 late = timer.elapsed();
    QVERIFY2(late < qMax<qint64>(400, early * 4),
             qPrintable(QStringLiteral("pages 1-20 took %1 ms, pages 81-100 took %2 ms")
                            .arg(early)
                            .arg(late)));

    // A round trip through the file, which is the other thing a hundred pages
    // makes slow if anything is quadratic.
    const QString path = m_dir.path() + QStringLiteral("/hundred.pagc");
    timer.restart();
    QString error;
    QVERIFY2(Doc::PagcFile::write(path, p, &error), qPrintable(error));
    const qint64 wrote = timer.elapsed();
    timer.restart();
    Doc::Publication read;
    QVERIFY(Doc::PagcFile::read(path, &read).ok);
    const qint64 readBack = timer.elapsed();
    QCOMPARE(read.pageCount(), 100);
    QVERIFY2(wrote < 15000 && readBack < 15000,
             qPrintable(QStringLiteral("wrote in %1 ms, read in %2 ms").arg(wrote).arg(readBack)));

    // And a thumbnail of the last page, which is what the Pages panel asks for
    // a hundred times.
    timer.restart();
    const QImage thumbnail = Render::thumbnail(p, 99, QSize(64, 90));
    QVERIFY(!thumbnail.isNull());
    QVERIFY2(timer.elapsed() < 2000,
             qPrintable(QStringLiteral("one thumbnail took %1 ms").arg(timer.elapsed())));
}

#include "app-preferences.moc"
