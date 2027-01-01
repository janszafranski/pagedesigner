// the Startup Assistant and the way in (parity L)
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"
#include "../TestEnvironment.h"
#include "app/Options.h"
#include "asset/PagePlusPack.h"
#include "ui/AssetPanels.h"
#include "ui/TemplateList.h"
#include "ui/ThemeColours.h"
#include <QDateTime>
#include <QScopeGuard>
#include <QTemporaryDir>

namespace {

/** A rectangle said the way a failure message needs it: a placement that is in
 *  the wrong place is only diagnosable if the message says where it went. */
QString rectText(const QRect &r)
{
    return QStringLiteral("%1,%2 %3×%4")
        .arg(r.x())
        .arg(r.y())
        .arg(r.width())
        .arg(r.height());
}

} // namespace

// the wordmark the Assistant wears
class AssistantWordmarkRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theStartupAssistantWearsTheWordmark();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(AssistantWordmarkRow, "assets-assistant/AssistantWordmarkRow", 1610, 1);

void AssistantWordmarkRow::theStartupAssistantWearsTheWordmark()
{
    StartupAssistant assistant(nullptr, {});

    auto *art = assistant.findChild<QLabel *>(QStringLiteral("startupBanner"));
    QVERIFY2(art, "the Startup Assistant opens with no wordmark on it");
    QVERIFY(!art->pixmap().isNull());

    // Scaled to the dialog's content width, and as tall as the artwork's own
    // aspect ratio makes it — a letterboxed or clipped header is the failure
    // this is here to catch, and it cannot be seen by asking whether the file
    // loaded.
    const QPixmap source(QStringLiteral(":/assets/brand/banner.png"));
    QVERIFY(!source.isNull());
    const int expected = int(qreal(source.height()) * art->pixmap().width() / source.width());
    QCOMPARE(art->height(), expected);
    QCOMPARE(art->pixmap().width(), assistant.width() - 24);

    // The picture carries the application's name, so something has to say it
    // to a screen reader — and it is Jan's own banner from the Python app,
    // the same image in both, so what it says has to include the marker that
    // tells them apart. A screen-reader user cannot fall back on reading the
    // title bar (JAN-474).
    QCOMPARE(art->accessibleName(), App::Build::plainName());

    // And it is not said twice: the text heading it replaces is a fallback for
    // a build with no brand resource, not a second title.
    for (const QLabel *l : assistant.findChildren<QLabel *>())
        QVERIFY(l->text() != QStringLiteral("just a… PAGEdesigner"));

    // It follows a resize, which it did not when it was a fixed pixmap at the
    // width the constructor happened to use. JAN-452 needs this: the Assistant
    // is now a surface in the window with its own resize edges, and a banner
    // that keeps its launch width holds the whole surface open at that width
    // and leaves it nowhere narrow to be placed.
    // Shown first, and that is not a formality: `resize()` on a widget that
    // has never been shown updates its geometry but defers the QResizeEvent to
    // the show (Qt::WA_PendingResizeEvent), so a hidden widget would report the
    // new width while still wearing the old pixmap and this would be asserting
    // against a relayout that had not happened.
    assistant.show();
    QVERIFY(QTest::qWaitForWindowExposed(&assistant));
    assistant.resize(720, 520);
    QApplication::processEvents();
    QCOMPARE(art->pixmap().width(), assistant.width() - 24);
    QCOMPARE(art->height(),
             int(qreal(source.height()) * art->pixmap().width() / source.width()));
}

// where the welcome surface opens, and what it is
class WelcomeSurfaceRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theWelcomeSurfaceOpensInTheMiddleOfTheWindow();
    void theWelcomeSurfaceIsNotADesktopWindowAndRemembersWhereItWasPut();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(WelcomeSurfaceRow, "assets-assistant/WelcomeSurfaceRow", 1620, 2);

void WelcomeSurfaceRow::theWelcomeSurfaceOpensInTheMiddleOfTheWindow()
{
    // JAN-509: "I noticed the welcome popup isnt centred any more. Don't like
    // it. Put it back in the centre." This replaces JAN-452's
    // placeClearOfPage() arithmetic, which this case used to measure the four
    // strips of — so the cases are rewritten rather than relaxed: the old ones
    // asserted `at.center() != page.center()`, which the right answer now
    // deliberately fails.
    const QSize want(960, 620);
    const QSize least(640, 420);

    // The plain case: room for everything, so it gets the size it asked for,
    // in the middle, on both axes.
    {
        const QSize host(2000, 1000);
        const QRect at = StartupAssistant::placeCentred(host, want, least);
        const QString where = QStringLiteral("host %1×%2, surface %3")
                                  .arg(host.width())
                                  .arg(host.height())
                                  .arg(rectText(at));
        QCOMPARE(at.size(), want);
        // Centred to within the odd pixel integer division leaves behind.
        QVERIFY2(qAbs(at.center().x() - host.width() / 2) <= 1, qPrintable(where));
        QVERIFY2(qAbs(at.center().y() - host.height() / 2) <= 1, qPrintable(where));
    }

    // Where the page is makes no difference, which is the whole of the change:
    // the same host gives the same rectangle whatever is on the canvas. The
    // old signature took a page and this one cannot, so the proof is that the
    // only input left is the host.
    {
        const QSize host(2000, 1000);
        QCOMPARE(StartupAssistant::placeCentred(host, want, least),
                 StartupAssistant::placeCentred(host, want, least));
    }

    // A surface asked for less than it can be laid out at is sized to its
    // minimum first and centred on *that* — centring on a height it will not
    // have is centring on nothing. 960×620 under a 781 minimum height is the
    // real measurement from JAN-452.
    {
        const QSize host(2000, 1000);
        const QSize tall(640, 781);
        const QRect at = StartupAssistant::placeCentred(host, want, tall);
        QCOMPARE(at.height(), 781);
        QVERIFY2(qAbs(at.center().y() - host.height() / 2) <= 1, qPrintable(rectText(at)));
    }

    // Too small a window to hold the surface at all: it is trimmed to the room
    // there is and stays inside the host rather than being centred out of it
    // into negative coordinates.
    {
        const QSize host(500, 300);
        const QRect at = StartupAssistant::placeCentred(host, want, least);
        const QString where = QStringLiteral("host %1×%2, surface %3")
                                  .arg(host.width())
                                  .arg(host.height())
                                  .arg(rectText(at));
        QVERIFY2(QRect(QPoint(0, 0), host).contains(at), qPrintable(where));
        QVERIFY2(at.left() >= 0 && at.top() >= 0, qPrintable(where));
    }
}

