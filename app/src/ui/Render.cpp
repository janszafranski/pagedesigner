#include "Render.h"

#include "Filters.h"
#include "Paint.h"

#include "../Tokens.h"
#include "../pic/Mask.h"

#include <QPainter>
#include <QTextOption>
#include <QtMath>

#include <functional>

using Doc::ObjectType;
using Doc::PageObject;

namespace Render {

namespace {

QColor token(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

/** The overflow indicator and the chain arrows (View ▸ Text Flow
 *  Indicators). Declared here because paintObject draws it and it is screen
 *  furniture rather than part of the public interface. */
void paintFlowIndicator(QPainter &p, const Doc::Publication *publication, const PageObject &frame,
                        const Options &options);

} // namespace

QFont fontFor(const PageObject &o, double scale)
{
    QFont f(o.style.family);
    // Qt sizes fonts in points and scales them by the painter, so the font is
    // asked for at its real point size and the scale does the zoom.
    // setPointSizeF would re-apply the screen DPI on top of our own.
    f.setPixelSize(qMax(1, int(qRound(o.style.size * scale))));
    f.setBold(o.style.bold);
    f.setItalic(o.style.italic);
    f.setUnderline(o.style.underline);
    return f;
}

QRectF textRect(const PageObject &o)
{
    const double inset = qMax(0.0, o.style.inset);
    return o.box.normalized().adjusted(inset, inset, -inset, -inset);
}

QPointF Options::map(const QPointF &pagePoint) const
{
    return origin + pagePoint * scale;
}

QRectF Options::map(const QRectF &pageRect) const
{
    return QRectF(map(pageRect.topLeft()), map(pageRect.bottomRight())).normalized();
}


// ------------------------------------------------------------------- text ---
// Story text is drawn from the flow, line by line and item by item: the
// layout has already decided where every word goes, and drawing is only
// putting the ink down. Nothing here measures anything or decides a line
// break, which is what keeps the screen, the thumbnail and the printed page
// identical.

namespace {

/** The outline round the letters of @a text, drawn over the letters the
 *  painter has just filled (JAN-1106): Text Properties' outline colour and
 *  width. The width is in points, so it scales with the view as the type
 *  does. */
void strokeLetters(QPainter &p, const QPointF &origin, const QFont &font, const QString &text,
                   const Text::ResolvedChar &format, const Options &options)
{
    if (!format.hasOutline() || text.isEmpty())
        return;
    QPainterPath letters;
    letters.addText(origin, font, text);
    QPen pen(Ink::display(format.outline, options.ink), format.outlineWidth * options.scale);
    pen.setJoinStyle(Qt::RoundJoin);
    p.strokePath(letters, pen);
}

} // namespace

void paintLine(QPainter &p, const Text::Line &line, const Options &options)
{
    const double scale = options.scale;

    if (!line.marker.isEmpty()) {
        p.setPen(Ink::display(line.markerFormat.colour, options.ink));
        p.setFont(line.markerFormat.font(scale));
        p.drawText(options.map(QPointF(line.markerX,
                                       line.baseline + line.markerFormat.baselineOffset())),
                   line.marker);
    }

    for (const Text::Item &item : line.items) {
        if (!item.anchoredObject.isEmpty())
            continue; // the object draws itself, where placeAnchoredObjects put it
        if (item.text.isEmpty())
            continue;

        const QFont font = item.format.font(scale);
        const double baseline = line.baseline + item.format.baselineOffset();
        const QPointF origin = options.map(QPointF(item.x, baseline));

        if (item.isSpace || item.isTab) {
            if (options.formattingMarks) {
                // A space is a mid dot and a tab an arrow — the convention
                // every application that offers formatting marks uses.
                p.setPen(token("formatting-mark", QColor(120, 150, 190, 170)));
                p.setFont(font);
                p.drawText(origin, item.isTab ? QStringLiteral("\u2192")
                                              : QString(item.text.size(), QChar(0x00B7)));
            }
            continue;
        }

        // The highlight behind the text, before the text: the Character
        // panel's second swatch, and `X9` p. 94's "characters in text objects
        // can have a background fill".
        if (item.format.highlight.isSet()) {
            const QFontMetricsF metrics(font);
            const QRectF behind(origin.x(), origin.y() - metrics.ascent(),
                                item.width * scale, metrics.height());
            p.fillRect(behind, Ink::display(item.format.highlight, options.ink));
        }

        p.setPen(Ink::display(item.format.colour, options.ink));
        p.setFont(font);
        p.drawText(origin, item.text);
        strokeLetters(p, origin, font, item.text, item.format, options);

        // The decorations, drawn rather than asked of the font: the
        // specification lists seven underline styles and QFont has one.
        if (item.format.underline || item.format.strikethrough) {
            const QFontMetricsF metrics(font);
            QPen pen(Ink::display(item.format.colour, options.ink));
            pen.setWidthF(qMax(1.0, item.format.effectiveSize() * scale / 14.0));
            const double width = item.width * scale;
            if (item.format.underline
                && item.format.underlineStyle != Text::UnderlineStyle::None) {
                switch (item.format.underlineStyle) {
                case Text::UnderlineStyle::Dotted:
                    pen.setStyle(Qt::DotLine);
                    break;
                case Text::UnderlineStyle::Dashed:
                    pen.setStyle(Qt::DashLine);
                    break;
                case Text::UnderlineStyle::Thick:
                    pen.setWidthF(pen.widthF() * 2.0);
                    break;
                default:
                    break;
                }
                p.setPen(pen);
                const double y = origin.y() + metrics.underlinePos();
                if (item.format.underlineStyle == Text::UnderlineStyle::Wavy) {
                    // A wave, which is also what a misspelling is marked with.
                    QPainterPath wave;
                    const double step = qMax(1.5, 2.0 * scale);
                    wave.moveTo(origin.x(), y);
                    bool up = true;
                    for (double x = origin.x(); x < origin.x() + width; x += step) {
                        wave.lineTo(x + step, y + (up ? -step / 2.0 : step / 2.0));
                        up = !up;
                    }
                    p.strokePath(wave, pen);
                } else {
                    p.drawLine(QPointF(origin.x(), y), QPointF(origin.x() + width, y));
                    if (item.format.underlineStyle == Text::UnderlineStyle::Double) {
                        const double second = y + pen.widthF() * 2.0;
                        p.drawLine(QPointF(origin.x(), second),
                                   QPointF(origin.x() + width, second));
                    }
                }
            }
            if (item.format.strikethrough) {
                pen.setStyle(Qt::SolidLine);
                p.setPen(pen);
                const double y = origin.y() - metrics.strikeOutPos();
                p.drawLine(QPointF(origin.x(), y), QPointF(origin.x() + width, y));
            }
        }
    }

    if (line.hyphenated && options.formattingMarks) {
        // The hyphen itself is part of the item's text, drawn above. This
        // marks that it was put there by the hyphenator rather than typed.
        p.setPen(token("formatting-mark", QColor(120, 150, 190, 170)));
        const QPointF at = options.map(QPointF(line.x + line.width, line.baseline));
        p.drawLine(at + QPointF(1, -2), at + QPointF(1, 2));
    }

    if (options.formattingMarks && line.softBreak) {
        // A soft return: an arrow turning back on itself, which is the mark
        // for it. Drawn rather than set, so that it does not depend on the
        // line's own face having U+21B5 — the same reason the hyphenator's
        // mark above is two strokes and not a character. A person looking at
        // a multi-line address has to be able to see which of the breaks in
        // it started a new paragraph and which did not, and this is the half
        // of that distinction the pilcrow below is not.
        p.setPen(token("formatting-mark", QColor(120, 150, 190, 170)));
        const QPointF at = options.map(QPointF(line.x + line.width + 2, line.baseline));
        const double arm = qMax(3.0, line.ascent * 0.4 * scale);
        p.drawLine(at + QPointF(arm, -arm * 1.4), at + QPointF(arm, 0));
        p.drawLine(at + QPointF(arm, 0), at);
        p.drawLine(at, at + QPointF(arm * 0.45, -arm * 0.45));
        p.drawLine(at, at + QPointF(arm * 0.45, arm * 0.45));
    }

    if (options.formattingMarks && line.lastOfParagraph) {
        p.setPen(token("formatting-mark", QColor(120, 150, 190, 170)));
        p.setFont(line.markerFormat.font(scale));
        p.drawText(options.map(QPointF(line.x + line.width + 1, line.baseline)),
                   QStringLiteral("\u00B6"));
    }
}

void paintStory(QPainter &p, const Doc::Publication *publication, const PageObject &frame,
                const Options &options)
{
    if (!publication || frame.storyId.isEmpty())
        return;
    const Text::Result &result = publication->layoutFor(frame.storyId);
    const Text::FrameResult *mine = result.frame(frame.id);
    if (!mine)
        return;

    for (const Text::Line &line : mine->lines) {
        if (options.tagger)
            options.tagger->beginLine(frame, line);
        paintLine(p, line, options);
        if (options.tagger)
            options.tagger->endLine(frame);
    }

    // The footnotes and endnotes that landed in this frame (§14.43). Their
    // lines are ordinary `Text::Line`s in page coordinates, so the same
    // function draws them — which is why they reach the PDF, the print job,
    // the EPS and the page thumbnail without any of those four knowing that
    // notes exist. The rule above them is the one piece of ink the flow does
    // not express as a line of text.
    for (const Text::NoteColumn &strip : result.noteColumns) {
        if (strip.frameId != frame.id || strip.separator.isNull())
            continue;
        QPen rule(Ink::display(Ink::Colour::defaultInk(), options.ink));
        rule.setWidthF(qMax(0.3, strip.separatorThickness * options.scale));
        p.setPen(rule);
        p.setBrush(Qt::NoBrush);
        p.drawLine(QLineF(options.map(strip.separator.p1()),
                          options.map(strip.separator.p2())));
    }
    for (const Text::NotePlacement &note : result.notes) {
        if (note.frameId != frame.id)
            continue;
        for (const Text::Line &line : note.lines)
            paintLine(p, line, options);
    }

    // Spell-as-you-type. The caller does the checking and passes the ranges,
    // so drawing a page never runs a spell check — which matters at the scale
    // of a hundred-page book.
    if (!options.misspellings)
        return;
    const auto found = options.misspellings->constFind(frame.storyId);
    if (found == options.misspellings->cend())
        return;
    const Text::Story *story = publication->story(frame.storyId);
    if (!story)
        return;
    QPen pen(token("danger", QColor("#c0392b")));
    pen.setWidthF(qMax(1.0, options.scale));
    for (const auto &range : *found) {
        const Text::Range selection(story->fromOffset(range.first),
                                    story->fromOffset(range.first + range.second));
        for (const QRectF &rect : Text::selectionRects(result, selection, frame.id)) {
            QPainterPath wave;
            const QRectF mapped = options.map(rect);
            const double step = qMax(1.5, 2.0 * options.scale);
            const double y = mapped.bottom() - 1;
            wave.moveTo(mapped.left(), y);
            bool up = true;
            for (double x = mapped.left(); x < mapped.right(); x += step) {
                wave.lineTo(x + step, y + (up ? -step / 2.0 : step / 2.0));
                up = !up;
            }
            p.strokePath(wave, pen);
        }
    }
}

void paintPathText(QPainter &p, const Doc::Publication *publication, const PageObject &object,
                   const Options &options)
{
    if (!publication)
        return;
    // Where the letters sit is the model's answer, not the painter's: the
    // canvas, the thumbnail and Convert to Curves all have to agree about it.
    const Text::PathLayout laid = publication->pathTextLayout(object);
    if (laid.glyphs.isEmpty())
        return;

    const QRectF box = object.box.normalized();
    for (const Text::PlacedGlyph &glyph : laid.glyphs) {
        p.save();
        const QPointF at = options.map(box.topLeft() + glyph.position);
        p.translate(at);
        p.rotate(glyph.angle);
        p.setPen(Ink::display(glyph.format.colour, options.ink));
        const QFont font = glyph.format.font(options.scale);
        p.setFont(font);
        p.drawText(QPointF(0, 0), glyph.text);
        strokeLetters(p, QPointF(0, 0), font, glyph.text, glyph.format, options);
        p.restore();
    }
}

namespace {

void paintFlowIndicator(QPainter &p, const Doc::Publication *publication, const PageObject &frame,
                        const Options &options)
{
    const Text::Story *story = publication->storyForFrame(frame.id);
    if (!story)
        return;
    const QRectF v = options.map(frame.box.normalized());
    const int at = story->indexOfFrame(frame.id);
    const bool hasNext = at >= 0 && at + 1 < story->frames.size();
    const bool hasPrevious = at > 0;

    // The box at the bottom right says whether there is more text than this
    // frame holds: filled and red when it overflows with nowhere to go,
    // outlined with an arrow when the text carries on into another frame.
    const Text::Result &result = publication->layoutFor(frame.storyId);
    const Text::FrameResult *mine = result.frame(frame.id);
    const bool endsHere = mine && mine->to == story->end();
    const double size = 9.0;

    if (hasPrevious) {
        // An inbox mark at the top left: the text started somewhere else.
        const QRectF mark(v.left() - size - 1, v.top() - 1, size, size);
        p.setPen(QPen(token("accent", QColor("#2f6fd0")), 1));
        p.setBrush(token("surface", QColor("#f4f6f8")));
        p.drawRect(mark);
        p.drawLine(mark.center() + QPointF(-2, 0), mark.center() + QPointF(2, 0));
        p.drawLine(mark.center() + QPointF(0, -2), mark.center() + QPointF(2, 0));
        p.drawLine(mark.center() + QPointF(0, 2), mark.center() + QPointF(2, 0));
    }

    if (endsHere && !hasNext)
        return; // nothing more to say: the story ends in this frame

    const QRectF mark(v.right() + 1, v.bottom() - size, size, size);
    if (!endsHere && !hasNext) {
        // The overflow indicator (parity E). Red and filled, because text
        // nobody can see is the single most expensive mistake in a DTP
        // publication and the whole point of having an indicator.
        p.setPen(QPen(token("danger", QColor("#c0392b")), 1));
        p.setBrush(token("danger", QColor("#c0392b")));
        p.drawRect(mark);
        p.setPen(QPen(Qt::white, 1));
        p.drawLine(mark.center() + QPointF(-2, -2), mark.center() + QPointF(2, 2));
        p.drawLine(mark.center() + QPointF(2, -2), mark.center() + QPointF(-2, 2));
    } else {
        p.setPen(QPen(token("accent", QColor("#2f6fd0")), 1));
        p.setBrush(token("surface", QColor("#f4f6f8")));
        p.drawRect(mark);
        p.setPen(QPen(token("accent", QColor("#2f6fd0")), 1));
        p.drawLine(mark.center() + QPointF(-2, 0), mark.center() + QPointF(2, 0));
        p.drawLine(mark.center() + QPointF(0, -2), mark.center() + QPointF(2, 0));
        p.drawLine(mark.center() + QPointF(0, 2), mark.center() + QPointF(2, 0));
    }
}

/** A picture under a mesh warp, cell by cell.
 *
 *  Warping pixels properly means resampling the whole image through the mesh,
 *  which is a filter and not a draw. One affine map per mesh cell is what a
 *  drawing application actually does: with a 4 × 4 mesh that is sixteen
 *  quadrilaterals, each exactly right at its corners and linear in between,
 *  and the seams fall where the mesh's own facets do. */
void drawWarpedImage(QPainter &p, const QImage &img, const QRectF &source, const QRectF &v,
                     const PageObject &o)
{
    const Doc::Mesh &mesh = o.mesh;
    const QSizeF local = o.box.normalized().size();
    if (local.isEmpty() || mesh.columns <= 0 || mesh.rows <= 0)
        return;
    const double sx = v.width() / local.width();
    const double sy = v.height() / local.height();

    for (int r = 0; r < mesh.rows; ++r) {
        for (int c = 0; c < mesh.columns; ++c) {
            const double u0 = double(c) / mesh.columns;
            const double u1 = double(c + 1) / mesh.columns;
            const double v0 = double(r) / mesh.rows;
            const double v1 = double(r + 1) / mesh.rows;

            QPolygonF destination;
            const QPointF corners[4] = {
                QPointF(u0 * local.width(), v0 * local.height()),
                QPointF(u1 * local.width(), v0 * local.height()),
                QPointF(u1 * local.width(), v1 * local.height()),
                QPointF(u0 * local.width(), v1 * local.height()),
            };
            for (const QPointF &corner : corners) {
                const QPointF warped = Doc::warpPoint(mesh, local, corner);
                destination << QPointF(v.left() + warped.x() * sx, v.top() + warped.y() * sy);
            }

            QPolygonF from;
            from << QPointF(source.left() + source.width() * u0,
                            source.top() + source.height() * v0)
                 << QPointF(source.left() + source.width() * u1,
                            source.top() + source.height() * v0)
                 << QPointF(source.left() + source.width() * u1,
                            source.top() + source.height() * v1)
                 << QPointF(source.left() + source.width() * u0,
                            source.top() + source.height() * v1);

            QTransform map;
            if (!QTransform::quadToQuad(from, destination, map))
                continue;
            QPainterPath cell;
            cell.addPolygon(destination);
            cell.closeSubpath();
            p.save();
            p.setClipPath(cell, Qt::IntersectClip);
            p.setWorldTransform(map, true);
            p.drawImage(QPointF(0, 0), img);
            p.restore();
        }
    }
}

} // namespace

namespace {

/** The object's own appearance: its fill, its line and its content, drawn at
 *  @a v in the painter's coordinates with the painter already carrying the
 *  object's rotation, shear and flips.
 *
 *  Split out from paintObject() because the effects need it drawn into a layer
 *  of their own rather than straight onto the page — and because the object's
 *  own appearance is a different subject from what is done to it afterwards.
 */
void paintContent(QPainter &p, const Doc::Publication *publication, const PageObject &o,
                  const Options &options, const QRectF &v)
{
    const double scale = options.scale;

    // The object's fill and its line, through the colour pipeline (parity H).
    // The fill becomes a brush — solid, gradient or bitmap, with its own
    // on-canvas path — and the line is drawn by Paint::strokePath(), which
    // knows about the stroke alignment, the dash patterns, the double and
    // calligraphic styles and the two line endings. Neither is a QColor until
    // it reaches those two functions.
    const QBrush brush = Paint::brushFor(o.fill, v, options.ink, publication);
    const bool hasFill = o.fill.isSet();
    const bool hasLine = o.line.isSet();
    // Kept for the branches that only ask "is there a line": the picture, the
    // QR code and the text frame draw their own rectangle round themselves.
    QPen pen = hasLine ? Paint::penFor(o.line, v, options.ink, scale, publication)
                       : QPen(Qt::NoPen);
    p.setPen(Qt::NoPen);
    p.setBrush(hasFill ? brush : QBrush(Qt::NoBrush));

    // The shape of a shape, in one place: its own outline scaled into the
    // painter's coordinates. A rectangle, an ellipse, a Smart Shape and a
    // curve differ only in the path they produce, and the crop outline and the
    // mesh warp are already in it (PageObject::localPath()).
    const auto shapePath = [&o, &v, scale] {
        QPainterPath path = o.localPath();
        QTransform t;
        t.translate(v.left(), v.top());
        t.scale(scale, scale);
        return t.map(path);
    };
    const auto stroke = [&p, &o, &v, &options, scale, publication](const QPainterPath &path) {
        Paint::strokePath(p, path, o.line, v, options.ink, scale, publication);
    };

    switch (o.type) {
    case ObjectType::Rectangle: {
        QPainterPath path;
        if (o.cornerRadius > 0 || o.mesh.isOn() || !o.clip.isEmpty())
            path = shapePath();
        else
            path.addRect(v);
        if (hasFill)
            p.fillPath(path, brush);
        if (hasLine)
            stroke(path);
        break;
    }
    case ObjectType::Ellipse: {
        QPainterPath path;
        if (o.mesh.isOn() || !o.clip.isEmpty())
            path = shapePath();
        else
            path.addEllipse(v);
        if (hasFill)
            p.fillPath(path, brush);
        if (hasLine)
            stroke(path);
        break;
    }
    case ObjectType::SmartShape: {
        const QPainterPath path = shapePath();
        if (hasFill)
            p.fillPath(path, brush);
        if (hasLine)
            stroke(path);
        break;
    }
    case ObjectType::Curves: {
        // An open curve with a fill is filled as though it were closed — which
        // is what every drawing application does and what makes a half-drawn
        // shape usable before it is finished. A curve with neither fill nor
        // line is still drawn, as a hairline: a stroke being edited has to be
        // visible before it has been given a colour.
        const QPainterPath path = shapePath();
        if (hasFill)
            p.fillPath(path, brush);
        // A curve with no line *colour* and no fill is still drawn: a stroke
        // being edited has to be visible before it has been given a colour.
        // A curve whose line style is None is not — that is the user saying
        // there is no line, which is a different thing from not having chosen
        // one yet.
        if (hasLine || (!hasFill && o.line.style != Ink::LineStyle::None)) {
            Ink::Stroke line = o.line;
            if (!hasLine) {
                line = Ink::Stroke::solidRgb(token("fill-path", QColor("#1b2026")),
                                             qMax(0.25, o.line.width));
            }
            line.cap = Qt::RoundCap;
            line.join = Qt::RoundJoin;
            Paint::strokePath(p, path, line, v, options.ink, scale, publication);
        }
        break;
    }
    case ObjectType::Line: {
        QPainterPath path;
        if (o.mesh.isOn()) {
            path = shapePath();
        } else {
            path.moveTo(v.topLeft());
            path.lineTo(v.bottomRight());
        }
        // A line with no colour is still a line: it is drawn in the default
        // ink rather than not at all, which is what the drawing tools' own
        // default already is. A line style of None still draws nothing.
        if (o.line.style == Ink::LineStyle::None)
            break;
        Ink::Stroke line = o.line;
        if (!hasLine)
            line = Ink::Stroke::solidRgb(token("fill-path", QColor("#1b2026")),
                                         qMax(0.25, o.line.width));
        Paint::strokePath(p, path, line, v, options.ink, scale, publication);
        break;
    }

    case ObjectType::Pdf:
        // PDF pass-through (parity C): the PDF writer takes a placed PDF as
        // the vector form it is, here, in paint order — so what is over it
        // stays over it. A handler that returns false, and the canvas, which
        // sets none, fall through to the raster below.
        if (o.type == ObjectType::Pdf && options.passThrough && options.passThrough(p, o, v))
            break;
        Q_FALLTHROUGH();
    case ObjectType::Picture: {
        // The picture, decoded through the store: cut out, filtered and
        // straightened, and at no more than the pixels this draw can show. A
        // thumbnail asks for 64 pixels and gets 64 pixels decoded, which is
        // what makes the Pages panel's strip redraw instantly on a page full
        // of photographs (docs/STACK.md's third reason for Qt).
        const QSize hint = v.size().toSize() * 2;
        const QImage img = Doc::pictureImage(publication, o, hint);
        const bool shaped = !o.shapeId.isEmpty() || !o.clip.isEmpty() || o.mesh.isOn();

        // The frame's fill goes down first, under the picture: it is what shows
        // through a transparent PNG or a cut-out, and what an empty frame is
        // filled with. Without it Fill on a picture did nothing at all (JAN-983,
        // Jan's PAGE-7 — the same fault Python fixed in JAN-754).
        if (hasFill) {
            QPainterPath frame;
            if (shaped)
                frame = shapePath();
            else
                frame.addRect(v);
            p.fillPath(frame, brush);
        }

        if (img.isNull()) {
            // An empty frame says so, rather than being a blank rectangle with
            // nothing to explain it. Preflight (section J) will flag it too.
            // It is drawn in its own shape, because the whole point of §9.16's
            // fourteen frame shapes is choosing one before there is a picture
            // to put in it. A frame with a fill keeps it rather than being
            // greyed over.
            p.setBrush(hasFill ? QBrush(Qt::NoBrush)
                               : QBrush(token("surface-sunken", QColor("#eef1f4"))));
            if (shaped)
                p.drawPath(shapePath());
            else
                p.drawRect(v);
            p.setPen(token("text-muted", QColor("#5a646f")));
            if (shaped)
                p.setClipPath(shapePath());
            p.drawLine(v.topLeft(), v.bottomRight());
            p.drawLine(v.topRight(), v.bottomLeft());
            if (shaped)
                p.setClipping(false);
        } else {
            // Where the picture goes is Pic::contentRect()'s answer and not
            // this function's: the scaling mode, the alignment, the pan, the
            // zoom and both square-crop modes all live there, so what the
            // renderer draws and what §9.17's controls say cannot disagree
            // (parity G).
            const QSizeF natural = Doc::pictureNaturalSize(publication, o);
            const QRectF local =
                Pic::contentRect(QRectF(QPointF(0, 0), o.box.normalized().size()), natural,
                                 o.picture);
            const QRectF destination(options.map(o.box.normalized().topLeft() + local.topLeft()),
                                     QSizeF(local.width() * scale, local.height() * scale));

            const double feather = o.picture.cropFeather * scale;
            if (feather >= 1.0) {
                // §9.18's and §9.19's Feather: the crop's edge softened rather
                // than cut. Done by compositing the picture through a blurred
                // mask of its own outline, which is the only way to get a soft
                // edge — a clip path is a yes-or-no answer per pixel, however
                // antialiased it is.
                const QRect bounds = v.toAlignedRect().adjusted(
                    -int(feather) - 2, -int(feather) - 2, int(feather) + 2, int(feather) + 2);
                QImage layer(bounds.size(), QImage::Format_ARGB32_Premultiplied);
                if (!layer.isNull()) {
                    layer.fill(Qt::transparent);
                    QPainter lp(&layer);
                    lp.setRenderHint(QPainter::SmoothPixmapTransform, true);
                    lp.translate(-bounds.topLeft());
                    lp.drawImage(destination, img, QRectF(0, 0, img.width(), img.height()));
                    lp.end();

                    QImage mask(bounds.size(), QImage::Format_Grayscale8);
                    mask.fill(0);
                    {
                        QImage shape(bounds.size(), QImage::Format_ARGB32_Premultiplied);
                        shape.fill(Qt::transparent);
                        QPainter sp(&shape);
                        sp.setRenderHint(QPainter::Antialiasing, true);
                        sp.translate(-bounds.topLeft());
                        sp.setPen(Qt::NoPen);
                        sp.setBrush(Qt::white);
                        sp.drawPath(shapePath());
                        sp.end();
                        for (int y = 0; y < bounds.height(); ++y) {
                            const QRgb *in =
                                reinterpret_cast<const QRgb *>(shape.constScanLine(y));
                            uchar *out = mask.scanLine(y);
                            for (int x = 0; x < bounds.width(); ++x)
                                out[x] = uchar(qAlpha(in[x]));
                        }
                    }
                    Pic::featherMask(mask, int(qRound(feather)));

                    for (int y = 0; y < bounds.height(); ++y) {
                        QRgb *line = reinterpret_cast<QRgb *>(layer.scanLine(y));
                        const uchar *m = mask.constScanLine(y);
                        for (int x = 0; x < bounds.width(); ++x) {
                            const int a = m[x];
                            if (a == 255)
                                continue;
                            // Premultiplied, so every channel scales with the
                            // alpha.
                            line[x] = qRgba(qRed(line[x]) * a / 255, qGreen(line[x]) * a / 255,
                                            qBlue(line[x]) * a / 255,
                                            qAlpha(line[x]) * a / 255);
                        }
                    }
                    p.drawImage(bounds.topLeft(), layer);
                }
            } else {
                p.save();
                if (!o.clip.isEmpty() || o.mesh.isOn() || !o.shapeId.isEmpty())
                    p.setClipPath(shapePath());
                else
                    p.setClipRect(v);
                if (o.mesh.isOn() && o.mesh.warpFills)
                    drawWarpedImage(p, img, QRectF(0, 0, img.width(), img.height()), v, o);
                else
                    p.drawImage(destination, img, QRectF(0, 0, img.width(), img.height()));
                p.restore();
            }
            if (hasLine) {
                QPainterPath outline;
                if (!o.shapeId.isEmpty())
                    outline = shapePath();
                else
                    outline.addRect(v);
                stroke(outline);
            }
        }
        break;
    }

    case ObjectType::QrCode: {
        // Generated, not placed: the modules come from what the code says, so
        // a QR code in a publication is as editable as a paragraph and as
        // sharp as the page it prints on (`X9` p. 91).
        const Pic::QrCode code = o.qr.code();
        const double side = qMin(v.width(), v.height());
        const QRectF square(v.center() - QPointF(side / 2, side / 2), QSizeF(side, side));
        const QColor background = Ink::display(o.qr.background, options.ink);
        if (background.isValid()) {
            p.setPen(Qt::NoPen);
            p.setBrush(background);
            p.drawRect(square);
        }
        if (!code.isValid()) {
            // Empty, or too much content to fit: said rather than drawn as a
            // blank square, which would read as a working code.
            p.setPen(token("text-muted", QColor("#5a646f")));
            p.setBrush(Qt::NoBrush);
            p.drawRect(square);
            if (options.frameEdges) {
                p.drawLine(square.topLeft(), square.bottomRight());
                p.drawLine(square.topRight(), square.bottomLeft());
            }
            break;
        }
        p.save();
        p.translate(square.topLeft());
        p.setPen(Qt::NoPen);
        const QColor foreground = Ink::display(o.qr.foreground, options.ink);
        p.setBrush(foreground.isValid() ? foreground : QColor(Qt::black));
        p.drawPath(Pic::qrPath(code, side, o.qr.quietZone));
        p.restore();
        if (hasLine) {
            QPainterPath outline;
            outline.addRect(v);
            stroke(outline);
        }
        break;
    }

    case ObjectType::Table:
    case ObjectType::Calendar:
        // A table's fills and rules are its cells' own, so the object's fill
        // and line are not drawn round it: one would print behind every cell
        // and the other would double the outer border. Drawn in
        // RenderContent.cpp (parity F).
        paintTable(p, publication, o, options);
        break;

    case ObjectType::Chart:
        if (hasFill)
            p.fillRect(v, brush);
        paintChart(p, publication, o, options);
        if (hasLine) {
            QPainterPath outline;
            outline.addRect(v);
            stroke(outline);
        }
        break;

    case ObjectType::Connector:
        paintConnector(p, publication, o, options);
        break;

    case ObjectType::TextFrame:
    case ObjectType::ArtisticText: {
        // A text frame's own background: a solid colour, a gradient or a
        // bitmap, exactly as a shape's (`X9` p. 94 — "text frames and table
        // cells can have a background fill independent of the characters they
        // contain").
        if (hasFill)
            p.fillRect(v, brush);
        if (o.type == ObjectType::TextFrame && options.frameEdges) {
            // The frame itself is a guide, not ink: visible on screen, never
            // on the press. The same convention as a margin.
            QPen frame(token("frame-edge", QColor("#9aa4af")));
            frame.setWidth(1);
            frame.setStyle(Qt::DotLine);
            p.setPen(frame);
            p.setBrush(Qt::NoBrush);
            p.drawRect(v);
        }
        if (hasLine) {
            QPainterPath outline;
            outline.addRect(v);
            stroke(outline);
        }

        p.save();
        // Frame text is clipped to its frame; artistic text is artwork and
        // overhangs its box as it pleases, which is what makes it artistic
        // rather than a frame with no border.
        if (o.type == ObjectType::TextFrame)
            p.setClipRect(v);

        if (!o.storyId.isEmpty() && publication) {
            if (o.path.isOn())
                paintPathText(p, publication, o, options);
            else
                paintStory(p, publication, o, options);
        } else {
            // A field object, or an object out of a file written before
            // stories existed. Its string belongs to the object and its one
            // TextStyle is all the formatting there is.
            const QString content = o.field != Doc::Field::None && publication
                ? publication->fieldText(o.field, options.pageIndex)
                : o.text;
            if (!content.isEmpty()) {
                p.setPen(Ink::display(o.style.colour, options.ink));
                p.setFont(fontFor(o, scale));
                QTextOption option(o.style.align | Qt::AlignTop);
                option.setWrapMode(o.type == ObjectType::TextFrame ? QTextOption::WordWrap
                                                                   : QTextOption::NoWrap);
                p.drawText(options.map(textRect(o)), content, option);
            }
        }
        p.restore();

        if (o.type == ObjectType::TextFrame && options.flowIndicators && options.frameEdges
            && publication && !o.storyId.isEmpty())
            paintFlowIndicator(p, publication, o, options);
        break;
    }
    }

}

} // namespace

void paintObject(QPainter &p, const Doc::Publication *publication, const PageObject &o,
                 const Options &options)
{
    const double scale = options.scale;
    const QRectF v = options.map(o.box.normalized());

    Options opts = options;
    // The colour context, taken from the publication unless the caller has
    // already supplied one. Every colour this object draws with resolves
    // through it (parity H).
    if (!opts.ink.palette && publication)
        opts.ink = publication->inkContext();

    p.save();
    if (o.opacity < 1.0)
        p.setOpacity(qBound(0.0, o.opacity, 1.0));
    // Rotation, shear and the two flips, about the object's centre. They are
    // put on the painter rather than baked into each shape so that text and
    // pictures turn with the outline rather than needing their own arithmetic
    // (the object's own PageObject::transform() is the same thing in page
    // coordinates, and the hit test uses that one).
    {
        const bool turned = !qFuzzyIsNull(o.rotation);
        const bool sheared = !qFuzzyIsNull(o.shearX) || !qFuzzyIsNull(o.shearY);
        if (turned || sheared || o.flipH || o.flipV) {
            p.translate(v.center());
            if (turned)
                p.rotate(o.rotation);
            if (sheared)
                p.shear(qTan(qDegreesToRadians(qBound(-89.0, o.shearX, 89.0))),
                        qTan(qDegreesToRadians(qBound(-89.0, o.shearY, 89.0))));
            if (o.flipH || o.flipV)
                p.scale(o.flipH ? -1 : 1, o.flipV ? -1 : 1);
            p.translate(-v.center());
        }
    }

    // The photo border's inner half, under the object's contents (`X5` p. 197).
    Paint::paintBorder(p, o.border, v, scale, opts.ink, true, publication);

    // Does this object need a layer of its own? Three things want one: the
    // filter effects, a transparency that varies across the object, and a
    // blend mode. Everything else is drawn straight onto the page, which is
    // both faster and sharper — a layer is resampled when the object is
    // rotated and the page is not.
    const bool varying = o.transparency.isSet()
        && o.transparency.type != Ink::FillType::None
        && o.transparency.type != Ink::FillType::Solid;
    const bool blended = o.transparency.blend != Ink::BlendMode::Normal
        && !Paint::isNonSeparable(o.transparency.blend);
    const bool effects = o.effects.isActive();

    if (!varying && !blended && !effects) {
        if (o.transparency.type == Ink::FillType::Solid)
            p.setOpacity(p.opacity() * qBound(0.0, o.transparency.opacity(), 1.0));
        paintContent(p, publication, o, opts, v);
    } else {
        // The layer: the object's box, grown by how far its effects reach and
        // by its border, rounded out to whole pixels.
        QMarginsF room = Filters::reach(o.effects, scale);
        if (const Doc::Effect *reflection =
                o.effects.effect(Doc::EffectKind::Reflection)) {
            if (reflection->on && o.effects.on)
                room.setBottom(room.bottom() + v.height() * qBound(0.0, reflection->size, 1.0)
                               + reflection->offsetY * scale + reflection->blur * scale);
        }
        const QRectF grown = v.marginsAdded(room);
        const QRect area = grown.toAlignedRect();
        QImage layer(area.size(), QImage::Format_ARGB32_Premultiplied);
        if (layer.isNull()) {
            paintContent(p, publication, o, opts, v);
        } else {
            layer.fill(Qt::transparent);
            {
                QPainter lp(&layer);
                lp.setRenderHints(p.renderHints());
                lp.translate(-area.topLeft());
                paintContent(lp, publication, o, opts, v);
            }

            if (effects) {
                QRectF localBox = v;
                localBox.translate(-area.topLeft());
                layer = Filters::apply(layer, localBox, o.effects, opts.ink, scale,
                                       publication);
            }

            // The transparency, as a mask over the object's own box: the same
            // gradient types as a fill, applied to opacity (`X9` p. 106).
            if (varying) {
                const QImage mask = Paint::transparencyMask(
                    o.transparency, v.size().toSize(), v, publication);
                if (!mask.isNull()) {
                    const QPoint offset = v.topLeft().toPoint() - area.topLeft();
                    for (int y = 0; y < layer.height(); ++y) {
                        QRgb *line = reinterpret_cast<QRgb *>(layer.scanLine(y));
                        const int my = qBound(0, y - offset.y(), mask.height() - 1);
                        const uchar *m = mask.constScanLine(my);
                        for (int x = 0; x < layer.width(); ++x) {
                            const int mx = qBound(0, x - offset.x(), mask.width() - 1);
                            const int a = m[mx];
                            if (a == 255)
                                continue;
                            // Premultiplied, so every channel scales with it.
                            line[x] = qRgba(qRed(line[x]) * a / 255,
                                            qGreen(line[x]) * a / 255,
                                            qBlue(line[x]) * a / 255,
                                            qAlpha(line[x]) * a / 255);
                        }
                    }
                }
            } else if (o.transparency.type == Ink::FillType::Solid) {
                p.setOpacity(p.opacity() * qBound(0.0, o.transparency.opacity(), 1.0));
            }

            p.save();
            p.setCompositionMode(Paint::compositionFor(o.transparency.blend));
            p.drawImage(area.topLeft(), layer);
            p.restore();
        }
    }

    // The rest of the border, over the contents.
    Paint::paintBorder(p, o.border, v, scale, opts.ink, false, publication);

    if (options.masterTint) {
        // Objects from the master read as background: washed, and not
        // selectable from the page (UI spec §13.4).
        p.setPen(Qt::NoPen);
        p.setBrush(token("master-tint", QColor(47, 111, 208, 18)));
        p.drawRect(v);
    }
    p.restore();
}

void paintPage(QPainter &p, const Doc::Publication *publication, int pageIndex,
               const Options &options)
{
    if (!publication)
        return;

    // The master's objects first, then the page's own on top of them.
    if (options.showMaster) {
        for (const PageObject &o : publication->masterObjectsForPage(pageIndex)) {
            if (o.hidden || options.skip.contains(o.id))
                continue;
            if (options.tagger)
                options.tagger->beginObject(o, true);
            paintObject(p, publication, o, options);
            if (options.tagger)
                options.tagger->endObject(o);
        }
    }

    Options pageOptions = options;
    pageOptions.masterTint = false;
    for (const PageObject &o : publication->objectsInPaintOrder(pageIndex)) {
        if (o.hidden || options.skip.contains(o.id))
            continue;
        if (options.tagger)
            options.tagger->beginObject(o, false);
        paintObject(p, publication, o, pageOptions);
        if (options.tagger)
            options.tagger->endObject(o);
    }
}

namespace {

QImage renderSheet(const Doc::Publication *publication, const QSize &size,
                   const std::function<void(QPainter &, const Options &)> &body)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    if (!publication || size.isEmpty())
        return image;

