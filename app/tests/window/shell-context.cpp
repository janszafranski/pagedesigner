// §9: the context toolbar's rows
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"

// §9: the census of controls that are present and inert
class ContextInertCensusRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theInertContextControlsAreTheOnesWeSaidTheyAre();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ContextInertCensusRow, "shell-context/ContextInertCensusRow", 310, 1);

void ContextInertCensusRow::theInertContextControlsAreTheOnesWeSaidTheyAre()
{
    // JAN-617. `parityAsOwnNotesAreStillTrue` above proves §4 and §5 and that
    // all 22 Studio panels are real panels. Neither statement reaches §8-§10 —
    // the 35 tool and selection states of the context toolbar, 433 controls
    // (`counts.contextControls` in the specification, which is the 498 entries
    // of §9 less its 65 separators) — and that is the window's primary control
    // surface (§2).
    //
    // GRAPHICartist has had this instrument since its own §C and it found nine
    // inert panel controls in its window. The grain is what matters: a control
    // is counted wired only because `wireContextControl` *claimed* it as the
    // row was built, which is read off the bar rather than kept by hand. A
    // hand-kept list could not tell a control nobody connected from one whose
    // label no longer matches the literal the wiring compares it against — and
    // that second control is shown, disabled, and blamed on a phase that has
    // already shipped.
    //
    // What a claim means, narrowed by JAN-662: the arm answering `true` is not
    // the same statement as the control being able to act. `charToggle` claimed
    // Bold, Italic and Underline on §9.9 because `m_canvas->textEditor()` was
    // non-null — it always is, the editor is built with the canvas — and then
    // its handler opened with `if (!t || !t->isActive()) return;`. §9.9 is the
    // row a person is on *before* there is a caret, and a caret brings §9.12
    // instead, so those three were counted live in the one state the row is
    // ever shown in and did nothing in it. A claim now has to hold in the state
    // that makes the row real, which is the state this case visits each row in.
    //
    // That is narrower than "the control has something to act on". §9.26's Fill
    // controls are claimed with nothing selected and refuse until something is,
    // and they stay claimed here: selecting an object rebuilds the row and they
    // act. The failure this instrument could not see is the one no state the
    // row is shown in can satisfy.
    //
    // The expected lists below are allowed to be non-empty. What they may not
    // do is grow silently.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *p = w.publication();
    CanvasView *canvas = w.canvas();

    // Each row is visited in the state that makes it real: the table row wires
    // nothing without a table to point at, the guide row nothing without a
    // guide, and a census taken from the wrong state would call a live control
    // inert. Claims accumulate for the life of the window, so a row visited in
    // several states counts the union — which is the honest answer to "could
    // anything ever wire this control".
    const auto visit = [&](const QString &rowId) {
        QApplication::processEvents();
        QVERIFY2(w.contextRowsBuilt().contains(rowId),
                 qPrintable(QStringLiteral("never built the %1 row").arg(rowId)));
    };

    // --- §9.1: the publication's own bar, nothing selected ----------------
    canvas->clearSelection();
    visit(QStringLiteral("pages-nothing-selected"));

    // --- §9.2, §9.3, §9.33: the Pointer's three selection states ----------
    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 80, 80));
    const QString b = scene.shape(QStringLiteral("ellipse"), QRectF(220, 100, 80, 80));
    canvas->setSelection({a});
    visit(QStringLiteral("pointer-one-object-selected"));
    canvas->setSelection({a, b});
    visit(QStringLiteral("pointer-several-objects-selected"));
    w.action(QStringLiteral("arrange.group"))->trigger();
    canvas->setSelection({a, b});
    visit(QStringLiteral("group"));
    w.action(QStringLiteral("arrange.ungroup"))->trigger();

    // --- §9.40: a group that is a picture grid -----------------------------
    {
        const QString grid =
            p->insertPictureGrid(QRectF(60, 300, 200, 100), Doc::uniformPictureGrid(1, 2), 6, 0);
        canvas->setSelection(p->objectsInGroup(grid));
        visit(QStringLiteral("picture-grid"));
        for (const QString &cell : p->objectsInGroup(grid))
            p->removeObject(cell);
        canvas->clearSelection();
    }

    // --- §9.34: Instant 3D, which replaces the bar while it is on ----------
    canvas->setSelection({a});
    auto *instant = w.findChild<QToolButton *>(QStringLiteral("attributesToolbar:Instant 3D"));
    QVERIFY(instant);
    instant->click();
    visit(QStringLiteral("instant-3d"));
    instant->click();

    // --- §9.25: the Curve bar — a node sub-selection under the Pointer -----
    const QString curve = scene.curve(QRectF(300, 300, 100, 100));
    canvas->setSelection({curve});
    canvas->setNodeSelection({0});
    canvas->setTool(QStringLiteral("pointer"));
    visit(QStringLiteral("curve-a-node-or-segment-selected"));
    canvas->setNodeSelection({});

    // --- §9.12: a caret in a story beats whatever the tool would show ------
    const QString frame = p->addTextFrame(QRectF(60, 420, 300, 90));
    {
        Text::Story story = *p->storyForFrame(frame);
        story.insert(story.begin(), QStringLiteral("Census."));
        p->setStory(story);
    }
    canvas->setSelection({frame});
    canvas->beginTextEdit(frame);
    QVERIFY(canvas->isEditingText());
    visit(QStringLiteral("text-caret-or-range-in-text"));
    canvas->endTextEdit();

    // --- §9.10: the Path Text bar ------------------------------------------
    // This row was the one §9 state no census had reached, because until
    // JAN-626 nothing in `refreshContextToolbar` resolved to it. It now does,
    // for "a text object with a path applied", so the row is reachable and is
    // counted here like any other rather than carried as an exemption. The
    // path goes on through the menu action a person actually has.
    const QString onPath = p->addTextFrame(QRectF(620, 420, 320, 90), ObjectType::ArtisticText);
    {
        Text::Story story = *p->story(p->object(onPath)->storyId);
        story.insert(story.begin(), QStringLiteral("On a path."));
        p->setStory(story);
    }
    canvas->setSelection({onPath});
    QAction *topCircle = w.action(QStringLiteral("text.path-text.top-circle"));
    QVERIFY(topCircle && topCircle->isEnabled());
    topCircle->trigger();
    visit(QStringLiteral("path-text"));

    // --- §9.13, §9.14, §9.15, §9.30: the content objects -------------------
    // Each is its own bar for a selection of that type, and §9.13 is also the
    // bar for a cell selection within a table — visited both ways, because the
    // cell selection wires controls the whole-table selection does not.
    const QString table = p->addTable(QRectF(60, 560, 300, 120), 3, 3);
    canvas->setSelection({table});
    visit(QStringLiteral("table"));
    canvas->setCellSelection(0, 0);
    QVERIFY(canvas->hasCellSelection());
    visit(QStringLiteral("table"));
    canvas->clearCellSelection();

    const QString chart = p->addChart(QRectF(400, 100, 200, 150));
    canvas->setSelection({chart});
    visit(QStringLiteral("chart"));

    const QString calendar = p->addCalendar(QRectF(400, 300, 200, 150));
    canvas->setSelection({calendar});
    visit(QStringLiteral("calendar"));

    Content::Connector joined;
    joined.startObject = a;
    joined.endObject = b;
    const QString connector = p->addConnector(joined);
    canvas->setSelection({connector});
    visit(QStringLiteral("connector"));

    // --- §9.16, §9.17, §9.20: the picture family and the QR code -----------
    const QString empty = scene.pictureFrame(QRectF(620, 100, 160, 120));
    canvas->setSelection({empty});
    visit(QStringLiteral("picture-frame"));

    const QString png = m_dir.filePath(QStringLiteral("census.png"));
    {
        QImage image(64, 48, QImage::Format_RGB32);
        image.fill(Qt::darkCyan);
        QVERIFY(image.save(png));
    }
    const QString photo = scene.picture(png, QRectF(620, 260, 160, 120));
    QVERIFY(!photo.isEmpty());
    canvas->setSelection({photo});
    visit(QStringLiteral("picture"));

    const QString qr = scene.qrCode(QRectF(620, 420, 120, 120),
                                    QStringLiteral("https://example.invalid/"));
    canvas->setSelection({qr});
    visit(QStringLiteral("qr-code"));

    // --- §9.8: the Guide tool, with a guide selected -----------------------
    const QString guide = p->addGuide(Qt::Vertical, 120);
    canvas->setSelection({});
    w.setTool(QStringLiteral("guide"));
    canvas->setGuideSelection({guide});
    visit(QStringLiteral("guide"));
    canvas->setGuideSelection({});

    // --- §9.18, §9.19: the two crops, which want a picture to crop ---------
    canvas->setSelection({photo});
    for (const QString &tool : {QStringLiteral("square-crop"), QStringLiteral("irregular-crop")}) {
        w.setTool(tool);
        visit(tool);
    }

    // --- §9.26-§9.29: the four attribute tools, on an object ---------------
    canvas->setSelection({a});
    for (const QString &tool : {QStringLiteral("fill"), QStringLiteral("transparency"),
                                QStringLiteral("shadow"), QStringLiteral("mesh-warp")}) {
        w.setTool(tool);
        visit(tool);
    }

    // --- §9.9: the Artistic Text bar, with artistic text selected ----------
    // The state that makes this row real. Visiting it with the rectangle above
    // still selected would call every character control on it inert and be
    // right about nothing: §9.9 is the row a person is on with an
    // artistic-text object in front of them and no caret in it yet (JAN-644).
    const QString art = scene.artisticText(QRectF(100, 700, 300, 90),
                                           QStringLiteral("HEADLINE"));
    QVERIFY(!art.isEmpty());
    w.setTool(QStringLiteral("artistic-text"));
    canvas->setSelection({art});
    visit(QStringLiteral("artistic-text"));
    // Back to the shape the rows below are measured against: §9.5's Angle and
    // the two Shears want *an* object, and leaving this row's artistic text
    // selected would call §9.23's Length inert.
    canvas->setSelection({a});

    // --- the remaining tool rows, each its own bar -------------------------
    for (const QString &tool : {QStringLiteral("lasso"), QStringLiteral("magic-wand"),
                                QStringLiteral("brush"), QStringLiteral("eraser"),
                                QStringLiteral("eyedropper"),
                                QStringLiteral("rotate"),
                                QStringLiteral("pan"), QStringLiteral("zoom"),
                                QStringLiteral("frame-text"),
                                QStringLiteral("pencil"), QStringLiteral("pen"),
                                QStringLiteral("straight-line"),
                                QStringLiteral("smart-shapes"),
                                QStringLiteral("connection-point"),
                                QStringLiteral("hyperlink")}) {
        w.setTool(tool);
        visit(tool);
    }

    // --- §9.35: the master page's own nothing-selected bar -----------------
    w.setTool(QStringLiteral("pointer"));
    canvas->clearSelection();
    const QString master = p->masters().first().id;
    w.editMaster(master);
    visit(QStringLiteral("master-page-nothing-selected-editing-a-master"));
    w.editMaster(QString());

    // --- the census -------------------------------------------------------
    // One entry per row, and the map is checked against the specification so a
    // new row in §9 cannot be added without a line here: a row with no entry is
    // a row nobody is counting.
    // 24 of §9's 433 controls, in 9 of its 35 rows. Twenty-six rows are clean.
    // It was 35 when JAN-662 settled what a claim means; JAN-644 took eleven
    // of §9.9's twelve off, leaving the one that is a missing feature.
    // These are not a backlog this case invented: each is a control the window
    // builds, shows, and then disables because nothing claimed it.
    //
    // Two of the 35 are the exception to that sentence, and they are marked
    // where they appear: `guide` ▸ Space Evenly and `master-page-…` ▸ Delete
    // Master are correctly guarded and read inert only because `visit()` above
    // reaches those rows with one guide and one master. JAN-722 widens the
    // visits; the guards are right and stay.
    //
    // The largest single entry in this census is gone as of JAN-629: Line
    // Colour, Line Style, Line Width, Fill and Line Ends, inert on all five
    // drawing rows, were one gap five times over rather than five gaps, and
    // closing it once took 24 names off this map. What is left on those rows is
    // the row geometry JAN-629 deliberately did not touch — Angle and Length on
    // §9.23, Corner, Join, Save as Shape and Shape Parameter 2 on §9.24.
    //
    // Nine names came off this map when JAN-628 landed (PR #85), which is the
    // point of taking the census this way round: every one of them was a
    // control whose behaviour was already written and whose lookup asked for a
    // widget the builder had not made. The map tightens as they land rather
    // than being re-baselined, so a control that goes dead again shows up here
    // as growth.
    //
    // Thirteen more came off when JAN-631 landed through JAN-713, which is the
    // largest single drop this map has taken: 45 to 32, across `rotate`,
    // `mesh-warp`, `guide`, `pointer-one-object-selected`, `picture-frame` and
    // `connection-point`. Five of those rows went from an entry to clean. Note
    // that the count this comment carried before that was 50 in 15 rows while
    // the map itself held 45 in 14 — the prose had drifted from the data, which
    // is worth knowing when reading the history above as arithmetic.
    //
    // Which means the kinds of growth that are *not* a regression have to be
    // named, or the next reader reads 70 becoming 74 as four controls dying.
    // The first is a row being counted for the first time: §9.10 was
    // unreachable and exempt until JAN-626, and folding it in brought its four
    // inert controls onto a map they had never been eligible for.
    // 70 - 0 + 4 = 74, and every row of §9 is now counted, so that one cannot
    // happen again.
    //
    // The second is a control this census was counting *wrongly*, and 32
    // becoming 35 is the whole of it. §9.9's Bold, Italic and Underline were
    // read as live because `charToggle` returned true on an editor that is
    // never null, while the handler wanted a caret §9.9 is never shown with;
    // they refused every click and were counted as working (JAN-662). The
    // three did not die here, they stopped being miscounted, and the map was
    // three names longer because it said what the window does. That is the
    // point of counting at all, and the next card showed why: JAN-644 then took
    // all twelve but one off, which it could not have done honestly while three
    // of them were being read as already working.
    const QMap<QString, QStringList> expected = {
        // §9.1. Preflight Check alone now: Colour Scheme, Publication Scale and
        // Set User Details were wired by JAN-628. Preflight Check still exists
        // only as a dialog on the File menu and is not reached from this row.
        {QStringLiteral("pages-nothing-selected"), {QStringLiteral("Preflight Check")}},
        // Object Style and Text Wrap came off when JAN-631 landed: both arm the
        // dialog, and Object Style reaches the `applyObjectStyle()` that was
        // already written.
        {QStringLiteral("pointer-one-object-selected"), {}},
        {QStringLiteral("pointer-several-objects-selected"), {}},
        {QStringLiteral("lasso"), {}},
        // §9.36, the Magic Wand: all five wired from the start (JAN-1061).
        {QStringLiteral("magic-wand"), {}},
        // §9.37, the Brush: all five wired from the start (JAN-1064).
        {QStringLiteral("brush"), {}},
        // §9.38, the Eraser: all four wired from the start (JAN-1065).
        {QStringLiteral("eraser"), {}},
        // §9.39, the Eyedropper: all three wired from the start (JAN-1067).
        {QStringLiteral("eyedropper"), {}},
        // §9.5's pivot. The drag on the page was built and the three controls
        // that set the same pivot numerically were not; JAN-631 gave what was a
        // private `m_pivot` its `rotationCentre()` / `setRotationCentre()` /
        // `isRotationCentreMoved()` accessors and wired all three.
        {QStringLiteral("rotate"), {}},
        // §9.6 was the whole row: every control on it is one of §9.7's, which
        // *is* wired, and `wireContextControl` had a `zoom` block and no `pan`
        // one — so the same five controls were live under one tool and dead
        // under the other. JAN-627 widened that one condition to name both
        // rows and wrote Go to Page, the one control that is Pan's own. Five
        // names came off this map for four lines of dispatch.
        {QStringLiteral("pan"), {}},
        {QStringLiteral("zoom"), {}},
        // Orientation came off with JAN-631, which added `Publication::
        // setGuideOrientation` for it. Space Evenly stays, and it is NOT a gap:
        // it is correctly guarded `selected.size() < 3` and reads inert only
        // because `visit()` above reaches this row with a single guide. Fixing
        // it means visiting the row a second time with three guides, not
        // touching the guard — JAN-722.
        {QStringLiteral("guide"), {QStringLiteral("Space Evenly")}},
        // Twelve became one with JAN-644. Eleven of them were never unwired:
        // nine are character or paragraph formatting off the block this row
        // shares with §9.11 and §9.12, and every arm in it started from the
        // caret, which does not exist until someone has clicked into the story.
        // They are live because `applyTextCharFormat` and its two siblings
        // format the whole of the selected object's story when there is no
        // caret, which is X9's own reading of this row, and Instant 3D and Line
        // Colour because the row now reaches the arms §9.34 and §9.26 already
        // had.
        //
        // Convert to Curves is the one that stays, and it is the opposite kind
        // of gap: not a control nobody reached but a feature the build does not
        // have. `Publication::convertToCurves` refuses every textual type by
        // design, because outlining glyphs is not something this phase can do
        // (JAN-663), and §9.2's Convert To already says so to the person. A
        // button pointed at the Arrange command would be live and silently
        // useless.
        {QStringLiteral("artistic-text"), {QStringLiteral("Convert to Curves")}},
        // Nine became two with JAN-1034, and not by wiring anything: the seven
        // were wired all along and want a frame, and the row was only ever
        // reached here through the Frame Text tool with a shape selected. One
        // selected frame under the Pointer is now §9.11 with §9.2 appended
        // (§8.1 rule 4), so the §9.12 step above reaches the row in the state
        // that makes it real. Previous and Next Frame want a linked chain,
        // which this case does not build.
        {QStringLiteral("frame-text"),
         {QStringLiteral("Next Frame"), QStringLiteral("Previous Frame")}},
        // 37 of 37 live. Highlight was the one gap — a `swatch` on a row with no
        // swatch handling — and JAN-628 gave the row its swatch arm.
        {QStringLiteral("text-caret-or-range-in-text"), {}},
        // 32 of 32 live. This row was the sharpest case this census found: the
        // three dead controls were the three whose widget type the wiring
        // guessed wrong. Rows and Columns are `spin` in the specification and
        // were asked for with `asCombo()`, so the window built a spin box and
        // then disabled a handler that was already written; Table Format is a
        // `gallery`, handled as a combo or a button and so as neither. All
        // three were a control-type mismatch rather than a missing feature,
        // which is exactly what reading the claim off the bar catches and a
        // hand-kept list cannot (JAN-628).
        {QStringLiteral("table"), {}},
        // Chart Type was a `gallery` asked for as a combo and is now live.
        // Chart Style stays, and stays for a different reason from everything
        // else on this map: it is the one control of JAN-628's ten that really
        // is a missing feature. `Content::Chart::styleName` is stored and
        // round-trips, but nothing ships §9.14's preset names and nothing in
        // `Render.cpp` reads the field, so a gallery there would set a name and
        // change nothing on the page — which would read as live to this census
        // while doing less than the disabled control does.
        {QStringLiteral("chart"), {QStringLiteral("Chart Style")}},
        {QStringLiteral("calendar"), {}},
        // Both came off with JAN-631, onto `Pic::borderTextures()` and
        // `Publication::setObjectBorder()`, which already existed.
        {QStringLiteral("picture-frame"), {}},
        {QStringLiteral("picture"), {}},
        {QStringLiteral("square-crop"), {}},
        {QStringLiteral("irregular-crop"), {}},
        {QStringLiteral("qr-code"), {}},
        // §9.21-§9.24: the line and fill group is live on all four drawing
        // rows since JAN-629 — `wireStrokeAndFillControl` answers for Fill,
        // Line Colour, Line Ends, Line End Scale, Line Style and Line Width
        // wherever they appear. What is left on these rows is row geometry,
        // which JAN-629 deliberately did not touch.
        {QStringLiteral("pencil"), {}},
        {QStringLiteral("pen"), {}},
        {QStringLiteral("straight-line"),
         {QStringLiteral("Angle"), QStringLiteral("Length")}},
        {QStringLiteral("smart-shapes"),
         {QStringLiteral("Corner"), QStringLiteral("Join"),
          QStringLiteral("Save as Shape"), QStringLiteral("Shape Parameter 2")}},
        {QStringLiteral("curve-a-node-or-segment-selected"), {}},
        {QStringLiteral("fill"), {}},
        {QStringLiteral("transparency"), {}},
        {QStringLiteral("shadow"), {}},
        // Node X and Node Y came off with JAN-631, which gave the row a node
        // sub-selection that survives mouse-up for them to read.
        {QStringLiteral("mesh-warp"), {}},
        // §9.30's zone B goes the same way as the drawing rows (JAN-629).
        {QStringLiteral("connector"), {}},
        // All three were wired all along and simply unreachable: the only route
        // in was a click within six pixels, and Reset Points took it away for
        // good. JAN-631 gave them a reachable route.
        {QStringLiteral("connection-point"), {}},
        {QStringLiteral("hyperlink"), {}},
        {QStringLiteral("group"), {}},
        {QStringLiteral("picture-grid"), {}},
        {QStringLiteral("instant-3d"), {}},
        // Delete Master is the other one that is NOT a gap: correctly guarded
        // `masters().size() <= 1`, and `visit()` reaches this row with a single
        // master. Same fix as Space Evenly above — visit it with a second
        // master, leave the guard alone (JAN-722).
        {QStringLiteral("master-page-nothing-selected-editing-a-master"),
         {QStringLiteral("Delete Master")}},
        // §9.10. Until JAN-626 this was the one row the window built never —
        // its six controls had not been looked at once — so the census carried
        // it as an exemption with no reading. The row is reachable now, this
        // case drives it above, and four of its six are inert: Path Fit writes
        // `path.fit` and Path - None is `text.path-text.none`, and the rest
        // need a field `Doc::PathSettings` has not got (JAN-633).
        {QStringLiteral("path-text"),
         {QStringLiteral("Flip Path"), QStringLiteral("Path Position"),
          QStringLiteral("Path Side"), QStringLiteral("Show Path")}},
    };

    QStringList unmapped;
    for (const UiSpec::ContextToolbar &row : UiSpec::contextToolbars()) {
        if (!expected.contains(row.id))
            unmapped << row.id;
    }
    QVERIFY2(unmapped.isEmpty(),
             qPrintable(QStringLiteral("§9 rows with no census entry: %1")
                            .arg(unmapped.join(QStringLiteral(", ")))));
    QCOMPARE(expected.size(), UiSpec::contextToolbars().size());

    // All 35 rows were reached above — §9.10 was the last exemption and went
    // when JAN-626 made it reachable. Asserted as a set so that a row this
    // case stops reaching reads as "no longer counted" rather than as a clean
    // census.
    QStringList built = w.contextRowsBuilt();
    built.sort();
    QStringList wanted;
    for (const UiSpec::ContextToolbar &row : UiSpec::contextToolbars())
        wanted << row.id;
    wanted.sort();
    QVERIFY2(built == wanted,
             qPrintable(QStringLiteral("rows built [%1], expected [%2]")
                            .arg(built.join(QStringLiteral(", ")),
                                 wanted.join(QStringLiteral(", ")))));

    QStringList wrong;
    for (auto it = expected.cbegin(); it != expected.cend(); ++it) {
        QStringList inert = w.contextInertLabels(it.key());
        inert.sort();
        QStringList want = it.value();
        want.sort();
        if (inert != want) {
            wrong << QStringLiteral("%1: inert is [%2], expected [%3]")
                             .arg(it.key(), inert.join(QStringLiteral(", ")),
                                  want.join(QStringLiteral(", ")));
        }
    }
    QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(QStringLiteral("\n"))));
}

