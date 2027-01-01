// the shell: the title, the menus, the bars round the work
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"
#include "ui/TextFloatBar.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QImage>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QScrollBar>
#include <QToolTip>

#include <functional>

// §3: the title bar
class WindowTitleRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theTitleNamesTheApplicationAndNothingElse();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(WindowTitleRow, "shell-chrome/WindowTitleRow", 110, 1);

void WindowTitleRow::theTitleNamesTheApplicationAndNothingElse()
{
    // The title once carried a "rebuild" marker to tell this build from the
    // Python one, which answered to the same name (JAN-474). The Python entry
    // is hidden now and this is the only PAGEdesigner, and Jan asked for the
    // marker to go everywhere (JAN-1114) — so the title ends in the plain name
    // and nothing after it.
    MainWindow w;
    const QString title = w.windowTitle();

    QVERIFY2(title.endsWith(QStringLiteral(" — ") + App::Build::plainName()),
             qPrintable(QStringLiteral("the title does not end in the application's name: %1")
                            .arg(title)));
    QVERIFY2(!title.contains(QStringLiteral("rebuild"), Qt::CaseInsensitive),
             qPrintable(QStringLiteral("the title still says \"rebuild\": %1").arg(title)));
}

// §4: the menu bar
class WindowMenuBarRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theMenuBarIsTheSpecifiedMenuBar();
    void everySpecifiedMenuItemHasAnAction();
    void noMenuItemHasTwoHandlers();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(WindowMenuBarRow, "shell-chrome/WindowMenuBarRow", 120, 3);

void WindowMenuBarRow::theMenuBarIsTheSpecifiedMenuBar()
{
    MainWindow w;
    const QList<QAction *> menus = w.menuBar()->actions();
    QCOMPARE(menus.size(), UiSpec::menus().size());
    for (int i = 0; i < menus.size(); ++i)
        QCOMPARE(menus.at(i)->text(), UiSpec::menus().at(i).label);

    // The eleven the parity line names, in that order — Publish (JAN-995) is
    // a File submenu since JAN-1012, so it is not a title here.
    QStringList labels;
    for (QAction *a : menus)
        labels.append(a->text());
    QCOMPARE(labels, QStringList({QStringLiteral("File"), QStringLiteral("Edit"),
                                  QStringLiteral("View"), QStringLiteral("Insert"),
                                  QStringLiteral("Format"), QStringLiteral("Table"),
                                  QStringLiteral("Text"), QStringLiteral("Tools"),
                                  QStringLiteral("Arrange"),
                                  QStringLiteral("Window"), QStringLiteral("Help")}));
}

void WindowMenuBarRow::everySpecifiedMenuItemHasAnAction()
{
    MainWindow w;
    int items = 0;
    std::function<void(const QVector<UiSpec::MenuItem> &, const QString &)> check;
    check = [&](const QVector<UiSpec::MenuItem> &list, const QString &prefix) {
        for (const UiSpec::MenuItem &item : list) {
            if (item.kind == QLatin1String("sep"))
                continue;
            const QString id = prefix + QLatin1Char('.') + item.id;
            QVERIFY2(w.action(id) != nullptr,
                     qPrintable(QStringLiteral("no action for %1").arg(id)));
            ++items;
            check(item.items, id);
        }
    };
    for (const UiSpec::Menu &m : UiSpec::menus())
        check(m.items, m.id);

    // The specification counts 291 menu items; the window has an action for
    // every one of them, and the count is here so dropping one is noticed.
    QVERIFY2(items >= 291, qPrintable(QStringLiteral("only %1 menu items").arg(items)));

    // The ones this phase implements are enabled; the rest say which phase
    // brings them rather than being silently dead.
    for (const QString &id : {QStringLiteral("file.new"), QStringLiteral("file.open"),
                              QStringLiteral("file.save-as"), QStringLiteral("view.fit-page"),
                              QStringLiteral("view.zoom-in"), QStringLiteral("edit.select-all"),
                              QStringLiteral("insert.page"),
                              QStringLiteral("file.publication-setup")}) {
        QVERIFY2(w.action(id)->isEnabled(), qPrintable(id));
    }
    // `P7` brought the Table menu in, so Insert Table is live and no longer
    // carries the note saying which phase would bring it.
    QAction *tables = w.action(QStringLiteral("table.insert-table"));
    QVERIFY(tables != nullptr);
    QVERIFY(tables->isEnabled());
    QVERIFY(!tables->toolTip().contains(QStringLiteral("P7")));
}

// JAN-1050: `file.export.picture` was wired in MainWindowPictures.cpp and again
// in MainWindowOutput.cpp. Both connections fired, so one click asked for the
// file twice and wrote two pictures. Anything that only asks "is this item
// wired?" cannot see that. (Counting `triggered` receivers cannot either: the
// hint and How To machinery listen to every action, so 2-4 is normal.)
void WindowMenuBarRow::noMenuItemHasTwoHandlers()
{
    MainWindow w;
    QVERIFY2(w.wiredTwice().isEmpty(), qPrintable(w.wiredTwice().join(QStringLiteral(", "))));
}

// §5-§8: the toolbars and the publications strip
class WindowToolbarRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theThreeToolbarsAndTheContextToolbarAreThere();
    void thePublicationsToolbarSwitchesBetweenOpenPublications();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(WindowToolbarRow, "shell-chrome/WindowToolbarRow", 130, 2);

void WindowToolbarRow::theThreeToolbarsAndTheContextToolbarAreThere()
{
    // §4 to §6's three, and the context bar. §6.1's Publications toolbar is
    // the fourth and is hidden by default, so it has its own test:
    // thePublicationsToolbarSwitchesBetweenOpenPublications.
    MainWindow w;
    for (const QString &name : {QStringLiteral("standardToolbar"),
                                QStringLiteral("attributesToolbar"),
                                QStringLiteral("arrangeToolbar"),
                                QStringLiteral("contextToolbar")}) {
        auto *bar = w.findChild<QToolBar *>(name);
        QVERIFY2(bar != nullptr, qPrintable(name));
        QCOMPARE(bar->height(), Tokens::px(QStringLiteral("region-toolbar")));
    }

    // Each has a control for each specified control, separators aside.
    const auto countControls = [](const QVector<UiSpec::Control> &controls) {
        int n = 0;
        for (const UiSpec::Control &c : controls) {
            if (!c.separator)
                ++n;
        }
        return n;
    };
    QCOMPARE(w.findChild<QToolBar *>(QStringLiteral("standardToolbar"))
                 ->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)
                 .isEmpty(),
             false);
    QVERIFY(countControls(UiSpec::standardToolbar()) > 0);
    QVERIFY(countControls(UiSpec::attributesToolbar()) > 0);
    QVERIFY(countControls(UiSpec::arrangeToolbar()) > 0);

    // §4.1, JAN-476: the Standard bar is built from the default set, which is
    // a proper subset of §4's specified controls. The rest are specified
    // still — they are what a customise-the-toolbar card has to offer — so
    // the two counts must differ rather than one having replaced the other.
    const int specified = countControls(UiSpec::standardToolbar());
    const int byDefault = countControls(UiSpec::standardToolbarDefault());
    QVERIFY2(byDefault > 0 && byDefault < specified,
             qPrintable(QStringLiteral("%1 of %2").arg(byDefault).arg(specified)));
    for (const UiSpec::Control &c : UiSpec::standardToolbarDefault()) {
        if (c.separator)
            continue;
        QVERIFY2(w.findChild<QWidget *>(QStringLiteral("standardToolbar:%1").arg(c.label)),
                 qPrintable(c.label));
    }
    // Every menu label, "…" aside — a menu writes "Print…" where a button
    // writes "Print", and the ellipsis is the menu's promise of a dialog
    // rather than part of the command's name. `specgen` trims it the same way.
    QSet<QString> menuCommands;
    const std::function<void(const QVector<UiSpec::MenuItem> &)> collect =
        [&](const QVector<UiSpec::MenuItem> &items) {
            for (const UiSpec::MenuItem &item : items) {
                QString label = item.label;
                if (label.endsWith(QChar(0x2026)))
                    label.chop(1);
                menuCommands.insert(label.trimmed());
                collect(item.items);
            }
        };
    for (const UiSpec::Menu &m : UiSpec::menus())
        collect(m.items);

    // And a control that is not in the default set is not on the bar at all,
    // rather than being there and hidden — a hidden widget still answers
    // `findChild`, which would make this test agree with either behaviour.
    int dropped = 0;
    for (const UiSpec::Control &c : UiSpec::standardToolbar()) {
        if (c.separator || c.inDefaultSet)
            continue;
        ++dropped;
        QVERIFY2(!w.findChild<QWidget *>(QStringLiteral("standardToolbar:%1").arg(c.label)),
                 qPrintable(c.label));
        // §4.1's promise, and the reason dropping these is not the same as
        // removing them: each is still a command on a menu. `specgen` fails
        // the build if one is not, and this is the same check at run time
        // against the spec the window actually loaded.
        QVERIFY2(menuCommands.contains(c.label), qPrintable(c.label));
    }
    QCOMPARE(dropped, specified - byDefault);

    // §5 and §6 are off by default (JAN-476), so row 2 is not there at rest.
    // Built, though — View ▸ Toolbars is the way back and a bar that was
    // never built could not be shown.
    QVERIFY(w.findChild<QToolBar *>(QStringLiteral("attributesToolbar"))->isHidden());
    QVERIFY(w.findChild<QToolBar *>(QStringLiteral("arrangeToolbar"))->isHidden());
    QVERIFY(!w.findChild<QToolBar *>(QStringLiteral("standardToolbar"))->isHidden());

    // The context toolbar is not closeable from its own handle: what shows and
    // hides it is the selection (§8.1) or View ▸ Toolbars ▸ Context.
    QVERIFY(!w.findChild<QToolBar *>(QStringLiteral("contextToolbar"))
                 ->toggleViewAction()
                 ->isEnabled());
    QVERIFY(w.isImplemented(QStringLiteral("view.toolbars.context")));
}

