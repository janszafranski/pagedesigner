#include "AiLayout.h"

#include "Publication.h"

#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cmath>

namespace Doc::AiLayout {

namespace {

const QString kDefaultFont = QStringLiteral("Noto Sans");

std::optional<QColor> colourOf(const QJsonValue &v)
{
    if (!v.isString())
        return std::nullopt;
    const QString s = v.toString().trimmed();
    if (s.isEmpty() || s.compare(QLatin1String("none"), Qt::CaseInsensitive) == 0)
        return std::nullopt;
    const QColor c = QColor::fromString(s);
    if (!c.isValid())
        return std::nullopt;
    return c;
}

bool number(const QJsonObject &o, const char *key, double *out)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (!v.isDouble() || !std::isfinite(v.toDouble()))
        return false;
    *out = v.toDouble();
    return true;
}

Text::Align alignOf(const QString &s)
{
    if (s == QLatin1String("centre") || s == QLatin1String("center"))
        return Text::Align::Centre;
    if (s == QLatin1String("right"))
        return Text::Align::Right;
    if (s == QLatin1String("justify"))
        return Text::Align::Justify;
    return Text::Align::Left;
}

Qt::Alignment qtAlign(Text::Align a)
{
    switch (a) {
    case Text::Align::Centre:
        return Qt::AlignHCenter;
    case Text::Align::Right:
        return Qt::AlignRight;
    case Text::Align::Justify:
        return Qt::AlignJustify;
    default:
        return Qt::AlignLeft;
    }
}

Ink::Colour ink(const QColor &c)
{
    return Ink::Colour::rgb8(c.red(), c.green(), c.blue(), c.alpha());
}

/** The first `{` to the last `}`: the JSON with whatever a model wrapped it
 *  in — a sentence, a ```json fence — cut away. */
QByteArray jsonIn(const QString &answer)
{
    const int from = answer.indexOf(QLatin1Char('{'));
    if (from < 0)
        return {};
    const int to = answer.lastIndexOf(QLatin1Char('}'));
    // No closing brace at all is an answer that was cut off: hand it on as it
    // is, so the parser says so rather than "that was not a layout".
    if (to <= from)
        return answer.mid(from).toUtf8();
    return answer.mid(from, to - from + 1).toUtf8();
}

bool readItem(const QJsonObject &o, const QSizeF &page, Item *item)
{
    const QString type = o.value(QLatin1String("type")).toString();
    item->name = o.value(QLatin1String("name")).toString().left(80);

    if (type == QLatin1String("line")) {
        double x1, y1, x2, y2;
        if (!number(o, "x1", &x1) || !number(o, "y1", &y1) || !number(o, "x2", &x2)
            || !number(o, "y2", &y2))
            return false;
        item->kind = Item::Kind::Line;
        item->from = QPointF(x1, y1);
        item->to = QPointF(x2, y2);
        if (item->from == item->to)
            return false;
        item->line = colourOf(o.value(QLatin1String("line"))).value_or(QColor(Qt::black));
        double w = 1.0;
        if (number(o, "lineWidth", &w))
            item->lineWidth = qBound(0.25, w, 40.0);
        return true;
    }

    double x, y, w, h;
    if (!number(o, "x", &x) || !number(o, "y", &y) || !number(o, "w", &w) || !number(o, "h", &h))
        return false;
    if (w < 1.0 || h < 1.0)
        return false;
    // Anything wholly off the page is a mistake, not a design.
    const QRectF box(x, y, w, h);
    if (!box.intersects(QRectF(QPointF(0, 0), page)))
        return false;
    item->box = box;

    if (type == QLatin1String("text")) {
        item->kind = Item::Kind::Text;
        item->text = o.value(QLatin1String("text")).toString();
        if (item->text.trimmed().isEmpty())
            return false;
        item->font = o.value(QLatin1String("font")).toString().trimmed();
        double size = 12.0;
        if (number(o, "size", &size))
            item->size = qBound(4.0, size, 400.0);
        item->bold = o.value(QLatin1String("bold")).toBool();
        item->italic = o.value(QLatin1String("italic")).toBool();
        item->colour = colourOf(o.value(QLatin1String("colour"))).value_or(QColor(Qt::black));
        item->align = alignOf(o.value(QLatin1String("align")).toString());
        return true;
    }
    if (type == QLatin1String("rect") || type == QLatin1String("ellipse")) {
        item->kind = type == QLatin1String("rect") ? Item::Kind::Rectangle : Item::Kind::Ellipse;
        item->fill = colourOf(o.value(QLatin1String("fill")));
        item->line = colourOf(o.value(QLatin1String("line")));
        if (!item->fill && !item->line)
            return false; // invisible: nothing to edit and nothing to see
        double lw = 1.0;
        if (number(o, "lineWidth", &lw))
            item->lineWidth = qBound(0.25, lw, 40.0);
        double r = 0.0;
        if (number(o, "radius", &r))
            item->cornerRadius = qBound(0.0, r, qMin(w, h) / 2.0);
        return true;
    }
    if (type == QLatin1String("image")) {
        item->kind = Item::Kind::Picture;
        const QString what = o.value(QLatin1String("description")).toString().trimmed();
        if (item->name.isEmpty())
            item->name = what.isEmpty() ? QStringLiteral("Picture") : what.left(80);
        return true;
    }
    return false;
}

} // namespace

