#include "Publication.h"

#include "../text/FontCatalogue.h"
#include "../text/TextOutline.h"

#include <QFontMetricsF>
#include <QJsonArray>
#include <QSet>

#include <cmath>

// The publication's text: stories, the frame chain, linking, AutoFlow, and
// the cached flow.
//
// These are members of Doc::Publication, defined here rather than in
// Publication.cpp — which is two and a half thousand lines already and is
// about pages, masters, layers and guides. Nothing here is a different class;
// it is the same one, split where the subject changes.
//
// The division of labour is the point of the phase. `app/src/text/` knows how
// to flow a story through a list of rectangles and knows nothing about
// publications. This file knows where the rectangles are: which page each
// frame is on, what its inset and columns are, which objects on that page
// text has to keep out of the way of, and which hyphenation dictionary each
// language wants. Neither half knows the other's business.
namespace Doc {

namespace {

QJsonArray pointArray(const QVector<QPointF> &points)
{
    QJsonArray array;
    for (const QPointF &point : points) {
        array.append(point.x());
        array.append(point.y());
    }
    return array;
}

QVector<QPointF> pointsFrom(const QJsonValue &value)
{
    QVector<QPointF> points;
    const QJsonArray array = value.toArray();
    for (int i = 0; i + 1 < array.size(); i += 2)
        points.append(QPointF(array.at(i).toDouble(), array.at(i + 1).toDouble()));
    return points;
}

/** A wrap outline is a polygon in the file, not a Bézier path: the shapes a
 *  person draws round a photograph are polygons, and a format that can hold
 *  one kind of thing is a format a reader cannot get wrong. */
QJsonArray outlineArray(const QPainterPath &path)
{
    QJsonArray array;
    const QList<QPolygonF> polygons = path.toSubpathPolygons();
    for (const QPolygonF &polygon : polygons) {
        QJsonArray one;
        for (const QPointF &point : polygon) {
            one.append(point.x());
            one.append(point.y());
        }
        array.append(one);
    }
    return array;
}

QPainterPath outlineFrom(const QJsonValue &value)
{
    QPainterPath path;
    const QJsonArray array = value.toArray();
    for (const QJsonValue &one : array) {
        const QJsonArray coordinates = one.toArray();
        QPolygonF polygon;
        for (int i = 0; i + 1 < coordinates.size(); i += 2)
            polygon << QPointF(coordinates.at(i).toDouble(), coordinates.at(i + 1).toDouble());
        if (polygon.size() > 2)
            path.addPolygon(polygon);
    }
    return path;
}

} // namespace

// ------------------------------------------------------- the small structs ---

QJsonObject TextWrap::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("mode")] = Text::wrapModeToken(mode);
    if (!qFuzzyIsNull(insetLeft))
        o[QStringLiteral("insetLeft")] = insetLeft;
    if (!qFuzzyIsNull(insetRight))
        o[QStringLiteral("insetRight")] = insetRight;
    if (!qFuzzyIsNull(insetTop))
        o[QStringLiteral("insetTop")] = insetTop;
    if (!qFuzzyIsNull(insetBottom))
        o[QStringLiteral("insetBottom")] = insetBottom;
    if (!outline.isEmpty())
        o[QStringLiteral("outline")] = outlineArray(outline);
    return o;
}

TextWrap TextWrap::fromJson(const QJsonObject &o)
{
    TextWrap wrap;
    if (o.isEmpty())
        return wrap;
    wrap.mode = Text::wrapModeFromToken(o.value(QStringLiteral("mode")).toString());
    wrap.insetLeft = o.value(QStringLiteral("insetLeft")).toDouble(0);
    wrap.insetRight = o.value(QStringLiteral("insetRight")).toDouble(0);
    wrap.insetTop = o.value(QStringLiteral("insetTop")).toDouble(0);
    wrap.insetBottom = o.value(QStringLiteral("insetBottom")).toDouble(0);
    wrap.outline = outlineFrom(o.value(QStringLiteral("outline")));
    return wrap;
}

QJsonObject PathSettings::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("kind")] = Text::pathKindToken(kind);
    if (fit != Text::PathFit::None)
        o[QStringLiteral("fit")] = Text::pathFitToken(fit);
    if (!points.isEmpty())
        o[QStringLiteral("points")] = pointArray(points);
    if (kind == Text::PathKind::Arc)
        o[QStringLiteral("curve")] = curve;
    return o;
}

PathSettings PathSettings::fromJson(const QJsonObject &o)
{
    PathSettings path;
    if (o.isEmpty())
        return path;
    path.kind = Text::pathKindFromToken(o.value(QStringLiteral("kind")).toString());
    path.fit = Text::pathFitFromToken(o.value(QStringLiteral("fit")).toString());
    path.points = pointsFrom(o.value(QStringLiteral("points")));
    path.curve = qBound(-100, o.value(QStringLiteral("curve")).toInt(), 100);
    return path;
}

QString anchorPositionToken(AnchorPosition value)
{
    switch (value) {
    case AnchorPosition::AboveLine:
        return QStringLiteral("above-line");
    case AnchorPosition::BelowLine:
        return QStringLiteral("below-line");
    case AnchorPosition::Fixed:
        return QStringLiteral("fixed");
    case AnchorPosition::Inline:
        break;
    }
    return QStringLiteral("inline");
}

AnchorPosition anchorPositionFromToken(const QString &token)
{
    if (token == QLatin1String("above-line"))
        return AnchorPosition::AboveLine;
    if (token == QLatin1String("below-line"))
        return AnchorPosition::BelowLine;
    if (token == QLatin1String("fixed"))
        return AnchorPosition::Fixed;
    return AnchorPosition::Inline;
}

QString anchorRelativeToken(AnchorRelativeTo value)
{
    switch (value) {
    case AnchorRelativeTo::Column:
        return QStringLiteral("column");
    case AnchorRelativeTo::Frame:
        return QStringLiteral("frame");
    case AnchorRelativeTo::Margin:
        return QStringLiteral("margin");
    case AnchorRelativeTo::Page:
        return QStringLiteral("page");
    case AnchorRelativeTo::Anchor:
        break;
    }
    return QStringLiteral("anchor");
}