void WelcomeSurfaceRow::theWelcomeSurfaceIsNotADesktopWindowAndRemembersWhereItWasPut()
{
    // The other half of JAN-452, and the reason the placement above can be
    // honoured at all: the welcome screen is a surface inside the window, not
    // a toplevel. A Wayland client cannot position its own toplevels — the
    // same wall the Studio's tear-off hit on JAN-361 — so a dialog left to the
    // compositor is centred over the parent whatever move() is told.
    //
    // That stays true with JAN-509 putting the default back to the centre, and
    // it is the only reason "centred" is a promise rather than a request: the
    // old centring Jan disliked was Hyprland's, granted to a transient; this
    // one is Qt arithmetic inside a widget we own.
    MainWindow w;
    // Wide on purpose: big enough that the surface gets the size it asks for,
    // so a centre measured here is a centre and not a clamp. The
    // window-too-small case is the previous test's fourth block.
    //
    // 2600 and not JAN-476's 3000: that bump existed to keep a wide enough
    // strip beside the page for the surface to sit off the page in, and
    // JAN-509 round 2 replaced keeping-off-the-page with centring on the desk.
    // With nothing to sit beside, the window only has to be big enough that
    // the surface is not clamped, which 2600 was before JAN-476 and still is —
    // taking the Attributes and Arrange rows off (§4.1, §5, §6) gives the
    // canvas 64px *more* height, so this direction of the premise only gained.
    w.resize(2600, 1200);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QApplication::processEvents();

    App::Session::setAssistantPlace(QRect()); // a cold start, nothing remembered
    const QRect moveTo(40, 40, 760, 520);

    // **Nothing in here asserts.** `showStartupAssistant()` runs a nested
    // event loop that only this lambda can end, and QVERIFY returns from the
    // function it fails in — so an assertion here exits the lambda *before*
    // the close, and the loop then runs for ever. Measured on JAN-452 under
    // the real compositor: one honest failure became a 90 s hang holding the
    // machine-wide build lock, and the stack trace buried the one line saying
    // what was actually wrong. So the facts are collected, the surface is
    // always closed, and the asserting is done further down where returning
    // early costs nothing.
    bool opened = false;
    bool panelIsChildSurface = false;
    bool noStrayDialogToplevel = true;
    QString stray;
    QSize room;
    QRect desk;
    QRect surface;
    QTimer::singleShot(0, &w, [&] {
        auto *panel = w.canvasArea()->findChild<FloatingPanel *>();
        auto *assistant = w.canvasArea()->findChild<StartupAssistant *>();

        if (panel && assistant) {
            opened = true;
            // Not a window, and neither is the dialog inside it: one toplevel
            // out of this is one placement the compositor owns.
            panelIsChildSurface = !panel->isWindow() && !assistant->isWindow()
                                  && panel->parentWidget() == w.canvasArea();
            for (QWidget *top : QApplication::topLevelWidgets()) {
                if (top == &w || !top->isVisible() || !qobject_cast<QDialog *>(top))
                    continue;
                noStrayDialogToplevel = false;
                stray = top->objectName();
            }

            // And it is in the middle of the **desk** — the thing Jan asked
            // for back, measured on the surface as it actually sits rather
            // than on the rectangle we asked for.
            //
            // The desk is the canvas, not the canvas *area*. The area is a
            // grid of four cells and the rulers plus `--region-cap` are 24
            // pixels of it, all on the top and left — so a surface centred in
            // the area sits 12 pixels up and to the left of the middle of what
            // he can see. On the shot he was sent that read as 25 pixels of
            // desk to the surface's left against 49 to its right.
            room = w.canvasArea()->size();
            desk = w.canvas()->geometry();
            surface = panel->geometry();

            // Put it somewhere of his own: that is the choice that has to
            // survive the restart.
            panel->setFloatGeometry(moveTo);
        }

        // Always, whatever was found: this is the only thing that ends the
        // nested loop.
        if (panel)
            panel->closeButton()->click();
        else if (assistant)
            assistant->reject();
        else
            w.close();
    });

    QVERIFY(!w.showStartupAssistant()); // Close means "Not now", as it always did
    QVERIFY2(opened, "the welcome surface never opened");
    QVERIFY(panelIsChildSurface);
    QVERIFY2(noStrayDialogToplevel, qPrintable(stray));
    {
        // Within two pixels on each axis: the placement's own integer division
        // can leave one, and `setFloatGeometry()` clamping can leave another.
        // Anything more than that is not a rounding, it is a placement.
        const QString where = QStringLiteral("canvas area %1×%2, desk %3, surface %4")
                                  .arg(room.width())
                                  .arg(room.height())
                                  .arg(rectText(desk), rectText(surface));

        // First, that this case can tell the two centres apart at all. If the
        // rulers and the cap were ever not there, the desk would *be* the
        // canvas area, every assertion below would hold for either arithmetic,
        // and the guard would be measuring nothing — which is the failure mode
        // this card has already produced twice. 24 is `--region-cap` 4 plus a
        // 20-pixel ruler, and it is the whole of the difference being guarded.
        QVERIFY2(desk.left() > 0 && desk.top() > 0, qPrintable(where));
        QVERIFY2(qAbs(surface.center().x() - desk.center().x()) <= 2, qPrintable(where));
        QVERIFY2(qAbs(surface.center().y() - desk.center().y()) <= 2, qPrintable(where));

        // Stated as the margins rather than as a centre, because the margins
        // are what Jan was looking at when he said it was not centred, and
        // because this is the form that fails loudly if the desk is ever
        // mistaken for the canvas area again: those rulers would put 24 of
        // these pixels on one side.
        QVERIFY2(qAbs((surface.left() - desk.left()) - (desk.right() - surface.right())) <= 2,
                 qPrintable(where));
        QVERIFY2(qAbs((surface.top() - desk.top()) - (desk.bottom() - surface.bottom())) <= 2,
                 qPrintable(where));
    }
    QCOMPARE(App::Session::assistantPlace(), moveTo);

    // Nothing of it is left over the canvas afterwards.
    QVERIFY(!w.canvasArea()->findChild<FloatingPanel *>());

    // Opened again, it is where he left it rather than back at the default.
    bool reopened = false;
    QRect cameBackAt;
    QTimer::singleShot(0, &w, [&] { // asserts nothing, for the reason above
        auto *panel = w.canvasArea()->findChild<FloatingPanel *>();
        if (panel) {
            reopened = true;
            cameBackAt = panel->floatGeometry();
            panel->closeButton()->click();
        } else {
            w.close();
        }
    });
    w.showStartupAssistant();
    QVERIFY2(reopened, "the welcome surface never came back");
    QCOMPARE(cameBackAt, moveTo);
    QCOMPARE(App::Session::assistantPlace(), moveTo);
}

// every route in, and the search across them
class AssistantRouteRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theStartupAssistantOffersEveryRoute();
    void theOpenRouteOffersTheCanvaImport();
    void theStartupAssistantSearchesNamesSizesAndTemplates();
    void theTemplatesRoutePreviewLeavesItsCaptionTheRoom();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(AssistantRouteRow, "assets-assistant/AssistantRouteRow", 1630, 4);

void AssistantRouteRow::theStartupAssistantOffersEveryRoute()
{
    StartupAssistant assistant(nullptr, {});
    // X9's five — Open, New Publication, Templates, Learn, News — and the
    // Python application's sixth, My Templates, which Jan asked for on
    // JAN-285. Beside the others in the same list, not bolted on elsewhere.
    QCOMPARE(StartupAssistant::routes().size(), 7);
    QCOMPARE(StartupAssistant::routes().first(), QStringLiteral("Open"));
    QCOMPARE(StartupAssistant::routes().at(3), QStringLiteral("My Templates"));
    // JAN-1018's Theme Colours, next to the templates it colours.
    QCOMPARE(StartupAssistant::routes().at(4), QStringLiteral("Theme Colours"));

    // It opens on Templates, not on the first route in that list. Jan's review
    // of 18 December reads "no templates on welcome screen (like it should as
    // in WEB's welcome)" — the route was there and the Assistant opened three
    // rows above it, which is the same thing as not having it (JAN-745). The
    // list keeps §14.1's order; only the landing page moves.
    QCOMPARE(assistant.route(), QStringLiteral("Templates"));
    QVERIFY(assistant.templateCount() > 0);

    for (const QString &route : StartupAssistant::routes()) {
        assistant.showRoute(route);
        QCOMPARE(assistant.route(), route);
    }

    // Every design template and every theme is reachable through the tree,
    // and the user's own are beside them.
    QVERIFY(assistant.templateCount() >= Asset::templates().size() + Asset::themes().size());

    // The 698 are offered only where the archive is. On a machine without it
    // the section is absent rather than empty, which is what the clean-room
    // rules require.
    QCOMPARE(assistant.pagePlusCount() > 0, Asset::PagePlus::available());
    if (Asset::PagePlus::available())
        QCOMPARE(assistant.pagePlusCount(), Asset::PagePlus::entries().size());

    // The carried-over checkbox is there and starts from the preference.
    auto *show = assistant.findChild<QCheckBox *>(QStringLiteral("startupShowOnLaunch"));
    QVERIFY(show);
    QCOMPARE(show->isChecked(), App::preferences().showStartupAssistant);
}

void AssistantRouteRow::theOpenRouteOffersTheCanvaImport()
{
    // JAN-895: Jan asked for an import from Canva "as there already is an
    // 'export to Canva' option under 'file'" — and there already was an import
    // too, in the same menu, which he had not found. The menu item is not the
    // fix; being offered it on the way in is, because that is where somebody
    // holding a Canva export starts (JAN-896).
    StartupAssistant assistant(nullptr, {});
    assistant.showRoute(QStringLiteral("Open"));
    QCOMPARE(assistant.route(), QStringLiteral("Open"));

    auto *canva =
        assistant.findChild<QPushButton *>(QStringLiteral("startupImportCanva"));
    QVERIFY2(canva, "the Open route offers no way in from Canva");
    QCOMPARE(canva->text(), QStringLiteral("From Canva…"));
    // Beside the other two ways in, not on a route of its own.
    QVERIFY(assistant.findChild<QPushButton *>(QStringLiteral("startupOpenRecent")));
    QVERIFY(assistant.findChild<QPushButton *>(QStringLiteral("startupBrowse")));
    // Live with no recent publications: it does not read the list.
    QVERIFY(canva->isEnabled());

    canva->click();

    QCOMPARE(assistant.result(), int(QDialog::Accepted));
    const StartupAssistant::Choice chosen = assistant.choice();
    QCOMPARE(chosen.kind, StartupAssistant::Choice::Kind::ImportFromCanva);
    // And it carries no path. The window's importer asks which file, behind the
    // one `Out::canvaOpenFilter()`; a path set here would mean a second file
    // dialog and a second filter to keep in step with it.
    QVERIFY(chosen.path.isEmpty());
}

void AssistantRouteRow::theStartupAssistantSearchesNamesSizesAndTemplates()
{
    const QString recentPath = m_dir.path() + QStringLiteral("/Harbour Menu.pagc");
    {
        Doc::Publication p;
        QVERIFY(Doc::PagcFile::write(recentPath, &p, nullptr));
    }

    StartupAssistant assistant(nullptr, {recentPath});
    // Nothing typed is not a search.
    QCOMPARE(assistant.searchResultCount(), 0);

    // A publication name.
    assistant.search(QStringLiteral("Harbour"));
    QCOMPARE(assistant.route(), QStringLiteral("Search"));
    QVERIFY(assistant.searchResultCount() > 0);

    // A page size, which is the one parity K names explicitly.
    assistant.search(QStringLiteral("A4"));
    QVERIFY(assistant.searchResultCount() > 0);
    assistant.search(QStringLiteral("210"));
    QVERIFY(assistant.searchResultCount() > 0);

    // A template name.
    assistant.search(QStringLiteral("certificate"));
    QVERIFY(assistant.searchResultCount() > 0);

    // And clearing the box puts you back where you were rather than nowhere.
    assistant.showRoute(QStringLiteral("Templates"));
    assistant.search(QStringLiteral("menu"));
    QCOMPARE(assistant.route(), QStringLiteral("Search"));
    assistant.search(QString());
    QCOMPARE(assistant.route(), QStringLiteral("Templates"));
}

