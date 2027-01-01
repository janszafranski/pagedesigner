// P3: text, the story model and typography
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"

#include "ui/Render.h"
#include "text/FontCatalogue.h"
#include "text/TextOutline.h"
#include "text/Translate.h"

#include <QInputDialog>
#include <QSlider>

// §9.9, §9.12: the frame, the story and the caret
class TextFrameRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aTextFrameComesWithAStoryAndACaret();
    void textFlowsThroughLinkedFramesAcrossPages();
    void typingInOneFrameReflowsTheNext();
    void theCaretWalksFromOneFrameToTheNext();
    void theClickLadderEndsAtTheWholeStory();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(TextFrameRow, "text/TextFrameRow", 710, 5);

void TextFrameRow::aTextFrameComesWithAStoryAndACaret()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    railButton(&w, QStringLiteral("frame-text"))->click();
    dragOnCanvas(w.canvas(), QPointF(60, 80), QPointF(300, 300));
    QCOMPARE(w.publication()->objects().size(), 1);

    const PageObject frame = w.publication()->objects().first();
    QVERIFY(!frame.storyId.isEmpty());
    const Text::Story *story = w.publication()->story(frame.storyId);
    QVERIFY(story);
    QCOMPARE(story->frames, QStringList{frame.id});
    QVERIFY(w.canvas()->isEditingText());

    // The context toolbar is the Text bar the moment there is a caret, which
    // is §8's "a sub-selection wins over the tool".
    QApplication::processEvents();
    auto *context = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(context);
    QCOMPARE(context->windowTitle(), QStringLiteral("Text — caret or range in text"));

    // And the Text bar's controls are live, not decoration.
    auto *bold = w.findChild<QToolButton *>(QStringLiteral("context:Bold"));
    QVERIFY(bold);
    QVERIFY(bold->isEnabled());
    QTest::keyClicks(w.canvas(), QStringLiteral("word"));
    w.canvas()->textEditor()->setSelection(
        Text::Range(Text::Caret{0, 0}, Text::Caret{0, 4}));
    bold->click();
    QVERIFY(w.publication()->story(frame.storyId)->paragraphs.at(0).formatAt(0).bold.value_or(
        false));
}

void TextFrameRow::textFlowsThroughLinkedFramesAcrossPages()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    // Two small frames on page 1, and a long story in the first.
    const QString first = w.publication()->addTextFrame(QRectF(40, 40, 200, 60));
    const QString second = w.publication()->addTextFrame(QRectF(280, 40, 200, 60));
    const QString storyId = w.publication()->object(first)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(3, 4, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        w.publication()->setStory(story);
    }
    QVERIFY(w.publication()->storyOverflows(storyId));

    // Link them through the menu, as the user would.
    w.canvas()->setSelection({first, second});
    QAction *link = w.action(QStringLiteral("text.link-frames"));
    QVERIFY(link);
    QVERIFY(link->isEnabled());
    link->trigger();

    const Text::Story *story = w.publication()->story(storyId);
    QVERIFY(story);
    QCOMPARE(story->frames, QStringList({first, second}));
    // The second frame shows the part of the story the first could not.
    const Text::Result &laid = w.publication()->layoutFor(storyId);
    QVERIFY(!laid.frames.at(0).lines.isEmpty());
    QVERIFY(!laid.frames.at(1).lines.isEmpty());
    QCOMPARE(laid.frames.at(0).to, laid.frames.at(1).from);

    // AutoFlow takes the rest, making pages for it.
    const int pagesBefore = w.publication()->pageCount();
    w.canvas()->setSelection({first});
    QAction *autoflow = w.action(QStringLiteral("text.autoflow"));
    QVERIFY(autoflow);
    QVERIFY(autoflow->isEnabled());
    autoflow->trigger();
    QVERIFY(!w.publication()->storyOverflows(storyId));
    QVERIFY(w.publication()->pageCount() > pagesBefore);
    QVERIFY(w.publication()->story(storyId)->frames.size() > 2);

    // Every frame of the chain is on a page, and the chain reads in order
    // with no gap and nothing repeated.
    const Text::Result &flowed = w.publication()->layoutFor(storyId);
    for (int i = 1; i < flowed.frames.size(); ++i)
        QCOMPARE(flowed.frames.at(i - 1).to, flowed.frames.at(i).from);

    // Unlinking the second frame does not move a single character: the text
    // was never in it.
    const QString before = w.publication()->story(storyId)->plainText();
    QAction *unlink = w.action(QStringLiteral("text.unlink-frame"));
    QVERIFY(unlink);
    w.canvas()->setSelection({second});
    unlink->trigger();
    QCOMPARE(w.publication()->story(storyId)->plainText(), before);
    QVERIFY(!w.publication()->story(storyId)->frames.contains(second));
}

void TextFrameRow::typingInOneFrameReflowsTheNext()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QString first = w.publication()->addTextFrame(QRectF(40, 40, 220, 48));
    const QString second = w.publication()->addTextFrame(QRectF(300, 40, 220, 200));
    QVERIFY(w.publication()->linkFrames(first, second));
    const QString storyId = w.publication()->object(first)->storyId;

    w.canvas()->beginTextEdit(first);
    QVERIFY(w.canvas()->isEditingText());
    QTest::keyClicks(w.canvas(), QStringLiteral("The quick brown fox jumps over the lazy "
                                                "dog and keeps on going past the end of "
                                                "the first frame entirely."));
    QApplication::processEvents();

    const Text::Result &laid = w.publication()->layoutFor(storyId);
    const Text::FrameResult *one = laid.frame(first);
    const Text::FrameResult *two = laid.frame(second);
    QVERIFY(one && two);
    QVERIFY(!one->lines.isEmpty());
    QVERIFY2(!two->lines.isEmpty(),
             "typing into the first frame should have pushed text into the second");
    QCOMPARE(one->to, two->from);
    // One story, one piece of writing, two windows onto it.
    QCOMPARE(w.publication()->story(storyId)->paragraphCount(), 1);
}

void TextFrameRow::theCaretWalksFromOneFrameToTheNext()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QString first = w.publication()->addTextFrame(QRectF(40, 40, 200, 40));
    const QString second = w.publication()->addTextFrame(QRectF(280, 40, 200, 200));
    QVERIFY(w.publication()->linkFrames(first, second));
    const QString storyId = w.publication()->object(first)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(2, 4, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        w.publication()->setStory(story);
    }

    w.canvas()->beginTextEdit(first);
    TextEditor *editor = w.canvas()->textEditor();
    QVERIFY(editor);
    editor->setCaret(Text::Caret{0, 0});
    QCOMPARE(editor->caretFrameId(), first);

    // Down, repeatedly: the caret leaves the first frame and arrives in the
    // second, because one line further on is one line further on.
    bool crossed = false;
    for (int i = 0; i < 40 && !crossed; ++i) {
        QTest::keyClick(w.canvas(), Qt::Key_Down);
        if (editor->caretFrameId() == second)
            crossed = true;
    }
    QVERIFY2(crossed, "the down arrow should cross into the next frame of the chain");

    // Ctrl+End goes to the end of the story, wherever that is.
    QTest::keyClick(w.canvas(), Qt::Key_End, Qt::ControlModifier);
    QCOMPARE(editor->caret(), w.publication()->story(storyId)->end());
}

// JAN-931: single = caret, double = word, and then the whole story — at the
// third click since JAN-1150 (Jan: "double click a word, then the whole text
// is selected"), where JAN-931 had the paragraph first and the story at the
// fourth. The story is the chain, so that click has to reach the text in a
// linked frame the pointer is nowhere near.
//
// All four steps are asserted in one case because the ladder is one gesture
// and the interesting part of it is the climb: Qt hands a widget the second
// and fourth clicks of a burst as double-clicks and the third and fifth as
// ordinary presses, so a case that stopped at the third would not have found
// what this one did — a double-click selected the paragraph, because the flag
// the old code read to tell the second click from the third is never set on
// the event a widget sees at all.
void TextFrameRow::theClickLadderEndsAtTheWholeStory()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    // A short frame and a tall one, linked, so the story is longer than either
    // the paragraph under the pointer or the frame holding it.
    const QString first = w.publication()->addTextFrame(QRectF(40, 40, 220, 30));
    const QString second = w.publication()->addTextFrame(QRectF(300, 40, 220, 220));
    QVERIFY(w.publication()->linkFrames(first, second));
    const QString storyId = w.publication()->object(first)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(),
                     QStringLiteral("Alpha beta gamma delta epsilon\n"
                                    "The second paragraph of this story\n"
                                    "The third paragraph of this story"));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        w.publication()->setStory(story);
    }
    QApplication::processEvents();
    QCOMPARE(w.publication()->story(storyId)->paragraphCount(), 3);
    QVERIFY2(w.publication()->layoutFor(storyId).frame(second)
                 && !w.publication()->layoutFor(storyId).frame(second)->lines.isEmpty(),
             "the story should run on into the second frame of the chain");

    w.canvas()->beginTextEdit(first);
    TextEditor *editor = w.canvas()->textEditor();
    QVERIFY(editor);

    // Aimed at "beta", on the first line of the first frame.
    const Text::Caret aimedCaret{0, 8};
    QString aimedFrame;
    const QRectF caretBox =
        Text::caretRect(w.publication()->layoutFor(storyId), aimedCaret, &aimedFrame);
    QCOMPARE(aimedFrame, first);
    const QPoint aimedAt = w.canvas()->toViewport(caretBox.center()).toPoint();
    QVERIFY(w.canvas()->viewport()->rect().contains(aimedAt));

    // Driven through the *window* and not the viewport widget, which is the
    // only way this gesture can be tested at all: QTest's widget overload
    // builds the event itself and sends it straight to the widget, so no burst
    // of clicks through it is ever a double-click, while the window overload
    // goes out through QPA and QGuiApplication decides — as it does for a real
    // mouse — which clicks of the burst become double-clicks.
    //
    // And with an explicit delay on every event, because the same overload
    // adds 500 ms to its synthetic clock after every release it is given none
    // for, deliberately, "to avoid double clicks being generated"
    // (qtestmouse.h). The clock is synthetic, so the waits here cost the suite
    // no wall time and the case measures the rule rather than how fast this
    // machine is.
    //
    // The press and the release are sent separately so that `gap` is the press
    // to press distance, which is the one both Qt's detection and ours read:
    // `mouseClick` would apply it to the release as well and push the *next*
    // click a whole gap further away too.
    QWindow *window = w.windowHandle();
    QVERIFY(window);
    const QPoint inWindow = window->mapFromGlobal(w.canvas()->viewport()->mapToGlobal(aimedAt));
    const auto clickAfter = [&](int gap) {
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, inWindow, gap);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, inWindow, 1);
        QApplication::processEvents();
    };
    // 10 ms apart is one burst; nobody's double-click interval is that short.
    const auto click = [&] { clickAfter(9); };
    const auto selected = [&] {
        return w.publication()->story(storyId)->textOf(editor->selection());
    };

    // One click is a caret and nothing else.
    click();
    QVERIFY(!editor->hasSelection());
    // The click landed where it was aimed, which every step below rests on.
    QCOMPARE(editor->caretFrameId(), first);
    QCOMPARE(editor->caret(), aimedCaret);

    // Two, the word.
    click();
    QCOMPARE(selected(), QStringLiteral("beta"));

    // Three, the whole story — every paragraph, and so every frame.
    click();
    const Text::Story *story = w.publication()->story(storyId);
    QCOMPARE(selected(), story->plainText());
    QCOMPARE(editor->selection().from, story->begin());
    QCOMPARE(editor->selection().to, story->end());
    // The far end of it is in the other frame, which is the point of the
    // gesture: the story is the chain and not the frame under the pointer.
    QString endFrame;
    Text::caretRect(w.publication()->layoutFor(storyId), editor->selection().to, &endFrame);
    QCOMPARE(endFrame, second);

    // A fourth and a fifth click do not wind the ladder back to the word.
    click();
    QCOMPARE(selected(), story->plainText());
    click();
    QCOMPARE(selected(), story->plainText());

    // And a burst that has ended starts again at the caret and climbs from
    // there: the count resets after the platform's double-click interval, as
    // Qt's own detection does.
    clickAfter(QApplication::doubleClickInterval() + 50);
    QVERIFY(!editor->hasSelection());
    click();
    QCOMPARE(selected(), QStringLiteral("beta"));
}

// §9.12's Insert Note, §14.43: the note at the foot of the page its mark is on
class NotesRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aFootnoteGoesInAtTheCaretAndMovesWithItsMark();
    void theTextRowOffersInsertNoteAndItIsNotInert();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(NotesRow, "text/NotesRow", 716, 2);

void NotesRow::aFootnoteGoesInAtTheCaretAndMovesWithItsMark()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    // Two linked frames on one page, the second short, so that text added at
    // the top of the first pushes the end of the story into the second.
    const QString first = w.publication()->addTextFrame(QRectF(40, 40, 220, 240));
    const QString second = w.publication()->addTextFrame(QRectF(300, 40, 220, 400));
    QVERIFY(w.publication()->linkFrames(first, second));
    const QString storyId = w.publication()->object(first)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(2, 4, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        w.publication()->setStory(story);
    }

    w.canvas()->beginTextEdit(first);
    TextEditor *editor = w.canvas()->textEditor();
    QVERIFY(editor);
    // The caret at the end of the story, which is in the second frame.
    editor->setCaret(w.publication()->story(storyId)->end());

    Text::Paragraph text;
    text.text = QStringLiteral("The note itself, a sentence long.");
    text.style = QStringLiteral("Footnote Text");
    const QString noteId = editor->insertNote(false, {text});
    QVERIFY(!noteId.isEmpty());

    const auto placement = [&] {
        return w.publication()->layoutFor(storyId).note(noteId);
    };
    const auto frameOfMark = [&] {
        const Text::Result &flow = w.publication()->layoutFor(storyId);
        for (const Text::FrameResult &frame : flow.frames)
            for (const Text::Line &line : frame.lines)
                for (const Text::Item &item : line.items)
                    if (item.noteId == noteId)
                        return frame.frameId;
        return QString();
    };

    QVERIFY(placement());
    QCOMPARE(placement()->number, QStringLiteral("1"));
    // The note is at the foot of the frame its mark is in, and nowhere else.
    QCOMPARE(placement()->frameId, frameOfMark());
    QCOMPARE(placement()->frameId, second);
    QVERIFY(!placement()->lines.isEmpty());

    // And the caret is already past the mark, so the next thing typed is text
    // and not a second mark for the same note.
    QTest::keyClicks(w.canvas(), QStringLiteral("after"));
    QCOMPARE(w.publication()->story(storyId)->noteIdsInFlowOrder(), QStringList({noteId}));

    // --- the whole point: edit above the mark and the note comes with it ---
    editor->setCaret(Text::Caret{0, 0});
    for (int i = 0; i < 6; ++i) {
        QTest::keyClicks(w.canvas(), QStringLiteral("Words pushed in above the mark."));
        QTest::keyClick(w.canvas(), Qt::Key_Return);
    }
    // The mark was never touched, and the note is still under it.
    QVERIFY(placement());
    QCOMPARE(placement()->frameId, frameOfMark());

    // A picture of the page, for a person rather than for an assertion.
    // Written only when a session asks for one — `PAGEDESIGNER_SHOT_DIR` is
    // how `tools/shoot-on-session.sh` asks — because a test that writes files
    // into somebody's home on every run is a test that has to be cleaned up
    // after. The render is `Render::paintPage()`'s, the same one the canvas and
    // the PDF use, so it is a photograph of the feature and not a mock-up.
    const QString shotDir = qEnvironmentVariable("PAGEDESIGNER_SHOT_DIR");
    if (!shotDir.isEmpty()) {
        const QImage shot = Render::thumbnail(w.publication(), 0, QSize(1000, 1414));
        QVERIFY(!shot.isNull());
        QVERIFY(shot.save(shotDir + QStringLiteral("/jan701-footnote-on-the-page.png")));
    }

    // Undo puts the note back where it was, because the note never moved on
    // its own: the text did, and the note is a function of the text.
    while (w.publication()->story(storyId)->paragraphs.first().text.startsWith(
        QLatin1String("Words")))
        w.undoStack()->undo();
    QVERIFY(placement());
    QCOMPARE(placement()->frameId, frameOfMark());
    QCOMPARE(placement()->frameId, second);
}

void NotesRow::theTextRowOffersInsertNoteAndItIsNotInert()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QString frame = w.publication()->addTextFrame(QRectF(60, 60, 300, 120));
    {
        Text::Story story = *w.publication()->storyForFrame(frame);
        story.insert(story.begin(), QStringLiteral("A sentence to put a note on."));
        w.publication()->setStory(story);
    }
    w.canvas()->setSelection({frame});
    w.canvas()->beginTextEdit(frame);
    QApplication::processEvents();
    QVERIFY2(w.contextRowsBuilt().contains(QStringLiteral("text-caret-or-range-in-text")),
             "never built the §9.12 row");

    // The specification's row 34. A control the window builds, shows, and then
    // disables because nothing claimed it is exactly what §9's census counts,
    // so this asserts the other thing: that it claimed.
    const QStringList inert =
        w.contextInertLabels(QStringLiteral("text-caret-or-range-in-text"));
    QVERIFY2(!inert.contains(QStringLiteral("Insert Note")),
             qPrintable(QStringLiteral("Insert Note is inert; the row's inert set is %1")
                            .arg(inert.join(QStringLiteral(", ")))));
}

// the soft return, Shift+Return
class SoftReturnRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void fiveSoftReturnedLinesAreOneParagraph();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(SoftReturnRow, "text/SoftReturnRow", 715, 1);

