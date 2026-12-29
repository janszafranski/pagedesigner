// colour, fills, transparency and effects (parity H)
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"

#include "text/TextOutline.h" // the letters a Fill click is aimed at
#include "ui/ColourPanels.h" // SpectrumBlock, whose mapping is asserted below

#include <QScopeGuard>

// §7: the colour tools on the rail
class ColourToolRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theToolsRailOffersTheColourTools();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ColourToolRow, "colour/ColourToolRow", 1410, 1);

void ColourToolRow::theToolsRailOffersTheColourTools()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const auto barTitle = [&w] {
        const QToolBar *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
        return bar ? bar->windowTitle() : QString();
    };

    // §16.3: Fill, Transparency, Shadow and Mesh Warp are on the Tools rail,
    // and each brings its own bar.
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    chooseTool(&w, QStringLiteral("fill"));
    QCOMPARE(w.activeTool(), QStringLiteral("fill"));
    QCOMPARE(barTitle(), QStringLiteral("Fill"));
    chooseTool(&w, QStringLiteral("transparency"));
    QCOMPARE(barTitle(), QStringLiteral("Transparency"));
    chooseTool(&w, QStringLiteral("shadow"));
    QCOMPARE(barTitle(), QStringLiteral("Shadow"));

    // §9.34: Instant 3D replaces the bar while it is on, and the Attributes
    // toolbar's toggle is what turns it on.
    chooseTool(&w, QStringLiteral("pointer"));
    auto *instant = w.findChild<QToolButton *>(
        QStringLiteral("attributesToolbar:Instant 3D"));
    QVERIFY(instant);
    QVERIFY(instant->isEnabled());
    instant->click();
    QApplication::processEvents();
    QVERIFY(w.publication()->object(id)->effects.threeD.instant);
    QCOMPARE(barTitle(), QStringLiteral("Instant 3D"));
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Instant 3D"));

    // And off again, which puts the object's bar back.
    instant->click();
    QApplication::processEvents();
    QVERIFY(!w.publication()->object(id)->effects.threeD.instant);
    QCOMPARE(barTitle(), QStringLiteral("Pointer — one object selected"));

    // Every control on the four `P6` bars is either wired or honestly
    // disabled, and each bar is in the specification.
    for (const QString &row : {QStringLiteral("fill"), QStringLiteral("transparency"),
                               QStringLiteral("shadow"), QStringLiteral("instant-3d")}) {
        const UiSpec::ContextToolbar *spec = UiSpec::contextToolbarFor(row);
        QVERIFY2(spec, qPrintable(row));
        QVERIFY2(!spec->controls.isEmpty(), qPrintable(row));
    }
}

// §9.26: the Fill bar and the Fill tool
class FillRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theFillBarAppliesEveryFillType();
    void theFillToolDragsAGradientPathOnTheCanvas();
    void aClickFillsWithTheForegroundAndARightClickWithTheBackground();
    void aClickRecoloursOnlyThePartUnderThePointer();
    void aClickOnAPictureFloodFillsWithinTheTolerance();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(FillRow, "colour/FillRow", 1420, 5);

void FillRow::theFillBarAppliesEveryFillType()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
    w.canvas()->setSelection({id});
    chooseTool(&w, QStringLiteral("fill"));
    QApplication::processEvents();

    auto *type = w.findChild<QComboBox *>(QStringLiteral("context:Fill Type"));
    QVERIFY(type);
    QVERIFY(type->isEnabled());
    QCOMPARE(type->count(), 11);

    // Every type the bar offers really applies, and each is one undo entry.
    for (int i = 0; i < type->count(); ++i) {
        const Ink::FillType want = Ink::FillType(type->itemData(i).toInt());
        w.undoStack()->clear();
        type->setCurrentIndex(i);
        QApplication::processEvents();
        QCOMPARE(w.publication()->object(id)->fill.type, want);
        if (w.undoStack()->count() > 0) {
            QCOMPARE(w.undoStack()->count(), 1);
            QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Fill Type"));
        }
    }

    // The gradient operations on the bar: a stop added, the gradient
    // reversed, the path reset.
    type->setCurrentIndex(type->findData(int(Ink::FillType::Linear)));
    QApplication::processEvents();
    // Changing the type keeps the key colours it has: a linear fill arrived
    // at from a four-colour one is a four-stop ramp rather than a fill that
    // has quietly lost two of its colours.
    const Ink::Fill before = w.publication()->object(id)->fill;
    const int stops = before.stops.size();
    QVERIFY(stops >= 2);

    auto *addStop = w.findChild<QToolButton *>(QStringLiteral("context:Add Stop"));
    QVERIFY(addStop);
    w.undoStack()->clear();
    addStop->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->fill.stops.size(), stops + 1);
    QCOMPARE(w.undoStack()->count(), 1);

    auto *reverse = w.findChild<QToolButton *>(QStringLiteral("context:Reverse Gradient"));
    QVERIFY(reverse);
    reverse->click();
    QApplication::processEvents();
    QVERIFY(w.publication()->object(id)->fill.colour() == before.endColour());

    // The tint control tints the fill's colours in their own space.
    auto *tint = w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Tint"));
    QVERIFY(tint);
    tint->setValue(40);
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->fill.colour().tint, 40.0);
}

void FillRow::theFillToolDragsAGradientPathOnTheCanvas()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
    w.canvas()->setSelection({id});
    chooseTool(&w, QStringLiteral("fill"));
    QApplication::processEvents();
    w.undoStack()->clear();

    // `X9` p. 102: dragging across the object with the Fill tool gives it a
    // linear fill along the drag, from its own colour to white.
    const QJsonObject before = w.publication()->toJson();
    dragOnCanvas(w.canvas(), QPointF(110, 160), QPointF(290, 160));
    QApplication::processEvents();

    const PageObject *after = w.publication()->object(id);
    QCOMPARE(after->fill.type, Ink::FillType::Linear);
    QCOMPARE(after->fill.path.size(), 2);
    // The path is in the object's own unit box, so the drag's ends are 5% and
    // 95% across it — which is what makes the gradient survive a resize.
    QVERIFY(after->fill.path.at(0).x() < 0.15);
    QVERIFY(after->fill.path.at(1).x() > 0.85);
    QVERIFY(qAbs(after->fill.path.at(0).y() - 0.5) < 0.1);

    // One gesture, one undo entry, and an undo that restores the page exactly.
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Fill Path"));
    const QJsonObject gradient = w.publication()->toJson();
    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == before);
    w.undoStack()->redo();
    QVERIFY(w.publication()->toJson() == gradient);

    // And the handles can then be dragged: the start handle moves to where it
    // is put, and that is one more entry.
    w.undoStack()->clear();
    dragOnCanvas(w.canvas(), QPointF(110, 160), QPointF(150, 110));
    QApplication::processEvents();
    const PageObject *moved = w.publication()->object(id);
    QVERIFY(moved->fill.path.at(0).x() > 0.15);
    QVERIFY(moved->fill.path.at(0).y() < 0.3);
    QCOMPARE(w.undoStack()->count(), 1);
}

void FillRow::aClickFillsWithTheForegroundAndARightClickWithTheBackground()
{
    // JAN-1029: a click with the Fill tool did nothing — only a drag did
    // anything, and it made a gradient. Now a click fills the object under it
    // solid with the foreground colour and a right-click with the background,
    // selected or not, each as one undo entry.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    CanvasView *canvas = w.canvas();
    const QString left = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
    const QString right = scene.shape(QStringLiteral("rectangle"), QRectF(350, 100, 200, 120));
    canvas->setSelection({});
    chooseTool(&w, QStringLiteral("fill"));
    QApplication::processEvents();

    const Ink::Colour red = Ink::Colour::fromQColor(QColor(200, 30, 30));
    const Ink::Colour blue = Ink::Colour::fromQColor(QColor(30, 30, 200));
    canvas->setFillForeground(red);
    canvas->setFillBackground(blue);

    const auto click = [canvas](Qt::MouseButton button, const QPointF &page) {
        const QPoint at = canvas->toViewport(page).toPoint();
        QTest::mousePress(canvas->viewport(), button, Qt::NoModifier, at);
        QTest::mouseRelease(canvas->viewport(), button, Qt::NoModifier, at);
        QApplication::processEvents();
    };

    // A left click on an unselected object: solid foreground, one entry.
    w.undoStack()->clear();
    const QJsonObject before = w.publication()->toJson();
    click(Qt::LeftButton, QPointF(200, 160));
    QCOMPARE(w.publication()->object(left)->fill.type, Ink::FillType::Solid);
    QVERIFY(w.publication()->object(left)->fill.colour() == red);
    QCOMPARE(canvas->selection(), QStringList{left});
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Fill Colour"));
    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == before);
    w.undoStack()->redo();

    // A right-click on the other one: solid background, one entry, and no
    // context menu — with the Fill tool the right button fills.
    w.undoStack()->clear();
    const QJsonObject beforeRight = w.publication()->toJson();
    click(Qt::RightButton, QPointF(450, 160));
    QCOMPARE(w.publication()->object(right)->fill.type, Ink::FillType::Solid);
    QVERIFY(w.publication()->object(right)->fill.colour() == blue);
    QCOMPARE(w.undoStack()->count(), 1);
    QMenu *menu = w.findChild<QMenu *>(QStringLiteral("canvas:contextMenu"));
    QVERIFY2(!menu || !menu->isVisible(), "a right-click with the Fill tool opened the menu");
    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == beforeRight);
    w.undoStack()->redo();

    // A click replaces a gradient with the flat colour, too.
    dragOnCanvas(canvas, QPointF(110, 160), QPointF(290, 160));
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(left)->fill.type, Ink::FillType::Linear);
    click(Qt::LeftButton, QPointF(200, 140));
    QCOMPARE(w.publication()->object(left)->fill.type, Ink::FillType::Solid);
    QVERIFY(w.publication()->object(left)->fill.colour() == red);

    // A click on bare page fills the page's background (JAN-1046): a
    // rectangle at the back covering the page and its bleed, one entry.
    w.undoStack()->clear();
    const int count = w.publication()->objects().size();
    click(Qt::LeftButton, QPointF(320, 500));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Page Background"));
    QCOMPARE(w.publication()->objects().size(), count + 1);
    const PageObject &background = w.publication()->objects().first();
    QVERIFY(background.fill.colour() == red);
    QVERIFY(background.box.contains(QRectF(QPointF(0, 0),
                                           QSizeF(w.publication()->setup().width,
                                                  w.publication()->setup().height))));
    w.undoStack()->undo();
    QCOMPARE(w.publication()->objects().size(), count);

    // But not over a master's objects: a page's own objects are drawn above
    // its master's, so a background there would hide them. The click says so
    // and changes nothing.
    {
        Publication *pub = w.publication();
        const QString master = pub->pages().at(pub->currentPageIndex()).masterId();
        QVERIFY(!master.isEmpty());
        pub->setEditingMaster(master);
        PageObject banner;
        banner.type = ObjectType::Rectangle;
        banner.box = QRectF(0, 0, 100, 40);
        banner.fill = Ink::Fill::solidRgb(Qt::gray);
        pub->addObject(banner);
        pub->setEditingMaster(QString());
        w.undoStack()->clear();
        click(Qt::LeftButton, QPointF(320, 500));
        QCOMPARE(pub->objects().size(), count);
        QCOMPARE(w.undoStack()->count(), 0);
    }

    // The bar shows both colours and swaps them.
    w.findChild<QToolButton *>(QStringLiteral("context:Swap Colours"))->click();
    QApplication::processEvents();
    QVERIFY(canvas->fillForeground() == blue);
    QVERIFY(canvas->fillBackground() == red);
    auto *fg = w.findChild<QToolButton *>(QStringLiteral("context:Foreground Colour"));
    auto *bg = w.findChild<QToolButton *>(QStringLiteral("context:Background Colour"));
    QVERIFY(fg && fg->isEnabled() && !fg->icon().isNull());
    QVERIFY(bg && bg->isEnabled() && !bg->icon().isNull());
    // Each swatch is painted with the colour it holds, so after the swap the
    // foreground shows blue and the background red.
    const QColor fgShown = fg->icon().pixmap(8, 8).toImage().pixelColor(4, 4);
    const QColor bgShown = bg->icon().pixmap(8, 8).toImage().pixelColor(4, 4);
    QVERIFY2(fgShown.blue() > fgShown.red() && bgShown.red() > bgShown.blue(),
             qPrintable(fgShown.name() + QLatin1Char(' ') + bgShown.name()));
    click(Qt::LeftButton, QPointF(200, 160));
    QVERIFY(w.publication()->object(left)->fill.colour() == blue);

    // And a right-drag still pans rather than fills.
    w.undoStack()->clear();
    const QPoint from = canvas->toViewport(QPointF(200, 160)).toPoint();
    QTest::mousePress(canvas->viewport(), Qt::RightButton, Qt::NoModifier, from);
    for (int step = 1; step <= 4; ++step)
        QTest::mouseMove(canvas->viewport(), from + QPoint(15 * step, 10 * step));
    QTest::mouseRelease(canvas->viewport(), Qt::RightButton, Qt::NoModifier,
                        from + QPoint(60, 40));
    QApplication::processEvents();
    QCOMPARE(w.undoStack()->count(), 0);
}

