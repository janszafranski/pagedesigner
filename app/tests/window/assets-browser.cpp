// the asset browsers, the gallery and How To (parity K)
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"
#include "../TestEnvironment.h"

#include "app/DesktopTheme.h"
#include "asset/BrandKit.h"
#include "asset/Online.h"
#include "doc/Credits.h"
#include "doc/PagcFile.h"
#include "out/Preflight.h"
#include "ui/AssetDrag.h"
#include "ui/BrandKitDialog.h"

#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QUrlQuery>
#include <QDialog>
#include <QDropEvent>
#include <QLineF>
#include <QMimeData>
#include <QListWidget>
#include <QScopeGuard>
#include <QTabBar>
#include <QTabWidget>
#include <QLabel>
#include <QTextBrowser>
#include <QTextDocument>
#include <QUrl>

#include <memory>

// the left-hand Studio column
class AssetBrowserRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theAssetBrowsersAreTheLeftHandStudioColumn();
    void aGroupMissingFromARestoredLayoutIsPutBack();
    void everyCellIsTallEnoughForItsWholeThumbnail();
    void aClickedStudioTabStaysOpenAndHowToFollowsBehindIt_data();
    void aClickedStudioTabStaysOpenAndHowToFollowsBehindIt();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(AssetBrowserRow, "assets-browser/AssetBrowserRow", 1710, 4);

void AssetBrowserRow::theAssetBrowsersAreTheLeftHandStudioColumn()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // JAN-509. §11.1's group 4 is a column of its own down the **left** edge,
    // and it is there on a fresh profile rather than something to be dragged
    // into place: "the left tab... which should already be there with assets
    // on it", asked for a fourth time.
    const UiSpec::DockGroup *spec = nullptr;
    for (const UiSpec::DockGroup &g : UiSpec::dockGroups()) {
        if (g.side == Qt::LeftDockWidgetArea)
            spec = &g;
    }
    QVERIFY2(spec, "no group in the specification defaults to the left column");
    // Templates since JAN-1018: the fourth browser, and the left column is
    // the one with the height for a fourth tab.
    QCOMPARE(spec->tabs, QStringList({QStringLiteral("Assets"), QStringLiteral("Gallery"),
                                      QStringLiteral("How To"), QStringLiteral("Templates")}));

    auto *dock = w.findChild<QDockWidget *>(QStringLiteral("studio:%1").arg(spec->group));
    QVERIFY(dock);
    QCOMPARE(w.dockWidgetArea(dock), Qt::LeftDockWidgetArea);
    QVERIFY(dock->isVisible());
    // And the other three are still the right-hand column, which is the half
    // of this that must not have moved.
    for (const UiSpec::DockGroup &g : UiSpec::dockGroups()) {
        if (g.side == Qt::LeftDockWidgetArea)
            continue;
        auto *other = w.findChild<QDockWidget *>(QStringLiteral("studio:%1").arg(g.group));
        QVERIFY2(other, qPrintable(g.group));
        QCOMPARE(w.dockWidgetArea(other), Qt::RightDockWidgetArea);
    }

    // The three browsers are tabs of it — real widgets, not the specification
    // built and disabled — and no longer overlays over the canvas.
    AssetsPanel *panel = w.assetsPanel();
    QVERIFY(panel);
    QVERIFY(w.galleryPanel());
    QVERIFY(w.howToPanel());
    for (QWidget *one : QList<QWidget *>{panel, w.galleryPanel(), w.howToPanel()}) {
        auto *holder = qobject_cast<QDockWidget *>(one->window());
        QVERIFY2(holder == nullptr, "a group 4 panel is inside the window, not a dock window");
        QVERIFY2(w.findChild<QDockWidget *>(QStringLiteral("studio:%1").arg(spec->group))
                     ->isAncestorOf(one),
                 qPrintable(one->objectName()));
    }
    // §12.4's side button is on it like any other group, and it offers the
    // *opposite* direction because this one starts on the left (JAN-504).
    auto *side = w.findChild<QToolButton *>(QStringLiteral("dockSide:%1").arg(spec->group));
    QVERIFY(side);

    // Insert ▸ Asset raises the tab rather than revealing an overlay.
    QVERIFY(w.isImplemented(QStringLiteral("insert.asset")));
    w.action(QStringLiteral("insert.asset"))->trigger();
    QVERIFY(w.isPanelVisibleForTest(QStringLiteral("assets")));
    QVERIFY(panel->shownCount() > 0);

    // The width the left column is given is the widest browser's, which is the
    // one thing §11.1's third table is still read for.
    const UiSpec::RailPanel *browser = UiSpec::railPanel(QStringLiteral("Assets"));
    QVERIFY(browser);
    QCOMPARE(browser->defaultWidth, 420);

    // Inserting puts real objects on the page. It does **not** close the
    // panel: a docked tab stays, which is why the pin went with the overlay.
    const int before = w.publication()->currentPage().objects.size();
    panel->showCategory(Asset::Category::Graphics);
    QVERIFY(panel->shownCount() > 0);
    const QStringList ids = panel->insertCurrent();
    QVERIFY(!ids.isEmpty());
    QCOMPARE(w.publication()->currentPage().objects.size(), before + ids.size());
    QVERIFY(w.isPanelVisibleForTest(QStringLiteral("assets")));
    // One undo entry, and it puts the page back.
    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Insert Asset"));
    w.undoStack()->stack()->undo();
    QCOMPARE(w.publication()->currentPage().objects.size(), before);

    // A background covers the page and goes to the back, wherever the
    // pointer was.
    panel->showCategory(Asset::Category::Backgrounds);
    const QStringList background = panel->insertCurrent();
    QCOMPARE(background.size(), 1);
    QCOMPARE(w.publication()->object(background.first())->box.size(),
             w.publication()->setup().size());
    QCOMPARE(w.publication()->currentPage().objects.first().id, background.first());
}