AnchorRelativeTo anchorRelativeFromToken(const QString &token)
{
    if (token == QLatin1String("column"))
        return AnchorRelativeTo::Column;
    if (token == QLatin1String("frame"))
        return AnchorRelativeTo::Frame;
    if (token == QLatin1String("margin"))
        return AnchorRelativeTo::Margin;
    if (token == QLatin1String("page"))
        return AnchorRelativeTo::Page;
    return AnchorRelativeTo::Anchor;
}

QJsonObject Anchor::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("story")] = storyId;
    o[QStringLiteral("position")] = anchorPositionToken(position);
    if (relativeTo != AnchorRelativeTo::Anchor)
        o[QStringLiteral("relativeTo")] = anchorRelativeToken(relativeTo);
    if (!qFuzzyIsNull(offsetX))
        o[QStringLiteral("offsetX")] = offsetX;
    if (!qFuzzyIsNull(offsetY))
        o[QStringLiteral("offsetY")] = offsetY;
    return o;
}

Anchor Anchor::fromJson(const QJsonObject &o)
{
    Anchor anchor;
    if (o.isEmpty())
        return anchor;
    anchor.storyId = o.value(QStringLiteral("story")).toString();
    anchor.position = anchorPositionFromToken(o.value(QStringLiteral("position")).toString());
    anchor.relativeTo = anchorRelativeFromToken(o.value(QStringLiteral("relativeTo")).toString());
    anchor.offsetX = o.value(QStringLiteral("offsetX")).toDouble(0);
    anchor.offsetY = o.value(QStringLiteral("offsetY")).toDouble(0);
    return anchor;
}

// --------------------------------------------------- walking every frame ---

QVector<PageObject *> Publication::allTextObjects()
{
    QVector<PageObject *> out;
    for (Page &page : m_pages)
        for (PageObject &object : page.objects)
            if (isTextual(object.type))
                out.append(&object);
    for (Master &master : m_masters) {
        for (PageObject &object : master.objects)
            if (isTextual(object.type))
                out.append(&object);
        for (PageObject &object : master.rightObjects)
            if (isTextual(object.type))
                out.append(&object);
    }
    return out;
}

QVector<const PageObject *> Publication::allTextObjects() const
{
    QVector<const PageObject *> out;
    for (const Page &page : m_pages)
        for (const PageObject &object : page.objects)
            if (isTextual(object.type))
                out.append(&object);
    for (const Master &master : m_masters) {
        for (const PageObject &object : master.objects)
            if (isTextual(object.type))
                out.append(&object);
        for (const PageObject &object : master.rightObjects)
            if (isTextual(object.type))
                out.append(&object);
    }
    return out;
}

void Publication::adoptLooseText()
{
    // 1. Every text object that has words but no story gets one.
    const QVector<PageObject *> objects = allTextObjects();
    for (PageObject *object : objects) {
        if (object->field != Field::None)
            continue; // a field's string belongs to the object, not to a story
        if (!object->storyId.isEmpty() && m_stories.contains(object->storyId))
            continue;

        Text::Story story = Text::Story::fromPlainText(newId(), object->text);
        story.addFrame(object->id);
        // The object's own TextStyle is what the file said its text looked
        // like, so it becomes the story's base formatting rather than being
        // thrown away. A version 1 file's 16-pixel Noto Sans stays 12pt Noto
        // Sans and does not silently become the Normal style.
        Text::CharFormat base;
        base.family = object->style.family;
        base.size = object->style.size;
        if (object->style.bold)
            base.bold = true;
        if (object->style.italic)
            base.italic = true;
        if (object->style.underline)
            base.underline = true;
        if (object->style.colour.isSet())
            base.colour = object->style.colour;
        Text::ParaFormat para;
        para.align = Text::alignFromQt(object->style.align);
        para.lineSpacingMode = Text::LineSpacing::Multiple;
        para.lineSpacing = object->style.lineHeight;
        for (Text::Paragraph &paragraph : story.paragraphs) {
            paragraph.format = para;
            paragraph.flatten();
            for (Text::Run &run : paragraph.runs)
                run.format = base;
        }
        object->storyId = story.id;
        m_storyOrder.append(story.id);
        m_stories.insert(story.id, story);
    }

    // 2. Every story's frame chain names frames that exist, in an order the
    //    publication agrees with, and nothing else refers to a story that is
    //    not there. A hand-edited or truncated file is a file we still open.
    QSet<QString> live;
    QHash<QString, QString> byId; // frame id -> the story it names
    for (const PageObject *object : allTextObjects()) {
        if (object->storyId.isEmpty())
            continue;
        live.insert(object->storyId);
        byId.insert(object->id, object->storyId);
    }

    for (auto it = m_stories.begin(); it != m_stories.end(); ++it) {
        QStringList frames;
        for (const QString &frameId : it->frames)
            if (byId.value(frameId) == it.key() && !frames.contains(frameId))
                frames << frameId;
        // A frame that names this story but is missing from its chain goes on
        // the end, so no frame is left showing nothing.
        for (auto frame = byId.cbegin(); frame != byId.cend(); ++frame)
            if (frame.value() == it.key() && !frames.contains(frame.key()))
                frames << frame.key();
        it->frames = frames;
    }

    for (const QString &id : m_stories.keys()) {
        if (live.contains(id))
            continue;
        m_stories.remove(id);
        m_storyOrder.removeAll(id);
    }
    for (const QString &id : m_stories.keys())
        if (!m_storyOrder.contains(id))
            m_storyOrder.append(id);
}

// ------------------------------------------------------------- the stories ---

void Publication::setTextStyles(const Text::StyleSheet &styles)
{
    m_textStyles = styles;
    touch();
    Q_EMIT storiesChanged();
}

QStringList Publication::storyIds() const
{
    return m_storyOrder;
}

const Text::Story *Publication::story(const QString &id) const
{
    const auto found = m_stories.constFind(id);
    return found == m_stories.cend() ? nullptr : &*found;
}

void Publication::setStory(const Text::Story &story)
{
    if (story.id.isEmpty())
        return;
    if (!m_stories.contains(story.id))
        m_storyOrder.append(story.id);
    m_stories.insert(story.id, story);
    touch();
    Q_EMIT storiesChanged();
}

QString Publication::addStory()
{
    Text::Story story;
    story.id = newId();
    story.paragraphs.append(Text::Paragraph());
    m_storyOrder.append(story.id);
    m_stories.insert(story.id, story);
    touch();
    return story.id;
}