void FillRow::aClickRecoloursOnlyThePartUnderThePointer()
{
    // JAN-1046: Jan clicked the black outline of his "6" with red and the
    // whole page went red — the click set the fill of the text's box, which
    // is bigger than the page. A click recolours the part under the pointer
    // and nothing else: a shape's line or its inside, a letter of text, the
    // box behind the letters where only the box shows.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    CanvasView *canvas = w.canvas();
    Publication *pub = w.publication();

    const QString box = scene.shape(QStringLiteral("rectangle"), QRectF(60, 60, 200, 120));
    {
        PageObject o = *pub->object(box);
        o.line = Ink::Stroke::solidRgb(Qt::black, 12);
        pub->updateObject(o);
    }
    // Artistic text with a box fill bigger than its letters, as Jan's is.
    const QString text = scene.artisticText(QRectF(60, 300, 400, 300), QStringLiteral("O"));
    QVERIFY(!text.isEmpty());
    {
        PageObject o = *pub->object(text);
        o.fill = Ink::Fill::solidRgb(QColor(255, 240, 240));
        pub->updateObject(o);
        Text::Story story = *pub->story(o.storyId);
        Text::CharFormat big;
        big.size = 200;
        big.colour = Ink::Colour::fromQColor(Qt::black);
        story.applyCharFormat(Text::Range(story.begin(), story.end()), big);
        pub->setStory(story);
    }
    chooseTool(&w, QStringLiteral("fill"));
    QApplication::processEvents();
    const Ink::Colour red = Ink::Colour::fromQColor(QColor(220, 20, 20));
    canvas->setFillForeground(red);

    const auto click = [canvas](const QPointF &page) {
        const QPoint at = canvas->toViewport(page).toPoint();
        QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        QApplication::processEvents();
    };

    // The shape's line: the line goes red, the inside stays as it was.
    const Ink::Fill inside = pub->object(box)->fill;
    QCOMPARE(canvas->fillTargetAt(QPointF(61, 120)).part, CanvasView::FillTarget::Part::Line);
    w.undoStack()->clear();
    click(QPointF(61, 120));
    QVERIFY(pub->object(box)->line.colour() == red);
    QVERIFY(pub->object(box)->fill == inside);
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Line Colour"));

    // The shape's inside: the fill, and only the fill.
    QCOMPARE(canvas->fillTargetAt(QPointF(160, 120)).part, CanvasView::FillTarget::Part::Fill);
    click(QPointF(160, 120));
    QVERIFY(pub->object(box)->fill.colour() == red);

    // A point on the letter's ink, found from the layout's own outline.
    const PageObject *o = pub->object(text);
    const Text::FrameResult *frame = pub->layoutFor(o->storyId).frame(o->id);
    QVERIFY(frame && !frame->lines.isEmpty());
    const QPainterPath letters = Text::glyphOutline(frame->lines.first());
    QPointF onInk;
    bool found = false;
    const QRectF r = letters.boundingRect();
    for (double y = r.top(); y < r.bottom() && !found; y += 2)
        for (double x = r.left(); x < r.right() && !found; x += 2)
            // Well inside the stroke, not on its edge.
            if (letters.contains(QPointF(x, y)) && letters.contains(QPointF(x - 4, y))
                && letters.contains(QPointF(x + 4, y)) && letters.contains(QPointF(x, y - 4))
                && letters.contains(QPointF(x, y + 4))) {
                onInk = QPointF(x, y);
                found = true;
            }
    QVERIFY(found);

    // Clicking the letter recolours the letter: the box behind it is untouched.
    const Ink::Fill behind = o->fill;
    QCOMPARE(canvas->fillTargetAt(onInk).part, CanvasView::FillTarget::Part::Text);
    w.undoStack()->clear();
    const QJsonObject before = pub->toJson();
    click(onInk);
    QVERIFY(pub->object(text)->fill == behind);
    const Text::Story *story = pub->story(pub->object(text)->storyId);
    QVERIFY(story->charFormatOf(Text::Range(story->begin(), story->end())).colour == red);
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Text Colour"));
    w.undoStack()->undo();
    QVERIFY(pub->toJson() == before);

    // The hole in the "O" is inside the letter: a paint bucket fills that
    // closed area and only it, as a new shape just above the text — not the
    // box, which would turn the whole background red.
    const QPointF hole = r.center();
    QVERIFY(!letters.contains(hole));
    QCOMPARE(canvas->fillTargetAt(hole).part, CanvasView::FillTarget::Part::Enclosed);
    const int count = pub->objects().size();
    w.undoStack()->clear();
    click(hole);
    QCOMPARE(pub->objects().size(), count + 1);
    QVERIFY(pub->object(text)->fill == behind);
    int at = -1;
    for (int i = 0; i < pub->objects().size(); ++i)
        if (pub->objects().at(i).id == text)
            at = i;
    QVERIFY(at >= 0 && at + 1 < pub->objects().size());
    const PageObject &counter = pub->objects().at(at + 1);
    QCOMPARE(counter.type, ObjectType::Curves);
    QVERIFY(counter.fill.colour() == red);
    QVERIFY(counter.outline().contains(hole));
    QVERIFY(!counter.bounds().contains(r)); // the counter, not the whole letter
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Fill Region"));
    w.undoStack()->undo();
    QCOMPARE(pub->objects().size(), count);
}

void FillRow::aClickOnAPictureFloodFillsWithinTheTolerance()
{
    // JAN-1046: on a picture a click is a paint bucket — the connected patch
    // of the clicked colour, within the Tolerance, and nothing else. The
    // picture's file on disk is not touched: the filled picture is embedded.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    CanvasView *canvas = w.canvas();
    Publication *pub = w.publication();

    // Left third pure red, middle third a red 20 levels off, right third
    // blue, and an island of pure red inside the blue.
    const QString path = m_dir.filePath(QStringLiteral("bucket.png"));
    {
        QImage image(300, 100, QImage::Format_ARGB32);
        image.fill(QColor(200, 0, 0));
        QPainter p(&image);
        p.fillRect(100, 0, 100, 100, QColor(220, 0, 0));
        p.fillRect(200, 0, 100, 100, QColor(0, 0, 200));
        p.fillRect(240, 40, 20, 20, QColor(200, 0, 0));
        p.end();
        QVERIFY(image.save(path));
    }
    const QByteArray onDisk = [&path] {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }();
    const QString id = scene.picture(path, QRectF(60, 60, 300, 100));
    QVERIFY(!id.isEmpty());

    chooseTool(&w, QStringLiteral("fill"));
    QApplication::processEvents();
    canvas->setFillForeground(Ink::Colour::fromQColor(QColor(0, 200, 0)));
    auto *tolerance = w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Tolerance"));
    auto *contiguous = w.findChild<QToolButton *>(QStringLiteral("context:Contiguous"));
    QVERIFY(tolerance && contiguous);
    QVERIFY(contiguous->isCheckable() && contiguous->isChecked());

    const auto click = [canvas](const QPointF &page) {
        const QPoint at = canvas->toViewport(page).toPoint();
        QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        QApplication::processEvents();
    };
    const auto pixel = [pub, id](int x, int y) {
        return Doc::pictureBits(pub, *pub->object(id)).image.pixelColor(x, y);
    };
    const QColor green(0, 200, 0);

    QCOMPARE(canvas->fillTargetAt(QPointF(110, 110)).part, CanvasView::FillTarget::Part::Picture);

    // No tolerance: the left third only.
    tolerance->setValue(0);
    w.undoStack()->clear();
    const QJsonObject before = pub->toJson();
    click(QPointF(110, 110));
    QCOMPARE(pixel(50, 50), green);
    QCOMPARE(pixel(150, 50), QColor(220, 0, 0));
    QCOMPARE(pixel(250, 50), QColor(200, 0, 0)); // the island is not connected
    QCOMPARE(pixel(220, 50), QColor(0, 0, 200));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Fill Picture"));
    QVERIFY(pub->object(id)->picture.isEmbedded());
    w.undoStack()->undo();
    QVERIFY(pub->toJson() == before);

    // A wider tolerance spreads into the near red, and still not the blue.
    tolerance->setValue(50);
    click(QPointF(110, 110));
    QCOMPARE(pixel(50, 50), green);
    QCOMPARE(pixel(150, 50), green);
    QCOMPARE(pixel(220, 50), QColor(0, 0, 200));
    QCOMPARE(pixel(250, 50), QColor(200, 0, 0));
    w.undoStack()->undo();

    // The pixel the click lands on is the one under the pointer: the island
    // is 20 pixels across, and a click in its middle fills it and only it.
    tolerance->setValue(0);
    click(QPointF(60 + 250, 60 + 50));
    QCOMPARE(pixel(250, 50), green);
    QCOMPARE(pixel(241, 41), green);
    QCOMPARE(pixel(238, 50), QColor(0, 0, 200));
    QCOMPARE(pixel(50, 50), QColor(200, 0, 0));
    w.undoStack()->undo();

    // Contiguous off: every matching pixel, the island too.
    tolerance->setValue(0);
    contiguous->click();
    QVERIFY(!canvas->fillContiguous());
    click(QPointF(110, 110));
    QCOMPARE(pixel(50, 50), green);
    QCOMPARE(pixel(250, 50), green);
    QCOMPARE(pixel(150, 50), QColor(220, 0, 0));

    // And the linked file on disk is exactly as it was.
    QFile f(path);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QVERIFY(f.readAll() == onDisk);
}