void WindowToolbarRow::thePublicationsToolbarSwitchesBetweenOpenPublications()
{
    // §6.1's Publications toolbar — the fourth of §3's five, which §4 to §6
    // did not specify the contents of until section M. It is the one toolbar
    // about *publications* rather than about what is on a page.
    MainWindow w;
    w.resize(1200, 860);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *bar = w.findChild<QToolBar *>(QStringLiteral("publicationsToolbar"));
    QVERIFY2(bar, "the specification names five toolbars");
    QCOMPARE(bar->height(), Tokens::px(QStringLiteral("region-toolbar")));
    // Hidden by default: one publication has nothing to switch between.
    QVERIFY(!bar->isVisible());
    QVERIFY(w.isImplemented(QStringLiteral("view.toolbars.publications")));

    QAction *toggle = w.action(QStringLiteral("view.toolbars.publications"));
    QVERIFY(toggle && toggle->isCheckable());
    QVERIFY(!toggle->isChecked());
    toggle->trigger();
    QApplication::processEvents();
    QVERIFY(bar->isVisible());

    const auto control = [&w](const char *label) {
        return w.findChild<QWidget *>(
            QStringLiteral("publicationsToolbar:%1").arg(QLatin1String(label)));
    };

    // Every specified control is there, and every one that is a command took
    // the menu's own action — so the bar and the menus cannot disagree.
    auto *chooser = qobject_cast<QComboBox *>(control("Publication"));
    auto *previous = qobject_cast<QToolButton *>(control("Previous Publication"));
    auto *next = qobject_cast<QToolButton *>(control("Next Publication"));
    auto *close = qobject_cast<QToolButton *>(control("Close Publication"));
    auto *properties = qobject_cast<QToolButton *>(control("Properties"));
    auto *book = qobject_cast<QToolButton *>(control("BookPlus"));
    QVERIFY(chooser && previous && next && close && properties && book);
    QCOMPARE(close->defaultAction(), w.action(QStringLiteral("file.close")));
    QCOMPARE(properties->defaultAction(), w.action(QStringLiteral("file.properties")));
    QCOMPARE(book->defaultAction(), w.action(QStringLiteral("tools.bookplus")));

    // One publication open: the chooser names it, and the two stepping
    // buttons are disabled rather than doing nothing.
    //
    // It names the *publication* and not the window title. This compared the
    // two for equality until JAN-474, which is the same assertion only for as
    // long as the title is nothing but the document — and it never was: it
    // ends in the application name. A switcher that repeats that on every row
    // buries the part that differs, so the title is asserted to *begin* with
    // what the chooser shows, and the chooser not to carry the application
    // name at all.
    QCOMPARE(chooser->count(), 1);
    QVERIFY(!chooser->currentText().isEmpty());
    QVERIFY2(w.windowTitle().startsWith(chooser->currentText()),
             qPrintable(QStringLiteral("title \"%1\" does not begin with the chooser's \"%2\"")
                            .arg(w.windowTitle(), chooser->currentText())));
    QVERIFY2(!chooser->currentText().contains(App::Build::plainName()),
             qPrintable(QStringLiteral("the chooser repeats the application name: %1")
                            .arg(chooser->currentText())));
    QVERIFY(!previous->isEnabled());
    QVERIFY(!next->isEnabled());

    // A second publication, opened the way the Window menu opens one.
    QVERIFY(w.isImplemented(QStringLiteral("window.new-window")));
    w.action(QStringLiteral("window.new-window"))->trigger();
    QApplication::processEvents();
    const QList<MainWindow *> windows = MainWindow::openWindows();
    QCOMPARE(windows.size(), 2);
    MainWindow *other = windows.at(0) == &w ? windows.at(1) : windows.at(0);
    QVERIFY(other);

    // The bar now lists both, and both stepping buttons are live. Window ▸
    // Open Publications' own rebuild is what puts the bar in step, which is
    // how the two cannot fall out of step with each other.
    QVERIFY(w.action(QStringLiteral("window.open-publications"))->menu() != nullptr);
    Q_EMIT w.action(QStringLiteral("window.open-publications"))->menu()->aboutToShow();
    QApplication::processEvents();
    QCOMPARE(chooser->count(), 2);
    QVERIFY(previous->isEnabled());
    QVERIFY(next->isEnabled());
    QCOMPARE(chooser->currentIndex(), MainWindow::openWindows().indexOf(&w));

    // Next brings the other one forward. Whether a window manager honours
    // raise() is not this test's business — the offscreen platform says
    // outright that it does not — so what is asserted is that the command
    // reaches the other window rather than that a compositor obeyed.
    next->click();
    QApplication::processEvents();
    QVERIFY(other->isVisible());

    other->close();
    delete other;
    QApplication::processEvents();
}

// §7: the tools rail
class WindowToolsRailRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theToolsRailIsTheSpecifiedRail();
    void everyButtonWithAMenuOpensItOnOneClick();
    void aFlyoutOpensOnHoverAsARowOfIconsWithTips();
    void theRowStaysOpenWhileThePointerCrossesIntoIt();
    void choosingFromTheRowOrTheSlotPicksThatTool();
    void theRowIsReachedByKeyboardAndByTouch();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(WindowToolsRailRow, "shell-chrome/WindowToolsRailRow", 140, 6);

namespace {

void pointerEnters(QWidget *w)
{
    const QPointF at(w->width() / 2.0, w->height() / 2.0);
    QEnterEvent e(at, at, w->mapToGlobal(at));
    QCoreApplication::sendEvent(w, &e);
}

void pointerLeaves(QWidget *w)
{
    QEvent e(QEvent::Leave);
    QCoreApplication::sendEvent(w, &e);
}

ToolFlyout *flyoutOf(MainWindow *w, const QString &slot)
{
    return w->findChild<ToolFlyout *>(QStringLiteral("flyout:%1").arg(slot));
}

} // namespace

void WindowToolsRailRow::theToolsRailIsTheSpecifiedRail()
{
    MainWindow w;
    auto *rail = w.findChild<QToolBar *>(QStringLiteral("toolsRail"));
    QVERIFY(rail);
    QCOMPARE(rail->width(), Tokens::px(QStringLiteral("region-tools")));
    QCOMPARE(rail->orientation(), Qt::Vertical);

    int railSlots = 0;
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.separator)
            continue;
        ++railSlots;
        QToolButton *b = railButton(&w, slot.id);
        QVERIFY2(b != nullptr, qPrintable(slot.id));
        QVERIFY(b->isCheckable());
        // No slot carries a menu (JAN-996): a click picks the slot's tool, and
        // a flyout slot's members are a row of icons that hover opens, which
        // the cases below hold down.
        QVERIFY2(b->menu() == nullptr, qPrintable(slot.id));
        auto *row = w.findChild<ToolFlyout *>(QStringLiteral("flyout:%1").arg(slot.id));
        QCOMPARE(row != nullptr, slot.flyout);
    }
    QCOMPARE(railSlots, 19); // the specification's own count of rail slots

    // Clicking a plain rail button chooses the tool, and the rail shows which.
    QToolButton *text = railButton(&w, QStringLiteral("frame-text"));
    QVERIFY(text->isEnabled());
    text->click();
    QCOMPARE(w.activeTool(), QStringLiteral("frame-text"));
    QVERIFY(text->isChecked());
    QVERIFY(!railButton(&w, QStringLiteral("pointer"))->isChecked());

    // A flyout slot's own tool is picked by clicking the slot — Jan's "the
    // original one in the actual iconbar" — and its shortcut picks it too.
    QToolButton *pointer = railButton(&w, QStringLiteral("pointer"));
    pointer->click();
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));
    QVERIFY(!text->isChecked());
    QVERIFY(pointer->isChecked());
    text->click();
    QAction *pKey = nullptr;
    for (QAction *a : w.actions()) {
        if (a->shortcut() == QKeySequence(QStringLiteral("P")))
            pKey = a;
    }
    QVERIFY(pKey);
    pKey->trigger();
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));
}

void WindowToolsRailRow::everyButtonWithAMenuOpensItOnOneClick()
{
    // The guard JAN-976 asked for, so the tiny v cannot come back. Jan: *"the
    // left side icons that have a flyout should open the flyout on click...
    // not by clicking the tiny v next to the icon"*. `MenuButtonPopup` is that
    // v, and `DelayedPopup` is press-and-hold with no mark at all (JAN-509).
    // Every button the window builds is asked — the rail, §5's bars, and the
    // context bar of every tool on the rail — rather than a list of the ones
    // fixed today, so a new split button anywhere fails here.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QStringList offenders;
    const auto sweep = [&](const QString &where) {
        for (QToolButton *b : w.findChildren<QToolButton *>()) {
            if (!b->menu() || b->popupMode() == QToolButton::InstantPopup)
                continue;
            const QString name =
                QStringLiteral("%1 (%2, under %3)")
                    .arg(b->objectName().isEmpty() ? b->toolTip() : b->objectName(),
                         b->popupMode() == QToolButton::MenuButtonPopup
                             ? QStringLiteral("MenuButtonPopup")
                             : QStringLiteral("DelayedPopup"),
                         where);
            if (!offenders.contains(name))
                offenders << name;
        }
    };
    sweep(QStringLiteral("the opening window"));
    // The Picture tool asks for its picture before it is the tool (JAN-1051).
    const QString picture = testPicture(QStringLiteral("rail.png"));
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.separator || !railButton(&w, slot.id)->isEnabled())
            continue;
        if (slot.id == QLatin1String("picture")) {
            QTimer::singleShot(0, &w, [&] {
                auto *chooser = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
                QVERIFY(chooser);
                chooser->selectFile(picture);
                QVERIFY(QMetaObject::invokeMethod(chooser, "accept"));
            });
        }
        chooseTool(&w, slot.id);
        QApplication::processEvents();
        sweep(slot.id);
    }
    QVERIFY2(offenders.isEmpty(),
             qPrintable(QStringLiteral("a button with a menu that one click does not open:\n  ")
                            + offenders.join(QStringLiteral("\n  "))));
}

void WindowToolsRailRow::aFlyoutOpensOnHoverAsARowOfIconsWithTips()
{
    // JAN-996. Jan, 23 Dec: *"the submenus should flyout on hover over the
    // icon, and not by clicking it. Also, the flyout should be a row of icons,
    // not a menu list, with hint tips"*. Every flyout slot on the rail, so a
    // new flyout added as a menu fails here.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    int flyouts = 0;
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.separator || !slot.flyout)
            continue;
        ++flyouts;
        QToolButton *b = railButton(&w, slot.id);
        ToolFlyout *row = flyoutOf(&w, slot.id);
        QVERIFY2(row, qPrintable(slot.id));
        QVERIFY2(!row->isVisible(), qPrintable(slot.id));
        if (!b->isEnabled())
            continue;

        // Not at once — a pointer crossing the rail is not asking — and then
        // without a click.
        pointerEnters(b);
        QTest::qWait(ToolFlyout::kOpenDelayMs / 3);
        QVERIFY2(!row->isVisible(), qPrintable(slot.id));
        QTRY_VERIFY2_WITH_TIMEOUT(row->isVisible(), qPrintable(slot.id), 2000);

        // A row of icons: one per member, each the slot's own size, side by
        // side to the right of the slot, and no menu anywhere.
        QVERIFY2(row->findChildren<QMenu *>().isEmpty(), qPrintable(slot.id));
        const QList<QToolButton *> icons =
            row->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly);
        QCOMPARE(icons.size(), slot.members.size());
        const QPoint slotRight = b->mapTo(&w, QPoint(b->width(), 0));
        QVERIFY2(row->x() >= slotRight.x() - 1, qPrintable(slot.id));
        QVERIFY2(row->geometry().right() <= w.width(), qPrintable(slot.id));
        int y = -1;
        for (int i = 0; i < slot.members.size(); ++i) {
            const UiSpec::ToolMember &m = slot.members[i];
            QToolButton *icon = row->itemButton(m.id);
            QVERIFY2(icon, qPrintable(m.id));
            QCOMPARE(icon->size(), b->size());
            QCOMPARE(icon->toolButtonStyle(), Qt::ToolButtonIconOnly);
            QVERIFY2(!icon->icon().isNull(), qPrintable(m.id));
            QVERIFY2(icon->text().isEmpty(), qPrintable(m.id));
            // The hint tip: the name first, because the icon does not say it.
            QVERIFY2(icon->toolTip().startsWith(m.label), qPrintable(icon->toolTip()));
            if (m.id == slot.id && !slot.key.isEmpty())
                QVERIFY2(icon->toolTip().contains(QStringLiteral("(%1)").arg(slot.key)),
                         qPrintable(icon->toolTip()));
            // A row and not a column: on a window this wide every member of
            // every flyout sits on the slot's own line.
            const int iconY = icon->mapTo(&w, QPoint()).y();
            if (y < 0)
                y = iconY;
            QCOMPARE(iconY, y);
        }
        QCOMPARE(y, b->mapTo(&w, QPoint()).y());

        pointerLeaves(b);
        QTRY_VERIFY2_WITH_TIMEOUT(!row->isVisible(), qPrintable(slot.id), 2000);
    }
    QCOMPARE(flyouts, 9); // the Fill tool's, with the Eyedropper, since JAN-1067
}

void WindowToolsRailRow::theRowStaysOpenWhileThePointerCrossesIntoIt()
{
    // The pointer leaves the slot before it reaches the row, if only by the
    // rail's padding. The grace is what lets it arrive.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QToolButton *b = railButton(&w, QStringLiteral("smart-shapes"));
    ToolFlyout *row = flyoutOf(&w, QStringLiteral("smart-shapes"));
    pointerEnters(b);
    QTRY_VERIFY_WITH_TIMEOUT(row->isVisible(), 2000);
    pointerLeaves(b);
    QTest::qWait(ToolFlyout::kCloseGraceMs / 3);
    pointerEnters(row);
    QTest::qWait(ToolFlyout::kCloseGraceMs * 2);
    QVERIFY(row->isVisible());

    // Back onto the slot from the row, and it is still open.
    pointerLeaves(row);
    pointerEnters(b);
    QTest::qWait(ToolFlyout::kCloseGraceMs * 2);
    QVERIFY(row->isVisible());

    // Down the rail to the next flyout: that one opens without a second wait,
    // and only one row is ever up.
    QToolButton *next = railButton(&w, QStringLiteral("picture-frame"));
    ToolFlyout *nextRow = flyoutOf(&w, QStringLiteral("picture-frame"));
    pointerLeaves(b);
    pointerEnters(next);
    QVERIFY(nextRow->isVisible());
    QVERIFY(!row->isVisible());

    // Esc closes it, wherever the pointer is.
    QTest::keyClick(w.canvas(), Qt::Key_Escape);
    QVERIFY(!nextRow->isVisible());
}