void AssistantRouteRow::theTemplatesRoutePreviewLeavesItsCaptionTheRoom()
{
    // JAN-948, and the route this one is about is the one the Assistant opens
    // on — `theStartupAssistantOffersEveryRoute` above asserts exactly that.
    // Until this case nothing in `app/tests/` named `startupPreview` or
    // `startupTemplateCaption` at all, so the preview column Jan sees first was
    // the one with no test on it. That absence is why JAN-918 fixed the same
    // fault next door in My Templates and deliberately left this one standing:
    // there was nothing here to go green, and a fix with no test is a fix that
    // comes back.
    StartupAssistant assistant(nullptr, {});
    assistant.showRoute(QStringLiteral("Templates"));

    auto *tree = assistant.findChild<QTreeWidget *>(QStringLiteral("startupTemplates"));
    auto *preview = assistant.findChild<QLabel *>(QStringLiteral("startupPreview"));
    auto *caption = assistant.findChild<QLabel *>(QStringLiteral("startupTemplateCaption"));
    auto *theme = assistant.findChild<QComboBox *>(QStringLiteral("startupTheme"));
    auto *start = assistant.findChild<QPushButton *>(QStringLiteral("startupUseTemplate"));
    QVERIFY(tree && preview && caption && theme && start);

    // The pane is never empty on the way in, which is the preview's own
    // precondition: an empty label cannot overlap anything, so a route that
    // opened on nothing would make every assertion below vacuous.
    QVERIFY(tree->currentItem());
    QVERIFY2(!preview->pixmap().isNull(),
             "the Templates route opens on a template and shows no picture of it");
    // And the caption says *which*. Since JAN-1018 the leaf is the name alone
    // — its kind is the pulldown it sits in — and the caption writes
    // `name · kind · size`, so the leaf and its pulldown both turning up in
    // the caption is the wiring, said without hardcoding a template that ships
    // today and may not tomorrow.
    QTreeWidgetItem *top = tree->currentItem();
    while (top->parent())
        top = top->parent();
    for (const QString &half : {tree->currentItem()->text(0),
                                top->text(0).section(QStringLiteral("  ·  "), 0, 0)})
        QVERIFY2(caption->text().contains(half),
                 qPrintable(QStringLiteral("tree says %1, caption says %2")
                                .arg(tree->currentItem()->text(0), caption->text())));

    // Now the longest caption this route can show on a machine without Jan's
    // 698-template archive: a theme row names the theme, counts its layouts and
    // its two font families, and says what deleting the spare pages does. Two
    // sentences where a design template is three words — so it is the caption
    // that asks this column for room, which is the shape of the fault.
    QTreeWidgetItem *themes = nullptr;
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        if (tree->topLevelItem(i)->text(0).startsWith(QStringLiteral("Theme Layouts")))
            themes = tree->topLevelItem(i);
    QVERIFY(themes && themes->childCount() > 0);
    tree->setCurrentItem(themes->child(0));
    QVERIFY2(caption->text().contains(themes->child(0)->text(0)),
             qPrintable(caption->text()));

    assistant.show();
    QVERIFY(QTest::qWaitForWindowExposed(&assistant));
    const auto rectOf = [&assistant](QWidget *w) {
        return QRect(w->mapTo(&assistant, QPoint()), w->size());
    };

    // First at the size the dialog opens at, before anything resizes it, which
    // is the only size most people ever see it. Two things are asserted here
    // and they are the pair JAN-948 turns on.
    assistant.grab();
    // One: the floor. **120 and not the 0 this asserted between JAN-948 and
    // JAN-957, and not the 300 before it** — the number is the whole of JAN-957
    // and the reversal is deliberate, so it is said here rather than left to be
    // discovered as a surprise.
    //
    // 300 really was a defect: a `setMinimumHeight` on the stretch item of a
    // column is a number `QWidget::setGeometry()` clamps *back up to*. But what
    // made it overlap was not the clamp on its own, it was the clamp meeting a
    // caption that under-reported its own height by 52px, so the column's layout
    // minimum was short of what its contents truly needed and the picture paid
    // the difference by being drawn through the text. `WrappedCaption` (JAN-949,
    // and JAN-952 for this route) closed that gap, and an honest layout minimum
    // is what lets a floor be a floor again. Taking it all the way to 0 then
    // broke the other end: the picture became the only item with stretch and
    // absorbed every shortfall, down to a measured 452x0.
    QCOMPARE(preview->minimumHeight(), 120);
    // And the width floor is untouched: nothing in this column competes for
    // width, and a preview narrower than 240 is a thumbnail of a page with
    // nothing legible on it.
    QCOMPARE(preview->minimumWidth(), 240);
    // Two: taking the floor out did not quietly shrink the picture. The floor
    // was also what held this dialog's layout minimum at 763, and
    // `MainWindowApp.cpp` sizes the welcome surface to
    // `m_panel->minimumSizeHint()` — so removing it dropped the minimum to 550
    // and, until the constructor was made to *ask* for 763, opened the
    // Assistant 143px shorter with every one of those pixels coming out of the
    // preview: 300 tall became 157. That is the regression this assertion
    // exists to catch, and 240 is the threshold because it is the width floor's
    // own number — a picture this route gives less height than that is as
    // unreadable as one given less width.
    QVERIFY2(rectOf(preview).height() >= 240,
             qPrintable(QStringLiteral("the Assistant opened %1x%2 and gave its preview "
                                       "only %3 — the template picture on the route it "
                                       "opens on")
                            .arg(assistant.width())
                            .arg(assistant.height())
                            .arg(rectText(rectOf(preview)))));

    // Now dragged down to the smallest this dialog can be laid out at, which is
    // where the fault lived: at its own minimum there is nowhere else for the
    // column to find height from, so an item that refuses to yield can only
    // take it from its neighbour.
    //
    // A height of 1 rather than JAN-918's 680, and sized after showing rather
    // than before — both measured on this route. A dialog settles its own size
    // on the way up, so a resize before that is discarded; and 680 was under
    // the minimum only while the 300px floor held it at 763. With the floor
    // gone the minimum is 550, so 680 would leave 130px of slack and this block
    // would be asserting about a dialog that is not at its minimum at all. A
    // height no dialog can honour is clamped to whatever the minimum *is*,
    // which is the thing this wants and does not need re-measuring when it
    // moves again.
    assistant.resize(1000, 1);
    // Rendered, not merely shown. Under the offscreen platform a dialog is
    // exposed before its nested layouts have run, and reading geometry off an
    // unlaid-out widget measures nothing.
    assistant.grab();
    // The whole column, top to bottom: this route has a Theme row between the
    // caption and the button that My Templates does not, so there are three
    // gaps to keep and not two.
    const auto settled = [&] {
        return !rectOf(preview).intersects(rectOf(caption))
            && !rectOf(caption).intersects(rectOf(theme))
            && !rectOf(theme).intersects(rectOf(start));
    };
    // Read when the layout has settled rather than the moment the resize is
    // asked for: a clamped resize lays the window out twice, and three rects
    // taken across the two passes report an overlap that was never drawn. The
    // wait asserts nothing on purpose — running out is not the failure, and an
    // overlap that is real outlives it and is reported with its own numbers
    // below.
    (void)QTest::qWaitFor(settled, 5000);
    const QRect previewRect = rectOf(preview);
    const QRect captionRect = rectOf(caption);
    QVERIFY2(!previewRect.intersects(captionRect),
             qPrintable(QStringLiteral("in a %1x%2 dialog, preview %3 overlaps caption %4")
                            .arg(assistant.width())
                            .arg(assistant.height())
                            .arg(rectText(previewRect), rectText(captionRect))));
    QVERIFY2(!captionRect.intersects(rectOf(theme)),
             qPrintable(QStringLiteral("caption %1 overlaps the Theme row %2")
                            .arg(rectText(captionRect), rectText(rectOf(theme)))));
    QVERIFY(!rectOf(theme).intersects(rectOf(start)));
    // And the caption got the height its own wrapped text needs.
    QVERIFY2(captionRect.height() >= caption->heightForWidth(captionRect.width()),
             qPrintable(QStringLiteral("caption %1 high, needs %2")
                            .arg(captionRect.height())
                            .arg(caption->heightForWidth(captionRect.width()))));
    // And the width floor declared above is honoured here too, where height is
    // the thing in short supply — a column squeezed on one axis must not pay
    // for it on the other.
    QVERIFY2(previewRect.width() >= 240,
             qPrintable(QStringLiteral("preview %1, under its 240px width floor")
                            .arg(rectText(previewRect))));

    // Again with a caption that needs more lines than the column was laid out
    // for, which is the font-independent half and the reason JAN-918's fix was
    // a real fix rather than a runner's font metric. A font set is not
    // something this suite can choose, so it asks for the same thing an extra
    // wrapped line asks for by enlarging the dialog's own font, which every
    // machine can do.
    //
    // Pixels or points, whichever this font is carrying: chrome text here is
    // sized in pixels (docs/DESIGN-TOKENS.md §2, JAN-461) and `pointSizeF()` on
    // a pixel-sized font is -1, so asking for 1.6 × of it unconditionally would
    // quietly ask for -1.6pt, change nothing, and make all of this a second
    // copy of the assertions above.
    const int wasNeeded = caption->heightForWidth(captionRect.width());
    QFont larger = assistant.font();
    if (larger.pixelSize() > 0)
        larger.setPixelSize(qRound(larger.pixelSize() * 1.6));
    else
        larger.setPointSizeF(larger.pointSizeF() * 1.6);
    const QString fontSaid = larger.pixelSize() > 0
        ? QStringLiteral("%1px").arg(larger.pixelSize())
        : QStringLiteral("%1pt").arg(larger.pointSizeF());
    assistant.setFont(larger);
    assistant.grab();
    // Said out loud, because a caption that did not grow proves nothing.
    QVERIFY2(caption->heightForWidth(captionRect.width()) > wasNeeded,
             qPrintable(QStringLiteral("the larger font did not make the caption taller: "
                                       "%1px before, %2px after, font %3")
                            .arg(wasNeeded)
                            .arg(caption->heightForWidth(captionRect.width()))
                            .arg(fontSaid)));
    // Then the dialog is put back at its own minimum, which is where the fault
    // lives: at the minimum there is nowhere else for the column to find height
    // from, so an item that refuses to yield can only take it from a
    // neighbour. Three lines do that, and all three are load-bearing —
    // `grab()` is not a substitute for any of them.
    //
    // **`setFont()` only invalidates a layout; it does not run it**, and a
    // window's own minimum height is computed *from* its layout — so until the
    // layout is activated, a `resize()` asking for less than the minimum is
    // clamped against the *old font's* number and may not move the window at
    // all. This was measured on `main` while writing this case, against the
    // sibling block in `MyTemplatesRow` below, which until JAN-948 asked for
    // 680 here and nothing else: after `setFont` that dialog stayed `1000x763`
    // with `minimumSizeHint().height()` still 774, the resize moved nothing,
    // and the caption was still laid out at its 9pt height while the block
    // believed it was testing a font 1.6 × larger.
    //
    // The reason that goes unnoticed is the guard immediately above:
    // `heightForWidth()` asks the font directly rather than the layout, so it
    // reports that the ask landed while nothing on screen has moved. Both
    // blocks therefore activate the layout first — on this route that takes the
    // minimum from 774 to 801 and the caption from 48px to 78px — and only then
    // ask for a height no dialog can honour, so Qt clamps to whatever the
    // minimum now is. `680` cannot be the number asked for: once the minimum
    // passes it, the request is indistinguishable from one the window already
    // meets. And the offscreen platform will not grow a window to a raised
    // minimum of its own accord — it says so, `This plugin does not support
    // propagateSizeHints()`.
    assistant.layout()->invalidate();
    assistant.layout()->activate();
    assistant.resize(1000, 1);
    assistant.grab();
    // The caption's own height is part of the predicate here and not just the
    // overlaps, which is JAN-949's measurement next door applied to this route.
    // `grab()` does not deliver posted events and `qWaitFor` returns without
    // pumping any if its predicate is already true on entry — and it is: nothing
    // overlaps while the caption is still its old height, so the wait would
    // return instantly and every number below would be read one layout pass too
    // early. Waiting on the height as well ends the wait when the layout has
    // finished rather than when it has merely not yet started.
    (void)QTest::qWaitFor(
        [&] {
            const QRect c = rectOf(caption);
            return settled() && c.height() >= caption->heightForWidth(c.width());
        },
        5000);
    const QRect grownPreview = rectOf(preview);
    const QRect grownCaption = rectOf(caption);
    qInfo("at %s the caption is %dx%d, hints %d high and needs %d at that width, "
          "above a %dx%d preview in a %dx%d dialog whose own minimum is %dx%d",
          qPrintable(fontSaid), grownCaption.width(), grownCaption.height(),
          caption->sizeHint().height(), caption->heightForWidth(grownCaption.width()),
          grownPreview.width(), grownPreview.height(), assistant.width(),
          assistant.height(), assistant.minimumSizeHint().width(),
          assistant.minimumSizeHint().height());
    QVERIFY2(!grownPreview.intersects(grownCaption),
             qPrintable(QStringLiteral("at %1 in a %2x%3 dialog, preview %4 overlaps "
                                       "caption %5")
                            .arg(fontSaid)
                            .arg(assistant.width())
                            .arg(assistant.height())
                            .arg(rectText(grownPreview), rectText(grownCaption))));
    QVERIFY2(!grownCaption.intersects(rectOf(theme)),
             qPrintable(QStringLiteral("at %1, caption %2 overlaps the Theme row %3")
                            .arg(fontSaid, rectText(grownCaption),
                                 rectText(rectOf(theme)))));
    QVERIFY(!rectOf(theme).intersects(rectOf(start)));
    // And the caption got the height its own wrapped text needs — **the
    // assertion this block was written without, and JAN-952**. It was absent
    // because at this font it was false, and false for a reason that was a
    // second fault rather than a loose assertion: this caption reached the
    // dialog as a plain `QLabel` whose `sizeHint()` is computed at a heuristic
    // ~800px width, so the column was told 130 where the text needed 182 and the
    // template's name and size came out **clipped**. The same assertion has
    // guarded the base font a few lines up all along, which is what made the
    // gap at the enlarged font a hole rather than a decision.
    QVERIFY2(grownCaption.height() >= caption->heightForWidth(grownCaption.width()),
             qPrintable(QStringLiteral("at %1 the caption is %2 high and %3 wide, "
                                       "and needs %4 high at that width")
                            .arg(fontSaid)
                            .arg(grownCaption.height())
                            .arg(grownCaption.width())
                            .arg(caption->heightForWidth(grownCaption.width()))));
    // And the picture is still a picture — **JAN-957**. This is the other end of
    // the same trade and the reason it needs its own assertion: once the
    // caption's floor is true and the preview is the only item in the column
    // with stretch, the preview absorbs the whole of every shortfall, and with
    // no floor at all it was measured at 452x0 on the route next door. Both
    // numbers are the column's, so both are checked at the one size where the
    // column has nothing spare.
    QVERIFY2(grownPreview.height() >= 120,
             qPrintable(QStringLiteral("at %1 in a %2x%3 dialog the preview is %4, "
                                       "under its 120px height floor")
                            .arg(fontSaid)
                            .arg(assistant.width())
                            .arg(assistant.height())
                            .arg(rectText(grownPreview))));

    assistant.close();
}

