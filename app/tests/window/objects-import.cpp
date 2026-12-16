// P4: what Insert ▸ Place brings in
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"

// a PDF page, placed at its true size
class PlacePdfRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void insertPlacePdfPutsAPdfPageOnThePageAtItsTrueSize();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PlacePdfRow, "objects-import/PlacePdfRow", 1210, 1);

void PlacePdfRow::insertPlacePdfPutsAPdfPageOnThePageAtItsTrueSize()
{
    // Parity L's "Place a PDF". `P1` built it and nothing drove it from the
    // running window, so the box stayed unticked — the rule is the rule.
    // This is the route a person takes: Insert ▸ Place PDF…, the file
    // chooser, the page. The chooser is the window's own QFileDialog here
    // because the offscreen platform has no native one, which is exactly the
    // dialog the menu item opens.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.isImplemented(QStringLiteral("insert.place-pdf")));

    // Something to place: a PDF this application wrote, so the test owns
    // every byte of what it then reads back.
    const QString source = m_dir.filePath(QStringLiteral("to-place.pdf"));
    {
        Doc::Publication inner;
        Doc::PageSetup setup = inner.setup();
        setup.width = 300;
        setup.height = 200;
        inner.setSetup(setup);
        Doc::PageObject mark;
        mark.type = Doc::ObjectType::Rectangle;
        mark.box = QRectF(20, 20, 260, 160);
        mark.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#c83232")));
        inner.addObject(mark);
        const Out::PdfResult made = Out::publishPdf(
            &inner, Out::Job(), Out::PdfOptions::forProfile(Out::PdfProfile::Standard), source);
        QVERIFY2(made.ok, qPrintable(made.error));
    }

    Doc::Publication *p = w.publication();
    const int before = p->objects().size();

    // How much of the placed page's own red is on the canvas. Counted over
    // the whole viewport rather than sampled at one point, because where the
    // canvas happens to be scrolled to is not what this test is about.
    const auto redPixels = [&w] {
        const QImage shot = w.canvas()->viewport()->grab().toImage();
        int count = 0;
        for (int y = 0; y < shot.height(); y += 2)
            for (int x = 0; x < shot.width(); x += 2) {
                const QColor c = shot.pixelColor(x, y);
                // The placed page's own #c83232 and nothing else: a loose
                // "redder than it is blue" also catches the canvas's warm
                // greys.
                if (c.red() > 150 && c.green() < 110 && c.blue() < 110)
                    ++count;
            }
        return count;
    };
    QCOMPARE(redPixels(), 0);

    bool chose = false;
    QTimer::singleShot(0, &w, [&] {
        auto *chooser = w.findChild<QFileDialog *>();
        QVERIFY(chooser);
        chooser->selectFile(source);
        chose = true;
        // QFileDialog makes accept() protected so that it can do the
        // selection work; it is still the slot QDialog declares, so this is
        // the same call pressing Open makes.
        QVERIFY(QMetaObject::invokeMethod(chooser, "accept"));
    });
    w.action(QStringLiteral("insert.place-pdf"))->trigger();
    QApplication::processEvents();
    QVERIFY2(chose, "Insert ▸ Place PDF never opened a file chooser");

    QCOMPARE(p->objects().size(), before + 1);
    const QStringList selection = w.canvas()->selection();
    QCOMPARE(selection.size(), 1);
    const Doc::PageObject *placed = p->object(selection.first());
    QVERIFY(placed);
    QCOMPARE(placed->type, Doc::ObjectType::Pdf);
    QCOMPARE(placed->source, source);
    QCOMPARE(placed->sourcePage, 1);
    // A PDF page is already in points, which is what this application counts
    // in, so it arrives at its true size — 300 × 200 and not fitted, because
    // it is smaller than the margins.
    QCOMPARE(qRound(placed->box.width()), 300);
    QCOMPARE(qRound(placed->box.height()), 200);
    // One named undo entry, as every operation on the page is.
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Place PDF"));
    QVERIFY(w.hintText().contains(QStringLiteral("to-place.pdf")));

    // And the canvas draws it: the placed page's own red block is on screen,
    // which is what "the canvas renders it" has to mean.
    QVERIFY2(redPixels() > 500, "the placed PDF did not draw on the canvas");

    w.undoStack()->undo();
    QCOMPARE(p->objects().size(), before);
    QApplication::processEvents();
    QCOMPARE(redPixels(), 0);
}

// a .docx and an .odt, into a frame
class WordImportRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void docxAndOdtImportTheirWordsIntoAFrame();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(WordImportRow, "objects-import/WordImportRow", 1220, 1);