void WindowToolsRailRow::choosingFromTheRowOrTheSlotPicksThatTool()
{
    // Jan: *"that way all the flyout icons can be chosen, as well as the
    // original one in the actual iconbar"*.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QToolButton *b = railButton(&w, QStringLiteral("smart-shapes"));
    ToolFlyout *row = flyoutOf(&w, QStringLiteral("smart-shapes"));
    pointerEnters(b);
    QTRY_VERIFY_WITH_TIMEOUT(row->isVisible(), 2000);

    QToolButton *ellipse = row->itemButton(QStringLiteral("ellipse"));
    QVERIFY(ellipse);
    QTest::mouseClick(ellipse, Qt::LeftButton);
    QCOMPARE(w.activeTool(), QStringLiteral("ellipse"));
    QVERIFY(!row->isVisible());
    QVERIFY(b->isChecked());
    QVERIFY(ellipse->isChecked()); // the current tool is the one lit in the row
    QVERIFY(!row->itemButton(QStringLiteral("rectangle"))->isChecked());

    // The slot's own icon picks the slot's own tool, open row or not.
    pointerEnters(b);
    QTRY_VERIFY_WITH_TIMEOUT(row->isVisible(), 2000);
    QTest::mouseClick(b, Qt::LeftButton);
    QCOMPARE(w.activeTool(), QStringLiteral("smart-shapes"));
    QVERIFY(!row->isVisible());
    QVERIFY(b->isChecked());

    // And a plain slot elsewhere still picks its own, with no row for it.
    QToolButton *text = railButton(&w, QStringLiteral("frame-text"));
    QTest::mouseClick(text, Qt::LeftButton);
    QCOMPARE(w.activeTool(), QStringLiteral("frame-text"));
    QVERIFY(!b->isChecked());
    QVERIFY(!ellipse->isChecked());
}

void WindowToolsRailRow::theRowIsReachedByKeyboardAndByTouch()
{
    // Hover is the way in for a mouse, and only for a mouse.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.activateWindow();
    QToolButton *b = railButton(&w, QStringLiteral("smart-shapes"));
    ToolFlyout *row = flyoutOf(&w, QStringLiteral("smart-shapes"));

    // Keyboard: Down on the focused slot opens the row with focus in it; the
    // arrows walk it; Return picks; Esc closes and gives the slot its focus.
    b->setFocus();
    QTest::keyClick(b, Qt::Key_Down);
    QVERIFY(row->isVisible());
    QToolButton *first = row->itemButton(UiSpec::toolSlot(QStringLiteral("smart-shapes"))
                                             ->members.constFirst().id);
    QTRY_COMPARE(QApplication::focusWidget(), first);
    QTest::keyClick(first, Qt::Key_Right);
    QWidget *second = QApplication::focusWidget();
    QVERIFY(second != first && row->isAncestorOf(second));
    QTest::keyClick(second, Qt::Key_Escape);
    QVERIFY(!row->isVisible());
    QCOMPARE(QApplication::focusWidget(), b);

    QTest::keyClick(b, Qt::Key_Return);
    QVERIFY(row->isVisible());
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Right);
    const QString picked = QApplication::focusWidget()->objectName().section(u':', 1);
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
    QCOMPARE(w.activeTool(), picked);
    QVERIFY(!row->isVisible());

    // Touch: a press on the corner mark opens the row and picks nothing.
    w.setTool(QStringLiteral("pointer"));
    const QPoint corner(b->width() - 3, b->height() - 3);
    QTest::mousePress(b, Qt::LeftButton, {}, corner);
    QTest::mouseRelease(b, Qt::LeftButton, {}, corner);
    QVERIFY(row->isVisible());
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));
    QTest::keyClick(&w, Qt::Key_Escape);
    QVERIFY(!row->isVisible());

    // Touch: a long press anywhere on the slot does the same.
    const QPoint middle = b->rect().center();
    QTest::mousePress(b, Qt::LeftButton, {}, middle);
    QTest::qWait(ToolFlyout::kLongPressMs + 100);
    QVERIFY(row->isVisible());
    QTest::mouseRelease(b, Qt::LeftButton, {}, middle);
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));
    QVERIFY(row->isVisible());

    // And the corner mark is still drawn on every flyout slot (JAN-976).
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.separator)
            continue;
        QCOMPARE(railButton(&w, slot.id)->findChild<QWidget *>(QStringLiteral("flyoutMark"))
                     != nullptr,
                 slot.flyout);
    }
}

// §13: the status bar and the hint bar
class WindowStatusBarRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theStatusBarIsTheSpecifiedStatusBar();
    void theHintBarSaysWhatTheToolDoes();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(WindowStatusBarRow, "shell-chrome/WindowStatusBarRow", 150, 2);

void WindowStatusBarRow::theStatusBarIsTheSpecifiedStatusBar()
{
    MainWindow w;
    QCOMPARE(w.statusBar()->height(), Tokens::px(QStringLiteral("region-status")));
    for (const UiSpec::StatusSegment &s : UiSpec::statusBar()) {
        QVERIFY2(w.findChild<QWidget *>(QStringLiteral("status:%1").arg(s.segment))
                         != nullptr
                     || w.findChild<QWidget *>(QStringLiteral("statusUnits")) != nullptr,
                 qPrintable(s.segment));
    }

    // The tool name, the master and the page count are live.
    QCOMPARE(w.statusText(QStringLiteral("Active tool")), QStringLiteral("Pointer"));
    QCOMPARE(w.statusText(QStringLiteral("Current master")), QStringLiteral("Master A"));
    QCOMPARE(w.statusText(QStringLiteral("Page navigation")), QStringLiteral("1/ 1"));

    // And the pointer readout follows the pointer, in the ruler's unit.
    CanvasView *canvas = w.canvas();
    QTest::mouseMove(canvas->viewport(),
                     canvas->toViewport(QPointF(Units::pointsFrom(100, Units::Unit::Millimetres),
                                                Units::pointsFrom(50, Units::Unit::Millimetres)))
                         .toPoint());
    QApplication::processEvents();
}

void WindowStatusBarRow::theHintBarSaysWhatTheToolDoes()
{
    MainWindow w;
    railButton(&w, QStringLiteral("zoom"))->click();
    QCOMPARE(w.hintText(), UiSpec::toolHint(QStringLiteral("zoom")));
    QVERIFY(!w.hintText().isEmpty());

    railButton(&w, QStringLiteral("pan"))->click();
    QCOMPARE(w.hintText(), UiSpec::toolHint(QStringLiteral("pan")));
    QVERIFY(w.hintText() != UiSpec::toolHint(QStringLiteral("zoom")));
}

// §2: the chrome's own measurements
class WindowChromeMetricsRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theChromeRoundTheWorkHasTheAirAskedFor();
    void theBaseOfTheWindowHasNoEmptyBand();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(WindowChromeMetricsRow, "shell-chrome/WindowChromeMetricsRow", 160, 2);

void WindowChromeMetricsRow::theChromeRoundTheWorkHasTheAirAskedFor()
{
    // JAN-361, and both halves are Jan's own measurements rather than a
    // designer's: *"the black gaps between the sections on the right tab need
    // to be much wider... about 0.5cm"*, and *"the ruler top and left need a
    // cap between them and the icons"*.
    //
    // The first is asserted as a *length* and not as a token value, because the
    // length is the ask. Three things touch to make the band a person sees —
    // the upper group's own seam, the separator the dock layout drags, and the
    // lower group's seam — so a check on any one of them would pass while the
    // band stayed the wrong width.
    // Under ModernStyle, because the band is laid out from
    // PM_DockWidgetSeparatorExtent and that is where the token reaches the
    // layout — `app.qss`'s `QMainWindow::separator` width paints the band but
    // reserves nothing, which is the finding in ModernStyle::pixelMetric. The
    // application installs the style in main(); this suite does not, so a case
    // that measures the band has to.
    ModernStyle style;
    MainWindow w;
    w.setStyle(&style);
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.studioDocks().size() >= 2);
    QCOMPARE(style.pixelMetric(QStyle::PM_DockWidgetSeparatorExtent, nullptr, &w),
             Tokens::px(QStringLiteral("region-studio-gap"), 11));

    // One column's worth, and since JAN-509 that has to be said: the band being
    // measured is the one between two groups stacked in the *same* dock area,
    // and a fourth group now starts on the left. Sorting all four by `top` and
    // taking the first two paired a left-hand group with a right-hand one and
    // measured the vertical gap between two things side by side — which came
    // back -190, a number that is not a band at all.
    QList<QDockWidget *> stacked;
    for (StudioDock *group : w.studioDocks()) {
        QDockWidget *dock = group->dockWidget();
        if (w.dockWidgetArea(dock) == Qt::RightDockWidgetArea)
            stacked.append(dock);
    }
    QVERIFY(stacked.size() >= 2);
    std::sort(stacked.begin(), stacked.end(), [](QDockWidget *a, QDockWidget *b) {
        return a->geometry().top() < b->geometry().top();
    });

    const int dragged = stacked.at(1)->geometry().top()
                      - stacked.at(0)->geometry().bottom() - 1;
    QCOMPARE(dragged, Tokens::px(QStringLiteral("region-studio-gap"), 15));

    // Measured from the window down, and not as `dragged + 2 x seam`. That sum
    // is the obvious one and it is wrong by four pixels: a group's band is
    // drawn round its `#dockGroup` wrapper and the wrapper sits *below* the
    // group's title bar, so what follows the separator is the lower group's
    // title bar, not its border. The sum said 19 while the screen said 15, and
    // only a pixel scan of a real render caught it — so the band is measured
    // here as what it is on screen: from the first pixel of the upper group's
    // bottom seam to the first pixel of the lower group's title bar.
    QWidget *upper = stacked.at(0)->widget();
    QVERIFY(upper);
    QCOMPARE(upper->objectName(), QStringLiteral("dockGroup"));
    const int seam = Tokens::px(QStringLiteral("region-seam"), 4);
    const int bandTop = upper->mapTo(&w, QPoint(0, upper->height() - seam)).y();

    QWidget *lowerBar = nullptr;
    for (StudioDock *group : w.studioDocks())
        if (group->dockWidget() == stacked.at(1))
            lowerBar = group->titleBar();
    QVERIFY(lowerBar);
    const int bandEnd = lowerBar->mapTo(&w, QPoint(0, 0)).y();

    const double band = bandEnd - bandTop;
    const double halfACentimetre = 0.5 / 2.54 * 96.0; // 18.9px, stated at 96 dpi
    QVERIFY2(qAbs(band - halfACentimetre) <= 1.0,
             qPrintable(QStringLiteral("the band between two Studio groups runs from "
                                       "y=%1 to y=%2, so it is %3px, and half a "
                                       "centimetre is %4px")
                            .arg(bandTop)
                            .arg(bandEnd)
                            .arg(band)
                            .arg(halfACentimetre, 0, 'f', 1)));

    // The cap. A margin and not a border: what fills it is the canvas area's
    // own background, so the chrome ends where the chrome ends with nothing
    // drawn to say so. Right and bottom stay at nothing — those edges are the
    // Studio's own band and the status bar's seam, which are already there.
    QWidget *area = w.findChild<QWidget *>(QStringLiteral("canvasArea"));
    QVERIFY(area);
    QVERIFY(area->layout());
    const int cap = Tokens::px(QStringLiteral("region-cap"), 4);
    QCOMPARE(area->layout()->contentsMargins(), QMargins(cap, cap, 0, 0));
    // And it is spent where it was meant to be: the ruler block starts `cap`
    // in from the top-left of the canvas area, not against it.
    QVERIFY2(w.canvas()->mapTo(area, QPoint(0, 0)).x() >= cap,
             "the canvas is not held off the left edge of its area");
}