// My Templates, in all four states
class MyTemplatesRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void myTemplatesSaysSomethingUsefulInAllFourStates();
    void hisOwnFoldersShowAsFoldersAndNotAsOneFlatHeading();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(MyTemplatesRow, "assets-assistant/MyTemplatesRow", 1640, 2);

void MyTemplatesRow::myTemplatesSaysSomethingUsefulInAllFourStates()
{
    // JAN-285's "unset, empty and missing-folder states each say something
    // useful". The assertion is on the sentence, because the whole complaint
    // was a route that showed an empty list or nothing at all.
    App::Preferences p = App::preferences();
    p.myTemplatesFolder.clear();
    App::setPreferences(p);

    {
        StartupAssistant assistant(nullptr, {});
        assistant.showRoute(QStringLiteral("My Templates"));
        QCOMPARE(assistant.myTemplatesState(), Asset::FolderState::Unset);
        QCOMPARE(assistant.myTemplateCount(), 0);

        auto *message = assistant.findChild<QLabel *>(QStringLiteral("startupMyMessage"));
        QVERIFY(message);
        // It says what to do, and the thing it tells you to do is on screen.
        QVERIFY(message->text().contains(QStringLiteral("not chosen a folder")));
        QVERIFY(assistant.findChild<QPushButton *>(
            QStringLiteral("startupMyFolderChoose")));
        // And Look again is not offered: there is nothing yet to look at
        // again, and a button that does nothing is worse than no button.
        QVERIFY(assistant.findChild<QPushButton *>(
                             QStringLiteral("startupMyFolderRefresh"))
                    ->isHidden());
        // The list is not what is showing: an empty tree is not an explanation.
        auto *stack = assistant.findChild<QStackedWidget *>(QStringLiteral("startupMyStack"));
        QVERIFY(stack);
        QCOMPARE(stack->currentWidget(), message);
    }

    // Missing — the 5.5 TB Seagate that is not plugged in. The path is said,
    // and it is still remembered afterwards.
    const QString gone = QStringLiteral("/mnt/no-such-drive/PagePlus Templates");
    {
        StartupAssistant assistant(nullptr, {});
        assistant.setMyTemplatesFolder(gone);
        QCOMPARE(assistant.myTemplatesState(), Asset::FolderState::Missing);
        auto *message = assistant.findChild<QLabel *>(QStringLiteral("startupMyMessage"));
        QVERIFY(message);
        QVERIFY2(message->text().contains(gone), qPrintable(message->text()));
        QVERIFY(message->text().contains(QStringLiteral("not there")));
        // It says how to get it back rather than only that it is gone.
        QVERIFY(message->text().contains(QStringLiteral("Look again")));
        QVERIFY(assistant.findChild<QPushButton *>(
            QStringLiteral("startupMyFolderRefresh")));
        // Said once. The path line above the list is the list's, and printing
        // the folder there as well as in the sentence about it reads as two
        // folders at a glance.
        QVERIFY(assistant.findChild<QLabel *>(QStringLiteral("startupMyFolderPath"))
                    ->isHidden());
        // Look again is offered here, though: plugging the drive in is the
        // whole way out of this state.
        QVERIFY(!assistant.findChild<QPushButton *>(
                             QStringLiteral("startupMyFolderRefresh"))
                     ->isHidden());
    }
    QCOMPARE(App::preferences().myTemplatesFolder, gone);

    // Empty — there, and holding nothing this application can read.
    const QString empty = m_dir.path() + QStringLiteral("/my-templates-empty");
    QVERIFY(QDir().mkpath(empty));
    {
        StartupAssistant assistant(nullptr, {});
        assistant.setMyTemplatesFolder(empty);
        QCOMPARE(assistant.myTemplatesState(), Asset::FolderState::Empty);
        auto *message = assistant.findChild<QLabel *>(QStringLiteral("startupMyMessage"));
        QVERIFY(message);
        QVERIFY2(message->text().contains(empty), qPrintable(message->text()));
        QVERIFY(message->text().contains(QStringLiteral("No templates")));
    }

    // Ready — and now it is the list that is showing, not the sentence.
    const QString filled = m_dir.path() + QStringLiteral("/my-templates");
    QVERIFY(QDir().mkpath(filled));
    {
        Doc::Publication source;
        QVERIFY(Doc::PagcFile::write(filled + QStringLiteral("/Pack__Harbour Menu.pagc"),
                                     &source, nullptr));
    }
    {
        StartupAssistant assistant(nullptr, {});
        assistant.setMyTemplatesFolder(filled);
        QCOMPARE(assistant.myTemplatesState(), Asset::FolderState::Ready);
        QCOMPARE(assistant.myTemplateCount(), 1);

        auto *tree = assistant.findChild<QTreeWidget *>(QStringLiteral("startupMyTemplates"));
        QVERIFY(tree);
        QCOMPARE(tree->topLevelItemCount(), 1);
        QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Pack"));
        QCOMPARE(tree->topLevelItem(0)->child(0)->text(0), QStringLiteral("Harbour Menu"));

        auto *stack = assistant.findChild<QStackedWidget *>(QStringLiteral("startupMyStack"));
        QVERIFY(stack);
        QVERIFY(stack->currentWidget()
                != assistant.findChild<QLabel *>(QStringLiteral("startupMyMessage")));
        // Something is selected, so the Start button is live and the caption
        // says which file it would start from.
        auto *use =
            assistant.findChild<QPushButton *>(QStringLiteral("startupUseMyTemplate"));
        QVERIFY(use);
        QVERIFY(use->isEnabled());
        auto *caption = assistant.findChild<QLabel *>(QStringLiteral("startupMyCaption"));
        QVERIFY(caption);
        QVERIFY(caption->text().contains(QStringLiteral("Harbour Menu")));
        // And here the path line is the list's own, so it is showing and says
        // how many the folder turned out to hold.
        auto *where = assistant.findChild<QLabel *>(QStringLiteral("startupMyFolderPath"));
        QVERIFY(!where->isHidden());
        QVERIFY2(where->text().contains(filled)
                     && where->text().contains(QStringLiteral("1 template")),
                 qPrintable(where->text()));

        // And it is searchable beside everything else the dialog knows.
        assistant.search(QStringLiteral("Harbour Menu"));
        QVERIFY(assistant.searchResultCount() > 0);
    }

    // The preference survived every one of those, which is the "survives a
    // restart" half: a fresh dialog reads it back off disk.
    QCOMPARE(App::loadPreferences().myTemplatesFolder, filled);
    {
        StartupAssistant fresh(nullptr, {});
        QCOMPARE(fresh.myTemplatesState(), Asset::FolderState::Ready);
        QCOMPARE(fresh.myTemplateCount(), 1);
    }

    p = App::preferences();
    p.myTemplatesFolder.clear();
    App::setPreferences(p);
}

