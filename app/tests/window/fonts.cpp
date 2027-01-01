#include "WindowTest.h"
#include "text/FontCatalogue.h"
#include "ui/FontRows.h"
#include "ui/TextFloatBar.h"

#include <QContextMenuEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QScrollBar>
#include <QToolButton>

// JAN-1155. Jan: "there are bucket loads of fonts to choose from. I think we
// should have a filter… right-clicking on a font in the right tab list of fonts
// pops up a menu in which is 'add as favourite'. At the top of the list there
// can be an expand under the title: favourites. This list of favourites can
// also be used in the selected text float on the canvas."
//
// So every case below is told on both lists — the Fonts panel on the right and
// the text bar's Font pulldown — because the promise is that they are one list.
// Set PAGEDESIGNER_STORY_SHOTS to keep the screenshots the card asks for.
class FontFavouritesRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void threeFavouritesByRightClickAreAtTheTopOfBothListsAfterARestart();
    void removingOneFromTheBarTakesItOffThePanelToo();
    void typingInEitherFilterLeavesOnlyTheFontsWithThatInTheirName();
    void theHeadingFoldsAndStaysFoldedAndAMissingFavouriteIsGreyed();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(FontFavouritesRow, "fonts/FontFavouritesRow", 2610, 4);

namespace {

void settle()
{
    for (int i = 0; i < 3; ++i)
        QApplication::processEvents();
}

struct FontsWindow
{
    MainWindow w;

    FontsWindow()
    {
        // Tall enough that the Format dock shows more than two rows of fonts.
        w.resize(1400, 1150);
        w.show();
        w.activateWindow();
        QTest::qWaitForWindowExposed(&w);
        settle();
    }

    /** Bring the Fonts panel's tab forward: it fills the first time it is
     *  looked at, and not before. */
    QListWidget *panelList()
    {
        QWidget *panel = w.findChild<QWidget *>(QStringLiteral("panel:fonts"));
        for (QTabWidget *tabs : w.findChildren<QTabWidget *>())
            for (int i = 0; panel && i < tabs->count(); ++i)
                if (tabs->widget(i) == panel || tabs->widget(i)->isAncestorOf(panel))
                    tabs->setCurrentIndex(i);
        settle();
        return w.findChild<QListWidget *>(QStringLiteral("panel:fonts:Fonts"));
    }

    /** A text frame with a highlighted word, which is what brings the bar. */
    TextFloatBar *barOverAWord()
    {
        const QString frame = w.publication()->addTextFrame(QRectF(60, 60, 300, 160));
        w.canvas()->beginTextEdit(frame);
        QTest::keyClicks(w.canvas(), QStringLiteral("Hamburgefonstiv"));
        w.canvas()->textEditor()->selectAll();
        settle();
        TextFloatBar *bar = w.canvas()->textBar();
        return bar && bar->isVisible() ? bar : nullptr;
    }

    /** Open the bar's Font pulldown as its button does, and hand back the
     *  list in it. */
    QListWidget *barList(TextFloatBar *bar)
    {
        QMenu *menu = bar->menu(QStringLiteral("font"));
        QToolButton *b = bar->button(QStringLiteral("font"));
        if (!menu || !b)
            return nullptr;
        menu->popup(b->mapToGlobal(QPoint(0, b->height())));
        settle();
        return menu->findChild<QListWidget *>(QStringLiteral("textBar:fontList"));
    }