void Publication::removeStory(const QString &id)
{
    if (!m_stories.contains(id))
        return;
    m_stories.remove(id);
    m_storyOrder.removeAll(id);
    touch();
    Q_EMIT storiesChanged();
}

QString Publication::storyIdForFrame(const QString &frameId) const
{
    for (const PageObject *object : allTextObjects())
        if (object->id == frameId)
            return object->storyId;
    return {};
}

const Text::Story *Publication::storyForFrame(const QString &frameId) const
{
    return story(storyIdForFrame(frameId));
}

QStringList Publication::storiesOfTextObjects(const QStringList &ids) const
{
    QStringList out;
    for (const QString &id : ids) {
        const PageObject *o = object(id);
        if (!o || !isTextual(o->type) || o->field != Field::None || o->storyId.isEmpty())
            continue;
        if (!out.contains(o->storyId))
            out << o->storyId;
    }
    return out;
}

int Publication::applyCharFormatToStories(const QStringList &storyIds,
                                          const Text::CharFormat &format)
{
    int changed = 0;
    for (const QString &storyId : storyIds) {
        const Text::Story *current = story(storyId);
        if (!current || current->isEmpty())
            continue;
        Text::Story copy = *current;
        copy.applyCharFormat(Text::Range(copy.begin(), copy.end()), format);
        setStory(copy);
        applyAutofit(storyId);
        placeAnchoredObjects(storyId);
        ++changed;
    }
    return changed;
}

Text::ResolvedChar Publication::storyCharFormat(const QString &storyId) const
{
    const Text::Story *s = story(storyId);
    if (!s || s->paragraphs.isEmpty())
        return {};
    return m_textStyles.resolve(*s, s->paragraphs.first(),
                                s->charFormatOf(Text::Range(s->begin(), s->end())));
}

QString Publication::addTextFrame(const QRectF &box, ObjectType type)
{
    PageObject frame;
    frame.id = newId();
    frame.type = type;
    frame.box = box.normalized();
    frame.style.inset = type == ObjectType::TextFrame ? 2.0 : 0.0;

    Text::Story story;
    story.id = newId();
    story.paragraphs.append(Text::Paragraph());
    story.addFrame(frame.id);
    frame.storyId = story.id;

    m_storyOrder.append(story.id);
    m_stories.insert(story.id, story);
    const QString id = addObject(frame);
    Q_EMIT storiesChanged();
    return id;
}

// ------------------------------------------------------------- the chain ---

QString Publication::nextFrame(const QString &frameId) const
{
    const Text::Story *story = storyForFrame(frameId);
    if (!story)
        return {};
    const int at = story->indexOfFrame(frameId);
    if (at < 0 || at + 1 >= story->frames.size())
        return {};
    return story->frames.at(at + 1);
}

QString Publication::previousFrame(const QString &frameId) const
{
    const Text::Story *story = storyForFrame(frameId);
    if (!story)
        return {};
    const int at = story->indexOfFrame(frameId);
    if (at <= 0)
        return {};
    return story->frames.at(at - 1);
}

bool Publication::linkFrames(const QString &fromFrameId, const QString &toFrameId)
{
    if (fromFrameId == toFrameId)
        return false;
    PageObject *from = nullptr;
    PageObject *to = nullptr;
    for (PageObject *object : allTextObjects()) {
        if (object->id == fromFrameId)
            from = object;
        else if (object->id == toFrameId)
            to = object;
    }
    if (!from || !to || from->storyId.isEmpty())
        return false;
    if (from->storyId == to->storyId)
        return false; // already in the same chain

    const QString target = from->storyId;
    const QString absorbed = to->storyId;

    Text::Story &chain = m_stories[target];
    if (m_stories.contains(absorbed)) {
        const Text::Story &other = m_stories.value(absorbed);
        if (!other.isEmpty()) {
            // Linking two frames that both hold text joins the writing: the
            // second frame's words carry on after the first's. Throwing them
            // away would be the only other option and it is not one.
            Text::Caret at = chain.end();
            if (!chain.isEmpty())
                at = chain.splitParagraph(at);
            for (int i = 0; i < other.paragraphCount(); ++i) {
                if (i > 0)
                    at = chain.splitParagraph(at);
                const Text::Paragraph &source = other.paragraphs.at(i);
                chain.paragraphs[at.paragraph].format = source.format;
                chain.paragraphs[at.paragraph].style = source.style;
                if (!source.text.isEmpty()) {
                    chain.insert(at, source.text);
                    at = Text::Caret{at.paragraph, chain.paragraphs.at(at.paragraph).length()};
                }
            }
        }
        // Every frame the absorbed story had joins the chain, in its order.
        for (const QString &frameId : other.frames) {
            for (PageObject *object : allTextObjects())
                if (object->id == frameId)
                    object->storyId = target;
            chain.addFrame(frameId);
        }
        m_stories.remove(absorbed);
        m_storyOrder.removeAll(absorbed);
    }
    to->storyId = target;
    chain.addFrame(toFrameId);

    touch();
    Q_EMIT storiesChanged();
    return true;
}

void Publication::unlinkFrame(const QString &frameId)
{
    PageObject *frame = nullptr;
    for (PageObject *object : allTextObjects())
        if (object->id == frameId)
            frame = object;
    if (!frame || frame->storyId.isEmpty())
        return;
    const QString oldId = frame->storyId;
    if (!m_stories.contains(oldId))
        return;
    if (m_stories.value(oldId).frames.size() <= 1)
        return; // a chain of one is not linked to anything

    Text::Story &chain = m_stories[oldId];
    chain.removeFrame(frameId);

    // The text stays in the story the other frames show — which needs no work
    // at all, because it was never in this frame. The frame gets an empty
    // story of its own so that it is still a text frame someone can type in.
    Text::Story fresh;
    fresh.id = newId();
    fresh.paragraphs.append(Text::Paragraph());
    fresh.addFrame(frameId);
    frame->storyId = fresh.id;
    m_storyOrder.append(fresh.id);
    m_stories.insert(fresh.id, fresh);

    touch();
    Q_EMIT storiesChanged();
}

// --------------------------------------------------------- where frames are ---