QString systemPrompt()
{
    return QStringLiteral(
        "You design pages for PAGEdesigner, a desktop publishing application. "
        "Reply with one JSON object and nothing else: no prose, no code fence.\n\n"
        "Shape:\n"
        "{\"pages\": [ {\"background\": \"#RRGGBB\" or null, \"items\": [ item, ... ]}, ... ]}\n\n"
        "An item is one of:\n"
        "{\"type\":\"text\", \"name\":str, \"x\":num, \"y\":num, \"w\":num, \"h\":num, "
        "\"text\":str, \"font\":str, \"size\":num, \"bold\":bool, \"italic\":bool, "
        "\"colour\":\"#RRGGBB\", \"align\":\"left\"|\"centre\"|\"right\"|\"justify\"}\n"
        "{\"type\":\"rect\"|\"ellipse\", \"name\":str, \"x\":num, \"y\":num, \"w\":num, "
        "\"h\":num, \"fill\":\"#RRGGBB\" or null, \"line\":\"#RRGGBB\" or null, "
        "\"lineWidth\":num, \"radius\":num}\n"
        "{\"type\":\"line\", \"name\":str, \"x1\":num, \"y1\":num, \"x2\":num, \"y2\":num, "
        "\"line\":\"#RRGGBB\", \"lineWidth\":num}\n"
        "{\"type\":\"image\", \"name\":str, \"x\":num, \"y\":num, \"w\":num, \"h\":num, "
        "\"description\":str}\n\n"
        "Rules:\n"
        "- Every measurement is in points (1/72 inch). The origin is the top-left "
        "corner of the page and y grows downwards.\n"
        "- Keep every item inside the page, and keep text at least 30 points from the "
        "edges unless it is deliberately full-bleed.\n"
        "- Items are drawn in order, so put backgrounds and panels before the text on "
        "them.\n"
        "- Text: \"size\" is in points. Use \\n between paragraphs. Make each text box "
        "tall enough for its text at that size (about size × 1.4 per line). Write real, "
        "finished copy for the request, not lorem ipsum.\n"
        "- Fonts: use Noto Sans, Noto Serif or DejaVu Sans unless the request names one.\n"
        "- Pictures: an \"image\" item is an empty picture frame the person fills later; "
        "say in \"description\" what belongs there.\n"
        "- Give every item a short \"name\", which is what the Layers panel shows.\n"
        "- Produce exactly the number of pages asked for.");
}

QString userPrompt(const QString &request, const QSizeF &pagePoints, int pages)
{
    return QStringLiteral("Page size: %1 × %2 points. Pages: %3.\n\nRequest: %4")
        .arg(QString::number(pagePoints.width(), 'f', 1),
             QString::number(pagePoints.height(), 'f', 1), QString::number(pages),
             request.trimmed());
}

bool parse(const QString &answer, const QSizeF &pagePoints, int maxPages, Layout *out,
           QString *error)
{
    const auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    const QByteArray json = jsonIn(answer);
    if (json.isEmpty())
        return fail(QStringLiteral("The AI answered, but not with a page layout. Try again, "
                                   "or say more about what the page is for."));
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject())
        return fail(QStringLiteral("The AI's layout was cut short or garbled, so nothing was "
                                   "made. Try again — a shorter request helps."));
    const QJsonArray pages = doc.object().value(QLatin1String("pages")).toArray();
    if (pages.isEmpty())
        return fail(QStringLiteral("The AI's answer had no pages in it, so nothing was made."));

    Layout layout;
    for (const QJsonValue &pv : pages) {
        if (layout.pages.size() >= maxPages)
            break;
        const QJsonObject po = pv.toObject();
        Page page;
        page.background = colourOf(po.value(QLatin1String("background")));
        for (const QJsonValue &iv : po.value(QLatin1String("items")).toArray()) {
            Item item;
            if (iv.isObject() && readItem(iv.toObject(), pagePoints, &item))
                page.items.append(item);
            else
                ++layout.skipped;
        }
        if (!page.items.isEmpty() || page.background)
            layout.pages.append(page);
    }
    if (layout.pages.isEmpty())
        return fail(QStringLiteral("The AI's layout had nothing PAGEdesigner could build, so "
                                   "nothing was made. Try again."));
    *out = layout;
    return true;
}

