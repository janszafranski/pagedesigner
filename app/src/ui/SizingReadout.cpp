#include "SizingReadout.h"

#include "../Tokens.h"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QWidget>

#include <algorithm>

namespace {

QColor token(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

/** Where one label goes: centred on (@a cx, @a cy), then nudged back inside
 *  @a bounds if that put it off the edge of the viewport — a readout you have
 *  to scroll the window to see is worse than no readout. */
QRectF chipFor(const QFontMetricsF &fm, const QString &text, double cx, double cy,
               const QRectF &bounds)
{
    const double w = fm.horizontalAdvance(text) + SizingReadout::kPad * 2;
    const double h = fm.height() + SizingReadout::kPad;
    QRectF r(cx - w / 2, cy - h / 2, w, h);
    if (r.right() > bounds.right())
        r.moveRight(bounds.right());
    if (r.left() < bounds.left())
        r.moveLeft(bounds.left());
    if (r.bottom() > bounds.bottom())
        r.moveBottom(bounds.bottom());
    if (r.top() < bounds.top())
        r.moveTop(bounds.top());
    return r;
}

/** The drawing both readouts are: @a along on the bottom edge of @a box,
 *  @a beside down its right edge, in the host's own pixels and in the small
 *  font. Returns false for a click-sized box, which is drawn as nothing. */
bool drawEdges(QPainter &p, const QWidget *host, const QRectF &box, const QString &along,
               const QString &beside)
{
    const QRectF r = box.normalized();
    if (r.width() < SizingReadout::kMinPx && r.height() < SizingReadout::kMinPx)
        return false;

    const QFont font = SizingReadout::readoutFont(host);
    const QFontMetricsF fm(font);
    // The chip is the selection's own colour, so the two labels read as part of
    // the box they are measuring rather than as a third thing on the canvas.
    QColor chip = token("selection", QColor("#2f6fd0"));
    chip.setAlpha(230);
    const QColor ink = token("handle-fill", QColor("#ffffff"));

    // What counts as on screen. `host` is the canvas's viewport, which is
    // exactly the part of the page a person can see — so unlike the collection's
    // Python kit, which is handed a canvas widget the size of the whole document
    // inside a scroll area, there is no parent to intersect with here.
    const QRectF bounds(host->rect());

    p.save();
    // A no-op as the canvas paints today, because `CanvasView` converts page
    // points to viewport pixels itself and never scales the painter. It is here
    // so that it stays a no-op: the box is documented to arrive in the host's
    // pixels, and this is what makes that true of the labels as well.
    p.resetTransform();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setFont(font);
    p.setClipping(false);

    // The horizontal reading along the bottom edge, the vertical down the
    // right: each label sits outside the edge whose axis it is reporting.
    const QRectF places[2] = {
        chipFor(fm, along, r.center().x(),
                r.bottom() + SizingReadout::kGap + (fm.height() + SizingReadout::kPad) / 2,
                bounds),
        chipFor(fm, beside,
                r.right() + SizingReadout::kGap
                    + (fm.horizontalAdvance(beside) + SizingReadout::kPad * 2) / 2,
                r.center().y(), bounds),
    };
    const QString texts[2] = {along, beside};
    for (int i = 0; i < 2; ++i) {
        p.setPen(Qt::NoPen);
        p.setBrush(chip);
        p.drawRoundedRect(places[i], 2, 2);
        p.setPen(ink);
        p.drawText(places[i], Qt::AlignCenter, texts[i]);
    }
    p.restore();
    return true;
}

} // namespace

namespace SizingReadout {

QString readoutLength(double value, Units::Unit unit)
{
    const int decimals = unit == Units::Unit::Pixels ? 0 : 1;
    return QString::number(value, 'f', decimals) + QLatin1Char(' ') + Units::suffix(unit);
}

QFont readoutFont(const QWidget *host)
{
    QFont f = host->font();
    double pt = f.pointSizeF();
    if (pt <= 0) // a pixel-sized font has no point size
        pt = kPointMin + kPointDrop;
    f.setPointSizeF(std::max(kPointMin, pt - kPointDrop));
    f.setBold(false);
    f.setItalic(false);
    return f;
}

void drawSize(QPainter &p, const QWidget *host, const QRectF &box, double across, double down,
              Units::Unit unit, QString *along, QString *beside)
{
    // The horizontal length along the bottom edge, the vertical down the right:
    // each label sits outside the edge whose length it is reporting.
    const QString bottom = readoutLength(across, unit);
    const QString right = readoutLength(down, unit);
    if (!drawEdges(p, host, box, bottom, right))
        return;
    if (along)
        *along = bottom;
    if (beside)
        *beside = right;
}

void drawPosition(QPainter &p, const QWidget *host, const QRectF &box, double x, double y,
                  Units::Unit unit, QString *along, QString *beside)
{
    // X along the bottom and Y down the right: the same axis on the same edge
    // as when the box is being sized.
    const QString bottom = readoutLength(x, unit);
    const QString right = readoutLength(y, unit);
    if (!drawEdges(p, host, box, bottom, right))
        return;
    if (along)
        *along = bottom;
    if (beside)
        *beside = right;
}

} // namespace SizingReadout
