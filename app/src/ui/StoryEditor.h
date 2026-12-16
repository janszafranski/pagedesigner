#pragma once

#include "TextEditor.h"

#include <QAbstractScrollArea>
#include <QPointer>
#include <QWidget>

class CanvasView;
class QComboBox;
class QLabel;
class QToolButton;

// UI spec §14.5, the Story Editor — PagePlus's WritePlus.
//
// **The one sentence the specification gives it** is *"the whole story as
// flowing text, independent of the frames showing it"*, and that clause is
// the entire design. A story split across five linked frames on four pages is
// one piece of writing; the frames are windows onto it (`X5` ch. 5). Editing
// it through the windows is right for typesetting and wrong for writing, and
// the forum register's long-form users say so in as many words.
//
// **What makes it cheap, and why there is no second text engine here.**
// `Text::layout()` is a pure function of (story, frame rectangles, options)
// that knows nothing about the publication. So "independent of the frames
// showing it" is not a different renderer or a different document — it is the
// *same* call with **one synthetic column** in place of the publication's
// chain. Same line breaking, same hyphenation, same styles, same fonts, same
// anchored objects, measured at the same fixed oversample. A galley and a page
// that disagreed about where a word broke would be two engines however the
// second one was written, and the register's complaint about the status quo is
// precisely that the existing Edit Story box is a different document.
//
// **Why it is not a `QPlainTextEdit`.** `TextDialogs::editStory()` was, and
// that is the row this window replaces. A plain-text box cannot show the story
// as *flowing text* — it has its own line breaking and no idea what a
// paragraph style is — and writing a change back through it
// `flatten()`s the runs of every paragraph a person touches, so correcting one
// word threw away the local character formatting of the paragraph around it.
// Lossy, and the opposite of what §14.5 asks for.
//
// **Round-tripping is not a step.** The galley edits the publication's own
// story through the same `TextEditor` the page uses, so there is nothing to
// write back on close: `Doc::Publication::setStory()` emits `changed()`, the
// canvas repaints, and the linked frames reflow — live, as the character is
// typed. Autofit and auto-flowing frames run inside the same undo entry,
// because `TextEditor::afterChange()` is what both surfaces go through.

/** The flowing-text view: one tall column, a caret in it, and the scrollbar.
 *
 *  A `TextEditorHost`, which is the whole of its relationship with the caret —
 *  it answers "what flow?" with its own galley and "where is the caret?" by
 *  scrolling, and every other thing a caret does is shared with the page. */
class StoryGalley : public QAbstractScrollArea, public TextEditorHost
{
    Q_OBJECT

public:
    explicit StoryGalley(QWidget *parent = nullptr);

    /** Show @a storyId of @a publication, with the caret at @a at. Edits go
     *  into @a undo as ordinary undo entries, merged with the page's: typing a
     *  word here and a word there is still one history. */
    void setStory(Doc::Publication *publication, Doc::UndoStack *undo, const QString &storyId,
                  const Text::Caret &at = {});
    void clearStory();
    QString storyId() const { return m_storyId; }
    Doc::Publication *publication() const override { return m_publication; }
    Doc::UndoStack *undoStack() const override { return m_undo; }
    TextEditor *textEditor() const { return m_text; }

    /** The zoom a galley opens at: **150%, not 100%**, for two reasons.
     *
     *  The first is what a story editor is for. WritePlus is where a chapter is
     *  read and rewritten, not where its setting is judged — the page is for that,
     *  and the galley's line breaks are its own anyway. 11pt body text at 100% on a
     *  screen is small for reading prose, and every word processor that has ever
     *  had a draft view has shown it larger than the page does.
     *
     *  The second is measured and is a fault, so it is written down rather than
     *  quietly designed around: **story text drawn at around 100% loses the spaces
     *  between long words** (JAN-703). Layout measures at sixteen device units to
     *  the point and divides back down, the rasteriser rounds each glyph's advance
     *  to a whole pixel, and over an eleven-letter word that accumulates to about
     *  the width of the space after it. It is a `Render::paintLine()` property, not
     *  this window's, and it is on the canvas at 100% too; this default keeps the
     *  Story Editor out of the band where it bites while JAN-703 fixes it. The
     *  100% entry in the zoom box still goes there, so the fault stays one click
     *  away and nothing here hides it. */
    static constexpr double defaultZoom = 1.5;

