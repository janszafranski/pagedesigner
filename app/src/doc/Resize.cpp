#include "Publication.h"

#include <QSet>

// File ▸ Resize Publication (JAN-1082): the same design on another size of
// page. Publication's fourth file, after Arrange.cpp and TextFlow.cpp — the
// same class, split by subject. Like the rest it emits no undo entry of its
// own; the caller wraps it in UndoStack::begin() and commit().
namespace Doc {

namespace {

/** How close to an edge counts as "on" it — a background drawn by hand to
 *  the page edge is rarely exactly on it. */
constexpr double kEdge = 1.0;

/** Which ways @a o reaches right across the page. An unturned rectangle from
 *  the left edge to the right one is a band, and one that also runs top to
 *  bottom is a background; both are stretched along the axes they span,
 *  because one scaled and centred would stop short of the page edge it was
 *  drawn to. A picture is stretched only when it is the whole background:
 *  a picture frame that is a band may well be artwork with words in it, and
 *  widening the frame would crop them (the cover's banner, JAN-1082).
 *  Anything else — text, a shape, something turned — is never stretched. */
struct Span
{
    bool across = false;
    bool down = false;
};

Span spans(const PageObject &o, const QSizeF &page)
{
    if (o.type != ObjectType::Rectangle && o.type != ObjectType::Picture)
        return {};
    if (!qFuzzyIsNull(o.rotation) || !qFuzzyIsNull(o.shearX) || !qFuzzyIsNull(o.shearY))
        return {};
    const QRectF b = o.box.normalized();
    const Span span{b.left() <= kEdge && b.right() >= page.width() - kEdge,
                    b.top() <= kEdge && b.bottom() >= page.height() - kEdge};
    if (o.type == ObjectType::Picture && !(span.across && span.down))
        return {};
    return span;
}

/** Scale everything about @a o that is a length and that its box does not
 *  carry: the line, the corners, the text box's insets, the wrap, the path,
 *  the effects. */
void scaleLengths(PageObject &o, double s)
{
    o.scaleGeometry(s, s);
    o.line.width *= s;
    o.cornerRadius *= s;
    o.style.size *= s;
    o.style.inset *= s;
    o.style.columnGap *= s;
    o.wrap.insetLeft *= s;
    o.wrap.insetRight *= s;
    o.wrap.insetTop *= s;
    o.wrap.insetBottom *= s;
    if (!o.wrap.outline.isEmpty())
        o.wrap.outline = QTransform::fromScale(s, s).map(o.wrap.outline);
    for (QPointF &p : o.path.points)
        p *= s;
    o.anchor.offsetX *= s;
    o.anchor.offsetY *= s;
    o.picture.cropFeather *= s;
    for (Effect &e : o.effects.twoD) {
        e.blur *= s;
        e.offsetX *= s;
        e.offsetY *= s;
        e.radius *= s;
        // A reflection's size is a fraction of the object, not a length.
        if (e.kind != EffectKind::Reflection)
            e.size *= s;
    }
    o.effects.threeD.depth *= s;
    o.effects.threeD.blur *= s;
}

/** The type in @a story, and every length its paragraphs set in points,
 *  times @a s — resolved through the styles, so text that takes its size
 *  from a named style is scaled too, the way a corner drag scales artistic
 *  text (CanvasView's resize). */
void scaleStory(Text::Story &story, const Text::StyleSheet &styles, double s)
{
    for (Text::Paragraph &paragraph : story.paragraphs) {
        const Text::ResolvedPara para = styles.resolve(story, paragraph);
        Text::ParaFormat &f = paragraph.format;
        const auto scaled = [s](std::optional<double> &field, double resolved) {
            if (!qFuzzyIsNull(resolved))
                field = resolved * s;
        };
        scaled(f.indentLeft, para.indentLeft);
        scaled(f.indentRight, para.indentRight);
        scaled(f.indentFirst, para.indentFirst);
        scaled(f.spaceBefore, para.spaceBefore);
        scaled(f.spaceAfter, para.spaceAfter);
        // A multiple of the type size scales with the type on its own; an
        // exact or minimum leading is in points and has to be told.
        if (para.lineSpacingMode != Text::LineSpacing::Multiple) {
            f.lineSpacingMode = para.lineSpacingMode;
            f.lineSpacing = para.lineSpacing * s;
        }
        if (paragraph.runs.isEmpty())
            paragraph.flatten();
        for (Text::Run &run : paragraph.runs) {
            const Text::ResolvedChar resolved = styles.resolve(story, paragraph, run.format);
            run.format.size = resolved.size * s;
            if (run.format.baselineShift)
                *run.format.baselineShift *= s;
        }
    }
}

} // namespace

Publication::ResizeResult Publication::resizePublication(const QSizeF &size,
                                                         const QString &stockId)
{
    ResizeResult result;
    const QSizeF was = m_setup.size();
    if (size.width() <= 0 || size.height() <= 0 || was.width() <= 0 || was.height() <= 0)
        return result;

    const double sx = size.width() / was.width();
    const double sy = size.height() / was.height();
    const double s = qMin(sx, sy);
    const QPointF offset((size.width() - was.width() * s) / 2.0,
                         (size.height() - was.height() * s) / 2.0);
    const auto place = [&](const QPointF &p) { return p * s + offset; };

    QSet<QString> stories;
    const auto refit = [&](QVector<PageObject> &objects) {
        for (PageObject &o : objects) {
            const Span span = spans(o, was);
            if (span.across || span.down) {
                // An edge that was on a page edge keeps its distance from it,
                // so a band that ran into the bleed still does; the other
                // axis is scaled and centred like everything else.
                const QRectF b = o.box.normalized();
                const QPointF at = place(b.topLeft());
                const double left = span.across ? b.left() : at.x();
                const double top = span.down ? b.top() : at.y();
                const double right = span.across ? size.width() + b.right() - was.width()
                                                 : left + b.width() * s;
                const double bottom = span.down ? size.height() + b.bottom() - was.height()
                                                : top + b.height() * s;
                const QRectF to(QPointF(left, top), QPointF(right, bottom));
                // A rule drawn as a rectangle can be no height at all.
                o.scaleGeometry(b.width() > 0 ? to.width() / b.width() : 1.0,
                                b.height() > 0 ? to.height() / b.height() : 1.0);
                o.box = to;
                o.cornerRadius *= s;
                o.line.width *= s;
                // Stretched, a photograph would be distorted; filling the frame
                // crops it instead, which is what a background wants.
                if (o.picture.fit == Pic::Fit::StretchToFit)
                    o.picture.fit = Pic::Fit::ScaleToMaximum;
                ++result.stretched;
                continue;
            }
            const QRectF b = o.box;
            o.box = QRectF(place(b.topLeft()), b.size() * s);
            scaleLengths(o, s);
            if (!o.storyId.isEmpty())
                stories.insert(o.storyId);
        }
    };
    const auto moveGuides = [&](QVector<Guide> &guides) {
        for (Guide &g : guides)
            g.position = g.position * s
                + (g.orientation == Qt::Horizontal ? offset.y() : offset.x());
    };

    // A picture grid's spacing is a length of the design like a line width,
    // so its cells keep their proportions the next time it reflows.
    const auto scaleGrids = [&](QVector<Group> &groups) {
        for (Group &g : groups) {
            g.grid.gap *= s;
            g.grid.margin *= s;
        }
    };

    for (Page &page : m_pages) {
        refit(page.objects);
        moveGuides(page.guides);
        scaleGrids(page.groups);
    }
    for (Master &master : m_masters) {
        refit(master.objects);
        refit(master.rightObjects);
        moveGuides(master.guides);
        scaleGrids(master.groups);
    }
    // A story is scaled once however many frames show it.
    for (const QString &id : std::as_const(stories)) {
        auto it = m_stories.find(id);
        if (it != m_stories.end())
            scaleStory(*it, m_textStyles, s);
    }

    PageSetup &setup = m_setup;
    setup.width = size.width();
    setup.height = size.height();
    setup.stockId = stockId;
    // The margins and the grid are proportions of the design, so they scale
    // with it; the bleed is a printer's allowance and does not.
    for (double *length : {&setup.marginLeft, &setup.marginRight, &setup.marginTop,
                           &setup.marginBottom, &setup.rowGutter, &setup.columnGutter,
                           &setup.gridSpacing, &setup.baselineSpacing, &setup.baselineStart})
        *length *= s;
    // An imposition sheet worked out for the old page is the wrong sheet now.
    setup.sheetWidth = 0;
    setup.sheetHeight = 0;

    syncConnectors();
    result.ok = true;
    result.scale = s;
    result.offset = offset;
    touch();
    Q_EMIT structureChanged();
    Q_EMIT guidesChanged();
    Q_EMIT storiesChanged();
    return result;
}

} // namespace Doc