// JAN-1102: the strip of page beside a picture. On Jan's cover his logo's
// frame stops 25pt short of the page's left edge, and what shows there is
// the hollow of the big "6" behind it. Frame Fill, Select and Fill, the Fill
// tool and the Brush all left it white, and none of them said why. Each now
// colours it, or says plainly why it cannot and what will.
class StripBesideAPictureRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theFillToolFillsTheStripAndLeavesThePictureOnTop();
    void aSelectionPastThePicturesEdgeFillsBothParts();
    void aFrameFillThePictureHidesSaysSo();
    void theBrushSaysWhatToDoOffThePicture();

private:
    /** Jan's layout, saved and opened again as his was: a big "O" with a
     *  pale box, and an opaque red picture whose frame starts in the O's
     *  hollow. Opening from a file is the point — a list read from disk has
     *  no spare room, and the Fill tool's shape was put on top of everything
     *  only when adding it moved the list (JAN-1102). Returns the picture's
     *  id and sets @a strip to a point of the hollow left of the frame. */
    QString janCover(MainWindow *w, QPointF *strip, QString *text);
    /** The page as printed, at 2 pixels a point, sampled at @a page. */
    static QColor shown(MainWindow *w, const QPointF &page);
    static bool anyHint(const QSignalSpy &hints, const QString &part)
    {
        for (const QList<QVariant> &h : hints)
            if (h.first().toString().contains(part))
                return true;
        return false;
    }
};

PAGEDESIGNER_WINDOW_ROW_GROUP(StripBesideAPictureRow, "colour/StripBesideAPictureRow", 1425, 4);

QString StripBesideAPictureRow::janCover(MainWindow *w, QPointF *strip, QString *text)
{
    {
        Scene scene(w);
        Publication *pub = w->publication();
        *text = scene.artisticText(QRectF(60, 300, 400, 300), QStringLiteral("O"));
        if (text->isEmpty())
            return {};
        PageObject o = *pub->object(*text);
        o.fill = Ink::Fill::solidRgb(QColor(255, 242, 240));
        pub->updateObject(o);
        Text::Story story = *pub->story(o.storyId);
        Text::CharFormat big;
        big.size = 200;
        big.colour = Ink::Colour::fromQColor(QColor(166, 56, 56));
        story.applyCharFormat(Text::Range(story.begin(), story.end()), big);
        pub->setStory(story);
    }
    Publication *pub = w->publication();
    const PageObject *o = pub->object(*text);
    const Text::FrameResult *frame = pub->layoutFor(o->storyId).frame(o->id);
    if (!frame || frame->lines.isEmpty())
        return {};
    const QPainterPath letters = Text::glyphOutline(frame->lines.first());
    const QPointF hole = letters.boundingRect().center();
    if (letters.contains(hole) || letters.contains(hole - QPointF(12, 0)))
        return {};

    const QString path = m_dir.filePath(QStringLiteral("logo.png"));
    QImage logo(300, 80, QImage::Format_ARGB32);
    logo.fill(QColor(200, 0, 0));
    if (!logo.save(path))
        return {};
    const QString id = pub->placePicture(QRectF(hole.x(), hole.y() - 20, 300, 80), path, false);

    // Saved and opened again, as Jan's cover was.
    const QString file = m_dir.filePath(QStringLiteral("cover.pagc"));
    QString error;
    if (!Doc::PagcFile::write(file, pub, &error))
        return {};
    pub->setModified(false);
    if (!w->openFile(file))
        return {};
    w->canvas()->setViewOption(QStringLiteral("snapping"), false);
    w->canvas()->zoomToFitPage();
    QApplication::processEvents();
    *strip = hole - QPointF(10, 0);
    return id;
}

QColor StripBesideAPictureRow::shown(MainWindow *w, const QPointF &page)
{
    const Doc::PageSetup setup = w->publication()->setup();
    const QImage image = Render::thumbnail(
        w->publication(), w->publication()->currentPageIndex(),
        QSize(qRound(setup.width * 2), qRound(setup.height * 2)));
    const double s = image.width() / setup.width;
    return image.pixelColor(int(page.x() * s), int(page.y() * s));
}

void StripBesideAPictureRow::theFillToolFillsTheStripAndLeavesThePictureOnTop()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QPointF strip;
    QString text;
    const QString id = janCover(&w, &strip, &text);
    QVERIFY(!id.isEmpty());
    Publication *pub = w.publication();
    CanvasView *canvas = w.canvas();
    const QPointF onPicture = pub->object(id)->box.center();
    QCOMPARE(shown(&w, strip), QColor(255, 242, 240));
    QCOMPARE(shown(&w, onPicture), QColor(200, 0, 0));

    chooseTool(&w, QStringLiteral("fill"));
    QApplication::processEvents();
    const QColor green(0, 160, 0);
    canvas->setFillForeground(Ink::Colour::fromQColor(green));
    QCOMPARE(canvas->fillTargetAt(strip).part, CanvasView::FillTarget::Part::Enclosed);
    w.undoStack()->clear();
    const QPoint at = canvas->toViewport(strip).toPoint();
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, at);
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, at);
    QApplication::processEvents();
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Fill Region"));

    // The strip is coloured, and the picture is still on top of the shape:
    // the shape went in just above the letter, not above everything.
    QCOMPARE(shown(&w, strip), green);
    QCOMPARE(shown(&w, onPicture), QColor(200, 0, 0));
    int textAt = -1, pictureAt = -1;
    for (int i = 0; i < pub->objects().size(); ++i) {
        if (pub->objects().at(i).id == text)
            textAt = i;
        if (pub->objects().at(i).id == id)
            pictureAt = i;
    }
    QVERIFY(textAt >= 0 && pictureAt > textAt + 1);
    QCOMPARE(pub->objects().at(textAt + 1).type, ObjectType::Curves);
}

void StripBesideAPictureRow::aSelectionPastThePicturesEdgeFillsBothParts()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QPointF strip;
    QString text;
    const QString id = janCover(&w, &strip, &text);
    QVERIFY(!id.isEmpty());
    Publication *pub = w.publication();
    CanvasView *canvas = w.canvas();
    const QRectF frame = pub->object(id)->box;
    QSignalSpy hints(canvas, &CanvasView::hint);

    // A box from the strip over the picture's edge: Jan's "select".
    chooseTool(&w, QStringLiteral("rectangle-select"));
    dragOnCanvas(canvas, strip - QPointF(5, 10), QPointF(frame.left() + 30, strip.y() + 10));
    QVERIFY(canvas->hasPixelSelection());
    QVERIFY(!hints.isEmpty());
    QVERIFY(anyHint(hints, QStringLiteral("past the picture's edge")));

    // And a colour: the picture's pixels inside the box and the strip beside
    // it both take it, as one undo step.
    const QColor green(0, 160, 0);
    w.undoStack()->clear();
    const QJsonObject before = pub->toJson();
    const int count = pub->objects().size();
    QVERIFY(canvas->fillPixelSelection(Ink::Colour::fromQColor(green)));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Fill Selection"));
    QCOMPARE(pub->objects().size(), count + 1);
    QCOMPARE(shown(&w, strip), green);
    QCOMPARE(shown(&w, QPointF(frame.left() + 15, strip.y())), green);
    QCOMPARE(shown(&w, QPointF(frame.left() + 60, strip.y())), QColor(200, 0, 0));
    w.undoStack()->undo();
    QVERIFY(pub->toJson() == before);

    // A selection inside the picture only has nothing past its edge, and
    // fills the pixels alone, as before.
    canvas->clearPixelSelection();
    dragOnCanvas(canvas, QPointF(frame.left() + 10, frame.top() + 10),
                 QPointF(frame.left() + 40, frame.top() + 40));
    QVERIFY(canvas->hasPixelSelection());
    QVERIFY(canvas->fillPixelSelection(Ink::Colour::fromQColor(green)));
    QCOMPARE(pub->objects().size(), count);
    QCOMPARE(shown(&w, strip), QColor(255, 242, 240));
}

void StripBesideAPictureRow::aFrameFillThePictureHidesSaysSo()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QPointF strip;
    QString text;
    const QString id = janCover(&w, &strip, &text);
    QVERIFY(!id.isEmpty());
    Publication *pub = w.publication();
    CanvasView *canvas = w.canvas();
    QSignalSpy hints(canvas, &CanvasView::hint);
    const auto said = [&hints] {
        for (const QList<QVariant> &h : hints)
            if (h.first().toString().contains(QStringLiteral("covers the whole of its frame")))
                return true;
        return false;
    };

    // Jan's frame already had the red fill he gave it: giving it again
    // changes nothing, and that is exactly when it most needs saying why.
    {
        PageObject o = *pub->object(id);
        o.fill = Ink::Fill::solidRgb(QColor(0, 160, 0));
        pub->updateObject(o);
    }
    canvas->setSelection({id});
    auto *panel = w.findChild<ColourPanelBase *>();
    QVERIFY(panel);
    panel->setTarget(ColourPanelBase::Target::Fill);
    ColourPanelBase::applyToTarget(pub, w.undoStack(), canvas,
                                   Ink::Colour::fromQColor(QColor(0, 160, 0)), true);
    QVERIFY(said());
    QCOMPARE(shown(&w, strip), QColor(255, 242, 240)); // the strip is not the frame's

    // A letterboxed picture shows its frame's fill beside it, so there is
    // nothing to explain — and the fill is drawn there.
    hints.clear();
    {
        PageObject o = *pub->object(id);
        o.picture.fit = Pic::Fit::ScaleToMinimum;
        o.box.setHeight(160);
        pub->updateObject(o);
    }
    QVERIFY(!canvas->explainHiddenFill({id}));
    const QRectF box = pub->object(id)->box;
    QCOMPARE(shown(&w, QPointF(box.center().x(), box.bottom() - 5)), QColor(0, 160, 0));
    QCOMPARE(shown(&w, box.center()), QColor(200, 0, 0));
}