void SoftReturnRow::fiveSoftReturnedLinesAreOneParagraph()
{
    // Serif demonstrate this one directly (`6VBwxLD1l28`, the PagePlus X9
    // Quick Start, laying out an address): "if we press backspace and this
    // time we hold shift whilst pressing return we'll enter a soft return" —
    // then a soft return between every line of the address and a paragraph
    // return only after the last of them.
    //
    // That is the whole feature and the whole reason for it: five lines, one
    // paragraph. The paragraph's space before and after, and its first-line
    // indent, are spent once on the address and not once per line of it.
    const QStringList address{QStringLiteral("Flat 2"), QStringLiteral("14 Ladywell Road"),
                              QStringLiteral("Nottingham"), QStringLiteral("NG11 7EP"),
                              QStringLiteral("United Kingdom")};
    const double indentFirst = 24.0;
    const double space = 18.0;
    const QString file = m_dir.filePath(QStringLiteral("address.pagc"));
    QString storyId;
    QString frameId;
    QVector<double> baselines;

    {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.canvas()->zoomToFitPage();

        frameId = w.publication()->addTextFrame(QRectF(40, 40, 320, 500));
        storyId = w.publication()->object(frameId)->storyId;
        {
            Text::Story story = *w.publication()->story(storyId);
            story.paragraphs[0].style = QStringLiteral("Body");
            Text::ParaFormat format;
            format.spaceBefore = space;
            format.spaceAfter = space;
            format.indentFirst = indentFirst;
            format.hyphenate = false;
            story.applyParaFormat(Text::Range(story.begin(), story.end()), format);
            w.publication()->setStory(story);
        }

        // Typed as a person types it: Shift+Return between the lines of the
        // address, a plain Return after it, and the e-mail address under it.
        w.canvas()->beginTextEdit(frameId);
        QVERIFY(w.canvas()->isEditingText());
        for (int i = 0; i < address.size(); ++i) {
            if (i > 0)
                QTest::keyClick(w.canvas(), Qt::Key_Return, Qt::ShiftModifier);
            QTest::keyClicks(w.canvas(), address.at(i));
        }
        QTest::keyClick(w.canvas(), Qt::Key_Return);
        QTest::keyClicks(w.canvas(), QStringLiteral("jan@example.com"));
        QApplication::processEvents();

        // --- the model: one paragraph, four line breaks inside it ---------
        const Text::Story *story = w.publication()->story(storyId);
        QVERIFY(story);
        QCOMPARE(story->paragraphCount(), 2);
        QCOMPARE(story->paragraphs.at(0).text, address.join(Text::lineBreak()));
        QCOMPARE(story->paragraphs.at(0).text.count(Text::lineBreak()), 4);
        // Word Count agrees: the address is one paragraph, not five.
        QCOMPARE(Text::count(*story).paragraphs, 2);

        // --- the layout: five lines, one paragraph ------------------------
        const Text::FrameResult *laid = w.publication()->layoutFor(storyId).frame(frameId);
        QVERIFY(laid);
        QVector<const Text::Line *> lines;
        QVector<const Text::Line *> email;
        for (const Text::Line &line : laid->lines)
            (line.paragraph == 0 ? lines : email).append(&line);
        QCOMPARE(lines.size(), 5);
        QCOMPARE(email.size(), 1);

        // Only the first of the five begins the paragraph, and only the last
        // of them ends it: the four in between are soft returns.
        for (int i = 0; i < lines.size(); ++i) {
            QCOMPARE(lines.at(i)->firstOfParagraph, i == 0);
            QCOMPARE(lines.at(i)->lastOfParagraph, i == lines.size() - 1);
            QCOMPARE(lines.at(i)->softBreak, i < lines.size() - 1);
        }

        // The first-line indent is the *paragraph's* first line and nobody
        // else's — a soft return does not start the indent again.
        for (int i = 2; i < lines.size(); ++i)
            QCOMPARE(lines.at(i)->x, lines.at(1)->x);
        QCOMPARE(lines.at(0)->x - lines.at(1)->x, indentFirst);
        // And the next paragraph does get it back.
        QCOMPARE(email.at(0)->x, lines.at(0)->x);

        // The paragraph spacing likewise. Between two soft-returned lines
        // there is a line's step and nothing else; between the address and
        // the e-mail there is that step plus the paragraph spacing.
        const double step = lines.at(1)->baseline - lines.at(0)->baseline;
        QVERIFY(step > 0);
        for (int i = 2; i < lines.size(); ++i)
            QCOMPARE(lines.at(i)->baseline - lines.at(i - 1)->baseline, step);
        QCOMPARE(email.at(0)->baseline - lines.at(4)->baseline - step, space);

        // --- the formatting marks ----------------------------------------
        // View ▸ Formatting Marks draws a soft return, and draws it as
        // something other than a paragraph mark.
        const auto painted = [](const Text::Line &line, bool marks) {
            QImage image(260, 80, QImage::Format_ARGB32);
            image.fill(Qt::white);
            Render::Options options;
            options.formattingMarks = marks;
            options.origin = QPointF(8 - line.x, 8 - line.top);
            QPainter painter(&image);
            Render::paintLine(painter, line, options);
            painter.end();
            return image;
        };
        Text::Line soft = *lines.at(0);
        Text::Line hard = soft;
        hard.softBreak = false;
        hard.lastOfParagraph = true;
        QVERIFY2(painted(soft, true) != painted(soft, false),
                 "a soft return should draw a formatting mark of its own");
        QVERIFY2(painted(soft, true) != painted(hard, true),
                 "a soft return's mark should not be the paragraph mark");

        for (const Text::Line &line : laid->lines)
            baselines.append(line.baseline);
        w.publication()->setFilePath(file);
        QVERIFY(w.save());
    }

    {
        // Saved and reopened: the line breaks are still line breaks, and the
        // address still lays out in exactly the same places.
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY2(w.openFile(file), qPrintable(w.hintText()));

        const Text::Story *story = w.publication()->story(storyId);
        QVERIFY(story);
        QCOMPARE(story->paragraphCount(), 2);
        QCOMPARE(story->paragraphs.at(0).text, address.join(Text::lineBreak()));

        const Text::FrameResult *laid = w.publication()->layoutFor(storyId).frame(frameId);
        QVERIFY(laid);
        QCOMPARE(laid->lines.size(), baselines.size());
        for (int i = 0; i < laid->lines.size(); ++i)
            QCOMPARE(laid->lines.at(i).baseline, baselines.at(i));

        // A paragraph style applied over the lot leaves them one paragraph of
        // five lines: a soft return is text, not a paragraph boundary, so
        // there is nothing for the style to be applied to five times.
        {
            Text::Story edited = *story;
            edited.setParagraphStyle(Text::Range(edited.begin(), edited.end()),
                                     QStringLiteral("Heading 2"));
            w.publication()->setStory(edited);
        }
        const Text::Story *restyled = w.publication()->story(storyId);
        QCOMPARE(restyled->paragraphCount(), 2);
        QCOMPARE(restyled->paragraphs.at(0).text.count(Text::lineBreak()), 4);
        QCOMPARE(restyled->paragraphs.at(0).style, QStringLiteral("Heading 2"));

        const Text::FrameResult *after = w.publication()->layoutFor(storyId).frame(frameId);
        QVERIFY(after);
        int addressLines = 0;
        for (const Text::Line &line : after->lines)
            if (line.paragraph == 0)
                ++addressLines;
        QCOMPARE(addressLines, 5);
    }

    {
        // And a soft return at the *end* of a paragraph gives the caret the
        // blank line it has just made, rather than leaving it where it was.
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.canvas()->zoomToFitPage();

        const QString id = w.publication()->addTextFrame(QRectF(40, 40, 320, 300));
        const QString newStory = w.publication()->object(id)->storyId;
        w.canvas()->beginTextEdit(id);
        QTest::keyClicks(w.canvas(), QStringLiteral("Flat 2"));
        QTest::keyClick(w.canvas(), Qt::Key_Return, Qt::ShiftModifier);
        QApplication::processEvents();

        QCOMPARE(w.publication()->story(newStory)->paragraphCount(), 1);
        const Text::Result &laid = w.publication()->layoutFor(newStory);
        const Text::FrameResult *only = laid.frame(id);
        QVERIFY(only);
        QCOMPARE(only->lines.size(), 2);
        QVERIFY(only->lines.at(0).softBreak);
        QVERIFY(!only->lines.at(0).lastOfParagraph);
        QVERIFY(only->lines.at(1).items.isEmpty());
        QVERIFY(only->lines.at(1).lastOfParagraph);
        // The paragraph mark is on the blank line, which is where it belongs.
        QVERIFY(!only->lines.at(1).softBreak);

        const Text::Line *caretLine =
            Text::lineFor(laid, w.canvas()->textEditor()->caret());
        QVERIFY(caretLine);
        QCOMPARE(caretLine->baseline, only->lines.at(1).baseline);
    }
}

// Insert ▸ Break's three shortcuts, JAN-862
class BreakShortcutRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void everyModifierOnReturnInsertsWhatTheGuidesSay();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(BreakShortcutRow, "text/BreakShortcutRow", 717, 1);

void BreakShortcutRow::everyModifierOnReturnInsertsWhatTheGuidesSay()
{
    // Both guides in one sentence (x9. 60, x5. 118): "To flow text to the next
    // column (Column Break), frame (Frame Break) or page (Page Break): Press
    // Ctrl+Return, Alt+Return or Ctrl+Shift+Return, respectively." With
    // Shift+Return's soft return (JAN-803) and the plain Return that starts a
    // paragraph, that is all five things Return does, and this case is all
    // five — the two that were wrong were wrong in a way only the *other*
    // combinations show up: Ctrl+Return gave the page break, and Alt+Return
    // was not handled at all and so started a paragraph.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    // The five chords, against the story they are typed into. Each assertion
    // is the whole paragraph rather than the last character, so a combination
    // that inserts the *wrong* break is as visible as one that inserts none.
    const QString column(Text::columnBreak());
    const QString frame = column + Text::frameBreak();
    const QString page = frame + Text::pageBreak();
    const QString soft = page + Text::lineBreak();
    const auto fiveChords = [&](QWidget *target, const QString &id) {
        const auto type = [&](Qt::KeyboardModifiers modifiers) {
            QTest::keyClick(target, Qt::Key_Return, modifiers);
            QApplication::processEvents();
        };
        const auto story = [&] { return w.publication()->story(id); };

        // Ctrl+Return: the column break, the mildest of the three. It gave the
        // page break — the most disruptive — before JAN-862.
        type(Qt::ControlModifier);
        QCOMPARE(story()->paragraphs.at(0).text, column);
        // Alt+Return: the frame break. Unhandled before JAN-862, so it fell
        // through and started a paragraph; the count is as much the point as
        // the character.
        type(Qt::AltModifier);
        QCOMPARE(story()->paragraphs.at(0).text, frame);
        // Ctrl+Shift+Return: the page break, which was already right by the
        // accident of Ctrl being asked before Shift and has to stay right now
        // that Ctrl alone means something else.
        type(Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(story()->paragraphs.at(0).text, page);
        // Shift+Return: still the soft return JAN-803 added.
        type(Qt::ShiftModifier);
        QCOMPARE(story()->paragraphs.at(0).text, soft);
        // All four of those are one paragraph: none of them is a return.
        QCOMPARE(story()->paragraphCount(), 1);
        // And a plain Return still starts one, inserting no character at all.
        type(Qt::NoModifier);
        QCOMPARE(story()->paragraphCount(), 2);
        QCOMPARE(story()->paragraphs.at(1).text, QString());
    };

    // --- on the page -------------------------------------------------------
    const QString frameId = w.publication()->addTextFrame(QRectF(40, 40, 320, 400));
    w.canvas()->beginTextEdit(frameId);
    QVERIFY(w.canvas()->isEditingText());
    fiveChords(w.canvas(), w.publication()->object(frameId)->storyId);

    // --- and in the Story Editor -------------------------------------------
    // Which is not the same route and is the one that was broken. §14.5's
    // window is a separate top-level window, so MainWindow's QAction shortcuts
    // are out of scope in it and `TextEditor::keyPress` is the only thing a
    // chord reaches: Ctrl+Return in here really did insert a page break, with
    // nothing in front of it to disagree.
    w.canvas()->endTextEdit();
    const QString second = w.publication()->addTextFrame(QRectF(400, 40, 320, 400));
    w.canvas()->setSelection({second});
    QApplication::processEvents();
    QAction *open = w.action(QStringLiteral("edit.edit-story"));
    QVERIFY(open);
    open->trigger();
    QApplication::processEvents();
    StoryEditorWindow *editor = w.storyEditorWindow();
    QVERIFY(editor);
    StoryGalley *galley = editor->galley();
    QVERIFY(galley && galley->textEditor()->isActive());
    fiveChords(galley, galley->storyId());

    // --- and the menu says the same thing ----------------------------------
    // On the page it is the menu that answers the chord: a window-level
    // QAction shortcut is matched before the key reaches the canvas. So the
    // specification's three bindings have to be the editor's three, or the two
    // surfaces would disagree about what Ctrl+Return means.
    const auto shortcutOf = [&](const char *id) {
        QAction *action = w.action(QString::fromLatin1(id));
        return action ? action->shortcut().toString(QKeySequence::PortableText) : QString();
    };
    QCOMPARE(shortcutOf("insert.column-break"), QStringLiteral("Ctrl+Return"));
    QCOMPARE(shortcutOf("insert.frame-break"), QStringLiteral("Alt+Return"));
    QCOMPARE(shortcutOf("insert.page-break"), QStringLiteral("Ctrl+Shift+Return"));
}

// the Story Editor and the Story panel
class StoryEditorRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theStoryEditorShowsOneStoryWhateverFramesShowIt();
    void theStoryPanelIsTheBottomDocksWritePlusRow();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(StoryEditorRow, "text/StoryEditorRow", 720, 2);

void StoryEditorRow::theStoryEditorShowsOneStoryWhateverFramesShowIt()
{
    // JAN-683, UI spec §14.5. The specification's own sentence is "the whole
    // story as flowing text, independent of the frames showing it", and this
    // case is that sentence turned into assertions: one column here where the
    // page has three frames on two pages, every paragraph in it, and an edit
    // made in the middle of it coming out of the *third* frame on the page.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    Doc::Publication *p = w.publication();
    QVERIFY(p->addPages(1) > 0);
    p->setCurrentPageIndex(0);
    const QString first = p->addTextFrame(QRectF(40, 40, 220, 70));
    const QString second = p->addTextFrame(QRectF(300, 40, 220, 70));
    // Taken while page 1 is still current: `Publication::object()` searches the
    // *current* page, and the third frame is deliberately on the second one.
    const QString storyId = p->object(first)->storyId;
    p->setCurrentPageIndex(1);
    const QString third = p->addTextFrame(QRectF(40, 40, 220, 400));
    QVERIFY(p->linkFrames(first, second));
    QVERIFY(p->linkFrames(second, third));
    {
        // Long enough to reach the third frame: two 220×70 frames hold about
        // ten lines between them, and the point of the case is a story that
        // genuinely spans pages.
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(4, 6, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        p->setStory(story);
    }
    QCOMPARE(p->story(storyId)->frameCount(), 3);
    QVERIFY(p->story(storyId)->paragraphCount() >= 4);

    // The route a person has: select the frame, Edit ▸ Edit Story. Back on
    // page 1, because that is where the frame being selected is.
    p->setCurrentPageIndex(0);
    QApplication::processEvents();
    w.canvas()->setSelection({first});
    QApplication::processEvents();
    QAction *open = w.action(QStringLiteral("edit.edit-story"));
    QVERIFY(open);
    open->trigger();
    QApplication::processEvents();

    StoryEditorWindow *editor = w.storyEditorWindow();
    QVERIFY2(editor, "Edit ▸ Edit Story must open §14.5's window");
    QCOMPARE(editor->windowTitle(), QStringLiteral("Story Editor"));
    QVERIFY(editor->isVisible());
    StoryGalley *galley = editor->galley();
    QVERIFY(galley);
    QCOMPARE(galley->storyId(), storyId);
    // §11.3 names the default and `StoryGalley::defaultZoom` gives both reasons
    // for it, one of them JAN-703. A default that drifted from the document
    // would make that note a lie, so it is asserted rather than assumed.
    QCOMPARE(galley->zoom(), StoryGalley::defaultZoom);

    // --- independent of the frames showing it ----------------------------
    // Three frames on the page; one column in here, and every paragraph of the
    // story is in that one column. Those two statements together are the row.
    QCOMPARE(p->layoutFor(storyId).frames.size(), 3);
    QCOMPARE(galley->flow().frames.size(), 1);
    const Text::FrameResult *column = galley->flow().frame(StoryGalley::columnId());
    QVERIFY(column);
    QCOMPARE(column->from, p->story(storyId)->begin());
    QCOMPARE(column->to, p->story(storyId)->end());
    QVERIFY2(!galley->flow().overflows,
             "the galley is a column the height of the story, so it cannot overflow");

    // The page's own flow still ends in the third frame, which is the half of
    // "independent" that is easy to break: a galley that quietly re-laid the
    // publication would show up here.
    const Text::FrameResult *onPage = p->layoutFor(storyId).frame(third);
    QVERIFY(onPage);
    QVERIFY2(!onPage->lines.isEmpty(), "the story should reach the third frame on the page");
    const Text::Caret startedAt = onPage->from;

    // --- the round trip is not a step ------------------------------------
    // Type into the *first* paragraph in the galley. Nothing is written back
    // on close because nothing was held back: the keystroke goes into the
    // publication's story, and the page's third frame reflows for it.
    galley->textEditor()->setCaret(Text::Caret{0, 0});
    QTest::keyClicks(galley, QStringLiteral("Preface. "));
    QApplication::processEvents();

    QVERIFY2(p->story(storyId)->paragraphs.at(0).text.startsWith(QStringLiteral("Preface. ")),
             "typing in the galley must write through to the publication's story");
    const Text::FrameResult *after = p->layoutFor(storyId).frame(third);
    QVERIFY(after);
    QVERIFY2(after->from != startedAt,
             "nine characters in the first paragraph must reflow the third frame");

    // --- and it is actually drawn ----------------------------------------
    // The flow being right is not the same statement as the galley painting
    // it: `Render::paintLine()` is reached from here with a different origin
    // and a different scale from the canvas's, and a galley that laid the
    // story out perfectly and drew nothing would pass every assertion above.
    QApplication::processEvents();
    const QImage shot = galley->viewport()->grab().toImage();
    QSet<QRgb> colours;
    for (int y = 0; y < shot.height(); y += 2)
        for (int x = 0; x < shot.width(); x += 2)
            colours.insert(shot.pixel(x, y));
    QVERIFY2(colours.size() > 3,
             "the galley painted no text: one colour is an empty widget");
    // Saved beside booklet-view.png, for the same reason: a number that says
    // ink was drawn is not a picture of what was drawn, and §14.5 is a window
    // a person is supposed to look at.
    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/story-editor.png");
    QVERIFY2(editor->grab().save(out), qPrintable(out));
    qInfo("the Story Editor was rendered to %s", qPrintable(out));

    // It is one undo entry's worth of ordinary history, not a dialog's
    // commit: Undo puts the text back and leaves the window open.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QVERIFY(!p->story(storyId)->paragraphs.at(0).text.startsWith(QStringLiteral("Preface. ")));
    QVERIFY(editor->isVisible());
}

void StoryEditorRow::theStoryPanelIsTheBottomDocksWritePlusRow()
{
    // JAN-683. §2.2's token note has said since `P1` that the bottom dock
    // "hosts Chart Data and the WritePlus preview", and until §14.5 landed
    // there was nothing for the second half of that to mean. The panel is the
    // *same* galley as the window — asserted here by driving it, because a
    // second galley that laid the text out its own way would pass a test that
    // only checked the tab exists.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *panel = w.findChild<StoryPanel *>();
    QVERIFY2(panel, "§11.1's Publication group must carry a Story tab");
    QVERIFY(panel->galley());
    // Nothing selected and no caret: nothing to show, and it says so by being
    // empty rather than by holding the last story it saw.
    QVERIFY(panel->galley()->storyId().isEmpty());

    Doc::Publication *p = w.publication();
    const QString frame = p->addTextFrame(QRectF(40, 40, 300, 160));
    const QString storyId = p->object(frame)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), QStringLiteral("A sentence to glance at."));
        p->setStory(story);
    }

    // A selected text frame says which frame; a caret says which story. The
    // panel reads them in that order, the same way §8 orders the context rows.
    w.canvas()->setSelection({frame});
    QApplication::processEvents();
    QCOMPARE(panel->galley()->storyId(), storyId);

    // The three controls §11.3 specifies are the three the census counted — and
    // Open in Story Editor really does open §14.5 on the same story.
    QCOMPARE(PanelCensus::unclaimedLabels(&w, QStringLiteral("story")), QStringList());
    auto *openButton = w.findChild<QToolButton *>(
        PanelCensus::name(QStringLiteral("story"), QStringLiteral("Open in Story Editor")));
    QVERIFY(openButton);
    QVERIFY(openButton->isEnabled());
    openButton->click();
    QApplication::processEvents();
    QVERIFY(w.storyEditorWindow());
    QCOMPARE(w.storyEditorWindow()->galley()->storyId(), storyId);
}