Publication::FrameSite Publication::frameSite(const QString &frameId) const
{
    FrameSite site;
    for (int index = 0; index < m_pages.size(); ++index) {
        for (const PageObject &object : m_pages.at(index).objects) {
            if (object.id != frameId)
                continue;
            site.found = true;
            site.page = index;
            site.box = object.box.normalized();
            return site;
        }
    }
    for (const Master &master : m_masters) {
        const QVector<const QVector<PageObject> *> sets = {&master.objects, &master.rightObjects};
        for (const QVector<PageObject> *set : sets) {
            for (const PageObject &object : *set) {
                if (object.id != frameId)
                    continue;
                site.found = true;
                site.masterId = master.id;
                site.box = object.box.normalized();
                return site;
            }
        }
    }
    return site;
}

QRectF Publication::frameTextRect(const PageObject &frame)
{
    const double inset = qMax(0.0, frame.style.inset);
    return frame.box.normalized().adjusted(inset, inset, -inset, -inset);
}

QVector<Text::FrameBox> Publication::frameBoxesFor(const QString &storyId) const
{
    QVector<Text::FrameBox> boxes;
    const Text::Story *story = this->story(storyId);
    if (!story)
        return boxes;

    for (const QString &frameId : story->frames) {
        const PageObject *frame = nullptr;
        int page = -1;
        for (int index = 0; index < m_pages.size() && !frame; ++index)
            for (const PageObject &object : m_pages.at(index).objects)
                if (object.id == frameId) {
                    frame = &object;
                    page = index;
                    break;
                }
        if (!frame) {
            for (const Master &master : m_masters) {
                for (const PageObject &object : master.objects)
                    if (object.id == frameId)
                        frame = &object;
                for (const PageObject &object : master.rightObjects)
                    if (object.id == frameId)
                        frame = &object;
                if (frame)
                    break;
            }
        }
        if (!frame)
            continue;

        Text::FrameBox box;
        box.id = frameId;
        box.rect = frameTextRect(*frame);
        box.columns = qMax(1, frame->style.columns);
        box.columnGap = frame->style.columnGap;
        box.balanceColumns = frame->balanceColumns;
        box.verticalAlign = frame->style.verticalAlign;
        box.page = page;

        // What the text has to keep out of the way of on this page: every
        // object with a wrap that overlaps the frame, and the master's too,
        // because a wrap set on a master object has to push the page's text
        // about or it is not a wrap.
        if (page >= 0) {
            QVector<PageObject> candidates = m_pages.at(page).objects;
            candidates += masterObjectsForPage(page);
            for (const PageObject &other : candidates) {
                if (other.id == frameId || other.hidden || !other.wrap.isOn())
                    continue;
                // An object anchored in this very story and sitting in the
                // line does not also push the line about: it is on it.
                if (other.anchor.isAnchored() && other.anchor.storyId == storyId
                    && other.anchor.position == AnchorPosition::Inline)
                    continue;
                Text::Obstacle obstacle;
                obstacle.mode = other.wrap.mode;
                obstacle.insetLeft = other.wrap.insetLeft;
                obstacle.insetRight = other.wrap.insetRight;
                obstacle.insetTop = other.wrap.insetTop;
                obstacle.insetBottom = other.wrap.insetBottom;
                if (other.wrap.outline.isEmpty()) {
                    // No outline of its own: the object's shape stands in. A
                    // square wrap only ever uses the bounding box anyway, so
                    // this matters for a tight wrap and nowhere else.
                    QPainterPath shape;
                    if (other.type == ObjectType::Ellipse)
                        shape.addEllipse(other.bounds());
                    else
                        shape.addRect(other.bounds());
                    obstacle.outline = shape;
                } else {
                    // Stored in the object's own coordinates, so it moves and
                    // sizes with the object rather than being re-drawn every
                    // time someone nudges it.
                    obstacle.outline = other.wrap.outline.translated(other.box.normalized()
                                                                        .topLeft());
                }
                if (!obstacle.bounds().intersects(box.rect))
                    continue;
                box.obstacles.append(obstacle);
            }
        }
        boxes.append(box);
    }
    return boxes;
}

Text::LayoutOptions Publication::layoutOptions(const QString &storyId) const
{
    Text::LayoutOptions options;
    options.styles = &m_textStyles;
    options.baselineSpacing = m_setup.baselineSpacing;
    options.baselineStart = m_setup.baselineStart;
    options.notes = m_setup.notes;
    // Which section each page is in, so that per-section note numbering can be
    // answered without the layout pass knowing what a publication is. Only
    // filled when something asks for it: it is a walk of every page, and the
    // common case is Continuous.
    if (m_setup.notes.footnoteScope == Text::NoteScope::PerSection
        || m_setup.notes.endnoteScope == Text::NoteScope::PerSection) {
        for (int index = 0; index < m_pages.size(); ++index)
            options.notes.sectionOfPage.insert(index, sectionStartOfPage(index));
    }

    const Text::Story *story = this->story(storyId);
    if (story) {
        options.scale = story->fitScale > 0 ? story->fitScale / 100.0 : 1.0;

        // One hyphenator per language the story actually uses, loaded the
        // first time it is needed and kept. A language with no dictionary
        // installed gets an entry too — an empty hyphenator — so the search
        // is not repeated for every paragraph of a hundred-page book.
        QSet<QString> languages;
        languages.insert(m_textStyles.baseChar().language);
        for (const Text::Paragraph &paragraph : story->paragraphs) {
            for (const Text::Run &run : paragraph.runs) {
                const Text::ResolvedChar resolved =
                    m_textStyles.resolve(*story, paragraph, run.format);
                languages.insert(resolved.language);
            }
        }
        for (const QString &language : languages) {
            if (language.isEmpty())
                continue;
            if (!m_hyphenators.contains(language))
                m_hyphenators.insert(language, Text::Hyphenator::forLanguage(language));
            const Text::Hyphenator &hyphenator = m_hyphenators[language];
            if (!hyphenator.isEmpty())
                options.hyphenators.insert(language, &hyphenator);
        }

        // The size of every object anchored in this story, wherever it
        // currently sits, so the flow can leave room for it on the line.
        for (int index = 0; index < m_pages.size(); ++index)
            for (const PageObject &object : m_pages.at(index).objects)
                if (object.anchor.isAnchored() && object.anchor.storyId == storyId)
                    options.anchoredSizes.insert(object.id, object.box.normalized().size());
    }
    return options;
}