void StripBesideAPictureRow::theBrushSaysWhatToDoOffThePicture()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QPointF strip;
    QString text;
    const QString id = janCover(&w, &strip, &text);
    QVERIFY(!id.isEmpty());
    Publication *pub = w.publication();
    CanvasView *canvas = w.canvas();
    const QRectF frame = pub->object(id)->box;
    QSignalSpy hints(canvas, &CanvasView::hint);
    chooseTool(&w, QStringLiteral("brush"));
    QApplication::processEvents();
    canvas->setFillForeground(Ink::Colour::fromQColor(QColor(0, 160, 0)));

    // On the strip: nothing to paint, and it says what will colour it.
    w.undoStack()->clear();
    dragOnCanvas(canvas, strip - QPointF(0, 8), strip + QPointF(0, 8));
    QCOMPARE(w.undoStack()->count(), 0);
    QVERIFY(!hints.isEmpty());
    QVERIFY(anyHint(hints, QStringLiteral("Fill tool")));

    // From the picture out over its edge: the picture is painted, and the
    // part of the stroke past the edge is said to have done nothing.
    hints.clear();
    dragOnCanvas(canvas, QPointF(frame.left() + 40, strip.y()), strip);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Brush Stroke"));
    QVERIFY(!hints.isEmpty());
    QVERIFY(anyHint(hints, QStringLiteral("past its edge")));
}

// §9.28: the Shadow tool's handles
class ShadowRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theShadowToolsHandlesChangeTheShadow();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ShadowRow, "colour/ShadowRow", 1430, 1);

void ShadowRow::theShadowToolsHandlesChangeTheShadow()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
    w.canvas()->setSelection({id});
    chooseTool(&w, QStringLiteral("shadow"));
    QApplication::processEvents();

    // A press on an object with no shadow gives it one — the tool is a tool.
    w.undoStack()->clear();
    const QJsonObject before = w.publication()->toJson();
    dragOnCanvas(w.canvas(), QPointF(200, 160), QPointF(220, 180));
    QApplication::processEvents();
    const PageObject *shadowed = w.publication()->object(id);
    const Doc::Effect *shadow = shadowed->effects.effect(Doc::EffectKind::DropShadow);
    QVERIFY(shadow);
    // The origin handle followed the drag, so the shadow is offset by it.
    QVERIFY(qAbs(shadow->offsetX - 20.0) < 2.0);
    QVERIFY(qAbs(shadow->offsetY - 20.0) < 2.0);
    // Adding the shadow and dragging it into place is **one** gesture and so
    // one undo entry, which undoes exactly.
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Shadow"));
    const QJsonObject after = w.publication()->toJson();
    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == before);
    w.undoStack()->redo();
    QVERIFY(w.publication()->toJson() == after);

    // The bar reads the same shadow and writes it back: §9.28's eleven
    // controls over the same effect the handles drag. The effect is read
    // again rather than through the pointer from before: undo replaced the
    // object it pointed into.
    const double blurNow = w.publication()
                               ->object(id)
                               ->effects.effect(Doc::EffectKind::DropShadow)
                               ->blur;
    // Undo reloads the publication, which drops the selection — so the object
    // is picked again, the way a person would, before the bar is driven.
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    auto *blur = w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Blur"));
    QVERIFY(blur);
    QVERIFY(qAbs(blur->value() - blurNow) < 0.01);
    w.undoStack()->clear();
    blur->setValue(14);
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->effects.effect(Doc::EffectKind::DropShadow)->blur,
             14.0);
    QCOMPARE(w.undoStack()->count(), 1);

    // §9.28's Shadow Kind is a `radio` ×2, which the control vocabulary builds
    // as one checkable button: unchecked Basic, checked Skewed.
    auto *kind = w.findChild<QToolButton *>(QStringLiteral("context:Shadow Kind"));
    QVERIFY(kind);
    QVERIFY(kind->isCheckable());
    kind->click();
    QApplication::processEvents();
    QVERIFY(w.publication()->object(id)->effects.effect(Doc::EffectKind::DropShadow)->skewed);

    auto *remove = w.findChild<QToolButton *>(QStringLiteral("context:Remove Shadow"));
    QVERIFY(remove);
    remove->click();
    QApplication::processEvents();
    QVERIFY(!w.publication()->object(id)->effects.effect(Doc::EffectKind::DropShadow));
}

// the palette the Swatches panel opens on (JAN-1030)
class SwatchesOpeningRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void swatchesOpensOnAPaletteWithColoursInIt();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(SwatchesOpeningRow, "colour/SwatchesOpeningRow", 1442, 1);

void SwatchesOpeningRow::swatchesOpensOnAPaletteWithColoursInIt()
{
    // Raise the Swatches tab the way a person clicks it.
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
    const QString file = m_dir.filePath(QStringLiteral("own-palette.pagc"));
    {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
        QVERIFY(w.publication()->palette().swatches().size() < 8);
        showSwatches(w);
        auto *palette = w.findChild<QComboBox *>(QStringLiteral("panel:swatches:Palette"));
        auto *grid = w.findChild<QListWidget *>(QStringLiteral("panel:swatches:Swatches"));
        auto *newSwatch = w.findChild<QToolButton *>(QStringLiteral("panel:swatches:New Swatch"));
        QVERIFY(palette && grid && newSwatch);

        // A new document's own palette is a colour or two, so the panel opens
        // on Standard RGB and red is a click away.
        QCOMPARE(palette->currentData().toString(), QStringLiteral("standard-rgb"));
        QVERIFY(grid->count() > 8);
        QCOMPARE(grid->item(2)->toolTip(), QStringLiteral("Red"));
        QVERIFY(!newSwatch->isEnabled());

        // Switching to the Publication Palette makes it editable at once.
        palette->setCurrentIndex(palette->findData(QStringLiteral("publication")));
        QApplication::processEvents();
        QVERIFY(newSwatch->isEnabled());
        QCOMPARE(grid->count(), w.publication()->palette().swatches().size());

        // Once chosen, the palette stays put while the document changes.
        Ink::Palette own = w.publication()->palette();
        for (int i = 0; i < 8; ++i)
            own.add(Ink::Swatch{QStringLiteral("Brand %1").arg(i),
                                Ink::Colour::rgb8(30 * i, 40, 200 - 20 * i), false});
        w.publication()->setPalette(own);
        palette->setCurrentIndex(palette->findData(QStringLiteral("standard-cmyk")));
        QApplication::processEvents();
        scene.shape(QStringLiteral("ellipse"), QRectF(400, 100, 100, 100));
        QApplication::processEvents();
        QCOMPARE(palette->currentData().toString(), QStringLiteral("standard-cmyk"));

        w.publication()->setFilePath(file);
        QVERIFY(w.save());
    }
    {
        // A document that has a palette of its own opens on it.
        MainWindow w;
        w.resize(1440, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY2(w.openFile(file), qPrintable(w.hintText()));
        showSwatches(w);
        auto *palette = w.findChild<QComboBox *>(QStringLiteral("panel:swatches:Palette"));
        QVERIFY(palette);
        QCOMPARE(palette->currentData().toString(), QStringLiteral("publication"));
    }
}

// the six colour panels
class ColourPanelRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theSixColourPanelsApplyToTheSelection();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ColourPanelRow, "colour/ColourPanelRow", 1440, 1);