// the style panels, the Format menu and lists
class TextStyleRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theStylePanelsFollowTheCaretAndWriteBack();
    void theFormatMenuFormatsTheCaret();
    void listsNumberThemselvesThroughTheMenu();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(TextStyleRow, "text/TextStyleRow", 730, 3);

void TextStyleRow::theStylePanelsFollowTheCaretAndWriteBack()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 200));
    const QString storyId = w.publication()->object(frame)->storyId;
    w.canvas()->beginTextEdit(frame);
    QTest::keyClicks(w.canvas(), QStringLiteral("Heading"));
    QApplication::processEvents();

    // The four panels exist, and they are real panels rather than the
    // specification's controls built and disabled.
    auto *character = w.findChild<QWidget *>(QStringLiteral("panel:character"));
    auto *paragraph = w.findChild<QWidget *>(QStringLiteral("panel:paragraph"));
    auto *styles = w.findChild<QWidget *>(QStringLiteral("panel:text-styles"));
    auto *fonts = w.findChild<QWidget *>(QStringLiteral("panel:fonts"));
    QVERIFY(character);
    QVERIFY(paragraph);
    QVERIFY(styles);
    QVERIFY(fonts);
    QVERIFY(character->isEnabled());

    // The Character panel's size box shows the resolved size and writes a
    // change back into the story.
    auto *size = w.findChild<QDoubleSpinBox *>(QStringLiteral("panel:character:Size"));
    QVERIFY(size);
    const Text::ResolvedChar before = w.canvas()->textEditor()->resolvedCharFormat();
    QCOMPARE(size->value(), before.size);
    w.canvas()->textEditor()->selectAll();
    size->setValue(33.0);
    QApplication::processEvents();
    QCOMPARE(*w.publication()->story(storyId)->paragraphs.at(0).formatAt(0).size, 33.0);

    // The Paragraph panel's space-before box likewise.
    auto *spaceBefore =
        w.findChild<QDoubleSpinBox *>(QStringLiteral("panel:paragraph:Space Before"));
    QVERIFY(spaceBefore);
    spaceBefore->setValue(21.0);
    QApplication::processEvents();
    QCOMPARE(*w.publication()->story(storyId)->paragraphs.at(0).format.spaceBefore, 21.0);

    // The Text Styles panel lists the shipped styles and applies one.
    auto *list = w.findChild<QListWidget *>(QStringLiteral("panel:text-styles:Styles"));
    QVERIFY(list);
    QVERIFY(list->count() >= 6);
    int heading = -1;
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->text() == QLatin1String("Heading 1"))
            heading = i;
    QVERIFY(heading >= 0);
    list->setCurrentRow(heading);
    auto *apply = w.findChild<QToolButton *>(QStringLiteral("panel:text-styles:Apply"));
    QVERIFY(apply);
    apply->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->story(storyId)->paragraphs.at(0).style,
             QStringLiteral("Heading 1"));

    // And defining a style from the selection puts it on the list and on the
    // paragraph, with the local formatting folded into it.
    auto *name = w.findChild<QLineEdit *>(QStringLiteral("styles:name"));
    QVERIFY(name);
    name->setText(QStringLiteral("Deck"));
    auto *define = w.findChild<QToolButton *>(QStringLiteral("panel:text-styles:New Style"));
    QVERIFY(define);
    define->click();
    QApplication::processEvents();
    QVERIFY(w.publication()->textStyles().contains(QStringLiteral("Deck")));
    QCOMPARE(w.publication()->story(storyId)->paragraphs.at(0).style, QStringLiteral("Deck"));
    QCOMPARE(w.publication()->textStyles().style(QStringLiteral("Deck"))->basedOn,
             QStringLiteral("Heading 1"));
}

void TextStyleRow::theFormatMenuFormatsTheCaret()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // With no caret, every text command is disabled and says so — the rule
    // the whole window follows.
    QVERIFY(!w.action(QStringLiteral("format.bold"))->isEnabled());
    QVERIFY(!w.action(QStringLiteral("text.hyphenation"))->isEnabled());

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 200));
    const QString storyId = w.publication()->object(frame)->storyId;
    w.canvas()->beginTextEdit(frame);
    QTest::keyClicks(w.canvas(), QStringLiteral("one two three"));
    QApplication::processEvents();
    w.canvas()->textEditor()->selectAll();

    QVERIFY(w.action(QStringLiteral("format.bold"))->isEnabled());
    w.action(QStringLiteral("format.bold"))->trigger();
    w.action(QStringLiteral("format.italic"))->trigger();
    w.action(QStringLiteral("format.underline"))->trigger();
    w.action(QStringLiteral("format.align-centre"))->trigger();
    w.action(QStringLiteral("format.case.upper"))->trigger();
    QApplication::processEvents();

    const Text::Story *story = w.publication()->story(storyId);
    const Text::CharFormat format = story->paragraphs.at(0).formatAt(0);
    QVERIFY(format.bold.value_or(false));
    QVERIFY(format.italic.value_or(false));
    QVERIFY(format.underline.value_or(false));
    QCOMPARE(*format.textCase, Text::TextCase::Upper);
    QCOMPARE(*story->paragraphs.at(0).format.align, Text::Align::Centre);
    // The menu items show the state they would change.
    QVERIFY(w.action(QStringLiteral("format.bold"))->isChecked());
    QVERIFY(w.action(QStringLiteral("format.align-centre"))->isChecked());

    // Bold again takes it off, rather than making it bold twice.
    w.action(QStringLiteral("format.bold"))->trigger();
    QApplication::processEvents();
    QVERIFY(!w.publication()
                 ->story(storyId)
                 ->paragraphs.at(0)
                 .formatAt(0)
                 .bold.value_or(false));

    // Clear Formatting drops the overrides and keeps the style.
    w.action(QStringLiteral("format.clear-formatting"))->trigger();
    QApplication::processEvents();
    QVERIFY(w.publication()->story(storyId)->paragraphs.at(0).formatAt(0).isEmpty());
    // The characters a person typed survived being upper-cased: the case was
    // a property of the text, not a destructive edit of it.
    QCOMPARE(w.publication()->story(storyId)->plainText(), QStringLiteral("one two three"));
}

void TextStyleRow::listsNumberThemselvesThroughTheMenu()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 300));
    const QString storyId = w.publication()->object(frame)->storyId;
    w.canvas()->beginTextEdit(frame);
    QTest::keyClicks(w.canvas(), QStringLiteral("one"));
    QTest::keyClick(w.canvas(), Qt::Key_Return);
    QTest::keyClicks(w.canvas(), QStringLiteral("two"));
    QTest::keyClick(w.canvas(), Qt::Key_Return);
    QTest::keyClicks(w.canvas(), QStringLiteral("three"));
    QApplication::processEvents();
    w.canvas()->textEditor()->selectAll();
    w.canvas()->textEditor()->setList(Text::ListKind::Number);
    QApplication::processEvents();

    QStringList markers;
    for (const Text::Line *line : w.publication()->layoutFor(storyId).allLines())
        if (!line->marker.isEmpty())
            markers << line->marker;
    QCOMPARE(markers, QStringList({QStringLiteral("1."), QStringLiteral("2."),
                                   QStringLiteral("3.")}));

    // A level deeper renumbers from the scheme's second level, which is what
    // makes it a multi-level scheme rather than three lists.
    w.canvas()->textEditor()->setSelection(
        Text::Range(Text::Caret{1, 0}, Text::Caret{1, 3}));
    w.canvas()->textEditor()->changeListLevel(1);
    QApplication::processEvents();
    markers.clear();
    for (const Text::Line *line : w.publication()->layoutFor(storyId).allLines())
        if (!line->marker.isEmpty())
            markers << line->marker;
    QCOMPARE(markers, QStringList({QStringLiteral("1."), QStringLiteral("a."),
                                   QStringLiteral("2.")}));
}

// §11.3's Justification: what becomes of the last line of a justified
// paragraph, and the value the Paragraph panel used to throw away (JAN-825)
class JustificationRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theLastLineOfAJustifiedParagraphIsSetFourWays();
    void visitingTheParagraphPanelDoesNotDowngradeAForceJustifiedParagraph();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(JustificationRow, "text/JustificationRow", 735, 2);

/** The story id of a frame filled with enough words to wrap several times, so
 *  that a paragraph has a last line distinct from the ones above it. */
namespace {
QString wrappedParagraph(MainWindow *w, const QRectF &box)
{
    const QString frame = w->publication()->addTextFrame(box);
    const QString storyId = w->publication()->object(frame)->storyId;
    Text::Story story = Text::Story::fromPlainText(
        storyId,
        QStringLiteral("The last line of a justified paragraph is the one line that is not "
                       "stretched out to both margins, and what happens to it instead is "
                       "the thing this control chooses. Short tail."));
    story.addFrame(frame);
    w->publication()->setStory(story);
    return storyId;
}
} // namespace

void JustificationRow::theLastLineOfAJustifiedParagraphIsSetFourWays()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QRectF box(40, 40, 300, 260);
    const QString storyId = wrappedParagraph(&w, box);

    // The four justified alignments differ in the last line and in nothing
    // else, so each is measured against the same paragraph: the line above the
    // last is stretched the same way by all four, and only the last moves.
    const auto setAlign = [&](Text::Align align) {
        Text::Story story = *w.publication()->story(storyId);
        Text::ParaFormat format;
        format.align = align;
        story.applyParaFormat(Text::Range(story.begin(), story.end()), format);
        w.publication()->setStory(story);
        QApplication::processEvents();
    };
    struct Measured {
        double firstX;
        double firstWidth;
        double lastX;
        double lastWidth;
        /** Spaces on the last line with ink still to come after them — the gaps
         *  force-justify has to widen. Counted because a last line with none
         *  cannot be stretched however it is aligned, and a width assertion
         *  against such a line would be measuring the sentence rather than the
         *  code. */
        int lastGaps;
    };
    const auto measure = [&]() {
        const QVector<const Text::Line *> lines = w.publication()->layoutFor(storyId).allLines();
        Measured out{0, 0, 0, 0, 0};
        bool haveFirst = false;
        for (const Text::Line *line : lines) {
            if (!haveFirst && !line->lastOfParagraph) {
                out.firstX = line->x;
                out.firstWidth = line->width;
                haveFirst = true;
            }
            if (!line->lastOfParagraph)
                continue;
            out.lastX = line->x;
            out.lastWidth = line->width;
            out.lastGaps = 0;
            int lastInk = -1;
            for (int i = 0; i < line->items.size(); ++i)
                if (!line->items.at(i).isSpace)
                    lastInk = i;
            for (int i = 0; i < lastInk; ++i)
                if (line->items.at(i).isSpace)
                    ++out.lastGaps;
        }
        return out;
    };

    setAlign(Text::Align::Justify);
    const Measured ragged = measure();
    // The paragraph really does wrap, or none of what follows means anything:
    // a one-line paragraph is all last line and would pass every comparison
    // below by having nothing to compare.
    QVERIFY2(ragged.firstWidth > 0,
             "the paragraph did not wrap, so it has no line that is not its last");
    const double column = ragged.firstWidth;
    // Plain Justify: the last line starts at the left margin like every other
    // line, and is shorter than the column because it is not stretched.
    QCOMPARE(ragged.lastX, ragged.firstX);
    QVERIFY2(ragged.lastWidth < column - 1.0,
             qPrintable(QStringLiteral("last line %1px of a %2px column — it was stretched")
                            .arg(ragged.lastWidth)
                            .arg(column)));
    const double slack = column - ragged.lastWidth;

    // Last Line Centre: the same line, moved right by half the slack.
    setAlign(Text::Align::JustifyLastCentre);
    const Measured centred = measure();
    QCOMPARE(centred.firstX, ragged.firstX);
    QCOMPARE(centred.firstWidth, ragged.firstWidth);
    QVERIFY(qAbs(centred.lastWidth - ragged.lastWidth) < 0.01);
    QVERIFY2(qAbs(centred.lastX - (ragged.lastX + slack / 2.0)) < 0.01,
             qPrintable(QStringLiteral("last line at %1, expected %2")
                            .arg(centred.lastX)
                            .arg(ragged.lastX + slack / 2.0)));

    // Last Line Right: moved right by all of it, so it ends at the margin the
    // stretched lines end at.
    setAlign(Text::Align::JustifyLastRight);
    const Measured flushed = measure();
    QVERIFY2(qAbs(flushed.lastX - (ragged.lastX + slack)) < 0.01,
             qPrintable(QStringLiteral("last line at %1, expected %2")
                            .arg(flushed.lastX)
                            .arg(ragged.lastX + slack)));
    QVERIFY(qAbs((flushed.lastX + flushed.lastWidth)
                 - (flushed.firstX + flushed.firstWidth)) < 0.01);

    // Last Line Justified — force justify. Now the last line is stretched too,
    // so it is as wide as the column rather than short of it.
    setAlign(Text::Align::JustifyAll);
    const Measured forced = measure();
    QCOMPARE(forced.lastX, ragged.firstX);
    QVERIFY2(ragged.lastGaps > 0,
             "the last line is one word, so there is no gap for force-justify to widen");
    QVERIFY2(qAbs(forced.lastWidth - column) < 0.01,
             qPrintable(QStringLiteral("forced last line %1px of a %2px column")
                            .arg(forced.lastWidth)
                            .arg(column)));

    // And all four survive a trip through the file, which is what makes them a
    // property of the document rather than of this session.
    for (Text::Align align : {Text::Align::Justify, Text::Align::JustifyLastCentre,
                              Text::Align::JustifyLastRight, Text::Align::JustifyAll}) {
        QCOMPARE(Text::alignFromToken(Text::alignToken(align)), align);
        QVERIFY(Text::isJustified(align));
    }
}

void JustificationRow::visitingTheParagraphPanelDoesNotDowngradeAForceJustifiedParagraph()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString storyId = wrappedParagraph(&w, QRectF(40, 40, 300, 260));
    const QString frame = w.publication()->story(storyId)->frames.first();
    {
        Text::Story story = *w.publication()->story(storyId);
        Text::ParaFormat format;
        format.align = Text::Align::JustifyAll;
        story.applyParaFormat(Text::Range(story.begin(), story.end()), format);
        w.publication()->setStory(story);
    }
    w.canvas()->beginTextEdit(frame);
    QApplication::processEvents();

    const auto alignNow = [&] {
        return w.canvas()->textEditor()->resolvedParaFormat().align;
    };
    QCOMPARE(alignNow(), Text::Align::JustifyAll);

    auto *justify =
        w.findChild<QToolButton *>(QStringLiteral("panel:paragraph:Alignment:Justify"));
    auto *drop = w.findChild<QComboBox *>(QStringLiteral("panel:paragraph:Justification"));
    QVERIFY(justify);
    QVERIFY(drop);

    // The panel says which of the four justifications is in force, rather than
    // showing the plain Justify button and nothing else. That it *is* checked
    // stays true — all four are justified.
    QVERIFY(justify->isChecked());
    QVERIFY(drop->isEnabled());
    QCOMPARE(drop->currentText(), QStringLiteral("Last Line Justified"));

    // The regression itself: pressing the button the panel already shows as
    // checked used to write `Align::Justify` over the force-justify, with
    // nothing on screen to say it had happened and no way to put it back.
    justify->click();
    QApplication::processEvents();
    QCOMPARE(alignNow(), Text::Align::JustifyAll);

    // Format ▸ Justify did the same thing by its own route, and the menu has no
    // drop to restore it from.
    QAction *menuJustify = w.action(QStringLiteral("format.justify"));
    QVERIFY(menuJustify);
    QVERIFY(menuJustify->isChecked());
    menuJustify->trigger();
    QApplication::processEvents();
    QCOMPARE(alignNow(), Text::Align::JustifyAll);
    // And the tick survived it. Triggering a checkable action unchecks it, so
    // the write back through `applyParaFormat()` is what restores the tick —
    // an early return would have left the run of four showing none.
    QVERIFY(menuJustify->isChecked());

    // The drop is how the treatment is *changed*, and it reaches the document.
    drop->setCurrentIndex(drop->findData(int(Text::Align::JustifyLastCentre)));
    QApplication::processEvents();
    QCOMPARE(alignNow(), Text::Align::JustifyLastCentre);
    QVERIFY(justify->isChecked());

    // Leaving the justified family empties the drop's meaning, so it goes
    // insensitive rather than offering a last-line treatment for a paragraph
    // that has no stretched lines to treat.
    auto *left = w.findChild<QToolButton *>(QStringLiteral("panel:paragraph:Alignment:Left"));
    QVERIFY(left);
    left->click();
    QApplication::processEvents();
    QCOMPARE(alignNow(), Text::Align::Left);
    QVERIFY(!drop->isEnabled());

    // And coming back to Justify from outside the family is plain Justify —
    // the drop has no treatment to preserve, so it must not invent one.
    justify->click();
    QApplication::processEvents();
    QCOMPARE(alignNow(), Text::Align::Justify);
    QVERIFY(drop->isEnabled());
    QCOMPARE(drop->currentText(), QStringLiteral("Last Line Left"));
}

// §11.3's Baseline Grid and Max Consecutive Hyphens: two finished features that
// the Paragraph panel had no way in to (JAN-825). Page Break Before is the third
// case and the other kind of absence — there was no finished feature to reach,
// only a break character in the story, so it took the field (JAN-969).
class ParagraphPanelReachRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theParagraphPanelOpensTheBaselineGridDialogTheFormatMenuOpens();
    void theParagraphPanelSetsAndShowsTheConsecutiveHyphenLimit();
    void theParagraphPanelStartsAParagraphOnANewPageWithoutTouchingTheText();
    void theParagraphPanelSetsAndShowsTheHyphenationZone();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ParagraphPanelReachRow, "text/ParagraphPanelReachRow", 737, 4);

void ParagraphPanelReachRow::theParagraphPanelOpensTheBaselineGridDialogTheFormatMenuOpens()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *button = w.findChild<QToolButton *>(QStringLiteral("panel:paragraph:Baseline Grid"));
    QVERIFY(button);

    // The Paragraph panel disables itself wholesale when no text is being
    // edited — `refresh()` calls `setEnabled(live)`, and Qt propagates that to
    // every child — so this button is insensitive with no caret, exactly like
    // the other twenty-one controls. That is deliberate and it costs nothing,
    // because the grid is a publication setting and `text.baseline-grid` is
    // wired with no gate at all: the dialog is always reachable from the Format
    // menu. Asserted rather than argued, so "never unreachable" is a tested
    // claim and not a comment.
    QVERIFY(!button->isEnabled());
    QAction *menuRoute = w.action(QStringLiteral("text.baseline-grid"));
    QVERIFY(menuRoute);
    QVERIFY(menuRoute->isEnabled());

    const QString storyId = wrappedParagraph(&w, QRectF(40, 40, 300, 260));
    w.canvas()->beginTextEdit(w.publication()->story(storyId)->frames.first());
    QApplication::processEvents();
    QTRY_VERIFY(button->isEnabled());

    // That it reaches §14.18 and not merely *a* dialog: the two spin boxes are
    // the baseline grid's own, so finding them is what distinguishes this from
    // a button wired to the wrong dialog. Modal, so it is inspected from a
    // timer and then cancelled — and a cancelled dialog writes nothing, which
    // is what makes the publication safe to assert against afterwards.
    const double spacingWas = w.publication()->setup().baselineSpacing;
    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        auto *dialog = w.findChild<QDialog *>(QStringLiteral("dialog:baseline-grid"));
        QVERIFY(dialog);
        QVERIFY(dialog->findChild<QDoubleSpinBox *>(QStringLiteral("baseline:spacing")));
        QVERIFY(dialog->findChild<QDoubleSpinBox *>(QStringLiteral("baseline:start")));
        opened = true;
        dialog->reject();
    });
    button->click();
    QTRY_VERIFY(opened);
    QCOMPARE(w.publication()->setup().baselineSpacing, spacingWas);
}