    const Doc::PageSetup setup = publication->setup();
    if (setup.width <= 0 || setup.height <= 0)
        return image;

    const double scale =
        qMin(size.width() / setup.width, size.height() / setup.height);
    const QSizeF paper(setup.width * scale, setup.height * scale);

    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const QRectF sheet(QPointF((size.width() - paper.width()) / 2.0,
                               (size.height() - paper.height()) / 2.0),
                       paper);
    p.setPen(Qt::NoPen);
    p.setBrush(token("page", QColor("#ffffff")));
    p.drawRect(sheet);

    Options options;
    options.scale = scale;
    options.origin = sheet.topLeft();
    // A thumbnail is a picture of the printed page: no frame edges, no
    // guides, nothing that is only on the screen.
    options.frameEdges = false;
    p.setClipRect(sheet);
    body(p, options);
    p.setClipping(false);

    p.setPen(QPen(token("border-strong", QColor("#b4bcc5")), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(sheet.adjusted(0, 0, -1, -1));
    return image;
}

} // namespace

void paintMasterObjects(QPainter &p, const Doc::Publication *publication,
                        const QString &masterId, const Options &options)
{
    const Doc::Master *m = publication ? publication->master(masterId) : nullptr;
    if (!m)
        return;
    Options o = options;
    o.masterTint = false;
    o.pageIndex = -1; // a master has no page number of its own
    for (const PageObject &object : m->objects) {
        if (object.hidden || o.skip.contains(object.id))
            continue;
        paintObject(p, publication, object, o);
    }
}

QImage thumbnail(const Doc::Publication *publication, int pageIndex, const QSize &size)
{
    return renderSheet(publication, size, [&](QPainter &p, const Options &options) {
        Options o = options;
        o.pageIndex = pageIndex;
        paintPage(p, publication, pageIndex, o);
    });
}

QImage slide(const Doc::Publication *publication, int pageIndex, const QSize &size)
{
    if (!publication || size.isEmpty() || pageIndex < 0 || pageIndex >= publication->pageCount())
        return {};
    const Doc::PageSetup setup = publication->setup();
    if (setup.width <= 0 || setup.height <= 0)
        return {};
    const double scale = qMin(size.width() / setup.width, size.height() / setup.height);
    const QSize paper(qMax(1, qRound(setup.width * scale)), qMax(1, qRound(setup.height * scale)));

    QImage image(paper, QImage::Format_ARGB32_Premultiplied);
    // A slide is paper, whatever the theme calls the page on the canvas.
    image.fill(Qt::white);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setClipRect(QRect(QPoint(), paper));
    Options o;
    o.scale = scale;
    o.pageIndex = pageIndex;
    o.frameEdges = false;
    o.flowIndicators = false;
    paintPage(p, publication, pageIndex, o);
    return image;
}

QImage masterThumbnail(const Doc::Publication *publication, const QString &masterId,
                       const QSize &size)
{
    return renderSheet(publication, size, [&](QPainter &p, const Options &options) {
        paintMasterObjects(p, publication, masterId, options);
    });
}

} // namespace Render