// §9: the gaps the census found, now doing their work
class ContextCensusClosedRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theThirteenContextControlsTheCensusFoundInertNowDoTheirWork();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ContextCensusClosedRow, "shell-context/ContextCensusClosedRow", 320, 1);

void ContextCensusClosedRow::theThirteenContextControlsTheCensusFoundInertNowDoTheirWork()
{
    // JAN-631, out of JAN-617's per-control census of §8-§10. Thirteen of the
    // sixteen controls that census found inert in seven rows; the other three
    // are in the issue, and two of them are guards that are *correct* — Space
    // Evenly needs three guides and Delete Master needs a second master, so
    // they read inert only because of the state the census visited them in.
    //
    // Enabled is the census's own measure: `refreshContextToolbar` disables
    // anything `wireContextControl` did not claim, so a control that is
    // enabled is a control something wired. This case asserts that *and* what
    // each one then does, because "enabled" alone would pass for a control
    // connected to an empty lambda.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *p = w.publication();
    CanvasView *canvas = w.canvas();
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    const auto spin = [bar](const char *name) {
        auto *s = bar->findChild<QDoubleSpinBox *>(
            QStringLiteral("context:%1").arg(QLatin1String(name)));
        return s && s->isEnabled() ? s : nullptr;
    };
    const auto combo = [bar](const char *name) {
        auto *c = bar->findChild<QComboBox *>(
            QStringLiteral("context:%1").arg(QLatin1String(name)));
        return c && c->isEnabled() ? c : nullptr;
    };
    const auto list = [bar](const char *name) {
        auto *l = bar->findChild<QListWidget *>(
            QStringLiteral("context:%1").arg(QLatin1String(name)));
        return l && l->isEnabled() ? l : nullptr;
    };
    const auto toolButton = [bar](const char *name) {
        auto *b = bar->findChild<QToolButton *>(
            QStringLiteral("context:%1").arg(QLatin1String(name)));
        return b && b->isEnabled() ? b : nullptr;
    };

    // The coordinate boxes on these rows read and write in **ruler units**,
    // which is millimetres by default, so a test that typed 60 and expected
    // 60 points would be testing its own arithmetic. These two convert, and
    // `near` allows for the field's own rounding to the unit's decimals.
    const Units::Unit unit = p->unit();
    const auto shown = [&](double points) {
        return Units::fromPoints(points, unit, p->scale());
    };
    const auto near = [](double a, double b) { return qAbs(a - b) < 0.5; };
    const auto nearPoint = [&near](const QPointF &a, const QPointF &b) {
        return near(a.x(), b.x()) && near(a.y(), b.y());
    };

    const QString box = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 80, 40));

    // --- §9.5: the pivot, set by typing rather than by dragging -------------
    // The drag was already built. These three are the same centre, so the
    // check is that the number typed here is the number the drag would read.
    canvas->setSelection({box});
    chooseTool(&w, QStringLiteral("rotate"));
    QCOMPARE(bar->windowTitle(), QStringLiteral("Rotate"));

    QDoubleSpinBox *centreX = spin("Centre X");
    QDoubleSpinBox *centreY = spin("Centre Y");
    QComboBox *centre = combo("Centre");
    QVERIFY2(centreX && centreY && centre, "§9.5's three pivot controls are not all live");

    // Unset, the centre is the selection's own — 140, 120 for a 100,100 80x40
    // — and the two boxes read it rather than showing nothing.
    QCOMPARE(canvas->rotationCentre(), QPointF(140, 120));
    QVERIFY(!canvas->isRotationCentreMoved());
    QCOMPARE(centre->currentText(), QStringLiteral("Centre"));
    QVERIFY2(near(centreX->value(), shown(140)) && near(centreY->value(), shown(120)),
             qPrintable(QStringLiteral("the boxes read %1, %2 for a centre at 140, 120")
                            .arg(centreX->value())
                            .arg(centreY->value())));

    centreX->setValue(shown(60));
    centreX->editingFinished();
    centreY->setValue(shown(200));
    centreY->editingFinished();
    QVERIFY2(nearPoint(canvas->rotationCentre(), QPointF(60, 200)),
             qPrintable(QStringLiteral("typed centre landed at %1, %2")
                            .arg(canvas->rotationCentre().x())
                            .arg(canvas->rotationCentre().y())));
    QVERIFY(canvas->isRotationCentreMoved());

    // And the drag on the page turns about the pivot the boxes just set,
    // which is the point of wiring them to the same centre rather than to a
    // second one. A turn about (60, 200) is not a turn about the object's own
    // centre, so the object has to have *moved* as well as turned.
    const QRectF before = p->object(box)->box.normalized();
    const int entriesBeforeDrag = w.undoStack()->count();
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(before.center() + QPointF(60, 0)).toPoint());
    QTest::mouseMove(canvas->viewport(),
                     canvas->toViewport(before.center() + QPointF(0, 60)).toPoint());
    QApplication::processEvents();
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                        canvas->toViewport(before.center() + QPointF(0, 60)).toPoint());
    QApplication::processEvents();
    const QRectF after = p->object(box)->box.normalized();
    QVERIFY2(!qFuzzyCompare(before.center().x(), after.center().x())
                 || !qFuzzyCompare(before.center().y(), after.center().y()),
             "the drag turned about the object's own centre, not the typed one");
    QVERIFY2(!qFuzzyIsNull(p->object(box)->rotation), "the drag did not turn it at all");
    // The drag back out, and only the drag: undoing past it would take the
    // object with it and leave the bar showing §9.1 instead of §9.5.
    while (w.undoStack()->count() > entriesBeforeDrag && w.undoStack()->canUndo())
        w.undoStack()->undo();
    QCOMPARE(p->object(box)->box.normalized(), before);
    // Undo puts the page back and lets the selection go with it, so the bar is
    // asked for the object again before the drop-down is read.
    canvas->setSelection({box});
    QApplication::processEvents();

    // The drop-down puts it on a named place of the bounding box, and Centre
    // puts it back to following the selection rather than pinning it.
    centre = combo("Centre");
    QVERIFY2(centre, qPrintable(QStringLiteral("after the drag the bar is '%1' with %2 selected")
                                   .arg(bar->windowTitle())
                                   .arg(canvas->selection().size())));
    centre->setCurrentIndex(centre->findText(QStringLiteral("Top Left")));
    Q_EMIT centre->activated(centre->currentIndex());
    QCOMPARE(canvas->rotationCentre(), QPointF(100, 100));
    centre->setCurrentIndex(centre->findText(QStringLiteral("Centre")));
    Q_EMIT centre->activated(centre->currentIndex());
    QVERIFY(!canvas->isRotationCentreMoved());
    QCOMPARE(canvas->rotationCentre(), QPointF(140, 120));

    // --- §9.29: the warp node, likewise -----------------------------------
    canvas->setSelection({box});
    chooseTool(&w, QStringLiteral("mesh-warp"));
    QCOMPARE(bar->windowTitle(), QStringLiteral("Mesh Warp"));
    QDoubleSpinBox *nodeX = spin("Node X");
    QDoubleSpinBox *nodeY = spin("Node Y");
    QVERIFY2(nodeX && nodeY, "§9.29's Node X and Node Y are not live");

    // Live before there is a mesh, reading where a regular 2 x 2 grid would
    // put the first node — which is the object's top-left corner.
    QVERIFY(!p->object(box)->mesh.isSet());
    QCOMPARE(canvas->warpNodePosition(), QPointF(100, 100));
    QVERIFY(near(nodeX->value(), shown(100)));
    nodeX->setValue(shown(70));
    nodeX->editingFinished();
    // Writing makes the mesh the drag's own press would have made, then moves
    // the node — so a typed warp is a warp.
    QVERIFY2(p->object(box)->mesh.isSet(), "typing a node coordinate made no mesh");
    QCOMPARE(p->object(box)->mesh.preset, QStringLiteral("custom"));
    QVERIFY(near(canvas->warpNodePosition().x(), 70));
    nodeY = spin("Node Y");
    QVERIFY(nodeY);
    nodeY->setValue(shown(130));
    nodeY->editingFinished();
    QVERIFY2(nearPoint(canvas->warpNodePosition(), QPointF(70, 130)),
             qPrintable(QStringLiteral("typed node landed at %1, %2")
                            .arg(canvas->warpNodePosition().x())
                            .arg(canvas->warpNodePosition().y())));

    // And it is the node the hand last touched, not always the first: the
    // press remembers it where `m_dragMeshNode` did not.
    const QPointF movedNodeZero = p->object(box)->mesh.points.at(0);
    // A 2 x 2 mesh is two *cells* each way, so 3 x 3 = 9 control points row by
    // row, and the last of them is the box's bottom-right corner: 180, 140 for
    // a 100,100 80x40 box.
    QCOMPARE(p->object(box)->mesh.pointCount(), 9);
    canvas->setWarpNode(8);
    QCOMPARE(canvas->warpNode(), 8);
    QApplication::processEvents();
    nodeX = spin("Node X");
    nodeY = spin("Node Y");
    QVERIFY(nodeX && nodeY);
    QVERIFY2(near(nodeX->value(), shown(180)) && near(nodeY->value(), shown(140)),
             qPrintable(QStringLiteral("node 8 reads %1, %2")
                            .arg(nodeX->value())
                            .arg(nodeY->value())));
    nodeX->setValue(shown(150));
    nodeX->editingFinished();
    QVERIFY(near(canvas->warpNodePosition().x(), 150));
    // And moving node 8 left node 0 exactly where the earlier edit put it —
    // these are per-node coordinates, not one pair for the whole mesh.
    QCOMPARE(p->object(box)->mesh.points.at(0), movedNodeZero);

    // --- §9.31: three fields in front of four points they could not reach ---
    canvas->setSelection({box});
    chooseTool(&w, QStringLiteral("connection-point"));
    QCOMPARE(bar->windowTitle(), QStringLiteral("Connection Point"));
    QCOMPARE(canvas->pointIndex(), -1); // nothing clicked: the state the census saw
    QDoubleSpinBox *pointX = spin("Point X");
    QDoubleSpinBox *pointY = spin("Point Y");
    QComboBox *direction = combo("Direction");
    QVERIFY2(pointX && pointY && direction,
             "§9.31's three fields are still dead with no point clicked");

    const int points = p->connectionPointsOf(box).size();
    QVERIFY2(points > 0, "a shape has no connection points to edit");
    pointX->setValue(25);
    pointX->editingFinished();
    QCOMPARE(p->connectionPointsOf(box).size(), points); // edited, not added
    QVERIFY(qAbs(p->connectionPointsOf(box).at(0).x - 0.25) < 0.001);
    direction = combo("Direction");
    QVERIFY(direction);
    direction->setCurrentIndex(int(Content::PointDirection::Up));
    Q_EMIT direction->activated(direction->currentIndex());
    QCOMPARE(p->connectionPointsOf(box).at(0).direction, Content::PointDirection::Up);

    // --- §9.8: Orientation turns the guides that are selected --------------
    canvas->setSelection({});
    chooseTool(&w, QStringLiteral("guide"));
    const QString guide = p->addGuide(Qt::Horizontal, 150);
    canvas->setGuideSelection({guide});
    QCOMPARE(bar->windowTitle(), QStringLiteral("Guide"));
    QToolButton *orientation = toolButton("Orientation");
    QVERIFY2(orientation, "§9.8's Orientation is not live with a guide selected");
    QVERIFY(!orientation->isChecked()); // horizontal
    orientation->setChecked(true);
    QCOMPARE(p->guide(guide)->orientation, Qt::Vertical);
    // The position comes across, so the Position field beside it still reads
    // the same number.
    QCOMPARE(p->guide(guide)->position, 150.0);
    canvas->setGuideSelection({});

    // --- §9.2: Object Style and Text Wrap ----------------------------------
    chooseTool(&w, QStringLiteral("pointer"));
    canvas->setSelection({box});
    QCOMPARE(bar->windowTitle(), QStringLiteral("Pointer — one object selected"));
    QVERIFY2(toolButton("Text Wrap"), "§9.2's Text Wrap does not reach §14.9");
    QListWidget *styles = list("Object Style");
    QVERIFY2(styles, "§9.2's Object Style gallery is not live");
    QVERIFY2(styles->count() > 0, "the Object Style gallery is empty");
    // It lists the Styles panel's presets, and clicking one applies it.
    const QString style = styles->item(0)->data(Qt::UserRole).toString();
    QVERIFY(!style.isEmpty());
    Q_EMIT styles->itemClicked(styles->item(0));
    QCOMPARE(p->object(box)->objectStyle, style);

    // --- §9.16: Photo Border and Save as Frame Shape -----------------------
    const QString frame = scene.pictureFrame(QRectF(300, 300, 160, 120));
    canvas->setSelection({frame});
    QCOMPARE(bar->windowTitle(), QStringLiteral("Picture Frame"));
    QListWidget *borders = list("Photo Border");
    QVERIFY2(borders, "§9.16's Photo Border gallery is not live");
    // None, then the installed photo-based borders — `Pic::borderTextures()`,
    // which the Line panel already picks from.
    QCOMPARE(borders->count(), Pic::borderTextures().size() + 1);
    QCOMPARE(borders->item(0)->text(), QStringLiteral("None"));
    QVERIFY(p->object(frame)->border.isNone());
    borders->setCurrentRow(1);
    QVERIFY2(p->object(frame)->border.isSet(),
             "picking a border left the frame with none");
    QCOMPARE(p->object(frame)->border.name, borders->item(1)->data(Qt::UserRole).toString());
    // A border being given a design is given a colour, or it would draw
    // nothing — the same rule the Line panel applies.
    QVERIFY(p->object(frame)->border.colour.isSet());
    // Save as Frame Shape asks for a name, so this is as far as a test goes
    // without driving a modal: that the row claims it rather than disabling it.
    QVERIFY2(toolButton("Save as Frame Shape"), "§9.16's Save as Frame Shape is not live");
}