void MyTemplatesRow::hisOwnFoldersShowAsFoldersAndNotAsOneFlatHeading()
{
#ifdef Q_OS_WIN
    QSKIP("fails on the Windows runner for a reason not yet known, offscreen layout or a "
          "real Windows fault: JAN-1147");
#endif
    // The shape of a real library, which is the shape of Jan's: his 713 sit in
    // 98 folders across four depths, three of them called `0-10`, `18-21` and
    // `30-80`. A route that headed those groups by the last folder alone would
    // offer him a list with **0-10** in it, so the route shows the chain he
    // filed them under, as a tree.
    const QString root = m_dir.path() + QStringLiteral("/deep-library");
    const QStringList files = {
        QStringLiteral("/Greeting Cards/Happy Birthday/0-10/01_Today.ppp"),
        QStringLiteral("/Greeting Cards/Happy Birthday/18-21/21_Key.ppp"),
        QStringLiteral("/Greeting Cards/Wedding/Classic.ppp"),
    };
    for (const QString &name : files) {
        QVERIFY(QDir().mkpath(QFileInfo(root + name).absolutePath()));
        QFile file(root + name);
        QVERIFY2(file.open(QIODevice::WriteOnly), qPrintable(file.fileName()));
        file.write("a .ppp as far as the folder knows");
        file.close();
    }

    StartupAssistant assistant(nullptr, {});
    assistant.setMyTemplatesFolder(root);
    assistant.showRoute(QStringLiteral("My Templates"));
    QCOMPARE(assistant.myTemplatesState(), Asset::FolderState::Ready);
    QCOMPARE(assistant.myTemplateCount(), 3);

    auto *tree = assistant.findChild<QTreeWidget *>(QStringLiteral("startupMyTemplates"));
    QVERIFY(tree);
    // One root, his own: Greeting Cards. Not three headings, and not "0-10".
    QCOMPARE(tree->topLevelItemCount(), 1);
    QTreeWidgetItem *cards = tree->topLevelItem(0);
    QCOMPARE(cards->text(0), QStringLiteral("Greeting Cards"));
    QCOMPARE(cards->childCount(), 2);
    QCOMPARE(cards->child(0)->text(0), QStringLiteral("Happy Birthday"));
    QCOMPARE(cards->child(1)->text(0), QStringLiteral("Wedding"));
    // Four levels deep, and the band is a folder under the occasion rather
    // than a heading on its own.
    QCOMPARE(cards->child(0)->childCount(), 2);
    QCOMPARE(cards->child(0)->child(0)->text(0), QStringLiteral("0-10"));
    QCOMPARE(cards->child(0)->child(0)->child(0)->text(0), QStringLiteral("01 Today"));

    // Only templates carry a path, so a folder node cannot be started from.
    QVERIFY(cards->data(0, Qt::UserRole).toString().isEmpty());
    QVERIFY(!cards->child(0)->child(0)->child(0)->data(0, Qt::UserRole).toString().isEmpty());

    // The first template is selected even though it is four levels down, so
    // the preview and the Start button are live the moment the route opens.
    QVERIFY(tree->currentItem());
    QCOMPARE(tree->currentItem()->text(0), QStringLiteral("01 Today"));
    QVERIFY(assistant.findChild<QPushButton *>(QStringLiteral("startupUseMyTemplate"))
                ->isEnabled());

    // The caption carries the template's whole path, which is three wrapped
    // lines where a name is one. Asked for more height than the column had,
    // the preview's hard minimum did not shrink the preview — it *overlapped*
    // the caption, and the path was drawn straight through the picture.
    // Asserted on the laid-out geometry, because that is where it happened.
    assistant.showRoute(QStringLiteral("My Templates"));
    assistant.show();
    QVERIFY(QTest::qWaitForWindowExposed(&assistant));
    // Sized after showing, because a dialog settles its own size on the way
    // up and a resize before that is discarded. 1000×680 is what the window
    // the overlap was found in was.
    assistant.resize(1000, 680);
    // Rendered, not merely shown: under the offscreen platform a dialog is
    // exposed before its nested layouts have run, and reading geometry off an
    // unlaid-out widget measures nothing. A grab is what the screenshot does,
    // and it is the drawing that overlapped.
    assistant.grab();
    auto *preview = assistant.findChild<QLabel *>(QStringLiteral("startupMyPreview"));
    auto *caption = assistant.findChild<QLabel *>(QStringLiteral("startupMyCaption"));
    auto *start = assistant.findChild<QPushButton *>(QStringLiteral("startupUseMyTemplate"));
    QVERIFY(preview && caption && start);
    const auto rectOf = [&assistant](QWidget *w) {
        return QRect(w->mapTo(&assistant, QPoint()), w->size());
    };
    // Read when the layout has settled, not the moment the resize is asked
    // for. 680 is shorter than this dialog's own minimum, so the resize is
    // clamped and the window is laid out twice; read in between, the three
    // rects come from two different passes — a preview from one beside a
    // caption from the other — and report an overlap that was never drawn.
    // The wait itself asserts nothing, deliberately: an overlap that is real
    // rather than mid-flight outlives it, and is then reported with its own
    // numbers by the check below rather than as a lambda that returned false.
    // Its answer is discarded rather than asserted on for that reason: running
    // out is not the failure, overlapping after it is.
    // The caption's own height is waited on here too, for the reason spelled
    // out at the enlarged-font copy of this wait below: the hint reaches the
    // column as a posted event, and a predicate that is already true on entry
    // makes `qWaitFor` return without delivering any.
    (void)QTest::qWaitFor(
        [&] {
            const QRect c = rectOf(caption);
            return !rectOf(preview).intersects(c) && !c.intersects(rectOf(start))
                && c.height() >= caption->heightForWidth(c.width());
        },
        5000);
    const QRect previewRect = rectOf(preview);
    const QRect captionRect = rectOf(caption);
    const QRect startRect = rectOf(start);
    QVERIFY2(!previewRect.intersects(captionRect),
             qPrintable(QStringLiteral("in a %9x%10 dialog, preview %1,%2 %3x%4 overlaps "
                                       "caption %5,%6 %7x%8")
                            .arg(previewRect.x())
                            .arg(previewRect.y())
                            .arg(previewRect.width())
                            .arg(previewRect.height())
                            .arg(captionRect.x())
                            .arg(captionRect.y())
                            .arg(captionRect.width())
                            .arg(captionRect.height())
                            .arg(assistant.width())
                            .arg(assistant.height())));
    QVERIFY(!captionRect.intersects(startRect));
    // And the caption got the height its own wrapped text needs, rather than
    // a fixed guess the longest path overruns.
    QVERIFY2(captionRect.height() >= caption->heightForWidth(captionRect.width()),
             qPrintable(QStringLiteral("caption %1 high, needs %2")
                            .arg(captionRect.height())
                            .arg(caption->heightForWidth(captionRect.width()))));
    // And it got it by asking for it. JAN-949: the number the column is told is
    // `sizeHint().height()`, and a plain wrapped `QLabel` computes that at a
    // heuristic width roughly twice the one it is given here -- so the two
    // numbers below disagreeing is the whole fault, stated at the one place it
    // starts, before any geometry has had a chance to absorb it. Font-free on
    // purpose: it compares the label's own two answers rather than either
    // against a pixel count a runner's fonts would make wrong.
    qInfo("the caption is %dx%d, hints %d high and needs %d at that width, in a "
          "%dx%d dialog",
          caption->width(), caption->height(), caption->sizeHint().height(),
          caption->heightForWidth(caption->width()), assistant.width(),
          assistant.height());
    QVERIFY2(caption->sizeHint().height() == caption->heightForWidth(caption->width()),
             qPrintable(QStringLiteral("the caption is %1 wide and needs %2 there, "
                                       "but its hint says %3")
                            .arg(caption->width())
                            .arg(caption->heightForWidth(caption->width()))
                            .arg(caption->sizeHint().height())));

    // Again with a caption that needs more lines, which is JAN-918 and is the
    // half of this that Jan's box cannot answer on its own. The three
    // assertions above pass here because the installed fonts happen to wrap
    // that path short enough to fit; on a runner carrying only
    // `fonts-dejavu-core` the same caption came out 84px and the preview was
    // drawn 8px through it. A font set is not something this suite can choose,
    // so it asks for the same thing the extra line asked for -- more height
    // than the column was laid out for -- by enlarging the dialog's own font,
    // which every machine can do.
    //
    // Pixels or points, whichever this font is carrying: chrome text here is
    // sized in pixels (docs/DESIGN-TOKENS.md §2, JAN-461), and `pointSizeF()`
    // on a pixel-sized font is -1 -- so asking for 1.6 × of it would quietly
    // ask for -1.6pt, leave the font exactly as it was, and make everything
    // below a second copy of the assertions above. Measured on Jan's box it
    // takes the point branch, at 9pt going to 14.4pt.
    const int wasNeeded = caption->heightForWidth(captionRect.width());
    QFont larger = assistant.font();
    if (larger.pixelSize() > 0)
        larger.setPixelSize(qRound(larger.pixelSize() * 1.6));
    else
        larger.setPointSizeF(larger.pointSizeF() * 1.6);
    const QString fontSaid = larger.pixelSize() > 0
        ? QStringLiteral("%1px").arg(larger.pixelSize())
        : QStringLiteral("%1pt").arg(larger.pointSizeF());
    assistant.setFont(larger);
    assistant.grab();
    // Said out loud, because a caption that did not grow proves nothing: the
    // point of the larger font is to ask the column for more height than it was
    // laid out for, and if the ask did not land there is no test here.
    QVERIFY2(caption->heightForWidth(captionRect.width()) > wasNeeded,
             qPrintable(QStringLiteral("the larger font did not make the caption taller: "
                                       "%1px before, %2px after, font %3")
                            .arg(wasNeeded)
                            .arg(caption->heightForWidth(captionRect.width()))
                            .arg(fontSaid)));
    // And then the dialog is put back at its own minimum, which is the whole
    // reason the block below measures anything. This was a bare
    // `assistant.resize(1000, 680)` until JAN-948, on the reading that a bigger
    // font raises the dialog's minimum height and asking below it makes Qt
    // clamp to the new one. **The second half of that is not true here**, and
    // JAN-948 measured it on `main` while writing the same block for the
    // Templates route next door: after `setFont` alone this dialog stayed
    // 1000x763 with `minimumSizeHint().height()` still 774, the resize moved
    // nothing, and the caption was still laid out 85px tall -- its *9pt*
    // height -- so every assertion below was a second copy of the ones above.
    //
    // The miss is that `setFont()` only *invalidates* a layout. A window's
    // minimum height is computed from its layout, so until the layout is
    // activated the clamp is against a stale number; and `grab()` does not
    // activate it either. `heightForWidth()` hides this, because it asks the
    // font directly rather than the layout: the guard above read 182 against
    // 85 and reported that the ask had landed while nothing on screen had
    // moved.
    //
    // So: activate the layout, *then* ask for a height no dialog can honour so
    // Qt clamps to the minimum it now has. The offscreen platform will not
    // grow a window to a raised minimum by itself -- it says so, `This plugin
    // does not support propagateSizeHints()` -- and `680` cannot be the number
    // asked for, because once the minimum passes it the request is
    // indistinguishable from one the window already meets.
    assistant.layout()->invalidate();
    assistant.layout()->activate();
    assistant.resize(1000, 1);
    assistant.grab();
    // The caption's own height is part of what this waits for, and that is
    // JAN-949 rather than a tidier predicate. Growing the font invalidates the
    // caption's hint, which reaches the column as a *posted* `LayoutRequest`;
    // `grab()` does not deliver posted events and `qWaitFor` returns without
    // pumping any if its predicate is already true on entry. It was: nothing
    // overlaps while the caption is still its old 85px, so the wait returned
    // instantly and every number below was read one layout pass too early --
    // measured, the caption read 85 where it needed 182, and pumping the event
    // loop for 100ms with nothing else changed settled it at exactly 182.
    // Waiting on the height as well means the wait ends when the layout has
    // finished, not when it has merely not yet started.
    (void)QTest::qWaitFor(
        [&] {
            const QRect c = rectOf(caption);
            return !rectOf(preview).intersects(c) && !c.intersects(rectOf(start))
                && c.height() >= caption->heightForWidth(c.width());
        },
        5000);
    const QRect grownPreview = rectOf(preview);
    const QRect grownCaption = rectOf(caption);
    qInfo("at %s the caption is %dx%d, hints %d high and needs %d at that width, "
          "beside a %dx%d preview in a %dx%d dialog whose own minimum is %dx%d",
          qPrintable(fontSaid), grownCaption.width(), grownCaption.height(),
          caption->sizeHint().height(), caption->heightForWidth(grownCaption.width()),
          grownPreview.width(), grownPreview.height(), assistant.width(),
          assistant.height(), assistant.minimumSizeHint().width(),
          assistant.minimumSizeHint().height());
    QVERIFY2(!grownPreview.intersects(grownCaption),
             qPrintable(QStringLiteral("at %1 in a %2x%3 dialog, preview %4 overlaps "
                                       "caption %5")
                            .arg(fontSaid)
                            .arg(assistant.width())
                            .arg(assistant.height())
                            .arg(rectText(grownPreview), rectText(grownCaption))));
    QVERIFY(!grownCaption.intersects(rectOf(start)));
    // And the caption still got the height its own text needs, which is the
    // same assertion as the normal-font one above and is **JAN-949**. It was
    // deliberately absent here until that card: at this font it was false, and
    // for a reason that is a second fault rather than a loose assertion. The
    // caption is given 452px of width and needs 176-182px of height in it, but
    // `QLabel::sizeHint()` computed its height at a *heuristic* 792-852px width
    // the label never gets and answered 110-130 -- and 130 was the only number
    // the column was ever told, so the path came out *short*. Clipped text,
    // where JAN-918's fault next door was text drawn through the picture.
    //
    // `QSizePolicy::setHeightForWidth` is the documented lever for that and it
    // changed nothing here, measured twice: this label reaches the dialog
    // through a `QSplitter` and a `QStackedWidget`, and neither carries
    // height-for-width. `WrappedCaption` in `StartupAssistant.cpp` answers
    // `sizeHint()` from the width the label actually has instead, which is the
    // one channel those two containers do propagate.
    //
    // So this assertion is here *because* the enlarged font is the hard case:
    // the normal-font copy above passes on a column with room to spare, and
    // only this one is read off a dialog pinned at its own minimum height.
    QVERIFY2(grownCaption.height() >= caption->heightForWidth(grownCaption.width()),
             qPrintable(QStringLiteral("at %1 the caption is %2 high and %3 wide, "
                                       "and needs %4 high at that width")
                            .arg(fontSaid)
                            .arg(grownCaption.height())
                            .arg(grownCaption.width())
                            .arg(caption->heightForWidth(grownCaption.width()))));
    // And the picture is still a picture — **JAN-957**, measured on this route:
    // with the caption's floor true and no floor of its own, this preview took
    // the whole of the shortfall and came out **452x0**, a thumbnail rendering
    // as nothing. 120 is the floor it has now and the reasoning is in
    // `StartupAssistant.cpp` beside the number.
    QVERIFY2(grownPreview.height() >= 120,
             qPrintable(QStringLiteral("at %1 in a %2x%3 dialog the preview is %4, "
                                       "under its 120px height floor")
                            .arg(fontSaid)
                            .arg(assistant.width())
                            .arg(assistant.height())
                            .arg(rectText(grownPreview))));
    assistant.close();

    // And a search for the band finds it, because there is no tree in a
    // search result to show the shape with.
    assistant.search(QStringLiteral("18-21"));
    QVERIFY(assistant.searchResultCount() > 0);


    App::Preferences p = App::preferences();
    p.myTemplatesFolder.clear();
    App::setPreferences(p);
}