void ColourPanelRow::theSixColourPanelsApplyToTheSelection()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    // All six are real panels rather than the specification built and
    // disabled, and each is in the Studio. A panel is brought to the front of
    // its group before it is driven, the way a person clicks its tab: the
    // Studio is a tab bar and a panel that is not looked at does not rebuild
    // its gallery.
    const auto showPanel = [&w](const QString &name) {
        QWidget *panel = w.findChild<QWidget *>(QStringLiteral("panel:%1").arg(name));
        QVERIFY2(panel, qPrintable(name));
        // The panel sits inside a scroll area inside the group's tab widget,
        // so the tab to raise is whichever page the panel is a descendant of.
        bool raised = false;
        for (QTabWidget *tabs : w.findChildren<QTabWidget *>()) {
            for (int i = 0; i < tabs->count() && !raised; ++i) {
                QWidget *page = tabs->widget(i);
                if (page == panel || page->isAncestorOf(panel)) {
                    tabs->setCurrentIndex(i);
                    raised = true;
                }
            }
        }
        QVERIFY2(raised, qPrintable(name));
        QApplication::processEvents();
        QVERIFY2(panel->isVisible(), qPrintable(name));
    };
    for (const QString &name : {QStringLiteral("colour"), QStringLiteral("swatches"),
                                QStringLiteral("line"), QStringLiteral("transparency"),
                                QStringLiteral("styles"), QStringLiteral("schemes")}) {
        QVERIFY2(w.findChild<QWidget *>(QStringLiteral("panel:%1").arg(name)),
                 qPrintable(name));
    }

    // --- Colour: the model, the channels and the target ---
    showPanel(QStringLiteral("colour"));
    auto *model = w.findChild<QComboBox *>(QStringLiteral("panel:colour:Model"));
    auto *cyan = w.findChild<QDoubleSpinBox *>(QStringLiteral("panel:colour:Channels:Channel 1"));
    QVERIFY(model && cyan);
    // The JAN-632 census read this line as a no-op — "CMYK is already the
    // panel's default, so it sets the model to the value it already holds" —
    // and JAN-805 was written to that reading. Measured, it is wrong: CMYK is
    // the default of `build()`, but `setColour()` re-derives the drop-down from
    // the space of whatever colour it is handed (ColourPanels.cpp:823), and the
    // selection above handed it an RGB one. So the panel is on RGB here and
    // this genuinely changes the model.
    //
    // It is still no proof that the drop-down is connected, which is what the
    // census was really saying: the assertions below held with it connected to
    // nothing, because `fromFields()` read `m_model` either way. The proof is
    // the block further down, which starts from the CMYK this line establishes
    // and picks a model the panel is *not* on.
    QCOMPARE(model->currentData().toInt(), int(Ink::Space::Rgb));
    model->setCurrentIndex(model->findData(int(Ink::Space::Cmyk)));
    QApplication::processEvents();
    cyan->setValue(60);
    QApplication::processEvents();
    const Ink::Colour fill = w.publication()->object(id)->fill.colour();
    QCOMPARE(fill.space, Ink::Space::Cmyk);
    QCOMPARE(fill.cyan(), 0.6);

    // The Line target sends the next colour to the line instead.
    auto *lineTarget = w.findChild<QToolButton *>(QStringLiteral("panel:colour:Target:Line"));
    QVERIFY(lineTarget);
    lineTarget->click();
    QApplication::processEvents();
    cyan->setValue(20);
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->line.colour().cyan(), 0.2);
    // And the fill it set before is untouched.
    QCOMPARE(w.publication()->object(id)->fill.colour().cyan(), 0.6);

    // --- The Model drop-down (JAN-805) ---
    // Starting from CMYK, which is where the panel is, and picking RGB, which
    // it is not. Unconnected, every assertion in this block failed in a way a
    // person would have to notice: the rows stayed C/M/Y/K, four of them, 0…100,
    // and the next channel edit was read as RGB regardless.
    auto *fillTarget = w.findChild<QToolButton *>(QStringLiteral("panel:colour:Target:Fill"));
    QVERIFY(fillTarget);
    fillTarget->click();
    QApplication::processEvents();
    model->setCurrentIndex(model->findData(int(Ink::Space::Rgb)));
    QApplication::processEvents();

    // The rows now say what they mean: three of them, R first, 0…255.
    const auto channelRow = [&w](int n) {
        return w.findChild<QWidget *>(QStringLiteral("panel:colour:channelRow%1").arg(n));
    };
    QVERIFY(channelRow(1) && channelRow(4));
    auto *firstLabel = channelRow(1)->findChild<QLabel *>();
    QVERIFY(firstLabel);
    QCOMPARE(firstLabel->text(), QStringLiteral("R"));
    QCOMPARE(cyan->maximum(), 255.0);
    // RGB has three channels, so the fourth row is not on screen at all —
    // the K box left editable beside three RGB ones was the visible half of
    // the fault.
    QVERIFY(!channelRow(4)->isVisible());

    // And the colour that reaches the document is the RGB one. 128 is a red
    // channel here; under the fault it would have been read as 128% cyan.
    cyan->setValue(128);
    QApplication::processEvents();
    const Ink::Colour afterModel = w.publication()->object(id)->fill.colour();
    QCOMPARE(afterModel.space, Ink::Space::Rgb);
    QCOMPARE(afterModel.red(), 128.0 / 255.0);

    // --- The eyedropper (G6) ---
    // Pick from Screen is the one affordance of Python's colour button this
    // build did not have. It is always enabled, because the page can always
    // be sampled (JAN-1036, PickFromPageRow below); what depends on the
    // session is only whether other windows can be, and where they cannot the
    // hint says so in words.
    auto *fromScreen =
        w.findChild<QToolButton *>(QStringLiteral("panel:colour:Pick from Screen"));
    QVERIFY(fromScreen);
    QVERIFY(fromScreen->isEnabled());
    if (!ScreenColour::otherWindows().isEmpty())
        QCOMPARE(fromScreen->toolTip(), ScreenColour::tooltip());
    // This suite runs offscreen, where no other window can be read.
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QVERIFY(!ScreenColour::otherWindows().isEmpty());

    // §14.33's own copy of the button, held to the same contract. The dialog
    // is modal, so it is inspected from a timer and then cancelled — and a
    // cancelled Colour Selector returns the colour it was given.
    {
        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("colourSelectorDialog"));
            QVERIFY(dialog);
            auto *pick =
                dialog->findChild<QPushButton *>(QStringLiteral("colourPickFromScreen"));
            QVERIFY(pick);
            QVERIFY(pick->isEnabled());
            QCOMPARE(pick->toolTip(), ScreenColour::tooltip());
            opened = true;
            dialog->reject();
        });
        const Ink::Colour was = Ink::Colour::cmykPercent(10, 20, 30, 40);
        bool accepted = true;
        const Ink::Colour back =
            ColourDialogs::selectColour(&w, was, w.publication(), QString(), &accepted);
        QVERIFY(opened);
        QVERIFY(!accepted);
        QVERIFY(back == was);
    }

    // --- The rainbow block (JAN-745) ---
    // Jan's review of 18 December: "in WEB there is a colour block 'rainbow'
    // but it isn't in PAGE … where it should be". What is asserted is the
    // mapping and what a gesture does with it, not the painting: a block that
    // looks right and hands back a colour from somewhere else is the failure
    // worth catching, and it is invisible to the eye.
    auto *spectrum = w.findChild<SpectrumBlock *>(QStringLiteral("panel:colour:Spectrum"));
    QVERIFY(spectrum);
    QVERIFY(spectrum->isVisible());
    QVERIFY2(spectrum->height() >= 140,
             qPrintable(QStringLiteral("the block is %1px tall").arg(spectrum->height())));
    const int sw = spectrum->width();
    const int sh = spectrum->height();
    // The corners are the two ends of the vertical ramp and are exact: white
    // along the top edge, black along the foot, whatever the hue there.
    // `.rgb()` on both sides: a QColor carries the space it was made in, and
    // one built from HSV is not `operator==` to the same colour built from RGB.
    QCOMPARE(spectrum->colourAt(QPoint(0, 0)).rgb(), QColor(Qt::white).rgb());
    QCOMPARE(spectrum->colourAt(QPoint(sw - 1, sh - 1)).rgb(), QColor(Qt::black).rgb());
    // Hue runs left to right and wraps, so both edges are the same red.
    QCOMPARE(spectrum->colourAt(QPoint(0, sh / 2)).hue(), 0);
    QCOMPARE(spectrum->colourAt(QPoint(sw - 1, sh / 2)).hue(), 0);
    // A third across is green and two thirds blue, to within the rounding a
    // pixel of width buys.
    QVERIFY2(qAbs(spectrum->colourAt(QPoint(sw / 3, sh / 2)).hue() - 120) <= 2,
             qPrintable(QStringLiteral("a third across is hue %1")
                            .arg(spectrum->colourAt(QPoint(sw / 3, sh / 2)).hue())));
    QVERIFY2(qAbs(spectrum->colourAt(QPoint(2 * sw / 3, sh / 2)).hue() - 240) <= 2,
             qPrintable(QStringLiteral("two thirds across is hue %1")
                            .arg(spectrum->colourAt(QPoint(2 * sw / 3, sh / 2)).hue())));

    // And a click on it applies that colour to the armed target, as one undo
    // entry — the point of the block is reaching a colour that is in no
    // palette without typing three numbers for it.
    // `fillTarget` is the one found by the Model block above, which also armed
    // it and nothing between here and there disarms it. Clicked again rather
    // than assumed, so this block still says which target it means and does not
    // silently start testing the line if an edit above arms a different one.
    fillTarget->click();
    QApplication::processEvents();
    w.undoStack()->clear();
    const QPoint aimedAt(sw / 3, sh / 2);
    const QColor wanted = spectrum->colourAt(aimedAt);
    QTest::mouseClick(spectrum, Qt::LeftButton, Qt::NoModifier, aimedAt);
    QApplication::processEvents();
    const Ink::Colour landed = w.publication()->object(id)->fill.colour();
    QCOMPARE(QColor::fromRgbF(landed.red(), landed.green(), landed.blue()).rgb(),
             wanted.rgb());
    QCOMPARE(w.undoStack()->count(), 1);

    // --- Swatches: one click applies ---
    showPanel(QStringLiteral("swatches"));
    fillTarget->click();
    auto *palette = w.findChild<QComboBox *>(QStringLiteral("panel:swatches:Palette"));
    auto *swatches = w.findChild<QListWidget *>(QStringLiteral("panel:swatches:Swatches"));
    QVERIFY(palette && swatches);
    palette->setCurrentIndex(palette->findData(QStringLiteral("standard-cmyk")));
    QApplication::processEvents();
    QVERIFY(swatches->count() > 5);
    // "Make swatches box icons larger" (JAN-745). The cell *and* the pixmap in
    // it: a grid told to show 28px icons that is still handed 20px ones shows
    // the same swatch blown up, which is larger and worse.
    QCOMPARE(swatches->iconSize(), QSize(28, 28));
    QCOMPARE(swatches->item(1)->icon().availableSizes().value(0), QSize(28, 28));
    swatches->setCurrentRow(1); // Cyan, the first ink in the standard palette
    Q_EMIT swatches->itemClicked(swatches->item(1));
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->fill.colour().cyan(), 1.0);

    // --- Line: the properties, applied as they are set ---
    showPanel(QStringLiteral("line"));
    auto *style = w.findChild<QComboBox *>(QStringLiteral("panel:line:Style"));
    auto *ending = w.findChild<QComboBox *>(QStringLiteral("panel:line:End End"));
    QVERIFY(style && ending);
    style->setCurrentIndex(style->findData(int(Ink::LineStyle::DashDot)));
    ending->setCurrentIndex(ending->findData(int(Ink::Ending::Arrow)));
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->line.style, Ink::LineStyle::DashDot);
    QCOMPARE(w.publication()->object(id)->line.endEnding, Ink::Ending::Arrow);

    auto *border = w.findChild<QComboBox *>(QStringLiteral("panel:line:Border"));
    QVERIFY(border);
    border->setCurrentIndex(border->findData(QStringLiteral("border-deco")));
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->border.name, QStringLiteral("border-deco"));

    // --- Transparency: a gradient, then removed ---
    showPanel(QStringLiteral("transparency"));
    auto *gradient = w.findChild<QListWidget *>(
        QStringLiteral("panel:transparency:Gradient"));
    QVERIFY(gradient);
    gradient->setCurrentRow(0);
    Q_EMIT gradient->itemClicked(gradient->item(0));
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->transparency.type, Ink::FillType::Linear);
    auto *removeTransparency =
        w.findChild<QToolButton *>(QStringLiteral("panel:transparency:Remove"));
    QVERIFY(removeTransparency);
    removeTransparency->click();
    QApplication::processEvents();
    QVERIFY(w.publication()->object(id)->transparency.isNone());

    // --- Styles: one click applies a style, by name ---
    showPanel(QStringLiteral("styles"));
    auto *styles = w.findChild<QListWidget *>(QStringLiteral("panel:styles:Styles"));
    QVERIFY(styles);
    QVERIFY(styles->count() > 10);
    int softShadow = -1;
    for (int i = 0; i < styles->count(); ++i)
        if (styles->item(i)->data(Qt::UserRole).toString() == QLatin1String("Soft Shadow"))
            softShadow = i;
    QVERIFY(softShadow >= 0);
    styles->setCurrentRow(softShadow);
    Q_EMIT styles->itemClicked(styles->item(softShadow));
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->objectStyle, QStringLiteral("Soft Shadow"));
    QVERIFY(w.publication()->object(id)->effects.effect(Doc::EffectKind::DropShadow));

    // --- Schemes: one click repaints the publication ---
    showPanel(QStringLiteral("schemes"));
    auto *schemes = w.findChild<QListWidget *>(QStringLiteral("panel:schemes:Schemes"));
    QVERIFY(schemes);
    QVERIFY(schemes->count() >= 12);
    schemes->setCurrentRow(0);
    Q_EMIT schemes->itemClicked(schemes->item(0));
    QApplication::processEvents();
    QVERIFY(!w.publication()->scheme().isEmpty());
    // And a slot button assigns that *number* to the selection, which is how
    // a scheme reaches a new object (`X9` p. 100).
    auto *slot2 = w.findChild<QToolButton *>(QStringLiteral("panel:schemes:Scheme Colours:2"));
    QVERIFY(slot2);
    slot2->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->fill.colour().space, Ink::Space::Scheme);
    QCOMPARE(w.publication()->object(id)->fill.colour().slot, 2);
}


// JAN-1036: Pick from Screen picks off the page with no screen to read
class PickFromPageRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void pickFromScreenSamplesThePageItself();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PickFromPageRow, "colour/PickFromPageRow", 1444, 1);