void ParagraphPanelReachRow::theParagraphPanelSetsAndShowsTheConsecutiveHyphenLimit()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString storyId = wrappedParagraph(&w, QRectF(40, 40, 300, 260));
    const QString frame = w.publication()->story(storyId)->frames.first();
    w.canvas()->beginTextEdit(frame);
    QApplication::processEvents();

    auto *box = w.findChild<QSpinBox *>(
        QStringLiteral("panel:paragraph:Max Consecutive Hyphens"));
    QVERIFY(box);

    // 0…10 and not §11.3's "0 … 9". The Hyphenation dialog has always offered
    // 10, so a paragraph can already hold it, and a panel box that stopped at 9
    // would clamp such a paragraph the moment the panel showed it — the quiet
    // downgrade this card was opened for, in a second place.
    QCOMPARE(box->minimum(), 0);
    QCOMPARE(box->maximum(), 10);
    // 0 is "no limit" rather than "no hyphens in a row at all", which is a
    // reading of the field the bare number invites and the model does not mean.
    QCOMPARE(box->specialValueText(), QStringLiteral("no limit"));

    const auto limitNow = [&] {
        return w.canvas()->textEditor()->resolvedParaFormat().hyphenMaxConsecutive;
    };
    QCOMPARE(limitNow(), 0);

    // The panel reaches the document.
    box->setValue(3);
    QApplication::processEvents();
    QCOMPARE(limitNow(), 3);

    // And shows what is already there. The dialog is the other surface on this
    // setting, so a value arriving from it has to come back up the panel rather
    // than leaving the two disagreeing.
    {
        Text::Story story = *w.publication()->story(storyId);
        Text::ParaFormat format;
        format.hyphenMaxConsecutive = 10;
        story.applyParaFormat(Text::Range(story.begin(), story.end()), format);
        w.publication()->setStory(story);
        QApplication::processEvents();
    }
    QTRY_COMPARE(box->value(), 10);
    QCOMPARE(limitNow(), 10);
}

void ParagraphPanelReachRow::theParagraphPanelStartsAParagraphOnANewPageWithoutTouchingTheText()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString storyId = wrappedParagraph(&w, QRectF(40, 40, 300, 260));
    const QString frame = w.publication()->story(storyId)->frames.first();
    w.canvas()->beginTextEdit(frame);
    QApplication::processEvents();

    auto *box = w.findChild<QCheckBox *>(QStringLiteral("panel:paragraph:Page Break Before"));
    QVERIFY(box);
    QVERIFY(!box->isChecked());

    const auto breaksNow = [&] {
        return w.canvas()->textEditor()->resolvedParaFormat().pageBreakBefore;
    };
    QVERIFY(!breaksNow());

    // The panel reaches the document, and what it writes is the paragraph
    // property. The text is asserted unchanged because the other repair this
    // card declined was a box that inserted `Text::pageBreak()` into the story
    // — which would pass the first of these two and fail the second.
    const QString textWas = w.publication()->story(storyId)->paragraphs.at(0).text;
    box->setChecked(true);
    QApplication::processEvents();
    QVERIFY(breaksNow());
    QCOMPARE(w.publication()->story(storyId)->paragraphs.at(0).text, textWas);

    // And shows what is already in the paragraph, so a value arriving from a
    // text style does not leave the box disagreeing with the document.
    {
        Text::Story story = *w.publication()->story(storyId);
        Text::ParaFormat format;
        format.pageBreakBefore = false;
        story.applyParaFormat(Text::Range(story.begin(), story.end()), format);
        w.publication()->setStory(story);
        QApplication::processEvents();
    }
    QTRY_VERIFY(!box->isChecked());
    QVERIFY(!breaksNow());
}

void ParagraphPanelReachRow::theParagraphPanelSetsAndShowsTheHyphenationZone()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString storyId = wrappedParagraph(&w, QRectF(40, 40, 300, 260));
    const QString frame = w.publication()->story(storyId)->frames.first();
    w.canvas()->beginTextEdit(frame);
    QApplication::processEvents();

    auto *box = w.findChild<QDoubleSpinBox *>(
        QStringLiteral("panel:paragraph:Hyphenation Zone"));
    QVERIFY(box);

    // A distance, in the points this panel's other distances are in, over the
    // range §11.3 does not name — 0…999, the same as Space Before and Space
    // After. The Hyphenation dialog offers the identical range over the
    // identical field, so neither surface can clamp the other's value, which is
    // the trap JAN-825's hyphen limit nearly walked into.
    QCOMPARE(box->suffix(), QStringLiteral(" pt"));
    QCOMPARE(box->minimum(), 0.0);
    QCOMPARE(box->maximum(), 999.0);
    // 0 is the absence of a zone — every break the dictionary offers is allowed
    // — and not "no hyphens", which is what a bare "0.00 pt" reads like.
    QCOMPARE(box->specialValueText(), QStringLiteral("any break"));

    const auto zoneNow = [&] {
        return w.canvas()->textEditor()->resolvedParaFormat().hyphenZone;
    };
    QCOMPARE(zoneNow(), 0.0);

    // The panel reaches the document.
    box->setValue(18);
    QApplication::processEvents();
    QCOMPARE(zoneNow(), 18.0);

    // And shows what is already there. The dialog is the other surface on this
    // setting, so a value arriving from it has to come back up the panel rather
    // than leaving the two disagreeing.
    {
        Text::Story story = *w.publication()->story(storyId);
        Text::ParaFormat format;
        format.hyphenZone = 42;
        story.applyParaFormat(Text::Range(story.begin(), story.end()), format);
        w.publication()->setStory(story);
        QApplication::processEvents();
    }
    QTRY_COMPARE(box->value(), 42.0);
    QCOMPARE(zoneNow(), 42.0);
}

// §11.3's Highlight and OpenType Features: two finished features the Character
// panel had no way in to (JAN-824). The same shape as JAN-825's Baseline Grid
// and Max Consecutive Hyphens — the model, the renderer and the file format
// were all written and only the control was missing — so what these cases have
// to prove is the part a census cannot: that the control reaches the feature,
// in both directions, and that the Highlight's *none* reaches it too.
class CharacterPanelReachRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theCharacterPanelSetsAndClearsAHighlight();
    void theCharacterPanelShowsTheHighlightTheRunAlreadyCarries();
    void theCharacterPanelTicksTheFeaturesTheFaceOffers();
    void theCharacterPanelSetsAndShowsNoBreak();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(CharacterPanelReachRow, "text/CharacterPanelReachRow", 738, 4);

namespace {

/** A frame with some text in it and the caret through all of it, which is what
 *  every case below starts from. */
QString editableStory(MainWindow *w)
{
    const QString frame = w->publication()->addTextFrame(QRectF(40, 40, 300, 200));
    w->canvas()->beginTextEdit(frame);
    QTest::keyClicks(w->canvas(), QStringLiteral("Marked"));
    QApplication::processEvents();
    w->canvas()->textEditor()->selectAll();
    return w->publication()->object(frame)->storyId;
}

} // namespace

void CharacterPanelReachRow::theCharacterPanelSetsAndClearsAHighlight()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString storyId = editableStory(&w);

    auto *swatch = w.findChild<QToolButton *>(QStringLiteral("panel:character:Highlight"));
    QVERIFY(swatch);
    QVERIFY(swatch->isEnabled());

    // One click on the swatch opens its menu (JAN-976): `Colour…` first, then
    // `No Highlight`, the half a QColorDialog cannot express. That is the half
    // worth testing, because a dialog cannot be driven from a test without
    // standing a modal window up in front of the suite.
    QVERIFY(swatch->menu());
    QCOMPARE(swatch->popupMode(), QToolButton::InstantPopup);
    QCOMPARE(swatch->menu()->actions().size(), 2);
    QAction *none = swatch->menu()->actions().at(1);
    // Picked the way a person picks it: out of the menu the swatch itself has
    // open. The panel listens to the button's `triggered`, which QToolButton
    // relays only while it has its menu up — so a bare `none->trigger()` would
    // be a gesture nobody can make. The menu runs a nested loop until it
    // closes, so the pick and the close come from a timer inside that loop.
    // Offscreen the closed menu can keep the focus, so the window is asked
    // for it back: the cases after this one press window shortcuts.
    const auto pickNone = [swatch, none, &w] {
        bool picked = false;
        QTimer::singleShot(0, swatch->menu(), [swatch, none, &picked] {
            none->trigger();
            swatch->menu()->close();
            picked = true;
        });
        swatch->showMenu();
        QTest::qWaitFor([&picked] { return picked; }, 5000);
        QTest::qWaitFor([&w] {
            if (QGuiApplication::focusWindow() == w.windowHandle())
                return true;
            w.activateWindow();
            return false;
        }, 2000);
    };
    QCOMPARE(none->text(), QStringLiteral("No Highlight"));
    // Hinted, like every other control a person can hover (JAN-726's rule).
    QVERIFY(!none->toolTip().isEmpty());
    QVERIFY(none->toolTip() != none->text());

    // Nothing to clear yet, so clearing says nothing: `apply()` only sends what
    // differs from the run's resolved format, and a run with no highlight asked
    // to have no highlight is not a change. This is the case that would fail if
    // the clearing half sent an unconditional override.
    pickNone();
    QApplication::processEvents();
    QVERIFY(!w.publication()->story(storyId)->paragraphs.at(0).formatAt(0).highlight.has_value());

    // Set one the way the dialog would, straight onto the control's own value,
    // and the run carries it.
    const Ink::Colour yellow = Ink::Colour::fromQColor(QColor(Qt::yellow));
    {
        Text::CharFormat format;
        format.highlight = yellow;
        w.canvas()->textEditor()->applyCharFormat(format, QStringLiteral("Highlight"));
        QApplication::processEvents();
    }
    QCOMPARE(*w.publication()->story(storyId)->paragraphs.at(0).formatAt(0).highlight, yellow);

    // And now the half the card is about. The run has a highlight, the panel is
    // showing it, and `No Highlight` takes it off — which it can only do by
    // sending a *set* `CharFormat::highlight` holding an unset `Ink::Colour`.
    // `std::nullopt` there would mean "say nothing about the highlight" and the
    // yellow would survive, which is the bug this control's shape invites and
    // the reason this assertion is two lines and not one: the field has to be
    // present **and** unset.
    //
    // The panel has to have *seen* the yellow before it can be asked to take it
    // off: `apply()` sends only what differs from the resolved format, so a
    // panel still showing no highlight would compare equal and send nothing,
    // and the case would pass for the wrong reason.
    QTRY_COMPARE(w.canvas()->textEditor()->resolvedCharFormat().highlight, yellow);
    pickNone();
    QApplication::processEvents();
    const Text::CharFormat after = w.publication()->story(storyId)->paragraphs.at(0).formatAt(0);
    QVERIFY(after.highlight.has_value());
    QVERIFY(!after.highlight->isSet());
    // The resolved view, which is what the renderer reads — `Render.cpp` fills
    // the rectangle behind the glyphs only when this is set, so an unset
    // resolved highlight is the whole of "no wash on the page".
    QVERIFY(!w.canvas()->textEditor()->resolvedCharFormat().highlight.isSet());
}

void CharacterPanelReachRow::theCharacterPanelShowsTheHighlightTheRunAlreadyCarries()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString storyId = editableStory(&w);

    auto *swatch = w.findChild<QToolButton *>(QStringLiteral("panel:character:Highlight"));
    QVERIFY(swatch);

    // The other direction, which is the half a census cannot see at all: a
    // highlight that arrives from the model rather than from the panel has to
    // reach the swatch, or the control writes over values it never showed.
    const Ink::Colour cyan = Ink::Colour::fromQColor(QColor(Qt::cyan));
    Text::Story story = *w.publication()->story(storyId);
    Text::CharFormat format;
    format.highlight = cyan;
    story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
    w.publication()->setStory(story);
    QApplication::processEvents();

    QTRY_COMPARE(w.canvas()->textEditor()->resolvedCharFormat().highlight, cyan);
    // Read back off the control rather than off the model a second time. The
    // icon is the swatch's whole readout, so a null one is a control showing
    // nothing about a run that has something to show.
    QVERIFY(!swatch->icon().isNull());
}

void CharacterPanelReachRow::theCharacterPanelTicksTheFeaturesTheFaceOffers()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString storyId = editableStory(&w);

    auto *tree = w.findChild<QTreeWidget *>(QStringLiteral("panel:character:OpenType Features"));
    QVERIFY(tree);
    QVERIFY(tree->isEnabled());
    // Never empty, which is the rule Format ▸ OpenType Features follows: a face
    // that offers nothing, and a build with no `QFont::setFeature`, each get a
    // disabled row saying so. An empty tree would be indistinguishable from a
    // tree that failed to fill.
    QVERIFY(tree->topLevelItemCount() > 0);

    // Which features are on offer is a question about the face, and the face on
    // this machine is whatever it is — so the case asks the same question the
    // panel asked and skips only if the honest answer is "none here". That is a
    // property of the font set and not of this code, and failing on it would be
    // failing on somebody else's machine.
    const Text::ResolvedChar resolved = w.canvas()->textEditor()->resolvedCharFormat();
    const QStringList offered = Text::featuresOffered(resolved.font());
    if (!Text::featuresAvailable() || offered.isEmpty()) {
        // Then the one row must be the note, and it must not be tickable — a
        // tickable row whose tag is empty would write nothing and look as
        // though it had.
        QCOMPARE(tree->topLevelItemCount(), 1);
        QVERIFY(!(tree->topLevelItem(0)->flags() & Qt::ItemIsUserCheckable));
        QVERIFY(!tree->topLevelItem(0)->toolTip(0).isEmpty());
        QSKIP("no OpenType features on this machine's fonts to tick");
    }

    // Every row is a feature the face actually offers, carrying its tag, and
    // ticked iff the run asks for it. `featuresOffered` is the only source for
    // the rows, so a row for a tag the face does not implement would be the
    // panel offering something that does nothing.
    QTreeWidgetItem *row = nullptr;
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = tree->topLevelItem(i);
        const QString tag = item->data(0, Qt::UserRole).toString();
        QVERIFY(!tag.isEmpty());
        QVERIFY(offered.contains(tag));
        QCOMPARE(item->checkState(0) == Qt::Checked, resolved.features.contains(tag));
        if (!row)
            row = item;
    }
    QVERIFY(row);

    const QString tag = row->data(0, Qt::UserRole).toString();
    const bool was = row->checkState(0) == Qt::Checked;
    row->setCheckState(0, was ? Qt::Unchecked : Qt::Checked);
    QApplication::processEvents();

    // The run now carries an explicit feature list, and the tag is in it or out
    // of it as the tick says. Explicit is the point: unset `features` means the
    // font's own defaults, so turning a default-on feature *off* is only
    // expressible as a list that does not name it — which is what
    // `Text::toggleFeature` builds and what this asserts.
    const Text::CharFormat after = w.publication()->story(storyId)->paragraphs.at(0).formatAt(0);
    QVERIFY(after.features.has_value());
    QCOMPARE(after.features->contains(tag), !was);
    // And it reaches the QFont, which is where a feature becomes something the
    // shaper does — the same call `ResolvedChar::font()` makes when the layout
    // measures and when the renderer draws.
    QCOMPARE(w.canvas()->textEditor()->resolvedCharFormat().features.contains(tag), !was);
}

void CharacterPanelReachRow::theCharacterPanelSetsAndShowsNoBreak()
{
    // §11.3's No Break (JAN-972), the Character panel's last control. Its
    // layout half is measured by `tst_text`; this is the half a layout test
    // cannot reach — that the box writes the property, in both directions, and
    // writes the *property* rather than U+00A0 into the text.
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString storyId = editableStory(&w);

    auto *box = w.findChild<QCheckBox *>(QStringLiteral("panel:character:No Break"));
    QVERIFY(box);
    QVERIFY(box->isEnabled());
    QVERIFY(!box->isChecked());
    // Hinted, like every other control a person can hover (JAN-726's rule).
    QVERIFY(!box->toolTip().isEmpty());

    const QString textWas = w.publication()->story(storyId)->paragraphs.at(0).text;
    box->setChecked(true);
    QApplication::processEvents();
    const Text::CharFormat on = w.publication()->story(storyId)->paragraphs.at(0).formatAt(0);
    QCOMPARE(on.noBreak, std::optional<bool>(true));
    QVERIFY(w.canvas()->textEditor()->resolvedCharFormat().noBreak);
    QCOMPARE(w.publication()->story(storyId)->paragraphs.at(0).text, textWas);

    // And shows what the run already carries, so a value that arrives from the
    // model — a text style, an undo — does not leave the box disagreeing with
    // the document and writing its stale tick back on the next change.
    {
        Text::Story story = *w.publication()->story(storyId);
        Text::CharFormat off;
        off.noBreak = false;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), off);
        w.publication()->setStory(story);
        QApplication::processEvents();
    }
    QTRY_VERIFY(!box->isChecked());
    QVERIFY(!w.canvas()->textEditor()->resolvedCharFormat().noBreak);
}


// §11.3's Preview Text, Preview Size and Substitutions: the three controls the
// Fonts panel never built, which is what made it a list of names rather than a
// font browser (JAN-822, from JAN-632's census).
//
// The second case is the one to keep. This panel deliberately does not look at
// a face until the pointer is on it — `QFontInfo` loads a family, and seven
// hundred of those is a second of window-open time — and a specimen is the
// obvious way to lose that. So the preview is driven on a panel nobody has
// looked at, and the list has to still be empty afterwards.
class FontsPanelReachRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theRowsRenderTheSpecimenAtTheSizeAskedAndStillKnowTheirFace();
    void thePreviewDoesNotFillAPanelNobodyHasLookedAt();
    void thePreviewTextDefaultsToTheSelectionUntilSomebodyTypesTheirOwn();
    void theSubstitutionsButtonReachesTheSubstitutionMapping();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(FontsPanelReachRow, "text/FontsPanelReachRow", 739, 4);

namespace {

/** Raise the tab @a name's panel is on, which is what gives a Studio panel its
 *  show event. The Fonts panel needs one: everything below the first fill is
 *  gated on having been looked at. */
void raisePanel(MainWindow *w, const QString &name)
{
    QWidget *panel = w->findChild<QWidget *>(QStringLiteral("panel:%1").arg(name));
    QVERIFY2(panel, qPrintable(name));
    bool raised = false;
    for (QTabWidget *tabs : w->findChildren<QTabWidget *>()) {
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
}

} // namespace

void FontsPanelReachRow::theRowsRenderTheSpecimenAtTheSizeAskedAndStillKnowTheirFace()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    raisePanel(&w, QStringLiteral("fonts"));

    auto *list = w.findChild<QListWidget *>(QStringLiteral("panel:fonts:Fonts"));
    auto *filter = w.findChild<QLineEdit *>(QStringLiteral("panel:fonts:Filter"));
    auto *previewText = w.findChild<QLineEdit *>(QStringLiteral("panel:fonts:Preview Text"));
    auto *previewSize = w.findChild<QComboBox *>(QStringLiteral("panel:fonts:Preview Size"));
    QVERIFY(list && filter && previewText && previewSize);
    QVERIFY(list->count() > 0);