const Text::Result &Publication::layoutFor(const QString &storyId) const
{
    const auto cached = m_layouts.constFind(storyId);
    if (cached != m_layouts.cend())
        return **cached;

    static const Text::Result empty;
    const Text::Story *story = this->story(storyId);
    if (!story)
        return empty;

    auto result = std::make_shared<const Text::Result>(
        Text::layout(*story, frameBoxesFor(storyId), layoutOptions(storyId)));
    m_layouts.insert(storyId, result);
    return *result;
}

bool Publication::hits(const PageObject &object, const QPointF &point, double lineBoxBelow) const
{
    // Text on a path and a field have no lines of their own to test; their
    // box is all there is.
    if (object.type != ObjectType::ArtisticText || object.storyId.isEmpty()
        || object.path.isOn())
        return object.contains(point);
    const Text::FrameResult *mine = layoutFor(object.storyId).frame(object.id);
    if (!mine)
        return object.contains(point);

    // The lines are where the flow set them, before the object's rotation,
    // so the point goes back through it — as `PageObject::contains()` does.
    QPointF local = point;
    const QTransform t = object.transform();
    if (!t.isIdentity()) {
        bool invertible = false;
        const QTransform back = t.inverted(&invertible);
        if (!invertible)
            return false;
        local = back.map(point);
    }
    // The letters themselves, not even the line's box round them: Jan's "6"
    // is 1322pt of outline type, and a box round that one glyph is most of an
    // A4 page on its own. The line's rect is the cheap way of saying no — and
    // the whole answer for a line small on screen, where the eye takes the box
    // as the text (JAN-1072).
    // A couple of points of slack either way, so a hairline of small type is
    // not a needle to thread.
    const double slack = 2.0;
    bool inked = false;
    for (const Text::Line &line : mine->lines) {
        if (line.width <= 0)
            continue;
        inked = true;
        if (!line.rect().adjusted(-slack, -slack, slack, slack).contains(local))
            continue;
        if (line.height <= lineBoxBelow)
            return true;
        const QPainterPath letters = Text::glyphOutline(line);
        for (const QPointF &nudge : {QPointF(0, 0), QPointF(-slack, 0), QPointF(slack, 0),
                                     QPointF(0, -slack), QPointF(0, slack)}) {
            if (letters.contains(local + nudge))
                return true;
        }
    }
    // Nothing typed yet: the box is the only thing to click.
    return !inked && object.contains(point);
}

bool Publication::storyOverflows(const QString &storyId) const
{
    return layoutFor(storyId).overflows;
}

Text::PathLayout Publication::pathTextLayout(const PageObject &object) const
{
    if (!object.path.isOn() || object.storyId.isEmpty())
        return {};
    const Text::Story *story = this->story(object.storyId);
    if (!story || story->isEmpty())
        return {};

    // Path text is one paragraph: a path has one direction and a second line
    // would have nowhere to go.
    const Text::Paragraph &paragraph = story->paragraphs.first();
    QString text;
    QVector<double> widths;
    QVector<Text::ResolvedChar> formats;
    int at = 0;
    for (const Text::Run &run : paragraph.runs) {
        const Text::ResolvedChar resolved = m_textStyles.resolve(*story, paragraph, run.format);
        const QFontMetricsF metrics(resolved.font(1.0));
        for (int i = 0; i < run.length && at + i < paragraph.text.size(); ++i) {
            const QString glyph = resolved.applyCase(paragraph.text.mid(at + i, 1));
            text += glyph;
            widths.append(metrics.horizontalAdvance(glyph));
            formats.append(resolved);
        }
        at += run.length;
    }
    if (text.isEmpty())
        return {};

    const QRectF box(QPointF(0, 0), object.box.normalized().size());
    if (object.path.kind == Text::PathKind::Arc) {
        // The Curve slider (JAN-1081): the arc is as long as the text, so the
        // type keeps its size and fitting has nothing to do, and the text is
        // centred on it whatever its alignment says.
        double length = 0;
        for (double width : std::as_const(widths))
            length += width;
        double ascent = 0, descent = 0;
        for (const Text::ResolvedChar &format : std::as_const(formats)) {
            const QFontMetricsF metrics(format.font(1.0));
            ascent = qMax(ascent, metrics.ascent());
            descent = qMax(descent, metrics.descent());
        }
        QRectF ink;
        const QPainterPath arc =
            Text::arcPath(object.path.curve, length, ascent, descent, box.center(), &ink);
        Text::PathLayout laid = Text::layoutOnPath(arc, text, widths, formats,
                                                   Text::Align::Centre, Text::PathFit::None);
        laid.ink = ink;
        return laid;
    }

    const QPainterPath path = Text::pathFor(object.path.kind, box, object.path.points);
    if (path.isEmpty())
        return {};
    return Text::layoutOnPath(path, text, widths, formats,
                              Text::alignFromQt(object.style.align), object.path.fit);
}

// ------------------------------------------------------- AutoFlow and fit ---

namespace {

/** The frame a new one is modelled on, and where it goes. A new frame is the
 *  shape of the one it follows, on the next page — which is what makes a
 *  chain of body frames come out even, and what PagePlus does when AutoFlow
 *  runs out of frames. */
struct AutoFrameShape
{
    PageObject frame;
    int page = -1;
    bool ok = false;
};

} // namespace

bool Publication::dropAutoFrame(const QString &storyId, const QString &frameId)
{
    if (!m_stories.contains(storyId))
        return false;
    const FrameSite site = frameSite(frameId);
    m_stories[storyId].removeFrame(frameId);
    if (site.page >= 0 && site.page < m_pages.size()) {
        Page &page = m_pages[site.page];
        for (int i = 0; i < page.objects.size(); ++i) {
            if (page.objects.at(i).id == frameId) {
                page.objects.remove(i);
                break;
            }
        }
        // And the page with it, when the frame was all that was on it and the
        // page is not the first. A page AutoFlow made for a frame it no longer
        // needs is not a page anybody asked for.
        if (page.objects.isEmpty() && m_pages.size() > 1 && site.page > 0)
            removePage(site.page);
    }
    m_layouts.remove(storyId);
    return true;
}