void PickFromPageRow::pickFromScreenSamplesThePageItself()
{
    // Offscreen there is no screen on any route, which is exactly Jan's
    // Hyprland session with no Screenshot portal: the page has to be
    // sampleable from the window's own rendering, and a red rectangle on it
    // has to come back red.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
    PageObject red = *w.publication()->object(id);
    red.fill = Ink::Fill::solidRgb(QColor(220, 20, 30));
    w.publication()->updateObject(red);
    w.canvas()->setSelection({});
    w.activateWindow();
    QApplication::processEvents();

    const QPoint onRed = w.canvas()->viewport()->mapTo(
        &w, w.canvas()->toViewport(QPointF(200, 160)).toPoint());

    // Whatever the picker is doing, it is answered from a timer — and if it
    // never comes up, Escape-from-a-timer would not reach it either, so a
    // missing popup fails rather than hangs.
    const auto clickWhenUp = [&w](const QPoint &where, bool *clicked) {
        QTimer::singleShot(0, &w, [&w, where, clicked] {
            auto *dropper = w.findChild<QWidget *>(QStringLiteral("screenColourDropper"));
            if (!dropper || !dropper->isVisible())
                return;
            QCOMPARE(dropper->size(), w.size());
            QTest::mouseClick(dropper, Qt::LeftButton, {}, where);
            *clicked = true;
        });
    };

    bool clicked = false;
    clickWhenUp(onRed, &clicked);
    const QColor sampled = ScreenColour::pick();
    QVERIFY(clicked);
    QVERIFY(sampled.isValid());
    QCOMPARE(sampled, QColor(220, 20, 30));

    // Escape is a cancel, and a cancel is an invalid colour, never black.
    QTimer::singleShot(0, &w, [&w] {
        if (auto *dropper = w.findChild<QWidget *>(QStringLiteral("screenColourDropper")))
            QTest::keyClick(dropper, Qt::Key_Escape);
    });
    QVERIFY(!ScreenColour::pick().isValid());

    // And from the Colour Selector, which is modal: the click has to reach
    // the page behind it, and the colour lands in the dialog.
    bool picked = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("colourSelectorDialog"));
        QVERIFY(dialog);
        auto *button = dialog->findChild<QPushButton *>(QStringLiteral("colourPickFromScreen"));
        QVERIFY(button);
        clickWhenUp(onRed, &picked);
        button->click();
        dialog->accept();
    });
    bool accepted = false;
    const Ink::Colour back = ColourDialogs::selectColour(
        &w, Ink::Colour::fromQColor(QColor(Qt::white)), w.publication(), QString(), &accepted);
    QVERIFY(picked);
    QVERIFY(accepted);
    QCOMPARE(back.space, Ink::Space::Rgb);
    QCOMPARE(qRound(back.red() * 255), 220);
    QCOMPARE(qRound(back.green() * 255), 20);
    QCOMPARE(qRound(back.blue() * 255), 30);
}


// JAN-1027: a colour picked with a text object selected colours its letters
class TextColourRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aColourPickedForSelectedTextColoursTheLetters();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(TextColourRow, "colour/TextColourRow", 1445, 1);

void TextColourRow::aColourPickedForSelectedTextColoursTheLetters()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *p = w.publication();
    const QString six = scene.artisticText(QRectF(100, 100, 300, 300), QStringLiteral("6"));
    const QString box = scene.shape(QStringLiteral("rectangle"), QRectF(450, 100, 100, 100));
    QVERIFY(!six.isEmpty() && !box.isEmpty());
    const QString storyId = p->object(six)->storyId;
    const Ink::Colour boxFillBefore = p->object(six)->fill.colour();
    const auto letters = [p, &storyId] { return p->storyCharFormat(storyId).colour; };

    // Raise a panel's tab the way a person clicks it.
    const auto showPanel = [&w](const QString &name) {
        QWidget *panel = w.findChild<QWidget *>(QStringLiteral("panel:%1").arg(name));
        QVERIFY2(panel, qPrintable(name));
        for (QTabWidget *tabs : w.findChildren<QTabWidget *>()) {
            for (int i = 0; i < tabs->count(); ++i) {
                QWidget *page = tabs->widget(i);
                if (page == panel || page->isAncestorOf(panel))
                    tabs->setCurrentIndex(i);
            }
        }
        QApplication::processEvents();
        QVERIFY2(panel->isVisible(), qPrintable(name));
    };

    // Both panels carry the switch, labelled, and both buttons are one target.
    auto *colourText = w.findChild<QToolButton *>(QStringLiteral("panel:colour:Target:Text"));
    auto *swatchText = w.findChild<QToolButton *>(QStringLiteral("panel:swatches:Target:Text"));
    auto *swatchFill = w.findChild<QToolButton *>(QStringLiteral("panel:swatches:Target:Fill"));
    QVERIFY(colourText && swatchText && swatchFill);
    QCOMPARE(swatchText->text(), QStringLiteral("Text"));
    QCOMPARE(swatchFill->text(), QStringLiteral("Fill"));

    // Select the 6 with no caret: the target follows it to Text.
    w.canvas()->setSelection({six});
    QApplication::processEvents();
    QVERIFY(swatchText->isChecked());
    QVERIFY(colourText->isChecked());
    QVERIFY(!swatchFill->isChecked());

    // A swatch click colours the letters of the whole story and not the box,
    // as one undo entry.
    showPanel(QStringLiteral("swatches"));
    auto *palette = w.findChild<QComboBox *>(QStringLiteral("panel:swatches:Palette"));
    auto *swatches = w.findChild<QListWidget *>(QStringLiteral("panel:swatches:Swatches"));
    QVERIFY(palette && swatches);
    palette->setCurrentIndex(palette->findData(QStringLiteral("standard-cmyk")));
    QApplication::processEvents();
    QVERIFY(swatches->count() > 5);
    w.undoStack()->clear();
    swatches->setCurrentRow(1); // Cyan
    Q_EMIT swatches->itemClicked(swatches->item(1));
    QApplication::processEvents();
    QCOMPARE(letters().cyan(), 1.0);
    QCOMPARE(p->object(six)->fill.colour(), boxFillBefore);
    QCOMPARE(w.undoStack()->count(), 1);
    w.undoStack()->undo();
    QApplication::processEvents();
    QVERIFY(letters().cyan() != 1.0);

    // Fill, armed by hand, still reaches the box. The grid is rebuilt on every
    // document change, so the swatch is picked again as a click would pick it.
    swatchFill->click();
    QApplication::processEvents();
    QVERIFY(!swatchText->isChecked());
    swatches->setCurrentRow(1);
    Q_EMIT swatches->itemClicked(swatches->item(1));
    QApplication::processEvents();
    QCOMPARE(p->object(six)->fill.colour().cyan(), 1.0);

    // A shape selected moves a Text target back to Fill, and a colour goes to
    // its fill as it always did.
    swatchText->click();
    QApplication::processEvents();
    w.canvas()->setSelection({box});
    QApplication::processEvents();
    QVERIFY(swatchFill->isChecked());
    swatches->setCurrentRow(1);
    Q_EMIT swatches->itemClicked(swatches->item(1));
    QApplication::processEvents();
    QCOMPARE(p->object(box)->fill.colour().cyan(), 1.0);

    // The Character panel is live for the selected 6 and colours all of it.
    w.canvas()->setSelection({six});
    QApplication::processEvents();
    showPanel(QStringLiteral("character"));
    QWidget *character = w.findChild<QWidget *>(QStringLiteral("panel:character"));
    QVERIFY(character && character->isEnabled());
    auto *size = w.findChild<QDoubleSpinBox *>(QStringLiteral("panel:character:Size"));
    QVERIFY(size && size->isEnabled());
    w.undoStack()->clear();
    size->setValue(96.0);
    QApplication::processEvents();
    QCOMPARE(p->storyCharFormat(storyId).size, 96.0);
    QCOMPARE(w.undoStack()->count(), 1);
}

// the colour dialogs, one undo entry each
class ColourDialogRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theColourDialogsAreOneUndoEntryEach();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ColourDialogRow, "colour/ColourDialogRow", 1450, 1);

void ColourDialogRow::theColourDialogsAreOneUndoEntryEach()
{
    // The same bar as every other operation, for the windows §14 gives
    // section H: one named undo entry, an undo that restores the publication
    // byte for byte, and a redo that reapplies it. Driven from a timer, the
    // way the picture and object dialogs are.
    struct Dialog
    {
        const char *action;
        const char *name;
        const char *entry;
        std::function<void(QDialog *)> fill;
    };
    const Dialog dialogs[] = {
        {"format.fill", "fillDialog", "Fill",
         [](QDialog *d) {
             auto *type = d->findChild<QComboBox *>(QStringLiteral("fillType"));
             QVERIFY(type);
             type->setCurrentIndex(type->findData(int(Ink::FillType::Radial)));
             auto *addStop = d->findChild<QPushButton *>(QStringLiteral("fillAddStop"));
             QVERIFY(addStop);
             addStop->click();
         }},
        {"format.transparency", "transparencyDialog", "Transparency",
         [](QDialog *d) {
             auto *type = d->findChild<QComboBox *>(QStringLiteral("transparencyType"));
             auto *blend = d->findChild<QComboBox *>(QStringLiteral("transparencyBlend"));
             QVERIFY(type && blend);
             type->setCurrentIndex(type->findData(int(Ink::FillType::Linear)));
             blend->setCurrentIndex(blend->findData(int(Ink::BlendMode::Multiply)));
         }},
        {"format.line-and-border", "lineAndBorderDialog", "Line and Border",
         [](QDialog *d) {
             auto *width = d->findChild<QDoubleSpinBox *>(QStringLiteral("lineWidth"));
             auto *style = d->findChild<QComboBox *>(QStringLiteral("lineStyle"));
             auto *ending = d->findChild<QComboBox *>(QStringLiteral("lineEndEnding"));
             auto *border = d->findChild<QComboBox *>(QStringLiteral("borderStyle"));
             QVERIFY(width && style && ending && border);
             width->setValue(3.5);
             style->setCurrentIndex(style->findData(int(Ink::LineStyle::Double)));
             ending->setCurrentIndex(ending->findData(int(Ink::Ending::Diamond)));
             border->setCurrentIndex(border->findData(QStringLiteral("border-rope")));
         }},
        {"format.filter-effects", "filterEffectsDialog", "Filter Effects",
         [](QDialog *d) {
             auto *list = d->findChild<QListWidget *>(QStringLiteral("effectsList"));
             QVERIFY(list);
             // The sixteen 2D effects, the Background Box (JAN-1080) and
             // the two 3D entries.
             QCOMPARE(list->count(), 19);
             list->item(0)->setCheckState(Qt::Checked); // Drop Shadow
             list->setCurrentRow(0);
             auto *blur = d->findChild<QDoubleSpinBox *>(QStringLiteral("effectBlur"));
             QVERIFY(blur);
             blur->setValue(11);
         }},
        {"format.colour-schemes", "colourSchemesDialog", "Colour Scheme",
         [](QDialog *d) {
             auto *list = d->findChild<QListWidget *>(QStringLiteral("schemesList"));
             QVERIFY(list);
             QVERIFY(list->count() >= 12);
             list->setCurrentRow(2);
         }},
        {"format.replace-colour", "replaceColourDialog", "Replace Colour",
         [](QDialog *d) {
             auto *which = d->findChild<QComboBox *>(QStringLiteral("replaceFrom"));
             auto *count = d->findChild<QLabel *>(QStringLiteral("replaceCount"));
             QVERIFY(which && count);
             QVERIFY(which->count() > 0);
             which->setCurrentIndex(0);
             // The dialog says how many uses will change, which it works out
             // by doing it on a copy.
             QVERIFY2(count->text().contains(QStringLiteral("use")),
                      qPrintable(count->text()));
         }},
    };

    for (const Dialog &one : dialogs) {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString action = QLatin1String(one.action);
        QVERIFY2(w.action(action), one.action);
        QVERIFY2(w.isImplemented(action), one.action);

        const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(80, 80, 180, 120));
        w.canvas()->setSelection({id});
        QApplication::processEvents();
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
        const QJsonObject after = w.publication()->toJson();
        QVERIFY2(after != before, qPrintable(QStringLiteral("%1 changed nothing").arg(action)));
        QVERIFY2(w.undoStack()->count() == 1,
                 qPrintable(QStringLiteral("%1 pushed %2 undo entries, not one")
                                .arg(action)
                                .arg(w.undoStack()->count())));
        QCOMPARE(w.undoStack()->undoText(), QLatin1String(one.entry));
        w.undoStack()->undo();
        QVERIFY(w.publication()->toJson() == before);
        w.undoStack()->redo();
        QVERIFY(w.publication()->toJson() == after);
    }

    // §14.39 Object Style and §14.40 Colour Management are opened from a panel
    // and from Publication Setup rather than from a menu item of their own, so
    // they are driven from there — and they are held to the same bar.
    {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString id = scene.shape(QStringLiteral("star-5"), QRectF(80, 80, 160, 160));
        w.canvas()->setSelection({id});
        QApplication::processEvents();
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("objectStyleDialog"));
            QVERIFY(dialog);
            auto *name = dialog->findChild<QLineEdit *>(QStringLiteral("styleName"));
            auto *includeFill =
                dialog->findChild<QCheckBox *>(QStringLiteral("styleIncludeFill"));
            QVERIFY(name && includeFill);
            name->setText(QStringLiteral("House Panel"));
            includeFill->setChecked(true);
            opened = true;
            dialog->accept();
        });
        w.action(QStringLiteral("format.object-style.save-as-style"))->trigger();
        QApplication::processEvents();
        QVERIFY(opened);
        QVERIFY(w.publication()->objectStyle(QStringLiteral("House Panel")));
        QCOMPARE(w.publication()->object(id)->objectStyle, QStringLiteral("House Panel"));
        QCOMPARE(w.undoStack()->count(), 1);
        QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Save Object Style"));
        w.undoStack()->undo();
        QVERIFY(w.publication()->toJson() == before);
    }

    {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("colourManagementDialog"));
            QVERIFY(dialog);
            auto *enabled = dialog->findChild<QCheckBox *>(QStringLiteral("cmsEnabled"));
            auto *primary = dialog->findChild<QComboBox *>(QStringLiteral("cmsPrimary"));
            auto *note = dialog->findChild<QLabel *>(QStringLiteral("cmsNote"));
            QVERIFY(enabled && primary && note);
            enabled->setChecked(true);
            primary->setCurrentIndex(primary->findData(int(Ink::Space::Rgb)));
            // The dialog says which mode is running rather than leaving the
            // user to guess (§14.40).
            QVERIFY(!note->text().isEmpty());
            opened = true;
            dialog->accept();
        });
        QVERIFY(ColourDialogs::colourManagement(&w, w.publication(), w.undoStack())
                || opened);
        QApplication::processEvents();
        QVERIFY(opened);
        QVERIFY(w.publication()->colourManagement().enabled);
        QCOMPARE(w.publication()->colourManagement().primary, Ink::Space::Rgb);
        QCOMPARE(w.undoStack()->count(), 1);
        QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Colour Management"));
        w.undoStack()->undo();
        QVERIFY(w.publication()->toJson() == before);
    }
}