void AssetBrowserRow::everyCellIsTallEnoughForItsWholeThumbnail()
{
    // JAN-1003 d, Jan: clip art "shows only half the image (bottom half
    // missing)". The grid has uniform item sizes, so the first cell's size is
    // every cell's — and that size was taken before any thumbnail was drawn,
    // from a cell holding only its name: one text line, about 24px, into which
    // each 72px picture was then painted. Every cell size, at three widths of
    // the column, because the cut was the same at all of them.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    AssetsPanel *panel = w.assetsPanel();
    QVERIFY(panel);
    w.showAssets(Asset::Category::Graphics);
    auto *grid = panel->findChild<QListWidget *>();
    QVERIFY(grid);
    auto *size = panel->findChild<QComboBox *>(
        PanelCensus::name(QStringLiteral("assets"), QStringLiteral("Cell Size")));
    QVERIFY(size);
    auto *dock = qobject_cast<QDockWidget *>(panel->parentWidget());
    for (QWidget *p = panel; p && !dock; p = p->parentWidget())
        dock = qobject_cast<QDockWidget *>(p);
    QVERIFY(dock);

    for (int width : {240, 420, 600}) {
        w.resizeDocks({dock}, {width}, Qt::Horizontal);
        for (int index = 0; index < size->count(); ++index) {
            size->setCurrentIndex(index);
            QApplication::processEvents();
            QApplication::processEvents();
            const QSize icon = grid->iconSize();
            int seen = 0;
            for (int row = 0; row < grid->count(); ++row) {
                QListWidgetItem *cell = grid->item(row);
                const QRect at = grid->visualItemRect(cell);
                if (!at.intersects(grid->viewport()->rect()))
                    continue;
                ++seen;
                const QString where = QStringLiteral("%1 at %2px, %3 cells: \"%4\" is %5x%6 for a %7x%8 picture")
                                          .arg(size->itemText(index))
                                          .arg(width)
                                          .arg(grid->count())
                                          .arg(cell->text())
                                          .arg(at.width())
                                          .arg(at.height())
                                          .arg(icon.width())
                                          .arg(icon.height());
                QVERIFY2(at.height() >= icon.height() && at.width() >= icon.width(),
                         qPrintable(where));
            }
            QVERIFY2(seen > 0, qPrintable(size->itemText(index)));
        }
    }

    // And what goes on the page is the whole of it, not the half the cell
    // showed: the placed objects cover the design's own box.
    size->setCurrentIndex(1);
    QApplication::processEvents();
    grid->setCurrentRow(0);
    const Asset::Item item = Asset::items(Asset::Category::Graphics).first();
    const Asset::Design design = Asset::design(item);
    const QStringList ids = panel->insertCurrent();
    QVERIFY(!ids.isEmpty());
    QRectF placed;
    for (const QString &id : ids)
        placed = placed.united(w.publication()->object(id)->bounds());
    QVERIFY2(placed.height() >= design.box.height() - 0.01
                 && placed.width() >= design.box.width() - 0.01,
             qPrintable(QStringLiteral("placed %1x%2 of a %3x%4 design")
                            .arg(placed.width()).arg(placed.height())
                            .arg(design.box.width()).arg(design.box.height())));
}

void AssetBrowserRow::aClickedStudioTabStaysOpenAndHowToFollowsBehindIt_data()
{
    QTest::addColumn<int>("mode");
    QTest::newRow("light") << int(DesktopTheme::Mode::Light);
    QTest::newRow("dark") << int(DesktopTheme::Mode::Dark);
}

void AssetBrowserRow::aClickedStudioTabStaysOpenAndHowToFollowsBehindIt()
{
    // JAN-1003 e. How To is the tab the left column opens on, and a click on
    // another tab of it is the person choosing that tab: it opens and stays
    // open, and How To turns to the topic about it without coming back to
    // the front.
    QFETCH(int, mode);
    DesktopTheme::setMode(DesktopTheme::Mode(mode));
    const auto restore = qScopeGuard([] { DesktopTheme::setMode(DesktopTheme::Mode::Auto); });
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.isPanelVisibleForTest(QStringLiteral("how-to")));
    QTabWidget *tabs = nullptr;
    for (QWidget *p = w.howToPanel(); p && !tabs; p = p->parentWidget())
        tabs = qobject_cast<QTabWidget *>(p);
    QVERIFY(tabs);
    QVERIFY2(tabs->currentWidget()->isAncestorOf(w.howToPanel()), "How To is not the open tab");

    QTabBar *bar = tabs->tabBar();
    int assets = -1;
    for (int i = 0; i < bar->count(); ++i)
        if (bar->tabText(i) == QStringLiteral("Assets"))
            assets = i;
    QVERIFY(assets >= 0);
    QTest::mouseClick(bar, Qt::LeftButton, {}, bar->tabRect(assets).center());
    QTest::qWait(50);
    QApplication::processEvents();
    QCOMPARE(tabs->currentIndex(), assets);
    QVERIFY(tabs->currentWidget()->isAncestorOf(w.assetsPanel()));
    QCOMPARE(w.howToPanel()->currentTopic().id, QStringLiteral("insert-asset"));
}

void AssetBrowserRow::aGroupMissingFromARestoredLayoutIsPutBack()
{
    // Item 6's second requirement: the left column has to be there for Jan's
    // **existing** profile, not only a fresh one. He has a week of saved
    // layouts, none of which has ever heard of group 4, and the failure this
    // guards against is the new column being built and invisible while his
    // window comes back with three right-hand groups and the same empty left
    // edge he has been complaining about.
    //
    // What this case asserts is that *outcome*, through the public path a
    // startup actually takes, and deliberately not the mechanism — see the
    // note at the restore below, which is where my own first reading of Qt
    // turned out to be wrong.
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const UiSpec::DockGroup *spec = nullptr;
    for (const UiSpec::DockGroup &g : UiSpec::dockGroups()) {
        if (g.side == Qt::LeftDockWidgetArea)
            spec = &g;
    }
    QVERIFY(spec);
    auto *left = w.findChild<QDockWidget *>(QStringLiteral("studio:%1").arg(spec->group));
    QVERIFY(left);

    // A blob that predates the group: one whose stream carries no entry under
    // this dock's object name at all. Renaming the dock across the save is
    // what produces that, and absent-by-name is precisely what one of Jan's
    // old layouts is — the stream holds the three groups that existed, under
    // the names they had.
    //
    // `removeDockWidget()` before `saveState()` does **not** produce it, which
    // is what this case used to do: Qt keeps a placeholder for a dock taken
    // out of the layout so that showing it again puts it back, and
    // `saveState()` writes the placeholder out like any other item.
    const QString real = left->objectName();
    left->setObjectName(real + QStringLiteral(" (pre-JAN-509)"));
    const QByteArray older = w.saveState();
    left->setObjectName(real);
    QVERIFY(!older.isEmpty());

    // And here is the correction, recorded because the comment that used to
    // stand here asserted the opposite and was wrong. `restoreState()` does
    // **not** leave a dock the stream has never heard of in no area at all: it
    // leaves it where it already is. Measured both ways round — removed first,
    // and renamed as above — and the group comes back `LeftDockWidgetArea`
    // either way.
    //
    // So the empty left edge is not reachable through this path, and
    // `migrateDockAreas()` is insurance rather than the mechanism: it is a
    // no-op here, and a case claiming to prove it would be claiming something
    // false. What matters to Jan is the outcome, and the outcome is asserted
    // below through `applyWorkspaceLayout()` — the path `main()` actually
    // takes at startup. If a Qt upgrade, or a future edit to the restore,
    // ever did drop the group out of the layout, this case fails, whichever of
    // the two puts it back.
    QVERIFY(w.restoreState(older));
    QCOMPARE(w.dockWidgetArea(left), Qt::LeftDockWidgetArea);

    // The outcome, through the public path: an older layout applied, and the
    // group still on the side §11.1 gives it, and visible.
    App::Session::Layout layout;
    layout.name = QStringLiteral("JAN-509 older");
    layout.state = older;
    QString error;
    QVERIFY2(App::Session::saveLayout(layout, &error), qPrintable(error));
    w.applyWorkspaceLayout(layout.name);
    QCOMPARE(w.dockWidgetArea(left), Qt::LeftDockWidgetArea);
    QVERIFY(left->isVisible());
    QVERIFY(App::Session::removeLayout(layout.name));
}