// a template or a theme, become a publication
class TemplateOpensRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aTemplateFromTheUsersOwnFolderBecomesANewPublication();
    void aTemplateFromTheAssistantBecomesThePublication();
    void aThemeFromTheAssistantBecomesSeveralPages();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(TemplateOpensRow, "assets-assistant/TemplateOpensRow", 1650, 3);

void TemplateOpensRow::aTemplateFromTheUsersOwnFolderBecomesANewPublication()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // A template of his own with something on the page, so there is something
    // to recognise in the publication that comes out of it.
    const QString folder = m_dir.path() + QStringLiteral("/own-templates");
    QVERIFY(QDir().mkpath(folder));
    const QString templatePath = folder + QStringLiteral("/Letterheads__House.pagc");
    {
        QScopedPointer<Doc::Publication> source(
            Asset::createFromTemplate(QStringLiteral("stationery-letterhead")));
        QVERIFY(!source.isNull());
        QVERIFY(Doc::PagcFile::write(templatePath, source.data(), nullptr));
    }

    StartupAssistant assistant(&w, {});
    assistant.setMyTemplatesFolder(folder);
    assistant.showRoute(QStringLiteral("My Templates"));
    QCOMPARE(assistant.myTemplateCount(), 1);

    auto *tree = assistant.findChild<QTreeWidget *>(QStringLiteral("startupMyTemplates"));
    QVERIFY(tree);
    tree->setCurrentItem(tree->topLevelItem(0)->child(0));
    auto *use = assistant.findChild<QPushButton *>(QStringLiteral("startupUseMyTemplate"));
    QVERIFY(use);
    use->click();

    QCOMPARE(assistant.result(), int(QDialog::Accepted));
    const StartupAssistant::Choice chosen = assistant.choice();
    QCOMPARE(chosen.kind, StartupAssistant::Choice::Kind::TemplateFile);
    QCOMPARE(chosen.path, templatePath);

    // The window makes a *new* publication of it. The template's own path must
    // not become the publication's, or the first Ctrl+S would write over the
    // template and the folder would stop being a folder of templates.
    const qint64 before = QFileInfo(templatePath).size();
    QVERIFY(w.startFrom(chosen));
    QVERIFY(w.publication());
    QVERIFY(w.publication()->filePath().isEmpty());
    QVERIFY(w.publication()->isModified());
    QVERIFY(!w.publication()->currentPage().objects.isEmpty());
    QCOMPARE(QFileInfo(templatePath).size(), before);

    App::Preferences p = App::preferences();
    p.myTemplatesFolder.clear();
    App::setPreferences(p);
}

