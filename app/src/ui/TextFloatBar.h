#pragma once

#include <QElapsedTimer>
#include <QFrame>
#include <QHash>
#include <QPointer>
#include <QTimer>

class CanvasView;
class QColor;
class QIcon;
class QMenu;
class QToolButton;

namespace Ink {
struct Colour;
}

/** The small bar that floats just above highlighted text while it is being
 *  edited (JAN-1143): block type, font (JAN-1155), Bold, Italic, Underline, Strikethrough,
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
 *  the compositor. It shows the moment the editor has a selection — while a
 *  drag is still drawing it out, too (JAN-1150) — sits above the selection,
 *  below it when there is no room above, beside it when there is room for
 *  neither, never over it (JAN-1151), and hides when the selection collapses
 *  or editing ends. Its pulldowns open away from the selection.
 *
 *  Its pulldowns open on hover (JAN-1150): moving the pointer onto Style,
 *  Colour, Align or More opens that one, moving along the bar swaps it for
 *  the next, and leaving both the bar and the open pulldown closes it after a
 *  short grace, so a diagonal move into the menu does not lose it. A click
 *  still opens and closes them as it always did.
 */
class TextFloatBar : public QFrame
{
    Q_OBJECT

public:
    explicit TextFloatBar(CanvasView *canvas);

    /** Show, place and sync the bar from the editor's state, or hide it. */
    void refresh();

    QToolButton *button(const QString &key) const { return m_buttons.value(key); }
    /** The pulldown behind @a key — "style", "font", "colour", "align" or
     *  "more". */
    QMenu *menu(const QString &key) const { return m_menus.value(key); }

    /** The block types the first pulldown offers, by PAGE paragraph style
     *  name, in the reference's order. */
    static QStringList blockStyles();

    /** The text colour picture (JAN-1151): an A in @a letters over a bar of
     *  the same colour, on @a behind when that is valid. The bar's colour
     *  pulldown, its text-colour row and the context toolbar's Text Colour
     *  swatch all wear it. */
    static QIcon textColourIcon(const QColor &letters, const QColor &behind, const QColor &ring,
                                int side);
    /** The highlight picture: a box filled with @a fill, or struck through in
     *  red when @a fill is invalid — no highlight. */
    static QIcon highlightIcon(const QColor &fill, const QColor &ring, int side);

    /** How long the pointer rests on a pulldown's button before it opens,
     *  and how long it may be away from the bar and the pulldown before that
     *  closes — both in milliseconds, for the tests. */
    static constexpr int kHoverOpenMs = 60;
    static constexpr int kHoverCloseMs = 350;

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QToolButton *addButton(const QString &key, const QString &label, const QString &icon);
    QMenu *addMenu(const QString &key, QToolButton *button);
    void buildStyleMenu();
    /** A filter and the font list — favourites first, as in the Fonts panel,
     *  and the same favourites (JAN-1155). */
    void buildFontMenu();
    void buildColourMenu();
    void buildAlignMenu();
    void buildMoreMenu();
    void paintIcons();
    void place();
    /** Open @a key's pulldown under its button, closing any other. */
    void openHover(const QString &key);
    /** The pulldown key whose button is under @a global, or empty. */
    QString menuKeyAt(const QPoint &global) const;

    void toggleChar(const QString &key);
    void applyStyle(const QString &style);
    void applyColours(const Ink::Colour *text, const Ink::Colour *highlight,
                      const QString &what);

    CanvasView *m_canvas;
    QHash<QString, QToolButton *> m_buttons;
    QHash<QString, QMenu *> m_menus;
    QTimer m_hoverOpen;
    QTimer m_hoverClose;
    QString m_hoverKey;
    QPointer<QMenu> m_openMenu;
    /** Which side of the selection place() put the bar, so that its
     *  pulldowns open away from the selection: up from above, down from
     *  below, leftwards from the left. */
    enum class Side { Above, Below, Right, Left };
    Side m_side = Side::Above;
    /** The pulldown that closed last, and how long ago, so the click on its
     *  button that closed it does not open it again. */
    QString m_lastClosed;
    QElapsedTimer m_closedClock;
};