// applying an asset, and searching for one
class AssetApplyRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theAssetBrowserAppliesAStyleToTheSelection();
    void theAssetSearchRebuildsTheGridOncePerPauseAndNotOncePerCharacter();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(AssetApplyRow, "assets-browser/AssetApplyRow", 1720, 2);

void AssetApplyRow::theAssetBrowserAppliesAStyleToTheSelection()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(40, 40, 120, 80);
    const QString id = w.publication()->addObject(o);

    w.showAssets(Asset::Category::Styles);
    AssetsPanel *panel = w.assetsPanel();
    QVERIFY(panel->shownCount() > 0);
    const int objects = w.publication()->currentPage().objects.size();

    // With nothing selected a style is not an insertion: nothing is placed and
    // nothing is styled.
    w.canvas()->setSelection({});
    panel->setSelection({});
    QVERIFY(panel->insertCurrent().isEmpty());
    QCOMPARE(w.publication()->currentPage().objects.size(), objects);

    // With a selection it is applied **by name**, so redefining the style
    // would repaint the object (parity H).
    w.canvas()->setSelection({id});
    panel->setSelection({id});
    const QStringList styled = panel->insertCurrent();
    QCOMPARE(styled, QStringList{id});
    QVERIFY(!w.publication()->object(id)->objectStyle.isEmpty());
    QCOMPARE(w.publication()->currentPage().objects.size(), objects);
    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Apply Style"));
}

void AssetApplyRow::theAssetSearchRebuildsTheGridOncePerPauseAndNotOncePerCharacter()
{
    // JAN-541. `QLineEdit::textChanged` fires once per character and filling
    // the grid draws a thumbnail for every cell in view, so typing a word used
    // to be six rebuilds — and with Jan's 828 pack assets attached a match of
    // a few hundred is a few hundred JPEG XR decodes on the GUI thread, per
    // character. It stuttered under his fingers, and this is the case rather
    // than the feel of it.
    MainWindow w;
    AssetsPanel *panel = w.assetsPanel();
    QVERIFY(panel);
    panel->showCategory(Asset::Category::Graphics);
    const int listed = panel->shownCount();
    QVERIFY(listed > 0);

    auto *search = panel->findChild<QLineEdit *>(
        PanelCensus::name(QStringLiteral("assets"), QStringLiteral("Search")));
    QVERIFY(search);

    // A word whose matches are a different set from the category now shown,
    // so that "the grid changed" is a thing this case can actually see.
    const QString word = QStringLiteral("arrow");
    const int matches = Asset::search(word).size();
    QVERIFY(matches > 0);
    QVERIFY(matches != listed);

    for (int typed = 1; typed <= word.size(); ++typed) {
        search->setText(word.left(typed));
        QCOMPARE(panel->shownCount(), listed);
    }
    // The pause answers, and answers once.
    QVERIFY(AssetsPanel::searchDelayMs() > 0);
    QTRY_COMPARE(panel->shownCount(), matches);

    // Clearing it is a keystroke like any other and goes back the same way.
    search->clear();
    QCOMPARE(panel->shownCount(), matches);
    QTRY_COMPARE(panel->shownCount(), listed);
}

// the brand kit (JAN-1086)
class BrandKitRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aKitSetUpOnceIsUsedInTwoPublications();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(BrandKitRow, "assets-browser/BrandKitRow", 1725, 1);