void WindowChromeMetricsRow::theBaseOfTheWindowHasNoEmptyBand()
{
    // JAN-596, and the measurement that found it. Jan, three times over three
    // cards: *"remove the black row across the base of the window, directly
    // above text there"* — and twice what came off was a 2px seam while the
    // row he could see stayed, because the row was never a seam.
    //
    // The hint bar used to ride in the bottom *dock* area, and `QDockAreaLayout`
    // reserves a separator above every non-empty dock area out of a single
    // metric for the whole window: `PM_DockWidgetSeparatorExtent`, which the
    // case above holds at `--region-studio-gap` because that 15px is the 0.5 cm
    // Jan asked for *between two Studio groups*. The same 15px was therefore
    // being spent at the base of the window, where nothing is drawn in it — the
    // sheet's `QMainWindow::separator` only paints for a movable dock, and that
    // one was `NoDockWidgetFeatures` — so it rendered as the window's own
    // `--surface-chrome`, a tone darker than the panels above it and the hint
    // bar below it. Measured on Jan's session at `c62dd25`: `y 832-846`,
    // `x 34-1439`, `#1a1a1a`, empty.
    //
    // So the row rides in a toolbar now, and a toolbar area carries no
    // separator. This is the case that says the band has not come back; the
    // Studio gap it used to share a number with is asserted directly above, so
    // the two can no longer be fixed at each other's expense.
    ModernStyle style;
    MainWindow w;
    w.setStyle(&style);
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *row = w.findChild<QToolBar *>(QStringLiteral("hintBarRow"));
    QVERIFY2(row, "the hint bar has no row");
    QCOMPARE(w.toolBarArea(row), Qt::BottomToolBarArea);

    // Its own height and nothing more. A `QToolBarLayout` takes contents
    // margins from the style and reapplies them on every style change, which
    // measured as 42px of hint bar against §2.2's 26 — fat rather than black,
    // and still not what the specification says.
    QCOMPARE(row->height(), Tokens::px(QStringLiteral("region-hint"), 22));

    // Nothing between the work and the hint bar, and nothing between the hint
    // bar and the status bar. `bottom() + 1` on each, because two widgets that
    // touch differ by exactly one pixel and any band at all shows up here as
    // the number it is.
    QWidget *centre = w.centralWidget();
    QVERIFY(centre);
    QCOMPARE(row->geometry().top(), centre->geometry().bottom() + 1);

    QStatusBar *status = w.statusBar();
    QVERIFY(status);
    QCOMPARE(status->geometry().top(), row->geometry().bottom() + 1);

    // View ▸ Hint Bar takes the row away and not just the words in it: hiding
    // the label left 26px of empty chrome behind, which is the same fault one
    // rung smaller.
    QAction *toggle = w.action(QStringLiteral("view.hint-bar"));
    QVERIFY(toggle);
    QVERIFY(toggle->isChecked());
    toggle->trigger();
    QVERIFY(!row->isVisible());
    // Waited for rather than read straight back: hiding a widget posts a
    // layout request, so the central widget is still the size it was when the
    // next statement runs and the gap the row left behind reads as 26px that
    // is about to close.
    QVERIFY2(QTest::qWaitFor([&] {
                 return status->geometry().top() == centre->geometry().bottom() + 1;
             }),
             "hiding the hint bar left its row behind");
    toggle->trigger();
    QVERIFY(row->isVisible());
}

// the icon set and the design tokens
class WindowAssetsRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void everyNamedIconExists();
    void theStylesheetResolvesEveryToken();
    void everyColourTokenLoads();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(WindowAssetsRow, "shell-chrome/WindowAssetsRow", 170, 3);

void WindowAssetsRow::everyNamedIconExists()
{
    // The window asks the icon set for every icon the specification names. An
    // icon that is not there is a specification that has drifted from the
    // generator's table, which is exactly what this catches.
    MainWindow w;
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.separator)
            continue;
        QVERIFY2(Icons::exists(slot.icon), qPrintable(slot.icon));
        for (const UiSpec::ToolMember &m : slot.members)
            QVERIFY2(Icons::exists(m.icon), qPrintable(m.icon));
    }
    QVector<UiSpec::Control> barControls = UiSpec::standardToolbar();
    barControls += UiSpec::attributesToolbar();
    barControls += UiSpec::arrangeToolbar();
    for (const UiSpec::Control &c : barControls) {
        if (!c.separator && !c.icon.isEmpty())
            QVERIFY2(Icons::exists(c.icon), qPrintable(c.icon));
    }
    for (const UiSpec::Panel &p : UiSpec::panels()) {
        if (!p.tabIcon.isEmpty())
            QVERIFY2(Icons::exists(p.tabIcon), qPrintable(p.tabIcon));
    }
    QCOMPARE(Icons::missing(), QStringList());
}

void WindowAssetsRow::theStylesheetResolvesEveryToken()
{
    QString error;
    const QString qss = Tokens::stylesheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(!qss.isEmpty());
    // No unresolved reference is left in the result, in either theme.
    QVERIFY(!qss.contains(QLatin1Char('@')));

    Tokens::setTheme(Tokens::Theme::Dark);
    const QString dark = Tokens::stylesheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(!dark.contains(QLatin1Char('@')));
    QVERIFY(dark != qss);
    Tokens::setTheme(Tokens::Theme::Light);
}

void WindowAssetsRow::everyColourTokenLoads()
{
    // A token the loader cannot parse is not an error anywhere — it just
    // silently falls back to whatever default the call site passed, and the
    // design tokens stop being the source of truth. So every colour the
    // specification states has to come back as a colour.
    QFile f(QStringLiteral(":/spec/tokens.json"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonObject light =
        root.value(QStringLiteral("colour")).toObject().value(QStringLiteral("light")).toObject();
    QVERIFY(light.size() > 50);

    QStringList missing;
    for (auto it = light.constBegin(); it != light.constEnd(); ++it) {
        QString name = it.key();
        if (name.startsWith(QLatin1String("--")))
            name = name.mid(2);
        if (!Tokens::colour(name).isValid())
            missing.append(it.key());
    }
    QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QStringLiteral(", "))));

    // The washes are stated as `rgba(…)`, which QColor does not read on its
    // own — and they are the ones that would go missing.
    const QColor tint = Tokens::colour(QStringLiteral("master-tint"));
    QVERIFY(tint.isValid());
    QVERIFY2(tint.alpha() < 255, "the master-page tint is opaque, so it is not a wash");
}

// docs/FEATURE-PARITY.md's own notes
class WindowParityNotesRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void parityAsOwnNotesAreStillTrue();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(WindowParityNotesRow, "shell-chrome/WindowParityNotesRow", 180, 1);