// JAN-1107: a box's fill — what it starts as, and every way to change it
class ShapeFillRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aNewShapeIsTheSameColourOnADarkDesktop();
    void aColourPickedWithNothingSelectedIsTheNextShapes();
    void aSelectedShapeHasItsFillOnTheBar();
    void theFillDialogHasAColourPicker();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ShapeFillRow, "colour/ShapeFillRow", 1455, 4);

namespace {

/** Answers the Colour Selector the next time one opens anywhere under
 *  @a root, choosing @a colour through its Hex field the way a person types
 *  one, and records that it did. */
void answerColourSelector(QWidget *root, const QColor &colour, bool *answered)
{
    QTimer::singleShot(0, root, [root, colour, answered] {
        auto *dialog = root->findChild<QDialog *>(QStringLiteral("colourSelectorDialog"));
        QVERIFY(dialog);
        auto *model = dialog->findChild<QComboBox *>(QStringLiteral("colourModel"));
        auto *hex = dialog->findChild<QLineEdit *>(QStringLiteral("colourHex"));
        QVERIFY(model && hex);
        // The eyedropper is on it too (Pick from Screen).
        QVERIFY(dialog->findChild<QPushButton *>(QStringLiteral("colourPickFromScreen")));
        model->setCurrentIndex(model->findData(int(Ink::Space::Rgb)));
        QVERIFY(hex->isEnabled());
        hex->setText(colour.name());
        Q_EMIT hex->editingFinished();
        *answered = true;
        dialog->accept();
    });
}

} // namespace

void ShapeFillRow::aNewShapeIsTheSameColourOnADarkDesktop()
{
    // Jan, 29 December: "when I select the box icon and draw a box, it fills
    // with black". The default fill was the window theme's `accent-wash`, and
    // on his MaterialYouDark desktop that is near-black. These are what that
    // scheme makes of the two tokens the defaults used to be read from.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    Tokens::setOverrides({{QStringLiteral("accent-wash"), QColor(0x1d, 0x1b, 0x20)},
                          {QStringLiteral("fill-path"), QColor(0xe6, 0xe0, 0xe9)}});
    const auto restore = qScopeGuard([] { Tokens::clearOverrides(); });
    QCOMPARE(Tokens::colour(QStringLiteral("accent-wash")), QColor(0x1d, 0x1b, 0x20));

    // The box, and the other Smart Shapes the same check was asked of.
    int row = 0;
    for (const QString &shape : {QStringLiteral("rectangle"), QStringLiteral("ellipse"),
                                 QStringLiteral("star-5"), QStringLiteral("hexagon")}) {
        chooseTool(&w, shape);
        w.canvas()->setSelection({});
        QApplication::processEvents();
        const double y = 80 + 140 * row++;
        dragOnCanvas(w.canvas(), QPointF(100, y), QPointF(240, y + 100));
        const PageObject o = w.publication()->objects().last();
        QCOMPARE(o.type, ObjectType::SmartShape);
        QCOMPARE(o.shapeId, shape);
        QVERIFY2(o.fill == Ink::Fill::solidRgb(CanvasView::defaultShapeFill()),
                 qPrintable(QStringLiteral("%1 filled %2").arg(
                     shape, o.fill.colour().rgbApproximation().name())));
        QVERIFY2(o.line.fill == Ink::Fill::solidRgb(CanvasView::defaultShapeLine()),
                 qPrintable(shape));
        // Drawing hands back to the Pointer and selects what it drew.
        QCOMPARE(w.canvas()->selection(), QStringList{o.id});
    }
}

void ShapeFillRow::aColourPickedWithNothingSelectedIsTheNextShapes()
{
    // "the current fill/foreground swatch Jan has picked": a colour chosen on
    // the Colour panel with nothing selected is what the next shape is filled
    // with — not a document change, so not an undo entry.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    auto *panel = qobject_cast<ColourPanelBase *>(
        w.findChild<QWidget *>(QStringLiteral("panel:colour")));
    QVERIFY(panel);
    panel->setTarget(ColourPanelBase::Target::Fill);
    const auto restore = qScopeGuard([panel] { panel->setTarget(ColourPanelBase::Target::Fill); });

    w.canvas()->setSelection({});
    w.undoStack()->clear();
    const Ink::Colour red = Ink::Colour::rgb8(220, 30, 30);
    QVERIFY(ColourPanelBase::applyToTarget(w.publication(), w.undoStack(), w.canvas(), red,
                                           true));
    QCOMPARE(w.undoStack()->count(), 0);
    chooseTool(&w, QStringLiteral("rectangle"));
    dragOnCanvas(w.canvas(), QPointF(100, 100), QPointF(260, 200));
    PageObject drawn = w.publication()->objects().last();
    QCOMPARE(drawn.type, ObjectType::SmartShape);
    QVERIFY(drawn.fill == Ink::Fill::solid(red));

    // The line target does the same for the outline.
    panel->setTarget(ColourPanelBase::Target::Line);
    w.canvas()->setSelection({});
    const Ink::Colour blue = Ink::Colour::rgb8(20, 40, 200);
    QVERIFY(ColourPanelBase::applyToTarget(w.publication(), w.undoStack(), w.canvas(), blue,
                                           true));
    chooseTool(&w, QStringLiteral("ellipse"));
    dragOnCanvas(w.canvas(), QPointF(100, 300), QPointF(260, 400));
    drawn = w.publication()->objects().last();
    QVERIFY(drawn.line.colour() == blue);
    QVERIFY(drawn.fill == Ink::Fill::solid(red));

    // And No Colour on the fill target is an unfilled next shape, with its
    // outline still there to see it by.
    panel->setTarget(ColourPanelBase::Target::Fill);
    w.canvas()->setSelection({});
    QVERIFY(ColourPanelBase::applyToTarget(w.publication(), w.undoStack(), w.canvas(),
                                           Ink::Colour::none(), true));
    chooseTool(&w, QStringLiteral("rectangle"));
    dragOnCanvas(w.canvas(), QPointF(300, 100), QPointF(460, 200));
    drawn = w.publication()->objects().last();
    QVERIFY(drawn.fill.isNone());
    QVERIFY(drawn.line.isSet());
}

void ShapeFillRow::aSelectedShapeHasItsFillOnTheBar()
{
    // With a box selected, its fill is one click away: the Smart Shapes bar's
    // Fill swatch, whose face is the box's colour, and one undo entry.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    chooseTool(&w, QStringLiteral("rectangle"));
    dragOnCanvas(w.canvas(), QPointF(100, 100), QPointF(260, 200));
    QApplication::processEvents();
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));
    const QString id = w.publication()->objects().last().id;
    QCOMPARE(w.canvas()->selection(), QStringList{id});

    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);
    auto *fill = bar->findChild<QToolButton *>(QStringLiteral("context:Fill"));
    auto *line = bar->findChild<QToolButton *>(QStringLiteral("context:Line Colour"));
    QVERIFY2(fill && line, "a selected shape's bar has no Fill or Line Colour");
    QVERIFY(fill->isEnabled() && line->isEnabled());
    // The position and size are still on it, appended.
    QVERIFY(bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Width")));
    // The swatch shows the colour, not a blank square.
    const QImage face = fill->icon().pixmap(fill->iconSize()).toImage();
    QVERIFY(!face.isNull());
    const QColor centre = face.pixelColor(face.width() / 2, face.height() / 2);
    QCOMPARE(centre.rgb(), CanvasView::defaultShapeFill().rgb());

    w.undoStack()->clear();
    bool answered = false;
    answerColourSelector(&w, QColor(255, 0, 0), &answered);
    fill->click();
    QApplication::processEvents();
    QVERIFY(answered);
    const PageObject *o = w.publication()->object(id);
    QVERIFY(o);
    QCOMPARE(o->fill.type, Ink::FillType::Solid);
    QCOMPARE(o->fill.colour().rgbApproximation(), QColor(255, 0, 0));
    QCOMPARE(w.undoStack()->count(), 1);
    w.undoStack()->undo();
    QVERIFY(w.publication()->object(id)->fill
            == Ink::Fill::solidRgb(CanvasView::defaultShapeFill()));

    // The same on the Attributes toolbar, whose Fill menu now leads with it.
    auto *attributes = w.findChild<QToolButton *>(QStringLiteral("attributesToolbar:Fill"));
    QVERIFY(attributes && attributes->menu());
    QAction *first = attributes->menu()->actions().value(0);
    QVERIFY(first);
    QCOMPARE(first->text(), QStringLiteral("Fill Colour…"));
    w.undoStack()->clear();
    answered = false;
    answerColourSelector(&w, QColor(0, 160, 0), &answered);
    first->trigger();
    QApplication::processEvents();
    QVERIFY(answered);
    QCOMPARE(w.publication()->object(id)->fill.colour().rgbApproximation(), QColor(0, 160, 0));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Fill Colour"));
}