void BrandKitRow::aKitSetUpOnceIsUsedInTwoPublications()
{
    // The kits are kept in the data directory, so it is pointed into this
    // test's own scratch directory for the length of the case.
    const QByteArray dataHome = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", m_dir.filePath(QStringLiteral("share")).toUtf8());
    const auto restore = qScopeGuard([&dataHome] {
        if (dataHome.isEmpty())
            qunsetenv("XDG_DATA_HOME");
        else
            qputenv("XDG_DATA_HOME", dataHome);
    });
    QVERIFY(TestEnvironment::dataInScratch(Asset::brandKitsPath(), m_dir.path()));
    QVERIFY(Asset::saveBrandKits({}));

    // A face this machine certainly has, other than the default the new text
    // is set in, so the change can be seen.
    QStringList families = QFontDatabase::families();
    families.removeAll(Text::ResolvedChar().family);
    QVERIFY(!families.isEmpty());
    const QString headingFace = families.first();
    const QString logoFile = testPicture(QStringLiteral("press-mark.png"), 300, 150);
    const QColor red(200, 30, 40);

    const auto showSwatches = [](MainWindow &w) {
        QWidget *panel = w.findChild<QWidget *>(QStringLiteral("panel:swatches"));
        QVERIFY(panel);
        for (QTabWidget *tabs : w.findChildren<QTabWidget *>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->widget(i) == panel || tabs->widget(i)->isAncestorOf(panel))
                    tabs->setCurrentIndex(i);
        QApplication::processEvents();
        QVERIFY(panel->isVisible());
    };
    const auto clickCell = [](QListWidget *grid, int row) {
        QListWidgetItem *item = grid->item(row);
        QVERIFY(item);
        grid->scrollToItem(item);
        QTest::mouseClick(grid->viewport(), Qt::LeftButton, {},
                          grid->visualItemRect(item).center());
        QApplication::processEvents();
    };

    // Use the kit in @a w: a brand colour on a shape, the heading font on a
    // text object in one click, and the logo. Returns the logo's id.
    const auto useKit = [&](MainWindow &w) -> QString {
        Scene scene(&w);
        [&] { QVERIFY(QTest::qWaitForWindowExposed(&w)); }();
        const QString shape = scene.shape(QStringLiteral("rectangle"), QRectF(60, 60, 160, 90));
        const QString text = scene.artisticText(QRectF(60, 200, 300, 60),
                                                QStringLiteral("Spring List"));
        if (text.isEmpty())
            return {};

        // Swatches: a publication with no palette of its own opens on the kit.
        showSwatches(w);
        auto *palette = w.findChild<QComboBox *>(QStringLiteral("panel:swatches:Palette"));
        auto *swatches = w.findChild<QListWidget *>(QStringLiteral("panel:swatches:Swatches"));
        if (!palette || !swatches)
            return {};
        [&] {
            QCOMPARE(palette->currentData().toString(), QStringLiteral("brand:ladywell-press"));
            QCOMPARE(palette->currentText(), QStringLiteral("Brand Kit: Ladywell Press"));
            QCOMPARE(swatches->count(), 1);
            QCOMPARE(swatches->item(0)->toolTip(), QStringLiteral("Press Red"));
        }();
        w.canvas()->setSelection({shape});
        QApplication::processEvents();
        clickCell(swatches, 0);
        [&] {
            QCOMPARE(w.publication()->object(shape)->fill.colour().rgbApproximation(), red);
        }();

        // Assets ▸ Brand Kit: one click on the heading font sets the selected
        // text in it.
        w.showAssets(Asset::Category::BrandKit);
        AssetsPanel *panel = w.assetsPanel();
        auto *grid = panel->findChild<QListWidget *>();
        [&] {
            QCOMPARE(panel->shownCount(), 2);   // the heading font, the logo
            QCOMPARE(grid->item(0)->text(), QStringLiteral("Heading — %1").arg(headingFace));
        }();
        w.canvas()->setSelection({text});
        panel->setSelection({text});
        clickCell(grid, 0);
        const QString storyId = w.publication()->storyIdForFrame(text);
        [&] {
            QCOMPARE(w.publication()->storyCharFormat(storyId).family, headingFace);
            QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Brand Font"));
            QCOMPARE(w.publication()->story(storyId)->plainText(), QStringLiteral("Spring List"));
        }();

        // The logo is inserted from the same tab, embedded.
        w.canvas()->setSelection({});
        panel->setSelection({});
        grid->setCurrentRow(1);
        const QStringList logo = panel->insertCurrent();
        if (logo.size() != 1)
            return {};
        const Doc::PageObject *o = w.publication()->object(logo.first());
        [&] {
            QCOMPARE(o->type, Doc::ObjectType::Picture);
            QVERIFY(o->source.startsWith(QLatin1String("asset:")));
            QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Insert Asset"));
        }();
        return logo.first();
    };

    // --- set the kit up, in the dialog, from the Format menu ---------------
    MainWindow first;
    first.resize(1200, 900);
    first.show();
    QVERIFY(QTest::qWaitForWindowExposed(&first));
    QVERIFY(first.isImplemented(QStringLiteral("format.brand-kit")));
    bool drove = false;
    QTimer::singleShot(0, this, [&] {
        auto *dialog = qobject_cast<BrandKitDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        // A failed check returns early; the dialog must not be left open.
        const auto close = qScopeGuard([dialog] {
            if (dialog->isVisible())
                dialog->reject();
        });
        QCOMPARE(dialog->kits().size(), 0);
        dialog->newKit(QStringLiteral("Ladywell Press"));
        dialog->addColour(QStringLiteral("Press Red"), red);
        // The font is chosen the way a person does: in its drop-down.
        auto *heading = dialog->findChild<QComboBox *>(QStringLiteral("brandKitFont:heading"));
        QVERIFY(heading);
        heading->setCurrentIndex(heading->findText(headingFace));
        QString error;
        QVERIFY2(dialog->addLogo(logoFile, &error), qPrintable(error));
        QCOMPARE(dialog->findChild<QListWidget *>(QStringLiteral("brandKitColours"))->count(), 1);
        QCOMPARE(dialog->findChild<QListWidget *>(QStringLiteral("brandKitLogos"))->count(), 1);
        QCOMPARE(dialog->kits().first().headingFont, headingFace);
        // Nothing is on disk until OK.
        QVERIFY(Asset::brandKits().isEmpty());
        drove = true;
        dialog->accept();
    });
    first.action(QStringLiteral("format.brand-kit"))->trigger();
    QVERIFY(drove);
    QCOMPARE(Asset::brandKits().size(), 1);
    QCOMPARE(Asset::brandKits().first().id, QStringLiteral("ladywell-press"));
    QVERIFY(first.hintText().contains(QStringLiteral("Brand kits saved")));

    // --- and use it in two different publications ---------------------------
    const QString firstLogo = useKit(first);
    QVERIFY(!firstLogo.isEmpty());
    const QString fileA = m_dir.filePath(QStringLiteral("letterhead.pagc"));
    first.publication()->setFilePath(fileA);
    QVERIFY(first.save());

    const QString fileB = m_dir.filePath(QStringLiteral("flyer.pagc"));
    {
        MainWindow second;
        second.resize(1200, 900);
        const QString secondLogo = useKit(second);
        QVERIFY(!secondLogo.isEmpty());
        QVERIFY(second.publication() != first.publication());
        second.publication()->setFilePath(fileB);
        QVERIFY(second.save());
    }

    // --- export it, delete it, import it back ------------------------------
    const QString exported = m_dir.filePath(QStringLiteral("ladywell.pagebrand"));
    drove = false;
    QTimer::singleShot(0, this, [&] {
        auto *dialog = qobject_cast<BrandKitDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        // A failed check returns early; the dialog must not be left open.
        const auto close = qScopeGuard([dialog] {
            if (dialog->isVisible())
                dialog->reject();
        });
        QCOMPARE(dialog->kits().size(), 1);
        QString error;
        QVERIFY2(dialog->exportCurrent(exported, &error), qPrintable(error));
        dialog->deleteCurrent();
        QVERIFY(dialog->kits().isEmpty());
        QVERIFY2(dialog->importFile(exported, &error), qPrintable(error));
        QCOMPARE(dialog->kits().size(), 1);
        drove = true;
        dialog->accept();
    });
    first.action(QStringLiteral("format.brand-kit"))->trigger();
    QVERIFY(drove);
    QCOMPARE(Asset::brandKits().size(), 1);
    const Asset::BrandKit back = Asset::brandKits().first();
    QCOMPARE(back.name, QStringLiteral("Ladywell Press"));
    QCOMPARE(back.colours.size(), 1);
    QCOMPARE(back.headingFont, headingFace);
    QCOMPARE(back.logos.size(), 1);

    // --- the publications keep what they took, with no kit at all ----------
    QVERIFY(Asset::saveBrandKits({}));
    for (const QString &file : {fileA, fileB}) {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY2(w.openFile(file), qPrintable(w.hintText()));
        int pictures = 0;
        int branded = 0;
        for (const Doc::PageObject &o : w.publication()->currentPage().objects) {
            if (o.type == Doc::ObjectType::Picture && o.source.startsWith(QLatin1String("asset:"))
                && !w.publication()->asset(o.source.mid(6)).isEmpty())
                ++pictures;
            if (o.type == Doc::ObjectType::ArtisticText
                && w.publication()->storyCharFormat(o.storyId).family == headingFace)
                ++branded;
        }
        QCOMPARE(pictures, 1);
        QCOMPARE(branded, 1);
        // And Assets ▸ Brand Kit says how to make one.
        w.showAssets(Asset::Category::BrandKit);
        QCOMPARE(w.assetsPanel()->shownCount(), 0);
        QVERIFY(w.assetsPanel()->findChild<QLabel *>(QStringLiteral("assetCaption"))
                    ->text()
                    .contains(QStringLiteral("Format ▸ Brand Kit")));
    }
}

// the gallery
class GalleryRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theGalleryInsertsALogoAsAGroup();
    void aClickedGalleryTabInsertsOnDoubleClick_data();
    void aClickedGalleryTabInsertsOnDoubleClick();
    void aClickedGalleryTabInsertsWithTheInsertButton();
    void aGalleryCellDraggedOntoThePageLandsWhereItWasDropped();
    void anAssetsCellDraggedOntoThePageLandsWhereItWasDropped();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(GalleryRow, "assets-browser/GalleryRow", 1730, 5);