// §9: what the census claims is wired against what can act
class ContextClaimActsRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aClaimedContextControlIsOneThatCanAct();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ContextClaimActsRow, "shell-context/ContextClaimActsRow", 330, 1);

void ContextClaimActsRow::aClaimedContextControlIsOneThatCanAct()
{
    // JAN-662. The census above counts a control wired because
    // `wireContextControl` returned true as the row was built, and an arm can
    // return true while its handler can never act. `charToggle` claimed §9.9's
    // Bold, Italic and Underline on `m_canvas->textEditor()` being non-null —
    // which it always is, the editor is built with the canvas and `isActive()`
    // is the thing that varies — and the handler then opened with
    // `if (!t || !t->isActive()) return;`. §9.9 is the Artistic Text tool's own
    // row and a caret brings §9.12 instead, so those three were counted live
    // and did nothing, in the one state the row is ever shown in.
    //
    // This case is the statement the census cannot make about itself: on the
    // row that had the fault, what is claimed is what can act, in both
    // directions.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    w.setTool(QStringLiteral("artistic-text"));
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("artistic-text"))->title);
    QVERIFY(!w.canvas()->isEditingText());

    // Shown and disabled, which is §4 and §5's rule for a control with nothing
    // behind it, and counted as inert rather than claimed. This is the row with
    // *nothing selected*, which is still the right answer after JAN-644: the
    // whole-object path wants an object, so with no caret and no object there
    // is nothing for Bold to format. `ContextArtisticTextRow` below is the same
    // three with artistic text in front of them, where they claim and act.
    const QStringList inert = w.contextInertLabels(QStringLiteral("artistic-text"));
    for (const QString &label : {QStringLiteral("Bold"), QStringLiteral("Italic"),
                                 QStringLiteral("Underline")}) {
        auto *b = bar->findChild<QToolButton *>(QStringLiteral("context:%1").arg(label));
        QVERIFY2(b, qPrintable(label));
        QVERIFY2(!b->isEnabled(), qPrintable(label));
        QVERIFY2(inert.contains(label),
                 qPrintable(QStringLiteral("%1 is still claimed on §9.9").arg(label)));
    }
    // And not a blanket refusal of the row: Character opens its dialog with or
    // without a caret, so it is claimed and live.
    auto *character = bar->findChild<QToolButton *>(QStringLiteral("context:Character"));
    QVERIFY(character && character->isEnabled());
    QVERIFY(!inert.contains(QStringLiteral("Character")));

    // The other direction. The same three arms claim the moment the caret makes
    // them able to act, on the row §9.9 hands over to — and the claim means the
    // control acts, which is what it has to mean for the census to be worth
    // reading.
    Doc::Publication *p = w.publication();
    const QString frame = p->addTextFrame(QRectF(60, 60, 300, 90));
    {
        Text::Story story = *p->storyForFrame(frame);
        story.insert(story.begin(), QStringLiteral("Claim."));
        p->setStory(story);
    }
    w.setTool(QStringLiteral("pointer"));
    w.canvas()->setSelection({frame});
    w.canvas()->beginTextEdit(frame);
    QApplication::processEvents();
    QVERIFY(w.canvas()->isEditingText());
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("text-caret-or-range-in-text"))->title);

    const QStringList caretInert =
        w.contextInertLabels(QStringLiteral("text-caret-or-range-in-text"));
    for (const QString &label : {QStringLiteral("Bold"), QStringLiteral("Italic"),
                                 QStringLiteral("Underline")}) {
        auto *b = bar->findChild<QToolButton *>(QStringLiteral("context:%1").arg(label));
        QVERIFY2(b && b->isEnabled(), qPrintable(label));
        QVERIFY2(!caretInert.contains(label), qPrintable(label));
    }

    w.canvas()->textEditor()->setSelection(
        Text::Range(Text::Caret{0, 0}, Text::Caret{0, 5}));
    bar->findChild<QToolButton *>(QStringLiteral("context:Bold"))->click();
    const Text::Story *story = p->storyForFrame(frame);
    QVERIFY(story);
    QVERIFY(story->paragraphs.at(0).formatAt(0).bold.value_or(false));

    // JAN-725. The same statement for the arms that had this shape outside
    // `wireContextControl`: §9.14's Chart Data and Chart Settings, §9.3's six
    // align labels, its Relative To, and its Transform. Each claimed
    // unconditionally and then refused in the handler if the panel it drives
    // was null — so the claim said an arm answered rather than that the
    // control can act, which is the reading the census takes. The panels are
    // built, so every one of them is claimed and every one of them acts; the
    // check is above the claim now, so the first half stays true by
    // construction if a panel ever stops being built.
    w.canvas()->endTextEdit();
    QApplication::processEvents();

    // A button that shows a panel acts by bringing that panel forward, so
    // each is asked for after the other has been raised.
    auto *dataPanel = w.findChild<ChartDataPanel *>();
    auto *chartsPanel = w.findChild<ChartsPanel *>();
    QVERIFY(dataPanel && chartsPanel);
    const auto raised = [](QWidget *panel) {
        for (QWidget *a = panel->parentWidget(); a; a = a->parentWidget()) {
            if (auto *tabs = qobject_cast<QTabWidget *>(a)) {
                QWidget *current = tabs->currentWidget();
                return current && (current == panel || current->isAncestorOf(panel));
            }
        }
        return false;
    };

    const QString chart = p->addChart(QRectF(420, 300, 240, 160));
    w.canvas()->setSelection({chart});
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("chart"))->title);
    const QStringList chartInert = w.contextInertLabels(QStringLiteral("chart"));
    for (const QString &label :
         {QStringLiteral("Chart Settings"), QStringLiteral("Chart Data")}) {
        auto *b = bar->findChild<QToolButton *>(QStringLiteral("context:%1").arg(label));
        QVERIFY2(b && b->isEnabled(), qPrintable(label));
        QVERIFY2(!chartInert.contains(label), qPrintable(label));
        b->click();
        QApplication::processEvents();
        QWidget *panel = label == QLatin1String("Chart Data") ? static_cast<QWidget *>(dataPanel)
                                                              : chartsPanel;
        QVERIFY2(panel->isVisible() && raised(panel),
                 qPrintable(QStringLiteral("%1 did not bring its panel forward").arg(label)));
    }

    // §9.3's align group, which the bar routes through the Align panel. Two
    // frames at different left edges, so the click has something to move.
    const QString second = p->addTextFrame(QRectF(500, 420, 200, 80));
    w.canvas()->setSelection({frame, second});
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pointer-several-objects-selected"))->title);
    const QStringList severalInert =
        w.contextInertLabels(QStringLiteral("pointer-several-objects-selected"));
    for (const QString &label :
         {QStringLiteral("Align Left Edges"), QStringLiteral("Align Centres Horizontally"),
          QStringLiteral("Align Right Edges"), QStringLiteral("Align Top Edges"),
          QStringLiteral("Align Middles Vertically"), QStringLiteral("Align Bottom Edges")}) {
        auto *b = bar->findChild<QToolButton *>(QStringLiteral("context:%1").arg(label));
        QVERIFY2(b && b->isEnabled(), qPrintable(label));
        QVERIFY2(!severalInert.contains(label), qPrintable(label));
    }
    QVERIFY(p->object(frame)->box.left() != p->object(second)->box.left());
    bar->findChild<QToolButton *>(QStringLiteral("context:Align Left Edges"))->click();
    QApplication::processEvents();
    QCOMPARE(p->object(second)->box.left(), p->object(frame)->box.left());

    // Relative To is the bar's second view of the panel's own choice, so what
    // it acting means is that the panel followed it.
    auto *relative = bar->findChild<QComboBox *>(QStringLiteral("context:Relative To"));
    QVERIFY(relative && relative->isEnabled());
    QVERIFY(!severalInert.contains(QStringLiteral("Relative To")));
    auto *panelRelative = w.findChild<QComboBox *>(
        PanelCensus::name(QStringLiteral("align"), QStringLiteral("Relative To")));
    QVERIFY(panelRelative);
    const int page = relative->findText(QStringLiteral("Page"));
    QVERIFY(page > 0);
    Q_EMIT relative->activated(page);
    QCOMPARE(panelRelative->currentIndex(), page);

    // Transform is the same shape spelled through the panel map rather than a
    // member pointer, and it is §9.2's rather than §9.3's — so it is asked for
    // with one object selected, which is the state that row is shown in. The
    // object is a text frame, so since JAN-1034 the row is §9.11's with §9.2
    // appended after it (§8.1 rule 4) — and Transform is still §9.2's.
    w.canvas()->setSelection({second});
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("frame-text"))->title);
    auto *transform = bar->findChild<QToolButton *>(QStringLiteral("context:Transform"));
    QVERIFY(transform && transform->isEnabled());
    QVERIFY(!w.contextInertLabels(QStringLiteral("pointer-one-object-selected"))
                 .contains(QStringLiteral("Transform")));
    transform->click();
    QApplication::processEvents();
    auto *transformPanel = w.findChild<TransformPanel *>();
    QVERIFY(transformPanel);
    QVERIFY2(transformPanel->isVisible() && raised(transformPanel),
             "Transform did not bring the Transform panel forward");
}