    // §11.3's four sizes, in its order, and the smallest of them to start —
    // the port drew its rows at 11pt, which is not one of them.
    QCOMPARE(previewSize->count(), 4);
    QCOMPARE(previewSize->itemData(0).toInt(), 12);
    QCOMPARE(previewSize->itemData(1).toInt(), 18);
    QCOMPARE(previewSize->itemData(2).toInt(), 24);
    QCOMPARE(previewSize->itemData(3).toInt(), 36);
    QCOMPARE(previewSize->currentData().toInt(), 12);

    // Narrowed to one family first. The specimen is *typed*, because only a
    // person's own typing may take the field off the selection default, and a
    // rebuild per keystroke across every installed face is not what this case
    // is measuring.
    const QString family = list->item(0)->data(Qt::UserRole).toString();
    QVERIFY(!family.isEmpty());
    filter->setText(family);
    QApplication::processEvents();
    QVERIFY(list->count() >= 1);
    QCOMPARE(list->item(0)->data(Qt::UserRole).toString(), family);
    // With no specimen the row is the family's own name, as it always was.
    QCOMPARE(list->item(0)->text(), family);
    QCOMPARE(list->item(0)->font().family(), family);
    QCOMPARE(list->item(0)->font().pointSize(), 12);
    const int heightAt12 = list->item(0)->sizeHint().height();

    QTest::keyClicks(previewText, QStringLiteral("Quick brown fox"));
    QApplication::processEvents();

    // The row renders the specimen, in its own face — which is what §11.3's
    // "what the rows render" asks for — and the face is unchanged by it.
    QCOMPARE(list->item(0)->text(), QStringLiteral("Quick brown fox"));
    QCOMPARE(list->item(0)->font().family(), family);
    // And the row still knows which family it stands for, which is the part of
    // this change that could go quietly wrong: the label is no longer the
    // family name, so five readers of it had to move to the data role.
    QCOMPARE(list->item(0)->data(Qt::UserRole).toString(), family);

    // Preview Size, which is the row's own point size and so its height.
    previewSize->setCurrentIndex(3);
    QApplication::processEvents();
    QCOMPARE(list->item(0)->font().pointSize(), 36);
    QCOMPARE(list->item(0)->text(), QStringLiteral("Quick brown fox"));
    QVERIFY(list->item(0)->sizeHint().height() > heightAt12);

    // The proof that the family survived the relabelling, rather than the
    // assertion above restating how it is stored: Apply writes a font into the
    // story, and with the rows labelled "Quick brown fox" a panel reading the
    // label would write that.
    const QString frameId = w.publication()->addTextFrame(QRectF(40, 40, 300, 200));
    const QString storyId = w.publication()->object(frameId)->storyId;
    w.canvas()->beginTextEdit(frameId);
    QTest::keyClicks(w.canvas(), QStringLiteral("Heading"));
    w.canvas()->textEditor()->selectAll();
    QApplication::processEvents();

    list->setCurrentRow(0);
    auto *apply = w.findChild<QToolButton *>(QStringLiteral("panel:fonts:Apply"));
    QVERIFY(apply);
    QTRY_VERIFY(apply->isEnabled());
    apply->click();
    QApplication::processEvents();
    QCOMPARE(*w.publication()->story(storyId)->paragraphs.at(0).formatAt(0).family, family);
}

void FontsPanelReachRow::thePreviewDoesNotFillAPanelNobodyHasLookedAt()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *panel = w.findChild<QWidget *>(QStringLiteral("panel:fonts"));
    auto *list = w.findChild<QListWidget *>(QStringLiteral("panel:fonts:Fonts"));
    auto *previewText = w.findChild<QLineEdit *>(QStringLiteral("panel:fonts:Preview Text"));
    auto *previewSize = w.findChild<QComboBox *>(QStringLiteral("panel:fonts:Preview Size"));
    QVERIFY(panel && list && previewText && previewSize);

    // The panel exists, is built, and has not been looked at — the state the
    // lazy fill is for. Raising another tab in its own group rather than
    // asserting whichever tab Studio happens to open on.
    raisePanel(&w, QStringLiteral("character"));
    QVERIFY(!panel->isVisible());
    QCOMPARE(list->count(), 0);

    // Both new controls, driven hard. A preview that filled the list to render
    // itself — or that asked the font database what each face was — fails here
    // rather than in Jan's window a second after it opens.
    QTest::keyClicks(previewText, QStringLiteral("Quick"));
    previewSize->setCurrentIndex(3);
    QApplication::processEvents();
    QCOMPARE(list->count(), 0);

    // And looked at, it fills once, already carrying the specimen and the size.
    raisePanel(&w, QStringLiteral("fonts"));
    QVERIFY(list->count() > 0);
    QCOMPARE(list->item(0)->text(), QStringLiteral("Quick"));
    QCOMPARE(list->item(0)->font().pointSize(), 36);

    // Filled, and still not *read*. `FontCatalogue::technology()` is the one
    // `QFontInfo` call this panel makes and it is on hover only, so every row
    // arrives without a tooltip; a specimen that identified each face as it
    // drew it would show up here as a panel full of them.
    for (int i = 0; i < list->count(); ++i)
        QVERIFY2(list->item(i)->toolTip().isEmpty(),
                 qPrintable(list->item(i)->data(Qt::UserRole).toString()));
}

void FontsPanelReachRow::thePreviewTextDefaultsToTheSelectionUntilSomebodyTypesTheirOwn()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    raisePanel(&w, QStringLiteral("character"));

    const QString frameId = w.publication()->addTextFrame(QRectF(40, 40, 300, 200));
    w.canvas()->beginTextEdit(frameId);
    QTest::keyClicks(w.canvas(), QStringLiteral("Hamburgefonstiv"));
    w.canvas()->textEditor()->selectAll();
    QApplication::processEvents();

    // §11.3: Preview Text "defaults to the selection". Taken when the panel is
    // looked at, which is also the only moment it can be taken without the
    // field fighting the caret.
    raisePanel(&w, QStringLiteral("fonts"));
    auto *previewText = w.findChild<QLineEdit *>(QStringLiteral("panel:fonts:Preview Text"));
    auto *list = w.findChild<QListWidget *>(QStringLiteral("panel:fonts:Fonts"));
    QVERIFY(previewText && list);
    QCOMPARE(previewText->text(), QStringLiteral("Hamburgefonstiv"));
    QVERIFY(list->count() > 0);
    QCOMPARE(list->item(0)->text(), QStringLiteral("Hamburgefonstiv"));

    // And a specimen of their own is theirs. The selection changes underneath
    // it and the panel is looked at again; the field is untouched, because
    // `textEdited` fires for a person's typing and not for the default.
    QTest::keyClicks(previewText, QStringLiteral(" 123"));
    QApplication::processEvents();
    QCOMPARE(previewText->text(), QStringLiteral("Hamburgefonstiv 123"));

    w.canvas()->textEditor()->setSelection(Text::Range(w.canvas()->textEditor()->selection().from,
                                                       w.canvas()->textEditor()->selection().from));
    QApplication::processEvents();
    raisePanel(&w, QStringLiteral("character"));
    raisePanel(&w, QStringLiteral("fonts"));
    QCOMPARE(previewText->text(), QStringLiteral("Hamburgefonstiv 123"));
    QCOMPARE(list->item(0)->text(), QStringLiteral("Hamburgefonstiv 123"));
}

void FontsPanelReachRow::theSubstitutionsButtonReachesTheSubstitutionMapping()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    raisePanel(&w, QStringLiteral("fonts"));

    auto *button = w.findChild<QToolButton *>(QStringLiteral("panel:fonts:Substitutions"));
    auto *list = w.findChild<QListWidget *>(QStringLiteral("panel:fonts:Fonts"));
    QVERIFY(button && list);
    // Not gated on a caret, unlike Apply: what a publication names and this
    // machine has not got is a fact about the publication.
    QVERIFY(button->isEnabled());

    // A publication naming two faces nobody has. This is the state
    // `MainWindow::substituteMissingFonts()` repairs on *open*; a font set
    // after that, or a substitution declined, is what leaves it standing and is
    // the whole reason §11.3 gives the panel a button of its own.
    const QString absentFirst = QStringLiteral("Nonesuch Grotesk PD");
    const QString absentSecond = QStringLiteral("Nonesuch Slab PD");
    QVERIFY(!Text::FontCatalogue::isInstalled(absentFirst));
    QVERIFY(!Text::FontCatalogue::isInstalled(absentSecond));
    const QString frameId = w.publication()->addTextFrame(QRectF(40, 40, 300, 200));
    const QString storyId = w.publication()->object(frameId)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), QStringLiteral("Hamburgefonstiv"));
        Text::CharFormat first;
        first.family = absentFirst;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), first);
        Text::CharFormat second;
        second.family = absentSecond;
        story.applyCharFormat(Text::Range(story.begin(), Text::Caret{0, 1}), second);
        w.publication()->setStory(story);
    }
    QApplication::processEvents();
    QVERIFY(w.publication()->fontsUsed().contains(absentFirst));
    QVERIFY(w.publication()->fontsUsed().contains(absentSecond));

    // The dialogue is driven from a timer and closed from the same one: the
    // report it puts up afterwards is modal too, so a single-shot that only
    // answers the first would hang the case on the second.
    QStringList offered;
    QString labelled;
    bool answered = false;
    QTimer closer;
    closer.setInterval(0);
    QObject::connect(&closer, &QTimer::timeout, &w, [&] {
        if (!answered) {
            auto *dialog =
                w.findChild<QInputDialog *>(QStringLiteral("dialog:font-substitutions"));
            if (!dialog || !dialog->isVisible())
                return;
            offered = dialog->comboBoxItems();
            labelled = dialog->labelText();
            answered = true;
            dialog->setTextValue(offered.value(0));
            dialog->accept();
            return;
        }
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            box->accept();
    });

    // Round one, with nothing selected: the automatic substitution is the one
    // offered and the one taken, which is the mapping §11.3's Values cell names.
    list->setCurrentRow(-1);
    const QString suggested = Text::FontCatalogue::substituteFor(absentFirst);
    QVERIFY(Text::FontCatalogue::isInstalled(suggested));
    closer.start();
    button->click();
    closer.stop();
    QVERIFY(answered);
    // Both missing faces are reported, each beside what it would be set in —
    // the report the hover tooltip could only give one face at a time.
    QCOMPARE(offered.size(), 2);
    QVERIFY2(offered.contains(QStringLiteral("%1 → %2").arg(absentFirst, suggested)),
             qPrintable(offered.join(QStringLiteral("; "))));
    QVERIFY(labelled.contains(QStringLiteral("not installed")));
    // Reached, not merely reported: the publication no longer names it.
    QVERIFY(!w.publication()->fontsUsed().contains(absentFirst));
    QVERIFY(w.publication()->fontsUsed().contains(suggested));

    // Round two, with a face selected: the list *is* the available fonts the
    // guide's own dialogue substitutes from (x5. 131), so the selection wins
    // over the suggestion and the prompt says whose name it is about to use.
    answered = false;
    offered.clear();
    list->setCurrentRow(0);
    const QString chosen = list->item(0)->data(Qt::UserRole).toString();
    QVERIFY(!chosen.isEmpty());
    closer.start();
    button->click();
    closer.stop();
    QVERIFY(answered);
    QCOMPARE(offered.size(), 1);
    QVERIFY2(labelled.contains(chosen), qPrintable(labelled));
    QVERIFY(!w.publication()->fontsUsed().contains(absentSecond));
    QVERIFY(w.publication()->fontsUsed().contains(chosen));
}

// §11.3's Text Styles panel: the six controls that had no widget (JAN-823)
class TextStylesPanelReachRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theCurrentFormatReadoutNamesBothStylesAndWhatIsOverThem();
    void applyToDecidesWhichOfTheCaretsTwoStyleSlotsApplyFills();
    void theFilterShowsAllFourOfItsValuesAndInUseMeansInUse();
    void clearFormattingAndReapplyStyleCallWhatTheFormatMenuCalls();
    void modifyStyleRenamesAStyleAndTheTextUsingItFollows();
    void deletingAStyleFromThePanelCanBeTakenBack();
    void theTextStylePaletteDrawsTheBasedOnChainFromBothItsRoutes();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(TextStylesPanelReachRow, "text/TextStylesPanelReachRow", 741, 7);

namespace {

/** A frame with one paragraph of plain words in it, being edited. Enough for
 *  every case below: these are about the styles on the text rather than about
 *  how it wraps. */
QString editedParagraph(MainWindow *w, const QString &words)
{
    const QString frame = w->publication()->addTextFrame(QRectF(40, 40, 300, 200));
    const QString storyId = w->publication()->object(frame)->storyId;
    Text::Story story = Text::Story::fromPlainText(storyId, words);
    story.addFrame(frame);
    w->publication()->setStory(story);
    w->canvas()->beginTextEdit(frame);
    QApplication::processEvents();
    return storyId;
}

/** Select a style by name in the panel's list. Returns false when the filter
 *  is not showing it, which is a real answer and not a test failure. */
bool pickStyle(MainWindow *w, const QString &name)
{
    auto *list = w->findChild<QListWidget *>(QStringLiteral("panel:text-styles:Styles"));
    if (!list)
        return false;
    for (int i = 0; i < list->count(); ++i) {
        if (list->item(i)->text() == name) {
            list->setCurrentRow(i);
            QApplication::processEvents();
            return true;
        }
    }
    return false;
}

} // namespace

void TextStylesPanelReachRow::theCurrentFormatReadoutNamesBothStylesAndWhatIsOverThem()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *readout = w.findChild<QLabel *>(QStringLiteral("panel:text-styles:Current Format"));
    QVERIFY(readout);
    // §11.3 types it a `label`, which is why it is a `claimShows` and not a
    // `wire` — and an ElidingLabel, because "Strong over Body + local
    // formatting" is wider than a 240px Studio row and a plain QLabel capped
    // below its text cuts the words off without saying so (JAN-464).
    QVERIFY(dynamic_cast<ElidingLabel *>(readout));
    QCOMPARE(readout->text(), QStringLiteral("No text being edited"));

    const QString storyId = editedParagraph(&w, QStringLiteral("one two three"));
    TextEditor *text = w.canvas()->textEditor();
    QTRY_COMPARE(readout->text(), QStringLiteral("Normal"));

    text->selectAll();
    text->setParagraphStyle(QStringLiteral("Body"));
    QApplication::processEvents();
    QTRY_COMPARE(readout->text(), QStringLiteral("Body"));

    // A character style over a paragraph style is §11.3's own example, and it
    // is the state the panel could not previously describe at all: both names
    // resolve onto the same run and only one of them is the paragraph's.
    text->setCharacterStyle(QStringLiteral("Strong"));
    QApplication::processEvents();
    QTRY_COMPARE(readout->text(), QStringLiteral("Strong over Body"));

    // And the overrides over the top of both. This is the part that matters:
    // local formatting and a style read identically on the page, and it is the
    // local formatting that Apply and Clear Formatting are about to throw away.
    Text::CharFormat italic;
    italic.italic = true;
    text->applyCharFormat(italic, QStringLiteral("Italic"));
    QApplication::processEvents();
    QTRY_COMPARE(readout->text(), QStringLiteral("Strong over Body + local formatting"));

    // Clearing takes the suffix off and leaves the paragraph style — and takes
    // the *character* style with it, which is the thing worth having a readout
    // for. `Story::clearCharFormat()` keeps an anchored object, a note mark and
    // an index entry and resets everything else in the run, `charStyle`
    // included, so this is "Strip the text back to Normal" as the Format menu's
    // own hint says and as the panel's button now says too.
    //
    // That is the guide's definition: Clear Formatting "reverts the text to
    // Normal style", Reapply Style to "its current name style" (X5 p. 138).
    // `TextStyles.h` used to say it "leaves the styles alone"; JAN-975 kept the
    // behaviour and corrected the header, so this case now holds both to it.
    text->clearFormatting();
    QApplication::processEvents();
    QTRY_COMPARE(readout->text(), QStringLiteral("Body"));
    const Text::Paragraph &cleared = w.publication()->story(storyId)->paragraphs.at(0);
    QCOMPARE(cleared.style, QStringLiteral("Body"));
    for (const Text::Run &run : cleared.runs) {
        QVERIFY(!run.format.charStyle);
        QVERIFY(!run.format.italic);
    }
}

void TextStylesPanelReachRow::applyToDecidesWhichOfTheCaretsTwoStyleSlotsApplyFills()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *scope = w.findChild<QComboBox *>(QStringLiteral("panel:text-styles:Apply To"));
    auto *filter = w.findChild<QComboBox *>(QStringLiteral("panel:text-styles:Filter"));
    auto *apply = w.findChild<QToolButton *>(QStringLiteral("panel:text-styles:Apply"));
    QVERIFY(scope);
    QVERIFY(filter);
    QVERIFY(apply);
    // §11.3's three values, and no fourth.
    QCOMPARE(scope->count(), 3);
    QCOMPARE(scope->itemData(0).toString(), QStringLiteral("both"));
    QCOMPARE(scope->itemData(1).toString(), QStringLiteral("paragraph"));
    QCOMPARE(scope->itemData(2).toString(), QStringLiteral("character"));

    const QString storyId = editedParagraph(&w, QStringLiteral("one two three"));
    const auto story = [&] { return w.publication()->story(storyId); };
    w.canvas()->textEditor()->selectAll();
    filter->setCurrentIndex(filter->findData(QStringLiteral("all")));
    QApplication::processEvents();

    // Apply To ▸ the paragraph, with a paragraph style: the paragraph slot.
    scope->setCurrentIndex(scope->findData(QStringLiteral("paragraph")));
    QVERIFY(pickStyle(&w, QStringLiteral("Heading 1")));
    QVERIFY(apply->isEnabled());
    apply->click();
    QApplication::processEvents();
    QCOMPARE(story()->paragraphs.at(0).style, QStringLiteral("Heading 1"));

    // The same scope with a *character* style selected cannot be honoured —
    // `charStyle` is the only slot a character style resolves through — so
    // Apply goes grey rather than becoming a click that does nothing. That is
    // the whole reason the scope is a control of its own: before this, the
    // scope was Filter's `currentData()` and the mismatch was unrepresentable.
    QVERIFY(pickStyle(&w, QStringLiteral("Strong")));
    QVERIFY(!apply->isEnabled());

    // Apply To ▸ the characters puts it in the run's slot and leaves the
    // paragraph's alone.
    scope->setCurrentIndex(scope->findData(QStringLiteral("character")));
    QVERIFY(apply->isEnabled());
    apply->click();
    QApplication::processEvents();
    QCOMPARE(*story()->paragraphs.at(0).formatAt(0).charStyle, QStringLiteral("Strong"));
    QCOMPARE(story()->paragraphs.at(0).style, QStringLiteral("Heading 1"));

    // Both means "this style and nothing over the top of it": the paragraph
    // slot takes the style and the run's character slot is emptied, so what is
    // on the page is what the list row showed. Without the second half, a
    // paragraph style applied over text carrying a character style is masked by
    // it and the panel appears to have done nothing.
    const int undosBefore = w.undoStack()->count();
    scope->setCurrentIndex(scope->findData(QStringLiteral("both")));
    QVERIFY(pickStyle(&w, QStringLiteral("Body")));
    apply->click();
    QApplication::processEvents();
    QCOMPARE(story()->paragraphs.at(0).style, QStringLiteral("Body"));
    QVERIFY(story()->paragraphs.at(0).formatAt(0).charStyle.value_or(QString()).isEmpty());
    // And it is one undo entry, not two. `UndoStack::begin()` counts its
    // nesting, which is what lets the panel compose the two edits a person took
    // as one press.
    QCOMPARE(w.undoStack()->count(), undosBefore + 1);
}