namespace {

/** Open the left column's @a tab the way Jan does — by clicking it, not by
 *  Insert ▸ Gallery Item, which is the route that used to hand the panel the
 *  document (JAN-1159). */
bool clickStudioTab(QWidget *panel, const QString &tab)
{
    QTabWidget *tabs = nullptr;
    for (QWidget *p = panel; p && !tabs; p = p->parentWidget())
        tabs = qobject_cast<QTabWidget *>(p);
    if (!tabs)
        return false;
    QTabBar *bar = tabs->tabBar();
    for (int i = 0; i < bar->count(); ++i) {
        if (bar->tabText(i) != tab)
            continue;
        QTest::mouseClick(bar, Qt::LeftButton, {}, bar->tabRect(i).center());
        QTest::qWait(50);
        QApplication::processEvents();
        return tabs->currentWidget()->isAncestorOf(panel);
    }
    return false;
}

/** Drop what @a grid would drag for its current cell onto the canvas at
 *  @a pagePoint, as Qt delivers a drop: enter, then drop, on the viewport.
 *  The MIME data is the grid's own, so the grid's half is tested too. */
bool dropCurrentCell(CanvasView *canvas, QListWidget *grid, const QPointF &pagePoint)
{
    // The half of a real drag this cannot simulate is the grid starting one,
    // and that is off whenever `setMovement(Static)` runs after drag was
    // switched on — which is how the first cut of JAN-1159 passed here and
    // did nothing on the desktop.
    if (!grid->dragEnabled())
        return false;
    std::unique_ptr<QMimeData> mime(
        grid->model()->mimeData({grid->currentIndex()}));
    if (!mime)
        return false;
    const QPointF at = canvas->toViewport(pagePoint);
    QDragEnterEvent enter(at.toPoint(), Qt::CopyAction | Qt::MoveAction, mime.get(),
                          Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(canvas->viewport(), &enter);
    if (!enter.isAccepted() || enter.dropAction() != Qt::CopyAction)
        return false;
    QDropEvent drop(at, Qt::CopyAction | Qt::MoveAction, mime.get(), Qt::LeftButton,
                    Qt::NoModifier);
    QApplication::sendEvent(canvas->viewport(), &drop);
    return drop.isAccepted() && drop.dropAction() == Qt::CopyAction;
}

} // namespace

void GalleryRow::aClickedGalleryTabInsertsOnDoubleClick_data()
{
    QTest::addColumn<int>("category");
    for (Asset::GalleryCategory category : Asset::galleryCategories())
        QTest::newRow(qPrintable(Asset::galleryCategoryName(category)))
            << static_cast<int>(category);
}

void GalleryRow::aClickedGalleryTabInsertsOnDoubleClick()
{
    // JAN-1159, Jan on 1 January 2027: "opened the gallery>logos, but
    // couldn't drag nor double click the logo to add it to the document".
    QFETCH(int, category);
    const auto chosen = static_cast<Asset::GalleryCategory>(category);

    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    GalleryPanel *panel = w.galleryPanel();
    QVERIFY(clickStudioTab(panel, QStringLiteral("Gallery")));

    // My Designs is empty on a fresh profile: keep one, as Add Your Own does.
    QString mine;
    auto forget = qScopeGuard([&mine] {
        if (!mine.isEmpty())
            Asset::removeFromGallery(mine);
    });
    if (chosen == Asset::GalleryCategory::MyDesigns) {
        panel->showCategory(Asset::GalleryCategory::Logos);
        const QStringList logo = panel->insertCurrent();
        QVERIFY(!logo.isEmpty());
        mine = Asset::addToGallery(
            QStringLiteral("JAN-1159 mine"),
            Asset::fromPage(w.publication(), w.publication()->currentPageIndex(), logo));
        QVERIFY(!mine.isEmpty());
    }
    panel->showCategory(chosen);
    QApplication::processEvents();
    QVERIFY(panel->shownCount() > 0);

    auto *grid = panel->findChild<QListWidget *>();
    QVERIFY(grid);
    QVERIFY(grid->currentItem());
    const int before = w.publication()->currentPage().objects.size();
    const QPoint cell = grid->visualItemRect(grid->currentItem()).center();
    // A real double-click is a click and then a double-click event; Qt 6's
    // `mouseDClick` alone is only the second half, which an item view ignores
    // because it never saw the press.
    QTest::mouseClick(grid->viewport(), Qt::LeftButton, {}, cell);
    QTest::mouseDClick(grid->viewport(), Qt::LeftButton, {}, cell);
    QApplication::processEvents();

    QVERIFY2(w.publication()->currentPage().objects.size() > before,
             qPrintable(w.hintText()));
    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Insert Gallery Item"));
    QVERIFY(!w.canvas()->selection().isEmpty());
    QVERIFY(w.hintText().contains(QStringLiteral("Inserted")));
}

void GalleryRow::aClickedGalleryTabInsertsWithTheInsertButton()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    GalleryPanel *panel = w.galleryPanel();
    QVERIFY(clickStudioTab(panel, QStringLiteral("Gallery")));

    QToolButton *insert = nullptr;
    for (QToolButton *b : panel->findChildren<QToolButton *>())
        if (b->text() == QStringLiteral("Insert"))
            insert = b;
    QVERIFY(insert);
    QVERIFY(insert->isEnabled());
    const int before = w.publication()->currentPage().objects.size();
    QTest::mouseClick(insert, Qt::LeftButton);
    QApplication::processEvents();
    QVERIFY2(w.publication()->currentPage().objects.size() > before,
             qPrintable(w.hintText()));
    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Insert Gallery Item"));
}

void GalleryRow::aGalleryCellDraggedOntoThePageLandsWhereItWasDropped()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    GalleryPanel *panel = w.galleryPanel();
    QVERIFY(clickStudioTab(panel, QStringLiteral("Gallery")));
    panel->showCategory(Asset::GalleryCategory::Logos);
    auto *grid = panel->findChild<QListWidget *>();
    QVERIFY(grid && grid->currentItem());
    const int cells = grid->count();

    const Doc::Publication *p = w.publication();
    const QPointF where = p->setup().marginRect().topLeft() + QPointF(120, 90);
    QVERIFY(dropCurrentCell(w.canvas(), grid, where));
    QApplication::processEvents();

    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Insert Gallery Item"));
    const QStringList ids = w.canvas()->selection();
    QVERIFY(ids.size() > 1);
    // The design's box — what the thumbnail shows — is centred on the point
    // it was let go at. The drawn parts can sit inside that box off-centre,
    // so the check is that they cover the point, and that a second drop
    // moves them by exactly the distance between the two points.
    const QRectF first = p->boundsOf(ids);
    QVERIFY(first.contains(where));
    const QPointF step(60, 40);
    QVERIFY(dropCurrentCell(w.canvas(), grid, where + step));
    QApplication::processEvents();
    const QRectF second = p->boundsOf(w.canvas()->selection());
    QVERIFY(QLineF(second.topLeft() - first.topLeft(), step).length() < 0.01);
    QVERIFY(w.hintText().contains(QStringLiteral("Inserted")));
    // A copy, never a move: the logo is still in the gallery.
    QCOMPARE(grid->count(), cells);
}

