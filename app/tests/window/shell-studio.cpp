// §10: the Studio, its docks, groups and panels
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"

#include <QTabBar>

namespace {

/** A Studio group's tab strip.
 *
 *  Not `dock->widget()`: the strip hangs inside the `#dockGroup` wrapper that
 *  JAN-270's hairline is drawn on, because Qt reserves no layout space for a
 *  stylesheet border on a QDockWidget. Direct children only, so a panel that
 *  has a tab widget of its own cannot be mistaken for the group's. */
QTabWidget *groupTabs(QDockWidget *dock)
{
    QWidget *body = dock->widget();
    if (!body)
        return nullptr; // the group is floating, so it has no strip in the dock
    return body->findChild<QTabWidget *>(QString(), Qt::FindDirectChildrenOnly);
}

} // namespace

// §10: the Studio's two columns
class StudioLayoutRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theStudioIsTheSpecifiedStudio();
    void theStudioDocksDoNotOverlapEachOther();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(StudioLayoutRow, "shell-studio/StudioLayoutRow", 210, 2);

void StudioLayoutRow::theStudioIsTheSpecifiedStudio()
{
    MainWindow w;
    const QList<QDockWidget *> docks = w.findChildren<QDockWidget *>();
    int studios = 0;
    QStringList tabsSeen;
    for (QDockWidget *d : docks) {
        if (!d->objectName().startsWith(QLatin1String("studio:")))
            continue;
        ++studios;
        QTabWidget *tabs = groupTabs(d);
        QVERIFY(tabs);
        for (int i = 0; i < tabs->count(); ++i)
            tabsSeen.append(tabs->tabText(i));
    }
    QCOMPARE(studios, UiSpec::dockGroups().size());

    QStringList expected;
    for (const UiSpec::DockGroup &g : UiSpec::dockGroups())
        expected += g.tabs;
    QCOMPARE(tabsSeen, expected);

    // Every panel the groups name resolves to a specified panel with controls.
    for (const QString &name : expected) {
        const UiSpec::Panel *panel = UiSpec::panel(name);
        QVERIFY2(panel != nullptr, qPrintable(name));
        QVERIFY2(!panel->controls.isEmpty(), qPrintable(name));
    }
}

void StudioLayoutRow::theStudioDocksDoNotOverlapEachOther()
{
    // JAN-200. The three Studio groups share one column, and a panel that
    // cannot shrink makes its whole dock unshrinkable — a tab widget's
    // minimum height is that of its tallest page. Three docks that each refuse
    // to shrink do not fit the column, and QDockAreaLayout answers that by
    // laying them *on top of each other* rather than by clipping: that is why
    // every window shot since P2 had the Pages panel's Assign Master and
    // Thumbnail Size rows painted across the panel in the dock below.
    //
    // It is not an artefact of the offscreen backend. The geometries below are
    // the layout's own, and they overlapped on every platform plugin.
    MainWindow w;
    const auto check = [&w](const QSize &size, const char *when) {
        w.resize(size);
        QApplication::processEvents();

        QList<QDockWidget *> studio;
        for (QDockWidget *d : w.findChildren<QDockWidget *>()) {
            if (d->objectName().startsWith(QLatin1String("studio:")))
                studio.append(d);
        }
        QCOMPARE(studio.size(), UiSpec::dockGroups().size());

        QList<QRect> boxes;
        for (QDockWidget *d : studio) {
            const QRect box(d->mapTo(&w, QPoint(0, 0)), d->size());
            boxes.append(box);

            // and nothing inside a dock is bigger than the dock, which is the
            // same fault seen from the panel's end.
            QTabWidget *tabs = groupTabs(d);
            QVERIFY(tabs);
            QWidget *page = tabs->currentWidget();
            QVERIFY(page);
            const QRect pageBox(page->mapTo(&w, QPoint(0, 0)), page->size());
            QVERIFY2(box.contains(pageBox),
                     qPrintable(QStringLiteral("%1: %2 %3 escapes its dock %4")
                                    .arg(QString::fromLatin1(when), d->objectName(),
                                         QDebug::toString(pageBox), QDebug::toString(box))));
        }

        for (int i = 0; i < boxes.size(); ++i) {
            for (int j = i + 1; j < boxes.size(); ++j) {
                QVERIFY2(!boxes.at(i).intersects(boxes.at(j)),
                         qPrintable(QStringLiteral("%1: %2 %3 overlaps %4 %5")
                                        .arg(QString::fromLatin1(when), studio.at(i)->objectName(),
                                             QDebug::toString(boxes.at(i)),
                                             studio.at(j)->objectName(),
                                             QDebug::toString(boxes.at(j)))));
            }
        }
    };

    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    check(QSize(1200, 800), "at 1200x800");
    // and at the smallest window there is, where the column is tightest.
    check(w.minimumSizeHint(), "at the minimum size");
}

// §10: the panel census
class StudioPanelCensusRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theStudioPanelCensusIsHonestAboutWhatItHasReached();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(StudioPanelCensusRow, "shell-studio/StudioPanelCensusRow", 220, 1);