int Publication::autoFlow(const QString &frameId, bool makePages)
{
    const QString storyId = storyIdForFrame(frameId);
    if (storyId.isEmpty())
        return 0;

    QStringList added;
    // Frames are added in estimated batches rather than one at a time. Each
    // round has to lay the whole story out to find out whether it fits, and
    // laying out a hundred-page book is not free — one frame per layout makes
    // AutoFlow quadratic in the length of the manuscript, which is exactly
    // the case it exists for. So each round reads how far through the story
    // the overflow got and extrapolates how many more frames that rate of
    // consumption needs. It overshoots; the empty frames are taken off again
    // at the end, in one pass.
    const int limit = 2000;

    // One change, not one per page: see Publication::beginBulk().
    beginBulk();
    while (added.size() < limit) {
        const Text::Result &result = layoutFor(storyId);
        if (!result.overflows)
            break;
        const Text::Story *story = this->story(storyId);
        if (!story)
            break;
        const int placed = story->toOffset(result.overflow);
        const int total = qMax(1, story->length());
        const int have = qMax(1, story->frames.size());
        // A tenth more than the straight extrapolation, because the frames at
        // the end of a chain hold a little less than the ones before them:
        // a paragraph kept together or a widow pushed over costs a line.
        int want = placed > 0 ? int(std::ceil(have * double(total) / double(placed) * 1.1))
                              : have * 2;
        want = qBound(have + 1, want, have + 256);
        const int batch = want - have;

        bool grew = false;
        for (int i = 0; i < batch && added.size() < limit; ++i) {
            const Text::Story *story = this->story(storyId);
            if (!story || story->frames.isEmpty())
                break;
            const QString lastId = story->frames.last();
            const FrameSite site = frameSite(lastId);
            if (!site.found || site.page < 0)
                break; // the chain ends on a master: AutoFlow has nowhere to go

            const PageObject *last = nullptr;
            for (const PageObject *object : allTextObjects())
                if (object->id == lastId)
                    last = object;
            if (!last)
                break;

            int page = site.page;
            if (page + 1 >= m_pages.size()) {
                if (!makePages)
                    break;
                addPage();
            }
            ++page;

            PageObject frame = *last;
            frame.id = newId();
            frame.storyId = storyId;
            frame.text.clear();
            frame.stuckTo.clear();
            frame.name.clear();
            // The new page has none of the old page's layers, so the frame
            // goes on whatever the new page's bottom layer turns out to be.
            frame.layerId.clear();

            ensureLayers(m_pages[page]);
            m_pages[page].objects.append(frame);
            m_stories[storyId].addFrame(frame.id);
            m_layouts.remove(storyId);
            added << frame.id;
            grew = true;
        }
        if (!grew)
            break;
    }

    // Trim the overshoot, a whole run at a time rather than a frame at a
    // time: dropping one frame and laying the book out again to see whether
    // the next one is empty too costs one full layout per empty frame, which
    // is the quadratic cost coming back in through the other end.
    forever {
        const Text::Story *story = this->story(storyId);
        if (!story || story->frames.size() <= 1)
            break;
        const Text::Result &result = layoutFor(storyId);
        QStringList empties;
        for (int i = story->frames.size() - 1; i > 0; --i) {
            const QString id = story->frames.at(i);
            if (!added.contains(id))
                break;
            const Text::FrameResult *frame = result.frame(id);
            if (!frame || !frame->lines.isEmpty())
                break;
            empties << id;
        }
        if (empties.isEmpty())
            break;
        for (const QString &id : empties) {
            dropAutoFrame(storyId, id);
            added.removeAll(id);
        }
    }

    endBulk();
    if (!added.isEmpty()) {
        touch();
        Q_EMIT structureChanged();
        Q_EMIT storiesChanged();
    }
    return added.size();
}

int Publication::reflowAutoFrames(const QString &storyId)
{
    const Text::Story *story = this->story(storyId);
    if (!story || story->autofit != Text::Autofit::AutoFrame || story->frames.isEmpty())
        return 0;

    const int before = story->frames.size();
    // A copy, not a reference into the chain: autoFlow() appends to that same
    // list, and appending to a QStringList can move it.
    const QString start = story->frames.first();
    beginBulk();
    autoFlow(start, true);

    // And the other half of X9's auto-flowing frames: as the text shrinks the
    // frames it no longer needs go away again, and so do the pages that held
    // nothing but them. Word-processor behaviour, which is what the feature
    // is for.
    forever {
        const Text::Story *current = this->story(storyId);
        if (!current || current->frames.size() <= 1)
            break;
        const QString lastId = current->frames.last();
        const Text::FrameResult *frame = layoutFor(storyId).frame(lastId);
        if (!frame || !frame->lines.isEmpty())
            break;
        dropAutoFrame(storyId, lastId);
    }

    endBulk();
    const Text::Story *after = this->story(storyId);
    const int now = after ? after->frames.size() : before;
    if (now != before) {
        touch();
        Q_EMIT structureChanged();
        Q_EMIT storiesChanged();
    }
    return now - before;
}

