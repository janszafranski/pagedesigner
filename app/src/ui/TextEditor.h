#pragma once

#include "../doc/Publication.h"
#include "Render.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>

#include <functional>

class CanvasView;
class QKeyEvent;
class QPainter;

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
    explicit TextEditor(CanvasView *canvas);

    /** Start editing the story @a frameId shows, with the caret at its end.
     *  Returns false for an object that holds no story a person may type in —
     *  a page-number field, a locked frame. */
    bool begin(const QString &frameId);
    /** Finish, sealing the undo entry. */
    void end();
    bool isActive() const { return !m_storyId.isEmpty(); }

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
    /** Insert a character that is a position rather than a letter: a column,
     *  frame or page break, an optional hyphen, a non-breaking space. */
    void insertSpecial(QChar character);
    void deleteSelection();
    void applyCharFormat(const Text::CharFormat &format, const QString &what);
    void applyParaFormat(const Text::ParaFormat &format, const QString &what);
    void setParagraphStyle(const QString &style);
    void setCharacterStyle(const QString &style);
    /** Format ▸ Clear Formatting: drop the local formatting and keep the
     *  styles, over the selection or the whole paragraph if there is none. */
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
    void paste();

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

    /** Draw the selection under the text and the caret over it. The canvas
     *  calls this once per placement with that placement's options. */
    void paintBehind(QPainter &p, const Render::Options &options, int pageIndex) const;
    void paintOver(QPainter &p, const Render::Options &options, int pageIndex) const;

Q_SIGNALS:
    /** The caret or the selection moved, or the text changed. The window's
     *  panels and context toolbar follow this. */
    void changed();

private:
    Doc::Publication *publication() const;
    const Text::Story *story() const;
    const Text::Result *result() const;
    /** Run @a edit on a copy of the story and push it, as one undo entry
     *  merged under @a mergeKey. */
    void edit(const std::function<Text::Caret(Text::Story &)> &edit, const QString &what,
              const QString &mergeKey = {});
    /** Keep the caret on screen: switch page if its frame is on another one,
     *  and scroll to it. */
    void revealCaret();
    /** Everything that has to happen after a story changes: autofit,
     *  auto-flowing frames, anchored objects. */
    void afterChange();

    CanvasView *m_canvas = nullptr;
    QString m_frameId;
    QString m_storyId;
    Text::Caret m_caret;
    Text::Caret m_anchor;
    /** The formatting the next character typed takes, when the caret has been
     *  given one explicitly — pressing Ctrl+B with no selection and then
     *  typing. Cleared by any caret movement, as it is everywhere. */
    Text::CharFormat m_pending;
    bool m_hasPending = false;
    /** The caret blinks, and nothing else about it changes, so the timer
     *  only invalidates the caret's own rectangle. */
    QTimer m_blink;
    bool m_blinkOn = true;
    bool m_dragging = false;
};
