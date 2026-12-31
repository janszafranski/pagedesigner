#include "Ruler.h"

#include "../Tokens.h"
#include "../app/Glass.h"
#include "CanvasView.h"

#include <QMouseEvent>
#include <QPainter>
#include <QtMath>

namespace {

QColor token(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

/** The candidate spacings a ruler steps through, in the unit's own terms, so
 *  the marks land on round numbers a person reads rather than on whatever
 *  division the pixel count happened to allow. */
const double kSteps[] = {0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 25, 50, 100, 200, 500, 1000, 2000};

} // namespace

Ruler::Ruler(Qt::Orientation orientation, CanvasView *canvas, QWidget *parent)
    : QWidget(parent)
    , m_orientation(orientation)
    , m_canvas(canvas)
{
    setMouseTracking(true);
    const int extent = Tokens::px(QStringLiteral("region-ruler"), 20);
    if (orientation == Qt::Horizontal)
        setFixedHeight(extent);
    else
        setFixedWidth(extent);
    setCursor(orientation == Qt::Horizontal ? Qt::SizeVerCursor : Qt::SizeHorCursor);
    connect(canvas, &CanvasView::viewChanged, this, [this] { update(); });
}

QSize Ruler::sizeHint() const
{
    const int extent = Tokens::px(QStringLiteral("region-ruler"), 20);
    return m_orientation == Qt::Horizontal ? QSize(200, extent) : QSize(extent, 200);
}

void Ruler::setPointerPosition(double pagePoints)
{
    m_pointer = pagePoints;
    m_hasPointer = true;
    update();
}

void Ruler::clearPointerPosition()
{
    m_hasPointer = false;
    update();
}

double Ruler::viewportOffset() const
{
    // This widget is laid out against the canvas *widget*, but the canvas
    // converts to and from its *viewport*, which sits inside the scroll area's
    // frame. Without this the whole ruler is out by the frame width, which is
    // small, constant, and exactly the kind of thing a ruler must not be.
    const QPoint inset = m_canvas->viewport()->mapTo(m_canvas, QPoint(0, 0));
    return m_orientation == Qt::Horizontal ? inset.x() : inset.y();
}

double Ruler::pageAt(int pixel) const
{
    const double v = pixel - viewportOffset();
    const QPointF p = m_orientation == Qt::Horizontal ? QPointF(v, 0) : QPointF(0, v);
    const QPointF page = m_canvas->toPage(p);
    return m_orientation == Qt::Horizontal ? page.x() : page.y();
}

double Ruler::pixelAt(double pagePoints) const
{
    const QPointF p = m_orientation == Qt::Horizontal ? QPointF(pagePoints, 0)
                                                      : QPointF(0, pagePoints);
    const QPointF v = m_canvas->toViewport(p);
    return (m_orientation == Qt::Horizontal ? v.x() : v.y()) + viewportOffset();
}

double Ruler::publicationScale() const
{
    // Parity A's publication scale: at 1:50 the ruler counts in the drawing's
    // measurements, so a round step is 500mm rather than 10mm and the label
    // under it says 500.
    return m_canvas->publication() ? m_canvas->publication()->scale() : 1.0;
}

double Ruler::majorStep() const
{
    const Units::Unit unit = m_canvas->publication() ? m_canvas->publication()->unit()
                                                     : Units::Unit::Millimetres;
    const double drawing = publicationScale();
    const double scale = m_canvas->scale();
    if (scale <= 0)
        return Units::pointsFrom(10, unit, drawing);

    // A label needs about 44px of room; take the first round step that gives
    // it, so the ruler never prints numbers on top of each other.
    const double wanted = 44.0;
    for (double step : kSteps) {
        if (Units::pointsFrom(step, unit, drawing) * scale >= wanted)
            return Units::pointsFrom(step, unit, drawing);
    }
    return Units::pointsFrom(kSteps[sizeof(kSteps) / sizeof(kSteps[0]) - 1], unit, drawing);
}

int Ruler::minorDivisions() const
{
    const Units::Unit unit = m_canvas->publication() ? m_canvas->publication()->unit()
                                                     : Units::Unit::Millimetres;
    // Inches and picas divide by halves and quarters; everything metric by ten.
    switch (unit) {
    case Units::Unit::Inches:
        return 8;
    case Units::Unit::Picas:
        return 6;
    default:
        return 10;
    }
}

void Ruler::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    // JAN-509: `--surface-toolbar` and not `--surface-chrome`. Jan, on the
    // installed window: *"change the black bits on the ruler to the same colour
    // grey"* as the icon bars he had just asked to be darker. `--surface-chrome`
    // is the window's own field — L0, which on his scheme is the near-black the
    // menu bar wears (#0d0d0d then, #1a1a1a since JAN-511 floored the ladder's
    // base; the bottom rung either way) — so the ruler block was reading as a
    // black band let into
    // the chrome between the bars above it and the desk below. It is the same
    // kind of surface as a bar and now it is the same token, which is the
    // literal ask and also means the two cannot drift apart again.
    //
    // The page extent below keeps `--surface-raised` and is the one part of
    // this widget that is supposed to stand out.
    if (App::Glass::paints(this)) {
        // Glass: the ruler is the window's one sheet, like the bars, so it and
        // the icon bar above it are one tone with nothing between them
        // (§3.11). It *replaces* what is under it with the sheet rather than
        // painting nothing, because a ruler repaints a strip at a time while
        // scrolling and must not build up layers (JAN-1129).
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(rect(), Tokens::glassColour(QStringLiteral("glass-sheet")));
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    } else {
        p.fillRect(rect(), token("surface-toolbar", QColor("#eef1f4")));
    }