void ShapeFillRow::theFillDialogHasAColourPicker()
{
    // "I right clicked and chose properties, and then fill... but there was no
    // colour picker option in the following dialog."
    const QString file = m_dir.filePath(QStringLiteral("jan1107-fill.pagc"));
    QString id;
    {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        id = scene.shape(QStringLiteral("rectangle"), QRectF(80, 80, 180, 120));
        w.canvas()->setSelection({id});
        QApplication::processEvents();

        // One pass per thing the Colour row does, each its own Fill dialog.
        const auto viaDialog = [&](const std::function<void(QDialog *)> &use) {
            w.undoStack()->clear();
            bool opened = false;
            QTimer::singleShot(0, &w, [&] {
                auto *dialog = w.findChild<QDialog *>(QStringLiteral("fillDialog"));
                QVERIFY(dialog);
                use(dialog);
                opened = true;
                dialog->accept();
            });
            w.action(QStringLiteral("format.fill"))->trigger();
            QApplication::processEvents();
            QVERIFY(opened);
            QCOMPARE(w.undoStack()->count(), 1);
            QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Fill"));
        };

        // A swatch: the palette is there in one click, No Fill first.
        viaDialog([](QDialog *d) {
            auto *swatches = d->findChild<QListWidget *>(QStringLiteral("fillSwatches"));
            QVERIFY(swatches);
            QVERIFY(swatches->count() > 8);
            QCOMPARE(swatches->item(0)->toolTip(), QStringLiteral("No Fill"));
            Q_EMIT swatches->itemClicked(swatches->item(0));
            auto *type = d->findChild<QComboBox *>(QStringLiteral("fillType"));
            QCOMPARE(type->currentData().toInt(), int(Ink::FillType::None));
        });
        QVERIFY(w.publication()->object(id)->fill.isNone());

        viaDialog([](QDialog *d) {
            auto *swatches = d->findChild<QListWidget *>(QStringLiteral("fillSwatches"));
            Q_EMIT swatches->itemClicked(swatches->item(1));
            auto *type = d->findChild<QComboBox *>(QStringLiteral("fillType"));
            QCOMPARE(type->currentData().toInt(), int(Ink::FillType::Solid));
        });
        QCOMPARE(w.publication()->object(id)->fill.type, Ink::FillType::Solid);

        // Choose…: any colour, through the Colour Selector (which carries
        // Pick from Screen, the eyedropper).
        viaDialog([&w](QDialog *d) {
            auto *choose = d->findChild<QPushButton *>(QStringLiteral("fillColour"));
            QVERIFY(choose);
            bool answered = false;
            answerColourSelector(&w, QColor(200, 0, 0), &answered);
            choose->click();
            QVERIFY(answered);
        });
        QCOMPARE(w.publication()->object(id)->fill.colour().rgbApproximation(),
                 QColor(200, 0, 0));

        // On a gradient it colours the selected key colour, not the whole fill.
        viaDialog([&w](QDialog *d) {
            auto *type = d->findChild<QComboBox *>(QStringLiteral("fillType"));
            type->setCurrentIndex(type->findData(int(Ink::FillType::Linear)));
            auto *stops = d->findChild<QListWidget *>(QStringLiteral("fillStops"));
            QVERIFY(stops && stops->count() >= 2);
            stops->setCurrentRow(1);
            bool answered = false;
            answerColourSelector(&w, QColor(0, 0, 255), &answered);
            d->findChild<QPushButton *>(QStringLiteral("fillColour"))->click();
            QVERIFY(answered);
        });
        const Ink::Fill gradient = w.publication()->object(id)->fill;
        QCOMPARE(gradient.type, Ink::FillType::Linear);
        QCOMPARE(gradient.stops.value(1).colour.rgbApproximation(), QColor(0, 0, 255));

        // The red goes back on for the save.
        viaDialog([&w](QDialog *d) {
            auto *type = d->findChild<QComboBox *>(QStringLiteral("fillType"));
            type->setCurrentIndex(type->findData(int(Ink::FillType::Solid)));
            bool answered = false;
            answerColourSelector(&w, QColor(200, 0, 0), &answered);
            d->findChild<QPushButton *>(QStringLiteral("fillColour"))->click();
            QVERIFY(answered);
        });

        // The outline's own Fill dialog (Line Fill) has the same row.
        w.undoStack()->clear();
        bool lined = false;
        QTimer::singleShot(0, &w, [&] {
            auto *dialog = w.findChild<QDialog *>(QStringLiteral("fillDialog"));
            QVERIFY(dialog);
            QCOMPARE(dialog->windowTitle(), QStringLiteral("Line Fill"));
            auto *swatches = dialog->findChild<QListWidget *>(QStringLiteral("fillSwatches"));
            QVERIFY(swatches && swatches->count() > 1);
            Q_EMIT swatches->itemClicked(swatches->item(1));
            lined = true;
            dialog->accept();
        });
        QVERIFY(ColourDialogs::fill(&w, w.publication(), w.undoStack(), {id}, true));
        QVERIFY(lined);
        QCOMPARE(w.undoStack()->count(), 1);
        QCOMPARE(w.publication()->object(id)->line.fill.type, Ink::FillType::Solid);

        w.publication()->setFilePath(file);
        QVERIFY(w.save());
    }
    {
        // And it saved.
        MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY2(w.openFile(file), qPrintable(w.hintText()));
        const PageObject *o = w.publication()->object(id);
        QVERIFY(o);
        QCOMPARE(o->fill.type, Ink::FillType::Solid);
        QCOMPARE(o->fill.colour().rgbApproximation(), QColor(200, 0, 0));
    }
}

// section H, rendered
class SectionHPageRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void sectionHRendersItsOwnPage();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(SectionHPageRow, "colour/SectionHPageRow", 1460, 1);

void SectionHPageRow::sectionHRendersItsOwnPage()
{
    // The phase, on one page, written out as a picture — the way section G and
    // section I already do, asserting what it drew rather than only that it
    // saved.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    Ink::Spot gold;
    gold.name = QStringLiteral("House Gold");
    gold.alternate = Ink::Colour::cmykPercent(20, 30, 80, 10);
    p->defineInk(gold);
    p->setScheme(Ink::presetScheme(QStringLiteral("harbour")));

    // A CMYK fill, a spot-colour fill, a gradient, a bitmap fill, a
    // transparency, a shadow, an outline, a 3D bevel, a photo border and a
    // scheme colour — the section, on a page.
    const auto put = [&](const QRectF &box, const std::function<void(PageObject &)> &dress) {
        PageObject o;
        o.type = ObjectType::Rectangle;
        o.box = box;
        o.cornerRadius = 3;
        o.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(0, 0, 0, 12));
        dress(o);
        return p->addObject(o);
    };

    put(QRectF(40, 40, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(62, 28, 7, 13));
    });
    put(QRectF(210, 40, 150, 90), [&gold](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::spotInk(gold.name, 30));
        o.line = Ink::Stroke::solid(Ink::Colour::spotInk(gold.name), 2);
    });
    put(QRectF(380, 40, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::gradient(Ink::FillType::Radial,
                                     Ink::Colour::cmykPercent(0, 80, 90, 0),
                                     Ink::Colour::cmykPercent(0, 0, 0, 0));
    });
    put(QRectF(40, 160, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::bitmapFill(QStringLiteral("fabric-weave"));
    });
    put(QRectF(210, 160, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(100, 60, 0, 10));
        o.transparency = Ink::Transparency::gradient(Ink::FillType::Linear, 1.0, 0.0);
    });
    const QString shadowed = put(QRectF(380, 160, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::rgb(1, 1, 1));
        o.effects.add(Doc::EffectKind::DropShadow);
    });
    put(QRectF(40, 280, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(0, 0, 0, 0));
        Doc::Effect outline = Doc::Effect::defaults(Doc::EffectKind::Outline);
        outline.size = 4;
        outline.colour = Ink::Colour::cmykPercent(0, 100, 100, 0);
        o.effects.set(outline);
    });
    put(QRectF(210, 280, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(0, 40, 80, 0));
        o.effects.threeD.instant = true;
        o.effects.threeD.bevel = Doc::Bevel::Round;
        o.effects.threeD.depth = 10;
    });
    put(QRectF(380, 280, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::rgb(1, 1, 1));
        o.border.name = QStringLiteral("border-deco");
        o.border.width = 8;
        o.border.colour = Ink::Colour::cmykPercent(0, 0, 0, 80);
    });
    put(QRectF(40, 400, 490, 60), [](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::schemeSlot(2));
    });

    QApplication::processEvents();
    const QImage shot = Render::thumbnail(p, 0, QSize(620, 876));
    QVERIFY(!shot.isNull());
    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/colour-and-effects.png");
    QVERIFY(shot.save(out));

    // What it drew, asserted. The page is colour rather than chrome.
    QSet<QRgb> colours;
    for (int y = 0; y < shot.height(); y += 5)
        for (int x = 0; x < shot.width(); x += 5)
            colours.insert(shot.pixel(x, y));
    QVERIFY2(colours.size() > 60, qPrintable(QString::number(colours.size())));

    // The shadow reaches outside its object, which is the one thing a
    // rendered page can be asked about a shadow.
    const PageObject *shadowObject = p->object(shadowed);
    QVERIFY(shadowObject);
    const Doc::Effect *shadow = shadowObject->effects.effect(Doc::EffectKind::DropShadow);
    QVERIFY(shadow);
    QVERIFY(Filters::reach(shadowObject->effects, 1.0).bottom() > 0);

    // And the job knows it is a five-plate job: four process plates and the
    // one spot ink.
    const QStringList plates = p->plates();
    QVERIFY2(plates.contains(QStringLiteral("House Gold")), qPrintable(plates.join(", ")));
    QVERIFY(plates.contains(QStringLiteral("Cyan")));
    QVERIFY(plates.contains(QStringLiteral("Black")));
}

#include "colour.moc"
