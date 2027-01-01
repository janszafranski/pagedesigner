#include "Design.h"

#include "../ui/Paint.h"
#include "../ui/Render.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QPainter>

namespace Asset {

namespace {

/** The scale that maps @a from onto @a to, uniformly, never enlarging past
 *  the asked-for size. Uniform rather than per-axis because a logo stretched
 *  to a page's aspect ratio is a broken logo. */
double fitScale(const QSizeF &from, const QSizeF &to)
{
    if (from.width() <= 0 || from.height() <= 0 || !to.isValid() || to.isEmpty())
        return 1.0;
    return qMin(to.width() / from.width(), to.height() / from.height());
}

/** @a object moved to @a at and scaled by @a s about the design's origin. The
 *  geometry a box does not describe — a curve's nodes, a crop outline, a warp
 *  mesh — is scaled with it, which is `scaleGeometry()`'s whole job. */
Doc::PageObject transformed(const Doc::PageObject &object, const QPointF &at, double s)
{
    Doc::PageObject o = object;
    o.box = QRectF(at + o.box.topLeft() * s, o.box.size() * s);
    if (!qFuzzyCompare(s, 1.0)) {
        o.scaleGeometry(s, s);
        o.style.size *= s;
        o.cornerRadius *= s;
        o.line.width *= s;
    }
    return o;
}

/** @a words as a story's paragraphs, each carrying the design's formats. */
QVector<Text::Paragraph> paragraphsFor(const Words &words)
{
    QVector<Text::Paragraph> out;
    const QStringList lines = words.text.split(QLatin1Char('\n'));
    out.reserve(lines.size());
    for (const QString &line : lines) {
        Text::Paragraph p;
        p.text = line;
        p.format = words.paragraph;
        if (!words.runs.isEmpty() && lines.size() == 1) {
            for (Text::Run run : words.runs) {
                run.format = words.character.mergedWith(run.format);
                p.runs.append(run);
            }
        } else if (!words.character.isEmpty()) {
            Text::Run run;
            run.length = line.size();
            run.format = words.character;
            p.runs.append(run);
        }
        p.normalise();
        out.append(p);
    }
    return out;
}

/** Move @a object's embedded pictures into @a publication's asset table and
 *  point the object at them.
 *
 *  Two places can hold one: the picture itself, and a photographic border's
 *  tile. Both take the same two forms a source can — a path, an `asset:` key
 *  — plus this third one, and only this third one has anywhere else to go. */
void embedPictures(Doc::Publication *publication, Doc::PageObject *object)
{
    const QLatin1String data("data:");
    if (object->source.startsWith(data))
        object->source = QLatin1String("asset:") + publication->addAsset(object->source);
    if (object->border.name.startsWith(data)) {
        object->border.name =
            QLatin1String("asset:") + publication->addAsset(object->border.name);
    }
}

} // namespace

int Design::add(const Doc::PageObject &object, const Words &words)
{
    const int index = objects.size();
    objects.append(object);
    if (!words.text.isEmpty() && Doc::isTextual(object.type))
        text.insert(index, words);
    return index;
}

QStringList place(Doc::Publication *publication, const Design &design, const QPointF &at,
                  const QSizeF &size, bool group)
{
    QStringList ids;
    if (!publication || design.isEmpty())
        return ids;

    const double s = fitScale(design.box, size);
    for (int i = 0; i < design.objects.size(); ++i) {
        const Doc::PageObject source = transformed(design.objects.at(i), at, s);
        Doc::PageObject o = source;
        // A design can carry its pictures rather than name files. An asset
        // read out of a Serif pack holds the pack's own bitmaps — members of
        // a Zip, not files on disk — so they arrive as `data:` URIs and are
        // embedded here, where there is at last a publication to embed them
        // in. `addAsset()` is content-addressed, so the same background
        // placed ten times is stored once (`asset/Packs.h`, JAN-532).
        embedPictures(publication, &o);
        // A text object's story is made first and the frame points at it:
        // addObject() takes the object as it is, and a frame that named a
        // story that did not exist yet would be dropped by the loader's own
        // consistency pass.
        const auto words = design.text.constFind(i);
        if (words != design.text.cend() && Doc::isTextual(o.type)) {
            const QString storyId = publication->addStory();
            o.storyId = storyId;
            o.text.clear();
        }
        const QString id = publication->addObject(o);
        if (id.isEmpty())
            continue;
        ids.append(id);
        if (words != design.text.cend() && !o.storyId.isEmpty()) {
            if (const Text::Story *existing = publication->story(o.storyId)) {
                Text::Story story = *existing;
                // The frame has to be *in* the story, not merely pointed at
                // it. The flow lays a story out through the frames it lists,
                // so a story with none lays nothing out — which is how the
                // first screenshots came out with every template's words
                // missing and its panels present.
                if (!story.frames.contains(id))
                    story.addFrame(id);
                story.paragraphs = paragraphsFor(*words);
                // The scale went onto the character format, not onto the
                // story's fit scale: a design placed at half size is set in
                // half-size type, and Autofit is still free to do its own job
                // afterwards.
                if (!qFuzzyCompare(s, 1.0)) {
                    for (Text::Paragraph &p : story.paragraphs) {
                        for (Text::Run &run : p.runs) {
                            if (run.format.size)
                                run.format.size = *run.format.size * s;
                        }
                    }
                }
                publication->setStory(story);
                if (o.type == Doc::ObjectType::ArtisticText) {
                    // Artistic text "scales as artwork": its type comes down
                    // until it fits the box the design drew, and only then
                    // does the box hug the text. The other way round — an
                    // autofit on the story — never shrinks anything, because
                    // the hug grows the box first, and the poster's two-line
                    // headline grew 73pt down over the line below it
                    // (JAN-1146).
                    publication->fitTextToFrames(story.id, false, true);
                    publication->hugArtisticText(story.id);
                } else if (story.autofit != Text::Autofit::None) {
                    publication->applyAutofit(story.id);
                }
            }
        }
    }

    if (group && ids.size() > 1) {
        const QString groupId = publication->groupObjects(ids);
        if (!design.groupName.isEmpty())
            publication->setGroupName(groupId, design.groupName);
        if (design.keepProportions)
            publication->setGroupKeepsProportions(groupId, true);
    }
    return ids;
}

Doc::Publication *publicationFrom(const Design &design, const Doc::PageSetup &setup,
                                  QObject *parent)
{
    auto *publication = new Doc::Publication(parent);
    publication->setSetup(setup);

    // Inside the margins when the design is bigger than the page, at its own
    // size when it fits. A template drawn for A4 placed on A5 should be the
    // same layout smaller, not the same layout with its edges off the paper.
    const QRectF margins = setup.marginRect();
    QPointF at(0, 0);
    QSizeF into;
    if (design.box.width() > setup.width || design.box.height() > setup.height) {
        at = margins.topLeft();
        into = margins.size();
    }
    place(publication, design, at, into, /*group=*/false);
    publication->setModified(true);
    return publication;
}

QImage preview(const Design &design, const QSize &size, bool paper, const Ink::Scheme &scheme)
{
    if (design.isEmpty() || size.isEmpty())
        return {};

    // The design on a page of its own size, drawn by the page renderer. A
    // preview that painted the objects itself would be a second renderer, and
    // the first thing it would get wrong is the one thing a preview is for.
    //
    // Without paper the page is grown to whatever the objects draw, strokes
    // included. A design's box is its objects' boxes, and an outline is
    // centred on the edge of a box, so a badge with a 3pt ring had the outer
    // 1.5pt of its ring cut off on all four sides by a page exactly the size
    // of its box (JAN-983, Jan's PAGE-1: 67 of the Graphics did this). With
    // paper — a page layout, a background — the page is the point, and what
    // falls off it is meant to.
    QRectF drawn(QPointF(0, 0), design.box);
    if (!paper) {
        for (const Doc::PageObject &o : design.objects) {
            const double half = o.line.isSet() ? o.line.width / 2 : 0.0;
            drawn = drawn.united(o.bounds().adjusted(-half, -half, half, half));
            // And its photo border, which by default sits wholly outside the
            // box: cut to the box, a picture frame's border showed only the
            // inner sliver of its design, so Double Rule, Beaded, Dotted,
            // Scallop, Torn and Brush drew as no border at all and Film as
            // the Plain band (JAN-1117).
            drawn = drawn.united(Paint::borderBounds(o.border, o.bounds(), 1.0));
        }
    }
    Doc::PageSetup setup;
    setup.width = qMax(1.0, drawn.width());
    setup.height = qMax(1.0, drawn.height());
    Doc::Publication scratch;
    scratch.setSetup(setup);
    // **And a scheme.** Everything in a design is painted in scheme *numbers*
    // so that a theme change reaches it, and a number means nothing without a
    // scheme to look it up in — a scratch publication without one draws every
    // asset blank, which is exactly what the first screenshots showed.
    scratch.setScheme(scheme.isEmpty() ? Ink::presetSchemes().first() : scheme);
    place(&scratch, design, -drawn.topLeft(), QSizeF(), /*group=*/false);

    QImage image = Render::thumbnail(&scratch, 0, size);
    if (paper || image.isNull())
        return image;

    // Without paper: the same drawing over nothing, which is what an asset
    // swatch wants. Render::thumbnail() fills the page, so the page is drawn
    // again transparently and the objects over it.
    QImage bare(image.size(), QImage::Format_ARGB32_Premultiplied);
    bare.fill(Qt::transparent);
    const double scale = qMin(double(image.width()) / setup.width,
                              double(image.height()) / setup.height);
    QPainter p(&bare);
    p.setRenderHint(QPainter::Antialiasing, true);
    Render::Options options;
    options.scale = scale;
    options.origin = QPointF((image.width() - setup.width * scale) / 2.0,
                             (image.height() - setup.height * scale) / 2.0);
    options.frameEdges = false;
    options.flowIndicators = false;
    Render::paintPage(p, &scratch, 0, options);
    p.end();
    return bare;
}

QJsonObject toJson(const Design &design)
{
    QJsonObject root;
    root[QStringLiteral("w")] = design.box.width();
    if (!design.groupName.isEmpty())
        root[QStringLiteral("groupName")] = design.groupName;
    if (design.keepProportions)
        root[QStringLiteral("keepProportions")] = true;
    root[QStringLiteral("h")] = design.box.height();
    QJsonArray objects;
    for (int i = 0; i < design.objects.size(); ++i) {
        QJsonObject o = design.objects.at(i).toJson();
        const auto words = design.text.constFind(i);
        if (words != design.text.cend()) {
            QJsonObject w;
            w[QStringLiteral("text")] = words->text;
            if (!words->character.isEmpty())
                w[QStringLiteral("character")] = words->character.toJson();
            if (!words->paragraph.isEmpty())
                w[QStringLiteral("paragraph")] = words->paragraph.toJson();
            if (!words->runs.isEmpty()) {
                QJsonArray runs;
                for (const Text::Run &run : words->runs)
                    runs.append(run.toJson());
                w[QStringLiteral("runs")] = runs;
            }
            o[QStringLiteral("words")] = w;
        }
        objects.append(o);
    }
    root[QStringLiteral("objects")] = objects;
    return root;
}

Design fromJson(const QJsonObject &o)
{
    Design design;
    design.box = QSizeF(o.value(QStringLiteral("w")).toDouble(),
                        o.value(QStringLiteral("h")).toDouble());
    design.groupName = o.value(QStringLiteral("groupName")).toString();
    design.keepProportions = o.value(QStringLiteral("keepProportions")).toBool();
    const QJsonArray objects = o.value(QStringLiteral("objects")).toArray();
    for (const QJsonValue &v : objects) {
        const QJsonObject entry = v.toObject();
        Words words;
        if (entry.contains(QStringLiteral("words"))) {
            const QJsonObject w = entry.value(QStringLiteral("words")).toObject();
            words.text = w.value(QStringLiteral("text")).toString();
            words.character =
                Text::CharFormat::fromJson(w.value(QStringLiteral("character")).toObject());
            words.paragraph =
                Text::ParaFormat::fromJson(w.value(QStringLiteral("paragraph")).toObject());
            for (const QJsonValue &run : w.value(QStringLiteral("runs")).toArray())
                words.runs.append(Text::Run::fromJson(run.toObject()));
        }
        design.add(Doc::PageObject::fromJson(entry), words);
    }
    if (design.box.isEmpty()) {
        // A design stored without a box — or hand-written — takes the bounding
        // box of what is in it, so it still places and still previews.
        QRectF bounds;
        for (const Doc::PageObject &object : design.objects)
            bounds = bounds.isNull() ? object.bounds() : bounds.united(object.bounds());
        design.box = bounds.size();
    }
    return design;
}

Design fromPage(const Doc::Publication *publication, int pageIndex, const QStringList &ids)
{
    Design design;
    if (!publication || pageIndex < 0 || pageIndex >= publication->pageCount())
        return design;

    const Doc::Page &page = publication->page(pageIndex);
    QVector<const Doc::PageObject *> taken;
    for (const Doc::PageObject &object : page.objects) {
        if (!ids.isEmpty() && !ids.contains(object.id))
            continue;
        taken.append(&object);
    }
    if (taken.isEmpty())
        return design;

    // A selection is captured relative to its own bounding box, so it can be
    // dropped anywhere; a whole page is captured relative to the page, so the
    // layout survives.
    QPointF origin;
    if (!ids.isEmpty()) {
        QRectF bounds;
        for (const Doc::PageObject *object : taken)
            bounds = bounds.isNull() ? object->bounds() : bounds.united(object->bounds());
        origin = bounds.topLeft();
        design.box = bounds.size();
    } else {
        design.box = publication->setup().size();
    }

    for (const Doc::PageObject *object : taken) {
        Doc::PageObject o = *object;
        o.id.clear();   // a placed copy is a new object, not the same one twice
        o.groupId.clear();
        o.box.translate(-origin);
        Words words;
        if (Doc::isTextual(o.type) && !o.storyId.isEmpty()) {
            if (const Text::Story *story = publication->story(o.storyId)) {
                words.text = story->plainText();
                // The formatting of the first run is the design's: a captured
                // design is a starting point to edit, not a transcript of
                // every run in the story.
                if (!story->paragraphs.isEmpty()) {
                    words.paragraph = story->paragraphs.first().format;
                    if (!story->paragraphs.first().runs.isEmpty())
                        words.character = story->paragraphs.first().runs.first().format;
                }
            }
        }
        o.storyId.clear();
        design.add(o, words);
    }
    return design;
}

} // namespace Asset