bool Publication::hugArtisticText(const QString &storyId)
{
    const Text::Story *story = this->story(storyId);
    if (!story || story->isEmpty() || story->frames.size() != 1)
        return false;
    PageObject *object = nullptr;
    for (PageObject *candidate : allTextObjects())
        if (candidate->id == story->frames.first())
            object = candidate;
    if (!object || object->type != ObjectType::ArtisticText)
        return false;
    if (object->path.kind == Text::PathKind::Arc) {
        // Bent by the Curve slider (JAN-1081): the box is the room the bent
        // letters take, about the same middle, so the selection handles go
        // round what is on the page and the text does not wander as it bends.
        const QRectF ink = pathTextLayout(*object).ink;
        QRectF box = object->box.normalized();
        if (ink.isEmpty() || (qAbs(ink.width() - box.width()) < 0.01
                              && qAbs(ink.height() - box.height()) < 0.01))
            return false;
        const QPointF centre = box.center();
        box.setSize(ink.size());
        box.moveCenter(centre);
        object->box = box;
        touch();
        Q_EMIT storiesChanged();
        return true;
    }
    if (object->path.isOn())
        return false;

    // Laid out with all the room in the world, so nothing wraps and no line
    // is dropped for want of height: what is left is the text's own size.
    QVector<Text::FrameBox> boxes = frameBoxesFor(storyId);
    if (boxes.size() != 1)
        return false;
    const double room = 1.0e6;
    const QRectF textRect = boxes.first().rect;
    boxes.first().rect.setSize(QSizeF(room, room));
    boxes.first().obstacles.clear();
    boxes.first().columns = 1;
    // Measured from the top: a box a million points high with its text
    // centred would put the lines half a million points down.
    const Text::VerticalAlign vertical = boxes.first().verticalAlign;
    boxes.first().verticalAlign = Text::VerticalAlign::Top;
    const Text::Result natural = Text::layout(*story, boxes, layoutOptions(storyId));
    const Text::FrameResult *laid = natural.frame(object->id);
    if (!laid || laid->lines.isEmpty())
        return false;
    // Not `room`: the wide box still starts where the text box does, so
    // right-aligned text sits past `room` and a `room` start never moved —
    // "£285,000" came out 406pt wide where it was 117 (JAN-1146).
    double left = qInf(), right = -qInf();
    for (const Text::Line &line : laid->lines)
        for (const Text::Item &item : line.items) {
            left = qMin(left, item.x);
            right = qMax(right, item.x + item.width);
        }
    // From the top of the text area, not of the first line, so that space
    // above the first line is kept; and the paragraph's indents on the width,
    // or the narrower box would wrap what they push in.
    const Text::Line &last = laid->lines.last();
    const double textHeight = last.top + last.height - textRect.top();
    const Text::ResolvedPara para = m_textStyles.resolve(*story, story->paragraphs.first());
    const double textWidth = right - left + qMax(0.0, para.indentLeft)
        + qMax(0.0, para.indentRight);
    if (textWidth <= 0 || textHeight <= 0)
        return false;

    // A point of slack each way, or rounding could wrap the last word of the
    // longest line, or drop the last line, on the next layout — and the text
    // would vanish for exactly the reason this exists.
    const double inset = qMax(0.0, object->style.inset);
    QRectF box = object->box.normalized();
    const QSizeF size(textWidth + 1.0 + 2 * inset, textHeight + 1.0 + 2 * inset);
    if (qAbs(size.width() - box.width()) < 0.01 && qAbs(size.height() - box.height()) < 0.01)
        return false;
    // The box keeps the edge its text is aligned to, so centred text grows
    // both ways and right-aligned text grows to the left, as it does in Serif.
    // And the edge it is set against vertically, so text centred or bottomed
    // in its box stays where it was on the page.
    const QPointF centre = box.center();
    const QPointF bottomRight = box.bottomRight();
    box.setSize(size);
    if (para.align == Text::Align::Centre)
        box.moveLeft(centre.x() - size.width() / 2);
    else if (para.align == Text::Align::Right)
        box.moveRight(bottomRight.x());
    if (vertical == Text::VerticalAlign::Centre)
        box.moveTop(centre.y() - size.height() / 2);
    else if (vertical == Text::VerticalAlign::Bottom)
        box.moveBottom(bottomRight.y());
    object->box = box;
    touch();
    Q_EMIT storiesChanged();
    return true;
}

bool Publication::applyAutofit(const QString &storyId)
{
    // Artistic text is artwork and does not wrap: its box is the size of its
    // text, whatever the text is set in (JAN-1055). Before this a bigger size
    // from the Character panel made the line too tall for the box the text
    // tool had drawn, and the layout dropped it — so the text vanished.
    const bool hugged = hugArtisticText(storyId);
    const Text::Story *story = this->story(storyId);
    if (!story)
        return hugged;
    if (story->autofit == Text::Autofit::AutoFrame) {
        reflowAutoFrames(storyId);
        return true;
    }
    if (story->autofit == Text::Autofit::None) {
        if (qFuzzyCompare(story->fitScale, 100.0))
            return hugged;
        Text::Story updated = *story;
        updated.fitScale = 100.0;
        setStory(updated);
        return true;
    }

    // The scale is worked out against the text at its own size, so a story
    // already shrunk to 70% is not shrunk again to 49% on the next edit.
    Text::Story unscaled = *story;
    unscaled.fitScale = 100.0;
    Text::LayoutOptions options = layoutOptions(storyId);
    options.scale = 1.0;
    const double scale =
        Text::fitScale(unscaled, frameBoxesFor(storyId), options, story->autofit);
    const double percent = scale * 100.0;
    if (qAbs(percent - story->fitScale) < 0.05)
        return hugged;
    Text::Story updated = *story;
    updated.fitScale = percent;
    setStory(updated);
    return true;
}

bool Publication::fitTextToFrames(const QString &storyId, bool allowGrow, bool allowShrink)
{
    const Text::Story *story = this->story(storyId);
    if (!story)
        return false;

    Text::Story unscaled = *story;
    unscaled.fitScale = 100.0;
    Text::LayoutOptions options = layoutOptions(storyId);
    options.scale = 1.0;
    const double scale = Text::fitPointScale(unscaled, frameBoxesFor(storyId), options, allowGrow,
                                             allowShrink);
    if (qFuzzyCompare(scale, 1.0))
        return false;

    // Unlike autofit this changes the type: a one-off operation leaves a story
    // whose sizes are the sizes, with no scale beside it to remember.
    Text::Story updated = unscaled;
    for (Text::Paragraph &paragraph : updated.paragraphs) {
        for (Text::Run &run : paragraph.runs) {
            const Text::ResolvedChar resolved =
                m_textStyles.resolve(updated, paragraph, run.format);
            run.format.size = resolved.size * scale;
        }
        if (paragraph.runs.isEmpty()) {
            const Text::ResolvedChar resolved = m_textStyles.resolve(updated, paragraph, {});
            Text::CharFormat format;
            format.size = resolved.size * scale;
            Text::Run run;
            run.length = 0;
            run.format = format;
            paragraph.runs.append(run);
        }
    }
    setStory(updated);
    return true;
}