QStringList build(const Layout &layout, Publication *pub, bool reuseCurrentPage)
{
    QStringList ids;
    if (!pub)
        return ids;
    const QStringList families = QFontDatabase::families();
    const QSizeF size(pub->setup().width, pub->setup().height);
    const int start = pub->currentPageIndex();
    int first = -1;

    for (int i = 0; i < layout.pages.size(); ++i) {
        const Page &page = layout.pages.at(i);
        int index;
        if (i == 0 && reuseCurrentPage)
            index = start;
        else
            index = pub->addPage(reuseCurrentPage ? start + i - 1 : start + i);
        if (first < 0)
            first = index;
        pub->setCurrentPageIndex(index);

        if (page.background) {
            PageObject o;
            o.type = ObjectType::Rectangle;
            o.name = QStringLiteral("Background");
            o.box = QRectF(QPointF(0, 0), size);
            o.fill = Ink::Fill::solid(ink(*page.background));
            o.line = Ink::Stroke::none();
            ids.append(pub->addObject(o));
        }

        for (const Item &item : page.items) {
            switch (item.kind) {
            case Item::Kind::Text: {
                const QString id = pub->addTextFrame(item.box);
                PageObject o = *pub->object(id);
                o.name = item.name.isEmpty() ? QStringLiteral("Text") : item.name;
                const QString family =
                    !item.font.isEmpty() && families.contains(item.font) ? item.font
                                                                         : kDefaultFont;
                o.style.family = family;
                o.style.size = item.size;
                o.style.bold = item.bold;
                o.style.italic = item.italic;
                o.style.colour = ink(item.colour);
                o.style.align = qtAlign(item.align);
                pub->updateObject(o);

                // The formatting goes into the story, run by run, because that
                // is where the Character and Paragraph panels read and write
                // it: a frame default alone would look right and then edit
                // wrong.
                Text::Story story = *pub->storyForFrame(id);
                story.paragraphs.clear();
                Text::CharFormat cf;
                cf.family = family;
                cf.size = item.size;
                cf.bold = item.bold;
                cf.italic = item.italic;
                cf.colour = ink(item.colour);
                for (const QString &line : item.text.split(QLatin1Char('\n'))) {
                    Text::Paragraph p;
                    p.text = line;
                    p.format.align = item.align;
                    if (!line.isEmpty()) {
                        Text::Run run;
                        run.length = line.size();
                        run.format = cf;
                        p.runs = {run};
                    }
                    story.paragraphs.append(p);
                }
                pub->setStory(story);
                ids.append(id);
                break;
            }
            case Item::Kind::Rectangle:
            case Item::Kind::Ellipse: {
                PageObject o;
                o.type = item.kind == Item::Kind::Rectangle ? ObjectType::Rectangle
                                                            : ObjectType::Ellipse;
                o.name = item.name.isEmpty()
                    ? (item.kind == Item::Kind::Rectangle ? QStringLiteral("Rectangle")
                                                          : QStringLiteral("Ellipse"))
                    : item.name;
                o.box = item.box;
                o.fill = item.fill ? Ink::Fill::solid(ink(*item.fill)) : Ink::Fill::none();
                o.line = item.line ? Ink::Stroke::solid(ink(*item.line), item.lineWidth)
                                   : Ink::Stroke::none();
                o.cornerRadius = item.cornerRadius;
                ids.append(pub->addObject(o));
                break;
            }
            case Item::Kind::Line: {
                PageObject o;
                o.type = ObjectType::Line;
                o.name = item.name.isEmpty() ? QStringLiteral("Line") : item.name;
                // A line runs from its box's top-left to its bottom-right; one
                // that rises to the right is the same box flipped.
                o.box = QRectF(item.from, item.to).normalized();
                const QPointF d = item.to - item.from;
                o.flipH = (d.x() < 0) != (d.y() < 0) && d.x() != 0 && d.y() != 0;
                o.line = Ink::Stroke::solid(ink(*item.line), item.lineWidth);
                ids.append(pub->addObject(o));
                break;
            }
            case Item::Kind::Picture: {
                const QString id = pub->addPictureFrame(item.box);
                PageObject o = *pub->object(id);
                o.name = item.name;
                pub->updateObject(o);
                ids.append(id);
                break;
            }
            }
        }
    }
    if (first >= 0)
        pub->setCurrentPageIndex(first);
    return ids;
}

} // namespace Doc::AiLayout