    /** The window as a person sees it: the window, and whatever pop-ups are
     *  over it, each where it is on the screen. */
    void shot(const QString &name, const QList<QWidget *> &popups = {})
    {
        const QString dir = qEnvironmentVariable("PAGEDESIGNER_STORY_SHOTS");
        if (dir.isEmpty())
            return;
        QDir().mkpath(dir);
        settle();
        QPixmap image = w.grab();
        QPainter p(&image);
        for (QWidget *popup : popups)
            if (popup && popup->isVisible())
                p.drawPixmap(w.mapFromGlobal(popup->mapToGlobal(QPoint(0, 0))), popup->grab());
        p.end();
        image.save(QDir(dir).filePath(QStringLiteral("jan1155-%1.png").arg(name)));
    }
};

/** The row of @a list standing for @a family, first from the top. */
QListWidgetItem *rowFor(QListWidget *list, const QString &family)
{
    for (int i = 0; i < list->count(); ++i)
        if (FontRows::familyOf(list->item(i)) == family)
            return list->item(i);
    return nullptr;
}

/** The favourites as @a list shows them: the font rows between the
 *  Favourites heading and the All fonts one. */
QStringList favouritesIn(QListWidget *list)
{
    QStringList out;
    if (list->count() == 0 || FontRows::headingOf(list->item(0)) != QLatin1String("favourites"))
        return out;
    for (int i = 1; i < list->count() && FontRows::headingOf(list->item(i)).isEmpty(); ++i)
        out << FontRows::familyOf(list->item(i));
    return out;
}

/** Right-click @a item the way the platform does — a context-menu event on the
 *  viewport — and return the menu that opened. */
QMenu *rightClick(QListWidget *list, QListWidgetItem *item)
{
    list->scrollToItem(item);
    settle();
    const QPoint at = list->visualItemRect(item).center();
    QContextMenuEvent event(QContextMenuEvent::Mouse, at, list->viewport()->mapToGlobal(at));
    QApplication::sendEvent(list->viewport(), &event);
    settle();
    auto *menu = list->findChild<QMenu *>(QStringLiteral("fonts:favouriteMenu"));
    return menu && menu->isVisible() ? menu : nullptr;
}

/** Click @a name in @a menu, which closes it and runs it, as a person does. */
bool clickIn(QMenu *menu, const QString &name)
{
    auto *action = menu->findChild<QAction *>(name);
    if (!action)
        return false;
    QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier,
                      menu->actionGeometry(action).center());
    settle();
    return true;
}

/** Three installed families far apart in the list, so the section is seen to
 *  gather them rather than to happen to be where they already were. */
QStringList threeFamilies()
{
    const QStringList all = Text::FontCatalogue::installed();
    if (all.size() < 3)
        return {};
    QStringList three{all.last(), all.at(all.size() / 2), all.first()};
    return three;
}

QStringList sorted(QStringList list)
{
    list.sort(Qt::CaseInsensitive);
    return list;
}

} // namespace

void FontFavouritesRow::threeFavouritesByRightClickAreAtTheTopOfBothListsAfterARestart()
{
    const QStringList three = threeFamilies();
    QVERIFY(three.size() == 3);
    {
        FontsWindow s;
        QListWidget *list = s.panelList();
        QVERIFY(list && list->count() > 0);
        QVERIFY2(favouritesIn(list).isEmpty(), "favourites before any were chosen");
        // No heading with nothing under it: the list starts as it always did.
        QVERIFY(FontRows::headingOf(list->item(0)).isEmpty());

        for (int n = 0; n < three.size(); ++n) {
            // The row in the full list, which is where a first favourite is.
            QListWidgetItem *row = nullptr;
            for (int i = list->count() - 1; i >= 0 && !row; --i)
                if (FontRows::familyOf(list->item(i)) == three.at(n))
                    row = list->item(i);
            QVERIFY(row);
            QMenu *menu = rightClick(list, row);
            QVERIFY2(menu, qPrintable(three.at(n)));
            QAction *add = menu->findChild<QAction *>(QStringLiteral("fonts:addFavourite"));
            QVERIFY(add);
            QCOMPARE(add->text(), QStringLiteral("Add to Favourites"));
            QVERIFY(menu->findChild<QAction *>(QStringLiteral("fonts:removeFavourite")) == nullptr);
            if (n == 2)
                s.shot(QStringLiteral("right-click-menu"), {menu});
            QVERIFY(clickIn(menu, QStringLiteral("fonts:addFavourite")));
            QCOMPARE(favouritesIn(list).size(), n + 1);
        }
        QCOMPARE(favouritesIn(list), sorted(three));
        QVERIFY(list->item(0)->text().contains(QStringLiteral("Favourites (3)")));
        QCOMPARE(FontRows::headingOf(list->item(4)), QStringLiteral("all"));
        // Each still previews in its own face.
        for (int i = 1; i <= 3; ++i)
            QCOMPARE(list->item(i)->font().family(), FontRows::familyOf(list->item(i)));
        // And on a favourite the menu offers the way back instead.
        QMenu *again = rightClick(list, list->item(1));
        QVERIFY(again);
        QVERIFY(again->findChild<QAction *>(QStringLiteral("fonts:removeFavourite")));
        QVERIFY(again->findChild<QAction *>(QStringLiteral("fonts:addFavourite")) == nullptr);
        again->close();
        settle();
    }

    // A restart: a new window reading the same settings.
    FontsWindow s;
    QListWidget *list = s.panelList();
    QVERIFY(list);
    QCOMPARE(favouritesIn(list), sorted(three));
    s.shot(QStringLiteral("fonts-panel-favourites"));

    TextFloatBar *bar = s.barOverAWord();
    QVERIFY2(bar, "no bar over the highlighted word");
    QToolButton *fontButton = bar->button(QStringLiteral("font"));
    QVERIFY(fontButton && fontButton->isVisible());
    QVERIFY(!fontButton->text().isEmpty());
    QListWidget *barList = s.barList(bar);
    QVERIFY(barList && barList->isVisible());
    QCOMPARE(favouritesIn(barList), sorted(three));
    QVERIFY(barList->count() > Text::FontCatalogue::installed().size());
    // It opens on the favourites, not scrolled away to wherever the text's
    // own face is in the full list.
    QCOMPARE(barList->verticalScrollBar()->value(), 0);
    s.shot(QStringLiteral("bar-font-pulldown"), {bar->menu(QStringLiteral("font"))});

    // A click on one sets the highlighted text in it, as one undo step.
    const int steps = s.w.undoStack()->count();
    QListWidgetItem *pick = barList->item(2);
    QTest::mouseClick(barList->viewport(), Qt::LeftButton, Qt::NoModifier,
                      barList->visualItemRect(pick).center());
    settle();
    QVERIFY(!bar->menu(QStringLiteral("font"))->isVisible());
    QCOMPARE(s.w.canvas()->textEditor()->resolvedCharFormat().family,
             FontRows::familyOf(pick));
    QCOMPARE(s.w.undoStack()->count(), steps + 1);
}