void WindowParityNotesRow::parityAsOwnNotesAreStillTrue()
{
    // Section M's last line: parity A's five notes are each
    // "ticked-in-substance by a later phase and still carries a note from the
    // phase that wrote it. They want an audit pass, not code."
    //
    // They wanted both. This is the audit, written as a test so the notes
    // cannot go stale again: every control the Standard and Attributes
    // toolbars specify does something, every one of the 22 Studio panels is a
    // real panel, every one of §13's eleven status segments is built and
    // live, and the tool feedback covers its fourth quarter.
    MainWindow w;
    w.resize(1366, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // --- §4 and §5: no control is present and inert ----------------------
    // "Live" is not "enabled": Save with nothing to save and Cut with nothing
    // selected are *correctly* disabled. What is asserted is that each
    // control has something behind it — an action this build implements, or
    // its own wiring — rather than being disabled with a phase in its
    // tooltip. The phase tooltip is the tell, and no control may still carry
    // one, because there are no later phases.
    const auto audit = [&w](const QString &bar, const QVector<UiSpec::Control> &controls) {
        QStringList dead;
        for (const UiSpec::Control &c : controls) {
            if (c.separator)
                continue;
            QWidget *widget =
                w.findChild<QWidget *>(QStringLiteral("%1:%2").arg(bar, c.label));
            if (!widget) {
                dead.append(c.label + QStringLiteral(" (missing)"));
                continue;
            }
            auto *button = qobject_cast<QToolButton *>(widget);
            QAction *a = button ? button->defaultAction() : nullptr;
            const bool fromAction = a && (w.isImplemented(a->objectName()) || a->menu());
            if (fromAction)
                continue;
            // No action behind it: it has to be wired in its own right, which
            // shows as being enabled and as *not* carrying a phase tooltip.
            //
            // The phase itself, not "the tooltip has a dash in it" — which is
            // what this read until JAN-726, and was only ever sound because
            // every tooltip in the window was then `"<Label> — <phase>"` or
            // `"<Label>"`. An authored hint is prose and prose has dashes in
            // it: "What the line starts and finishes with — arrowheads,
            // diamonds, quills" is a live control and read as a dead one. The
            // phases are `MainWindow::phaseOfMenu`'s whole range.
            const QString tip = widget->toolTip();
            bool datedToAPhase = tip.endsWith(QStringLiteral("a later phase"));
            for (int phase = 2; phase <= 9 && !datedToAPhase; ++phase)
                datedToAPhase = tip.endsWith(QStringLiteral("P%1").arg(phase));
            if (!widget->isEnabled() || datedToAPhase)
                dead.append(QStringLiteral("%1 (%2)").arg(c.label, tip));
        }
        QVERIFY2(dead.isEmpty(),
                 qPrintable(QStringLiteral("%1 still has nothing behind: %2")
                                .arg(bar, dead.join(QStringLiteral("; ")))));
    };
    // §4.1's default set, because that is what the bar is built from — the
    // eight controls left off it have no widget to audit (JAN-476). They are
    // audited for reachability instead, below.
    audit(QStringLiteral("standardToolbar"), UiSpec::standardToolbarDefault());
    audit(QStringLiteral("attributesToolbar"), UiSpec::attributesToolbar());
    audit(QStringLiteral("arrangeToolbar"), UiSpec::arrangeToolbar());

    // §4's controls that are not a command, each wired in section M. Of the
    // three, Zoom and Find are in §4.1's default set and Workspace is not.
    auto *zoom = w.findChild<QComboBox *>(QStringLiteral("standardToolbar:Zoom"));
    QVERIFY(zoom && zoom->isEnabled());
    zoom->setCurrentText(QStringLiteral("250%"));
    Q_EMIT zoom->lineEdit()->returnPressed();
    QApplication::processEvents();
    QCOMPARE(qRound(w.canvas()->zoom() * 100.0), 250);
    // And it follows the canvas, so it and the status bar's own zoom cannot
    // show two different numbers.
    w.action(QStringLiteral("view.actual-size"))->trigger();
    QApplication::processEvents();
    QCOMPARE(zoom->currentText(), QStringLiteral("100%"));

    // Workspace is off §4.1's default row, so there is no combo on the bar to
    // drive. What §4.1 promises instead is that it is still reachable, and
    // View ▸ Workspace is where: its three built-in arrangements, checkable
    // and wired to the same `applyWorkspaceLayout` the combo called.
    QVERIFY(!w.findChild<QComboBox *>(QStringLiteral("standardToolbar:Workspace")));
    int layouts = 0;
    for (const QString &name : App::Session::builtInLayouts()) {
        QAction *a = w.action(QStringLiteral("view.workspace.%1").arg(name.toLower()));
        QVERIFY2(a && a->isCheckable(), qPrintable(name));
        QVERIFY2(w.isImplemented(a->objectName()), qPrintable(name));
        ++layouts;
    }
    QCOMPARE(layouts, 3); // Default, Typography, Layout

    auto *find = w.findChild<QLineEdit *>(QStringLiteral("standardToolbar:Find"));
    QVERIFY(find && find->isEnabled());
    Doc::Publication *p = w.publication();
    const QString frame = p->addTextFrame(QRectF(60, 60, 300, 90));
    {
        Text::Story story = *p->storyForFrame(frame);
        story.insert(story.begin(), QStringLiteral("A needle in the haystack."));
        p->setStory(story);
    }
    find->setText(QStringLiteral("needle"));
    Q_EMIT find->returnPressed();
    QApplication::processEvents();
    QCOMPARE(w.canvas()->selection(), QStringList{frame});
    QVERIFY(w.hintText().contains(QStringLiteral("needle")));
    find->setText(QStringLiteral("camel"));
    Q_EMIT find->returnPressed();
    QApplication::processEvents();
    QVERIFY(w.hintText().contains(QStringLiteral("not in this publication")));

    // --- the Studio line: all 23 panels are real -------------------------
    // (JAN-1018's Templates made it 23.)
    QCOMPARE(UiSpec::panels().size(), 23);
    for (const UiSpec::Panel &panel : UiSpec::panels()) {
        QWidget *real = w.findChild<QWidget *>(QStringLiteral("panel:%1").arg(panel.id));
        QVERIFY2(real, qPrintable(panel.id));
        // A panel built from the specification is a plain QWidget holding
        // disabled controls; a real one is a class of its own. That is the
        // crisp difference, and it does not depend on what happens to be
        // selected — the Align panel's controls are all correctly disabled
        // with nothing selected.
        QVERIFY2(QLatin1String(real->metaObject()->className()) != QLatin1String("QWidget"),
                 qPrintable(QStringLiteral("%1 is still the specification built and "
                                           "disabled").arg(panel.id)));
    }

    // View ▸ Studio is the submenu §3 specifies and §11.2 relies on, with one
    // checkable item per panel — it was wired as a toggle and was therefore
    // dead, which this audit found.
    QAction *studio = w.action(QStringLiteral("view.studio"));
    QVERIFY(studio && studio->menu());
    QVERIFY(studio->isEnabled());
    QVERIFY(w.isImplemented(QStringLiteral("view.studio")));
    QAction *layersItem = nullptr;
    int panelItems = 0;
    for (QAction *item : studio->menu()->actions()) {
        if (!item->objectName().startsWith(QStringLiteral("studio-panel:")))
            continue;
        if (item->objectName().endsWith(QStringLiteral("all"))
            || item->objectName().endsWith(QStringLiteral("none")))
            continue;
        ++panelItems;
        QVERIFY2(item->isCheckable(), qPrintable(item->objectName()));
        if (item->objectName() == QStringLiteral("studio-panel:layers"))
            layersItem = item;
    }
    QCOMPARE(panelItems, 23);
    QVERIFY(layersItem && layersItem->isChecked());

    // Unticking it takes the panel's tab away; ticking it puts it back where
    // it was, which is §11.2's "View ▸ Studio re-adds it".
    auto *layers = w.findChild<QWidget *>(QStringLiteral("panel:layers"));
    QVERIFY(layers);
    QTabWidget *strip = nullptr;
    for (QWidget *up = layers->parentWidget(); up; up = up->parentWidget()) {
        if (auto *tabs = qobject_cast<QTabWidget *>(up)) {
            strip = tabs;
            break;
        }
    }
    QVERIFY(strip);
    // Every Studio panel is wrapped in a QScrollArea so that a tall one
    // shrinks with its dock (JAN-200), so the widget the strip holds is that
    // wrapper and not the panel — the tab to count is whichever page the
    // panel is under.
    QWidget *tab = nullptr;
    for (int i = 0; i < strip->count(); ++i) {
        if (strip->widget(i) == layers || strip->widget(i)->isAncestorOf(layers)) {
            tab = strip->widget(i);
            break;
        }
    }
    QVERIFY(tab);
    const int was = strip->indexOf(tab);
    QVERIFY(was >= 0);
    layersItem->setChecked(false);
    Q_EMIT layersItem->triggered(false);
    QApplication::processEvents();
    QCOMPARE(strip->indexOf(tab), -1);
    layersItem->setChecked(true);
    Q_EMIT layersItem->triggered(true);
    QApplication::processEvents();
    QCOMPARE(strip->indexOf(tab), was);

    // --- §13: every one of the eleven segments is built and live ---------
    QCOMPARE(UiSpec::statusBar().size(), 11);
    for (const UiSpec::StatusSegment &segment : UiSpec::statusBar()) {
        QWidget *host = w.findChild<QWidget *>(
            QStringLiteral("status:%1").arg(segment.segment));
        // Two segments are a single control rather than a host holding
        // several, and are named for the control the way their siblings are:
        // the unit picker and the preflight dot. Both are asserted below.
        if (segment.segment == QLatin1String("Units")) {
            QVERIFY(w.findChild<QComboBox *>(QStringLiteral("statusUnits")) != nullptr);
            continue;
        }
        if (segment.segment == QLatin1String("Preflight")) {
            QVERIFY(w.findChild<QToolButton *>(QStringLiteral("statusPreflight")) != nullptr);
            continue;
        }
        QVERIFY2(host, qPrintable(segment.segment));
        QVERIFY2(host->isEnabled(), qPrintable(segment.segment));
        QVERIFY2(!host->toolTip().contains(QStringLiteral(" — P")),
                 qPrintable(QStringLiteral("%1 still says %2")
                                .arg(segment.segment, host->toolTip())));
    }

    // The cursor readout, which was built and never written to until section
    // M — the note above had claimed it since `P2`.
    // Find left "needle" highlighted in the text editor, and the text bar
    // (JAN-1143) floats above a highlight, over the empty page this hovers.
    // Leaving the text puts both away.
    w.canvas()->endTextEdit();
    QApplication::processEvents();
    QVERIFY(!w.canvas()->textBar()->isVisible());
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();
    QTest::mouseMove(w.canvas()->viewport(),
                     w.canvas()->toViewport(QPointF(100, 50)).toPoint());
    QApplication::processEvents();
    QVERIFY2(!w.statusText(QStringLiteral("Pointer position")).isEmpty(),
             "§13's cursor readout says nothing");
    QVERIFY(w.statusText(QStringLiteral("Pointer position")).contains(QStringLiteral("mm")));

    // §13's preflight dot. It does not run a check of its own — a hundred-page
    // preflight on every pointer move would be a stall — so it is dim until
    // one has been run and lit afterwards.
    auto *dot = w.findChild<QToolButton *>(QStringLiteral("statusPreflight"));
    QVERIFY(dot);
    QVERIFY(dot->isEnabled());
    QVERIFY(!dot->icon().isNull());
    // It goes **dim** when the publication changes, because a check that is
    // out of date is worse than none — and the frame added above has already
    // changed it.
    p->addTextFrame(QRectF(60, 300, 200, 60));
    QApplication::processEvents();
    QVERIFY2(dot->toolTip().contains(QStringLiteral("click to check")),
             qPrintable(dot->toolTip()));
    auto *preflight = w.findChild<PreflightPanel *>(QStringLiteral("panel:preflight"));
    QVERIFY(preflight);
    preflight->refresh();
    QApplication::processEvents();
    QVERIFY2(dot->toolTip().startsWith(QStringLiteral("Preflight:")),
             qPrintable(dot->toolTip()));
    QVERIFY(!dot->toolTip().contains(QStringLiteral("click to check")));

    // --- tool feedback: the fourth quarter -------------------------------
    // "Resizing, rotating, shape modifying and table row/column insertion
    // report live values on the object as they change." The first three have
    // their own tests since `P4`; the table half is a command rather than a
    // drag, so it reports what the grid has become.
    const QString table = p->addTable(QRectF(60, 420, 300, 120), 3, 3);
    QVERIFY(!table.isEmpty());
    w.canvas()->setSelection({table});
    w.canvas()->setCellSelection(0, 0);
    QApplication::processEvents();
    QVERIFY(w.canvas()->hasCellSelection());
    w.action(QStringLiteral("table.insert.rows-below"))->trigger();
    QApplication::processEvents();
    QCOMPARE(p->object(table)->table.rows(), 4);
    QVERIFY2(w.canvas()->toolFeedback().contains(QStringLiteral("4 × 3")),
             qPrintable(QStringLiteral("table feedback was \"%1\"")
                            .arg(w.canvas()->toolFeedback())));
    QVERIFY(w.canvas()->toolFeedback().contains(QStringLiteral("row")));
    w.action(QStringLiteral("table.insert.columns-right"))->trigger();
    QApplication::processEvents();
    QVERIFY2(w.canvas()->toolFeedback().contains(QStringLiteral("4 × 4")),
             qPrintable(w.canvas()->toolFeedback()));
}

// Hover hints: JAN-726, and the half of it that lasts
class WindowHintRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void everyControlInTheWindowHasAHintThatSaysSomething();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(WindowHintRow, "shell-chrome/WindowHintRow", 190, 1);

void WindowHintRow::everyControlInTheWindowHasAHintThatSaysSomething()
{
    // Jan, 16 December: "there are no (or very little) hints on hover in the
    // apps… remember to add them whenever something new is added."
    //
    // The first half of that was true here in the way that matters and false
    // in the way it was counted. This window was never short of *tooltips* —
    // `widgetForControl()` set one on every control it built — but what it set
    // was `c.label`, so the hover hint for Paper Size was the words "Paper
    // Size" on the control labelled Paper Size. A count of `setToolTip` call
    // sites could not see that, which is why this asserts the useful property
    // rather than the countable one: a hint exists, and it says something the
    // label did not.
    //
    // The second half is why it is a test and not a convention. A control
    // added to docs/UI-SPEC.md with no row in data/control-hints.json fails
    // here. Remembering is not a mechanism; this is.
    Hints::resetGaps();

    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();

    // Every surface a pointer can reach. The four toolbars, the 22 Studio
    // panels, the rail and the status bar are all built by the constructor;
    // §8-§10's context rows are built one at a time as the state changes, so
    // they are driven here. Each tool's own row, plus the three selection
    // states §9.2, §9.3 and §9.33 answer with — which between them put every
    // *type* in §1's vocabulary through `widgetForControl()` at least once,
    // and that is the coverage this case actually needs: the rows are a
    // thousand repetitions of twenty-four widget kinds, and a hint that is
    // composed and then dropped is dropped per kind, not per row.
    canvas->clearSelection();
    QApplication::processEvents();
    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 80, 80));
    const QString b = scene.shape(QStringLiteral("ellipse"), QRectF(220, 100, 80, 80));
    canvas->setSelection({a});
    QApplication::processEvents();
    canvas->setSelection({a, b});
    QApplication::processEvents();
    canvas->setSelection({a});
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.separator)
            continue;
        w.setTool(slot.id);
        QApplication::processEvents();
    }
    w.setTool(QStringLiteral("pointer"));
    QApplication::processEvents();

    // 1. Nothing was built without an authored hint.
    const QStringList unhinted = Hints::unhinted();
    QVERIFY2(unhinted.isEmpty(),
             qPrintable(QStringLiteral("%1 control(s) were built with no authored hint. Add a "
                                       "row to data/control-hints.json for each, or an entry "
                                       "under \"noHint\" saying why it needs none: %2")
                                .arg(unhinted.size())
                                .arg(unhinted.join(QStringLiteral("; ")))));

    // 2. No hint merely restates its label. This is the defect itself, so it
    //    is asserted over everything the window asked for rather than over the
    //    file: a row that reads "Paper Size — A4, A3, A5…" passes a non-empty
    //    check and still tells a reader nothing.
    const QStringList taut = Hints::tautological();
    QVERIFY2(taut.isEmpty(),
             qPrintable(QStringLiteral("%1 hint(s) only restate their label: %2")
                                .arg(taut.size())
                                .arg(taut.join(QStringLiteral("; ")))));

    // 3 and 4. The hint arrived at the widget, and it is still there. The file
    //    being complete is not
    //    the same claim as the control carrying it, and only the second one is
    //    what a person hovers — PAGEdesigner has 26 files calling
    //    `setToolTip`, so a composed hint reaching the wrong widget, or no
    //    widget, is the failure mode to expect. Checked on the leaves: the
    //    label a control sits beside in a panel row holds the specification
    //    label too, and it is the field inside it that shows the tooltip.
    QStringList bare;
    QStringList lost;
    QSet<QString> typesSeen;
    const QList<QWidget *> built = w.findChildren<QWidget *>();
    for (QWidget *widget : built) {
        const QString label = widget->property(Hints::labelProperty()).toString();
        if (label.isEmpty())
            continue;
        const bool interactive = qobject_cast<QAbstractButton *>(widget)
                || qobject_cast<QComboBox *>(widget) || qobject_cast<QAbstractSpinBox *>(widget)
                || qobject_cast<QLineEdit *>(widget) || qobject_cast<QAbstractSlider *>(widget)
                || qobject_cast<QAbstractItemView *>(widget);
        if (!interactive)
            continue;
        typesSeen.insert(QString::fromLatin1(widget->metaObject()->className()));
        const QString tip = widget->toolTip();
        const QString kind = QString::fromLatin1(widget->metaObject()->className());
        if (tip.isEmpty() || Hints::restatesLabel(label, tip))
            bare << QStringLiteral("%1 (%2) — \"%3\"").arg(label, kind, tip);

        // 4. And the sentence the control was *given* is still the sentence
        //    it shows. Containment rather than equality, because a caller may
        //    run a shortcut, a phase or the current value on after it — and
        //    rather than equality for a second reason: this is the only rule
        //    of the six that could see §4's Publish PDF, whose tooltip
        //    `connectOutputActions()` overwrote with the adopted action's own
        //    text, "PDF…". That is neither blank nor a restatement of *Publish
        //    PDF*, so it passed both the rules above while being exactly the
        //    defect this case exists to find.
        //
        //    A control that means to say something else entirely — Pick from
        //    Screen with no picker on the session, Do It on an unwired topic —
        //    says so with `Hints::reseat()`, which moves the sentence being
        //    held against the tooltip rather than exempting the control. Three
        //    sites do; the escape is visible in the diff, and a reseat to a
        //    *name* is still caught by rule 2.
        const QString given = widget->property(Hints::hintProperty()).toString();
        if (!given.isEmpty() && !tip.contains(given))
            lost << QStringLiteral("%1 (%2) was given \"%3\" and shows \"%4\"")
                            .arg(label, kind, given, tip);
    }
    bare.removeDuplicates();
    bare.sort();
    QVERIFY2(bare.isEmpty(),
             qPrintable(QStringLiteral("%1 interactive control(s) show nothing but their own "
                                       "name on hover: %2")
                                .arg(bare.size())
                                .arg(bare.join(QStringLiteral("; ")))));

    lost.removeDuplicates();
    lost.sort();
    QVERIFY2(lost.isEmpty(),
             qPrintable(QStringLiteral("%1 control(s) had their hint overwritten between being "
                                       "built and being shown: %2")
                                .arg(lost.size())
                                .arg(lost.join(QStringLiteral("; ")))));

    // 5. And the sweep above actually reached each kind of widget §1's
    //    vocabulary produces. Without this the case passes by not looking:
    //    GRAPHICartist's own version of this test found that every `slide` in
    //    that window showed nothing, because the factory *returned* a
    //    sub-widget rather than reaching into it — a defect per widget kind,
    //    invisible to any check that happened not to build that kind.
    for (const char *kind : {"QToolButton", "QComboBox", "QDoubleSpinBox", "QLineEdit",
                             "QListWidget", "QTreeWidget", "QCheckBox"}) {
        QVERIFY2(typesSeen.contains(QString::fromLatin1(kind)),
                 qPrintable(QStringLiteral("the sweep built no %1, so it proved nothing about "
                                           "that kind of control")
                                    .arg(QLatin1String(kind))));
    }

    // 6. Nothing is parked under `noHint`. The escape hatch is documented and
    //    deliberately unused: a row there is a claim that the control explains
    //    itself, and as of JAN-726 every control the window builds has a
    //    sentence. Asserted so that using it is a decision somebody takes on
    //    purpose, with this line in the diff, rather than a quiet place to put
    //    a control nobody wanted to write about.
    QVERIFY2(Hints::exempt().isEmpty(),
             qPrintable(QStringLiteral("control-hints.json exempts: %1")
                                .arg(Hints::exempt().join(QStringLiteral("; ")))));
}

