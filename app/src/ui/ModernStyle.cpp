#include "ModernStyle.h"

#include "../Tokens.h"

#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QStyleFactory>
#include <QStyleOption>
#include <QToolButton>

namespace {

QColor tone(const char *token)
{
    return Tokens::colour(QLatin1String(token));
}

int tk(const char *token, int fallback)
{
    return Tokens::px(QLatin1String(token), fallback);
}

/** Stroke weight for a glyph. 1.4 rather than 1 because a 1px antialiased
 *  diagonal at 14px reads as grey rather than as a line. */
constexpr qreal kWeight = 1.4;

/** The square a tick or a chevron is drawn in: centred in whatever the style
 *  was handed, which for an item-view check is not the indicator size
 *  pixelMetric() asked for. */
QRectF glyphBox(const QRect &rect, int side)
{
    const qreal s = qMin(qreal(side), qreal(qMin(rect.width(), rect.height())));
    return QRectF(rect.center().x() - s / 2.0 + 0.5, rect.center().y() - s / 2.0 + 0.5,
                  s - 1, s - 1);
}

/** Fill for a control that is on: brighter under the pointer, strongest while
 *  it is being pressed. */
QColor accentFor(QStyle::State state)
{
    if (!(state & QStyle::State_Enabled))
        return tone("border");
    if (state & QStyle::State_Sunken)
        return tone("accent-press");
    if (state & QStyle::State_MouseOver)
        return tone("accent-hover");
    return tone("accent");
}

QColor glyphColour(QStyle::State state)
{
    if (!(state & QStyle::State_Enabled))
        return tone("text-faint");
    if (state & (QStyle::State_MouseOver | QStyle::State_Sunken))
        return tone("text");
    return tone("text-muted");
}

void drawTick(QPainter *p, const QRectF &box, const QColor &colour)
{
    QPainterPath tick;
    tick.moveTo(box.left() + box.width() * 0.24, box.top() + box.height() * 0.52);
    tick.lineTo(box.left() + box.width() * 0.43, box.top() + box.height() * 0.71);
    tick.lineTo(box.left() + box.width() * 0.77, box.top() + box.height() * 0.30);
    p->setPen(QPen(colour, kWeight * 1.15, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->setBrush(Qt::NoBrush);
    p->drawPath(tick);
}

/** A chevron rather than a filled triangle: the one shape that separates a
 *  2010 combo box from a current one. */
void drawChevron(QPainter *p, const QRectF &rect, Qt::ArrowType dir, const QColor &colour)
{
    const qreal half = qMin(rect.width(), rect.height()) * 0.55 / 2.0;
    const QPointF c = rect.center();
    // Half as deep as it is wide, which is what keeps it from reading as a V.
    const qreal d = half * 0.62;

    QPointF a, b, e;
    switch (dir) {
    case Qt::UpArrow:
        a = {c.x() - half, c.y() + d / 2}; b = {c.x(), c.y() - d / 2};
        e = {c.x() + half, c.y() + d / 2};
        break;
    case Qt::LeftArrow:
        a = {c.x() + d / 2, c.y() - half}; b = {c.x() - d / 2, c.y()};
        e = {c.x() + d / 2, c.y() + half};
        break;
    case Qt::RightArrow:
        a = {c.x() - d / 2, c.y() - half}; b = {c.x() + d / 2, c.y()};
        e = {c.x() - d / 2, c.y() + half};
        break;
    case Qt::DownArrow:
    case Qt::NoArrow:
        a = {c.x() - half, c.y() - d / 2}; b = {c.x(), c.y() + d / 2};
        e = {c.x() + half, c.y() - d / 2};
        break;
    }

    QPainterPath path;
    path.moveTo(a);
    path.lineTo(b);
    path.lineTo(e);
    p->setPen(QPen(colour, kWeight, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->setBrush(Qt::NoBrush);
    p->drawPath(path);
}

ModernStyle *g_installed = nullptr;

} // namespace

ModernStyle::ModernStyle()
    // Fusion, not the desktop's style. Every surface in the window is painted
    // from our own tokens, and a platform style would repaint half of them in
    // its own colours — the window would be two designs at once, and which two
    // would depend on whose machine it was running on.
    : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion")))
{
    setObjectName(QStringLiteral("modern"));
}

void ModernStyle::install()
{
    if (g_installed)
        return;
    g_installed = new ModernStyle;
    // Takes ownership. The stylesheet must be set *after* this: setStyle
    // rebuilds the QStyleSheetStyle wrapper, and one set before it is lost.
    QApplication::setStyle(g_installed);
}

const ModernStyle *ModernStyle::installed()
{
    return g_installed;
}

void ModernStyle::drawCornerMark(QPainter *p, const QRect &button, QStyle::State state)
{
    const QRectF r = QRectF(button).adjusted(0, 0, -2, -2);
    const qreal side = qMax<qreal>(4, r.height() / 5);
    QPainterPath mark;
    mark.moveTo(r.right(), r.bottom() - side);
    mark.lineTo(r.right(), r.bottom());
    mark.lineTo(r.right() - side, r.bottom());
    mark.closeSubpath();
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    p->fillPath(mark, glyphColour(state));
    p->restore();
}

void ModernStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *opt, QPainter *p,
                                const QWidget *w) const
{
    const State state = opt->state;
    const bool enabled = state & State_Enabled;

    switch (element) {
    // No PE_IndicatorRadioButton: §5 of docs/UI-SPEC.md has no radio button in
    // it — a run of mutually exclusive choices is a set of tool buttons — so a
    // branch here would be one nothing reaches and nothing tests.
    case PE_IndicatorCheckBox:
    case PE_IndicatorItemViewItemCheck: {
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        const QRectF box = glyphBox(opt->rect, tk("indicator", 14));
        // `radius-sm` and not `radius`, which is the whole reason the shared
        // table carries a small radius at all (JAN-871). `radius` became 6 when
        // the three builds converged, and 6 on a 16px tick box is a squircle
        // rather than a tick box. GRAPHICartist draws this same glyph at
        // `radius-sm`, so the two windows agree about what a tick box is.
        const qreal radius = qMax(1, tk("radius-sm", 3));
        const bool on = state & (State_On | State_NoChange);

        p->setPen(QPen(on ? accentFor(state)
                          : (enabled && (state & State_MouseOver) ? tone("accent")
                                                                  : tone("border-strong")),
                       1));
        p->setBrush(on ? accentFor(state)
                       : (enabled ? tone("surface-field") : tone("surface-sunken")));
        p->drawRoundedRect(box, radius, radius);

        if (state & State_NoChange) {
            // Partially checked: a bar, not a half-drawn tick.
            p->setPen(QPen(tone("text-on-accent"), kWeight * 1.15, Qt::SolidLine, Qt::RoundCap));
            p->drawLine(QPointF(box.left() + box.width() * 0.26, box.center().y()),
                        QPointF(box.right() - box.width() * 0.26, box.center().y()));
        } else if (state & State_On) {
            drawTick(p, box, tone("text-on-accent"));
        }
        p->restore();
        return;
    }

    case PE_IndicatorArrowDown:
        // An icon-only button whose click opens its menu — §5's right-down
        // buttons (JAN-976); the Tools rail's flyout slots draw the same mark
        // through drawCornerMark() since JAN-996 — is marked with
        // a small filled triangle in its own bottom-right corner, inside the
        // icon's square, as PagePlus and Affinity mark theirs. Not a chevron
        // beside the icon: that read as a second, tiny target, which is the
        // thing Jan asked to have gone. Drawn against the button's rect rather
        // than `opt->rect`, so where Qt would have put its arrow is moot.
        if (const auto *tb = qobject_cast<const QToolButton *>(w);
            tb && tb->menu() && tb->popupMode() == QToolButton::InstantPopup
            && tb->toolButtonStyle() == Qt::ToolButtonIconOnly) {
            drawCornerMark(p, tb->rect(), state);
            return;
        }
        [[fallthrough]];
    case PE_IndicatorArrowUp:
    case PE_IndicatorArrowLeft:
    case PE_IndicatorArrowRight:
    case PE_IndicatorSpinUp:
    case PE_IndicatorSpinPlus:
    case PE_IndicatorSpinDown:
    case PE_IndicatorSpinMinus:
    case PE_IndicatorHeaderArrow: {
        Qt::ArrowType dir = Qt::DownArrow;
        if (element == PE_IndicatorArrowUp || element == PE_IndicatorSpinUp
            || element == PE_IndicatorSpinPlus)
            dir = Qt::UpArrow;
        else if (element == PE_IndicatorArrowLeft)
            dir = Qt::LeftArrow;
        else if (element == PE_IndicatorArrowRight)
            dir = Qt::RightArrow;
        if (element == PE_IndicatorHeaderArrow) {
            const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(opt);
            dir = header && header->sortIndicator == QStyleOptionHeader::SortUp ? Qt::UpArrow
                                                                               : Qt::DownArrow;
        }
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        drawChevron(p, opt->rect, dir, glyphColour(state));
        p->restore();
        return;
    }

    case PE_IndicatorBranch: {
        // A chevron where the platform draws a box with a + in it, and no
        // dotted elbow lines at all: the tree's indentation already says what
        // they said. The Pages, Layers and Templates trees are all this.
        if (!(state & State_Children))
            return;
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        drawChevron(p, opt->rect, (state & State_Open) ? Qt::DownArrow : Qt::RightArrow,
                    glyphColour(state));
        p->restore();
        return;
    }

    case PE_IndicatorMenuCheckMark: {
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        drawTick(p, glyphBox(opt->rect, tk("indicator", 14)),
                 enabled ? tone("accent") : tone("text-faint"));
        p->restore();
        return;
    }

    case PE_FrameFocusRect: {
        // Keyboard focus has to be visible — a ring nobody can see makes the
        // keyboard route useless. A rounded accent ring rather than the
        // platform's dotted rectangle.
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        // The ring hugs whatever it is drawn round, and most of those are
        // smaller than a button — `radius-sm`, as in GRAPHICartist's own
        // PE_FrameFocusRect, and unchanged at 3 by JAN-871.
        const qreal radius = qMax(1, tk("radius-sm", 3));
        p->setPen(QPen(tone("border-focus"), 1.5));
        p->setBrush(Qt::NoBrush);
        p->drawRoundedRect(QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
        p->restore();
        return;
    }

    default:
        break;
    }

    QProxyStyle::drawPrimitive(element, opt, p, w);
}

int ModernStyle::pixelMetric(PixelMetric metric, const QStyleOption *opt, const QWidget *w) const
{
    switch (metric) {
    case PM_IndicatorWidth:
    case PM_IndicatorHeight:
        return tk("indicator", 14);
    case PM_ScrollBarExtent:
        // app.qss draws the bar at @@scrollbar; without this the scroll area
        // keeps Fusion's wider idea of how much room to leave for it, and the
        // gap shows as dead chrome down the side of every panel. The fallback
        // has to be the token's own value, not an older one: a layout that
        // reserved 12 for a bar painted at 10 is the same dead strip by
        // another route.
        return tk("scrollbar", 10);
    case PM_DockWidgetSeparatorExtent:
        // The band between two Studio groups, and the same lesson as the bar
        // above: `QMainWindow::separator` in app.qss paints a width but does
        // not *reserve* one, because QMainWindowLayout lays the separator out
        // from this metric and never asks the sheet. Measured — the sheet said
        // 4 and then 11, and the gap on screen was 6 both times, which is
        // QCommonStyle's own number. So the sheet's width was decorative from
        // the day it was written, and JAN-361's 0.5 cm had to come from here.
        return tk("region-studio-gap", 11);
    default:
        break;
    }
    return QProxyStyle::pixelMetric(metric, opt, w);
}

// There is no styleHint() override, and that is a finding rather than an
// omission. Etched disabled text, the pressed-label shift, the default-button
// halo and a combo box that opens as a menu are all the skeuomorphism this
// style set out to turn off — and Qt 6's Fusion already answers every one of
// them the way we would. Overriding them would have been five lines of
// reassurance that changed no pixel.
