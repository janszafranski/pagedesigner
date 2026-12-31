#pragma once

#include <QFrame>
#include <QHash>

class CanvasView;
class QMenu;
class QToolButton;

namespace Ink {
struct Colour;
}

/** The small bar that floats just above highlighted text while it is being
 *  edited (JAN-1143): block type, Bold, Italic, Underline, Strikethrough,
 *  colour, alignment and a More menu, each a pulldown or a toggle over the
 *  commands the menus and the context toolbar already have.
 *
 *  Jan's reference was a notes editor's selection bar; the controls and their
 *  order follow it, the commands are PAGE's own. It talks to the canvas's
 *  `TextEditor` and nothing else, so every change it makes is the same undo
 *  entry the menu or toolbar version makes, under the same name.
 *
 *  A child of the canvas's viewport rather than a window of its own, for the
 *  reason `ToolFlyout` gives: it takes no keyboard focus, so typing carries on
 *  into the story while it is up, and on Wayland it needs no positioning from
 *  the compositor. It shows when the editor has a selection and the pointer is
 *  not still dragging one out, sits above the selection — below it when there
 *  is no room above — and hides when the selection collapses or editing ends.
 */
class TextFloatBar : public QFrame
{
    Q_OBJECT

public:
    explicit TextFloatBar(CanvasView *canvas);

    /** Show, place and sync the bar from the editor's state, or hide it. */
    void refresh();

    QToolButton *button(const QString &key) const { return m_buttons.value(key); }
    /** The pulldown behind @a key — "style", "colour", "align" or "more". */
    QMenu *menu(const QString &key) const { return m_menus.value(key); }

    /** The block types the first pulldown offers, by PAGE paragraph style
     *  name, in the reference's order. */
    static QStringList blockStyles();

protected:
    bool event(QEvent *event) override;

private:
    QToolButton *addButton(const QString &key, const QString &label, const QString &icon);
    QMenu *addMenu(const QString &key, QToolButton *button);
    void buildStyleMenu();
    void buildColourMenu();
    void buildAlignMenu();
    void buildMoreMenu();
    void paintIcons();
    void place();

    void toggleChar(const QString &key);
    void applyStyle(const QString &style);
    void applyColours(const Ink::Colour *text, const Ink::Colour *highlight,
                      const QString &what);

    CanvasView *m_canvas;
    QHash<QString, QToolButton *> m_buttons;
    QHash<QString, QMenu *> m_menus;
};