void StudioPanelCensusRow::theStudioPanelCensusIsHonestAboutWhatItHasReached()
{
    // JAN-632, the half of JAN-617 the context rows left behind. Not "is the
    // panel real" — `parityAsOwnNotesAreStillTrue` settles that for all 22,
    // and it is the coarser grain JAN-617 complained about — but "is each of
    // the 211 controls *inside* them attached to anything".
    //
    // A control is claimed only by `PanelCensus::wire`, which makes the
    // connection itself, so what is read here is the wiring and not a list
    // somebody kept beside it. What this case adds is that the answer cannot
    // drift quietly in either direction:
    //
    //   - a panel the census has walked has its remaining labels written out
    //     in full, so one going inert fails here rather than in the field;
    //   - a panel it has *not* walked has to be wholly unclaimed, so there is
    //     no middle state where half a panel was converted and the headline
    //     number reads like progress.
    //
    // "Unclaimed" and "inert" are the same statement only for a walked panel.
    // For the rest it means the census has not got there, which is why the
    // two are counted apart and why the second list is not a defect list.
    MainWindow w;
    w.resize(1366, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // The panels walked so far, and what each one still has nothing behind.
    // An empty list is a finished panel; a label in one of these lists is a
    // card, in JAN-617 §3's sense of "what it finds becomes its own cards".
    const QVector<QPair<QString, QStringList>> walked = {
        {QStringLiteral("pages"), {}},
        {QStringLiteral("layers"), {}},
        {QStringLiteral("preflight"), {}},
        // JAN-1018. Arrived walked, like Story: its five controls were wired
        // through `PanelCensus::wire` as they were built, and its Preview is
        // the fifth `claimShows` below.
        {QStringLiteral("templates"), {}},
        // Was the census's first finding. §11.3 specifies a Filter for the
        // Images panel and `ImagesPanel` built one that nothing drove:
        // `refresh()` read the box and refresh was only reached from the
        // publication changing, so typing in it did nothing. Present and inert,
        // which is the question JAN-617 said presence could not answer.
        // Repaired by JAN-658 with the one missing connection. 8/8.
        {QStringLiteral("images"), {}},
        // The first two panels with controls the specification counts as one
        // and the panel builds as several — Position and Size is four fields
        // and the aspect lock, Reference Point is nine buttons, and each of
        // Align's four runs is three. Every part has to be claimed before the
        // control is, so the lock cannot ride in on the four fields beside it.
        {QStringLiteral("transform"), {}},
        {QStringLiteral("align"), {}},
        // JAN-683. The first panel to arrive already walked — its three
        // controls were wired through `PanelCensus::wire` as they were built,
        // which is what the census was always for and is cheaper than coming
        // back for it. The 208 becomes 211 below for the same reason: this is
        // a panel being counted for the first time, not three controls dying.
        {QStringLiteral("story"), {}},
        // Was the census's second finding, and a different kind from the
        // first: §11.3 specifies a Browse button for the Assets panel and
        // `AssetsPanel` never built one at all — where Images' Filter was
        // built, shown and attached to nothing. Both read as unclaimed here,
        // because from the specification's end "there is no such widget" and
        // "the widget does nothing" are the same answer: the person cannot do
        // the thing. Built by JAN-797, which first had to settle whether the
        // entry was a control or X9's old name for the panel: the
        // specification's own values column says "adds a pack or folder to the
        // browser", so it is a control, and it chooses Serif packs on disk and
        // keeps them as roots of `Asset::Packs`. `tst_ppack`'s
        // `browseAddsAPackThatThenGoesOnThePage` presses it and asserts the
        // page. 10/10.
        {QStringLiteral("assets"), {}},
        {QStringLiteral("gallery"), {}},
        // How-To's Topic is the first control §11.3 types `label`, and the
        // first claim that is neither a connection nor a read: the panel
        // *writes* it. `claimShows` is counted apart below for being the
        // weakest of the three.
        {QStringLiteral("how-to"), {}},
        {QStringLiteral("chart-data"), {}},
        // Three of this panel's four specified controls are compound bodies —
        // the Chart body is six widgets, the Axes body eight, the Series body
        // seven — so 4 claimed here is 24 widgets that each had to be wired.
        {QStringLiteral("charts"), {}},
        // Was the census's third finding — the first that was wrong rather than
        // merely absent, because the Model drop-down was built, populated and
        // *read* while connected to nothing, so picking a model left the channel
        // rows on the previous model's labels and ranges and `fromFields()` then
        // read those unchanged boxes as the newly chosen model. Repaired by
        // JAN-805: picking a model now converts the colour through
        // `Ink::inSpace()` and goes through `setColour()`, which relabels the
        // rows and refills them from the converted colour. 11/11.
        {QStringLiteral("colour"), {}},
        {QStringLiteral("swatches"), {}},
        // The Line panel wired every control by sweeping `findChildren` for
        // combos, spin boxes and tool buttons at the end of build(). That is a
        // connection by *type*, so it could name no control and claim nothing;
        // each of the thirteen is wired by its specification label now, which
        // is the same connection and also the claim.
        {QStringLiteral("line"), {}},
        {QStringLiteral("transparency"), {}},
        {QStringLiteral("styles"), {}},
        {QStringLiteral("schemes"), {}},
        // Was the census's fourth finding, and the other half of the fifth:
        // Browse's kind rather than Model's, three controls not built at all.
        // The Fonts panel had no preview of a face anywhere in it — §11.3 gives
        // it a Preview Text to set the specimen and a Preview Size to set its
        // size, and `FontsPanel` held six widgets and neither of them — and no
        // Substitutions button, though `FontCatalogue::substituteFor()` was
        // right there and already named in the hover tooltip.
        //
        // **All three left this list on JAN-822**, and the panel is the first
        // on this walk to go from a gap to 9 / 9 in one card. Two things in it
        // are worth carrying forward.
        //
        // The first is that the repair had to keep a property, not merely add
        // widgets. The list deliberately does not load a face until it is
        // hovered — asking `QFontInfo` about a family loads it, and seven
        // hundred of those is a second of window-open time — and a specimen
        // drawn per row is the obvious way to reintroduce exactly that. It does
        // not here: a row already sets `QFont(family)` and sizes itself from two
        // `QFontMetrics` reads, so rendering a different *string* in that same
        // face asks the font database nothing new. `text/FontsPanelReachRow`
        // drives both new controls on an unshown panel and fails if either one
        // fills it.
        //
        // The second is that §11.3's "what the rows render" means the row label
        // stops being the family name the moment a specimen is set, so the
        // family moved to a data role. That is a census-shaped trap of its own:
        // `selectedFamily()`, `refresh()`, the hover preview, the tooltip and
        // the favourite toggle all read the family off the label, and a control
        // that claims a connection while reading the wrong string back is
        // precisely the "claim beside a connection" this header warns about.
        // JAN-822.
        {QStringLiteral("fonts"), {}},
        // **Was the largest single gap the census found** — half of §11.3's
        // twelve controls had no widget at all: the Current Format readout, the
        // Apply To scope, and the Modify Style, Clear Formatting, Reapply Style
        // and Text Style Palette buttons. All six landed on JAN-823, and they
        // were four different shapes rather than one repair six times.
        //
        // **Clear Formatting and Reapply Style were the cheap shape**, the
        // Baseline Grid kind: `TextEditor::clearFormatting()` and
        // `reapplyStyle()` have always worked and were reachable from the
        // Format menu and the context row's Style box only. The panel calls
        // the same two methods; neither is copied.
        //
        // **Current Format was the one that made the other five safe.** §11.3
        // types it a `label` and the panel writes it, so it is a `claimShows`
        // — the fourth of those on the board, counted apart below. It is worth
        // more than a readout usually is: a style slot and a local override
        // read identically on the page and behave nothing alike, and this panel
        // never said which of the two it was about to overwrite. It names both,
        // "Strong over Body + local formatting".
        //
        // **Apply To was a redistribution rather than an addition.** The scope
        // `Apply` acted at used to be Filter's `currentData()` — so the drop
        // that decides what the *list shows* also decided what a click *wrote*,
        // and the two cannot both be true of one control: §11.3 gives Filter
        // "All, Paragraph, Character, In Use" and it could not offer All at all
        // while Apply depended on it naming one kind. Filter is now the four
        // values it specifies and Apply To the three it specifies, and Apply is
        // disabled rather than silently inert when the selected style cannot go
        // where the scope points.
        //
        // **Modify Style and Text Style Palette needed a window that did not
        // exist.** §14.19 is a P3 dialog and `format.text-style-palette` merely
        // showed this panel, so the panel's own button had nothing to open but
        // the panel it is in. `TextDialogs::textStylePalette` is that window
        // now — every style of both kinds as the based-on tree they form — and
        // `modifyTextStyle` is the per-style form behind both its Modify… and
        // the panel's button. Between them they gave `StyleSheet::rename()` its
        // first caller in the application and `Style::nextStyle` its first
        // editor. §14.19's "Style for Increase Level" is **not** built and is
        // named as not built in `TextDialogs.h`: no field in `Text::Style` or
        // `Text::ListFormat` holds it, so it is a feature and not a window.
        //
        // `TextStylesPanel` holds thirteen widgets for twelve controls. The
        // extra — the name field the port added to define a style — is not a
        // specified control at all and is still deliberately left unnamed
        // rather than lent a label, which would claim a control this panel does
        // not have. 12 / 12. JAN-823.
        {QStringLiteral("text-styles"), {}},
        // Character: **no absences left**. All three of the labels this census
        // found unclaimed are reached, and the last of them was the only one
        // that was ever a feature rather than a control.
        //
        // **Highlight and OpenType Features left this list on JAN-824**, and
        // the pair are worth reading together because the card opened them as
        // two sizes and they turned out to be one. Highlight was the sharp
        // kind of absence: `CharFormat::highlight` existed, `Render.cpp:110`
        // painted it behind the glyphs, `Colours.cpp` counted it among the
        // publication's inks and swapped it on a colour replace,
        // `TextFormat.cpp` wrote it to the file and `TextStyles.cpp` carried it
        // through a style — the comment on the field even called it "the
        // Character panel's second swatch" — so a highlight set by any other
        // route rendered, printed, preflighted and saved, and there was no way
        // to set one. The swatch was the whole repair, and the one judgement in
        // it is the one the card asked for rather than assumed: a highlight's
        // commonest value is *none* and `QColorDialog` has no none, so the
        // control is a split button whose arrow carries the second verb. Both
        // halves write `highlight`, so it is one control and not two — and the
        // clearing half sends a *set* `CharFormat::highlight` holding an unset
        // `Ink::Colour`, which is the model's own spelling of "no highlight"
        // and the only thing that can take an inherited one off a run.
        // `std::nullopt` there means "say nothing", which is the bug that
        // shape invites.
        //
        // OpenType Features was the same shape with its hard half already
        // written. The card budgeted for enumerating the current face's tags
        // "which is the part that needs `QRawFont`/HarfBuzz" — but
        // `Text::featuresOffered()` has always answered it, by sample-rendering
        // each feature on and off and reporting the ones the face draws
        // differently, and Format ▸ OpenType Features has always driven it. So
        // the repair is §11.3's `tree` over the two calls that menu uses, and
        // it touched no model: the tree is refilled from `refresh()` because
        // what is on offer belongs to the face under the caret and the face
        // changes as the caret moves.
        //
        // **No Break left on JAN-972**, and JAN-824 was right that it was a
        // different size: there was no `noBreak` on `CharFormat` and
        // `TextLayout` had no notion of a run that refuses to break, so it was a
        // model-and-layout feature and not a control to add — the JAN-970 shape.
        // `CharFormat::noBreak` now glues the words and spaces of a run
        // together in the break units, and a run too wide for any line is
        // broken at its ordinary break points rather than overhung, which is
        // the one decision the card carried; `tst_text` measures both.
        {QStringLiteral("character"), {}},
        // Paragraph: **no absences left**. All five of §11.3's labels this
        // census opened against are reached, and the five were not one repair
        // repeated five times — they are five different shapes, which is the
        // thing worth carrying out of this panel.
        //
        // **Page Break Before left this list on JAN-969**, and it was the one
        // of the five that needed a decision before it needed code. What the
        // application had was a page break *character*: `Text::pageBreak()` is
        // U+001D, the Insert menu writes it into the story and `TextLayout`
        // breaks on it. That is not what §11.3 asks for — a character sits
        // between two paragraphs and moves when the text around it is edited,
        // and it cannot travel in a text style, which is the whole point of a
        // paragraph property. So the field was added rather than the entry
        // retired: `ParaFormat::pageBreakBefore`, honoured by `TextLayout`,
        // round-tripped by `TextFormat`, carried into text styles like every
        // other member of `PARA_FIELDS`, and exported by `Epub.cpp` as
        // `page-break-before: always`.
        //
        // The cost that card weighed — two mechanisms that can disagree about
        // where a page starts — is not one the file format or the layout has to
        // adjudicate, because neither mechanism can say *don't* break. Both ask
        // for the same thing, the layout raises both as the same pending break,
        // and a paragraph carrying the character and the property breaks once.
        // The check box drives the property and never the character: a panel
        // control that writes into the story is the shape JAN-632's census was
        // built to find, and that is the repair JAN-825 declined to take blind.
        //
        // **Hyphenation Zone left this list on JAN-970**, last of the five and
        // the opposite shape from the three before it: those reached features
        // the application already had — two of them with no way in and one of
        // them actively losing the value — and this one had nothing behind it
        // anywhere. `ParaFormat` carried `hyphenMinWord`, `hyphenMinPrefix`,
        // `hyphenMinSuffix` and `hyphenMaxConsecutive`, and not one of them was
        // a zone. So the widget was the last part of the repair rather than the
        // whole of it: `ParaFormat::hyphenZone` and `ResolvedPara::hyphenZone`
        // are new, `TextLayout`'s break decision now consults the zone before it
        // takes a hyphen, and the Hyphenation dialog gained the matching box
        // over the same 0…999 points so the two surfaces cannot clamp each
        // other. The part a census cannot prove is in `tst_text`, which measures
        // a real paragraph hyphenating either side of the zone.
        //
        // **Baseline Grid and Max Consecutive Hyphens left this list on
        // JAN-825**, in the same card's second tranche. Both were built and
        // working and reachable only from somewhere else —
        // `TextDialogs::baselineGrid()` from the Format menu, and "Hyphens in a
        // row, at most" from the Hyphenation dialog, honoured by `TextLayout`.
        // So neither repair touched the model or the layout: the panel now has
        // §11.3's button, which emits and lets the window call the same dialog
        // the menu item calls, and §11.3's spin box, which writes the
        // `hyphenMaxConsecutive` the dialog already wrote. The one judgement in
        // them is the spin box's range — 0…10, matching the dialog that has
        // always offered 10, rather than §11.3's "0 … 9", because a panel box
        // capped at 9 would silently clamp a paragraph the application can
        // already hold.
        //
        // **Justification was the fifth, and left this list on JAN-825** — the
        // one repair of the five that could not wait, because the panel did not
        // merely lack the control, it *discarded* the value. `refresh()` mapped
        // `Justify` and `JustifyAll` onto the one Justify button, so a
        // force-justified paragraph read from a file showed as plain justified
        // with nothing to say otherwise, and the next click on the button it
        // already showed as checked wrote the weaker value back. The Format
        // menu's Justify item and the context row's Align cycle lost it two
        // further ways. §11.3's drop is now built, carrying the four justified
        // members of `Align` — `JustifyLastCentre` and `JustifyLastRight` were
        // added to complete the set the specification's Values cell names, so
        // the control reaches a model that can hold all four of its values
        // rather than two of them.
        // JAN-825, JAN-969, JAN-970.
        {QStringLiteral("paragraph"), {}},
    };

    // What `PanelCensus` relies on to tell a compound's parts from a control of
    // its own: a part is the label, a colon and the part's name, so no label
    // may contain a colon itself. Asserted rather than assumed, because it is
    // the specification that would break it and not this code.
    for (const UiSpec::Panel &panel : UiSpec::panels()) {
        for (const UiSpec::Control &c : panel.controls) {
            QVERIFY2(!c.label.contains(QLatin1Char(':')),
                     qPrintable(QStringLiteral("%1 ▸ %2").arg(panel.id, c.label)));
        }
    }

    int claimed = 0;
    int specified = 0;
    QStringList walkedIds;
    for (const auto &panel : walked) {
        walkedIds.append(panel.first);
        QCOMPARE(PanelCensus::unclaimedLabels(&w, panel.first), panel.second);
        const QPair<int, int> count = PanelCensus::claimed(&w, panel.first);
        claimed += count.first;
        specified += count.second;
    }

    // Everything else: wholly unwalked, and said so rather than counted as
    // 211 inert controls, which would be a different and untrue claim.
    QStringList started;
    int remaining = 0;
    for (const UiSpec::Panel &panel : UiSpec::panels()) {
        if (walkedIds.contains(panel.id))
            continue;
        const QPair<int, int> count = PanelCensus::claimed(&w, panel.id);
        remaining += count.second;
        if (count.first != 0) {
            started.append(QStringLiteral("%1 (%2 of %3)")
                               .arg(panel.id)
                               .arg(count.first)
                               .arg(count.second));
        }
    }
    QVERIFY2(started.isEmpty(),
             qPrintable(QStringLiteral("part-walked, so neither list is true of them: %1")
                            .arg(started.join(QStringLiteral("; ")))));

    // Not every claim is the same strength, and collapsing them into the one
    // number below is how a census starts flattering itself. `wire()` is
    // checked by Qt and needs no counting; the two that rest on a written
    // reason are counted here so they cannot quietly become the easy way out.
    // At widget grain, because that is the grain they are made at.
    int readClaims = 0;
    int showsClaims = 0;
    for (const QWidget *widget : w.findChildren<QWidget *>()) {
        if (!PanelCensus::readReason(widget).isEmpty())
            ++readClaims;
        if (!PanelCensus::showsReason(widget).isEmpty())
            ++showsClaims;
    }
    // Images ▸ Pictures, Transform ▸ Position and Size ▸ Lock Aspect,
    // Align ▸ Spacing, Align ▸ Relative To.
    //
    // Four widgets but three *controls*: the Lock Aspect is a part of the
    // Position and Size compound and not a control of its own, so it does not
    // appear in the per-control arithmetic below. The two grains disagreeing
    // here is correct rather than a slip, and this case asserts the widget
    // grain because that is the grain a claim is made at.
    QCOMPARE(readClaims, 4);
    // How-To ▸ Topic, Colour ▸ Out of Gamut, Schemes ▸ Current Scheme and Text
    // Styles ▸ Current Format — every control §11.3 types `label` that the
    // census has reached, and so far nothing else. A `claimShows` on anything a
    // person can press would move this number and fail here, which is the point
    // of pinning it.
    // Templates ▸ Preview made it five (JAN-1018).
    QCOMPARE(showsClaims, 5);

    // The headline, which has to be edited by hand as each panel lands — that
    // is the point of writing it down. **All 22 panels are walked**: 212 of 212
    // specified controls reached and **212 claimed: every one of them**. A
    // label reappearing in `walked` above is the next card.
    //
    // **None** is built and not driven any more. There were two of that kind:
    // Colour's Model, connected by JAN-805 and the worse of the pair for being
    // read as well as built, and Images' Filter, connected by JAN-658. The
    // **two that were not built at all** are both built now: Character's No
    // Break on JAN-972 and Assets' Browse on JAN-797. Paragraph came off this
    // list entirely on JAN-970, all twenty-two of its controls reached, Fonts
    // on JAN-822, all nine of its, Text Styles on JAN-823, all twelve — six in
    // that one card, which was the largest single gap the census found — and
    // Character on JAN-972, all sixteen, when its No Break was built.
    //
    // That none of what is left is built-and-inert is the census's finding, and it is not the one
    // JAN-617 expected. Its thesis was that the suite proves the behaviour
    // *behind* a control and never proves the control reaches it — which is
    // exactly what the context-row half found, 79 inert controls of that shape.
    // The panels fail the other way round: the wiring that exists is almost all
    // sound, and what is missing is the widgets. Different repair, different
    // kind of card.
    //
    // Sharper still, and the reason the last panels' cards were worth reading:
    // the census found four controls that had everything *except* the control
    // — Character's Highlight, painted, inked, swapped and saved, and its
    // OpenType Features, applied to the font and round-tripping, beside
    // Paragraph's Baseline Grid and Max Consecutive Hyphens. Finished features
    // with no way in from their own panel. **All four have been repaired**, the
    // Paragraph pair on JAN-825 and the Character pair on JAN-824, and none of
    // the four cost a model change: the thing that already worked was called
    // rather than copied. Text Styles' Clear Formatting and Reapply Style are
    // two more of exactly that shape, repaired the same way on JAN-823 — which
    // makes six, and makes this the commonest shape the census has found.
    //
    // It was four until JAN-825's second tranche, which took two of them —
    // Paragraph's Baseline Grid and Max Consecutive Hyphens — by giving each
    // the one widget it lacked. Both repairs are worth keeping in mind as the
    // cheap shape: no model change, no layout change, and the dialog that
    // already worked is called rather than copied.
    //
    // **Paragraph's Hyphenation Zone, on JAN-970, was the expensive shape.** It
    // is worth naming beside the cheap two because from here all three look
    // identical — a control missing from §11.3 — and they are not. Nothing was
    // behind this one: `ParaFormat::hyphenZone`, `TextLayout`'s break decision
    // and the dialog's matching box were all written for it, so the widget was
    // the last part of the repair rather than the whole. A census can see which
    // controls are absent; it cannot see which of them is an afternoon's work
    // and which is a feature, so when a card says a control "has nothing behind
    // it", that is the distinction being drawn. Character's No Break was the
    // other one on the list of that shape, and JAN-972 built it the same way:
    // `CharFormat::noBreak`, a change to `TextLayout`'s break units, and the
    // check box last.
    //
    // Paragraph's Justification was the fifth of those and was worse than the
    // other four, because it was the only control on the board whose absence
    // *lost* work rather than withholding it: `Align::JustifyAll` was honoured
    // by the layout and round-tripped by the file format, and
    // `ParagraphPanel::refresh()` showed it on the plain Justify button, so a
    // force-justified paragraph was indistinguishable from a justified one and
    // the next click wrote the weaker value back. An absent control that
    // silently downgrades the document is a different severity from an absent
    // control, which is why JAN-825 repaired it first and why `claimed` moved
    // 193 to 194 without `specified` moving at all.
    //
    // Two earlier readings of this paragraph were wrong and are corrected here.
    // At 173 of 211 it said "three are defects of their own" while naming two,
    // and "nine are simply not built" while listing ten — so the ratio was
    // published as three to one when the count beneath it was five to one. The
    // conclusion held either way, which is exactly why a wrong number can sit
    // under a right sentence for two runs without anybody noticing.
    //
    // 58 of 208 until JAN-683, which added §11.3's Story panel and its three
    // controls. Growth of the specified total is the one kind that is not a
    // regression, and it has to be named or the next reader reads 208 becoming
    // 211 as three controls appearing from nowhere. 211 became 212 on JAN-745,
    // which added the Colour panel's Spectrum — the rainbow block WEBcreator
    // had and this application did not — and claimed it in the same breath, so
    // both totals moved by one and the unclaimed were the same twenty. JAN-805
    // then moved `claimed` alone, 192 to 193: a repair takes one off the
    // unclaimed without touching what the specification asks for. JAN-825 moved
    // it the same way again, 193 to 194, for Paragraph's Justification, and
    // then 194 to 196 for its Baseline Grid and Max Consecutive Hyphens.
    // JAN-969 moved it 196 to 197 for Paragraph's Page Break Before — the first
    // of these repairs to need a new field rather than a new widget, so it is
    // also the first where `claimed` moving is a change to the model and not
    // only to the panel. JAN-970 took it 197 to 198 for Paragraph's Hyphenation
    // Zone, which needed a new field *and* a change to the layout, and finished
    // the panel. JAN-824 took it 198 to 200 — **two in one card**, Character's
    // Highlight and its OpenType Features, and the first time this number had
    // moved by two for one card. Both were the JAN-825 shape and neither
    // touched the model or the layout, so the +2 is two widgets and nothing
    // else. JAN-822 then took it 200 to 203 — **three**, and the first card to
    // close a whole panel's gap rather than take the last of a run: the Fonts
    // panel's Preview Text, Preview Size and Substitutions. None of the three
    // needed a new field either, because `FontCatalogue::substitutions()` and
    // `Publication::replaceFont()` were already there and already called from
    // the open path. JAN-823 then took it 203 to 209 — **six in one card**, the
    // largest move this number has made and the only one so far that needed a
    // *window* that was not there: two of Text Styles' six open §14.19 and
    // §14.19 did not exist. JAN-658 took it 209 to 210 for Images' Filter,
    // the census's first finding and the last of the built-but-inert kind: one
    // connection and no widget, the cheapest repair on the list. JAN-972 took
    // it 210 to 211 for Character's No Break — a new field and a layout
    // change, the JAN-970 shape again — and finished the Character panel.
    // JAN-797 took it 211 to 212 for Assets' Browse, which was the other way
    // round from Filter — a widget with nothing at all to connect it to until
    // `Asset::Packs` learnt to keep a root somebody chose — and with it every
    // control the specification names is claimed.
    //
    // `specified` and not `claimed` is what the 211 is reconciled against,
    // because the moment the census found something those two stopped being
    // the same number. Reconciling the claims would have let an inert control
    // go missing from the arithmetic instead of showing up in it. `remaining`
    // is 0 now rather than gone: a panel added to the specification and not to
    // `walked` lands there and fails the total, which is how the next Story
    // panel announces itself instead of quietly diluting the count.
    // JAN-1018 took it 212 to 217 with the Templates panel, a panel counted
    // for the first time and every one of its five claimed. JAN-1027 took it
    // 217 to 218 for Swatches' Target, the Colour panel's Fill / Line / Text
    // switch given to Swatches too, over the same shared target. JAN-1108
    // took it 218 to 220 for the Layers panel's Flatten Layers and Flatten All.
    // JAN-1097 took it 220 to 222 for Assets ▸ Online's Source and Commercial
    // Use Only.
    QCOMPARE(claimed, 222);
    QCOMPARE(specified, 222);
    QCOMPARE(specified + remaining, 222);
}

// §10: what a panel asks for and what it gets
class StudioPanelWidthRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void noStudioPanelAsksForMoreWidthThanTheStudioHas();
    void noStudioLabelLosesItsTailWithoutSayingSo();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(StudioPanelWidthRow, "shell-studio/StudioPanelWidthRow", 230, 2);

void StudioPanelWidthRow::noStudioPanelAsksForMoreWidthThanTheStudioHas()
{
    // JAN-450, the half the stylesheet cannot reach. The chromeless sweep
    // landed and Jan's own window came back with the chevron on every combo
    // and the arrows on every spinner sliced down the middle at the panel's
    // right edge — the Character panel's Font, Size, Tracking and Kerning all
    // ending in half a glyph.
    //
    // That is not a paint fault. A Studio panel is a QScrollArea with
    // `setWidgetResizable(true)`, so its page is laid out at *no less than*
    // the page's own minimum width. A page that asks for more than §11.1's
    // 272px Studio is therefore drawn past the viewport and clipped, with a
    // horizontal scroll bar underneath that nobody reads as "there is more of
    // this field to the right".
    //
    // There are two ways a page comes to ask for too much, and both are a
    // *floor* set by one control rather than anything visible in the sheet:
    // a QComboBox's minimum size hint carries the width of its longest item,
    // so a box filled at run time with every font family on the machine sets
    // the floor for every row beside it (fixed by name on the fontbox); and a
    // QAbstractSpinBox ships `QSizePolicy::Minimum`, which means "my size hint
    // is my minimum", so a row of two spinners cannot give a pixel back. The
    // second one is what clipped the Character panel.
    //
    // So this measures the page rather than either culprit, on every tab of
    // every group, and names the widest thing it finds — which is the only
    // part a fix needs to know.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QList<QDockWidget *> studio;
    for (QDockWidget *d : w.findChildren<QDockWidget *>()) {
        if (d->objectName().startsWith(QLatin1String("studio:")))
            studio.append(d);
    }
    QVERIFY(!studio.isEmpty());

    const int studioWidth = Tokens::px(QStringLiteral("region-studio"), 272);
    QList<int> widths;
    for (int i = 0; i < studio.size(); ++i)
        widths.append(studioWidth);
    w.resizeDocks(studio, widths, Qt::Horizontal);
    QApplication::processEvents();

    // The widest thing in a page, named, so a failure says what to fix rather
    // than only that something is too wide.
    const auto name = [](QWidget *widget) {
        return QStringLiteral("%1 %2")
            .arg(QString::fromLatin1(widget->metaObject()->className()),
                 widget->objectName().isEmpty() ? QStringLiteral("(unnamed)")
                                                : widget->objectName());
    };
    const auto widest = [&name](QWidget *page) {
        QWidget *worst = nullptr;
        int worstWidth = 0;
        for (QWidget *child : page->findChildren<QWidget *>()) {
            const int asks = child->minimumSizeHint().width();
            if (asks > worstWidth) {
                worstWidth = asks;
                worst = child;
            }
        }
        if (!worst)
            return QStringLiteral("nothing in particular");
        QStringList inside;
        for (QWidget *child : worst->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
            inside.append(QStringLiteral("%1 %2px").arg(name(child)).arg(
                child->minimumSizeHint().width()));
        return QStringLiteral("%1 asks %2px [%3]")
            .arg(name(worst))
            .arg(worstWidth)
            .arg(inside.join(QStringLiteral(" + ")));
    };

    // Two pages used to be named here with an allowance, because neither was
    // a size policy away from fitting: both were over on the width of their
    // own *words*. Preflight put all four of its action buttons across one
    // row, which is 304px of label in a 256px panel; the Paragraph panel's
    // "Keep the space above at a frame or column start" is 298px of words on
    // its own, and a QCheckBox clips its label rather than shortening it.
    // Both predate the chromeless sweep — the panel inset went from 6px to
    // 8px a side, so they asked 316px and 310px of the same 256px viewport
    // before it. They were fixed in their own panels rather than here, by
    // pairing the buttons two by two and by giving the sentence-long check
    // boxes a label that wraps, so the allowance is gone and every page is
    // held to its own viewport (JAN-463).

    QStringList tooWide;
    for (QDockWidget *d : studio) {
        QTabWidget *tabs = groupTabs(d);
        QVERIFY(tabs);
        for (int i = 0; i < tabs->count(); ++i) {
            auto *scroll = qobject_cast<QScrollArea *>(tabs->widget(i));
            QVERIFY2(scroll, qPrintable(QStringLiteral("%1 tab %2 is not scrolled")
                                            .arg(d->objectName(), tabs->tabText(i))));
            QWidget *page = scroll->widget();
            QVERIFY(page);

            // A tab that has never been current has never been given the
            // group's geometry, so its viewport is still the default 86px and
            // measuring against that says nothing. Show it first.
            tabs->setCurrentIndex(i);
            QApplication::processEvents();

            // The budget is the viewport's own width: the vertical scroll bar
            // is reserved space a long panel genuinely needs, and the frame is
            // already gone (NoFrame). What is left is what a row may use.
            const int budget = scroll->viewport()->width();
            const int asks = page->minimumSizeHint().width();
            if (asks > budget) {
                tooWide.append(QStringLiteral("%1 ▸ %2 asks %3px of a %4px viewport — %5")
                                   .arg(d->objectName(), tabs->tabText(i))
                                   .arg(asks)
                                   .arg(budget)
                                   .arg(widest(page)));
            }
        }
    }

    QVERIFY2(tooWide.isEmpty(),
             qPrintable(QStringLiteral("the Studio is %1px wide and these panels want more, "
                                       "so their right-hand controls are clipped:\n  %2")
                            .arg(studioWidth)
                            .arg(tooWide.join(QStringLiteral("\n  ")))));
}

void StudioPanelWidthRow::noStudioLabelLosesItsTailWithoutSayingSo()
{
    // JAN-464, and the one Studio overflow the test above cannot see.
    //
    // `noStudioPanelAsksForMoreWidthThanTheStudioHas` measures what a page
    // *asks* for, which catches every control that insists on more width than
    // the Studio has. A label that has been capped below its text asks for the
    // cap, so the page measures as fitting — and QLabel answers the shortfall
    // by painting as much as there is room for and stopping mid-glyph. No
    // ellipsis, no wrap, no scroll bar: the Paragraph panel's "Widow/orphan"
    // row simply read "Widow/orpha", which looks like a field with that name
    // rather than like something clipped. `TextPanel::row` caps every label at
    // 76px so the controls line up, so the Studio is where this happens.
    //
    // Two things, then. A sweep of every label on every page at the width the
    // Studio really gives it, which names anything that would be cut off. And
    // then the label Jan reported, driven at a width its words do not fit —
    // which cannot be left to the theme's font to arrange, or the case says
    // nothing at all on a machine where 76px happens to hold the word.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QList<QDockWidget *> studio;
    for (QDockWidget *d : w.findChildren<QDockWidget *>()) {
        if (d->objectName().startsWith(QLatin1String("studio:")))
            studio.append(d);
    }
    QVERIFY(!studio.isEmpty());

    const int studioWidth = Tokens::px(QStringLiteral("region-studio"), 272);
    QList<int> widths;
    for (int i = 0; i < studio.size(); ++i)
        widths.append(studioWidth);
    w.resizeDocks(studio, widths, Qt::Horizontal);
    QApplication::processEvents();

    // Every label in the Studio, at the width the layout gives it. The ones
    // that are over are reported either way: a label that elides is honest,
    // but a label whose words do not fit the column is also a wording
    // question, and that one is Jan's rather than this test's (JAN-464).
    QStringList clipped;
    QStringList over;
    for (QDockWidget *d : studio) {
        QTabWidget *tabs = groupTabs(d);
        QVERIFY(tabs);
        for (int i = 0; i < tabs->count(); ++i) {
            auto *scroll = qobject_cast<QScrollArea *>(tabs->widget(i));
            QVERIFY(scroll);
            QWidget *page = scroll->widget();
            QVERIFY(page);

            // A tab that has never been current has never been given the
            // group's geometry, so its labels are still at their default width
            // and measuring them says nothing. Show it first.
            tabs->setCurrentIndex(i);
            QApplication::processEvents();

            for (QLabel *label : page->findChildren<QLabel *>()) {
                // A label that wraps has somewhere for the rest of the words
                // to go, and an empty one has no words to lose. A rich-text
                // one is not measurable from here at all — `text()` is the
                // markup, which is wider than what gets drawn — and the
                // Studio's are the How To steps and the Preflight headings,
                // both of which wrap or have a whole row to themselves.
                const Qt::TextFormat format = label->textFormat();
                const bool rich = format == Qt::RichText
                    || (format == Qt::AutoText && Qt::mightBeRichText(label->text()));
                if (label->text().isEmpty() || label->wordWrap() || rich)
                    continue;

                // A label the panel keeps hidden until it has something to say
                // — the Colour panel's out-of-gamut warning is the one here —
                // is outside its layout, so the width it is sitting at is
                // whatever it last had rather than what it will be given. Show
                // it for the measurement and put it back: hidden or not, the
                // question is whether the words fit the panel when it appears.
                const bool wasHidden = label->isHidden();
                if (wasHidden) {
                    label->show();
                    QApplication::processEvents();
                }
                const int room = label->contentsRect().width();
                const int words = label->fontMetrics().horizontalAdvance(label->text());
                const QString tip = label->toolTip();
                const QString shown = [label] {
                    auto *e = dynamic_cast<ElidingLabel *>(label);
                    return e ? e->displayedText() : label->text();
                }();
                if (wasHidden) {
                    label->hide();
                    QApplication::processEvents();
                }
                if (words <= room)
                    continue;

                const QString where = QStringLiteral("%1 ▸ %2 ▸ \"%3\" wants %4px of %5px")
                                          .arg(d->objectName(), tabs->tabText(i), label->text())
                                          .arg(words)
                                          .arg(room);
                // Everything below is the reading taken at the shown width;
                // `label` may be hidden again by now.
                if (!dynamic_cast<ElidingLabel *>(label)) {
                    clipped.append(where + QStringLiteral(" and is a plain QLabel, so it clips"));
                } else if (shown == label->text()) {
                    clipped.append(where + QStringLiteral(" and did not elide"));
                } else if (tip != label->text()) {
                    clipped.append(where + QStringLiteral(" and elides without a tooltip, so the "
                                                          "whole label is unreachable"));
                } else {
                    over.append(where + QStringLiteral(", elided to \"%1\"").arg(shown));
                }
            }
        }
    }

    if (!over.isEmpty()) {
        qInfo().noquote() << QStringLiteral("these Studio labels are wider than their column and "
                                            "elide:\n  %1").arg(over.join(QStringLiteral("\n  ")));
    }
    QVERIFY2(clipped.isEmpty(),
             qPrintable(QStringLiteral("these Studio labels lose their tail with nothing on "
                                       "screen to say so:\n  %1")
                            .arg(clipped.join(QStringLiteral("\n  ")))));

    // And the label Jan reported, driven at a width its words do not fit
    // whatever the theme's font turns out to be. This part resizes the label
    // out from under its layout, so it comes last: everything above wants the
    // geometry the Studio really gives.
    ElidingLabel *widow = nullptr;
    for (QLabel *label : w.findChildren<QLabel *>()) {
        if (label->text() == QStringLiteral("Widow/orphan"))
            widow = dynamic_cast<ElidingLabel *>(label);
    }
    QVERIFY2(widow, "the Paragraph panel's Widow/orphan row has no eliding label");

    // On screen, on its own tab. The sweep above left each group showing its
    // last tab, and a hidden widget is only *posted* its resize event — it
    // arrives when it is next shown — so a label driven while its tab is away
    // would be measured at its new width but have missed the event that
    // refreshes the tooltip. That is not the state Jan sees the row in.
    for (QDockWidget *d : studio) {
        QTabWidget *tabs = groupTabs(d);
        for (int i = 0; tabs && i < tabs->count(); ++i) {
            if (tabs->widget(i)->isAncestorOf(widow))
                tabs->setCurrentIndex(i);
        }
    }
    QApplication::processEvents();
    QVERIFY2(widow->isVisible(), "the Widow/orphan row is not on screen to be measured");

    const int whole = widow->fontMetrics().horizontalAdvance(widow->text());
    const int tall = qMax(1, widow->height());
    // The row pins the column at both ends, and `resize` honours both, so the
    // pins come out first: the width is what is being driven here.
    widow->setMinimumWidth(0);
    widow->setMaximumWidth(QWIDGETSIZE_MAX);

    widow->resize(whole / 2, tall);
    QVERIFY2(widow->isElided(), "half the width of the words is not enough to elide at");
    QVERIFY2(widow->displayedText().endsWith(QStringLiteral("…")),
             qPrintable(QStringLiteral("elided to '%1', which does not end in an ellipsis")
                            .arg(widow->displayedText())));
    QVERIFY2(widow->fontMetrics().horizontalAdvance(widow->displayedText())
                 <= widow->contentsRect().width(),
             "what it elided to still does not fit");
    // and the whole label is still reachable rather than only hinted at.
    QCOMPARE(widow->toolTip(), widow->text());

    // Given room it is a QLabel again: the whole text, and no tooltip to
    // repeat what is already on screen.
    widow->resize(whole + 20, tall);
    QVERIFY(!widow->isElided());
    QCOMPARE(widow->displayedText(), widow->text());
    QVERIFY(widow->toolTip().isEmpty());
}

// §10: a Studio group's edge, its float, and the separator that resizes it
class StudioGroupRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aStudioGroupHasAnEdgeAndAnInWindowFloat();
    void theTearOffIsGoneAndAButtonMovesABlockToTheOtherColumn();
    void aStudioGroupIsTitledWithOneWord();
    void theTabsStandDownTheOuterEdgeOfEachGroup();
    void aGroupTooShortForItsTabsIsGivenRoomByItsNeighbour();
    void aSectionIsResizedByItsSeparatorAndHasNoChevron();
    void theBannerSitsOverTheLeftTabBarWithoutWideningIt();
    void theBannerFillsItsColumnEdgeToEdge();
    void aClickFoldsTheBannerToOneLineOfTheAppNameAndBack();
    void theFoldedBannerIsRememberedAcrossARestart();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(StudioGroupRow, "shell-studio/StudioGroupRow", 240, 10);

void StudioGroupRow::aStudioGroupHasAnEdgeAndAnInWindowFloat()
{
    // JAN-333, carrying JAN-269 and JAN-270 across from GRAPHICartist. Three
    // separate faults Jan reported on the installed build, and each one of
    // them had the same shape: the behaviour was in the *other* application.
    //
    // **The last assertion here is the one that matters, and it is also the
    // only one of the three this executable can honestly make.** The float
    // test on the GRAPHICartist side passed for months under
    // QT_QPA_PLATFORM=offscreen, which is exactly where the fault cannot be
    // seen: there is no compositor to refuse a window position, so a toplevel
    // float "worked" in the test and had never once worked on Jan's desktop.
    // So this does not try to prove a drag moves anything — it proves the
    // thing offscreen *can* prove, which is that no float is a top-level
    // window in the first place. If none of them is a window, there is nothing
    // for a compositor to place, and that is the whole of the JAN-269 fix.
    // The drag itself is checked by hand on the real session; see the issue.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QCOMPARE(w.studioDocks().size(), UiSpec::dockGroups().size());

    for (StudioDock *group : w.studioDocks()) {
        const QString where = group->groupName();
        QDockWidget *dock = group->dockWidget();

        // --- no stock floating, anywhere. That flag is the fault (JAN-269).
        QVERIFY2(!dock->features().testFlag(QDockWidget::DockWidgetFloatable),
                 qPrintable(where));
        QVERIFY2(!dock->isFloating(), qPrintable(where));

        // --- the edge (JAN-270): a wrapper inside the dock with room for a
        // border, because Qt reserves none for one on a QDockWidget itself.
        // `--region-seam` and no longer `--hairline`: JAN-461 is Jan rejecting
        // the hairline for the fourth time, and the room reserved here has to
        // be the width `#dockGroup` actually paints or the band is clipped by
        // the first child — which is the whole reason this wrapper exists.
        QWidget *body = dock->widget();
        QVERIFY2(body, qPrintable(where));
        QCOMPARE(body->objectName(), QStringLiteral("dockGroup"));
        QVERIFY2(body->layout(), qPrintable(where));
        const int edge = Tokens::px(QStringLiteral("region-seam"), 4);
        QCOMPARE(body->layout()->contentsMargins(), QMargins(edge, edge, edge, edge));

        // --- the float: in the window, over the canvas area, and back again
        // with the same body widget. The same widget and not a rebuilt one is
        // what keeps a floating Colour panel connected to the selection.
        QTabWidget *wasTabs = groupTabs(dock);
        QVERIFY2(wasTabs, qPrintable(where));
        group->floatButton()->click();
        QApplication::processEvents();

        FloatingPanel *floater = group->floatingPanel();
        QVERIFY2(floater, qPrintable(where));
        QVERIFY2(!floater->isWindow(), qPrintable(where));
        QVERIFY2(floater->parentWidget() == w.canvasArea(), qPrintable(where));
        QVERIFY2(floater->body() == body, qPrintable(where));
        QVERIFY2(floater->isAncestorOf(wasTabs), qPrintable(where));
        QVERIFY2(!dock->isVisible(), qPrintable(where));
        // Clamped inside the host: a float parked outside the canvas area is a
        // panel you cannot pick up again.
        const QRect host = w.canvasArea()->rect();
        QVERIFY2(floater->geometry().left() >= host.left(), qPrintable(where));
        QVERIFY2(floater->geometry().top() >= host.top(), qPrintable(where));

        floater->dockButton()->click();
        QApplication::processEvents();
        QVERIFY2(!group->isFloating(), qPrintable(where));
        QVERIFY2(dock->widget() == body, qPrintable(where));
        QVERIFY2(groupTabs(dock) == wasTabs, qPrintable(where));
        QVERIFY2(dock->isVisible(), qPrintable(where));
    }

    // Not one toplevel came out of any of that — which is the assertion the
    // GRAPHICartist checklist should have been making all along.
    for (QWidget *top : QApplication::topLevelWidgets())
        QVERIFY2(!qobject_cast<FloatingPanel *>(top), qPrintable(top->objectName()));
}

void StudioGroupRow::theTearOffIsGoneAndAButtonMovesABlockToTheOtherColumn()
{
    // JAN-504, and it is one case because the two halves are one decision.
    // Jan, closing JAN-361: *"I am fed up with this. Forget it and stop the
    // 'tear off' feature... just leave it at the 'float' icon and implenent
    // the \< icon to move the block to the left tab"*.
    //
    // The tear-off is `QDockWidget::DockWidgetMovable`. Three runs tried to
    // make the window it produced land somewhere his compositor would accept,
    // and the honest answer turned out to be that a Wayland client cannot
    // choose — so the feature goes, and the `<` button below is the supported
    // way to move a block instead. What this case can prove under
    // `offscreen` is exactly the right thing for once: the flag's absence and
    // the button's effect are both facts about this process, not about a
    // compositor.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(!w.studioDocks().isEmpty());

    for (StudioDock *group : w.studioDocks()) {
        const QString where = group->groupName();
        QDockWidget *dock = group->dockWidget();

        // --- the tear-off, gone. Not "no drag happened" — the *feature*, which
        // is the only thing that makes the title bar draggable at all, and
        // which Qt also gates the ghost outline and the double-click-to-float
        // on. Asserted as the whole flag set and not just one bit: the two that
        // were already off (JAN-269's float, JAN-270's close) have to stay off,
        // and a later edit that reached for `setFeatures` would be the way they
        // came back.
        QVERIFY2(!dock->features().testFlag(QDockWidget::DockWidgetMovable),
                 qPrintable(where));
        QCOMPARE(dock->features(), QDockWidget::NoDockWidgetFeatures);

        // --- the left column is still *allowed*, which is what makes `<`
        // nothing more than a button: no new docking support was needed.
        QVERIFY2(dock->allowedAreas().testFlag(Qt::LeftDockWidgetArea), qPrintable(where));
        // The side §11.1 gives this group, and not `Right` written out. That
        // was the same thing until JAN-509, which adds a fourth group that
        // *starts* on the left — so a hardcoded `Right` here was a stale
        // premise rather than a finding, and it failed on the one group whose
        // whole point is being where Jan kept saying the left tab was not.
        //
        // Bound once and reused below, because "the drag did nothing" is three
        // assertions about the same thing: wherever this group began, it is
        // still there afterwards.
        const auto side = Qt::DockWidgetArea(dock->property("studioSide").toInt());
        QCOMPARE(w.dockWidgetArea(dock), side);

        // --- and a drag on the bar does nothing at all. The press goes on the
        // bar's own background rather than on a button, because that is where a
        // tear-off used to start.
        //
        // The move is built by hand rather than with `QTest::mouseMove()`:
        // that helper sends a move with **no buttons held**, and a dock drag is
        // only ever started by a move that reports the left button still down.
        // A move with the state wrong cannot start a drag whatever the features
        // say, so a case using it would pass against the flag restored.
        QWidget *bar = group->titleBar();
        const QPoint grab(bar->width() / 2, bar->height() / 2);
        const QPoint to = grab + QPoint(-220, 40);
        QTest::mousePress(bar, Qt::LeftButton, Qt::NoModifier, grab);
        QMouseEvent drag(QEvent::MouseMove, QPointF(to), QPointF(bar->mapToGlobal(to)),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(bar, &drag);
        QApplication::processEvents();
        QVERIFY2(!dock->isFloating(), qPrintable(where));
        QCOMPARE(w.dockWidgetArea(dock), side);
        QTest::mouseRelease(bar, Qt::LeftButton, Qt::NoModifier, to);
        QApplication::processEvents();
        QVERIFY2(!dock->isFloating(), qPrintable(where));
        QCOMPARE(w.dockWidgetArea(dock), side);
        QVERIFY2(!dock->isWindow(), qPrintable(where));

        // --- nor does a double-click, which Qt answers with a float of its
        // own when Movable and Floatable are both on.
        QTest::mouseDClick(bar, Qt::LeftButton, Qt::NoModifier, grab);
        QApplication::processEvents();
        QVERIFY2(!dock->isFloating(), qPrintable(where));
        QVERIFY2(!dock->isWindow(), qPrintable(where));

        // --- the side button: the whole block, every tab of it, to the *other*
        // column. Written as "the other column" and not "the left one" since
        // JAN-509: group 4 starts on the left, so its button is the `>` and it
        // travels the other way. The journey is the same either way, and a
        // hardcoded Left asserted half of it and failed the half that was new.
        const auto other = side == Qt::LeftDockWidgetArea ? Qt::RightDockWidgetArea
                                                          : Qt::LeftDockWidgetArea;
        QToolButton *sideButton = group->sideButton();
        QVERIFY2(sideButton, qPrintable(where));
        QVERIFY2(bar->isAncestorOf(sideButton), qPrintable(where));
        const QString startTip = sideButton->toolTip();
        QTabWidget *wasTabs = groupTabs(dock);
        QVERIFY2(wasTabs, qPrintable(where));
        const QStringList wasPanels = group->panelNames();
        QVERIFY2(!wasPanels.isEmpty(), qPrintable(where));

        sideButton->click();
        QApplication::processEvents();
        QCOMPARE(w.dockWidgetArea(dock), other);
        QCOMPARE(group->side(), other);
        // The tabs went with it: the block moved, not a copy of its header.
        QVERIFY2(groupTabs(dock) == wasTabs, qPrintable(where));
        QCOMPARE(group->panelNames(), wasPanels);
        QVERIFY2(dock->isVisible(), qPrintable(where));
        QVERIFY2(!dock->isFloating(), qPrintable(where));
        // --- and the same button now reads `>`. A control that moved the
        // thing and went on claiming it would move it the same way is the
        // chevron's fault from JAN-270 wearing a different hat.
        QTRY_VERIFY2(sideButton->toolTip() != startTip,
                     qPrintable(QStringLiteral("%1: the side button still says \"%2\"")
                                    .arg(where, sideButton->toolTip())));

        // --- the side survives a saveState/restoreState round trip, which is
        // the mechanism a relaunch uses: View ▸ Workspace saves this blob and
        // the next run restores it. The docks are named `studio:<group>`, so
        // the arrangement is addressable in it — but *verified* rather than
        // assumed, because the whole card turns on the side being kept.
        const QByteArray moved = w.saveState();
        const QString movedTip = sideButton->toolTip();

        sideButton->click();
        QApplication::processEvents();
        QCOMPARE(w.dockWidgetArea(dock), side);
        QTRY_COMPARE(sideButton->toolTip(), startTip);

        QVERIFY2(w.restoreState(moved), qPrintable(where));
        QApplication::processEvents();
        QCOMPARE(w.dockWidgetArea(dock), other);
        // The glyph came back with it. `restoreState()` moves a dock without
        // going anywhere near `setSide()`, so this is the assertion that the
        // button follows the dock rather than its own last press.
        //
        // `QTRY_` and not `QCOMPARE`: the area above is layout *state* and is
        // true the instant the blob is read, while the glyph is driven off the
        // dock actually being moved across the window, which the layout does
        // when it next activates. The two are a layout pass apart and only one
        // of them is worth waiting for.
        QTRY_COMPARE(sideButton->toolTip(), movedTip);

        // Put it back for the group after this one, so each is measured from
        // the window's own starting arrangement — which for group 4 is the left
        // column, not the right.
        sideButton->click();
        QApplication::processEvents();
        QCOMPARE(w.dockWidgetArea(dock), side);
    }

    // Nothing in any of that became a desktop window — the JAN-269 assertion,
    // restated here because dropping Movable is also the last way a Studio
    // group could have reached Qt's own floating path.
    for (StudioDock *group : w.studioDocks())
        QVERIFY(!group->dockWidget()->isWindow());
}

void StudioGroupRow::aStudioGroupIsTitledWithOneWord()
{
    // JAN-1010, Jan: *"the names/titles of each section in the tabs is too
    // long and repetitive … the titles should be one word only that captures
    // what the contents/views have."* The header used to be JAN-453's list of
    // the panels — "Character · Paragraph +4" — which said again what the tabs
    // beside it say. It is §11.1's Title now: one word, never a list or a `+n`.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // --- the rule, pinned without a window.
    const QStringList doc{QStringLiteral("Pages"), QStringLiteral("Layers"),
                          QStringLiteral("Preflight")};
    QCOMPARE(StudioDock::titleFor(QStringLiteral("Document"), doc, doc),
             QStringLiteral("Document"));
    // Closing one of its own panels does not change what the group is.
    QCOMPARE(StudioDock::titleFor(QStringLiteral("Document"), doc, doc.mid(0, 2)),
             QStringLiteral("Document"));
    // A panel from another group makes it another group: named after its
    // first panel — one name, not a list of them.
    QCOMPARE(StudioDock::titleFor(QStringLiteral("Document"), doc,
                                  {QStringLiteral("Layers"), QStringLiteral("Colour")}),
             QStringLiteral("Layers"));
    QCOMPARE(StudioDock::titleFor(QStringLiteral("Document"), doc, {}),
             QStringLiteral("Empty"));

    // --- every real group: §11.1's word, on the bar and in Qt's dock menu.
    // In §11.1's order, which has Appearance at the top since JAN-1104.
    const QStringList expected{QStringLiteral("Appearance"), QStringLiteral("Document"),
                               QStringLiteral("Format"), QStringLiteral("Library")};
    QStringList seen;
    for (StudioDock *group : w.studioDocks()) {
        const QString where = group->groupName();
        QStringList specified;
        QString word;
        for (const UiSpec::DockGroup &g : UiSpec::dockGroups()) {
            if (g.group == where) {
                specified = g.tabs;
                word = g.title;
            }
        }
        QCOMPARE(group->panelNames(), specified);
        const QString shown = group->titleLabel()->text();
        const QString said = QStringLiteral("%1 reads \"%2\"").arg(where, shown);
        QCOMPARE(shown, word);
        QVERIFY2(!shown.isEmpty(), qPrintable(said));
        QVERIFY2(!shown.contains(QLatin1Char(' ')) && !shown.contains(QLatin1Char('+'))
                     && !shown.contains(QStringLiteral("·")),
                 qPrintable(said));
        // Not one of its own tabs' names either — that was the repetition.
        QVERIFY2(!specified.contains(shown), qPrintable(said));
        QCOMPARE(group->dockWidget()->windowTitle(), shown);
        // The group under the banner draws none of it (JAN-1003 c); the
        // word is still its name for the tooltip's group and Qt's menu.
        if (group->dockWidget()->widget()->findChild<PanelBanner *>())
            QVERIFY2(group->titleLabel()->isHidden(), qPrintable(said));
        else
            QVERIFY2(group->titleBar()->sizeHint().width() <= group->titleBar()->width(),
                     qPrintable(said));
        seen << shown;
    }
    QCOMPARE(seen, expected);

    // --- closing a panel leaves the word; floating carries it out and back.
    // Document by name: it is no longer the first group (JAN-1104).
    StudioDock *first = w.studioDock(QStringLiteral("Group 1"));
    QVERIFY(first);
    QAction *item = nullptr;
    QAction *studio = w.action(QStringLiteral("view.studio"));
    QVERIFY(studio && studio->menu());
    for (QAction *a : studio->menu()->actions()) {
        if (a->objectName() == QStringLiteral("studio-panel:preflight"))
            item = a;
    }
    QVERIFY(item);
    item->setChecked(false);
    Q_EMIT item->triggered(false);
    QApplication::processEvents();
    QVERIFY(!first->panelNames().contains(QStringLiteral("Preflight")));
    QCOMPARE(first->titleLabel()->text(), QStringLiteral("Document"));
    item->setChecked(true);
    Q_EMIT item->triggered(true);
    QApplication::processEvents();
    QVERIFY(first->panelNames().contains(QStringLiteral("Preflight")));

    first->floatButton()->click();
    QApplication::processEvents();
    FloatingPanel *floater = first->floatingPanel();
    QVERIFY(floater);
    QCOMPARE(floater->titleLabel()->text(), QStringLiteral("Document"));
    // Identity is still §11.1's number, on the float and its buttons.
    QCOMPARE(floater->panelName(), first->groupName());
    QCOMPARE(floater->dockButton()->objectName(),
             QStringLiteral("floatDock:%1").arg(first->groupName()));
    floater->dockButton()->click();
    QApplication::processEvents();
    QVERIFY(!first->isFloating());
    QCOMPARE(first->titleLabel()->text(), QStringLiteral("Document"));
}

void StudioGroupRow::theTabsStandDownTheOuterEdgeOfEachGroup()
{
    // JAN-1010, Jan: *"replace this scrolling list with a vertical row of tabs
    // with each view a label on its tab (bold label is selected tab)... like a
    // book with tabbed pages"* — PagePlus X9's edge tabs. The geometry and the
    // keys here; the colours and the bold, which are the stylesheet's, are
    // `tst_theme`'s `theStudioTabsAreBookTabsInEitherMode`, where `app.qss`
    // is loaded.
    MainWindow w;
    w.resize(1440, 1400);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    for (StudioDock *group : w.studioDocks()) {
        const QString where = group->groupName();
        StudioTabs *tabs = group->tabs();
        QVERIFY2(tabs, qPrintable(where));
        QTabBar *bar = tabs->tabBar();

        // --- down the outer edge: West in the left column, East in the right.
        const bool left = group->side() == Qt::LeftDockWidgetArea;
        QCOMPARE(tabs->tabPosition(), left ? QTabWidget::West : QTabWidget::East);
        QCOMPARE(bar->shape(), left ? QTabBar::RoundedWest : QTabBar::RoundedEast);
        const QPoint barAt = bar->mapTo(group->dockWidget(), QPoint(0, 0));
        const QPoint pageAt = tabs->currentWidget()->mapTo(group->dockWidget(), QPoint(0, 0));
        QVERIFY2(left ? barAt.x() < pageAt.x() : barAt.x() > pageAt.x(), qPrintable(where));

        // --- one tab per view, each its whole label in bold, in a column,
        // nothing elided. That they all stand whole at Jan's height is
        // measured in `tst_theme`, where the stylesheet sizes them.
        QCOMPARE(bar->count(), group->panelNames().size());
        QFont bold = bar->font();
        bold.setBold(true);
        const QFontMetrics fm(bold);
        for (int i = 0; i < bar->count(); ++i) {
            const QRect r = bar->tabRect(i);
            const QString said = QStringLiteral("%1 tab \"%2\" %3x%4")
                                     .arg(where, bar->tabText(i))
                                     .arg(r.width())
                                     .arg(r.height());
            QVERIFY2(r.height() > r.width(), qPrintable(said));
            // A word on each tab and no icon, as in the PagePlus picture.
            QVERIFY2(bar->tabIcon(i).isNull(), qPrintable(said));
            QVERIFY2(r.height() >= fm.horizontalAdvance(bar->tabText(i)), qPrintable(said));
            if (i > 0)
                QVERIFY2(r.top() > bar->tabRect(i - 1).top(), qPrintable(said));
        }
        QCOMPARE(bar->elideMode(), Qt::ElideNone);

        const int open = bar->currentIndex();

        // --- the keyboard walks the column.
        bar->setCurrentIndex(0);
        bar->setFocus();
        QTest::keyClick(bar, Qt::Key_Down);
        QCOMPARE(bar->currentIndex(), 1);
        QTest::keyClick(bar, Qt::Key_Up);
        QCOMPARE(bar->currentIndex(), 0);
        bar->setCurrentIndex(open);
    }

    // --- and `>` takes a group across with its tabs on the new outside edge.
    StudioDock *library = w.studioDocks().last();
    QCOMPARE(library->side(), Qt::LeftDockWidgetArea);
    library->sideButton()->click();
    QTRY_COMPARE(library->tabs()->tabPosition(), QTabWidget::East);
    library->sideButton()->click();
    QTRY_COMPARE(library->tabs()->tabPosition(), QTabWidget::West);
}

void StudioGroupRow::aGroupTooShortForItsTabsIsGivenRoomByItsNeighbour()
{
    // JAN-1010: a saved layout brings back heights chosen for the old
    // horizontal strip, and the column is first split before the window has
    // its size — either can leave a six-tab group shorter than its tabs while
    // the group above it has room to spare. `fitColumns()` moves that room.
    //
    // 1600 tall, not 1400, is JAN-1147: the column has to hold all three
    // groups' tabs at once, or there is not enough room to move. At 1400 the
    // squeeze below never took effect in any face, and the case passed in
    // Noto Sans only because the default split left Format and Appearance 26px
    // short against Document's 82 spare. DejaVu Sans, whose tabs run about 7%
    // longer (Format's six: 456px against 490), left them 92 short against 69,
    // and that is the face Windows' offscreen font database picks. So the case
    // failed there, and here too under a DejaVu-only fontconfig.
    MainWindow w;
    w.resize(1440, 1600);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    StudioDock *document = w.studioDock(QStringLiteral("Group 1"));
    StudioDock *format = w.studioDock(QStringLiteral("Group 2"));
    StudioDock *appearance = w.studioDock(QStringLiteral("Group 3"));
    QVERIFY(document && format && appearance);
    const auto short_ = [](StudioDock *g) {
        return g->tabs()->tabBar()->sizeHint().height() - g->tabs()->height();
    };

    // Document far taller than its three tabs, Format squeezed below its six.
    const int total = document->dockWidget()->height() + format->dockWidget()->height()
                      + appearance->dockWidget()->height();
    const int squeezed = format->dockWidget()->height() - format->tabs()->height()
                         + format->tabs()->tabBar()->sizeHint().height() / 2;
    w.resizeDocks({document->dockWidget(), format->dockWidget(), appearance->dockWidget()},
                  {total - squeezed - appearance->dockWidget()->height(), squeezed,
                   appearance->dockWidget()->height()},
                  Qt::Vertical);
    QTRY_VERIFY(short_(format) > 0);
    const int documentWas = document->dockWidget()->height();

    StudioDock::fitColumns(&w, w.studioDocks());
    QTRY_VERIFY2(short_(format) < 0, qPrintable(QStringLiteral("Format is still %1px short")
                                                   .arg(short_(format))));
    // The room came from the group that had it, and it kept its own tabs whole.
    QVERIFY(document->dockWidget()->height() < documentWas);
    QVERIFY2(short_(document) < 0, qPrintable(QStringLiteral("Document is now %1px short")
                                                 .arg(short_(document))));

    // And a column that already fits is left exactly as it is.
    const int formatNow = format->dockWidget()->height();
    const int documentNow = document->dockWidget()->height();
    StudioDock::fitColumns(&w, w.studioDocks());
    QApplication::processEvents();
    QCOMPARE(format->dockWidget()->height(), formatNow);
    QCOMPARE(document->dockWidget()->height(), documentNow);
}

void StudioGroupRow::aSectionIsResizedByItsSeparatorAndHasNoChevron()
{
    // JAN-983, Jan's PAGE-4 (18 Dec): take the '∧' off the section header and
    // let the section be resized instead. So: no collapse button on any title
    // bar, and a real drag on the separator between two groups in one column
    // moves the boundary — the first gets taller by what the second gives up.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    for (StudioDock *group : w.studioDocks()) {
        const QString where = group->groupName();
        QVERIFY2(!group->titleBar()->findChild<QToolButton *>(
                     QStringLiteral("dockCollapse:%1").arg(where)),
                 qPrintable(where));
        // Side, float, close — and nothing that folds the section away.
        QCOMPARE(group->titleBar()->findChildren<QToolButton *>().size(), 3);
    }

    // Two visible, docked groups stacked in the same column.
    QDockWidget *upper = nullptr;
    QDockWidget *lower = nullptr;
    for (StudioDock *a : w.studioDocks()) {
        for (StudioDock *b : w.studioDocks()) {
            QDockWidget *da = a->dockWidget();
            QDockWidget *db = b->dockWidget();
            if (da == db || !da->isVisible() || !db->isVisible()
                || w.dockWidgetArea(da) != w.dockWidgetArea(db))
                continue;
            const QRect ga = da->geometry();
            const QRect gb = db->geometry();
            if (ga.left() == gb.left() && gb.top() > ga.bottom()
                && (!lower || gb.top() - ga.bottom() < lower->geometry().top()
                                                        - upper->geometry().bottom())) {
                upper = da;
                lower = db;
            }
        }
    }
    QVERIFY2(upper && lower, "no column holds two Studio groups to resize between");

    const int upperBefore = upper->height();
    const int lowerBefore = lower->height();
    const QPoint grip(upper->geometry().center().x(),
                      (upper->geometry().bottom() + lower->geometry().top()) / 2);
    // The press lands in the gap between the two docks: the main window's own
    // separator, which nothing else claims.
    QVERIFY2(!w.childAt(grip), qPrintable(w.childAt(grip) ? w.childAt(grip)->objectName() : QString()));
    const int pull = qMin(60, lowerBefore / 3);
    QTest::mousePress(&w, Qt::LeftButton, Qt::NoModifier, grip);
    for (int step = 1; step <= 6; ++step)
        QTest::mouseMove(&w, grip + QPoint(0, pull * step / 6));
    QTest::mouseRelease(&w, Qt::LeftButton, Qt::NoModifier, grip + QPoint(0, pull));
    QApplication::processEvents();

    const QString measured = QStringLiteral("upper %1 -> %2, lower %3 -> %4, pulled %5")
                                 .arg(upperBefore)
                                 .arg(upper->height())
                                 .arg(lowerBefore)
                                 .arg(lower->height())
                                 .arg(pull);
    QVERIFY2(upper->height() > upperBefore + pull / 2, qPrintable(measured));
    QVERIFY2(lower->height() < lowerBefore - pull / 2, qPrintable(measured));
}

void StudioGroupRow::theBannerSitsOverTheLeftTabBarWithoutWideningIt()
{
    // JAN-983, Jan's Sites-2: "Add the app banner above/on top of the left tab
    // bar". One banner, inside the left-hand group above its strip, showing the
    // art — and the column narrows exactly as far as it did without it.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QList<PanelBanner *> banners = w.findChildren<PanelBanner *>();
    QCOMPARE(banners.size(), 1);
    PanelBanner *banner = banners.first();
    QVERIFY(!banner->art().isNull());
    QVERIFY(banner->isVisible());

    QDockWidget *dock = nullptr;
    for (StudioDock *group : w.studioDocks())
        if (group->dockWidget()->isAncestorOf(banner))
            dock = group->dockWidget();
    QVERIFY(dock);
    QCOMPARE(w.dockWidgetArea(dock), Qt::LeftDockWidgetArea);
    QTabWidget *tabs = groupTabs(dock);
    QVERIFY(tabs);
    QVERIFY2(banner->geometry().bottom() < tabs->geometry().top(),
             "the banner is above the tab strip");

    // Drawn at the width it was given, no taller than its cap.
    QApplication::processEvents();
    const QString size = QStringLiteral("banner %1x%2").arg(banner->width()).arg(banner->height());
    QVERIFY2(banner->height() > 0 && banner->height() <= PanelBanner::kMaxHeight,
             qPrintable(size));
    QVERIFY(!banner->isCollapsed()); // expanded until asked otherwise

    // The floor: the group's minimum width is the same with the banner as
    // without it.
    QWidget *body = dock->widget();
    const int with = body->minimumSizeHint().width();
    banner->hide();
    const int without = body->minimumSizeHint().width();
    banner->show();
    QCOMPARE(with, without);
}

namespace {

PanelBanner *theBanner(MainWindow &w)
{
    const QList<PanelBanner *> banners = w.findChildren<PanelBanner *>();
    return banners.size() == 1 ? banners.first() : nullptr;
}

QDockWidget *bannerDock(MainWindow &w, PanelBanner *banner)
{
    for (StudioDock *group : w.studioDocks())
        if (group->dockWidget()->isAncestorOf(banner))
            return group->dockWidget();
    return nullptr;
}

// Each channel within a few steps: smoothing at a scaled edge is allowed, a
// different colour (the window's grey) is not.
bool bannerNear(QColor a, QColor b, int tolerance = 14)
{
    return qAbs(a.red() - b.red()) <= tolerance && qAbs(a.green() - b.green()) <= tolerance
           && qAbs(a.blue() - b.blue()) <= tolerance;
}

QString bannerRgb(QColor c)
{
    return QStringLiteral("(%1,%2,%3)").arg(c.red()).arg(c.green()).arg(c.blue());
}

} // namespace

void StudioGroupRow::theBannerFillsItsColumnEdgeToEdge()
{
    // JAN-1000, Jan, 23 Dec: "make the banner full width". Past its height cap
    // the art is narrower than the column; the gaps either side used to be the
    // window's grey. Read the pixels, not the geometry: the old QLabel was
    // already full width — it was what it painted that was not.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    PanelBanner *banner = theBanner(w);
    QVERIFY(banner);
    QDockWidget *dock = bannerDock(w, banner);
    QVERIFY(dock);
    const QImage art = banner->art().toImage();

    for (int column : {200, 300, 460}) {
        w.resizeDocks({dock}, {column}, Qt::Horizontal);
        QApplication::processEvents();
        QWidget *body = dock->widget();
        const QRect inside = body->contentsRect().marginsRemoved(body->layout()->contentsMargins());
        const QString where = QStringLiteral("column %1: body %2, inside %3..%4, banner %5..%6 x %7")
                                  .arg(column)
                                  .arg(body->width())
                                  .arg(inside.left())
                                  .arg(inside.right())
                                  .arg(banner->geometry().left())
                                  .arg(banner->geometry().right())
                                  .arg(banner->height());
        QCOMPARE(banner->geometry().left(), inside.left());
        QVERIFY2(banner->width() == inside.width(), qPrintable(where));
        QVERIFY2(banner->height() > 0 && banner->height() <= PanelBanner::kMaxHeight,
                 qPrintable(where));

        // Its first and last columns are the art's own first and last.
        const QImage shot = banner->grab().toImage();
        const int y = shot.height() / 2;
        const QColor left = shot.pixelColor(0, y);
        const QColor right = shot.pixelColor(shot.width() - 1, y);
        const QColor artLeft = art.pixelColor(0, art.height() / 2);
        const QColor artRight = art.pixelColor(art.width() - 1, art.height() / 2);
        QVERIFY2(bannerNear(left, artLeft), qPrintable(where + QStringLiteral(": left %1 vs art %2")
                                                             .arg(bannerRgb(left), bannerRgb(artLeft))));
        QVERIFY2(bannerNear(right, artRight),
                 qPrintable(where + QStringLiteral(": right %1 vs art %2")
                                        .arg(bannerRgb(right), bannerRgb(artRight))));
    }
}

void StudioGroupRow::aClickFoldsTheBannerToOneLineOfTheAppNameAndBack()
{
    // JAN-1000, Jan, 23 Dec: "when it is clicked, it toggles to a single line
    // of the same backround colour... but with the app name as left justified
    // text".
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    PanelBanner *banner = theBanner(w);
    QVERIFY(banner);
    QDockWidget *dock = bannerDock(w, banner);
    QVERIFY(dock);
    w.resizeDocks({dock}, {300}, Qt::Horizontal);
    QApplication::processEvents();
    QWidget *body = dock->widget();
    const int floor = body->minimumSizeHint().width();
    const int expanded = banner->height();
    const QImage art = banner->art().toImage();

    QCOMPARE(banner->cursor().shape(), Qt::PointingHandCursor);
    QCOMPARE(banner->toolTip(), QStringLiteral("Click to shrink banner"));
    QCOMPARE(banner->accessibleName(), App::Build::plainName());

    QTest::mouseClick(banner, Qt::LeftButton, {}, banner->rect().center());
    QApplication::processEvents();
    QVERIFY(banner->isCollapsed());
    QCOMPARE(banner->toolTip(), QStringLiteral("Click to show banner"));
    QCOMPARE(banner->accessibleName(), App::Build::plainName());

    // One line of text high.
    const QFontMetrics fm = banner->fontMetrics();
    const QString heights = QStringLiteral("folded %1, line %2, expanded %3")
                                .arg(banner->height())
                                .arg(fm.height())
                                .arg(expanded);
    QVERIFY2(banner->height() >= fm.height() && banner->height() < 2 * fm.height(),
             qPrintable(heights));
    QVERIFY2(banner->height() < expanded, qPrintable(heights));
    QCOMPARE(banner->width(), body->contentsRect()
                                  .marginsRemoved(body->layout()->contentsMargins())
                                  .width());
    QCOMPARE(body->minimumSizeHint().width(), floor);

    // The strip is the art's background — its top row, sampled — at both ends,
    // and the name is written on it from the left.
    const QImage shot = banner->grab().toImage();
    const int y = shot.height() / 2;
    const QColor stripLeft = shot.pixelColor(1, y);
    const QColor stripRight = shot.pixelColor(shot.width() - 2, y);
    const QColor bgLeft = art.pixelColor(0, 0);
    const QColor bgRight = art.pixelColor(art.width() - 1, 0);
    QVERIFY2(bannerNear(stripLeft, bgLeft),
             qPrintable(QStringLiteral("strip left %1 vs art %2").arg(bannerRgb(stripLeft), bannerRgb(bgLeft))));
    QVERIFY2(bannerNear(stripRight, bgRight),
             qPrintable(QStringLiteral("strip right %1 vs art %2").arg(bannerRgb(stripRight), bannerRgb(bgRight))));

    int firstInk = -1;
    for (int x = 0; x < shot.width() && firstInk < 0; ++x)
        for (int yy = 0; yy < shot.height(); ++yy)
            if (bannerNear(shot.pixelColor(x, yy), banner->stripTextColor(), 40)) {
                firstInk = x;
                break;
            }
    QVERIFY2(firstInk > 0 && firstInk < 3 * fm.averageCharWidth(),
             qPrintable(QStringLiteral("the name's first ink is at x=%1").arg(firstInk)));
    // Readable: the name stands well apart from the strip under it.
    const QColor ink = banner->stripTextColor();
    QVERIFY(qAbs(qGray(ink.rgb()) - qGray(bgLeft.rgb())) > 100);

    // A second click brings the banner back.
    QTest::mouseClick(banner, Qt::LeftButton, {}, banner->rect().center());
    QApplication::processEvents();
    QVERIFY(!banner->isCollapsed());
    QCOMPARE(banner->height(), expanded);

    // And the keyboard does the same, when it has focus.
    banner->setFocus(Qt::TabFocusReason);
    QTest::keyClick(banner, Qt::Key_Space);
    QVERIFY(banner->isCollapsed());
    QTest::keyClick(banner, Qt::Key_Return);
    QVERIFY(!banner->isCollapsed());
}

void StudioGroupRow::theFoldedBannerIsRememberedAcrossARestart()
{
    // JAN-1000: folded stays folded next time; a first start is expanded.
    {
        MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        PanelBanner *banner = theBanner(w);
        QVERIFY(banner);
        QVERIFY(!banner->isCollapsed());
        QTest::mouseClick(banner, Qt::LeftButton, {}, banner->rect().center());
        QVERIFY(banner->isCollapsed());
    }
    {
        MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QApplication::processEvents();
        PanelBanner *banner = theBanner(w);
        QVERIFY(banner);
        QVERIFY(banner->isCollapsed());
        QVERIFY(banner->height() < 2 * banner->fontMetrics().height());
        QTest::mouseClick(banner, Qt::LeftButton, {}, banner->rect().center());
    }
    MainWindow w;
    PanelBanner *banner = theBanner(w);
    QVERIFY(banner);
    QVERIFY(!banner->isCollapsed());
}

#include "shell-studio.moc"