void TextStylesPanelReachRow::theFilterShowsAllFourOfItsValuesAndInUseMeansInUse()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *filter = w.findChild<QComboBox *>(QStringLiteral("panel:text-styles:Filter"));
    auto *list = w.findChild<QListWidget *>(QStringLiteral("panel:text-styles:Styles"));
    QVERIFY(filter);
    QVERIFY(list);
    // §11.3's "All, Paragraph, Character, In Use" — four, where this drop held
    // the two kinds and nothing else, because Apply read its value as the scope
    // it wrote at and All is not a scope.
    QCOMPARE(filter->count(), 4);

    const QString storyId = editedParagraph(&w, QStringLiteral("one two three"));

    const auto names = [&] {
        QStringList out;
        for (int i = 0; i < list->count(); ++i)
            out << list->item(i)->text();
        return out;
    };

    filter->setCurrentIndex(filter->findData(QStringLiteral("paragraph")));
    QApplication::processEvents();
    const QStringList paragraphs = names();
    QVERIFY(paragraphs.contains(QStringLiteral("Body")));
    QVERIFY(!paragraphs.contains(QStringLiteral("Strong")));

    filter->setCurrentIndex(filter->findData(QStringLiteral("character")));
    QApplication::processEvents();
    const QStringList characters = names();
    QVERIFY(characters.contains(QStringLiteral("Strong")));
    QVERIFY(!characters.contains(QStringLiteral("Body")));

    filter->setCurrentIndex(filter->findData(QStringLiteral("all")));
    QApplication::processEvents();
    const QStringList all = names();
    QVERIFY(all.contains(QStringLiteral("Body")));
    QVERIFY(all.contains(QStringLiteral("Strong")));
    QCOMPARE(all.size(), paragraphs.size() + characters.size());

    // In Use is the one of the four that reads the document rather than the
    // sheet: the styles a paragraph or a run actually names, which on a
    // publication nobody has styled yet is the base style alone.
    w.canvas()->textEditor()->selectAll();
    w.canvas()->textEditor()->setParagraphStyle(QStringLiteral("Heading 2"));
    QApplication::processEvents();
    filter->setCurrentIndex(filter->findData(QStringLiteral("in-use")));
    QApplication::processEvents();
    QVERIFY(names().contains(QStringLiteral("Heading 2")));
    QVERIFY(!names().contains(QStringLiteral("Heading 3")));

    // A character style on a run counts too, which is the half a sweep of the
    // paragraphs alone would miss.
    w.canvas()->textEditor()->setCharacterStyle(QStringLiteral("Emphasis"));
    QApplication::processEvents();
    QTRY_VERIFY(names().contains(QStringLiteral("Emphasis")));
    QCOMPARE(w.publication()->story(storyId)->paragraphs.at(0).style,
             QStringLiteral("Heading 2"));
}

void TextStylesPanelReachRow::clearFormattingAndReapplyStyleCallWhatTheFormatMenuCalls()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *clear = w.findChild<QToolButton *>(QStringLiteral("panel:text-styles:Clear Formatting"));
    auto *reapply = w.findChild<QToolButton *>(QStringLiteral("panel:text-styles:Reapply Style"));
    QVERIFY(clear);
    QVERIFY(reapply);
    // Both are about a run of text, so both wait for a caret — and both stay
    // reachable from Format ▸ Clear Formatting and Format ▸ Reapply Style,
    // which is where they have always been. The panel calls the same two
    // methods rather than copying them.
    QVERIFY(!clear->isEnabled());
    QVERIFY(!reapply->isEnabled());

    const QString storyId = editedParagraph(&w, QStringLiteral("one two three"));
    const auto story = [&] { return w.publication()->story(storyId); };
    TextEditor *text = w.canvas()->textEditor();
    text->selectAll();
    QTRY_VERIFY(clear->isEnabled());
    QVERIFY(reapply->isEnabled());

    text->setParagraphStyle(QStringLiteral("Body"));
    Text::CharFormat bold;
    bold.bold = true;
    text->applyCharFormat(bold, QStringLiteral("Bold"));
    QApplication::processEvents();
    QVERIFY(story()->paragraphs.at(0).formatAt(0).bold.value_or(false));

    // Clear Formatting drops the override and keeps the style.
    clear->click();
    QApplication::processEvents();
    QVERIFY(story()->paragraphs.at(0).formatAt(0).isEmpty());
    QCOMPARE(story()->paragraphs.at(0).style, QStringLiteral("Body"));

    // Reapply Style is the other one of the pair, and the difference between
    // them is the point: it puts the paragraph's *own* style back over the
    // whole selection rather than only emptying the overrides. Here the second
    // paragraph has drifted onto Heading 1 and the first has not.
    {
        Text::Story edited = *story();
        edited.paragraphs.append(Text::Paragraph());
        edited.paragraphs.last().text = QStringLiteral("drifted");
        edited.paragraphs.last().style = QStringLiteral("Heading 1");
        edited.paragraphs.last().normalise();
        w.publication()->setStory(edited);
        QApplication::processEvents();
    }
    text->setSelection(Text::Range(Text::Caret{0, 0}, Text::Caret{1, 7}));
    reapply->click();
    QApplication::processEvents();
    QCOMPARE(story()->paragraphs.at(0).style, QStringLiteral("Body"));
    QCOMPARE(story()->paragraphs.at(1).style, QStringLiteral("Body"));
}

void TextStylesPanelReachRow::modifyStyleRenamesAStyleAndTheTextUsingItFollows()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *modify = w.findChild<QToolButton *>(QStringLiteral("panel:text-styles:Modify Style"));
    QVERIFY(modify);

    const QString storyId = editedParagraph(&w, QStringLiteral("one two three"));
    w.canvas()->textEditor()->selectAll();
    w.canvas()->textEditor()->setParagraphStyle(QStringLiteral("Heading 1"));
    QApplication::processEvents();
    QVERIFY(pickStyle(&w, QStringLiteral("Heading 1")));
    QTRY_VERIFY(modify->isEnabled());

    // That it reaches the Modify Style window and not merely *a* window: the
    // three fields are the three things about a style that cannot be taken from
    // a selection at all, which is what distinguishes this from Update from
    // Selection next to it.
    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        auto *dialog = w.findChild<QDialog *>(QStringLiteral("dialog:modify-text-style"));
        QVERIFY(dialog);
        auto *name = dialog->findChild<QLineEdit *>(QStringLiteral("style:name"));
        auto *basedOn = dialog->findChild<QComboBox *>(QStringLiteral("style:based-on"));
        QVERIFY(name);
        QVERIFY(basedOn);
        QVERIFY(dialog->findChild<QComboBox *>(QStringLiteral("style:next")));
        QVERIFY(dialog->findChild<QComboBox *>(QStringLiteral("style:list")));
        QCOMPARE(name->text(), QStringLiteral("Heading 1"));
        // A style may not be based on itself or on anything already derived
        // from it: `setStyle()` refuses the cycle, so the drop does not offer
        // the value rather than offering one that will be rejected.
        QCOMPARE(basedOn->findData(QStringLiteral("Heading 1")), -1);
        name->setText(QStringLiteral("Chapter Title"));
        basedOn->setCurrentIndex(basedOn->findData(QStringLiteral("Body")));
        opened = true;
        dialog->accept();
    });
    modify->click();
    QTRY_VERIFY(opened);

    // The rename reached the sheet — `StyleSheet::rename()` had no caller
    // anywhere in the application before this.
    const Text::StyleSheet &sheet = w.publication()->textStyles();
    QVERIFY(sheet.contains(QStringLiteral("Chapter Title")));
    QVERIFY(!sheet.contains(QStringLiteral("Heading 1")));
    QCOMPARE(sheet.style(QStringLiteral("Chapter Title"))->basedOn, QStringLiteral("Body"));

    // And it reached the *text*, which `rename()` cannot do on its own: it
    // follows the based-on and next-style references inside the sheet, and a
    // paragraph's style lives in the story. Without that half the paragraph
    // would still say "Heading 1", resolve against nothing, and look exactly
    // as though the style had been deleted.
    QCOMPARE(w.publication()->story(storyId)->paragraphs.at(0).style,
             QStringLiteral("Chapter Title"));

    // One undo entry, and it puts both halves back.
    w.undoStack()->undo();
    QApplication::processEvents();
    QVERIFY(w.publication()->textStyles().contains(QStringLiteral("Heading 1")));
    QCOMPARE(w.publication()->story(storyId)->paragraphs.at(0).style,
             QStringLiteral("Heading 1"));
}

void TextStylesPanelReachRow::deletingAStyleFromThePanelCanBeTakenBack()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *remove = w.findChild<QToolButton *>(QStringLiteral("panel:text-styles:Delete Style"));
    QVERIFY(remove);

    const QString storyId = editedParagraph(&w, QStringLiteral("one two three"));
    w.canvas()->textEditor()->selectAll();
    QVERIFY(w.canvas()->textEditor()->defineStyleFromSelection(QStringLiteral("Deck"),
                                                               Text::StyleKind::Paragraph));
    QApplication::processEvents();
    QVERIFY(pickStyle(&w, QStringLiteral("Deck")));
    QTRY_VERIFY(remove->isEnabled());

    // A shipped style cannot be deleted, and the button says so by being
    // insensitive rather than by a message box after the click. Its enablement
    // follows the *selection* now: before JAN-823 it was recomputed only when
    // the document changed, so picking a built-in left it sensitive.
    QVERIFY(pickStyle(&w, QStringLiteral("Body")));
    QVERIFY(!remove->isEnabled());

    QVERIFY(pickStyle(&w, QStringLiteral("Deck")));
    remove->click();
    QApplication::processEvents();
    QVERIFY(!w.publication()->textStyles().contains(QStringLiteral("Deck")));

    // And it can be taken back. This path wrote the sheet without bracketing
    // it, so the one edit in the panel that destroys something was the one edit
    // undo could not reach.
    w.undoStack()->undo();
    QApplication::processEvents();
    QVERIFY(w.publication()->textStyles().contains(QStringLiteral("Deck")));
    QCOMPARE(w.publication()->story(storyId)->paragraphs.at(0).style, QStringLiteral("Deck"));
}

void TextStylesPanelReachRow::theTextStylePaletteDrawsTheBasedOnChainFromBothItsRoutes()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *button =
        w.findChild<QToolButton *>(QStringLiteral("panel:text-styles:Text Style Palette"));
    QVERIFY(button);
    // The sheet is a property of the publication, so this one does not wait for
    // a caret — exactly as Format ▸ Text Style Palette… does not.
    QVERIFY(button->isEnabled());

    // §14.19's two routes open the same window. The menu item used to show the
    // Text Styles panel instead, which left the panel's own button with nothing
    // to open but the panel it is in.
    QAction *menuRoute = w.action(QStringLiteral("format.text-style-palette"));
    QVERIFY(menuRoute);
    QVERIFY(menuRoute->isEnabled());

    const auto inspect = [&w](bool *opened) {
        auto *dialog = w.findChild<QDialog *>(QStringLiteral("dialog:text-style-palette"));
        QVERIFY(dialog);
        auto *tree = dialog->findChild<QTreeWidget *>(QStringLiteral("palette:styles"));
        QVERIFY(tree);
        // Both kinds, as the tree they actually form. The panel's list is flat
        // and shows one kind at a time; the chain is the one mechanism that
        // makes an edit reach a family of styles and nothing drew it before.
        QCOMPARE(tree->topLevelItemCount(), 2);
        QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Paragraph styles"));
        QCOMPARE(tree->topLevelItem(1)->text(0), QStringLiteral("Character styles"));
        QVERIFY(tree->topLevelItem(0)->childCount() > 0);
        QVERIFY(tree->topLevelItem(1)->childCount() > 0);
        // Normal is the root of every paragraph chain, and the styles based on
        // it hang under it rather than beside it.
        QTreeWidgetItem *normal = tree->topLevelItem(0)->child(0);
        QCOMPARE(normal->text(0), QStringLiteral("Normal"));
        QVERIFY(normal->childCount() > 0);
        QVERIFY(dialog->findChild<QPushButton *>(QStringLiteral("palette:modify")));
        QVERIFY(dialog->findChild<QPushButton *>(QStringLiteral("palette:delete")));
        *opened = true;
        dialog->reject();
    };

    bool fromPanel = false;
    QTimer::singleShot(0, &w, [&] { inspect(&fromPanel); });
    button->click();
    QTRY_VERIFY(fromPanel);

    bool fromMenu = false;
    QTimer::singleShot(0, &w, [&] { inspect(&fromMenu); });
    menuRoute->trigger();
    QTRY_VERIFY(fromMenu);
}



// placeholder text, find and replace, the format painter
class TextToolRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void placeholderTextFillsTheFrame();
    void findAndReplaceWalksThePublication();
    void theFormatPainterCarriesTextAndObjectFormatting();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(TextToolRow, "text/TextToolRow", 740, 3);

void TextToolRow::placeholderTextFillsTheFrame()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 400));
    const QString storyId = w.publication()->object(frame)->storyId;
    w.canvas()->setSelection({frame});
    QApplication::processEvents();

    QAction *fill = w.action(QStringLiteral("insert.placeholder-text"));
    QVERIFY(fill);
    QVERIFY(fill->isEnabled());
    QCOMPARE(fill->shortcut(), QKeySequence(Qt::Key_F5));
    fill->trigger();
    QApplication::processEvents();

    const Text::Story *story = w.publication()->story(storyId);
    QVERIFY(story);
    QVERIFY(story->plainText().startsWith(QStringLiteral("Lorem ipsum"))
            || story->plainText().contains(QStringLiteral("dolor")));
    QVERIFY(story->paragraphCount() > 1);
    // It is one undo entry, and undoing it empties the frame again.
    w.undoStack()->undo();
    QVERIFY(w.publication()->story(storyId)->isEmpty());
}

void TextToolRow::findAndReplaceWalksThePublication()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Two stories on two pages, both with the word in them.
    const QString first = w.publication()->addTextFrame(QRectF(40, 40, 300, 100));
    {
        Text::Story story = *w.publication()->storyForFrame(first);
        story.insert(story.begin(), QStringLiteral("the red door"));
        w.publication()->setStory(story);
    }
    w.publication()->addPage();
    w.publication()->setCurrentPageIndex(1);
    const QString second = w.publication()->addTextFrame(QRectF(40, 40, 300, 100));
    {
        Text::Story story = *w.publication()->storyForFrame(second);
        story.insert(story.begin(), QStringLiteral("a red hat and a red coat"));
        w.publication()->setStory(story);
    }
    // storyIdForFrame() and not object()->storyId: the first frame is on the
    // page we have left, and Publication::object() only looks at the page the
    // canvas is on.
    const QString firstStory = w.publication()->storyIdForFrame(first);
    const QString secondStory = w.publication()->storyIdForFrame(second);
    QVERIFY(!firstStory.isEmpty());
    QVERIFY(!secondStory.isEmpty());

    // Replace All, across the publication rather than within one story.
    Text::Find::Options options;
    options.what = QStringLiteral("red");
    int replaced = 0;
    w.undoStack()->begin();
    for (const QString &id : w.publication()->storyIds()) {
        Text::Story story = *w.publication()->story(id);
        const int here = Text::Find::replaceAll(story, options, QStringLiteral("blue"));
        if (here == 0)
            continue;
        w.publication()->setStory(story);
        replaced += here;
    }
    w.undoStack()->commit(QStringLiteral("Replace All"));
    QCOMPARE(replaced, 3);
    QCOMPARE(w.publication()->story(firstStory)->plainText(),
             QStringLiteral("the blue door"));
    QCOMPARE(w.publication()->story(secondStory)->plainText(),
             QStringLiteral("a blue hat and a blue coat"));

    // And it is one undo entry for the lot.
    w.undoStack()->undo();
    QCOMPARE(w.publication()->story(firstStory)->plainText(), QStringLiteral("the red door"));
    QCOMPARE(w.publication()->story(secondStory)->plainText(),
             QStringLiteral("a red hat and a red coat"));

    // The dialog is reachable and has the controls the search needs.
    QAction *find = w.action(QStringLiteral("edit.find-and-replace"));
    QVERIFY(find);
    QVERIFY(find->isEnabled());
    QCOMPARE(find->shortcut(), QKeySequence(QStringLiteral("Ctrl+H")));
}

void TextToolRow::theFormatPainterCarriesTextAndObjectFormatting()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QString source = w.publication()->addTextFrame(QRectF(40, 40, 200, 100));
    const QString target = w.publication()->addTextFrame(QRectF(300, 40, 200, 100));
    for (const QString &id : {source, target}) {
        Text::Story story = *w.publication()->storyForFrame(id);
        story.insert(story.begin(), QStringLiteral("some words here"));
        w.publication()->setStory(story);
    }
    // Dress the source up: a fill on the frame and bold on the text.
    {
        PageObject frame = *w.publication()->object(source);
        frame.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#ffdd00")));
        w.publication()->updateObject(frame);
        Text::Story story = *w.publication()->storyForFrame(source);
        Text::CharFormat bold;
        bold.bold = true;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), bold);
        Text::ParaFormat centred;
        centred.align = Text::Align::Centre;
        story.applyParaFormat(Text::Range(story.begin(), story.end()), centred);
        w.publication()->setStory(story);
    }

    w.canvas()->setSelection({source});
    w.canvas()->beginTextEdit(source);
    w.canvas()->textEditor()->selectAll();
    QAction *painter = w.action(QStringLiteral("format.format-painter"));
    QVERIFY(painter);
    QVERIFY(painter->isEnabled());
    QCOMPARE(painter->shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+F")));
    painter->trigger();
    QVERIFY(w.isFormatPainterArmed());

    // Click the other frame: both halves of the formatting go on, which is
    // X9's new feature and the whole point of the tool.
    w.canvas()->endTextEdit();
    chooseTool(&w, QStringLiteral("pointer"));
    const QRectF box = w.publication()->object(target)->box;
    const QPoint at = w.canvas()->toViewport(box.center()).toPoint();
    QTest::mousePress(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
    QTest::mouseRelease(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
    QApplication::processEvents();

    QCOMPARE(w.publication()->object(target)->fill.colour().rgbApproximation(),
             QColor(QStringLiteral("#ffdd00")));
    const Text::Story *painted = w.publication()->storyForFrame(target);
    QVERIFY(painted->paragraphs.at(0).formatAt(0).bold.value_or(false));
    QCOMPARE(*painted->paragraphs.at(0).format.align, Text::Align::Centre);
    // It stays armed until it is put away (`X9` p. 66).
    QVERIFY(w.isFormatPainterArmed());
    painter->trigger();
    QVERIFY(!w.isFormatPainterArmed());
}

// the wrap, and a frame that has more text than room
class TextWrapRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void textWrapPushesTextAroundAnObject();
    void aFrameSaysWhenItsTextOverflows();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(TextWrapRow, "text/TextWrapRow", 750, 2);

void TextWrapRow::textWrapPushesTextAroundAnObject()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 460));
    const QString storyId = w.publication()->object(frame)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(2, 4, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        w.publication()->setStory(story);
    }
    const int before = w.publication()->layoutFor(storyId).lineCount;
    QVERIFY(!w.publication()->layoutFor(storyId).overflows);

    // A picture over the top right of the frame, with a square wrap.
    PageObject picture;
    picture.type = ObjectType::Rectangle;
    picture.box = QRectF(200, 40, 140, 90);
    picture.fill = Ink::Fill::solidRgb(QColor(Qt::lightGray));
    picture.wrap.mode = Text::WrapMode::Square;
    picture.wrap.insetLeft = 6;
    const QString pictureId = w.publication()->addObject(picture);
    QApplication::processEvents();

    const Text::Result &wrapped = w.publication()->layoutFor(storyId);
    QVERIFY2(wrapped.lineCount > before, "the same words should need more lines");
    for (const Text::Line &line : wrapped.frames.at(0).lines) {
        if (line.top >= 130)
            continue;
        QVERIFY2(line.x + line.width <= 194.01,
                 qPrintable(QStringLiteral("a line at %1 reaches %2")
                                .arg(line.top)
                                .arg(line.x + line.width)));
    }

    // The wrap outline is a separate, editable thing from the object's shape.
    w.canvas()->setSelection({pictureId});
    QAction *edit = w.action(QStringLiteral("text.edit-wrap-outline"));
    QVERIFY(edit);
    QVERIFY(edit->isEnabled());
    edit->trigger();
    QApplication::processEvents();
    QCOMPARE(w.canvas()->editingWrapOutline(), pictureId);
    const QPainterPath outline = w.publication()->object(pictureId)->wrap.outline;
    QVERIFY(!outline.isEmpty());
    // Four nodes for a rectangle, in the object's own coordinates — so the
    // outline moves and sizes with the object rather than being redrawn.
    QCOMPARE(outline.toSubpathPolygons().first().size(), 5); // closed
    QVERIFY(outline.boundingRect().topLeft() == QPointF(0, 0));
}