void FontFavouritesRow::removingOneFromTheBarTakesItOffThePanelToo()
{
    const QStringList three = threeFamilies();
    QVERIFY(three.size() == 3);
    for (const QString &family : three)
        Text::FontCatalogue::setFavourite(family, true);

    FontsWindow s;
    QListWidget *panel = s.panelList();
    QVERIFY(panel);
    QCOMPARE(favouritesIn(panel), sorted(three));

    TextFloatBar *bar = s.barOverAWord();
    QVERIFY(bar);
    QListWidget *list = s.barList(bar);
    QVERIFY(list);
    const QString gone = sorted(three).at(1);
    QMenu *menu = rightClick(list, rowFor(list, gone));
    QVERIFY2(menu, "no right-click menu in the bar's font list");
    // The pulldown stays up under its own right-click menu: the pointer left
    // it to get there, and that is not leaving the bar.
    QTest::qWait(TextFloatBar::kHoverCloseMs + 150);
    QVERIFY(bar->menu(QStringLiteral("font"))->isVisible());
    QVERIFY(clickIn(menu, QStringLiteral("fonts:removeFavourite")));

    QStringList left = sorted(three);
    left.removeAll(gone);
    QCOMPARE(favouritesIn(list), left);
    QCOMPARE(favouritesIn(panel), left);
    QCOMPARE(Text::FontCatalogue::favourites(), left);
    // Still in the full list, because it is still installed.
    QVERIFY(rowFor(panel, gone));
}

void FontFavouritesRow::typingInEitherFilterLeavesOnlyTheFontsWithThatInTheirName()
{
    // Jan's own example, "gar", when this machine has a face to match it —
    // his does — and otherwise the start of a name it does have.
    QString needle = QStringLiteral("gar");
    if (Text::FontCatalogue::matching(needle).isEmpty())
        needle = Text::FontCatalogue::installed().first().left(3);
    const QStringList matching = Text::FontCatalogue::matching(needle);
    QVERIFY(!matching.isEmpty());
    QString other;
    for (const QString &family : Text::FontCatalogue::installed())
        if (!family.contains(needle, Qt::CaseInsensitive)) {
            other = family;
            break;
        }
    QVERIFY(!other.isEmpty());
    Text::FontCatalogue::setFavourite(matching.first(), true);
    Text::FontCatalogue::setFavourite(other, true);

    const auto check = [&](QListWidget *list, const char *where) {
        QStringList fonts;
        for (int i = 0; i < list->count(); ++i) {
            const QString family = FontRows::familyOf(list->item(i));
            if (!family.isEmpty())
                fonts << family;
        }
        for (const QString &family : std::as_const(fonts))
            QVERIFY2(family.contains(needle, Qt::CaseInsensitive),
                     qPrintable(QStringLiteral("%1: %2 is left").arg(where, family)));
        // Every match, once in the full list, and the matching favourite on top.
        QCOMPARE(favouritesIn(list), QStringList{matching.first()});
        QCOMPARE(fonts.size(), matching.size() + 1);
    };

    FontsWindow s;
    QListWidget *panel = s.panelList();
    auto *panelFilter = s.w.findChild<QLineEdit *>(QStringLiteral("panel:fonts:Filter"));
    QVERIFY(panel && panelFilter);
    QTest::keyClicks(panelFilter, needle);
    settle();
    check(panel, "the Fonts panel");

    TextFloatBar *bar = s.barOverAWord();
    QVERIFY(bar);
    QListWidget *list = s.barList(bar);
    QVERIFY(list);
    auto *filter = bar->menu(QStringLiteral("font"))
                           ->findChild<QLineEdit *>(QStringLiteral("textBar:fontFilter"));
    QVERIFY(filter);
    QTRY_VERIFY(filter->hasFocus());
    QTest::keyClicks(filter, needle);
    settle();
    check(list, "the bar's Font pulldown");
    s.shot(QStringLiteral("bar-font-filter"), {bar->menu(QStringLiteral("font"))});

    // Return sets the first font the filter left.
    QTest::keyClick(filter, Qt::Key_Return);
    settle();
    QCOMPARE(s.w.canvas()->textEditor()->resolvedCharFormat().family, matching.first());

    // And it opens clear next time, rather than on a list of one.
    list = s.barList(bar);
    QVERIFY(filter->text().isEmpty());
    QVERIFY(list->count() > matching.size() + 1);
}

