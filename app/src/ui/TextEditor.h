#pragma once

#include "../doc/Publication.h"
#include "Render.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>

#include <functional>

namespace Doc {
class UndoStack;
}

class CanvasView;
class QKeyEvent;
class QPainter;

/** The surface a caret is editing on, as the caret needs to see it.
 *
 *  Added for UI spec §14.5. The Story Editor edits the same stories the page
 *  does — same caret, same undo entries, same AutoCorrect, same styles — and
 *  differs in exactly one thing: the **flow** the caret walks. On the page
 *  that is the publication's chain of frames; in the Story Editor it is one
 *  synthetic column the height of the whole story, which is what §14.5's
 *  *"independent of the frames showing it"* means when written down.
 *
 *  Everything else in `TextEditor` is a statement about positions in a story,
 *  and a story position does not know what is showing it. So the two surfaces
 *  answer these seven questions differently and share the other nine hundred
 *  lines, rather than the Story Editor growing a second caret that would then
 *  have to be kept in step with this one. */
class TextEditorHost
{
public:
    virtual ~TextEditorHost() = default;

    virtual Doc::Publication *publication() const = 0;
    virtual Doc::UndoStack *undoStack() const = 0;
    /** The flow @a storyId is laid out into on this surface, or null when
     *  there is none to walk. */
    virtual const Text::Result *storyFlow(const QString &storyId) const = 0;
    /** The frame of @a storyId under @a point, in this surface's own
     *  coordinates, or empty when the point is outside the text. */
    virtual QString storyFrameAt(const QString &storyId, const QPointF &point) const = 0;
    /** Bring @a caret into view — which on the page means going to the frame's
     *  page first. */
    virtual void revealStoryCaret(const QString &storyId, const Text::Caret &caret) = 0;
    virtual void repaintStory() = 0;
    /** How many lines Page Up and Page Down move: a screenful of this
     *  surface. */
    virtual int storyPageStep() const = 0;
};

/** Editing text on the page: the caret, the selection, and every operation
 *  that changes a story (parity E, "Editing on the page: caret, selection,
 *  drag-and-drop text").
 *
 *  It is not a widget. `P1` put a `QTextEdit` over the frame being edited,
 *  which was the right thing for one frame holding one string and is the
 *  wrong thing now: a `QTextEdit` has its own document, its own line breaking
 *  and its own idea of where a frame ends, and none of the three can be told
 *  about a chain of linked frames across a spread. So the caret is a position
 *  in the **story**, the text on screen is the flow the layout engine
 *  produced, and this class is the thing in between.
 *
 *  That it is a story position and not a frame position is what makes the
 *  right things free. Pressing Down at the bottom of a frame puts the caret in
 *  the next frame of the chain, wherever that is, because one line further on
 *  is one line further on. Typing a word into the first frame of a chain
 *  reflows the last, because the text is in neither of them.
 */
class TextEditor : public QObject
{
    Q_OBJECT

public:
    explicit TextEditor(TextEditorHost *host, QObject *parent = nullptr);

    /** Start editing the story @a frameId shows, with the caret at its end.
     *  Returns false for an object that holds no story a person may type in —
     *  a page-number field, a locked frame. */
    bool begin(const QString &frameId);
    /** Start editing @a storyId itself, with the caret at @a at.
     *
     *  The frame-less way in, for §14.5: the Story Editor is handed a story
     *  and has no opinion about which frames are showing it — that is the row
     *  the whole window exists for. @a frameId is remembered only so that the
     *  context toolbar has something to name. */
    bool beginStory(const QString &storyId, const Text::Caret &at = {},
                    const QString &frameId = {});
    /** Finish, sealing the undo entry. */
    void end();
    bool isActive() const { return !m_storyId.isEmpty(); }
    /** The caret's blink is running — it is on for as long as there is a
     *  caret, at the platform's own rate. */
    bool isCaretBlinking() const { return m_blink.isActive(); }

    QString frameId() const { return m_frameId; }
    QString storyId() const { return m_storyId; }
    /** The frame the caret is actually in, which is not the frame editing
     *  started in once the caret has walked down a chain. */
    QString caretFrameId() const;

    Text::Caret caret() const { return m_caret; }
    Text::Range selection() const { return Text::Range(m_anchor, m_caret); }
    bool hasSelection() const { return m_anchor != m_caret; }
    /** Move the caret, extending the selection when @a extend is true. */
    void setCaret(const Text::Caret &caret, bool extend = false);
    void setSelection(const Text::Range &range);

    // --- the mouse --------------------------------------------------------
    /** Put the caret where @a pagePoint is. Returns false when the point is
     *  not in any of the story's frames. */
    bool clickAt(const QPointF &pagePoint, bool extend);
    void dragTo(const QPointF &pagePoint);
    void selectWordAt(const QPointF &pagePoint);
    void selectParagraphAt(const QPointF &pagePoint);
    void selectAll();
    /** Is @a pagePoint inside the current selection? The question a press has
     *  to ask before it decides whether it starts dragging the text or starts
     *  a new selection. */
    bool isInSelection(const QPointF &pagePoint) const;
    /** Drag-and-drop text (parity E): move the selected text to @a pagePoint,
     *  or copy it there when @a copy. Returns false when the drop lands
     *  inside the selection, where there is nothing to do. */
    bool dropTextAt(const QPointF &pagePoint, bool copy);
    /** The frame of this story at @a pagePoint, or empty — what a click has
     *  to ask before it decides whether it is still inside the text. */
    QString frameAt(const QPointF &pagePoint) const;

    // --- the keyboard -----------------------------------------------------
    /** Handle @a event. True when it was consumed; false lets the canvas have
     *  it, which is how Escape and the tool shortcuts still work. */
    bool keyPress(QKeyEvent *event);