    if (!m_canvas->publication())
        return;

    const Units::Unit unit = m_canvas->publication()->unit();
    const double origin = m_orientation == Qt::Horizontal ? m_canvas->rulerOrigin().x()
                                                          : m_canvas->rulerOrigin().y();
    const int extent = m_orientation == Qt::Horizontal ? width() : height();
    const int thickness = m_orientation == Qt::Horizontal ? height() : width();

    // The page's own extent, shaded so the sheet is distinguishable from the
    // pasteboard at a glance.
    const QRectF page = m_canvas->pageRect();
    const double pageFrom = pixelAt(m_orientation == Qt::Horizontal ? page.left() : page.top());
    const double pageTo = pixelAt(m_orientation == Qt::Horizontal ? page.right() : page.bottom());
    p.setPen(Qt::NoPen);
    p.setBrush(token("surface-raised", QColor("#ffffff")));
    if (m_orientation == Qt::Horizontal)
        p.drawRect(QRectF(pageFrom, 0, pageTo - pageFrom, thickness));
    else
        p.drawRect(QRectF(0, pageFrom, thickness, pageTo - pageFrom));

    const double step = majorStep();
    const int divisions = minorDivisions();
    const double minor = step / divisions;

    const double from = pageAt(0);
    const double to = pageAt(extent);
    // Walk from the first minor tick at or before the left edge.
    double first = qFloor((from - origin) / minor) * minor + origin;

    // On glass the numerals stand on the sheet, so they are §3.11's glass text
    // like the bars' (today's text-muted is 3.1 to 1 on light glass).
    const bool glass = App::Glass::paints(this);
    const QColor ink = glass ? Tokens::glassColour(QStringLiteral("glass-text-muted"))
                             : token("text-muted", QColor("#5a646f"));
    const QColor faint = glass ? Tokens::glassColour(QStringLiteral("glass-text-faint"))
                               : token("text-faint", QColor("#8d97a1"));
    // `--type-xs`, which is what the token table has always said ruler numerals
    // are set in; this was a bare 8px, a third smaller than the smallest size
    // in the scale, and it is the text JAN-461 is hardest to read (the ruler is
    // the one thing in the window you are reading a number off).
    QFont f = p.font();
    f.setPixelSize(Tokens::px(QStringLiteral("type-fine"), 12));
    p.setFont(f);

    for (double at = first; at <= to; at += minor) {
        const double px = pixelAt(at);
        if (px < -40 || px > extent + 40)
            continue;
        // Is this a major tick? Compare in unit terms, where the step is round.
        const double unitsFromOrigin = Units::fromPoints(at - origin, unit, publicationScale());
        const double stepUnits = Units::fromPoints(step, unit, publicationScale());
        const double remainder = qAbs(std::fmod(unitsFromOrigin + stepUnits / 2.0, stepUnits)
                                      - stepUnits / 2.0);
        const bool major = remainder < stepUnits / (divisions * 4.0);

        // Three tick lengths: the labelled step, its half, and the rest. The
        // half-step mark is what lets you read 2.5mm off a 5mm ruler.
        const double halfStep = stepUnits / 2.0;
        const double halfRemainder =
            qAbs(std::fmod(unitsFromOrigin + halfStep / 2.0, halfStep) - halfStep / 2.0);
        const bool half = !major && halfRemainder < stepUnits / (divisions * 4.0);
        const int length = major ? thickness : (half ? thickness * 2 / 3 : thickness / 3);
        p.setPen(major ? ink : faint);
        if (m_orientation == Qt::Horizontal)
            p.drawLine(QPointF(px, thickness - length), QPointF(px, thickness));
        else
            p.drawLine(QPointF(thickness - length, px), QPointF(thickness, px));

        if (major) {
            const QString text = Units::format(at - origin, unit, false, publicationScale());
            p.setPen(ink);
            if (m_orientation == Qt::Horizontal) {
                p.drawText(QRectF(px + 2, 0, 44, thickness - 2),
                           Qt::AlignLeft | Qt::AlignVCenter, text);
            } else {
                // The vertical ruler's numbers read up the page, as PagePlus's
                // do, so the digits are not lying on their side to be read.
                p.save();
                p.translate(thickness - 2, px - 2);
                p.rotate(-90);
                p.drawText(QRectF(0, -thickness, 44, thickness),
                           Qt::AlignLeft | Qt::AlignVCenter, text);
                p.restore();
            }
        }
    }