void FontFavouritesRow::theHeadingFoldsAndStaysFoldedAndAMissingFavouriteIsGreyed()
{
    const QString missing = QStringLiteral("Nonesuch Grotesk PD");
    QVERIFY(!Text::FontCatalogue::isInstalled(missing));
    const QString installed = Text::FontCatalogue::installed().first();
    Text::FontCatalogue::setFavourite(missing, true);
    Text::FontCatalogue::setFavourite(installed, true);
    {
        FontsWindow s;
        QListWidget *list = s.panelList();
        QVERIFY(list);
        QCOMPARE(favouritesIn(list), sorted({missing, installed}));

        // Shown, greyed, and not something Apply could set text in.
        QListWidgetItem *grey = rowFor(list, missing);
        QVERIFY(grey);
        QVERIFY(!(grey->flags() & Qt::ItemIsEnabled));
        QVERIFY(!(grey->flags() & Qt::ItemIsSelectable));
        QVERIFY(grey->toolTip().contains(QStringLiteral("not installed")));
        // But it can still be taken off.
        QMenu *menu = rightClick(list, grey);
        QVERIFY(menu);
        QVERIFY(menu->findChild<QAction *>(QStringLiteral("fonts:removeFavourite")));
        menu->close();
        settle();

        // A heading is never the selection.
        QVERIFY(!(list->item(0)->flags() & Qt::ItemIsSelectable));
        QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                          list->visualItemRect(list->item(0)).center());
        settle();
        QVERIFY(!FontRows::favouritesOpen());
        QVERIFY(list->item(0)->text().contains(QStringLiteral("Favourites (2)")));
        QCOMPARE(FontRows::headingOf(list->item(1)), QStringLiteral("all"));
        QVERIFY(favouritesIn(list).isEmpty());
    }

    // Folded stays folded, across a restart and in the bar.
    FontsWindow s;
    QListWidget *list = s.panelList();
    QVERIFY(list);
    QCOMPARE(FontRows::headingOf(list->item(0)), QStringLiteral("favourites"));
    QCOMPARE(FontRows::headingOf(list->item(1)), QStringLiteral("all"));
    TextFloatBar *bar = s.barOverAWord();
    QVERIFY(bar);
    QListWidget *barList = s.barList(bar);
    QVERIFY(barList);
    QCOMPARE(FontRows::headingOf(barList->item(1)), QStringLiteral("all"));
    // Unfolded from the bar, unfolded in the panel.
    QTest::mouseClick(barList->viewport(), Qt::LeftButton, Qt::NoModifier,
                      barList->visualItemRect(barList->item(0)).center());
    settle();
    QVERIFY(FontRows::favouritesOpen());
    QCOMPARE(favouritesIn(barList), sorted({missing, installed}));
    // A click on the greyed one sets nothing and leaves the pulldown up.
    const QString before = s.w.canvas()->textEditor()->resolvedCharFormat().family;
    QTest::mouseClick(barList->viewport(), Qt::LeftButton, Qt::NoModifier,
                      barList->visualItemRect(rowFor(barList, missing)).center());
    settle();
    QCOMPARE(s.w.canvas()->textEditor()->resolvedCharFormat().family, before);
    QVERIFY(bar->menu(QStringLiteral("font"))->isVisible());
}

#include "fonts.moc"