bool Publication::fitFrameToText(const QString &frameId)
{
    const QString storyId = storyIdForFrame(frameId);
    if (storyId.isEmpty())
        return false;
    const Text::Result &result = layoutFor(storyId);
    const Text::FrameResult *frame = result.frame(frameId);
    if (!frame)
        return false;

    PageObject *object = nullptr;
    for (PageObject *candidate : allTextObjects())
        if (candidate->id == frameId)
            object = candidate;
    if (!object)
        return false;

    const double inset = qMax(0.0, object->style.inset);
    const double used = frame->usedBottom - frameTextRect(*object).top();
    const double height = qMax(inset * 2 + 1.0, used + inset * 2);
    if (qAbs(height - object->box.height()) < 0.01)
        return false;
    QRectF box = object->box.normalized();
    box.setHeight(height);
    object->box = box;
    touch();
    Q_EMIT storiesChanged();
    return true;
}

// ------------------------------------------------------- anchored objects ---

bool Publication::anchorObject(const QString &objectId, const QString &storyId,
                               const Text::Caret &at, AnchorPosition position)
{
    if (!m_stories.contains(storyId))
        return false;
    PageObject *object = nullptr;
    for (Page &page : m_pages)
        for (PageObject &candidate : page.objects)
            if (candidate.id == objectId)
                object = &candidate;
    if (!object || object->storyId == storyId)
        return false; // a frame cannot be anchored into its own story

    Text::Story story = m_stories.value(storyId);
    story.removeAnchor(objectId);
    story.anchorObject(at, objectId);
    object->anchor.storyId = storyId;
    object->anchor.position = position;
    m_stories.insert(storyId, story);
    touch();
    Q_EMIT storiesChanged();
    placeAnchoredObjects(storyId);
    return true;
}

void Publication::unanchorObject(const QString &objectId)
{
    for (Page &page : m_pages) {
        for (PageObject &object : page.objects) {
            if (object.id != objectId || !object.anchor.isAnchored())
                continue;
            const QString storyId = object.anchor.storyId;
            object.anchor = Anchor();
            if (m_stories.contains(storyId)) {
                Text::Story story = m_stories.value(storyId);
                if (story.removeAnchor(objectId))
                    m_stories.insert(storyId, story);
            }
            touch();
            Q_EMIT storiesChanged();
            return;
        }
    }
}

int Publication::placeAnchoredObjects(const QString &storyId)
{
    const Text::Result &result = layoutFor(storyId);
    if (result.anchors.isEmpty())
        return 0;

    int moved = 0;
    for (const Text::AnchorPlacement &placement : result.anchors) {
        for (int index = 0; index < m_pages.size(); ++index) {
            Page &page = m_pages[index];
            for (int i = 0; i < page.objects.size(); ++i) {
                PageObject object = page.objects.at(i);
                if (object.id != placement.objectId || !object.anchor.isAnchored())
                    continue;

                QRectF box = object.box.normalized();
                QPointF topLeft;
                switch (object.anchor.position) {
                case AnchorPosition::Inline:
                    // It sits on the baseline, like a very large character.
                    topLeft = QPointF(placement.baseline.x(),
                                      placement.baseline.y() - box.height());
                    break;
                case AnchorPosition::AboveLine:
                    topLeft = QPointF(placement.lineRect.left(),
                                      placement.lineRect.top() - box.height());
                    break;
                case AnchorPosition::BelowLine:
                    topLeft = QPointF(placement.lineRect.left(), placement.lineRect.bottom());
                    break;
                case AnchorPosition::Fixed:
                    topLeft = placement.lineRect.topLeft()
                        + QPointF(object.anchor.offsetX, object.anchor.offsetY);
                    break;
                }
                box.moveTopLeft(topLeft);

                const bool samePage = placement.page < 0 || placement.page == index;
                if (samePage && qAbs(box.x() - object.box.x()) < 0.01
                    && qAbs(box.y() - object.box.y()) < 0.01)
                    continue;

                object.box = box;
                if (samePage) {
                    page.objects[i] = object;
                } else {
                    // The line it is anchored to moved to another page, so the
                    // object goes with it. An anchored object follows its
                    // text; that is the whole of what anchoring means.
                    page.objects.remove(i);
                    object.layerId.clear();
                    ensureLayers(m_pages[placement.page]);
                    m_pages[placement.page].objects.append(object);
                }
                ++moved;
                break;
            }
        }
    }
    if (moved > 0) {
        m_layouts.clear();
        touch();
    }
    return moved;
}

// ---------------------------------------------------------------- the fonts ---

QStringList Publication::fontsUsed() const
{
    QSet<QString> families;
    families.insert(m_textStyles.baseChar().family);
    for (const Text::Style &style : m_textStyles.styles())
        if (style.character.family)
            families.insert(*style.character.family);
    for (const QString &id : m_storyOrder) {
        const Text::Story &story = m_stories[id];
        for (const Text::Paragraph &paragraph : story.paragraphs)
            for (const Text::Run &run : paragraph.runs)
                if (run.format.family)
                    families.insert(*run.format.family);
    }
    for (const PageObject *object : allTextObjects())
        families.insert(object->style.family);

    families.remove(QString());
    QStringList out(families.cbegin(), families.cend());
    out.sort(Qt::CaseInsensitive);
    return out;
}

int Publication::replaceFont(const QString &from, const QString &to)
{
    if (from.isEmpty() || to.isEmpty() || from == to)
        return 0;
    int changed = 0;

    if (m_textStyles.baseChar().family == from) {
        Text::ResolvedChar base = m_textStyles.baseChar();
        base.family = to;
        m_textStyles.setBaseChar(base);
        ++changed;
    }
    for (const Text::Style &style : m_textStyles.styles()) {
        if (!style.character.family || *style.character.family != from)
            continue;
        Text::Style updated = style;
        updated.character.family = to;
        m_textStyles.setStyle(updated);
        ++changed;
    }
    for (const QString &id : m_storyOrder) {
        Text::Story &story = m_stories[id];
        for (Text::Paragraph &paragraph : story.paragraphs) {
            for (Text::Run &run : paragraph.runs) {
                if (!run.format.family || *run.format.family != from)
                    continue;
                run.format.family = to;
                ++changed;
            }
        }
    }
    for (PageObject *object : allTextObjects()) {
        if (object->style.family != from)
            continue;
        object->style.family = to;
        ++changed;
    }

    if (changed > 0) {
        touch();
        Q_EMIT storiesChanged();
    }
    return changed;
}

} // namespace Doc