// §9: the control a row asked for against the one it got
class ContextWidgetTypeRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theControlsThatAskedForTheWrongWidgetGetTheOneTheSpecificationNames();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ContextWidgetTypeRow, "shell-context/ContextWidgetTypeRow", 340, 1);

void ContextWidgetTypeRow::theControlsThatAskedForTheWrongWidgetGetTheOneTheSpecificationNames()
{
    // JAN-628, off JAN-617's per-control census. Ten controls were built,
    // shown and disabled not because nothing was written for them but because
    // `widgetForControl` made the widget the *specification* names and the
    // wiring cast to a different one: `table ▸ Rows` is a `spin` that was
    // asked for with `asCombo()`, and six `gallery` rows were asked for as
    // combos or not at all. This test is the half a hand-kept list of "wired"
    // labels cannot do — it reads the widget off the bar as the row is built.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();
    Doc::Publication *p = w.publication();
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);
    QVERIFY(p->tableFormats().size() >= 2);
    QVERIFY(Content::presetCalendarFormats().size() >= 2);
    QVERIFY(Ink::presetSchemes().size() >= 3);

    // The spec type for a control, so the assertions below are held to
    // spec/ui-spec.json rather than to what the window happens to build.
    const auto specType = [](const QString &rowId, const QString &label) {
        const UiSpec::ContextToolbar *row = UiSpec::contextToolbarFor(rowId);
        if (!row)
            return QString();
        for (const UiSpec::Control &c : row->controls)
            if (!c.separator && c.label == label)
                return c.type;
        return QString();
    };
    const auto live = [&](const QString &label) {
        QWidget *widget = bar->findChild<QWidget *>(QStringLiteral("context:%1").arg(label));
        return widget && widget->isEnabled();
    };

    // --- §9.1, with nothing selected ---------------------------------------
    // The row is hidden at rest (JAN-476) and still built, so its controls are
    // there to be read.
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pages-nothing-selected"))->title);

    QCOMPARE(specType(QStringLiteral("pages-nothing-selected"),
                      QStringLiteral("Set User Details")),
             QStringLiteral("btn"));
    QVERIFY(live(QStringLiteral("Set User Details")));

    QCOMPARE(specType(QStringLiteral("pages-nothing-selected"),
                      QStringLiteral("Publication Scale")),
             QStringLiteral("combo"));
    auto *scale = bar->findChild<QComboBox *>(QStringLiteral("context:Publication Scale"));
    QVERIFY(scale);
    QVERIFY(scale->isEnabled());
    QCOMPARE(scale->currentText(), QStringLiteral("1:1"));
    // Picked from the list: 1:50 is the ratio a plan is drawn at, and the
    // model holds it as 0.02.
    const int fifty = scale->findText(QStringLiteral("1:50"));
    QVERIFY(fifty >= 0);
    scale->setCurrentIndex(fifty);
    Q_EMIT scale->activated(fifty);
    QCOMPARE(p->scale(), 0.02);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Publication Scale"));

    QCOMPARE(specType(QStringLiteral("pages-nothing-selected"),
                      QStringLiteral("Colour Scheme")),
             QStringLiteral("gallery"));
    auto *schemes = bar->findChild<QListWidget *>(QStringLiteral("context:Colour Scheme"));
    QVERIFY(schemes);
    QVERIFY(schemes->isEnabled());
    QCOMPARE(schemes->count(), Ink::presetSchemes().size());
    // A gallery on a 32px bar is a strip, not the 80-tall column
    // `widgetForControl` leaves a list at.
    QVERIFY2(schemes->height() <= bar->height(),
             qPrintable(QStringLiteral("gallery is %1 tall in a %2 bar")
                            .arg(schemes->height())
                            .arg(bar->height())));
    const Ink::Scheme want = Ink::presetSchemes().at(2);
    QVERIFY(p->scheme().id != want.id);
    Q_EMIT schemes->itemClicked(schemes->item(2));
    QCOMPARE(p->scheme().id, want.id);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Colour Scheme"));

    // One gesture is one undo entry. `wireGallery` connects `itemClicked` and
    // `itemActivated` so that a gallery answers both a click and the keyboard,
    // and a double-click emits both — so the shared arm drops a repeat of the
    // entry already applied. Driven here the way the widget would drive it,
    // because this is the whole of what six controls share.
    const int afterScheme = w.undoStack()->count();
    Q_EMIT schemes->itemActivated(schemes->item(2));
    Q_EMIT schemes->itemClicked(schemes->item(2));
    QCOMPARE(w.undoStack()->count(), afterScheme);
    QCOMPARE(p->scheme().id, want.id);
    // And a different entry is still taken, so the guard suppresses the repeat
    // rather than the control.
    const Ink::Scheme other = Ink::presetSchemes().at(3);
    Q_EMIT schemes->itemClicked(schemes->item(3));
    QCOMPARE(p->scheme().id, other.id);
    QCOMPARE(w.undoStack()->count(), afterScheme + 1);
    // Undo, then pick the same entry again. Nothing rebuilds the context bar
    // on undo — `UndoStack::stateChanged` reaches `refreshEditActions` and no
    // further — so a gallery that remembered the entry it last applied would
    // refuse to re-apply it here, leaving a control that looks live and does
    // nothing: the very fault this issue is about, reintroduced by its own
    // fix. The guard reads the model instead, so the entry is taken again.
    w.undoStack()->undo();
    QCOMPARE(p->scheme().id, want.id);
    Q_EMIT schemes->itemClicked(schemes->item(3));
    QCOMPARE(p->scheme().id, other.id);

    // --- §9.13 Table -------------------------------------------------------
    // The sharpest case in the census: 29 of this row's 32 controls were live
    // and the three that were not are the three whose widget type the wiring
    // guessed wrong.
    const QString table = p->addTable(QRectF(40, 40, 360, 200), 4, 3);
    w.canvas()->setSelection({table});
    w.canvas()->setCellSelection(1, 1);
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("table"))->title);

    QCOMPARE(specType(QStringLiteral("table"), QStringLiteral("Rows")),
             QStringLiteral("spin"));
    QCOMPARE(specType(QStringLiteral("table"), QStringLiteral("Columns")),
             QStringLiteral("spin"));
    auto *rows = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Rows"));
    QVERIFY(rows);
    QVERIFY(rows->isEnabled());
    QCOMPARE(rows->decimals(), 0);
    QCOMPARE(qRound(rows->minimum()), 1);
    QCOMPARE(qRound(rows->maximum()), 999);
    QCOMPARE(qRound(rows->value()), 4);
    rows->setValue(6);
    Q_EMIT rows->editingFinished();
    QCOMPARE(p->tableOf(table)->rows(), 6);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Rows"));

    auto *columns = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Columns"));
    QVERIFY(columns);
    QVERIFY(columns->isEnabled());
    QCOMPARE(qRound(columns->value()), 3);
    columns->setValue(5);
    Q_EMIT columns->editingFinished();
    QCOMPARE(p->tableOf(table)->columns(), 5);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Columns"));

    QCOMPARE(specType(QStringLiteral("table"), QStringLiteral("Table Format")),
             QStringLiteral("gallery"));
    auto *formats = bar->findChild<QListWidget *>(QStringLiteral("context:Table Format"));
    QVERIFY(formats);
    QVERIFY(formats->isEnabled());
    QCOMPARE(formats->count(), p->tableFormats().size());
    const QString format = p->tableFormats().at(1).name;
    QVERIFY(p->tableOf(table)->formatName != format);
    Q_EMIT formats->itemClicked(formats->item(1));
    QCOMPARE(p->tableOf(table)->formatName, format);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Table Format"));

    // And the other 29 are still live, so the fix did not trade one set of
    // dead controls for another.
    for (const QString &label : {QStringLiteral("Save Format"), QStringLiteral("Row Height"),
                                 QStringLiteral("Column Width"), QStringLiteral("Cell Fill"),
                                 QStringLiteral("Merge Cells"), QStringLiteral("Sort")})
        QVERIFY2(live(label), qPrintable(label));

    // --- §9.14 Chart -------------------------------------------------------
    const QString chart = p->addChart(QRectF(420, 40, 240, 160));
    w.canvas()->setSelection({chart});
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("chart"))->title);

    QCOMPARE(specType(QStringLiteral("chart"), QStringLiteral("Chart Type")),
             QStringLiteral("gallery"));
    auto *types = bar->findChild<QListWidget *>(QStringLiteral("context:Chart Type"));
    QVERIFY(types);
    QVERIFY(types->isEnabled());
    QCOMPARE(types->count(), int(Content::ChartType::Mixed) + 1);
    const int pie = int(Content::ChartType::Pie);
    QCOMPARE(types->item(pie)->text(), Content::chartTypeName(Content::ChartType::Pie));
    Q_EMIT types->itemClicked(types->item(pie));
    QCOMPARE(p->chartOf(chart)->type, Content::ChartType::Pie);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Chart Type"));

    // Chart Style is the one of the ten that stays disabled, and deliberately:
    // `Content::Chart::styleName` is stored and round-trips, but nothing ships
    // chart presets and nothing draws from the field, so a gallery here would
    // set a name and change nothing on the page. Asserted so that the day a
    // chart-style model lands this test says the bar has to catch up.
    QVERIFY(bar->findChild<QWidget *>(QStringLiteral("context:Chart Style")));
    QVERIFY(!live(QStringLiteral("Chart Style")));

    // --- §9.15 Calendar ----------------------------------------------------
    const QString calendar = p->addCalendar(QRectF(40, 280, 330, 230));
    w.canvas()->setSelection({calendar});
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("calendar"))->title);

    QCOMPARE(specType(QStringLiteral("calendar"), QStringLiteral("Calendar Format")),
             QStringLiteral("gallery"));
    auto *calendarFormats =
        bar->findChild<QListWidget *>(QStringLiteral("context:Calendar Format"));
    QVERIFY(calendarFormats);
    QVERIFY(calendarFormats->isEnabled());
    QCOMPARE(calendarFormats->count(), Content::presetCalendarFormats().size());
    const QString calendarFormat = Content::presetCalendarFormats().at(1).name;
    QVERIFY(p->calendarOf(calendar)->formatName != calendarFormat);
    Q_EMIT calendarFormats->itemClicked(calendarFormats->item(1));
    QCOMPARE(p->calendarOf(calendar)->formatName, calendarFormat);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Calendar Format"));

    // --- §9.12 Text, the second of the row's two swatches ------------------
    w.canvas()->setSelection({});
    railButton(&w, QStringLiteral("frame-text"))->click();
    dragOnCanvas(w.canvas(), QPointF(60, 560), QPointF(300, 640));
    QApplication::processEvents();
    QVERIFY(w.canvas()->isEditingText());
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("text-caret-or-range-in-text"))->title);

    QCOMPARE(specType(QStringLiteral("text-caret-or-range-in-text"),
                      QStringLiteral("Highlight")),
             QStringLiteral("swatch"));
    auto *highlight = bar->findChild<QToolButton *>(QStringLiteral("context:Highlight"));
    QVERIFY(highlight);
    QVERIFY(highlight->isEnabled());
    // Highlight opens a colour dialog, which a test cannot click through, so
    // what is asserted here is the half that was broken: the control is the
    // swatch §9.12 names and the bar reaches it. That the model carries a
    // highlight and Render paints it is tst_text's and tst_theme's ground.
    QTest::keyClicks(w.canvas(), QStringLiteral("word"));
    w.canvas()->textEditor()->selectAll();
    Text::CharFormat yellow;
    yellow.highlight = Ink::Colour::fromQColor(QColor(Qt::yellow));
    w.canvas()->textEditor()->applyCharFormat(yellow, QStringLiteral("Highlight"));
    // A selection change rebuilds the bar, and a caret in a story outranks
    // what is selected (§8), so this is the Text row again — built this time
    // over a run that has a highlight.
    w.canvas()->setSelection({table});
    QApplication::processEvents();
    QVERIFY(w.canvas()->isEditingText());
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("text-caret-or-range-in-text"))->title);
    // And the swatch that comes back shows the colour it holds, which is the
    // one thing a swatch has to do that a plain button does not.
    auto *shown = bar->findChild<QToolButton *>(QStringLiteral("context:Highlight"));
    QVERIFY(shown);
    QVERIFY2(!shown->icon().isNull(), "a swatch over a highlighted run has to show the colour");
}

