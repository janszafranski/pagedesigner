#include "ElidingLabel.h"

#include <QFontMetrics>
#include <QStyleOption>
#include <QStylePainter>

ElidingLabel::ElidingLabel(const QString &text, QWidget *parent)
    : QLabel(text, parent)
{
}

QString ElidingLabel::displayedText() const
{
    // `contentsRect` rather than `width`, so a margin or a frame counts against
    // the room the words have — and `elidedText` returns the text unchanged
    // when it fits, which is what makes this the whole answer rather than half
    // of one.
    return fontMetrics().elidedText(text(), Qt::ElideRight, contentsRect().width());
}

void ElidingLabel::paintEvent(QPaintEvent *event)
{
    refreshToolTip();

    const QString shown = displayedText();
    if (shown == text()) {
        QLabel::paintEvent(event);
        return;
    }

    // The frame first, if there is one, exactly as QLabel does it; then the
    // words, through the style rather than by hand, so `app.qss`'s QLabel rule
    // and the palette still decide how they look. These are QLabel's own
    // flags: its alignment, mirrored for a right-to-left layout, on one line.
    QFrame::paintEvent(event);

    QStylePainter painter(this);
    QStyleOption option;
    option.initFrom(this);
    const int align = QStyle::visualAlignment(layoutDirection(), alignment());
    painter.drawItemText(contentsRect(), align | Qt::TextSingleLine, option.palette, isEnabled(),
                         shown, foregroundRole());
}

void ElidingLabel::resizeEvent(QResizeEvent *event)
{
    QLabel::resizeEvent(event);
    // A column narrow enough to elide is usually narrow from the first layout
    // pass, which happens whether or not anything is ever painted — so the
    // tooltip is set here as well as in paintEvent, and a panel on a tab
    // nobody has opened still carries its words.
    refreshToolTip();
}

void ElidingLabel::changeEvent(QEvent *event)
{
    QLabel::changeEvent(event);
    refreshToolTip();   // the theme's font decides what 76px holds
}

void ElidingLabel::refreshToolTip()
{
    const QString tip = toolTip();
    if (!tip.isEmpty() && tip != text())
        return;   // somebody set a tooltip of their own; it is not ours to take

    if (isElided())
        setToolTip(text());
    else if (tip == text())
        setToolTip(QString());
}