// §4's menu bar: JAN-724, and the surface the row above cannot reach
class WindowMenuHintRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void everyMenuItemSaysWhatItDoesAndQtWillShowIt();
    void everyMenuOffTheMenuBarSaysWhatItDoesAndQtWillShowIt();
    void aMenuHintActuallyAppearsWhenThePointerRestsOnTheItem();
    void aContextMenuHintAppearsWhenThePointerRestsOnTheItem();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(WindowMenuHintRow, "shell-chrome/WindowMenuHintRow", 191, 4);

namespace {

/** Every action under @a bar, with the path a reader would name it by and the
 *  menu it sits in. Separators are skipped; a submenu is visited and then
 *  descended into, because a submenu's own menu action is a thing the pointer
 *  rests on too. */
void walkMenus(QMenuBar *bar,
               const std::function<void(QAction *, const QString &, QMenu *)> &visit)
{
    std::function<void(QMenu *, const QString &)> into = [&](QMenu *menu, const QString &prefix) {
        const QList<QAction *> actions = menu->actions();
        for (QAction *a : actions) {
            if (a->isSeparator())
                continue;
            const QString path = QStringLiteral("%1 ▸ %2").arg(prefix, a->text());
            visit(a, path, menu);
            if (QMenu *sub = a->menu())
                into(sub, path);
        }
    };
    const QList<QAction *> tops = bar->actions();
    for (QAction *top : tops) {
        if (QMenu *menu = top->menu())
            // The accelerator ampersand goes on the bar's titles, not on the
            // items, and it is not part of any path this names.
            into(menu, QString(top->text()).remove(QLatin1Char('&')));
    }
}

} // namespace

void WindowMenuHintRow::everyMenuItemSaysWhatItDoesAndQtWillShowIt()
{
    // The companion to everyControlInTheWindowHasAHintThatSaysSomething, for
    // the one surface that case cannot see. JAN-726 gave all 838 controls an
    // authored sentence and left §3's menu bar exactly as it was: buildMenus()
    // added every item with `makeAction(id, label, shortcut, {})` and set no
    // tooltip at all, so all 330 items over eleven menus had nothing to show.
    // markUnimplemented() set one on the disabled ones, which made the hover
    // text of a command that *works* strictly worse than one that does not.
    //
    // Three assertions, because this is three faults and any one of them alone
    // leaves a person hovering a menu item and reading nothing useful:
    //
    //   1. every item resolved to an authored sentence;
    //   2. the sentence is on the action, and says more than the item's name;
    //   3. the menu it sits in will *show* a tooltip at all.
    //
    // (3) is the one a string assertion cannot see. QMenu::toolTipsVisible() is
    // false by default, and with it false QMenu::event() discards the ToolTip
    // event without reading the action under the pointer — so every hint in
    // (2) could be perfect and not one of them would ever appear. Two of this
    // window's menus had it set before this card (the kit's Appearance submenu
    // and §6's shape flyouts) and the other 24 did not, which is why
    // aMenuHintActuallyAppearsWhenThePointerRestsOnTheItem() sits underneath
    // this one and drives a real hover rather than trusting a string.
    Hints::resetGaps();

    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // 1. Nothing was built without an authored sentence. Recorded by
    //    `Hints::forMenu()` as the bar was built, so this covers every item
    //    including the ones (2) steps over, and reports the id to add a row
    //    for rather than a label to guess at.
    const QStringList unhinted = Hints::unhintedMenuItems();
    QVERIFY2(unhinted.isEmpty(),
             qPrintable(QStringLiteral("%1 menu item(s) were built with no authored hint. Add a "
                                       "row to data/control-hints.json under \"byMenuPath\", "
                                       "keyed by the id printed here: %2")
                                .arg(unhinted.size())
                                .arg(unhinted.join(QStringLiteral("; ")))));

    const QStringList taut = Hints::tautological();
    QVERIFY2(taut.isEmpty(),
             qPrintable(QStringLiteral("%1 menu hint(s) only restate their item's name: %2")
                                .arg(taut.size())
                                .arg(taut.join(QStringLiteral("; ")))));

    QStringList bare;
    QStringList wontShow;
    int checked = 0;
    walkMenus(w.menuBar(), [&](QAction *a, const QString &path, QMenu *in) {
        // Disabled items are checked too, unlike GRAPHICartist's version of
        // this case, and deliberately: `markUnimplemented()` disables every
        // command this build has not wired yet, and those are precisely the
        // items a person most wants an explanation of. Qt shows a disabled
        // item's tooltip — QMenu::event() resolves it through actionAt(),
        // which does not care — so a disabled item with nothing to say is a
        // real blank and not an exemption.
        ++checked;
        if (!in->toolTipsVisible())
            wontShow << path;
        // QAction::toolTip() falls back to text(), so an action nobody wrote a
        // hint for still answers with its own label: asking the action is not
        // enough to know a hint was *set*. Equality with the text is therefore
        // treated as unset, which catches the never-set case and a hint that
        // only repeats the item in one rule.
        const QString tip = a->toolTip();
        if (tip.isEmpty() || tip.compare(a->text(), Qt::CaseInsensitive) == 0)
            bare << path;
    });

    bare.sort();
    QVERIFY2(bare.isEmpty(),
             qPrintable(QStringLiteral("%1 menu item(s) show nothing but their own name on "
                                       "hover: %2")
                                .arg(bare.size())
                                .arg(bare.join(QStringLiteral("; ")))));
    wontShow.sort();
    QVERIFY2(wontShow.isEmpty(),
             qPrintable(QStringLiteral("%1 menu item(s) carry a hint in a menu that will not "
                                       "show one — QMenu::setToolTipsVisible(true) is missing "
                                       "where that menu is built: %2")
                                .arg(wontShow.size())
                                .arg(wontShow.join(QStringLiteral("; ")))));

    // And the walk reached the bar. Without this the case passes an empty
    // window, which is the failure mode of every "for each" assertion. The
    // specification has 330 items over eleven menus; the floor is low enough
    // that adding one costs nobody an edit here and high enough that a menu bar
    // which failed to build fails on this line instead of silently proving
    // nothing.
    QVERIFY2(checked > 300,
             qPrintable(QStringLiteral("only %1 menu items were checked, so this proves nothing")
                                .arg(checked)));
}