// §9.6: the Pan bar
class ContextPanRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void thePanBarNavigatesAndZoomsRatherThanSittingGreyed();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ContextPanRow, "shell-context/ContextPanRow", 350, 1);

void ContextPanRow::thePanBarNavigatesAndZoomsRatherThanSittingGreyed()
{
    // JAN-627. The census above now records §9.6 as fully wired, and a claim
    // is not a behaviour: `wireContextControl` returning true says a control
    // *can* act, not that anything happens when it does (JAN-662). So this
    // drives Pan's five controls on the bar and reads the result off the
    // canvas and the publication.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Doc::Publication *p = w.publication();
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    p->addPages(4);
    p->setCurrentPageIndex(0);
    w.setTool(QStringLiteral("pan"));
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("pan"))->title);

    // Four of the five are §9.7's own controls, reached through the same
    // block — the bug was that this row never entered it.
    for (const QString &label : {QStringLiteral("Zoom"), QStringLiteral("Fit Page"),
                                 QStringLiteral("Fit Page Width"),
                                 QStringLiteral("Fit Spread"), QStringLiteral("Go to Page")}) {
        QWidget *control = bar->findChild<QWidget *>(QStringLiteral("context:%1").arg(label));
        QVERIFY2(control, qPrintable(QStringLiteral("no %1 on the Pan bar").arg(label)));
        QVERIFY2(control->isEnabled(),
                 qPrintable(QStringLiteral("%1 is greyed on the Pan bar").arg(label)));
    }

    // Zoom: the combo sets the canvas's zoom, as it does on §9.7.
    auto *zoom = bar->findChild<QComboBox *>(QStringLiteral("context:Zoom"));
    QVERIFY(zoom);
    zoom->setCurrentText(QStringLiteral("200%"));
    Q_EMIT zoom->activated(zoom->currentIndex());
    QCOMPARE(qRound(w.canvas()->zoom() * 100.0), 200);

    // Fit Page: the View menu's own command, so the button carries the action.
    auto *fitPage = bar->findChild<QToolButton *>(QStringLiteral("context:Fit Page"));
    QVERIFY(fitPage);
    QCOMPARE(fitPage->defaultAction(), w.action(QStringLiteral("view.fit-page")));
    fitPage->click();
    QVERIFY2(qRound(w.canvas()->zoom() * 100.0) != 200,
             "Fit Page left the zoom where the combo put it");

    // Go to Page is Pan's own control, and the one thing here that was never
    // written. 1 … page count, and the page it names becomes the current one.
    auto *goTo = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Go to Page"));
    QVERIFY(goTo);
    QCOMPARE(goTo->decimals(), 0);
    QCOMPARE(qRound(goTo->minimum()), 1);
    QCOMPARE(qRound(goTo->maximum()), p->pageCount());
    QCOMPARE(qRound(goTo->value()), 1);

    goTo->setValue(4);
    // Queued: setting the page rebuilds the bar, which deletes the spin box
    // that is still inside its own valueChanged.
    QApplication::processEvents();
    QCOMPARE(p->currentPageIndex(), 3);

    // And the rebuilt bar reads the new page back, rather than showing 1 for a
    // publication that is on page 4.
    auto *rebuilt = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Go to Page"));
    QVERIFY(rebuilt);
    QCOMPARE(qRound(rebuilt->value()), 4);

    // JAN-771. Pages added while the bar is up reach it as `structureChanged`
    // alone, and that signal refreshes the status bar without rebuilding this
    // row — so the field's own maximum has to follow the page count. Until it
    // did, the field kept the count the bar was built with and the pages just
    // inserted could not be typed at all. (Removal needs nothing: it emits
    // `currentPageChanged` too, which rebuilds the bar outright.)
    const int before = p->pageCount();
    p->addPages(7);
    QApplication::processEvents();
    QCOMPARE(p->pageCount(), before + 7);
    auto *grown = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Go to Page"));
    QVERIFY(grown);
    QCOMPARE(qRound(grown->maximum()), p->pageCount());
    // Re-ranging is not a page change: the publication is still on page 4 and
    // the field still reads it.
    QCOMPARE(p->currentPageIndex(), 3);
    QCOMPARE(qRound(grown->value()), 4);

    // And the pages that exist only because of that insert can be typed —
    // which on a publication this long means typing two digits, one keystroke
    // and one trip round the event loop at a time, as a person types them. The
    // field has to hold its peace until the number is finished: a page turn
    // rebuilds the bar and deletes the field, so a field that committed per
    // keystroke would turn to page 1 on the "1" and lose the "2" with the
    // widget it was typed into.
    QVERIFY(p->pageCount() >= 12);
    grown->setFocus();
    grown->selectAll();
    QTest::keyClicks(grown, QStringLiteral("1"));
    QApplication::processEvents();
    QCOMPARE(p->currentPageIndex(), 3);
    // Same field, not a rebuilt one — the second digit has somewhere to go.
    QCOMPARE(bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Go to Page")), grown);

    QTest::keyClicks(grown, QStringLiteral("2"));
    QApplication::processEvents();
    QCOMPARE(p->currentPageIndex(), 3);

    QTest::keyClick(grown, Qt::Key_Return);
    QApplication::processEvents();
    QCOMPARE(p->currentPageIndex(), 11);
}