void WordImportRow::docxAndOdtImportTheirWordsIntoAFrame()
{
    // Parity C's "Import word-processor text: RTF, DOCX, ODT, plain text".
    // Both are zipped XML and `Out::Zip` has read a ZIP since `P8`, so this
    // needed no dependency — which is what section M's note had been waiting
    // on a decision about.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.isImplemented(QStringLiteral("insert.text-file")));
    QVERIFY(TextDialogs::textImportFilter().contains(QStringLiteral("*.docx")));
    QVERIFY(TextDialogs::textImportFilter().contains(QStringLiteral("*.odt")));

    // A .docx of our own making, so the test owns every byte of what it then
    // reads back. A heading, a tab, a line break inside a paragraph, and a
    // run split in two the way a word processor splits one around a change of
    // formatting.
    const QString docx = m_dir.filePath(QStringLiteral("manuscript.docx"));
    {
        const QByteArray document =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
            "<w:body>"
            "<w:p><w:pPr><w:pStyle w:val=\"Heading1\"/></w:pPr>"
            "<w:r><w:t>The Ladywell </w:t></w:r><w:r><w:t>Gazette</w:t></w:r></w:p>"
            // The tab *stops* live in `w:pPr/w:tabs/w:tab`, which would read
            // as tab characters in the words if the properties were not
            // skipped — so there is one tab in this paragraph and not three.
            "<w:p><w:pPr><w:tabs><w:tab w:val=\"left\" w:pos=\"720\"/>"
            "<w:tab w:val=\"left\" w:pos=\"1440\"/></w:tabs></w:pPr>"
            "<w:r><w:t>Name</w:t></w:r><w:r><w:tab/><w:t>Role</w:t></w:r></w:p>"
            "<w:p><w:r><w:t>First line</w:t><w:br/><w:t>second line</w:t></w:r></w:p>"
            "<w:p/>"
            "</w:body></w:document>";
        QVector<Out::Zip::Entry> entries;
        entries.append({QStringLiteral("[Content_Types].xml"), QByteArray("<Types/>"), false});
        entries.append({QStringLiteral("word/document.xml"), document, false});
        QString error;
        QVERIFY2(Out::Zip::writeFile(docx, entries, &error), qPrintable(error));
    }

    QString error;
    const QString fromDocx = TextDialogs::readDocx(docx, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(fromDocx,
             QStringLiteral("The Ladywell Gazette\nName\tRole\nFirst line\nsecond line"));

    // And an .odt, whose text is the character data of the paragraph itself
    // rather than of a run inside it — and whose spaces are an element.
    const QString odt = m_dir.filePath(QStringLiteral("manuscript.odt"));
    {
        const QByteArray content =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<office:document-content "
            "xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
            "xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\">"
            "<office:body><office:text>"
            "<text:h text:outline-level=\"1\">Minutes</text:h>"
            "<text:p>Present: <text:span>Jan</text:span>, and <text:span>Sara</text:span>.</text:p>"
            "<text:p>Two<text:s text:c=\"3\"/>spaces<text:tab/>then a tab</text:p>"
            "<text:p/>"
            "</office:text></office:body></office:document-content>";
        QVector<Out::Zip::Entry> entries;
        entries.append({QStringLiteral("mimetype"),
                        QByteArray("application/vnd.oasis.opendocument.text"), true});
        entries.append({QStringLiteral("content.xml"), content, false});
        QString zipError;
        QVERIFY2(Out::Zip::writeFile(odt, entries, &zipError), qPrintable(zipError));
    }
    const QString fromOdt = TextDialogs::readOdt(odt, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(fromOdt,
             QStringLiteral("Minutes\nPresent: Jan, and Sara.\nTwo   spaces\tthen a tab"));

    // A file that is not a ZIP at all is a different mistake from a ZIP with
    // nothing we know in it, and is reported as one.
    const QString notZip = m_dir.filePath(QStringLiteral("not-really.docx"));
    {
        QFile f(notZip);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("Just some words, saved with the wrong extension.");
    }
    error.clear();
    QVERIFY(TextDialogs::readDocx(notZip, &error).isEmpty());
    QVERIFY2(!error.isEmpty(), "a file that is not a .docx should say so");

    // Now the route a person takes: Insert ▸ Text File…, the window's own file
    // chooser, and the words in a frame inside the margins.
    Doc::Publication *p = w.publication();
    const int before = p->objects().size();
    bool chose = false;
    QTimer::singleShot(0, &w, [&] {
        auto *chooser = w.findChild<QFileDialog *>();
        QVERIFY(chooser);
        chooser->selectFile(docx);
        chose = true;
        QVERIFY(QMetaObject::invokeMethod(chooser, "accept"));
    });
    w.action(QStringLiteral("insert.text-file"))->trigger();
    QApplication::processEvents();
    QVERIFY2(chose, "Insert \u25B8 Text File never opened a file chooser");
    QVERIFY(p->objects().size() > before);

    const QStringList selection = w.canvas()->selection();
    QCOMPARE(selection.size(), 1);
    const Doc::PageObject *frame = p->object(selection.first());
    QVERIFY(frame);
    QCOMPARE(frame->type, Doc::ObjectType::TextFrame);
    const Text::Story *story = p->storyForFrame(selection.first());
    QVERIFY(story);
    QCOMPARE(story->paragraphs.size(), 4);
    QCOMPARE(story->paragraphs.at(0).text, QStringLiteral("The Ladywell Gazette"));
    QCOMPARE(story->paragraphs.at(1).text, QStringLiteral("Name\tRole"));
}

// section I, rendered
class SectionIPageRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void sectionIRendersItsOwnPage();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(SectionIPageRow, "objects-import/SectionIPageRow", 1230, 1);

void SectionIPageRow::sectionIRendersItsOwnPage()
{
    // The phase, on one page, written out — the way the booklet view is, so
    // that there is something to look at besides a list of passing tests. It
    // is a test and not a script because it asserts what it drew: a page that
    // renders nothing would still have saved a file.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);

    // A row of Smart Shapes, spaced evenly by the Align panel.
    QStringList row;
    const QStringList shapes = {QStringLiteral("star-5"), QStringLiteral("hexagon"),
                                QStringLiteral("heart"), QStringLiteral("speech-bubble"),
                                QStringLiteral("cloud")};
    for (int i = 0; i < shapes.size(); ++i)
        row << scene.shape(shapes.at(i), QRectF(60 + i * 104, 70, 80, 70));
    canvas->setSelection(row);
    w.action(QStringLiteral("arrange.align.top-edges"))->trigger();
    w.action(QStringLiteral("arrange.distribute.space-evenly-across"))->trigger();
    // The Align panel raised, so the shot shows a panel this phase built. It
    // is raised *here*, while five objects are selected: Align and Distribute
    // aligns things to each other, so like every align command it is disabled
    // — and does nothing — unless more than one thing is selected.
    w.action(QStringLiteral("arrange.align-and-distribute"))->trigger();
    QApplication::processEvents();
    auto *alignPanel = w.findChild<QWidget *>(QStringLiteral("panel:align"));
    QVERIFY(alignPanel);
    QVERIFY2(alignPanel->isVisible(), "Arrange > Align and Distribute did not raise the panel");

    // One shape turned, one sheared, by the commands rather than by hand.
    const QString turned = scene.shape(QStringLiteral("seal"), QRectF(70, 220, 130, 130));
    canvas->setSelection({turned});
    w.action(QStringLiteral("arrange.rotate-left"))->trigger();

    // One warped, so the envelope shows.
    const QString warped = scene.shape(QStringLiteral("rectangle"), QRectF(250, 220, 140, 130));
    canvas->setSelection({warped});
    chooseTool(&w, QStringLiteral("mesh-warp"));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(QPointF(320, 285)).toPoint());
    QApplication::processEvents();
    QVERIFY(canvas->applyWarpPreset(QStringLiteral("bulge")));
    QVERIFY(w.publication()->object(warped)->mesh.isOn());
    // and it really bulged, rather than being "warped" by a flat grid
    QVERIFY2(w.publication()->object(warped)->bounds().width() > 140.5,
             qPrintable(QStringLiteral("bounds %1 wide")
                            .arg(w.publication()->object(warped)->bounds().width())));

    // Two shapes grouped, and the group selected — the eight handles of one
    // thing rather than of two.
    const QString a = scene.shape(QStringLiteral("triangle"), QRectF(430, 220, 110, 130));
    const QString b = scene.shape(QStringLiteral("diamond"), QRectF(470, 260, 110, 130));
    canvas->setSelection({a, b});
    chooseTool(&w, QStringLiteral("pointer"));
    w.action(QStringLiteral("arrange.group"))->trigger();
    QApplication::processEvents();

    // And a curve under the node editor, with its nodes and handles drawn.
    const QString curve = scene.curve(QRectF(70, 430, 480, 230));
    canvas->setSelection({curve});
    canvas->setNodeSelection({0, 2});
    QVERIFY(!canvas->nodeEditTarget().isEmpty());

    canvas->zoomToFitPage();
    QApplication::processEvents();

    const QPixmap shot = w.grab();
    QImage image = shot.toImage();
    QSet<QRgb> colours;
    for (int y = 0; y < image.height(); y += 3) {
        for (int x = 0; x < image.width(); x += 3)
            colours.insert(image.pixel(x, y));
    }
    // A page that drew nothing would be two or three colours of chrome.
    QVERIFY2(colours.size() > 20, qPrintable(QStringLiteral("%1 colours").arg(colours.size())));
    // Five in the row, the turned one, the warped one, the group's two, and
    // the curve.
    QCOMPARE(w.publication()->objects().size(), 10);

    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/objects-and-curves.png");
    QVERIFY2(shot.save(out), qPrintable(out));
    qInfo("section I was rendered to %s", qPrintable(out));
}

#include "objects-import.moc"
