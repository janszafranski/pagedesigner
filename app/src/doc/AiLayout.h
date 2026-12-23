#pragma once

#include "../text/TextFormat.h"

#include <QColor>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

// What Create with AI asks a model for, and how the answer becomes a
// publication (JAN-994).
//
// The model is asked for a layout as JSON — pages, and on each page text
// frames, rectangles, ellipses, lines and picture placeholders, in points —
// never for a picture of a page. The answer is checked against that shape
// here, and only then built, out of the same objects a person would draw:
// text frames with their own stories, shapes with a fill and a line, empty
// picture frames. So everything the model made can be selected, moved,
// retyped and restyled, and the whole of it is one undo step because the
// caller wraps build() in one UndoStack::begin()/commit().
namespace Doc {

class Publication;

namespace AiLayout {

struct Item
{
    enum class Kind { Text, Rectangle, Ellipse, Line, Picture };
    Kind kind = Kind::Text;
    QString name;
    QRectF box;           // points, page coordinates; for a line, p1 → p2 below
    QPointF from, to;     // a line's two ends
    // text
    QString text;
    QString font;
    double size = 12.0;
    bool bold = false;
    bool italic = false;
    QColor colour = Qt::black;
    Text::Align align = Text::Align::Left;
    // shapes and lines
    std::optional<QColor> fill;
    std::optional<QColor> line;
    double lineWidth = 1.0;
    double cornerRadius = 0.0;
};

struct Page
{
    std::optional<QColor> background;
    QVector<Item> items;
};

struct Layout
{
    QVector<Page> pages;
    /** Items the answer held that could not be used — an unknown type, a
     *  box with no size. Reported, not fatal: one bad shape should not cost
     *  somebody the other twenty. */
    int skipped = 0;
};

/** The instructions sent as the system prompt: the JSON shape and the rules
 *  for it. Fixed text, so it is the same on every request. */
QString systemPrompt();
/** The user's request with the page size and count it is to be laid out on. */
QString userPrompt(const QString &request, const QSizeF &pagePoints, int pages);

/** Read a model's answer. Tolerates prose or a ``` fence around the JSON,
 *  because not every provider can be made to return bare JSON. False, with a
 *  sentence for a person in @a error, when there is no usable layout in it.
 *  Pages beyond @a maxPages are dropped. */
bool parse(const QString &answer, const QSizeF &pagePoints, int maxPages, Layout *out,
           QString *error);

/** Build @a layout into @a publication. When @a reuseCurrentPage is true the
 *  first layout page goes onto the current page (a new, empty publication);
 *  otherwise every layout page is a new page inserted after the current one,
 *  so nothing already there is covered. Returns the ids of the objects made,
 *  and leaves the first page built as the current page. */
QStringList build(const Layout &layout, Publication *publication, bool reuseCurrentPage);

} // namespace AiLayout
} // namespace Doc
