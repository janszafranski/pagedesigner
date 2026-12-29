// The colour half of Publication, and PageObject's colours.
//
// This is Publication's fourth file — Publication.cpp is the pages and the
// objects, TextFlow.cpp the stories, Arrange.cpp the object operations,
// Pictures.cpp the pictures, and this is the palette, the scheme, the object
// styles, colour management and the operations that change how an object
// looks. One class, five files, each one subject.

#include "Publication.h"

#include <QSet>
#include <QtMath>

#include <algorithm>

namespace Doc {

// ---------------------------------------------------- an object's colours

QVector<Ink::Colour> PageObject::colours() const
{
    QVector<Ink::Colour> out;
    const auto take = [&out](const Ink::Colour &c) {
        if (c.isSet())
            out.append(c);
    };
    const auto takeFill = [&take](const Ink::Fill &f) {
        for (const Ink::Stop &s : f.stops)
            take(s.colour);
    };
    takeFill(fill);
    takeFill(line.fill);
    take(border.colour);
    out += effects.colours();
    // A field object's one TextStyle. Story text is in the story, which the
    // publication walks separately: the colours of a hundred-page manuscript
    // belong to the story and not to each frame showing it.
    if (isTextual(type) && storyId.isEmpty())
        take(style.colour);
    if (type == ObjectType::QrCode) {
        take(qr.foreground);
        take(qr.background);
    }
    return out;
}

int PageObject::replaceColour(const Ink::Colour &from, const Ink::Colour &to)
{
    int changed = 0;
    const auto swap = [&from, &to, &changed](Ink::Colour &c) {
        if (c == from) {
            c = to;
            ++changed;
        }
    };
    const auto swapFill = [&swap](Ink::Fill &f) {
        for (Ink::Stop &s : f.stops)
            swap(s.colour);
    };
    swapFill(fill);
    swapFill(line.fill);
    swap(border.colour);
    changed += effects.replaceColour(from, to);
    if (isTextual(type) && storyId.isEmpty())
        swap(style.colour);
    if (type == ObjectType::QrCode) {
        swap(qr.foreground);
        swap(qr.background);
    }
    return changed;
}

// ------------------------------------------------------------- the palette

void Publication::setPalette(const Ink::Palette &palette)
{
    if (m_palette.toJson() == palette.toJson())
        return;
    m_palette = palette;
    touch();
}

QVector<Ink::Colour> Publication::coloursUsed() const
{
    return colourSweep(true);
}

QVector<Ink::Colour> Publication::coloursOnPage() const
{
    return colourSweep(false);
}

QVector<Ink::Colour> Publication::colourSweep(bool includeUnusedStyles) const
{
    QVector<Ink::Colour> out;
    QSet<QString> seen;
    const auto add = [&out, &seen](const Ink::Colour &c) {
        if (!c.isSet())
            return;
        // Keyed by the colour's own JSON, which is the one representation that
        // is exactly as fine-grained as Colour::operator== is.
        const QString key = QString::number(Ink::qHash(c));
        if (seen.contains(key))
            return;
        seen.insert(key);
        out.append(c);
    };

    for (const Page &page : m_pages)
        for (const PageObject &o : page.objects)
            for (const Ink::Colour &c : o.colours())
                add(c);
    for (const Master &master : m_masters) {
        for (const PageObject &o : master.objects)
            for (const Ink::Colour &c : o.colours())
                add(c);
        for (const PageObject &o : master.rightObjects)
            for (const Ink::Colour &c : o.colours())
                add(c);
    }
    // The text, which is where most of a publication's colour actually is: a
    // run's own colour where it has one, and the colour its paragraph's style
    // resolves to where it has not — because that is the colour that will be
    // printed.
    for (const QString &id : m_storyOrder) {
        const auto story = m_stories.constFind(id);
        if (story == m_stories.cend())
            continue;
        for (const Text::Paragraph &paragraph : story->paragraphs) {
            const QString styleName = paragraph.style.isEmpty() ? story->baseStyle
                                                                : paragraph.style;
            const Text::ResolvedChar resolved = m_textStyles.resolveStyleChar(styleName);
            add(resolved.colour);
            if (resolved.highlight.isSet())
                add(resolved.highlight);
            if (resolved.outline.isSet())
                add(resolved.outline);
            for (const Text::Run &run : paragraph.runs) {
                if (run.format.colour)
                    add(*run.format.colour);
                if (run.format.highlight)
                    add(*run.format.highlight);
                if (run.format.outline)
                    add(*run.format.outline);
            }
        }
    }
    // The named styles. Colour that is in the publication even where no object
    // is using it — which the palette wants and a plate list must not have.
    if (includeUnusedStyles) {
        for (const Text::Style &style : m_textStyles.styles()) {
            if (style.character.colour)
                add(*style.character.colour);
            if (style.character.highlight)
                add(*style.character.highlight);
            if (style.character.outline)
                add(*style.character.outline);
        }
    }
    return out;
}

int Publication::collectUsedColours()
{
    int added = 0;
    for (const Ink::Colour &c : coloursUsed())
        if (m_palette.collect(c))
            ++added;
    if (added > 0)
        touch();
    return added;
}

bool Publication::defineInk(const Ink::Spot &ink)
{
    if (!m_palette.defineInk(ink))
        return false;
    touch();
    return true;
}

bool Publication::makeSpot(const QString &swatchName)
{
    if (!m_palette.makeSpot(swatchName))
        return false;
    touch();
    return true;
}

int Publication::replaceColour(const Ink::Colour &from, const Ink::Colour &to)
{
    if (from == to || !from.isSet())
        return 0;
    int changed = 0;

    for (Page &page : m_pages)
        for (PageObject &o : page.objects)
            changed += o.replaceColour(from, to);
    for (Master &master : m_masters) {
        for (PageObject &o : master.objects)
            changed += o.replaceColour(from, to);
        for (PageObject &o : master.rightObjects)
            changed += o.replaceColour(from, to);
    }

    // The text. A run's colour is optional — unset means "whatever the style
    // says" — so only the runs that actually carry the colour are touched, and
    // the styles are swapped separately.
    for (const QString &id : m_storyOrder) {
        const auto found = m_stories.find(id);
        if (found == m_stories.end())
            continue;
        bool touchedStory = false;
        for (Text::Paragraph &paragraph : found->paragraphs) {
            for (Text::Run &run : paragraph.runs) {
                if (run.format.colour && *run.format.colour == from) {
                    run.format.colour = to;
                    ++changed;
                    touchedStory = true;
                }
                if (run.format.highlight && *run.format.highlight == from) {
                    run.format.highlight = to;
                    ++changed;
                    touchedStory = true;
                }
                if (run.format.outline && *run.format.outline == from) {
                    run.format.outline = to;
                    ++changed;
                    touchedStory = true;
                }
            }
        }
        if (touchedStory)
            m_layouts.remove(id);
    }
    changed += m_textStyles.replaceColour(from, to);

    // The palette and the scheme. Replacing a colour that a scheme slot holds
    // has to change the slot, or the next redraw would put the old colour
    // straight back on every object using that number.
    changed += m_palette.replace(from, to);
    for (int slot = 1; slot <= Ink::Scheme::Slots; ++slot) {
        if (m_scheme.colourFor(slot) == from) {
            m_scheme.setColourFor(slot, to);
            ++changed;
        }
    }

    if (changed > 0) {
        m_layouts.clear();
        touch();
        Q_EMIT storiesChanged();
    }
    return changed;
}

// -------------------------------------------------------------- the scheme

void Publication::setScheme(const Ink::Scheme &scheme)
{
    if (m_scheme == scheme)
        return;
    m_scheme = scheme;
    // Nothing else to do, and that is the whole point of the indirection: the
    // objects hold slot numbers, so every one of them has just been repainted
    // by this assignment (`X9` p. 98).
    touch();
}

void Publication::setSchemeColour(int slot, const Ink::Colour &colour)
{
    if (slot < 1 || slot > Ink::Scheme::Slots)
        return;
    if (m_scheme.colourFor(slot) == colour)
        return;
    if (m_scheme.id.isEmpty()) {
        // Editing a slot of a publication with no scheme makes one, rather
        // than quietly doing nothing.
        m_scheme.id = QStringLiteral("custom");
        m_scheme.name = QStringLiteral("Custom");
    }
    m_scheme.setColourFor(slot, colour);
    touch();
}

int Publication::applySchemeToExistingColours(const Ink::Scheme &scheme)
{
    // `X9` p. 100: a publication built from scratch has no scheme numbers on
    // anything, so extending a scheme to it means deciding which of its
    // colours is which number. The decision here is by **use**: the colour
    // that appears most often becomes scheme colour 1, the next 2, and so on
    // through the five. That is the mapping a person would make by hand for a
    // publication set in one colour and an accent, which is most of them.
    QVector<Ink::Colour> colours;
    QVector<int> counts;
    const auto count = [&colours, &counts](const Ink::Colour &c) {
        if (!c.isSet() || c.isNamed())
            return;
        for (int i = 0; i < colours.size(); ++i) {
            if (colours[i] == c) {
                ++counts[i];
                return;
            }
        }
        colours.append(c);
        counts.append(1);
    };
    for (const Page &page : m_pages)
        for (const PageObject &o : page.objects)
            for (const Ink::Colour &c : o.colours())
                count(c);
    for (const Master &master : m_masters)
        for (const PageObject &o : master.objects)
            for (const Ink::Colour &c : o.colours())
                count(c);
    if (colours.isEmpty())
        return 0;

    QVector<int> order(colours.size());
    for (int i = 0; i < order.size(); ++i)
        order[i] = i;
    std::stable_sort(order.begin(), order.end(),
                     [&counts](int a, int b) { return counts[a] > counts[b]; });

    beginBulk();
    setScheme(scheme);
    int changed = 0;
    // Not `slots`: Qt's moc keywords claim that word.
    const int numbered = std::min(int(order.size()), int(Ink::Scheme::Slots));
    for (int slot = 1; slot <= numbered; ++slot) {
        const Ink::Colour was = colours[order[slot - 1]];
        // The slot keeps the colour that was already there — this is not a
        // recolouring, it is giving the colours names — and then every use of
        // it becomes a reference to the number. Applying a different scheme
        // afterwards is what recolours the publication.
        m_scheme.setColourFor(slot, scheme.colourFor(slot).isSet() ? scheme.colourFor(slot)
                                                                   : was);
        changed += replaceColour(was, Ink::Colour::schemeSlot(slot));
    }
    endBulk();
    if (changed > 0)
        touch();
    return changed;
}

// --------------------------------------------------------------------- cms

void Publication::setColourManagement(const Ink::CmsSettings &settings)
{
    if (m_cmsSettings == settings)
        return;
    m_cmsSettings = settings;
    m_cms.reset();
    touch();
}

const Ink::Cms &Publication::cms() const
{
    if (!m_cms)
        m_cms = std::make_shared<Ink::Cms>(m_cmsSettings);
    return *m_cms;
}

Ink::Context Publication::inkContext() const
{
    Ink::Context context;
    context.palette = &m_palette;
    context.scheme = m_scheme.isEmpty() ? nullptr : &m_scheme;
    context.cms = &cms();
    return context;
}

QStringList Publication::plates() const
{
    return Ink::platesFor(coloursOnPage(), inkContext());
}

// ----------------------------------------------------------- object styles

const ObjectStyle *Publication::objectStyle(const QString &name) const
{
    for (const ObjectStyle &s : m_objectStyles)
        if (s.name == name)
            return &s;
    return nullptr;
}

bool Publication::setObjectStyle(const ObjectStyle &style)
{
    if (style.name.isEmpty())
        return false;
    bool found = false;
    for (ObjectStyle &s : m_objectStyles) {
        if (s.name == style.name) {
            s = style;
            found = true;
            break;
        }
    }
    if (!found)
        m_objectStyles.append(style);
    // "Any time you want to alter some aspect of a style, you simply change
    // the style definition. Instantly, all objects in your publication sharing
    // that style update accordingly" (`X5` p. 214).
    refreshObjectStyle(style.name);
    touch();
    return true;
}

bool Publication::removeObjectStyle(const QString &name)
{
    for (int i = 0; i < m_objectStyles.size(); ++i) {
        if (m_objectStyles[i].name != name)
            continue;
        m_objectStyles.removeAt(i);
        // The objects keep how they look and lose the link, which is what
        // deleting a style has to mean: deleting a thumbnail must not restyle
        // the publication.
        clearObjectStyle(QStringList());
        touch();
        return true;
    }
    return false;
}

int Publication::refreshObjectStyle(const QString &name)
{
    const ObjectStyle *style = objectStyle(name);
    if (!style)
        return 0;
    int changed = 0;
    const auto apply = [style, &changed](QVector<PageObject> &objects) {
        for (PageObject &o : objects)
            if (o.objectStyle == style->name && style->applyTo(o))
                ++changed;
    };
    for (Page &page : m_pages)
        apply(page.objects);
    for (Master &master : m_masters) {
        apply(master.objects);
        apply(master.rightObjects);
    }
    if (changed > 0)
        touch();
    return changed;
}

int Publication::applyObjectStyle(const QStringList &ids, const QString &name)
{
    const ObjectStyle *style = objectStyle(name);
    if (!style)
        return 0;
    int changed = 0;
    QVector<PageObject> &objects = mutableObjects();
    for (PageObject &o : objects) {
        if (!ids.contains(o.id) || o.locked)
            continue;
        if (style->applyTo(o))
            ++changed;
    }
    if (changed > 0)
        touch();
    return changed;
}

bool Publication::saveObjectStyle(const QString &name, const QString &objectId,
                                  const QString &category)
{
    const PageObject *o = object(objectId);
    if (!o || name.isEmpty())
        return false;
    ObjectStyle style = ObjectStyle::fromObject(name, *o, category);
    if (style.isEmpty())
        return false;
    // Saving the style also links the object to it, which is what the Styles
    // panel's Save Current as Style does: the object you made the style from
    // is using it.
    if (!setObjectStyle(style))
        return false;
    return applyObjectStyle({objectId}, name) >= 0;
}

int Publication::clearObjectStyle(const QStringList &ids)
{
    int cleared = 0;
    const auto clear = [&ids, &cleared, this](QVector<PageObject> &objects) {
        for (PageObject &o : objects) {
            if (o.objectStyle.isEmpty())
                continue;
            // An empty list means "every object whose style is not there any
            // more" — what removeObjectStyle() needs. A list means those
            // objects, whatever their style.
            const bool unlinkAll = ids.isEmpty();
            if (unlinkAll ? objectStyle(o.objectStyle) != nullptr : !ids.contains(o.id))
                continue;
            o.objectStyle.clear();
            ++cleared;
        }
    };
    for (Page &page : m_pages)
        clear(page.objects);
    for (Master &master : m_masters) {
        clear(master.objects);
        clear(master.rightObjects);
    }
    if (cleared > 0)
        touch();
    return cleared;
}

// ------------------------------------------------- appearance, as operations

/** The shared body of the appearance setters: walk the current page's or
 *  master's objects, skip the locked ones, apply @a change, and count what
 *  actually altered. */
template<typename Change>
static int changeObjects(QVector<PageObject> &objects, const QStringList &ids, Change change)
{
    int changed = 0;
    for (PageObject &o : objects) {
        if (!ids.contains(o.id) || o.locked)
            continue;
        if (change(o))
            ++changed;
    }
    return changed;
}

int Publication::setObjectFill(const QStringList &ids, const Ink::Fill &fill)
{
    const int changed = changeObjects(mutableObjects(), ids, [&fill](PageObject &o) {
        if (o.fill == fill)
            return false;
        o.fill = fill;
        return true;
    });
    if (changed > 0)
        touch();
    return changed;
}

int Publication::setObjectStroke(const QStringList &ids, const Ink::Stroke &stroke)
{
    const int changed = changeObjects(mutableObjects(), ids, [&stroke](PageObject &o) {
        if (o.line == stroke)
            return false;
        o.line = stroke;
        return true;
    });
    if (changed > 0)
        touch();
    return changed;
}

int Publication::setObjectTransparency(const QStringList &ids,
                                       const Ink::Transparency &transparency)
{
    const int changed =
        changeObjects(mutableObjects(), ids, [&transparency](PageObject &o) {
            if (o.transparency == transparency)
                return false;
            o.transparency = transparency;
            return true;
        });
    if (changed > 0)
        touch();
    return changed;
}

int Publication::setObjectBorder(const QStringList &ids, const Ink::Border &border)
{
    const int changed = changeObjects(mutableObjects(), ids, [&border](PageObject &o) {
        if (o.border == border)
            return false;
        o.border = border;
        return true;
    });
    if (changed > 0)
        touch();
    return changed;
}

int Publication::setObjectEffects(const QStringList &ids, const Effects &effects)
{
    const int changed = changeObjects(mutableObjects(), ids, [&effects](PageObject &o) {
        if (o.effects == effects)
            return false;
        o.effects = effects;
        return true;
    });
    if (changed > 0)
        touch();
    return changed;
}

int Publication::setObjectFillColour(const QStringList &ids, const Ink::Colour &colour)
{
    const int changed = changeObjects(mutableObjects(), ids, [&colour](PageObject &o) {
        Ink::Fill fill = o.fill;
        if (!colour.isSet()) {
            fill = Ink::Fill::none();
        } else if (fill.isNone()) {
            fill = Ink::Fill::solid(colour);
        } else {
            // Keep the fill's type: applying a swatch to an object with a
            // gradient on it changes the gradient's start colour rather than
            // flattening the gradient, which is what X9 does and what the
            // §9.26 bar's Start Colour control implies.
            fill.setColour(colour);
        }
        if (o.fill == fill)
            return false;
        o.fill = fill;
        return true;
    });
    if (changed > 0)
        touch();
    return changed;
}

int Publication::setObjectLineColour(const QStringList &ids, const Ink::Colour &colour)
{
    const int changed = changeObjects(mutableObjects(), ids, [&colour](PageObject &o) {
        Ink::Stroke line = o.line;
        if (!colour.isSet()) {
            line.fill = Ink::Fill::none();
        } else {
            if (line.fill.isNone())
                line.fill = Ink::Fill::solid(colour);
            else
                line.fill.setColour(colour);
            // A line that had no width gets one, or setting its colour would
            // appear to do nothing.
            if (line.width <= 0 && !line.hairline)
                line.width = 1.0;
            if (line.style == Ink::LineStyle::None)
                line.style = Ink::LineStyle::Single;
        }
        if (o.line == line)
            return false;
        o.line = line;
        return true;
    });
    if (changed > 0)
        touch();
    return changed;
}

} // namespace Doc