// §9.9: the Frame Text bar
class ContextFrameTextRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theFrameTextBarsFramePropertiesActOnTheSelectedFrame();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ContextFrameTextRow, "shell-context/ContextFrameTextRow", 360, 1);

void ContextFrameTextRow::theFrameTextBarsFramePropertiesActOnTheSelectedFrame()
{
    // JAN-630, off JAN-617's per-control census. The census read §9.11's nine
    // frame properties as inert, and the issue's reading was that they are
    // "plainly just not wired". Six of the nine *are* wired — they take
    // `textFrameTargets()`, which is empty when the census measures with the
    // tool picked and nothing selected, so they are disabled for want of a
    // target rather than for want of code. This test holds both halves of
    // that: the six do their work once there is a frame, and the three that
    // genuinely had no arm — Vertical Alignment, Rotation and Convert to
    // Table — now have one.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Doc::Publication *p = w.publication();
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    const QString frame = p->addTextFrame(QRectF(60, 60, 300, 200));
    QVERIFY(!frame.isEmpty());

    // §9.11 is the tool's row: it stays up with a frame selected, because the
    // per-selection rows are the Pointer's. So "the frame-text tool with a
    // frame selected" is a state this bar is really shown in.
    chooseTool(&w, QStringLiteral("frame-text"));
    w.canvas()->setSelection({frame});
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("frame-text"))->title);

    const auto widgetFor = [&](const QString &label) {
        return bar->findChild<QWidget *>(QStringLiteral("context:%1").arg(label));
    };

    // The nine the census named, all live with a frame to act on. Next and
    // Previous Frame are left out here and checked below: they are live only
    // when the chain actually has a frame to step to, which is their own
    // condition rather than this one.
    for (const QString &label :
         {QStringLiteral("Columns"), QStringLiteral("Gutter"),
          QStringLiteral("Frame Inset"), QStringLiteral("Balance Columns"),
          QStringLiteral("Vertical Alignment"), QStringLiteral("Rotation"),
          QStringLiteral("Convert to Table")}) {
        QWidget *widget = widgetFor(label);
        QVERIFY2(widget, qPrintable(label));
        QVERIFY2(widget->isEnabled(), qPrintable(label));
    }

    // --- the three that had no arm at all --------------------------------

    // Rotation: the frame's own, through the same `rotateObjects` §9.2's spin
    // uses. `editingFinished`, like every other spin box on these bars.
    auto *rotation = qobject_cast<QDoubleSpinBox *>(widgetFor(QStringLiteral("Rotation")));
    QVERIFY(rotation);
    QVERIFY(rotation->isEnabled());
    QCOMPARE(qRound(rotation->value()), 0);
    rotation->setValue(30);
    Q_EMIT rotation->editingFinished();
    QApplication::processEvents();
    QCOMPARE(qRound(p->object(frame)->rotation), 30);

    // Vertical Alignment: a `radio` of four, so one button that cycles, the
    // way §9.12's Align does. Top is where a new frame starts.
    QCOMPARE(p->object(frame)->style.verticalAlign, Text::VerticalAlign::Top);
    for (Text::VerticalAlign expected : {Text::VerticalAlign::Centre, Text::VerticalAlign::Bottom,
                                         Text::VerticalAlign::Justify, Text::VerticalAlign::Top}) {
        auto *valign = qobject_cast<QToolButton *>(widgetFor(QStringLiteral("Vertical Alignment")));
        QVERIFY2(valign && valign->isEnabled(), "the cycle rebuilds the bar it is on");
        valign->click();
        QApplication::processEvents();
        QCOMPARE(p->object(frame)->style.verticalAlign, expected);
    }
    // And each step is one undo step, not four — the loop above went all the
    // way round, so undoing the last one lands on Justify.
    w.undoStack()->undo();
    QCOMPARE(p->object(frame)->style.verticalAlign, Text::VerticalAlign::Justify);
    // Undo restores the selection it was made with, so the row is still the
    // selected frame's and the controls below have a target.
    w.canvas()->setSelection({frame});
    QApplication::processEvents();

    // --- the six that were wired all along -------------------------------
    auto *columns = qobject_cast<QDoubleSpinBox *>(widgetFor(QStringLiteral("Columns")));
    QVERIFY(columns);
    QCOMPARE(columns->decimals(), 0);
    columns->setValue(3);
    QApplication::processEvents();
    QCOMPARE(p->object(frame)->style.columns, 3);

    auto *gutter = qobject_cast<QDoubleSpinBox *>(widgetFor(QStringLiteral("Gutter")));
    QVERIFY(gutter);
    gutter->setValue(18);
    QApplication::processEvents();
    QCOMPARE(qRound(p->object(frame)->style.columnGap), 18);

    auto *inset = qobject_cast<QDoubleSpinBox *>(widgetFor(QStringLiteral("Frame Inset")));
    QVERIFY(inset);
    inset->setValue(6);
    QApplication::processEvents();
    QCOMPARE(qRound(p->object(frame)->style.inset), 6);

    auto *balance = qobject_cast<QToolButton *>(widgetFor(QStringLiteral("Balance Columns")));
    QVERIFY(balance);
    QVERIFY(balance->isCheckable());
    QVERIFY(!p->object(frame)->balanceColumns);
    balance->click();
    QApplication::processEvents();
    QVERIFY(p->object(frame)->balanceColumns);

    // Next and Previous Frame: dead with nothing to step to, live once the
    // frame is in a chain, which is the condition they are written with.
    QVERIFY(!widgetFor(QStringLiteral("Next Frame"))->isEnabled());
    const QString second = p->addTextFrame(QRectF(400, 60, 300, 200));
    QVERIFY(!second.isEmpty());
    w.canvas()->setSelection({frame, second});
    QApplication::processEvents();
    if (QAction *link = w.action(QStringLiteral("text.link-frames")))
        link->trigger();
    w.canvas()->setSelection({frame});
    QApplication::processEvents();
    QCOMPARE(p->nextFrame(frame), second);
    QVERIFY(widgetFor(QStringLiteral("Next Frame"))->isEnabled());
}