void GalleryRow::anAssetsCellDraggedOntoThePageLandsWhereItWasDropped()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    AssetsPanel *panel = w.assetsPanel();
    QVERIFY(clickStudioTab(panel, QStringLiteral("Assets")));
    panel->showCategory(Asset::Category::Graphics);
    QApplication::processEvents();
    if (panel->shownCount() == 0)
        QSKIP("no Graphics assets in this library");
    auto *grid = panel->findChild<QListWidget *>();
    QVERIFY(grid);
    grid->setCurrentRow(0);
    QVERIFY(!panel->currentItem().isNull());

    const Doc::Publication *p = w.publication();
    const QPointF where = p->setup().marginRect().topLeft() + QPointF(150, 110);
    QVERIFY(dropCurrentCell(w.canvas(), grid, where));
    QApplication::processEvents();

    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Insert Asset"));
    const QStringList ids = w.canvas()->selection();
    QVERIFY(!ids.isEmpty());
    const QPointF centre = p->boundsOf(ids).center();
    QVERIFY2(QLineF(centre, where).length() < 1.0,
             qPrintable(QStringLiteral("centred at %1,%2, dropped at %3,%4")
                            .arg(centre.x()).arg(centre.y()).arg(where.x()).arg(where.y())));
}

void GalleryRow::theGalleryInsertsALogoAsAGroup()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QVERIFY(w.isImplemented(QStringLiteral("insert.gallery-item")));
    w.action(QStringLiteral("insert.gallery-item"))->trigger();
    QVERIFY(w.isPanelVisibleForTest(QStringLiteral("gallery")));
    GalleryPanel *panel = w.galleryPanel();
    QVERIFY(panel->shownCount() > 0);

    const QStringList ids = panel->insertCurrent();
    QVERIFY(ids.size() > 1);
    // A logo arrives as a logo, not as three loose shapes.
    const QString groupId = w.publication()->object(ids.first())->groupId;
    QVERIFY(!groupId.isEmpty());
    for (const QString &id : ids)
        QCOMPARE(w.publication()->object(id)->groupId, groupId);
    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Insert Gallery Item"));
}

// the How To panel
class HowToRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theHowToPanelOnlyOffersCommandsThisBuildHas();
    void everyHowToPictureCanStillBeTaken();
    void theHowToPanelShowsAPictureUnderItsStep();
    void doItSaysWhatToSelectAndOpensTheSpotRoute();
    void theGuidesPicturesOfTheWindowCanStillBeTaken();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(HowToRow, "assets-browser/HowToRow", 1740, 5);

void HowToRow::theHowToPanelOnlyOffersCommandsThisBuildHas()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QVERIFY(w.isImplemented(QStringLiteral("help.how-to-panel")));
    w.action(QStringLiteral("help.how-to-panel"))->trigger();
    QVERIFY(w.isPanelVisibleForTest(QStringLiteral("how-to")));

    HowToPanel *panel = w.howToPanel();
    QCOMPARE(panel->shownCount(), Asset::howToTopics().size());

    // Every topic that names an action names one the window actually has —
    // which is the assertion the model test could not make, because it has no
    // window to ask.
    const QStringList ids = w.actionIds();
    int runnable = 0;
    for (const Asset::HowToTopic &topic : Asset::howToTopics()) {
        if (topic.action.isEmpty())
            continue;
        // `panel:<id>:<label>` names a panel control, not an action — and
        // the control has to be there for Do It to land on it.
        if (topic.action.startsWith(QLatin1String("panel:"))) {
            QVERIFY2(w.findChild<QWidget *>(PanelCensus::name(
                             topic.action.section(QLatin1Char(':'), 1, 1),
                             topic.action.section(QLatin1Char(':'), 2))),
                     qPrintable(topic.action));
            continue;
        }
        QVERIFY2(ids.contains(topic.action), qPrintable(topic.action));
        if (w.isImplemented(topic.action))
            ++runnable;
    }
    QVERIFY2(runnable >= 15, qPrintable(QString::number(runnable)));

    // The steps are shown as a numbered list, and Do It runs the command.
    panel->showTopic(QStringLiteral("placeholder-text"));
    QCOMPARE(panel->currentTopic().id, QStringLiteral("placeholder-text"));
    QVERIFY(panel->shownSteps().contains(QStringLiteral("<ol>")));
    QVERIFY(panel->shownSteps().contains(QStringLiteral("F5")));

    auto *doIt = panel->findChild<QToolButton *>(
        PanelCensus::name(QStringLiteral("how-to"), QStringLiteral("Do It")));
    QVERIFY(doIt);
    QVERIFY(doIt->isEnabled());

    // A topic that is something to read rather than a command disables it
    // instead of doing nothing.
    panel->showTopic(QStringLiteral("crop-picture"));
    QVERIFY(!doIt->isEnabled());
}

void HowToRow::doItSaysWhatToSelectAndOpensTheSpotRoute()
{
    // JAN-1032, from the JAN-1026 sweep. Five Do It buttons did nothing and
    // said nothing when the selection was not what their command works on,
    // and Print in a spot colour opened Colour Schemes, which has no spot
    // setting.
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.action(QStringLiteral("help.how-to-panel"))->trigger();
    HowToPanel *panel = w.howToPanel();
    auto *doIt = panel->findChild<QToolButton *>(
        PanelCensus::name(QStringLiteral("how-to"), QStringLiteral("Do It")));
    QVERIFY(doIt);
    w.canvas()->clearSelection();

    const struct
    {
        const char *topic;
        const char *says;
    } rows[] = {
        // Ordered so no two neighbours say the same thing: the hint bar is
        // not cleared between them, so a repeat would pass on the last one's.
        {"flow-text", "two or more text frames"},
        {"cutout", "Select a picture"},
        {"placeholder-text", "Select a text frame"},
        {"photo-filters", "Select a picture"},
        {"arrange-objects", "two or more objects"},
    };
    for (const auto &row : rows) {
        panel->showTopic(QLatin1String(row.topic));
        QVERIFY2(doIt->isEnabled(), row.topic);
        doIt->click();
        QVERIFY2(w.hintText().contains(QLatin1String(row.says)),
                 qPrintable(QStringLiteral("%1: %2").arg(QLatin1String(row.topic),
                                                         w.hintText())));
        QVERIFY2(!QApplication::activeModalWidget(), row.topic);
    }

    // Focus is only given in the window QApplication thinks is active.
    w.activateWindow();
    QTRY_COMPARE(QApplication::activeWindow(), &w);
    panel->showTopic(QStringLiteral("spot-colour"));
    QVERIFY(doIt->isEnabled());
    doIt->click();
    QVERIFY(!QApplication::activeModalWidget()); // not Colour Schemes
    QVERIFY(w.isPanelVisibleForTest(QStringLiteral("colour")));
    QWidget *spot = w.findChild<QWidget *>(
        PanelCensus::name(QStringLiteral("colour"), QStringLiteral("Spot Colour")));
    QVERIFY(spot);
    QVERIFY(spot->isVisible());
    QTRY_VERIFY(spot->hasFocus());
    QVERIFY2(w.hintText().contains(QStringLiteral("Spot Colour")), qPrintable(w.hintText()));
}