void TextWrapRow::aFrameSaysWhenItsTextOverflows()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Big enough that shrinking the text can fit it, small enough that it
    // does not fit at its own size: both halves of the behaviour need to be
    // reachable for the test to say anything.
    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 240, 90));
    const QString storyId = w.publication()->object(frame)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(1, 4, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        w.publication()->setStory(story);
    }
    QVERIFY(w.publication()->storyOverflows(storyId));

    // Shrink on overflow brings it back inside, and the scale it settled on is
    // stored — so a reopened publication looks the same without re-deriving it.
    {
        Text::Story story = *w.publication()->story(storyId);
        story.autofit = Text::Autofit::ShrinkOnOverflow;
        w.publication()->setStory(story);
    }
    QVERIFY(w.publication()->applyAutofit(storyId));
    QVERIFY(w.publication()->story(storyId)->fitScale < 100.0);
    QVERIFY(!w.publication()->storyOverflows(storyId));

    // Auto-frame instead: frames and pages appear as the text needs them and
    // go away again when it does not (X9's auto-flowing frames).
    {
        Text::Story story = *w.publication()->story(storyId);
        story.autofit = Text::Autofit::AutoFrame;
        story.fitScale = 100.0;
        w.publication()->setStory(story);
    }
    w.publication()->reflowAutoFrames(storyId);
    QVERIFY(w.publication()->story(storyId)->frames.size() > 1);
    QVERIFY(!w.publication()->storyOverflows(storyId));

    const int grown = w.publication()->story(storyId)->frames.size();
    {
        Text::Story story = *w.publication()->story(storyId);
        story.paragraphs.clear();
        Text::Paragraph one;
        one.text = QStringLiteral("short");
        one.normalise();
        story.paragraphs.append(one);
        w.publication()->setStory(story);
    }
    w.publication()->reflowAutoFrames(storyId);
    QVERIFY2(w.publication()->story(storyId)->frames.size() < grown,
             "the frames the shorter text does not need should have gone away");
}

// §9.11: artistic text
class ArtisticTextRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void artisticTextScalesItsTypeWithItsBox();
    void artisticTextTakesAFillTransparencyAndEffects();
    void artisticTextIsClickedOnItsLettersNotItsBox();
    void aSideHandleScalesTheBoxWithTheType();
    void jansCoverReopensAsSeparatelySelectableObjects();
    void theTextEffectsGoOnInOneClickAndComeOffWithNone();
    void theCurveSliderBendsTheTextBothWaysOneUndoPerDrag();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ArtisticTextRow, "text/ArtisticTextRow", 760, 7);

void ArtisticTextRow::theCurveSliderBendsTheTextBothWaysOneUndoPerDrag()
{
    // JAN-1081: §9.9's Curve. The arrow on the field drops down a slider;
    // dragging it bends the text up and then down, each drag one undo step,
    // and the type keeps its size all the way.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    const QString id = p->addTextFrame(QRectF(80, 200, 320, 90), ObjectType::ArtisticText);
    const QString storyId = p->object(id)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), QStringLiteral("CURVE ME"));
        Text::CharFormat format;
        format.size = 40.0;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        p->setStory(story);
    }
    p->hugArtisticText(storyId);
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    const QRectF flat = p->object(id)->box;

    auto *field = w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Curve"));
    QVERIFY(field);
    QVERIFY(field->isVisible() && field->isEnabled());
    QCOMPARE(field->value(), 0.0);
    QCOMPARE(field->minimum(), -100.0);
    QCOMPARE(field->maximum(), 100.0);
    auto *line = field->findChild<QLineEdit *>();
    QVERIFY(line);
    QCOMPARE(line->actions().size(), 1);
    line->actions().first()->trigger();
    QApplication::processEvents();
    auto *slider = field->findChild<QSlider *>(QStringLiteral("context:Curve slider"));
    QVERIFY(slider);
    QTRY_VERIFY(slider->isVisible());

    // A drag is a press, a run of moves and a release.
    const auto drag = [&](const QList<int> &steps) {
        slider->setSliderDown(true);
        for (int v : steps) {
            slider->setValue(v);
            QApplication::processEvents();
        }
        slider->setSliderDown(false);
        QApplication::processEvents();
    };

    w.undoStack()->clear();
    drag({5, 15, 30, 45, 60});
    const Doc::PageObject *o = p->object(id);
    QCOMPARE(o->path.kind, Text::PathKind::Arc);
    QCOMPARE(o->path.curve, 60);
    QCOMPARE(field->value(), 60.0);
    QCOMPARE(w.undoStack()->count(), 1);
    const QRectF up = o->box;
    QVERIFY(up.height() > flat.height() * 1.5);
    QVERIFY(qAbs(up.center().x() - flat.center().x()) < 0.5);
    for (const Text::PlacedGlyph &glyph : p->pathTextLayout(*o).glyphs)
        QCOMPARE(glyph.format.size, 40.0);
    // Up: the middle letters are higher than the ends.
    {
        const Text::PathLayout laid = p->pathTextLayout(*o);
        QVERIFY(laid.glyphs.at(4).position.y() < laid.glyphs.first().position.y());
    }

    // Back through straight and down, all the way round: another one step.
    drag({40, 10, 0, -20, -60, -100});
    o = p->object(id);
    QCOMPARE(o->path.curve, -100);
    QCOMPARE(w.undoStack()->count(), 2);
    {
        const Text::PathLayout laid = p->pathTextLayout(*o);
        QVERIFY(laid.glyphs.at(4).position.y() > laid.glyphs.first().position.y());
        QVERIFY(qAbs(laid.usedLength - laid.pathLength) < laid.pathLength * 0.005);
    }
    // The bar it is on is still §9.9's, with the bend in its field.
    QCOMPARE(w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Curve")), field);

    // Undo is the drag back to the arch, in one.
    w.undoStack()->undo();
    QApplication::processEvents();
    QCOMPARE(p->object(id)->path.curve, 60);

    // Typed, 0 takes the bend off and the text is a straight line again, its
    // box back to the text's own.
    if (QWidget *popup = slider->parentWidget())
        popup->hide();
    field->setValue(0);
    QApplication::processEvents();
    o = p->object(id);
    QCOMPARE(o->path.kind, Text::PathKind::None);
    QVERIFY(qAbs(o->box.width() - flat.width()) < 0.5);
    QVERIFY(qAbs(o->box.height() - flat.height()) < 0.5);
    // Reselected, a bent text comes up with its bend on the field.
    field->setValue(-35);
    w.canvas()->setSelection({});
    QApplication::processEvents();
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    field = w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Curve"));
    QVERIFY(field && field->isVisible());
    QCOMPARE(field->value(), -35.0);
}

void ArtisticTextRow::theTextEffectsGoOnInOneClickAndComeOffWithNone()
{
    // JAN-1080: §9.9's Text Effects, picked off the bar the way a person picks
    // them. Each look lands as filter effects in the text's own colour, is one
    // undo step, shows as the bar's current look, and survives a save; None
    // takes it off.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    const QString id = p->addTextFrame(QRectF(80, 80, 320, 90), ObjectType::ArtisticText);
    const QString storyId = p->object(id)->storyId;
    const Ink::Colour red = Ink::Colour::cmykPercent(0, 90, 90, 0);
    {
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), QStringLiteral("LOOK"));
        Text::CharFormat format;
        format.size = 54.0;
        format.colour = red;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        p->setStory(story);
    }
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    // The bar is rebuilt after every pick, so the button and its menu are
    // found afresh each time.
    const auto menu = [&w]() -> QMenu * {
        auto *b = w.findChild<QToolButton *>(QStringLiteral("context:Text Effects"));
        return b && b->isVisible() && b->isEnabled() ? b->menu() : nullptr;
    };
    const auto ticked = [&]() {
        QMenu *m = menu();
        if (m)
            for (QAction *a : m->actions())
                if (a->isChecked())
                    return a->data().toInt();
        return -1;
    };
    const auto pick = [&](Doc::TextEffect look) {
        QMenu *m = menu();
        QVERIFY2(m, qPrintable(Doc::textEffectName(look)));
        QAction *want = nullptr;
        for (QAction *a : m->actions())
            if (a->data().toInt() == int(look))
                want = a;
        QVERIFY2(want, qPrintable(Doc::textEffectName(look)));
        want->trigger();
        QApplication::processEvents();
        QApplication::processEvents();
    };
    QVERIFY(menu());
    QCOMPARE(ticked(), int(Doc::TextEffect::None));

    for (Doc::TextEffect look : Doc::allTextEffects()) {
        if (look == Doc::TextEffect::None)
            continue;
        w.undoStack()->clear();
        pick(look);
        const Doc::PageObject *o = p->object(id);
        QCOMPARE(Doc::textEffectOf(o->effects), look);
        QCOMPARE(w.undoStack()->count(), 1);
        // The rebuilt bar ticks the look the text has.
        QCOMPARE(ticked(), int(look));
    }

    // Hollow outlines in the text's own colour.
    pick(Doc::TextEffect::Hollow);
    const Doc::Effect *outline = p->object(id)->effects.effect(Doc::EffectKind::Outline);
    QVERIFY(outline);
    QVERIFY(outline->colour == red);

    // Adjusted in the effects stack, it is still Hollow; saved and reopened,
    // it is the same stack.
    Doc::PageObject edited = *p->object(id);
    edited.effects.effect(Doc::EffectKind::Outline)->size = 4;
    p->updateObject(edited);
    const QString file = m_dir.filePath(QStringLiteral("text-effects.pagc"));
    QString error;
    QVERIFY2(Doc::PagcFile::write(file, p, &error), qPrintable(error));
    Doc::Publication reopened;
    const Doc::PagcFile::ReadResult read = Doc::PagcFile::read(file, &reopened);
    QVERIFY2(read.ok, qPrintable(read.error));
    QVERIFY(reopened.object(id));
    QVERIFY(reopened.object(id)->effects == p->object(id)->effects);
    QCOMPARE(Doc::textEffectOf(reopened.object(id)->effects), Doc::TextEffect::Hollow);

    // None takes it off, and Undo puts it back.
    w.undoStack()->clear();
    pick(Doc::TextEffect::None);
    QVERIFY(p->object(id)->effects.twoD.isEmpty());
    w.undoStack()->undo();
    QApplication::processEvents();
    QCOMPARE(Doc::textEffectOf(p->object(id)->effects), Doc::TextEffect::Hollow);
}

void ArtisticTextRow::jansCoverReopensAsSeparatelySelectableObjects()
{
    // JAN-1045: Jan saved a cover — a 1322pt outline "6", a banner picture,
    // a second picture and a rectangle — and on reopening it behaved as one
    // lump. The file holds them as four objects; this opens a copy of it in
    // the real window and clicks each one with the Pointer. Each click must
    // select that object and nothing else.
    const QString fixture =
        QStringLiteral(PAGEDESIGNER_SOURCE_DIR "/app/tests/fixtures/jans-cover-6.pagc");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString copy = dir.filePath(QStringLiteral("cover.pagc"));
    QVERIFY(QFile::copy(fixture, copy));

    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.openFile(copy));
    QApplication::processEvents();

    Doc::Publication *p = w.publication();
    const QVector<PageObject> objs = p->objects();
    QCOMPARE(objs.size(), 4);
    const QString six = objs.at(0).id;
    const QString banner = objs.at(1).id;
    const QString second = objs.at(2).id;
    const QString rectangle = objs.at(3).id;

    // Everything but the 6's oversized box in view at once.
    w.canvas()->zoomToRect(QRectF(-60, 0, 1220, 841));
    QApplication::processEvents();

    // A point on the 6's ink that no object above it covers.
    const Text::FrameResult *laid = p->layoutFor(objs.at(0).storyId).frame(six);
    QVERIFY(laid && !laid->lines.isEmpty());
    const QPainterPath letters = Text::glyphOutline(laid->lines.first());
    QPointF onTheSix;
    for (double y = 60; y < 500 && onTheSix.isNull(); y += 4) {
        for (double x = 0; x < 590; x += 2) {
            if (letters.contains(QPointF(x, y))) {
                onTheSix = QPointF(x + 1, y);
                break;
            }
        }
    }
    QVERIFY(!onTheSix.isNull());

    const struct {
        QPointF at;
        QString id;
        const char *what;
    } clicks[] = {
        {onTheSix, six, "the 6"},
        {QPointF(625, 590), banner, "the banner, right of the second picture"},
        {QPointF(300, 590), second, "the second picture"},
        {QPointF(900, 600), rectangle, "the rectangle"},
    };
    for (const auto &c : clicks) {
        // A Pointer click on text hands over to the Text tool (JAN-1150), so
        // the Pointer is picked again for each one.
        w.setTool(QStringLiteral("pointer"));
        w.canvas()->setSelection({});
        const QPoint at = w.canvas()->toViewport(c.at).toPoint();
        QVERIFY2(w.canvas()->viewport()->rect().contains(at), c.what);
        QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        QApplication::processEvents();
        QVERIFY2(w.canvas()->selection() == QStringList{c.id},
                 qPrintable(QStringLiteral("clicking %1 selected [%2]")
                                .arg(QLatin1String(c.what),
                                     w.canvas()->selection().join(QLatin1Char(',')))));
    }
}

void ArtisticTextRow::artisticTextIsClickedOnItsLettersNotItsBox()
{
    // JAN-1031: in Jan's file a "6" sat in a box six times the page, and
    // every click anywhere on the page landed on it — selecting it with the
    // Pointer, editing it with either text tool. The letters are what is
    // clicked, not the box.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    Doc::Publication *p = w.publication();
    const QString id = p->addTextFrame(QRectF(40, 40, 520, 760), ObjectType::ArtisticText);
    const QString storyId = p->object(id)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), QStringLiteral("O"));
        Text::CharFormat format;
        format.size = 200.0;
        format.family = QStringLiteral("DejaVu Sans");
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        p->setStory(story);
    }
    QApplication::processEvents();

    const Text::FrameResult *laid = p->layoutFor(storyId).frame(id);
    QVERIFY(laid && !laid->lines.isEmpty());
    const QPainterPath letters = Text::glyphOutline(laid->lines.first());
    const QRectF ink = letters.boundingRect();
    QVERIFY(!ink.isEmpty());
    // On the O's stroke: walk in from its left edge until the ink starts.
    QPointF onTheLetter;
    for (double x = ink.left(); x < ink.center().x(); x += 1.0) {
        if (letters.contains(QPointF(x + 4, ink.center().y()))) {
            onTheLetter = QPointF(x + 4, ink.center().y());
            break;
        }
    }
    QVERIFY(!onTheLetter.isNull());
    // The O's hole is inside the tight box round it and is still not the O —
    // which is the case that matters for Jan's 1322pt outline "6".
    const QPointF inTheHole = ink.center();
    QVERIFY(!letters.contains(inTheHole));
    const QPointF emptyPaper(400, 600); // inside the box, nowhere near the O
    QVERIFY(p->object(id)->box.contains(emptyPaper));
    QVERIFY(!ink.adjusted(-10, -10, 10, 10).contains(emptyPaper));

    QVERIFY(p->hits(*p->object(id), onTheLetter));
    QVERIFY(!p->hits(*p->object(id), inTheHole));
    QVERIFY(!p->hits(*p->object(id), emptyPaper));

    // The Pointer: empty paper inside the box selects nothing.
    w.setTool(QStringLiteral("pointer"));
    w.canvas()->setSelection({});
    const QPoint paper = w.canvas()->toViewport(emptyPaper).toPoint();
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, paper);
    QApplication::processEvents();
    QVERIFY2(w.canvas()->selection().isEmpty(),
             "a click on empty paper inside an artistic text's box selected it");
    // ...and the letter itself still does.
    const QPoint six = w.canvas()->toViewport(onTheLetter).toPoint();
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, six);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->selection(), QStringList{id});

    // The Frame Text tool on the same empty paper draws a new frame rather
    // than putting a caret in the O.
    w.canvas()->setSelection({});
    w.setTool(QStringLiteral("frame-text"));
    const int before = p->objects().size();
    const QPoint to = w.canvas()->toViewport(emptyPaper + QPointF(120, 80)).toPoint();
    QTest::mousePress(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, paper);
    for (int step = 1; step <= 4; ++step)
        QTest::mouseMove(w.canvas()->viewport(), paper + (to - paper) * step / 4);
    QTest::mouseRelease(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, to);
    QApplication::processEvents();
    QCOMPARE(p->objects().size(), before + 1);
    QVERIFY(p->objects().last().id != id);
    QCOMPARE(p->objects().last().type, ObjectType::TextFrame);
}

void ArtisticTextRow::aSideHandleScalesTheBoxWithTheType()
{
    // JAN-1031's second half: dragging a side handle used to stretch the box
    // and leave the type alone, which is how a box drifts away from its
    // letters. The type and the box take one factor between them.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    Doc::Publication *p = w.publication();
    const QString id = p->addTextFrame(QRectF(60, 60, 200, 40), ObjectType::ArtisticText);
    const QString storyId = p->object(id)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), QStringLiteral("Headline"));
        Text::CharFormat format;
        format.size = 20.0;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        p->setStory(story);
    }
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    // Drag the bottom handle down to three times the height.
    const QRectF box = p->object(id)->box;
    const QPoint from = w.canvas()->toViewport(QPointF(box.center().x(), box.bottom())).toPoint();
    const QPoint to =
        w.canvas()->toViewport(QPointF(box.center().x(), box.top() + box.height() * 3)).toPoint();
    QTest::mousePress(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, from);
    for (int step = 1; step <= 4; ++step)
        QTest::mouseMove(w.canvas()->viewport(), from + (to - from) * step / 4);
    QTest::mouseRelease(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, to);
    QApplication::processEvents();

    const double size = *p->story(storyId)->paragraphs.at(0).formatAt(0).size;
    const double factor = size / 20.0;
    QVERIFY2(factor > 2.6 && factor < 3.4,
             qPrintable(QStringLiteral("a 20pt headline tripled came out at %1pt").arg(size)));
    const QRectF after = p->object(id)->box;
    QVERIFY2(qAbs(after.width() / box.width() - factor) < 0.05
                 && qAbs(after.height() / box.height() - factor) < 0.05,
             qPrintable(QStringLiteral("box %1 x %2 for type scaled %3 times")
                            .arg(after.width())
                            .arg(after.height())
                            .arg(factor)));
    QVERIFY(qAbs(after.left() - box.left()) < 0.5 && qAbs(after.top() - box.top()) < 0.5);
}