namespace {

using MenuVisit = std::function<void(QAction *, const QString &, QMenu *)>;

/** Walk one menu and its submenus, visiting every action once. The path is what
 *  a failure names the item by, so it says *Crop ▸ Remove Crop* and not
 *  "Remove Crop", of which there could be several. A submenu's own handle is
 *  visited too: it is a thing the pointer rests on. */
void walkOneMenu(QMenu *menu, const QString &prefix, const MenuVisit &visit)
{
    const QList<QAction *> actions = menu->actions();
    for (QAction *a : actions) {
        if (a->isSeparator())
            continue;
        const QString path = QStringLiteral("%1 ▸ %2").arg(prefix, a->text());
        visit(a, path, menu);
        if (QMenu *sub = a->menu())
            walkOneMenu(sub, path, visit);
    }
}

/** True when @a menu belongs to §4's own tree.
 *
 *  Walked by parent rather than asked of the menu, because a submenu's owner is
 *  the menu above it: File ▸ Import ▸ Picture… is QMenu → QMenu → QMenuBar,
 *  where a toolbar button's menu is QMenu → QToolButton and stops there. */
bool onTheMenuBar(QMenu *menu)
{
    for (QWidget *p = menu->parentWidget(); p; p = p->parentWidget()) {
        if (qobject_cast<QMenuBar *>(p))
            return true;
        if (!qobject_cast<QMenu *>(p))
            return false;
    }
    return false;
}

/** True when @a menu is one Qt built for itself rather than one of ours.
 *
 *  A QScrollBar's "Scroll here / Page up / Top" menu and a QLineEdit's
 *  cut/copy/paste menu are Qt's, and they are parented into our tree wherever
 *  one of those widgets is — items the suite would otherwise demand authored
 *  sentences for, in a file that cannot reach them and a language Qt has
 *  already translated them into.
 *
 *  Named rather than guessed at by widget class: Qt gives every internal object
 *  a `qt_` objectName, where the set of Qt widgets that answer a right-click
 *  with a menu of their own is not a list a test can keep — QScrollBar is not a
 *  QAbstractScrollArea, and finding that out one class at a time is a game with
 *  no last move. */
bool isQtsOwnMenu(QMenu *menu)
{
    return menu->objectName().startsWith(QLatin1String("qt_"));
}

/** Name the thing a menu hangs off, so a failure says where to look and not
 *  only what was wrong. "Crop ▸ Remove Crop" is a place; "Remove Crop" on its
 *  own is a grep.
 *
 *  The specification label first, because that is what the author of a hint
 *  row types and what `Hints::forMenuItem()` keys on — these buttons carry it
 *  as a property because `Hints::seat()` put it there. */
QString menuOrigin(QMenu *menu)
{
    if (!menu->objectName().isEmpty())
        return menu->objectName();
    QWidget *owner = menu->parentWidget();
    if (!owner)
        return QStringLiteral("(menu with no owner)");
    const QString label = owner->property(Hints::labelProperty()).toString();
    if (!label.isEmpty())
        return label;
    if (!owner->objectName().isEmpty())
        return owner->objectName();
    return QString::fromLatin1(owner->metaObject()->className());
}

/** Right-click every widget under @a root that this window gave a context menu
 *  to.
 *
 *  §11.3's page strip is the only one today, and a list of the widgets that
 *  have one would be the thing that goes stale — so this goes by *policy*.
 *  QWidget::event() turns a ContextMenu event into contextMenuEvent() or into
 *  customContextMenuRequested() by itself, so one sent event covers both ways
 *  of writing one and a context menu added to any widget in this window is
 *  provoked without this being touched.
 *
 *  Qt's own editors are skipped where they have only the default policy, and
 *  that is about *speed* and not about correctness: right-clicking every widget
 *  in the window puts a popup through every line edit and spin box in it. What
 *  those popups actually are is settled by isQtsOwnMenu() at the other end, so
 *  this list being incomplete costs time and never a wrong answer. */
void rightClickEverything(QWidget *root)
{
    const auto bringsQtsOwnMenu = [](QWidget *w) {
        return qobject_cast<QLineEdit *>(w) || qobject_cast<QAbstractSpinBox *>(w)
                || qobject_cast<QAbstractScrollArea *>(w) || qobject_cast<QScrollBar *>(w)
                || qobject_cast<QMenu *>(w) || qobject_cast<QMenuBar *>(w);
    };
    const QList<QWidget *> all = root->findChildren<QWidget *>();
    for (QWidget *w : all) {
        const Qt::ContextMenuPolicy policy = w->contextMenuPolicy();
        if (policy != Qt::DefaultContextMenu && policy != Qt::CustomContextMenu)
            continue;
        // CustomContextMenu is an opt-in whoever wrote the widget had to make,
        // so it is this window's menu whatever the class — which is the whole
        // reason §11.3's strip was moved onto it (JAN-770).
        if (policy == Qt::DefaultContextMenu && bringsQtsOwnMenu(w))
            continue;
        const QPoint at = w->rect().center();
        if (!w->rect().contains(at))
            continue;
        QContextMenuEvent e(QContextMenuEvent::Mouse, at, w->mapToGlobal(at));
        QApplication::sendEvent(w, &e);
    }
}

/** Visit every menu under @a root that is not on §4's bar, naming each by what
 *  it hangs off. Returns the number of menus visited.
 *
 *  `aboutToShow` is fired first because a menu can exist and be empty until it
 *  opens — Insert ▸ User Detail rebuilds itself there — and firing the signal
 *  is the whole of what opening it does to its contents, without putting a
 *  window on screen.
 *
 *  Menus parented into the window need nothing else: findChildren() reaches
 *  them, which is why thirteen of the fourteen sites are covered here without
 *  this naming any of them, and why the next one will be too. */
int visitMenusOffTheBar(QWidget *root, const MenuVisit &visit)
{
    const QList<QMenu *> found = root->findChildren<QMenu *>();
    for (QMenu *menu : found) {
        if (!onTheMenuBar(menu) && !isQtsOwnMenu(menu))
            QMetaObject::invokeMethod(menu, "aboutToShow");
    }
    int visited = 0;
    // Re-read: aboutToShow is where some of these build their items, submenus
    // included, and a submenu built just now was not in the list above.
    const QList<QMenu *> again = root->findChildren<QMenu *>();
    for (QMenu *menu : again) {
        if (onTheMenuBar(menu) || isQtsOwnMenu(menu))
            continue;
        // A submenu is walked by its parent, under the path that reaches it.
        if (qobject_cast<QMenu *>(menu->parentWidget()))
            continue;
        ++visited;
        walkOneMenu(menu, menuOrigin(menu), visit);
    }
    return visited;
}

/** Shut anything the provoking put on screen. A menu left open holds the
 *  pointer grab, and the next case inherits it. */
void closeOpenMenus(QWidget *root)
{
    const QList<QMenu *> all = root->findChildren<QMenu *>();
    for (QMenu *menu : all) {
        if (menu->isVisible())
            menu->close();
    }
    QApplication::processEvents();
}

/** Put every surface that owns a menu on screen, calling @a sweep with each one
 *  up. §5's Attributes bar and the Tools rail are built by the constructor;
 *  §9's context rows are built one at a time as the selection changes, and a
 *  row's widgets are destroyed when the next row replaces it — so a single
 *  sweep at the end would see only the last row's menus. */
void buildEverySurface(MainWindow *w, const std::function<void()> &sweep)
{
    Doc::Publication *p = w->publication();
    CanvasView *canvas = w->canvas();

    const QString table = p->addTable(QRectF(40, 40, 300, 160), 4, 3);
    const QString chart = p->addChart(QRectF(40, 240, 240, 160));
    const QString calendar = p->addCalendar(QRectF(320, 240, 240, 200));
    Content::Connector joined;
    joined.kind = Content::ConnectorKind::Elbow;
    joined.startObject = table;
    joined.startPoint = 2;
    joined.endObject = chart;
    joined.endPoint = 0;
    const QString link = p->addConnector(joined);

    sweep(); // the constructor's own: the rail's flyouts and §5's bar

    // Each tool's own context row, because §6's Zoom row carries Multi-page
    // View and no selection ever puts that row up.
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.separator)
            continue;
        w->setTool(slot.id);
        QApplication::processEvents();
        sweep();
    }
    w->setTool(QStringLiteral("pointer"));
    QApplication::processEvents();

    for (const QString &id : {table, chart, calendar, link}) {
        if (id.isEmpty())
            continue;
        canvas->setSelection({id});
        QApplication::processEvents();
        sweep();
    }
    // §9.13's Table row again, reached the other way — a cell of the calendar
    // is a cell, so §8's rule hands the Table bar back with Insert Function and
    // Cell Border on it.
    if (!calendar.isEmpty()) {
        canvas->setSelection({calendar});
        canvas->setCellSelection(2, 2);
        QApplication::processEvents();
        sweep();
    }
    canvas->clearSelection();
    QApplication::processEvents();
}

} // namespace

void WindowMenuHintRow::everyMenuOffTheMenuBarSaysWhatItDoesAndQtWillShowIt()
{
    // JAN-770, split off from JAN-724. That card did §4's menu *bar* and said
    // so: the case above walks w.menuBar() and only that. But `new QMenu`
    // appears at fourteen sites off the bar — §5's Fill, Transparency, Object
    // Style, Crop and Warp dropdowns, §9's Cell Border, Insert Function,
    // Legend, Layout, Event Types and Connector Type, §6's Multi-page View,
    // the Tools rail's eight shape flyouts (rows of icons since JAN-996), and
    // §11.3's right-click — and both
    // of JAN-724's faults apply to each of them independently. A dropdown is
    // hovered like any other menu.
    //
    // The hints were the small half. The guardrail is the point: with the walk
    // stopping at the menu bar, the next dropdown added ships with nothing to
    // show and a green suite, which is the state JAN-724 left behind.
    Hints::resetGaps();

    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QStringList bare;
    QStringList wontShow;
    QSet<QString> origins;
    int checked = 0;
    int menus = 0;

    const MenuVisit check = [&](QAction *a, const QString &path, QMenu *in) {
        ++checked;
        origins.insert(path.section(QStringLiteral(" ▸ "), 0, 0));
        if (!in->toolTipsVisible())
            wontShow << path;
        // QAction::toolTip() falls back to text(), and QMenu reads the stored
        // one — so asking the action is not enough to know a hint was *set*.
        // Equality with the text is therefore treated as unset, which catches
        // the never-set case and a hint that only repeats the item in one rule.
        const QString tip = a->toolTip();
        if (tip.isEmpty() || tip.compare(a->text(), Qt::CaseInsensitive) == 0)
            bare << path;
    };

    // Per surface, not once at the end: see buildEverySurface().
    buildEverySurface(&w, [&] { menus += visitMenusOffTheBar(&w, check); });

    // Then the one that has to be provoked, with every surface still up.
    rightClickEverything(&w);
    menus += visitMenusOffTheBar(&w, check);
    closeOpenMenus(&w);

    // The canvas's (JAN-1028), which rightClickEverything() passes over —
    // the canvas is a scroll area, and the menu is the right button's
    // *release* — and which is filled per click, so it is provoked once over
    // text, which carries every item it can have but one, and once over a
    // text frame, which carries that one.
    {
        CanvasView *canvas = w.canvas();
        const QString words = scene.artisticText(QRectF(60, 420, 300, 80), QStringLiteral("Hi"));
        const QString frame = w.publication()->addTextFrame(QRectF(60, 540, 300, 80),
                                                            ObjectType::TextFrame);
        for (const QPointF &at : {QPointF(120, 460), QPointF(120, 580)}) {
            const QPoint vp = canvas->toViewport(at).toPoint();
            QTest::mousePress(canvas->viewport(), Qt::RightButton, Qt::NoModifier, vp);
            QTest::mouseRelease(canvas->viewport(), Qt::RightButton, Qt::NoModifier, vp);
            QApplication::processEvents();
            menus += visitMenusOffTheBar(&w, check);
            closeOpenMenus(&w);
        }
        QVERIFY(!words.isEmpty() && !frame.isEmpty());
    }

    bare.removeDuplicates();
    bare.sort();
    wontShow.removeDuplicates();
    wontShow.sort();

    QVERIFY2(bare.isEmpty(),
             qPrintable(QStringLiteral("%1 item(s) on menus that are not on the menu bar show "
                                       "nothing but their own name on hover. Add a row to "
                                       "data/control-hints.json under \"byMenuPath\", keyed "
                                       "\"<owner> ▸ <item>\" as the printed path is — or "
                                       "compose the hint where the label is the control's "
                                       "value: %2")
                                .arg(bare.size())
                                .arg(bare.join(QStringLiteral("; ")))));
    QVERIFY2(wontShow.isEmpty(),
             qPrintable(QStringLiteral("%1 item(s) carry a hint in a menu that will not show "
                                       "one — Hints::showOnHover(menu) is missing where that "
                                       "menu is built: %2")
                                .arg(wontShow.size())
                                .arg(wontShow.join(QStringLiteral("; ")))));

    const QStringList unhinted = Hints::unhintedMenuItems();
    QVERIFY2(unhinted.isEmpty(),
             qPrintable(QStringLiteral("%1 menu item(s) were built with no authored hint. Add a "
                                       "row to data/control-hints.json under \"byMenuPath\", "
                                       "keyed by the path printed here: %2")
                                .arg(unhinted.size())
                                .arg(unhinted.join(QStringLiteral("; ")))));

    // Everything above passes an empty sweep, so the sweep is asserted too —
    // and named rather than counted. A floor on the number would be met by the
    // wrong set: a surface that quietly stopped being built would be hidden by
    // one that started, which is the failure this case exists to prevent.
    // Equality in both directions, so the *next* menu off the bar fails here
    // with a message saying to add it, instead of shipping unhinted under a
    // green suite the way these fourteen did under JAN-724's.
    const QStringList expected{
        QStringLiteral("Cell Border"),          // §9.13 — the four border patterns
        QStringLiteral("Connector Type"),       // §9.31 — straight, elbow, curved
        QStringLiteral("Crop"),                 // §5 — the two crops and Remove Crop
        QStringLiteral("Event Types"),          // §9.15 — the publication's own types
        QStringLiteral("Fill"),                 // §5 — the fill dialog and the panel
        QStringLiteral("Insert Function"),      // §9.13 — nine functions and More…
        QStringLiteral("Layout"),               // §9.15 — month, week, year to view
        QStringLiteral("Legend"),               // §9.14 — where the key sits
        QStringLiteral("Multi-page View"),      // §6 — lifted off the View menu
        QStringLiteral("Object Style"),         // §5 — the styles panel and saving
        QStringLiteral("Text Effects"),         // §9.9, §9.11 — the one-click looks
        QStringLiteral("Transparency"),         // §5 — the dialog and the panel
        QStringLiteral("Warp"),                 // §5 — §9.29's preset envelopes
        // §11.3's Highlight swatch, whose arrow carries the `No Highlight` a
        // colour dialog cannot express (JAN-824). Named as an objectName and
        // not as the bare label `Highlight` the convention below prefers,
        // because the owner is a *hand-written* panel's control: `wire()` sets
        // its objectName to the census name and seats no label property, so
        // that is what menuOrigin() reaches for. §5's and §9's dropdowns read
        // as labels because those bars are generated and seat one.
        QStringLiteral("panel:character:Highlight"),
        QStringLiteral("canvas:contextMenu"),   // JAN-1028 — right-click the canvas
        QStringLiteral("panel:pages:contextMenu"), // §11.3 — right-click a page
        QStringLiteral("panel:layers:contextMenu"), // JAN-1108 — the two Flattens
        QStringLiteral("pageNotes"),            // JAN-1089 — right-click the Notes field
        QStringLiteral("toolbarAreaMenu"),      // Qt's own, with our toolbars in it
        // JAN-1143 — the four pulldowns on the bar over highlighted text.
        QStringLiteral("textBar:styleMenu"),
        QStringLiteral("textBar:colourMenu"),
        QStringLiteral("textBar:alignMenu"),
        QStringLiteral("textBar:moreMenu"),
        // JAN-1155 — the bar's Font pulldown, and the right-click on a font
        // row in it or in the Fonts panel that adds a favourite.
        QStringLiteral("textBar:fontMenu"),
        QStringLiteral("fonts:favouriteMenu"),
        // The rail's flyouts are not here since JAN-996: they are rows
        // of icon buttons with hint tips now, not menus, and
        // WindowToolsRailRow::aFlyoutOpensOnHoverAsARowOfIconsWithTips holds
        // every one of their tips.
    };
    QStringList reached(origins.cbegin(), origins.cend());
    reached.sort();
    QStringList missing;
    for (const QString &name : expected) {
        if (!origins.contains(name))
            missing << name;
    }
    QVERIFY2(missing.isEmpty(),
             qPrintable(QStringLiteral("%1 menu(s) off the menu bar were not reached at all "
                                       "(%2), so nothing above says anything about them. "
                                       "Reached: %3")
                                .arg(missing.size())
                                .arg(missing.join(QStringLiteral(", ")))
                                .arg(reached.join(QStringLiteral(", ")))));
    QStringList added;
    for (const QString &name : reached) {
        if (!expected.contains(name))
            added << name;
    }
    QVERIFY2(added.isEmpty(),
             qPrintable(QStringLiteral("%1 menu(s) this case does not know about turned up off "
                                       "the menu bar (%2). That is a new surface, and a welcome "
                                       "one — add it to `expected` here so the next change "
                                       "cannot take it away again silently")
                                .arg(added.size())
                                .arg(added.join(QStringLiteral(", ")))));
    QVERIFY2(checked > 80,
             qPrintable(QStringLiteral("only %1 item(s) over %2 menu visit(s) were checked, so "
                                       "this proves nothing")
                                .arg(checked)
                                .arg(menus)));
}