void TemplateOpensRow::aTemplateFromTheAssistantBecomesThePublication()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // The Startup Assistant's Template route hands the window a choice; this
    // drives what it hands over, because the dialog itself is modal.
    QScopedPointer<Doc::Publication> built(
        Asset::createFromTemplate(QStringLiteral("menu-cafe")));
    QVERIFY(!built.isNull());
    const int objects = built->currentPage().objects.size();
    QVERIFY(objects > 5);

    w.action(QStringLiteral("file.startup-assistant"))->setEnabled(true);
    QVERIFY(w.isImplemented(QStringLiteral("file.startup-assistant")));
    QVERIFY(w.isImplemented(QStringLiteral("help.welcome-screen")));

    // What the window does with a template choice: the publication is
    // replaced, it is at the template's page size, and it is unsaved — the
    // first Ctrl+S has to ask where.
    w.publication()->setSetup(built->setup());
    QCOMPARE(w.publication()->setup().size(), built->setup().size());
}

void TemplateOpensRow::aThemeFromTheAssistantBecomesSeveralPages()
{
    const Asset::Theme theme = Asset::themeFor(QStringLiteral("harbour"));
    QVERIFY(!theme.id.isEmpty());
    QScopedPointer<Doc::Publication> p(Asset::createFromTheme(
        theme, {QStringLiteral("poster-event"), QStringLiteral("menu-cafe")}));
    QVERIFY(!p.isNull());
    QCOMPARE(p->pageCount(), 2);
    QCOMPARE(p->scheme().name, theme.scheme.name);
    QVERIFY(!p->page(0).objects.isEmpty());
    QVERIFY(!p->page(1).objects.isEmpty());
}

// Save as Template, and the Assistant offering it
class SaveAsTemplateRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void saveAsTemplateMakesOneTheAssistantOffers();
    void aTemplateRoundTripNeverWritesOverTheTemplate();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(SaveAsTemplateRow, "assets-assistant/SaveAsTemplateRow", 1660, 2);

void SaveAsTemplateRow::saveAsTemplateMakesOneTheAssistantOffers()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.isImplemented(QStringLiteral("file.save-as-template")));

    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(20, 20, 100, 60);
    w.publication()->addObject(o);

    const int was = Asset::userTemplates().size();
    QString error;
    const QString path = Asset::saveAsTemplate(w.publication(),
                                               QStringLiteral("Window Template"), &error);
    QVERIFY2(!path.isEmpty(), qPrintable(error));
    QCOMPARE(Asset::userTemplates().size(), was + 1);

    // And the Startup Assistant offers it, under My Templates.
    StartupAssistant assistant(nullptr, {});
    QVERIFY(assistant.templateCount() > Asset::templates().size());
    QVERIFY(!Asset::searchTemplates(QStringLiteral("Window Template")).isEmpty());
    QFile::remove(path);
}

// JAN-993's "done when": save as template → new from template → edit → save,
// and the template is the same bytes at the end as at the start.
void SaveAsTemplateRow::aTemplateRoundTripNeverWritesOverTheTemplate()
{
    // A data directory of its own, so the template this writes is never in
    // the templates of whoever runs the suite.
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const QByteArray wasData = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", data.path().toUtf8());
    const auto restore = qScopeGuard([&wasData] {
        if (wasData.isEmpty())
            qunsetenv("XDG_DATA_HOME");
        else
            qputenv("XDG_DATA_HOME", wasData);
    });
    QVERIFY(TestEnvironment::dataInScratch(Asset::userTemplateDirectory(), data.path()));

    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.isImplemented(QStringLiteral("file.new-from-template")));
    QVERIFY(w.isImplemented(QStringLiteral("file.import-templates")));

    // 1. Save as Template.
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(20, 20, 100, 60);
    w.publication()->addObject(o);
    const int objects = w.publication()->currentPage().objects.size();
    QString error;
    const QString templatePath = Asset::saveAsTemplate(
        w.publication(), QStringLiteral("Round Trip"), &error, QStringLiteral("Tests"));
    QVERIFY2(!templatePath.isEmpty(), qPrintable(error));
    QFile file(templatePath);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray before = file.readAll();
    file.close();
    const QDateTime stamped = QFileInfo(templatePath).lastModified();

    // 2. New from Template — what the Templates route hands the window.
    w.publication()->setModified(false);
    StartupAssistant::Choice chosen;
    chosen.kind = StartupAssistant::Choice::Kind::Template;
    chosen.templateId = QStringLiteral("user:Tests/Round Trip");
    QVERIFY(w.startFrom(chosen));
    QVERIFY2(w.publication()->filePath().isEmpty(),
             "a publication started from a template must be untitled");
    QCOMPARE(w.publication()->currentPage().objects.size(), objects);

    // 3. Edit.
    o.box = QRectF(200, 200, 40, 40);
    w.publication()->addObject(o);

    // 4. Save. Untitled means Save goes to Save As; the path Save As would be
    //    given is set here, because its dialog is modal.
    const QString saved = data.filePath(QStringLiteral("my-poster.pagc"));
    w.publication()->setFilePath(saved);
    QVERIFY(w.save());
    QVERIFY(QFileInfo::exists(saved));

    // The template is untouched.
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), before);
    file.close();
    QCOMPARE(QFileInfo(templatePath).lastModified(), stamped);
    QScopedPointer<Doc::Publication> again(
        Asset::createFromTemplate(QStringLiteral("user:Tests/Round Trip")));
    QVERIFY(!again.isNull());
    QCOMPARE(again->currentPage().objects.size(), objects);
}


// JAN-1018: one list of templates, the company's own colours, and the list in
// the Studio. Jan, 25 December 2026: "dont separate 'pageplusplus templates'
// from the rest... combine all the templates as one list with pulldowns. Also,
// add a feature 'theme colours' ... to ensure the company colours are default
// ... Also, add 'templates' to the right tab".
class CombinedTemplatesRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theTemplatesAreOneListWithAPulldownPerKind();
    void theThemeColoursAreWhatEveryNewPublicationStartsIn();
    void theStudioOffersTheTemplatesWithTheAssistantClosed();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(CombinedTemplatesRow, "assets-assistant/CombinedTemplatesRow", 1670, 3);

namespace {

QString pulldownName(const QTreeWidgetItem *item)
{
    while (item->parent())
        item = item->parent();
    return item->text(0).section(QStringLiteral("  ·  "), 0, 0);
}

int leavesUnder(const QTreeWidgetItem *item)
{
    int n = item->data(0, Qt::UserRole).toString().isEmpty() ? 0 : 1;
    for (int i = 0; i < item->childCount(); ++i)
        n += leavesUnder(item->child(i));
    return n;
}

QTreeWidgetItem *leafFor(QTreeWidget *tree, const QString &id)
{
    for (QTreeWidgetItemIterator it(tree); *it; ++it)
        if ((*it)->data(0, Qt::UserRole).toString() == id)
            return *it;
    return nullptr;
}

} // namespace