void ArtisticTextRow::artisticTextScalesItsTypeWithItsBox()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QString id = w.publication()->addTextFrame(QRectF(60, 60, 200, 40),
                                                     ObjectType::ArtisticText);
    const QString storyId = w.publication()->object(id)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), QStringLiteral("Headline"));
        Text::CharFormat format;
        format.size = 20.0;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        w.publication()->setStory(story);
    }
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    // Drag the bottom-right handle to double the box. Artistic text is
    // artwork: the type goes with it (parity B).
    const QRectF box = w.publication()->object(id)->box;
    const QPoint from = w.canvas()->toViewport(box.bottomRight()).toPoint();
    const QPoint to = w.canvas()->toViewport(box.topLeft() + QPointF(box.width() * 2,
                                                                     box.height() * 2))
                          .toPoint();
    QTest::mousePress(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, from);
    for (int step = 1; step <= 4; ++step)
        QTest::mouseMove(w.canvas()->viewport(), from + (to - from) * step / 4);
    QTest::mouseRelease(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, to);
    QApplication::processEvents();

    const double size =
        *w.publication()->story(storyId)->paragraphs.at(0).formatAt(0).size;
    QVERIFY2(size > 36.0 && size < 44.0,
             qPrintable(QStringLiteral("20pt doubled came out at %1pt").arg(size)));

    // And a frame's text does not: a text frame is a window, not artwork.
    const QString frameId = w.publication()->addTextFrame(QRectF(60, 300, 200, 40));
    const QString frameStory = w.publication()->object(frameId)->storyId;
    {
        Text::Story story = *w.publication()->story(frameStory);
        story.insert(story.begin(), QStringLiteral("Body"));
        Text::CharFormat format;
        format.size = 11.0;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        w.publication()->setStory(story);
    }
    w.canvas()->setSelection({frameId});
    QApplication::processEvents();
    const QRectF frameBox = w.publication()->object(frameId)->box;
    const QPoint grab = w.canvas()->toViewport(frameBox.bottomRight()).toPoint();
    const QPoint drop =
        w.canvas()
            ->toViewport(frameBox.topLeft() + QPointF(frameBox.width() * 2,
                                                      frameBox.height() * 2))
            .toPoint();
    QTest::mousePress(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, grab);
    QTest::mouseMove(w.canvas()->viewport(), drop);
    QTest::mouseRelease(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, drop);
    QApplication::processEvents();
    QCOMPARE(*w.publication()->story(frameStory)->paragraphs.at(0).formatAt(0).size, 11.0);
}

void ArtisticTextRow::artisticTextTakesAFillTransparencyAndEffects()
{
    // Parity E's artistic-text line: "scales as artwork; takes fills,
    // transparency and effects". `P3` landed the scaling and the fill and
    // `P6` landed transparency and effects for every object — so what this
    // line was still owed was the proof that artistic text is one of them,
    // driven through the window's own surfaces and read off the canvas.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    Doc::Publication *p = w.publication();
    const QString id = p->addTextFrame(QRectF(80, 80, 320, 90), ObjectType::ArtisticText);
    const QString storyId = p->object(id)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), QStringLiteral("SUMMER"));
        Text::CharFormat format;
        format.size = 54.0;
        format.family = QStringLiteral("DejaVu Sans");
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        p->setStory(story);
    }
    // A fill of its own, which is the half of the line `P3` landed: artistic
    // text is artwork, so the object's fill is what its glyphs are painted
    // with.
    Doc::PageObject art = *p->object(id);
    art.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#1430c8")));
    p->updateObject(art);
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    // How much strong blue ink is on the canvas. Transparency is a fraction
    // of the ink, so the count is the measurement that matters rather than any
    // one pixel.
    const auto bluePixels = [&w] {
        const QImage shot = w.canvas()->viewport()->grab().toImage();
        int count = 0;
        for (int y = 0; y < shot.height(); ++y)
            for (int x = 0; x < shot.width(); ++x) {
                const QColor c = shot.pixelColor(x, y);
                if (c.blue() > 150 && c.red() < 110 && c.green() < 110)
                    ++count;
            }
        return count;
    };
    const int opaque = bluePixels();
    QVERIFY2(opaque > 200, "artistic text did not draw with its own fill");

    // --- transparency, from the Transparency panel ------------------------
    const auto showPanel = [&w](const QString &name) {
        QWidget *panel = w.findChild<QWidget *>(QStringLiteral("panel:%1").arg(name));
        QVERIFY2(panel, qPrintable(name));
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
    };
    showPanel(QStringLiteral("transparency"));
    auto *gradient = w.findChild<QListWidget *>(QStringLiteral("panel:transparency:Gradient"));
    auto *endOpacity = w.findChild<QSlider *>(QStringLiteral("panel:transparency:Stops"));
    QVERIFY(gradient && endOpacity);
    // Opaque at one end and gone at the other, which is what a transparency
    // gradient is for. The panel reads End Opacity off the selection, so for
    // an object with no transparency yet it starts at 100 and there would be
    // nothing to see.
    endOpacity->setValue(0);
    gradient->setCurrentRow(0);
    Q_EMIT gradient->itemClicked(gradient->item(0));
    QApplication::processEvents();
    QCOMPARE(p->object(id)->transparency.type, Ink::FillType::Linear);
    // A gradient transparency fades the glyphs across the object, so there is
    // strictly less full-strength ink than there was — which is the thing a
    // renderer that ignored transparency on artistic text would fail.
    const int faded = bluePixels();
    QVERIFY2(faded < opaque * 9 / 10,
             qPrintable(QStringLiteral("transparency changed nothing: %1 then %2")
                            .arg(opaque)
                            .arg(faded)));

    // --- a filter effect, from Format ▸ Filter Effects --------------------
    w.undoStack()->clear();
    bool filled = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("filterEffectsDialog"));
        QVERIFY(dialog);
        auto *list = dialog->findChild<QListWidget *>(QStringLiteral("effectsList"));
        QVERIFY(list);
        for (int i = 0; i < list->count(); ++i) {
            if (list->item(i)->data(Qt::UserRole).toInt() != int(Doc::EffectKind::OuterGlow))
                continue;
            list->setCurrentRow(i);
            list->item(i)->setCheckState(Qt::Checked);
            filled = true;
        }
        QVERIFY(filled);
        dialog->accept();
    });
    w.action(QStringLiteral("format.filter-effects"))->trigger();
    QApplication::processEvents();
    QVERIFY2(filled, "Format ▸ Filter Effects did not open on artistic text");
    QVERIFY(p->object(id)->effects.effect(Doc::EffectKind::OuterGlow));
    QVERIFY(p->object(id)->effects.isActive());
    QCOMPARE(w.undoStack()->count(), 1);

    // Both survive a save and a reopen, because an effect on artistic text is
    // stored the way it is on every other object.
    const QString file = m_dir.filePath(QStringLiteral("artistic.pagc"));
    QString error;
    QVERIFY2(Doc::PagcFile::write(file, p, &error), qPrintable(error));
    Doc::Publication reopened;
    const Doc::PagcFile::ReadResult read = Doc::PagcFile::read(file, &reopened);
    QVERIFY2(read.ok, qPrintable(read.error));
    const Doc::PageObject *back = reopened.object(id);
    QVERIFY(back);
    QCOMPARE(back->type, ObjectType::ArtisticText);
    QCOMPARE(back->transparency.type, Ink::FillType::Linear);
    QVERIFY(back->effects.effect(Doc::EffectKind::OuterGlow));
    QCOMPARE(qRound(back->fill.colour().red() * 255), 0x14);
    QCOMPARE(qRound(back->fill.colour().green() * 255), 0x30);
    QCOMPARE(qRound(back->fill.colour().blue() * 255), 0xc8);
}

// §9.10: the Path Text bar
class PathTextRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aTextObjectOnAPathBringsUpThePathTextBar();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PathTextRow, "text/PathTextRow", 770, 1);

void PathTextRow::aTextObjectOnAPathBringsUpThePathTextBar()
{
    // JAN-626. §9.10's row is in the specification, and `wireContextControl`
    // has a branch for it — but nothing in `refreshContextToolbar` ever
    // resolved to `path-text`, so the row was built never and its six
    // controls had not been looked at once. The three path-text tools of its
    // intro are not on the Tools rail, which leaves the intro's other half as
    // the only thing that can bring it up: "a text object with a path
    // applied", a selection state like §9.20's QR code or §9.30's connector.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const auto barTitle = [&w] {
        const QToolBar *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
        return bar ? bar->windowTitle() : QString();
    };

    Doc::Publication *p = w.publication();
    const QString id = p->addTextFrame(QRectF(80, 80, 320, 90), ObjectType::ArtisticText);
    const QString storyId = p->object(id)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), QStringLiteral("ON A PATH"));
        p->setStory(story);
    }
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    // With no path on it, artistic text is §9.9's bar with §9.2 appended
    // (JAN-1034). Before JAN-626 a text object on a path took §9.2's as well,
    // which was the bug.
    QCOMPARE(barTitle(), QStringLiteral("Artistic Text"));

    // Text ▸ Path Text ▸ Top Circle, the route a person actually has to a
    // path, and the bar swaps as the path goes on.
    QAction *topCircle = w.action(QStringLiteral("text.path-text.top-circle"));
    QVERIFY(topCircle && topCircle->isEnabled());
    topCircle->trigger();
    QApplication::processEvents();
    QCOMPARE(p->object(id)->path.kind, Text::PathKind::TopCircle);
    QCOMPARE(barTitle(), QStringLiteral("Path Text"));

    // The census §9.10 could not have, read off the bar as it is built: all
    // six of the row's controls are there, and each is either wired or
    // honestly disabled. Path Fit and Path - None are the two the wiring
    // claims; the other four are inert and are JAN-633's.
    const QStringList wired{QStringLiteral("Path Fit"), QStringLiteral("Path - None")};
    const QStringList inert{QStringLiteral("Path Position"), QStringLiteral("Path Side"),
                            QStringLiteral("Flip Path"), QStringLiteral("Show Path")};
    for (const QString &label : wired + inert) {
        QWidget *control = w.findChild<QWidget *>(QStringLiteral("context:%1").arg(label));
        QVERIFY2(control, qPrintable(label));
        QCOMPARE(control->isEnabled(), wired.contains(label));
    }

    // Path Fit is one of the two, and it really does write X9's intelligent
    // text fitting onto the object.
    auto *fit = w.findChild<QComboBox *>(QStringLiteral("context:Path Fit"));
    QVERIFY(fit);
    const int stretch = fit->findData(int(Text::PathFit::StretchToPath));
    QVERIFY(stretch >= 0);
    fit->setCurrentIndex(stretch);
    Q_EMIT fit->activated(stretch);
    QApplication::processEvents();
    QCOMPARE(p->object(id)->path.fit, Text::PathFit::StretchToPath);

    // §8's rule still wins over the row: a caret in the text is a
    // sub-selection, so §9.12's bar replaces §9.10's while there is one.
    w.canvas()->beginTextEdit(id);
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Text — caret or range in text"));
    w.canvas()->endTextEdit();
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Path Text"));

    // And Path - None, clicked on §9.10's own bar, takes the path off and
    // keeps the text (`X5` p. 118) — which puts §9.2's bar back.
    auto *none = qobject_cast<QToolButton *>(
        w.findChild<QWidget *>(QStringLiteral("context:Path - None")));
    QVERIFY(none);
    none->click();
    QApplication::processEvents();
    QCOMPARE(p->object(id)->path.kind, Text::PathKind::None);
    QCOMPARE(p->story(storyId)->paragraphs.at(0).text, QStringLiteral("ON A PATH"));
    QCOMPARE(barTitle(), QStringLiteral("Artistic Text"));
}

// a hundred pages of story, saved and reopened
class LongStoryRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aHundredPageBookFlowsAndReopensIdentically();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(LongStoryRow, "text/LongStoryRow", 780, 1);

void LongStoryRow::aHundredPageBookFlowsAndReopensIdentically()
{
    // The phase's own "done when", in the running application: a hundred-page
    // book flowing through linked frames across spreads, hyphenated, saved,
    // reopened, and not one line in a different place.
    const QString file = m_dir.filePath(QStringLiteral("the-book.pagc"));
    QVector<QPair<int, double>> before; // (line start, baseline) in flow order
    int pages = 0;
    QString storyId;

    {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));

        // A facing-page publication, a frame inside the margins on page one,
        // and a manuscript poured into it.
        Doc::PageSetup setup = w.publication()->setup();
        setup.facingPages = true;
        w.publication()->setSetup(setup);

        const QRectF margins = w.publication()->setup().marginRect();
        const QString first = w.publication()->addTextFrame(margins);
        storyId = w.publication()->object(first)->storyId;
        {
            Text::Story story = *w.publication()->story(storyId);
            story = Text::Story::fromPlainText(storyId, Text::Placeholder::text(680, 5, 0));
            story.addFrame(first);
            for (Text::Paragraph &paragraph : story.paragraphs)
                paragraph.style = QStringLiteral("Body");
            Text::ParaFormat body;
            body.hyphenate = true;
            body.align = Text::Align::Justify;
            story.applyParaFormat(Text::Range(story.begin(), story.end()), body);
            w.publication()->setStory(story);
        }

        QElapsedTimer timer;
        timer.start();
        const int added = w.publication()->autoFlow(first, true);
        QVERIFY2(added > 90, qPrintable(QStringLiteral("AutoFlow only added %1 frames")
                                            .arg(added)));
        QVERIFY(!w.publication()->storyOverflows(storyId));
        QVERIFY2(timer.elapsed() < 60000,
                 qPrintable(QStringLiteral("AutoFlow took %1 ms").arg(timer.elapsed())));

        pages = w.publication()->pageCount();
        QVERIFY2(pages > 95, qPrintable(QStringLiteral("%1 pages").arg(pages)));
        // It crosses spreads: the frames are on left-hand and right-hand
        // pages alike.
        bool left = false;
        bool right = false;
        for (const QString &frameId : w.publication()->story(storyId)->frames) {
            const Doc::Publication::FrameSite site = w.publication()->frameSite(frameId);
            if (site.page < 0)
                continue;
            if (w.publication()->isRightHandPage(site.page))
                right = true;
            else
                left = true;
        }
        QVERIFY(left);
        QVERIFY(right);

        for (const Text::Line *line : w.publication()->layoutFor(storyId).allLines())
            before.append({line->start, line->baseline});
        QVERIFY2(before.size() > 4000, qPrintable(QStringLiteral("%1 lines")
                                                      .arg(before.size())));

        w.publication()->setFilePath(file);
        QVERIFY(w.save());
    }

    {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY2(w.openFile(file), qPrintable(w.hintText()));

        QCOMPARE(w.publication()->pageCount(), pages);
        const Text::Story *story = w.publication()->story(storyId);
        QVERIFY2(story, "the story should have come back under the same id");
        QVERIFY(!w.publication()->storyOverflows(storyId));

        const QVector<const Text::Line *> after =
            w.publication()->layoutFor(storyId).allLines();
        QCOMPARE(after.size(), before.size());
        for (int i = 0; i < after.size(); ++i) {
            QCOMPARE(after.at(i)->start, before.at(i).first);
            QCOMPARE(after.at(i)->baseline, before.at(i).second);
        }
    }
}

// §14.51 Translate Publication (JAN-1095)
class TranslatePublicationRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void translatePublicationOpensATranslatedCopy();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(TranslatePublicationRow, "text/TranslatePublicationRow", 785, 1);

void TranslatePublicationRow::translatePublicationOpensATranslatedCopy()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *original = w.publication();
    const QString frame = original->addTextFrame(QRectF(60, 60, 300, 100));
    Text::Story story = *original->storyForFrame(frame);
    story.insert(story.begin(), QStringLiteral("The house is small."));
    original->setStory(story);
    original->setModified(false);
    const QJsonObject before = original->toJson();

    QAction *translate = w.action(QStringLiteral("text.translate-publication"));
    QVERIFY(translate);
    QVERIFY(translate->isEnabled());
    QCOMPARE(translate->text(), QStringLiteral("Translate Publication…"));

    // The dialog: from the publication's own language, into German, and a
    // line saying what will happen. Cancel changes nothing.
    const auto answer = [&](bool go) {
        auto *dialog = qobject_cast<QDialog *>(
            QApplication::activeModalWidget());
        QVERIFY(dialog);
        QCOMPARE(dialog->objectName(), QStringLiteral("dialog:translate-publication"));
        auto *from = dialog->findChild<QComboBox *>(QStringLiteral("translate.from"));
        auto *into = dialog->findChild<QComboBox *>(QStringLiteral("translate.to"));
        QVERIFY(from && into);
        QCOMPARE(from->currentData().toString(), QStringLiteral("en"));
        into->setCurrentIndex(into->findData(QStringLiteral("de")));
        QCOMPARE(into->currentText(), QStringLiteral("German"));
        auto *about = dialog->findChild<QLabel *>(QStringLiteral("translate.about"));
        QVERIFY(about);
        QVERIFY2(about->text().startsWith(QStringLiteral("1 sentence will be translated")),
                 qPrintable(about->text()));
        QVERIFY(about->text().contains(QStringLiteral("this publication is not changed")));
        if (go)
            dialog->accept();
        else
            dialog->reject();
    };
    const QWidgetList tops = QApplication::topLevelWidgets();
    const QSet<QWidget *> windowsBefore(tops.cbegin(), tops.cend());
    QTimer::singleShot(0, &w, [&] { answer(false); });
    translate->trigger();
    QApplication::processEvents();
    QCOMPARE(original->toJson(), before);
    QVERIFY(!original->isModified());

    namespace Tr = Text::Translate;
    if (!Tr::isInstalled(*Tr::pair(QStringLiteral("en"), QStringLiteral("de"))))
        QSKIP("the English-German model is not downloaded; point "
              "PAGEDESIGNER_TRANSLATE_MODELS at a folder holding en-de/ to translate too");

    // Translate: a copy in a new window, in German, and the original as it was.
    QTimer::singleShot(0, &w, [&] { answer(true); });
    translate->trigger();
    QApplication::processEvents();
    QCOMPARE(original->toJson(), before);
    MainWindow *copyWindow = nullptr;
    for (QWidget *top : QApplication::topLevelWidgets())
        if (!windowsBefore.contains(top))
            if (auto *mw = qobject_cast<MainWindow *>(top))
                copyWindow = mw;
    QVERIFY2(copyWindow, "no window opened for the copy");
    QScopedPointer<MainWindow> closeCopy(copyWindow);
    Publication *copy = copyWindow->publication();
    QVERIFY(copy != original);
    QVERIFY2(copy->name().endsWith(QStringLiteral("(German)")), qPrintable(copy->name()));
    QVERIFY(copy->filePath().isEmpty());
    QCOMPARE(copy->storyForFrame(frame)->plainText(), QStringLiteral("Das Haus ist klein."));
    QCOMPARE(copy->storyForFrame(frame)->paragraphs.first().formatAt(0).language,
             std::optional<QString>(QStringLiteral("de_DE")));
}

#include "text.moc"