// §9.9: the Artistic Text bar
class ContextArtisticTextRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theArtisticTextBarFormatsTheWholeSelectedObject();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ContextArtisticTextRow, "shell-context/ContextArtisticTextRow", 365,
                              1);

void ContextArtisticTextRow::theArtisticTextBarFormatsTheWholeSelectedObject()
{
    // JAN-644, the other half of JAN-617's text finding. §9.9's twelve inert
    // controls were not unwired: nine are character or paragraph formatting off
    // the block this row shares with §9.11 and §9.12, and every arm in it
    // started from `TextEditor::isActive()`. There is no caret until someone
    // has clicked into the story, so on the one row a person is on *before*
    // they have typed anything, Font, Size, Style, Align, Tracking, Bold,
    // Italic, Underline and Fill all refused. X9's answer is that they apply to
    // the whole object: you pick the object, you pick 36 pt, all of it goes to
    // 36 pt. This test is that sentence.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Doc::Publication *p = w.publication();
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    // Two paragraphs, so "the whole object" is a claim with something to prove:
    // a format that only reached the first would pass a one-paragraph story.
    const QString art = scene.artisticText(QRectF(60, 60, 320, 90),
                                           QStringLiteral("HEADLINE\nand its second line"));
    QVERIFY(!art.isEmpty());
    const QString storyId = p->object(art)->storyId;
    QCOMPARE(p->story(storyId)->paragraphs.size(), 2);

    chooseTool(&w, QStringLiteral("artistic-text"));
    w.canvas()->setSelection({art});
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("artistic-text"))->title);
    // There is no caret: this is the state the whole card is about.
    QVERIFY(!w.canvas()->textEditor()->isActive());

    const auto widgetFor = [&](const QString &label) {
        return bar->findChild<QWidget *>(QStringLiteral("context:%1").arg(label));
    };

    // Eleven of the twelve the census named, live with an object to act on and
    // no caret in it, and claimed rather than merely enabled (JAN-662).
    const QStringList inert = w.contextInertLabels(QStringLiteral("artistic-text"));
    for (const QString &label :
         {QStringLiteral("Style"), QStringLiteral("Font"), QStringLiteral("Size"),
          QStringLiteral("Bold"), QStringLiteral("Italic"), QStringLiteral("Underline"),
          QStringLiteral("Fill"), QStringLiteral("Line Colour"), QStringLiteral("Align"),
          QStringLiteral("Tracking"), QStringLiteral("Instant 3D")}) {
        QWidget *widget = widgetFor(label);
        QVERIFY2(widget, qPrintable(label));
        QVERIFY2(widget->isEnabled(), qPrintable(label));
        QVERIFY2(!inert.contains(label),
                 qPrintable(QStringLiteral("%1 is still counted inert on §9.9").arg(label)));
    }
    // The twelfth stays inert, and this is the assertion that says why: not a
    // control nobody reached, but a conversion the build refuses for every
    // textual type because outlining glyphs is not in it (JAN-663). Present,
    // disabled, and honest about which phase owns it — the rule this window
    // follows.
    QVERIFY(!p->convertToCurves(art));
    QWidget *curves = widgetFor(QStringLiteral("Convert to Curves"));
    QVERIFY(curves);
    QVERIFY2(!curves->isEnabled(), "Convert to Curves must not look available for text");

    // --- Instant 3D: the Attributes toolbar's own toggle ------------------
    // Before the formatting below, because `toggleInstant3D` reads
    // `colourTargets()` — the canvas selection — and this is the one control on
    // the row that acts on the object rather than on its story.
    QVERIFY(!p->object(art)->effects.threeD.instant);
    auto *instant = qobject_cast<QToolButton *>(widgetFor(QStringLiteral("Instant 3D")));
    QVERIFY(instant);
    instant->click();
    QApplication::processEvents();
    QVERIFY2(p->object(art)->effects.threeD.instant, "Instant 3D did not reach the object");
    // Off again, so the formatting below runs on a plain object.
    qobject_cast<QToolButton *>(widgetFor(QStringLiteral("Instant 3D")))->click();
    QApplication::processEvents();
    QVERIFY(!p->object(art)->effects.threeD.instant);

    /** Every run of every paragraph, which is what "the whole object" means. */
    const auto everyRun = [&](const std::function<bool(const Text::Run &)> &test) {
        const Text::Story *story = p->story(storyId);
        if (!story || story->paragraphs.isEmpty())
            return false;
        for (const Text::Paragraph &paragraph : story->paragraphs) {
            if (paragraph.runs.isEmpty())
                return false;
            for (const Text::Run &run : paragraph.runs)
                if (!test(run))
                    return false;
        }
        return true;
    };

    // --- Size: the control the card names, on both paragraphs -------------
    auto *size = qobject_cast<QComboBox *>(widgetFor(QStringLiteral("Size")));
    QVERIFY(size);
    size->setCurrentText(QStringLiteral("36"));
    Q_EMIT size->lineEdit()->returnPressed();
    QApplication::processEvents();
    QVERIFY2(everyRun([](const Text::Run &run) {
                 return run.format.size && qFuzzyCompare(*run.format.size, 36.0);
             }),
             "Size did not reach every run of the object");

    // --- Font, the same way ------------------------------------------------
    auto *font = qobject_cast<QComboBox *>(widgetFor(QStringLiteral("Font")));
    QVERIFY(font);
    QVERIFY(font->count() > 0);
    const QString family = font->itemText(font->count() - 1);
    font->setCurrentIndex(font->count() - 1);
    Q_EMIT font->activated(font->count() - 1);
    QApplication::processEvents();
    QVERIFY2(everyRun([&family](const Text::Run &run) {
                 return run.format.family && *run.format.family == family;
             }),
             "Font did not reach every run of the object");

    // --- Bold: the three toggles JAN-662 found claimed and refusing --------
    auto *bold = qobject_cast<QToolButton *>(widgetFor(QStringLiteral("Bold")));
    QVERIFY(bold);
    bold->click();
    QApplication::processEvents();
    QVERIFY2(everyRun([](const Text::Run &run) { return run.format.bold.value_or(false); }),
             "Bold did not reach every run of the object");

    // --- Tracking: a spin box, so `valueChanged` -------------------------
    auto *tracking = qobject_cast<QDoubleSpinBox *>(widgetFor(QStringLiteral("Tracking")));
    QVERIFY(tracking);
    tracking->setValue(40);
    QApplication::processEvents();
    QVERIFY2(everyRun([](const Text::Run &run) {
                 return run.format.tracking && qFuzzyCompare(*run.format.tracking, 40.0);
             }),
             "Tracking did not reach every run of the object");

    // --- Align: a paragraph property, so both paragraphs ------------------
    auto *align = qobject_cast<QToolButton *>(widgetFor(QStringLiteral("Align")));
    QVERIFY(align);
    align->click();
    QApplication::processEvents();
    for (const Text::Paragraph &paragraph : p->story(storyId)->paragraphs)
        QCOMPARE(paragraph.format.align.value_or(Text::Align::Left), Text::Align::Centre);

    // --- Style: the paragraph style, over the whole story -----------------
    auto *style = qobject_cast<QComboBox *>(widgetFor(QStringLiteral("Style")));
    QVERIFY(style);
    const int heading = style->findText(QStringLiteral("Heading 1"));
    QVERIFY(heading >= 0);
    style->setCurrentIndex(heading);
    Q_EMIT style->activated(heading);
    QApplication::processEvents();
    for (const Text::Paragraph &paragraph : p->story(storyId)->paragraphs)
        QCOMPARE(paragraph.style, QStringLiteral("Heading 1"));

    // --- one undo entry per control, not one per run ----------------------
    // The whole-story path goes through `UndoStack::begin()`/`commit()` once,
    // which is what makes a size change undoable as a size change. The style
    // above is the last of six, so undoing it leaves the five below it.
    const int entries = w.undoStack()->count();
    QVERIFY2(entries >= 6, "each control pushed its own undo entry");
    w.undoStack()->undo();
    QApplication::processEvents();
    QCOMPARE(w.undoStack()->count(), entries);
    for (const Text::Paragraph &paragraph : p->story(storyId)->paragraphs)
        QVERIFY(paragraph.style != QLatin1String("Heading 1"));

    // --- and the row still works after the undo ---------------------------
    // The object survives the undo; whether the *selection* does is JAN-661's
    // subject, not this row's. `UndoStack::applySnapshot` reloads the whole
    // publication, and `loadJson` ends by emitting `editingMasterChanged`
    // unconditionally, which `CanvasView` reads — correctly, for a real master
    // transition — as "the selection means nothing here". So on main an undo
    // still empties it. This case deliberately asserts neither way and just
    // puts the selection back: it would otherwise fail when JAN-661's restore
    // lands and pass for a reason that has nothing to do with §9.9. What it
    // does hold is that the row acts again once something is selected, which
    // is the half an undo could plausibly have broken here.
    QVERIFY(p->object(art));
    w.canvas()->setSelection({art});
    QApplication::processEvents();
    QCOMPARE(w.canvas()->selection(), QStringList{art});
    auto *instantAgain = qobject_cast<QToolButton *>(widgetFor(QStringLiteral("Instant 3D")));
    QVERIFY(instantAgain);
    instantAgain->click();
    QApplication::processEvents();
    QVERIFY2(p->object(art)->effects.threeD.instant, "Instant 3D stopped working after an undo");

    // --- and with nothing selected the row is still built, and inert -------
    // The honest half: these controls format a selected object, so with no
    // object and no caret there is nothing for them to do and they say so by
    // being disabled rather than by doing nothing when clicked.
    w.canvas()->setSelection({});
    QApplication::processEvents();
    QWidget *fontAgain = bar->findChild<QWidget *>(QStringLiteral("context:Font"));
    QVERIFY(fontAgain);
    QVERIFY2(!fontAgain->isEnabled(), "Font must not look available with nothing to format");
}

