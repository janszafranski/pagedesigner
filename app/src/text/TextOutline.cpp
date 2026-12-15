#include "TextOutline.h"

#include <QTransform>

namespace Text {

namespace {

/** Glyphs are outlined at sixteen units to the point and scaled back down,
 *  for exactly the reason TextLayout measures at the same oversample:
 *  `QFont::setPixelSize` takes an integer, so an 11.5pt face outlined at 1:1
 *  would come back as 12pt and the letters would not sit where the text they
 *  replace did. Sixteen is a power of two, so the division is exact and the
 *  outline is the same on every machine. */
constexpr double kOutlineScale = 16.0;

/** Winding, not even-odd. A glyph's counter — the hole in an `o` — is a
 *  subpath wound the other way round its outer one, which is what makes it a
 *  hole under this rule; and two letters that overlap, as they do in a script
 *  face or under tight tracking, stay solid instead of cancelling each other
 *  out where they cross. */
QPainterPath newOutline()
{
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    return path;
}

/** @a path scaled back down from the oversample, fill rule kept. */
QPainterPath toPoints(const QPainterPath &path)
{
    QPainterPath out =
        QTransform::fromScale(1.0 / kOutlineScale, 1.0 / kOutlineScale).map(path);
    out.setFillRule(Qt::WindingFill);
    return out;
}

/** @a text's glyphs added to @a path with their baseline origin at @a origin,
 *  in oversampled units. */
void addGlyphs(QPainterPath *path, const QString &text, const ResolvedChar &format,
               const QPointF &origin)
{
    if (text.isEmpty())
        return;
    path->addText(origin * kOutlineScale, format.font(kOutlineScale), text);
}

} // namespace

QPainterPath glyphOutline(const Line &line)
{
    QPainterPath big = newOutline();

    if (!line.marker.isEmpty())
        addGlyphs(&big, line.marker, line.markerFormat,
                  QPointF(line.markerX, line.baseline + line.markerFormat.baselineOffset()));

    for (const Item &item : line.items) {
        if (item.isSpace || item.isTab || !item.anchoredObject.isEmpty())
            continue;
        addGlyphs(&big, item.text, item.format,
                  QPointF(item.x, line.baseline + item.format.baselineOffset()));
    }

    return toPoints(big);
}

QPainterPath glyphOutline(const Result &result, const QString &frameId)
{
    QPainterPath all = newOutline();
    for (const FrameResult &frame : result.frames) {
        if (!frameId.isEmpty() && frame.frameId != frameId)
            continue;
        for (const Line &line : frame.lines)
            all.addPath(glyphOutline(line));
    }
    return all;
}

QPainterPath glyphOutline(const PathLayout &laid)
{
    QPainterPath all = newOutline();
    for (const PlacedGlyph &glyph : laid.glyphs) {
        QPainterPath one = newOutline();
        addGlyphs(&one, glyph.text, glyph.format, QPointF(0, 0));
        // The two steps the renderer draws a placed glyph with, in the same
        // order: to where the glyph goes, then turned to the path's tangent.
        // The rotation is about the glyph's own baseline origin, so it has to
        // come second.
        QTransform place;
        place.translate(glyph.position.x() * kOutlineScale,
                        glyph.position.y() * kOutlineScale);
        place.rotate(glyph.angle);
        all.addPath(place.map(one));
    }
    return toPoints(all);
}

} // namespace Text