    /** The galley's zoom. 1.0 is the text at the size it is set in. */
    double zoom() const { return m_zoom; }
    void setZoom(double zoom);

    /** The height the laid-out story needs, in galley points — what the
     *  scrollbar is a window onto. */
    double contentHeight() const;
    const Text::Result &flow() const { return m_result; }

    // --- TextEditorHost ---------------------------------------------------
    const Text::Result *storyFlow(const QString &storyId) const override;
    QString storyFrameAt(const QString &storyId, const QPointF &point) const override;
    void revealStoryCaret(const QString &storyId, const Text::Caret &caret) override;
    void repaintStory() override;
    int storyPageStep() const override;

    /** The id the synthetic column carries in the flow. One name, because the
     *  caret asks `storyFrameAt()` for it and the tests assert on it. */
    static QString columnId();

Q_SIGNALS:
    /** The caret moved, the selection changed, or the story was edited — what
     *  the window's readout and its style box follow. */
    void changed();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    /** Flow the story into one column the width of the viewport. Called on
     *  every resize, every zoom and every change to the publication. */
    void relayout();
    void updateScrollBars();
    /** Galley point for a viewport point, and back. The only two places the
     *  zoom and the scroll offset are applied. */
    QPointF toGalley(const QPointF &viewportPoint) const;
    QPointF toViewport(const QPointF &galleyPoint) const;

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;
    QString m_storyId;
    TextEditor *m_text = nullptr;
    Text::Result m_result;
    double m_zoom = defaultZoom;
};

/** §14.5's window. Non-modal, because a story editor you cannot leave open
 *  beside the page is a dialog and not a window, and the specification calls
 *  it a window. */
class StoryEditorWindow : public QWidget
{
    Q_OBJECT

public:
    explicit StoryEditorWindow(QWidget *parent = nullptr);

    /** Open on @a storyId. Called again for a different story, which is what
     *  happens when the caret moves to another frame and Edit Story is used
     *  again — one window, re-pointed, rather than one window per story. */
    void open(Doc::Publication *publication, Doc::UndoStack *undo, const QString &storyId,
              const Text::Caret &at = {});

    StoryGalley *galley() const { return m_galley; }

private:
    /** The extent readout and the style box, from the galley's own state. */
    void refresh();

    StoryGalley *m_galley = nullptr;
    QLabel *m_extent = nullptr;
    QComboBox *m_style = nullptr;
    QToolButton *m_bold = nullptr;
    QToolButton *m_italic = nullptr;
    QToolButton *m_underline = nullptr;
    QComboBox *m_zoom = nullptr;
    bool m_refreshing = false;
};

/** §11.3's Story panel — the bottom dock's row, 148px tall.
 *
 *  The dock's own design-token note has said since `P1` that the bottom dock
 *  *"hosts Chart Data and the WritePlus preview"*, and until §14.5 landed there
 *  was nothing for the second half of that sentence to mean. This is it: the
 *  **same galley** as the window, following whatever story the caret is in. The
 *  same widget and not a second one, because a preview that broke its lines
 *  somewhere else would be a third answer to "where does this line break" and
 *  the whole point of §14.5 is that there are not even two.
 *
 *  148px is three or four lines of body text, so this is a row to write a
 *  sentence in and glance at — the window is where a chapter is written, and
 *  Open in Story Editor is the way across. */
class StoryPanel : public QWidget
{
    Q_OBJECT

public:
    explicit StoryPanel(QWidget *parent = nullptr);

    /** Follow @a canvas: the panel shows the story under its caret, or the one
     *  in its selected text frame, and goes blank when there is neither. */
    void follow(CanvasView *canvas);
    /** Re-read the canvas. Connected to its selection and text-editing
     *  signals; public so the window can call it after an operation that
     *  changes neither. */
    void refresh();

    StoryGalley *galley() const { return m_galley; }

Q_SIGNALS:
    /** Open in Story Editor was clicked, for @a storyId. The window is the
     *  window's business, not a panel's. */
    void openRequested(const QString &storyId, const Text::Caret &at);

private:
    QPointer<CanvasView> m_canvas;
    StoryGalley *m_galley = nullptr;
    QToolButton *m_open = nullptr;
    QComboBox *m_zoom = nullptr;
};