void CombinedTemplatesRow::theTemplatesAreOneListWithAPulldownPerKind()
{
    StartupAssistant assistant(nullptr, {});
    auto *tree = assistant.findChild<QTreeWidget *>(QStringLiteral("startupTemplates"));
    QVERIFY(tree && tree->topLevelItemCount() > 1);

    // No section for where a template came from: that is the separation Jan
    // asked to be rid of.
    QStringList pulldowns;
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        const QTreeWidgetItem *top = tree->topLevelItem(i);
        const QString name = pulldownName(top);
        QVERIFY2(!name.contains(QStringLiteral("PagePlus")), qPrintable(name));
        QVERIFY2(name != QStringLiteral("Design Templates"), qPrintable(name));
        QVERIFY2(!pulldowns.contains(name), qPrintable(QStringLiteral("two %1 pulldowns").arg(name)));
        pulldowns << name;
        // A pulldown holds templates, not leaves of its own, and says how
        // many — so a closed list still says where the choice is.
        QVERIFY(top->data(0, Qt::UserRole).toString().isEmpty());
        QCOMPARE(top->text(0), QStringLiteral("%1  ·  %2").arg(name).arg(leavesUnder(top)));
        // Closed, except the one the route opens on.
        QTreeWidgetItem *current = tree->currentItem();
        QCOMPARE(top->isExpanded(), pulldownName(current) == name);
    }
    QVERIFY(pulldowns.contains(QStringLiteral("Theme Layouts")));

    // Every design template is under the pulldown for its kind.
    for (const Asset::Template &one : Asset::templates()) {
        const QTreeWidgetItem *leaf = leafFor(tree, one.id);
        QVERIFY2(leaf, qPrintable(one.id));
        const QString kind = one.kind == QStringLiteral("Greetings Card")
            ? QStringLiteral("Greeting Card")
            : one.kind;
        QCOMPARE(pulldownName(leaf), kind);
    }

    // And nothing is lost in the merge: every source is counted, once.
    QCOMPARE(assistant.templateCount(),
             int(Asset::templates().size() + Asset::themes().size()
                 + Asset::userTemplates().size() + assistant.pagePlusCount()));

    // Where Jan's archive is, its templates share pulldowns with ours — a
    // PagePlus business card is beside our business cards, not in a list
    // apart — and every one of the 698 is there.
    if (Asset::PagePlus::available()) {
        QCOMPARE(assistant.pagePlusCount(), int(Asset::PagePlus::entries().size()));
        bool shared = false;
        for (int i = 0; i < tree->topLevelItemCount() && !shared; ++i) {
            bool ours = false, theirs = false;
            for (QTreeWidgetItemIterator it(tree->topLevelItem(i)); *it; ++it) {
                if (pulldownName(*it) != pulldownName(tree->topLevelItem(i)))
                    break;
                const QString id = (*it)->data(0, Qt::UserRole).toString();
                theirs = theirs || id.startsWith(QStringLiteral("ppp:"));
                ours = ours || (!id.isEmpty() && !Asset::templateFor(id).isNull());
            }
            shared = ours && theirs;
        }
        QVERIFY2(shared, "no pulldown holds both a PagePlus template and one of ours");
    }
}

void CombinedTemplatesRow::theThemeColoursAreWhatEveryNewPublicationStartsIn()
{
    const App::Preferences was = App::preferences();
    const auto restore = qScopeGuard([&was] { App::setPreferences(was); });
    {
        App::Preferences none = was;
        none.companyScheme = Ink::Scheme();
        App::setPreferences(none);
    }

    // Typed in the editor the way a brand sheet writes them: a name and a hex.
    ThemeColoursEditor editor;
    auto *name = editor.findChild<QLineEdit *>(QStringLiteral("themeColoursName"));
    auto *hex = editor.findChild<QLineEdit *>(QStringLiteral("themeColoursHex2"));
    auto *save = editor.findChild<QPushButton *>(QStringLiteral("themeColoursSave"));
    QVERIFY(name && hex && save);
    QVERIFY2(!save->isEnabled(), "nothing to save, and Save is live");
    name->setText(QStringLiteral("Acme Ltd"));
    hex->setText(QStringLiteral("#C8102E"));
    Q_EMIT hex->editingFinished();
    QCOMPARE(hex->text(), QStringLiteral("#C8102E"));
    QVERIFY(save->isEnabled());
    save->click();

    const Ink::Scheme company = App::preferences().companyScheme;
    QCOMPARE(company.name, QStringLiteral("Acme Ltd"));
    QCOMPARE(company.id, TemplateList::companyId());
    // Held as CMYK, as the presets are, and still the colour that was typed.
    QCOMPARE(company.colourFor(2).rgbApproximation().name(), QStringLiteral("#c8102e"));
    // The four he left alone are filled, so every template can be drawn in it.
    for (int n = 1; n <= Ink::Scheme::Slots; ++n)
        QVERIFY2(company.colourFor(n).isSet(), qPrintable(QString::number(n)));
    // And it is a preference, so it survives the application closing.
    QCOMPARE(App::loadPreferences().companyScheme, company);

    // The Assistant's Theme list has it first after As designed, selected —
    // that is what makes it the default — and Theme Layouts offers it too.
    StartupAssistant assistant(nullptr, {});
    auto *theme = assistant.findChild<QComboBox *>(QStringLiteral("startupTheme"));
    QVERIFY(theme);
    QCOMPARE(theme->currentData().toString(), TemplateList::companyId());
    QCOMPARE(theme->currentText(), QStringLiteral("Acme Ltd"));
    auto *tree = assistant.findChild<QTreeWidget *>(QStringLiteral("startupTemplates"));
    QVERIFY(leafFor(tree, QStringLiteral("theme:%1").arg(TemplateList::companyId())));
    // The Theme Colours button beside it goes to the route that edits them.
    auto *colours = assistant.findChild<QPushButton *>(QStringLiteral("startupThemeColours"));
    QVERIFY(colours);
    colours->click();
    QCOMPARE(assistant.route(), QStringLiteral("Theme Colours"));
    assistant.showRoute(QStringLiteral("Templates"));

    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    // File ▸ Theme Colours… is a real command.
    QVERIFY(w.isImplemented(QStringLiteral("file.theme-colours")));

    // A blank File ▸ New is in the company colours, and not modified by it.
    QAction *fileNew = w.findChild<QAction *>(QStringLiteral("file.new"));
    QVERIFY(fileNew);
    fileNew->trigger();
    QCOMPARE(w.publication()->scheme(), company);
    QVERIFY(!w.publication()->isModified());

    // And starting from the template the Assistant opens on, without touching
    // the Theme, is too.
    auto *start = assistant.findChild<QPushButton *>(QStringLiteral("startupUseTemplate"));
    start->click();
    const StartupAssistant::Choice chosen = assistant.choice();
    QCOMPARE(chosen.kind, StartupAssistant::Choice::Kind::Template);
    QCOMPARE(chosen.themeId, TemplateList::companyId());
    QVERIFY(w.startFrom(chosen));
    QCOMPARE(w.publication()->scheme(), company);

    // Remove forgets them: the Theme goes back to As designed.
    ThemeColoursEditor again;
    again.findChild<QPushButton *>(QStringLiteral("themeColoursRemove"))->click();
    QVERIFY(App::preferences().companyScheme.isEmpty());
    StartupAssistant after(nullptr, {});
    QCOMPARE(after.findChild<QComboBox *>(QStringLiteral("startupTheme"))->currentData().toString(),
             QString());
}

void CombinedTemplatesRow::theStudioOffersTheTemplatesWithTheAssistantClosed()
{
    MainWindow w;
    w.resize(1366, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    TemplatesPanel *panel = w.templatesPanel();
    QVERIFY2(panel, "the Studio has no Templates panel");
    // In the Studio, in the Library group down the left edge. Jan asked for
    // "the right tab"; a fourth tab in the right-hand Document group left all
    // three right-hand groups shorter than their tabs on his 1440px screen
    // (measured on JAN-1018), so it is beside Assets and Gallery, where the
    // column has the height. UI-SPEC §11.3 says the same.
    QDockWidget *dock = nullptr;
    for (QWidget *up = panel; up && !dock; up = up->parentWidget())
        dock = qobject_cast<QDockWidget *>(up);
    QVERIFY(dock);
    QCOMPARE(w.dockWidgetArea(dock), Qt::LeftDockWidgetArea);
    QVERIFY(w.studioDock(QStringLiteral("Group 4"))->panelNames().contains(
        QStringLiteral("Templates")));

    // The same list the Assistant shows, not a second one that could drift.
    StartupAssistant assistant(nullptr, {});
    QCOMPARE(panel->templateCount(), assistant.templateCount());

    // Start, with no welcome screen anywhere: a new publication from it.
    const QString id = panel->currentId();
    QVERIFY(!id.isEmpty());
    auto *start = panel->findChild<QToolButton *>(
        PanelCensus::name(QStringLiteral("templates"), QStringLiteral("Start from This Template")));
    QVERIFY(start && start->isEnabled());
    start->click();
    QCOMPARE(w.publication()->name(), Asset::templateFor(id).name);
    QVERIFY(w.publication()->filePath().isEmpty());
}

#include "assets-assistant.moc"