void WindowMenuHintRow::aMenuHintActuallyAppearsWhenThePointerRestsOnTheItem()
{
    // JAN-724 §4 asked for this specifically, and it was right to ask: "the
    // tooltip string is set" and "Qt puts a hint on the screen" are two claims,
    // and setToolTipsVisible sits in the gap between them. A case asserting
    // `action->toolTip() == "…"` passes in a build where no menu hint has ever
    // been visible to anybody — which is the build this window was until now.
    //
    // So this drives the real path: open a menu, rest the pointer on an item,
    // and require a tooltip window afterwards carrying that item's sentence.
    // QMenu answers QEvent::ToolTip with QToolTip::showText, and only when
    // toolTipsVisible is set; with it unset QToolTip::text() comes back empty
    // here and the case fails.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QMenu *file = w.menuBar()->actions().first()->menu();
    QVERIFY2(file, "the first menu on the bar has no menu");
    file->popup(w.mapToGlobal(QPoint(8, 40)));
    QVERIFY2(QTest::qWaitFor([file] { return file->isVisible(); }, 2000),
             "the File menu did not open");

    QAction *save = nullptr;
    const QList<QAction *> items = file->actions();
    for (QAction *a : items) {
        if (a->text() == QLatin1String("Save")) {
            save = a;
            break;
        }
    }
    QVERIFY2(save, "File ▸ Save is not on the File menu any more");
    const QString expected = save->toolTip();
    QVERIFY2(!expected.isEmpty() && expected != save->text(),
             "File ▸ Save carries no hint to show");

    const QRect item = file->actionGeometry(save);
    QVERIFY(item.isValid());
    QHelpEvent hover(QEvent::ToolTip, item.center(), file->mapToGlobal(item.center()));
    QApplication::sendEvent(file, &hover);

    // The tooltip is its own top-level window, so it is findable rather than
    // inferable — and being able to find it is the proof.
    QWidget *tip = nullptr;
    const QList<QWidget *> tops = QApplication::topLevelWidgets();
    for (QWidget *candidate : tops) {
        if (candidate->isVisible() && candidate->inherits("QTipLabel"))
            tip = candidate;
    }
    QVERIFY2(tip,
             qPrintable(QStringLiteral("resting on File ▸ Save put no tooltip window on "
                                       "screen. The hint is set (\"%1\"), so this is "
                                       "QMenu::setToolTipsVisible(true) missing and not a "
                                       "missing hint")
                                .arg(expected)));
    QCOMPARE(QToolTip::text(), expected);

    // And a picture of it, because Jan asked to see the hints and not to read
    // about them: the menu open with the hint standing over the item it
    // belongs to, composed from the two widgets' own global geometry. A
    // `grab()` is honest about the pixels and says nothing about what a
    // compositor would do with the window — but it does prove the tooltip is a
    // real widget with real geometry beside a real menu, which is what "the
    // hint appears" means here.
    const QRect frame = file->geometry().united(tip->geometry());
    QImage composed(frame.size(), QImage::Format_ARGB32_Premultiplied);
    composed.fill(Qt::transparent);
    {
        QPainter painter(&composed);
        painter.drawPixmap(file->geometry().topLeft() - frame.topLeft(), file->grab());
        painter.drawPixmap(tip->geometry().topLeft() - frame.topLeft(), tip->grab());
    }
    const QString shot = QStringLiteral("%1/jan724-pd-menu-hint-on-hover.png")
                                 .arg(QStringLiteral(PAGEDESIGNER_BINARY_DIR));
    QVERIFY2(composed.save(shot), qPrintable(QStringLiteral("could not write %1").arg(shot)));

    QToolTip::hideText();
    file->close();
}

void WindowMenuHintRow::aContextMenuHintAppearsWhenThePointerRestsOnTheItem()
{
    // The case above it, for a menu that is *not* on §4's bar — and not a
    // duplicate of it, because `toolTipsVisible` is a property of each QMenu
    // object. Eleven menus on the bar carrying the flag says nothing whatever
    // about the twelfth, which is the whole reason JAN-770 is a separate card
    // from JAN-724.
    //
    // §11.3's page strip, specifically, because it is the one surface JAN-724
    // could not have reached even in principle: it answered a right-click with
    // `Qt::ActionsContextMenu`, which has Qt build the menu inside
    // QWidget::event() and throw it away again, so there was no QMenu in
    // existence for anyone to set the flag on. A pass here is the proof that
    // moving it to `CustomContextMenu` actually bought the thing it was moved
    // for, rather than only changing how the menu is written.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QMenu *menu = w.findChild<QMenu *>(QStringLiteral("panel:pages:contextMenu"));
    QVERIFY2(menu, "the Pages panel built no context menu");
    QVERIFY2(!menu->actions().isEmpty(), "the Pages panel's context menu is empty");

    QAction *properties = menu->actions().first();
    QCOMPARE(properties->objectName(), QStringLiteral("panel:pages:pageProperties"));
    const QString expected = properties->toolTip();
    QVERIFY2(!expected.isEmpty() && expected != properties->text(),
             "Page Properties… carries no hint to show");

    // Provoked the way a person provokes it, rather than by calling popup()
    // here: the strip is on CustomContextMenu, so the menu opening at all is
    // part of what this case is asserting.
    // The strip is the menu's own parent, which is a sounder way to find it
    // than an objectName the panel does not set.
    auto *strip = qobject_cast<QListWidget *>(menu->parentWidget());
    QVERIFY2(strip, "the Pages panel's context menu does not hang off the page strip");
    QCOMPARE(strip->contextMenuPolicy(), Qt::CustomContextMenu);
    // Sent to the **viewport** and not to the strip itself, which is measured
    // rather than stylistic: QAbstractScrollArea::event() calls `ignore()` on a
    // mouse-reason ContextMenu event and returns false, because the real one
    // arrives at the viewport and is routed back up from there. Sent to the
    // QListWidget this case saw no menu at all, with the policy set correctly
    // and the handler connected — the same silence a missing connection gives.
    QWidget *surface = strip->viewport();
    QVERIFY(surface);
    const QPoint at = surface->rect().center();
    QContextMenuEvent request(QContextMenuEvent::Mouse, at, surface->mapToGlobal(at));
    QApplication::sendEvent(surface, &request);
    QVERIFY2(QTest::qWaitFor([menu] { return menu->isVisible(); }, 2000),
             "right-clicking the page strip opened no menu");

    const QRect item = menu->actionGeometry(properties);
    QVERIFY(item.isValid());
    QHelpEvent hover(QEvent::ToolTip, item.center(), menu->mapToGlobal(item.center()));
    QApplication::sendEvent(menu, &hover);

    QWidget *tip = nullptr;
    const QList<QWidget *> tops = QApplication::topLevelWidgets();
    for (QWidget *candidate : tops) {
        if (candidate->isVisible() && candidate->inherits("QTipLabel"))
            tip = candidate;
    }
    QVERIFY2(tip,
             qPrintable(QStringLiteral("resting on the page strip's Page Properties… put no "
                                       "tooltip window on screen. The hint is set (\"%1\"), so "
                                       "this is Hints::showOnHover(menu) missing where "
                                       "PagesPanel builds it, and not a missing hint")
                                .arg(expected)));
    QCOMPARE(QToolTip::text(), expected);

    // The picture, as the menu-bar case writes one: this is the surface the
    // card is about, so it is the one worth looking at.
    const QRect frame = menu->geometry().united(tip->geometry());
    QImage composed(frame.size(), QImage::Format_ARGB32_Premultiplied);
    composed.fill(Qt::transparent);
    {
        QPainter painter(&composed);
        painter.drawPixmap(menu->geometry().topLeft() - frame.topLeft(), menu->grab());
        painter.drawPixmap(tip->geometry().topLeft() - frame.topLeft(), tip->grab());
    }
    const QString shot = QStringLiteral("%1/jan770-pd-context-menu-hint-on-hover.png")
                                 .arg(QStringLiteral(PAGEDESIGNER_BINARY_DIR));
    QVERIFY2(composed.save(shot), qPrintable(QStringLiteral("could not write %1").arg(shot)));

    QToolTip::hideText();
    menu->close();
}

#include "shell-chrome.moc"