    if (m_hasPointer) {
        p.setPen(QPen(token("accent", QColor("#2f6fd0")), 1));
        const double px = pixelAt(m_pointer);
        if (m_orientation == Qt::Horizontal)
            p.drawLine(QPointF(px, 0), QPointF(px, thickness));
        else
            p.drawLine(QPointF(0, px), QPointF(thickness, px));
    }

    // JAN-509, and there is no edge drawn here any more. This widget used to
    // close itself with a `--border` rule down its canvas-facing side, and
    // JAN-461 kept it on the grounds that it was the only line inside the
    // canvas's own rect. That argument does not survive the fill above moving
    // to `--surface-toolbar`: the ruler is now the same surface as an icon bar,
    // and JAN-503 took the rules off those (*"remove the lines around the icon
    // bars... these are not part of a flat ui"*), so leaving this one would
    // make the ruler the single chrome bar in the window still wearing a rule.
    //
    // Nothing replaces it, because nothing has to. What this line separated was
    // the ruler from the desk, and the desk is held `Flat::DeskMinDL` off the
    // chrome by `Flat::deskColour` — on Jan's scheme #3d3d3d against the bars'
    // #282828, dL* 9.4, four times over the floor at which a step between two
    // large flat fields is visible. That is spec R1's tone step doing the work
    // it is there to do. The chrome-facing side of the block is drawn by
    // `--region-cap`, which `MainWindow::buildCanvasArea` holds back off the
    // ruler and which Jan asked for by name on JAN-361.
}

double Ruler::guidePositionFor(const QPointF &localPosition) const
{
    // The guide sits across the ruler, so its position is on the other axis —
    // and that axis belongs to the canvas, not to this widget. The two are
    // siblings rather than parent and child, so the mapping goes through the
    // screen: mapFrom() only works down a parent chain.
    const QPoint onScreen = const_cast<Ruler *>(this)->mapToGlobal(localPosition.toPoint());
    const QPoint inViewport = m_canvas->viewport()->mapFromGlobal(onScreen);
    const QPointF page = m_canvas->toPage(QPointF(inViewport));
    return m_orientation == Qt::Horizontal ? page.y() : page.x();
}

void Ruler::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    // Dragging off a ruler makes a ruler guide (§13.1). Qt grabs the mouse on
    // the press, so the rest of the drag arrives here even once the pointer is
    // over the canvas — which is where the guide actually goes.
    m_draggingGuide = true;
    Q_EMIT guideStarted(m_orientation, guidePositionFor(event->position()));
}

void Ruler::mouseMoveEvent(QMouseEvent *event)
{
    if (m_draggingGuide) {
        Q_EMIT guideDragged(guidePositionFor(event->position()));
        return;
    }
    const int pixel = m_orientation == Qt::Horizontal ? event->position().toPoint().x()
                                                      : event->position().toPoint().y();
    setPointerPosition(pageAt(pixel));
}

void Ruler::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_draggingGuide)
        return;
    m_draggingGuide = false;
    // Dropped back on the ruler: that is how a guide is thrown away.
    Q_EMIT guideDropped(rect().contains(event->position().toPoint()));
}

void Ruler::mouseDoubleClickEvent(QMouseEvent *)
{
    Q_EMIT originReset();
}

// ------------------------------------------------------------- ruler corner

RulerCorner::RulerCorner(CanvasView *canvas, QWidget *parent)
    : QToolButton(parent)
    , m_canvas(canvas)
{
    setCursor(Qt::SizeAllCursor);
}

void RulerCorner::mouseDoubleClickEvent(QMouseEvent *event)
{
    Q_EMIT originReset();
    // The base turns this into a second press, so its release is a second
    // click and the cursor switch the first click made is undone.
    QToolButton::mouseDoubleClickEvent(event);
}

void RulerCorner::mousePressEvent(QMouseEvent *event)
{
    m_pressed = event->position().toPoint();
    m_dragging = false;
    QToolButton::mousePressEvent(event);
}

void RulerCorner::mouseMoveEvent(QMouseEvent *event)
{
    if ((event->position().toPoint() - m_pressed).manhattanLength() > 3)
        m_dragging = true;
    if (m_dragging) {
        const QPoint inViewport = m_canvas->viewport()->mapFromGlobal(
            mapToGlobal(event->position().toPoint()));
        Q_EMIT originDragged(m_canvas->toPage(QPointF(inViewport)));
    }
    QToolButton::mouseMoveEvent(event);
}

void RulerCorner::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_dragging) {
        // A drag is not a click: releasing after one must not also reset the
        // origin that the drag just set.
        m_dragging = false;
        setDown(false);
        event->accept();
        return;
    }
    QToolButton::mouseReleaseEvent(event);
}