    // --- the operations the menus, panels and toolbars call ---------------
    void insertText(const QString &text);
    /** Put a reference mark for a new footnote or endnote at the caret, with
     *  @a paragraphs as the note's own text (§14.43). Returns the note's id, or
     *  an empty string when there was nothing to insert into.
     *
     *  The note goes in the story the mark is in, because that is what it is
     *  about: a story that is cut from one publication and pasted into another
     *  takes its notes with it without anything having to collect them. */
    QString insertNote(bool endnote, const QVector<Text::Paragraph> &paragraphs);
    /** Replace @a noteId's text. True when the story held that note. */
    bool setNoteText(const QString &noteId, const QVector<Text::Paragraph> &paragraphs);
    /** The note whose reference mark the caret is on or just after, or empty —
     *  what Insert ▸ Footnote offers to edit rather than add. */
    QString noteAtCaret() const;
    /** Insert a character that is a position rather than a letter: a column,
     *  frame or page break, an optional hyphen, a non-breaking space. */
    void insertSpecial(QChar character);
    void deleteSelection();
    void applyCharFormat(const Text::CharFormat &format, const QString &what);
    void applyParaFormat(const Text::ParaFormat &format, const QString &what);
    void setParagraphStyle(const QString &style);
    void setCharacterStyle(const QString &style);
    /** Format ▸ Clear Formatting: drop the local formatting and the character
     *  style and keep the paragraph style, over the selection or the whole
     *  paragraph if there is none. See `TextStyles.h` for why. */
    void clearFormatting();
    /** Format ▸ Reapply Style: drop the local formatting *and* put the
     *  paragraph's own style back on it. */
    void reapplyStyle();
    /** Define a style from what is selected and apply it — what typing a new
     *  name into the Style box does (`X5` p. 136). */
    bool defineStyleFromSelection(const QString &name, Text::StyleKind kind);
    /** Update @a name from what is selected — the Text Styles panel's
     *  update-from-selection. */
    bool updateStyleFromSelection(const QString &name);
    /** Nudge the list level of the selected paragraphs. */
    void changeListLevel(int delta);
    void setList(Text::ListKind kind);

    void copy() const;
    void cut();
    /** Paste, keeping the letter formatting when what is on the clipboard was
     *  copied from PAGE text — bold stays bold — and as plain text otherwise. */
    void paste();
    /** Paste the clipboard's plain text, taking the formatting at the caret
     *  (JAN-1143's Paste Unformatted Text). */
    void pasteUnformatted(const QString &what = QStringLiteral("Paste Unformatted Text"));
    /** Put a new empty paragraph above the first selected paragraph, or below
     *  the last, with the caret in it — the text bar's Insert above and below. */
    void insertParagraph(bool above);
    /** The selection's rectangles in page coordinates, each with the frame it
     *  is in, for whatever has to stand clear of it (the text bar, JAN-1143). */
    QVector<QPair<QString, QRectF>> selectionRects() const;

    /** The formatting the panels and the context toolbar show: the common
     *  formatting of the selection, or what the next character typed will
     *  take when there is no selection. */
    Text::CharFormat shownCharFormat() const;
    Text::ParaFormat shownParaFormat() const;
    Text::ResolvedChar resolvedCharFormat() const;
    Text::ResolvedPara resolvedParaFormat() const;
    QString shownParagraphStyle() const;

    /** The caret's rectangle in page coordinates, for scrolling it into view. */
    QRectF caretRect() const;

    /** Draw the selection's wash and the caret over the text. The canvas
     *  calls this once per placement with that placement's options. */
    void paintOver(QPainter &p, const Render::Options &options, int pageIndex) const;

    /** The flow the caret is walking — the host's, so the Story Editor's
     *  galley and the page's frame chain read the same way. Public because
     *  the Story Editor paints it. */
    const Text::Result *result() const;

Q_SIGNALS:
    /** The caret or the selection moved, or the text changed. The window's
     *  panels and context toolbar follow this. */
    void changed();

private:
    Doc::Publication *publication() const;
    const Text::Story *story() const;
    /** Run @a edit on a copy of the story and push it, as one undo entry
     *  merged under @a mergeKey. */
    void edit(const std::function<Text::Caret(Text::Story &)> &edit, const QString &what,
              const QString &mergeKey = {});
    /** Keep the caret on screen: switch page if its frame is on another one,
     *  and scroll to it. */
    void revealCaret();
    /** End the current run of typing, so the next keystroke is a new undo
     *  entry. Called whenever the caret is moved rather than typed along. */
    void breakTypingRun();
    /** Everything that has to happen after a story changes: autofit,
     *  auto-flowing frames, anchored objects. */
    void afterChange();
    /** @a frameId's turn, shear and flips in page coordinates, so what is drawn
     *  over its letters lands on them; identity for a frame that is not on a
     *  page (the Story Editor's column). */
    QTransform frameTransform(const QString &frameId) const;

    TextEditorHost *m_host = nullptr;
    QString m_frameId;
    QString m_storyId;
    Text::Caret m_caret;
    Text::Caret m_anchor;
    /** The formatting the next character typed takes, when the caret has been
     *  given one explicitly — pressing Ctrl+B with no selection and then
     *  typing. Cleared by any caret movement, as it is everywhere. */
    Text::CharFormat m_pending;
    bool m_hasPending = false;
    /** The position along the line a run of Up and Down presses keeps, or -1
     *  when the last move was anything else. */
    double m_goalAlong = -1.0;
    /** The caret blinks, and nothing else about it changes, so the timer
     *  only invalidates the caret's own rectangle. */
    QTimer m_blink;
    bool m_blinkOn = true;
    bool m_dragging = false;
};