void HowToRow::everyHowToPictureCanStillBeTaken()
{
    // JAN-998. The pictures are taken by `--howto-shots`, from targets the
    // topics name. A menu item renamed, a tool moved off the rail or a dialog
    // that no longer opens would leave the picture on disk describing an
    // application that has gone — so every target is staged and photographed
    // here, and one this window cannot stage fails by name.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    for (const Asset::HowToTopic &topic : Asset::howToTopics()) {
        for (const Asset::HowToShot &shot : topic.shots) {
            QString why;
            const QImage picture = w.howToShot(shot.target, &why);
            QVERIFY2(!picture.isNull(),
                     qPrintable(QStringLiteral("%1 (%2): %3").arg(shot.key, shot.target, why)));
            QVERIFY2(picture.width() >= 40 && picture.height() >= 20, qPrintable(shot.key));
        }
    }
    // Staging closes what it opened: no menu, flyout or dialog is left up.
    QVERIFY(!QApplication::activeModalWidget());
    QVERIFY(!QApplication::activePopupWidget());
}

void HowToRow::theGuidesPicturesOfTheWindowCanStillBeTaken()
{
    // JAN-1121. The User Guide opens "The window" on a picture of it with
    // every part numbered, and shows some parts again on their own. A part
    // renamed away or a bar no longer shown fails here by name, rather than
    // leaving the guide's numbers pointing at nothing.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    if (Doc::Publication *p =
            Asset::createFromTemplate(QStringLiteral("poster-event"), QString(), &w))
        w.adoptForScreenshot(p);

    QString why;
    const QImage whole = w.guideShot(QString(), &why);
    QVERIFY2(!whole.isNull(), qPrintable(why));
    QCOMPARE(whole.deviceIndependentSize().toSize(), QSize(1280, 880));
    for (const QString &part : Asset::windowCloseUps()) {
        const QImage one = w.guideShot(part, &why);
        QVERIFY2(!one.isNull(), qPrintable(QStringLiteral("%1: %2").arg(part, why)));
        QVERIFY2(one.width() >= 20 && one.height() >= 20, qPrintable(part));
    }
    QVERIFY(w.guideShot(QStringLiteral("no-such-part"), &why).isNull());

    // Staging puts the window back the way it was.
    QCOMPARE(w.size(), QSize(1440, 900));
    QVERIFY(!w.action(QStringLiteral("view.toolbars.attributes"))->isChecked());
    QVERIFY(!w.action(QStringLiteral("view.toolbars.arrange"))->isChecked());
}

void HowToRow::theHowToPanelShowsAPictureUnderItsStep()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.action(QStringLiteral("help.how-to-panel"))->trigger();
    HowToPanel *panel = w.howToPanel();

    // Flow text has three pictures — the tool, Link Frames, AutoFlow — and
    // each sits inside the step that names it.
    panel->showTopic(QStringLiteral("flow-text"));
    QCOMPARE(panel->shownShots(),
             QStringList({QStringLiteral("flow-text-1"), QStringLiteral("flow-text-2"),
                          QStringLiteral("flow-text-3")}));
    const QString html = panel->shownSteps();
    QCOMPARE(html.count(QStringLiteral("<img")), 3);
    const QStringList items = html.split(QStringLiteral("<li>"));
    QVERIFY(items.at(1).contains(QStringLiteral("flow-text-1")));
    QVERIFY(items.at(2).contains(QStringLiteral("flow-text-2")));
    QVERIFY(items.at(4).contains(QStringLiteral("flow-text-3")));

    // Never wider than the panel: nothing to scroll sideways to.
    auto *steps = panel->findChild<QTextBrowser *>();
    QVERIFY(steps);
    QTRY_VERIFY(steps->document()->size().width() <= steps->viewport()->width() + 1);
    QCOMPARE(steps->horizontalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);

    // The panel's picture is the panel theme's one.
    const bool dark = DesktopTheme::isDark(panel->palette().color(QPalette::Window));
    const QImage shown(Asset::howToShotPath(QStringLiteral("flow-text-1"), dark));
    QVERIFY(!shown.isNull());

    // Taken at two pixels to one (JAN-1121), and shown at half that, so the
    // panel is no bigger for it: the picture under the step is never wider
    // than the picture's own logical width.
    QCOMPARE(shown.width() % 2, 0);
    const QSize logical = shown.size() / Asset::kHowToShotRatio;
    const QImage inPanel = steps->document()
                               ->resource(QTextDocument::ImageResource,
                                          QUrl(QStringLiteral("howto:flow-text-1")))
                               .value<QImage>();
    QVERIFY(!inPanel.isNull());
    QVERIFY2(inPanel.deviceIndependentSize().width() <= logical.width() + 0.5,
             qPrintable(QStringLiteral("shown %1 wide, the picture is %2")
                            .arg(inPanel.deviceIndependentSize().width())
                            .arg(logical.width())));

    // A click shows it at full size: its own logical size, which is what it
    // was before JAN-1121 doubled its pixels. (QLabel hands back its copy at
    // the screen's ratio, so the pixel count is the screen's business.)
    QDialog *big = panel->enlargeShot(QStringLiteral("flow-text-1"));
    QVERIFY(big);
    auto *label = big->findChild<QLabel *>();
    QVERIFY(label);
    QCOMPARE(label->pixmap().deviceIndependentSize().toSize(), logical);
    big->close();

    // Search still finds a topic and still shows its pictures.
    auto *search = panel->findChild<QLineEdit *>();
    QVERIFY(search);
    search->setText(QStringLiteral("lorem"));
    QCOMPARE(panel->currentTopic().id, QStringLiteral("placeholder-text"));
    QCOMPARE(panel->shownShots(), QStringList({QStringLiteral("placeholder-text-1")}));
}

// Assets ▸ Online (JAN-1097)
class OnlineAssetsRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void anOnlinePhotoIsPlacedWithItsCreditAndPreflightAsksForIt();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(OnlineAssetsRow, "assets-browser/OnlineAssetsRow", 1727, 1);