// §9: which row is shown, and when
class ContextSwapRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theContextToolbarSwapsWithTheTool();
    void theContextToolbarSwapsWithTheSelection();
    void theContextToolbarComesAndGoesWithTheSelection();
    void tickingContextTakesTheBarOffTheSelectionsHands();
    void oneSelectedTextObjectShowsItsOwnRowWithTheGenericRunAppended();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ContextSwapRow, "shell-context/ContextSwapRow", 370, 5);

void ContextSwapRow::theContextToolbarSwapsWithTheTool()
{
    MainWindow w;
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    // Nothing selected, Pointer: the publication's own bar.
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pages-nothing-selected"))->title);

    railButton(&w, QStringLiteral("zoom"))->click();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("zoom"))->title);

    railButton(&w, QStringLiteral("frame-text"))->click();
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("frame-text"))->title);
}

void ContextSwapRow::theContextToolbarSwapsWithTheSelection()
{
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));

    PageObject a;
    a.box = QRectF(10, 10, 100, 100);
    PageObject b;
    b.box = QRectF(200, 10, 100, 100);
    const QString first = w.publication()->addObject(a);
    const QString second = w.publication()->addObject(b);

    w.canvas()->setSelection({first});
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pointer-one-object-selected"))->title);

    w.canvas()->setSelection({first, second});
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pointer-several-objects-selected"))
                 ->title);

    w.canvas()->clearSelection();
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pages-nothing-selected"))->title);
}

void ContextSwapRow::theContextToolbarComesAndGoesWithTheSelection()
{
    // §8.1, JAN-476 — the half of option 2 that the swap test above does not
    // reach. That one asserts *what* the bar says; this asserts *whether it is
    // there at all*, which is the whole reason the window now opens with one
    // row instead of three. Without it the bar could be permanently visible
    // and every existing context test would still pass.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    // At rest the row it would show is §9.1's publication bar, which is not
    // what the window is about with nothing selected.
    QVERIFY(bar->isHidden());

    PageObject a;
    a.box = QRectF(10, 10, 100, 100);
    const QString first = w.publication()->addObject(a);

    w.canvas()->setSelection({first});
    QVERIFY(!bar->isHidden());
    // Visible *and* about the selection — a bar that appeared still carrying
    // the publication's controls would be a worse answer than none.
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pointer-one-object-selected"))->title);

    w.canvas()->clearSelection();
    QVERIFY(bar->isHidden());
}

void ContextSwapRow::tickingContextTakesTheBarOffTheSelectionsHands()
{
    // The latch in `wireAppActions`: a person who has asked for the row by
    // name should not lose it to their next click on the page. Asserted
    // because the only way to notice it by hand is to tick the box and then
    // click away, and the failure looks like a flicker rather than a bug.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);
    QVERIFY(bar->isHidden());

    QAction *tick = w.action(QStringLiteral("view.toolbars.context"));
    QVERIFY(tick && tick->isCheckable());
    QVERIFY(!tick->isChecked());

    tick->trigger();
    QVERIFY(tick->isChecked());
    QVERIFY(!bar->isHidden());

    // The selection changing both ways no longer moves it.
    PageObject a;
    a.box = QRectF(10, 10, 100, 100);
    const QString first = w.publication()->addObject(a);
    w.canvas()->setSelection({first});
    QVERIFY(!bar->isHidden());
    w.canvas()->clearSelection();
    QVERIFY2(!bar->isHidden(),
             "the context bar was asked for by name and the selection took it away again");

    // And the tick still closes it.
    tick->trigger();
    QVERIFY(bar->isHidden());
}

void ContextSwapRow::oneSelectedTextObjectShowsItsOwnRowWithTheGenericRunAppended()
{
    // JAN-1034, found on Jan's "6" by JAN-1026: §8.1 rule 4 is "the bar for
    // that object type shows, with the generic object run (§9.2) appended",
    // and one selected text object under the Pointer showed §9.2 alone — no
    // font, size or text colour until the person double-clicked into it.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *p = w.publication();
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);
    QCOMPARE(w.canvas()->tool(), QStringLiteral("pointer"));

    const auto named = [&](const QString &label) {
        return bar->findChildren<QWidget *>(QStringLiteral("context:%1").arg(label));
    };
    const auto liveOnce = [&](const QString &label) {
        const QList<QWidget *> found = named(label);
        QVERIFY2(found.size() == 1,
                 qPrintable(QStringLiteral("%1 is on the bar %2 times").arg(label).arg(found.size())));
        QVERIFY2(found.first()->isEnabled(), qPrintable(label));
    };

    // --- artistic text: §9.9, then §9.2 ------------------------------------
    const QString art = scene.artisticText(QRectF(60, 60, 320, 90), QStringLiteral("6"));
    QVERIFY(!art.isEmpty());
    w.canvas()->setSelection({art});
    QApplication::processEvents();
    QVERIFY(!w.canvas()->isEditingText());
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("artistic-text"))->title);
    for (const QString &label :
         {QStringLiteral("Font"), QStringLiteral("Size"), QStringLiteral("Fill"),
          QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Width"),
          QStringLiteral("Height"), QStringLiteral("Rotation"),
          QStringLiteral("Bring to Front")}) {
        liveOnce(label);
        if (QTest::currentTestFailed())
            return;
    }
    // In that order: the type's row first, the generic run after it.
    const QList<QAction *> actions = bar->actions();
    const auto indexOf = [&](const QString &label) {
        for (int i = 0; i < actions.size(); ++i) {
            QWidget *widget = bar->widgetForAction(actions.at(i));
            if (widget && widget->objectName() == QStringLiteral("context:%1").arg(label))
                return i;
        }
        return -1;
    };
    QVERIFY(indexOf(QStringLiteral("Instant 3D")) < indexOf(QStringLiteral("X")));
    // Each counted against the row it came from.
    QVERIFY(!w.contextInertLabels(QStringLiteral("artistic-text")).contains(QStringLiteral("Fill")));
    QVERIFY(!w.contextInertLabels(QStringLiteral("pointer-one-object-selected"))
                 .contains(QStringLiteral("X")));

    // --- a text frame: §9.11, then §9.2, with one Rotation and one Text Wrap -
    const QString frame = p->addTextFrame(QRectF(60, 300, 300, 90));
    w.canvas()->setSelection({frame});
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("frame-text"))->title);
    for (const QString &label :
         {QStringLiteral("Columns"), QStringLiteral("Rotation"), QStringLiteral("Text Wrap"),
          QStringLiteral("X"), QStringLiteral("Width"), QStringLiteral("Bring to Front")}) {
        liveOnce(label);
        if (QTest::currentTestFailed())
            return;
    }

    // And a shape is still §9.2 on its own.
    const QString shape = scene.shape(QStringLiteral("rectangle"), QRectF(400, 100, 80, 80));
    w.canvas()->setSelection({shape});
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pointer-one-object-selected"))->title);
    QVERIFY(named(QStringLiteral("Font")).isEmpty());
}

#include "shell-context.moc"