void OnlineAssetsRow::anOnlinePhotoIsPlacedWithItsCreditAndPreflightAsksForIt()
{
    // No network in a test: every request is answered here, in the shapes
    // Openverse and Iconify were measured sending on 30 December 2026.
    QByteArray png;
    {
        QImage image(400, 300, QImage::Format_RGB32);
        image.fill(QColor(30, 90, 160));
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
    }
    const QByteArray openverse = R"({"result_count":2,"page_count":1,"page_size":20,"page":1,
      "results":[
       {"id":"94f51e61","title":"Lighthouse","foreign_landing_url":"https://www.flickr.com/photos/x/1",
        "url":"https://live.staticflickr.com/1/lighthouse_b.jpg","creator":"Kenneth Moore",
        "creator_url":"https://www.flickr.com/photos/x","license":"by","license_version":"2.0",
        "license_url":"https://creativecommons.org/licenses/by/2.0/","provider":"flickr",
        "attribution":"\"Lighthouse\" by Kenneth Moore is licensed under CC BY 2.0.",
        "thumbnail":"https://api.openverse.org/v1/images/94f51e61/thumb/"},
       {"id":"0c0c0c0c","title":"Harbour","foreign_landing_url":"https://commons.wikimedia.org/x",
        "url":"https://upload.wikimedia.org/harbour.jpg","creator":"Someone","license":"cc0",
        "license_version":"1.0","attribution":"\"Harbour\" by Someone is marked with CC0 1.0.",
        "thumbnail":"https://api.openverse.org/v1/images/0c0c0c0c/thumb/"}]})";
    const QByteArray iconify = R"({"icons":["mdi:lighthouse","nc-set:lighthouse"],"total":2,
      "collections":{
       "mdi":{"name":"Material Design Icons","author":{"name":"Pictogrammers"},
              "license":{"title":"Apache 2.0","spdx":"Apache-2.0"}},
       "nc-set":{"name":"Not For Sale","author":{"name":"Nobody"},
              "license":{"title":"CC BY-NC 4.0","spdx":"CC-BY-NC-4.0"}}}})";
    const QByteArray svg = R"(<svg xmlns="http://www.w3.org/2000/svg" width="256" height="256" viewBox="0 0 24 24"><path fill="#000000" d="M2 2h20v20H2z"/></svg>)";

    int photoSearches = 0;
    int iconSearches = 0;
    QStringList asked;
    Asset::Online::setFetcher([&](const QUrl &url) {
        asked.append(url.toString());
        Asset::Online::Reply reply;
        reply.status = 200;
        if (url.host() == QLatin1String("api.openverse.org") && url.path() == QLatin1String("/v1/images/")) {
            ++photoSearches;
            // The default is the commercial filter, and Openverse is asked for it.
            [&] { QCOMPARE(QUrlQuery(url).queryItemValue(QStringLiteral("license_type")),
                           QStringLiteral("commercial")); }();
            reply.body = openverse;
            reply.headers.insert("x-ratelimit-available-anon_search", "7");
        } else if (url.host() == QLatin1String("api.iconify.design") && url.path() == QLatin1String("/search")) {
            ++iconSearches;
            reply.body = iconify;
        } else if (url.path().endsWith(QLatin1String(".svg"))) {
            reply.body = svg;
        } else {
            reply.body = png;
            reply.headers.insert("content-type", "image/png");
        }
        return reply;
    });
    const auto restore = qScopeGuard([] { Asset::Online::setFetcher({}); });

    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    AssetsPanel *panel = w.assetsPanel();
    QVERIFY(panel);
    panel->showOnline();
    QVERIFY(panel->isOnline());
    auto *search = panel->findChild<QLineEdit *>(PanelCensus::name(QStringLiteral("assets"),
                                                                   QStringLiteral("Search")));
    QVERIFY(search);
    auto *commercial = panel->findChild<QCheckBox *>(
        PanelCensus::name(QStringLiteral("assets"), QStringLiteral("Commercial Use Only")));
    QVERIFY(commercial);
    QVERIFY(commercial->isChecked());

    // Typing is not a search: Openverse allows ten a day.
    QTest::keyClicks(search, QStringLiteral("lighthouse"));
    QTest::qWait(AssetsPanel::searchDelayMs() * 2);
    QCOMPARE(photoSearches, 0);
    QTest::keyClick(search, Qt::Key_Return);
    QCOMPARE(photoSearches, 1);
    QCOMPARE(panel->shownCount(), 2);
    QVERIFY2(panel->caption().contains(QStringLiteral("7 of today's ten")),
             qPrintable(panel->caption()));

    // The CC BY photo, placed.
    QCOMPARE(panel->currentResult().id, QStringLiteral("94f51e61"));
    const QStringList ids = panel->insertCurrent();
    QVERIFY2(ids.size() == 1, qPrintable(panel->caption()));
    const Doc::PageObject *placed = w.publication()->object(ids.first());
    QVERIFY(placed);
    QCOMPARE(placed->type, Doc::ObjectType::Picture);
    QVERIFY2(placed->source.startsWith(QStringLiteral("asset:")),
             "an online photo is downloaded and embedded, never linked to the server");
    QCOMPARE(placed->credit.source, QStringLiteral("Openverse"));
    QCOMPARE(placed->credit.creator, QStringLiteral("Kenneth Moore"));
    QCOMPARE(placed->credit.licence, QStringLiteral("CC BY 2.0"));
    QCOMPARE(placed->credit.url, QStringLiteral("https://www.flickr.com/photos/x/1"));
    QVERIFY(placed->credit.requiresAttribution());
    // Inside the margins, not at fourteen inches.
    QVERIFY(w.publication()->setup().marginRect().contains(placed->box));

    // Preflight asks for the credit until it is on the page.
    const auto creditIssues = [&w] {
        int n = 0;
        for (const Out::Issue &issue : Out::run(w.publication()).issues)
            n += issue.code == QLatin1String("picture.missing-credit") ? 1 : 0;
        return n;
    };
    QCOMPARE(creditIssues(), 1);
    // The same photo placed twice is still one credit and one warning.
    QCOMPARE(panel->insertCurrent().size(), 1);
    QCOMPARE(Doc::credits(*w.publication()).size(), 1);
    QCOMPARE(creditIssues(), 1);

    const QString frame = w.placeCredits();
    QVERIFY(!frame.isEmpty());
    const Text::Story *story = w.publication()->storyForFrame(frame);
    QVERIFY(story);
    QVERIFY2(story->plainText().contains(QStringLiteral("by Kenneth Moore is licensed under CC BY 2.0")),
             qPrintable(story->plainText()));
    QCOMPARE(creditIssues(), 0);

    // The credit is saved in the .pagc and read back.
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("credits.pagc"));
    QString error;
    QVERIFY2(Doc::PagcFile::write(path, w.publication(), &error), qPrintable(error));
    Doc::Publication reopened;
    QVERIFY(Doc::PagcFile::read(path, &reopened).ok);
    const Doc::PageObject *back = reopened.object(ids.first());
    QVERIFY(back);
    // `placed` is not read here: more objects were added since, and the list
    // it points into has moved.
    QCOMPARE(back->credit.attribution,
             QStringLiteral("\"Lighthouse\" by Kenneth Moore is licensed under CC BY 2.0."));
    QCOMPARE(back->credit.licenceUrl, QStringLiteral("https://creativecommons.org/licenses/by/2.0/"));

    // Icons: switching the source searches Iconify straight away, as it costs
    // nothing, and the commercial filter leaves out the NC set.
    panel->setOnlineSource(Asset::Online::Source::Icons);
    QCOMPARE(iconSearches, 1);
    QCOMPARE(photoSearches, 1);
    QCOMPARE(panel->shownCount(), 1);
    QCOMPARE(panel->currentResult().id, QStringLiteral("mdi:lighthouse"));
    QCOMPARE(panel->currentResult().credit.licence, QStringLiteral("Apache 2.0"));
    commercial->setChecked(false);
    QCOMPARE(panel->shownCount(), 2);
    commercial->setChecked(true);
    const QStringList icon = panel->insertCurrent();
    QCOMPARE(icon.size(), 1);
    QCOMPARE(w.publication()->object(icon.first())->credit.source, QStringLiteral("Iconify"));
    QVERIFY(!w.publication()->object(icon.first())->credit.requiresAttribution());
    QVERIFY(w.publication()->object(icon.first())->box.width() <= 144.0 + 1e-6);
    QCOMPARE(Doc::credits(*w.publication()).size(), 2);
}

#include "assets-browser.moc"
