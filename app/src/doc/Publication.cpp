#include "Publication.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QTransform>
#include <QUuid>
#include <QtMath>

#include <algorithm>

namespace Doc {

namespace {

struct TypeRow
{
    ObjectType type;
    const char *token;
    const char *name;
};

QJsonArray stringArray(const QStringList &list)
{
    QJsonArray a;
    for (const QString &s : list)
        a.append(s);
    return a;
}

QStringList stringList(const QJsonValue &v)
{
    QStringList out;
    for (const QJsonValue &item : v.toArray())
        out.append(item.toString());
    return out;
}

const TypeRow kTypes[] = {
    {ObjectType::Rectangle, "rect", "Rectangle"},
    {ObjectType::Ellipse, "ellipse", "Ellipse"},
    {ObjectType::Line, "line", "Line"},
    {ObjectType::TextFrame, "text", "Text frame"},
    {ObjectType::ArtisticText, "artistic", "Artistic text"},
    {ObjectType::Picture, "picture", "Picture"},
    {ObjectType::Pdf, "pdf", "Placed PDF"},
    {ObjectType::SmartShape, "shape", "Smart shape"},
    {ObjectType::Curves, "curve", "Curve"},
    {ObjectType::QrCode, "qr-code", "QR code"},
    {ObjectType::Table, "table", "Table"},
    {ObjectType::Chart, "chart", "Chart"},
    {ObjectType::Calendar, "calendar", "Calendar"},
    {ObjectType::Connector, "connector", "Connector"},
};

QString alignToken(Qt::Alignment a)
{
    if (a & Qt::AlignHCenter)
        return QStringLiteral("centre");
    if (a & Qt::AlignRight)
        return QStringLiteral("right");
    if (a & Qt::AlignJustify)
        return QStringLiteral("justify");
    return QStringLiteral("left");
}

Qt::Alignment alignFromToken(const QString &t)
{
    if (t == QLatin1String("centre") || t == QLatin1String("center"))
        return Qt::AlignHCenter;
    if (t == QLatin1String("right"))
        return Qt::AlignRight;
    if (t == QLatin1String("justify"))
        return Qt::AlignJustify;
    return Qt::AlignLeft;
}

} // namespace

QString typeToken(ObjectType type)
{
    for (const TypeRow &r : kTypes) {
        if (r.type == type)
            return QString::fromLatin1(r.token);
    }
    return QStringLiteral("rect");
}

ObjectType typeFromToken(const QString &token, bool *ok)
{
    for (const TypeRow &r : kTypes) {
        if (QLatin1String(r.token) == token) {
            if (ok)
                *ok = true;
            return r.type;
        }
    }
    if (ok)
        *ok = false;
    return ObjectType::Rectangle;
}

QString typeName(ObjectType type)
{
    for (const TypeRow &r : kTypes) {
        if (r.type == type)
            return QString::fromLatin1(r.name);
    }
    return QStringLiteral("Object");
}

bool isTextual(ObjectType type)
{
    return type == ObjectType::TextFrame || type == ObjectType::ArtisticText;
}

QString fieldToken(Field field)
{
    switch (field) {
    case Field::PageNumber:
        return QStringLiteral("page-number");
    case Field::PageCount:
        return QStringLiteral("page-count");
    case Field::None:
        break;
    }
    return {};
}

Field fieldFromToken(const QString &token, bool *ok)
{
    if (ok)
        *ok = true;
    if (token == QLatin1String("page-number"))
        return Field::PageNumber;
    if (token == QLatin1String("page-count"))
        return Field::PageCount;
    if (ok)
        *ok = token.isEmpty();
    return Field::None;
}

// ------------------------------------------------------------- page numbers

QString numberStyleToken(NumberStyle style)
{
    switch (style) {
    case NumberStyle::RomanUpper:
        return QStringLiteral("roman-upper");
    case NumberStyle::RomanLower:
        return QStringLiteral("roman-lower");
    case NumberStyle::AlphaUpper:
        return QStringLiteral("alpha-upper");
    case NumberStyle::AlphaLower:
        return QStringLiteral("alpha-lower");
    case NumberStyle::Arabic:
        break;
    }
    return QStringLiteral("arabic");
}

NumberStyle numberStyleFromToken(const QString &token, bool *ok)
{
    if (ok)
        *ok = true;
    if (token == QLatin1String("roman-upper"))
        return NumberStyle::RomanUpper;
    if (token == QLatin1String("roman-lower"))
        return NumberStyle::RomanLower;
    if (token == QLatin1String("alpha-upper"))
        return NumberStyle::AlphaUpper;
    if (token == QLatin1String("alpha-lower"))
        return NumberStyle::AlphaLower;
    if (ok)
        *ok = token.isEmpty() || token == QLatin1String("arabic");
    return NumberStyle::Arabic;
}

QString numberStyleName(NumberStyle style)
{
    switch (style) {
    case NumberStyle::RomanUpper:
        return QStringLiteral("I, II, III");
    case NumberStyle::RomanLower:
        return QStringLiteral("i, ii, iii");
    case NumberStyle::AlphaUpper:
        return QStringLiteral("A, B, C");
    case NumberStyle::AlphaLower:
        return QStringLiteral("a, b, c");
    case NumberStyle::Arabic:
        break;
    }
    return QStringLiteral("1, 2, 3");
}

namespace {

QString roman(int number)
{
    static const struct
    {
        int value;
        const char *glyph;
    } table[] = {{1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"},
                 {50, "L"},   {40, "XL"},  {10, "X"},  {9, "IX"},   {5, "V"},   {4, "IV"},
                 {1, "I"}};
    QString out;
    for (const auto &row : table) {
        while (number >= row.value) {
            out += QLatin1String(row.glyph);
            number -= row.value;
        }
    }
    return out;
}

/** 1 is A, 26 is Z, 27 is AA — spreadsheet-column lettering, which is what a
 *  publication numbered in letters needs past the twenty-sixth page. */
QString alpha(int number)
{
    QString out;
    while (number > 0) {
        const int digit = (number - 1) % 26;
        out.prepend(QChar(char16_t(u'A' + digit)));
        number = (number - 1) / 26;
    }
    return out;
}

} // namespace

QString formatNumber(int number, NumberStyle style)
{
    const int n = qMax(1, number);
    switch (style) {
    case NumberStyle::RomanUpper:
        return roman(n);
    case NumberStyle::RomanLower:
        return roman(n).toLower();
    case NumberStyle::AlphaUpper:
        return alpha(n);
    case NumberStyle::AlphaLower:
        return alpha(n).toLower();
    case NumberStyle::Arabic:
        break;
    }
    return QString::number(n);
}

// --------------------------------------------------------- guides and layers

QJsonObject Guide::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")] = id;
    o[QStringLiteral("axis")] = orientation == Qt::Horizontal ? QStringLiteral("h")
                                                              : QStringLiteral("v");
    o[QStringLiteral("at")] = position;
    if (sticky)
        o[QStringLiteral("sticky")] = true;
    return o;
}

Guide Guide::fromJson(const QJsonObject &o)
{
    Guide g;
    g.id = o.value(QStringLiteral("id")).toString();
    if (g.id.isEmpty())
        g.id = newId();
    g.orientation = o.value(QStringLiteral("axis")).toString() == QLatin1String("v")
        ? Qt::Vertical
        : Qt::Horizontal;
    g.position = o.value(QStringLiteral("at")).toDouble();
    g.sticky = o.value(QStringLiteral("sticky")).toBool(false);
    return g;
}

QJsonObject Layer::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")] = id;
    o[QStringLiteral("name")] = name;
    if (!visible)
        o[QStringLiteral("visible")] = false;
    if (locked)
        o[QStringLiteral("locked")] = true;
    if (!printable)
        o[QStringLiteral("printable")] = false;
    if (!qFuzzyCompare(opacity, 1.0))
        o[QStringLiteral("opacity")] = opacity;
    if (colour.isValid())
        o[QStringLiteral("colour")] = colour.name(QColor::HexRgb);
    return o;
}

Layer Layer::fromJson(const QJsonObject &o)
{
    Layer l;
    l.id = o.value(QStringLiteral("id")).toString();
    if (l.id.isEmpty())
        l.id = newId();
    l.name = o.value(QStringLiteral("name")).toString(QStringLiteral("Layer"));
    l.visible = o.value(QStringLiteral("visible")).toBool(true);
    l.locked = o.value(QStringLiteral("locked")).toBool(false);
    l.printable = o.value(QStringLiteral("printable")).toBool(true);
    l.opacity = o.value(QStringLiteral("opacity")).toDouble(1.0);
    const QString c = o.value(QStringLiteral("colour")).toString();
    if (!c.isEmpty())
        l.colour = QColor(c);
    return l;
}

QJsonObject Section::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("start")] = start;
    if (!name.isEmpty())
        o[QStringLiteral("name")] = name;
    if (!continueNumbering)
        o[QStringLiteral("continue")] = false;
    if (startNumber != 1)
        o[QStringLiteral("startNumber")] = startNumber;
    if (style != NumberStyle::Arabic)
        o[QStringLiteral("style")] = numberStyleToken(style);
    if (!prefix.isEmpty())
        o[QStringLiteral("prefix")] = prefix;
    return o;
}

Section Section::fromJson(const QJsonObject &o)
{
    Section s;
    s.start = o.value(QStringLiteral("start")).toBool(false);
    s.name = o.value(QStringLiteral("name")).toString();
    s.continueNumbering = o.value(QStringLiteral("continue")).toBool(true);
    s.startNumber = o.value(QStringLiteral("startNumber")).toInt(1);
    s.style = numberStyleFromToken(o.value(QStringLiteral("style")).toString());
    s.prefix = o.value(QStringLiteral("prefix")).toString();
    return s;
}

bool TextStyle::operator==(const TextStyle &o) const
{
    return family == o.family && qFuzzyCompare(size, o.size) && bold == o.bold
        && italic == o.italic && underline == o.underline
        && qFuzzyCompare(lineHeight, o.lineHeight) && colour == o.colour && align == o.align
        && qFuzzyCompare(inset, o.inset) && columns == o.columns
        && qFuzzyCompare(columnGap, o.columnGap) && verticalAlign == o.verticalAlign;
}

// ---------------------------------------------------------------- PageObject

void PageObject::scaleGeometry(double sx, double sy)
{
    if (qFuzzyCompare(sx, 1.0) && qFuzzyCompare(sy, 1.0))
        return;
    if (type == ObjectType::Curves)
        curve.scale(sx, sy);
    if (!clip.isEmpty())
        clip.scale(sx, sy);
    for (QPointF &point : mesh.points)
        point = QPointF(point.x() * sx, point.y() * sy);
    // A picture's pan is measured in points inside the frame, so a resized
    // frame has to carry it along or the picture jumps as the handle is
    // dragged (`P5`, parity G).
    picture.pan = QPointF(picture.pan.x() * sx, picture.pan.y() * sy);
    // A moved centre of rotation keeps its place on the object (JAN-1103).
    if (pivot)
        pivot = QPointF(pivot->x() * sx, pivot->y() * sy);
    // A table's rows and columns are its own, so dragging a handle scales
    // them rather than leaving a 3cm table inside a 6cm box.
    if (hasTable() && !table.isEmpty()) {
        const QSizeF was = table.size();
        table.scaleTo(QSizeF(was.width() * sx, was.height() * sy));
    }
    for (QPointF &point : connectorRoute)
        point = QPointF(point.x() * sx, point.y() * sy);
}

QPointF PageObject::pivotOnPage() const
{
    const QPointF centre = box.normalized().center();
    return pivot ? transform().map(centre + *pivot) : centre;
}

QTransform PageObject::transform() const
{
    QTransform t;
    const bool turned = !qFuzzyIsNull(rotation);
    const bool sheared = !qFuzzyIsNull(shearX) || !qFuzzyIsNull(shearY);
    if (!turned && !sheared && !flipH && !flipV)
        return t;

    const QPointF centre = box.normalized().center();
    t.translate(centre.x(), centre.y());
    if (turned)
        t.rotate(rotation);
    if (sheared) {
        // Shear is specified in degrees, as the Rotate tool and the Transform
        // panel both show it, and a shear of 89° is a very long way — which is
        // why the specification stops there.
        const double sx = qTan(qDegreesToRadians(qBound(-89.0, shearX, 89.0)));
        const double sy = qTan(qDegreesToRadians(qBound(-89.0, shearY, 89.0)));
        t.shear(sx, sy);
    }
    if (flipH || flipV)
        t.scale(flipH ? -1 : 1, flipV ? -1 : 1);
    t.translate(-centre.x(), -centre.y());
    return t;
}

QPainterPath PageObject::localPath() const
{
    const QRectF b = box.normalized();
    const QSizeF size = b.size();
    QPainterPath path;

    switch (type) {
    case ObjectType::Picture:
    case ObjectType::Pdf:
        // §9.16's fourteen picture-frame shapes are the Smart Shape table's,
        // so a shaped frame is a picture with a `shapeId` and nothing else
        // new: one shape table, one outline, fourteen frames for free.
        if (!shapeId.isEmpty())
            path = Shapes::path(shapeId, size, shapeParameters);
        else
            path.addRect(QRectF(QPointF(0, 0), size));
        break;
    case ObjectType::SmartShape:
        path = Shapes::path(shapeId, size, shapeParameters);
        break;
    case ObjectType::Curves:
        path = curve.path();
        break;
    case ObjectType::Connector:
        // The route itself, so the hit test follows the line a person can see
        // rather than the rectangle around it. An unrouted connector — one
        // read from a file before `syncConnectors()` has run — falls back to
        // its box's diagonal, which is where its two ends are.
        if (connectorRoute.size() >= 2) {
            path = Content::pathThrough(connector, connectorRoute);
        } else {
            path.moveTo(0, 0);
            path.lineTo(size.width(), size.height());
        }
        break;
    case ObjectType::Ellipse:
        path.addEllipse(QRectF(QPointF(0, 0), size));
        break;
    case ObjectType::Line:
        path.moveTo(0, 0);
        path.lineTo(size.width(), size.height());
        break;
    case ObjectType::Rectangle:
        if (cornerRadius > 0)
            path.addRoundedRect(QRectF(QPointF(0, 0), size), cornerRadius, cornerRadius);
        else
            path.addRect(QRectF(QPointF(0, 0), size));
        break;
    default:
        path.addRect(QRectF(QPointF(0, 0), size));
        break;
    }

    if (!clip.isEmpty())
        path = path.intersected(clip.path());
    if (mesh.isOn())
        path = warpPath(mesh, size, path);
    return path;
}

QPainterPath PageObject::outline() const
{
    const QRectF b = box.normalized();
    QPainterPath path = localPath();
    path.translate(b.topLeft());
    const QTransform t = transform();
    return t.isIdentity() ? path : t.map(path);
}

QRectF PageObject::bounds() const
{
    const QRectF b = box.normalized();
    const QTransform t = transform();
    // A warped object leaves its box: a bulge pushes its edges out and an arch
    // lifts its top, and a selection rectangle that still showed the box
    // would not contain what it is selecting.
    if (mesh.isOn() || type == ObjectType::Curves || type == ObjectType::SmartShape) {
        const QRectF shape = outline().boundingRect();
        if (!shape.isNull())
            return shape.united(t.isIdentity() ? b : t.mapRect(b));
    }
    if (t.isIdentity())
        return b;
    return t.mapRect(b);
}

bool PageObject::contains(const QPointF &point) const
{
    const QRectF b = box.normalized();
    const QTransform t = transform();
    if (!t.isIdentity()) {
        // Put the point back in the object's own frame and test there, which
        // is one inversion rather than a transformed test per shape.
        bool invertible = false;
        const QTransform back = t.inverted(&invertible);
        if (!invertible)
            return false;
        PageObject plain = *this;
        plain.rotation = 0;
        plain.shearX = plain.shearY = 0;
        plain.flipH = plain.flipV = false;
        return plain.contains(back.map(point));
    }

    // A connector joins the three shapes whose hit test is their outline
    // rather than their box: it has no fill, so clicking the empty triangle
    // inside an elbow must not select it (parity F).
    if (type == ObjectType::Curves || type == ObjectType::SmartShape
        || type == ObjectType::Connector || mesh.isOn() || !clip.isEmpty()) {
        QPainterPath path = localPath();
        path.translate(b.topLeft());
        if (fill.isSet() && path.contains(point))
            return true;
        // An unfilled curve is its line and nothing else: clicking the hole in
        // the middle of an outlined ring must not select it.
        QPainterPathStroker stroker;
        stroker.setWidth(qMax(4.0, line.width + 3.0));
        return stroker.createStroke(path).contains(point);
    }

    {
        if (type == ObjectType::Line) {
            // A line has no area, so a hit is "within a few points of it".
            const QLineF l(b.topLeft(), b.bottomRight());
            const double tolerance = qMax(3.0, line.width);
            // The distance from the point to the line, with the foot of the
            // perpendicular clamped to the segment — so the ends of a line are
            // ends and not the start of an infinitely long hit area.
            const QPointF d = l.p2() - l.p1();
            const double len2 = d.x() * d.x() + d.y() * d.y();
            if (qFuzzyIsNull(len2))
                return QLineF(l.p1(), point).length() <= tolerance;
            double t = ((point.x() - l.x1()) * d.x() + (point.y() - l.y1()) * d.y()) / len2;
            t = qBound(0.0, t, 1.0);
            const QPointF nearest = l.p1() + t * d;
            return QLineF(nearest, point).length() <= tolerance;
        }
        if (type == ObjectType::Ellipse) {
            if (b.width() <= 0 || b.height() <= 0)
                return false;
            const double nx = (point.x() - b.center().x()) / (b.width() / 2.0);
            const double ny = (point.y() - b.center().y()) / (b.height() / 2.0);
            return nx * nx + ny * ny <= 1.0;
        }
        return b.contains(point);
    }
}

Content::BuiltCalendar PageObject::builtCalendar() const
{
    Content::BuiltCalendar built;
    built.table = table;
    built.days = calendarDays;
    return built;
}

void PageObject::setBuiltCalendar(const Content::BuiltCalendar &built)
{
    table = built.table;
    calendarDays = built.days;
}

bool Credit::requiresAttribution() const
{
    // "CC BY-SA 4.0", "CC-BY-4.0", "cc by-nc 2.0": every Creative Commons
    // licence but CC0 has BY in it, and BY is the clause that asks for credit.
    QString words = licence.toUpper();
    words.replace(QLatin1Char('-'), QLatin1Char(' '));
    return words.simplified().startsWith(QLatin1String("CC BY"));
}

QJsonObject Credit::toJson() const
{
    QJsonObject o;
    const auto put = [&o](const char *key, const QString &value) {
        if (!value.isEmpty())
            o[QLatin1String(key)] = value;
    };
    put("source", source);
    put("url", url);
    put("title", title);
    put("creator", creator);
    put("creatorUrl", creatorUrl);
    put("licence", licence);
    put("licenceUrl", licenceUrl);
    put("attribution", attribution);
    return o;
}

Credit Credit::fromJson(const QJsonObject &o)
{
    Credit c;
    c.source = o.value(QStringLiteral("source")).toString();
    c.url = o.value(QStringLiteral("url")).toString();
    c.title = o.value(QStringLiteral("title")).toString();
    c.creator = o.value(QStringLiteral("creator")).toString();
    c.creatorUrl = o.value(QStringLiteral("creatorUrl")).toString();
    c.licence = o.value(QStringLiteral("licence")).toString();
    c.licenceUrl = o.value(QStringLiteral("licenceUrl")).toString();
    c.attribution = o.value(QStringLiteral("attribution")).toString();
    return c;
}

bool PageObject::wantsAltText() const
{
    switch (type) {
    case ObjectType::Picture:
        return !source.isEmpty();
    case ObjectType::Pdf:
    case ObjectType::QrCode:
    case ObjectType::Chart:
        return true;
    default:
        return false;
    }
}

QJsonObject PageObject::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")] = id;
    o[QStringLiteral("type")] = typeToken(type);
    if (!name.isEmpty())
        o[QStringLiteral("name")] = name;
    o[QStringLiteral("x")] = box.x();
    o[QStringLiteral("y")] = box.y();
    o[QStringLiteral("w")] = box.width();
    o[QStringLiteral("h")] = box.height();
    if (!qFuzzyIsNull(rotation))
        o[QStringLiteral("rotation")] = rotation;
    if (!qFuzzyIsNull(shearX))
        o[QStringLiteral("shearX")] = shearX;
    if (!qFuzzyIsNull(shearY))
        o[QStringLiteral("shearY")] = shearY;
    if (pivot)
        o[QStringLiteral("pivot")] = QJsonObject{{QStringLiteral("x"), pivot->x()},
                                                 {QStringLiteral("y"), pivot->y()}};
    if (flipH)
        o[QStringLiteral("flipH")] = true;
    if (flipV)
        o[QStringLiteral("flipV")] = true;
    if (!qFuzzyCompare(opacity, 1.0))
        o[QStringLiteral("opacity")] = opacity;
    if (locked)
        o[QStringLiteral("locked")] = true;
    if (positionLocked)
        o[QStringLiteral("positionLocked")] = true;
    if (hidden)
        o[QStringLiteral("hidden")] = true;
    if (!layerId.isEmpty())
        o[QStringLiteral("layer")] = layerId;
    if (!stuckTo.isEmpty())
        o[QStringLiteral("stuckTo")] = stringArray(stuckTo);
    if (field != Field::None)
        o[QStringLiteral("field")] = fieldToken(field);
    // The `P6` appearance (docs/FORMATS.md §2.6). `fill` and `line` are
    // objects from version 3 on; a version 1 or 2 file's strings still read,
    // which is why the keys did not have to change name when the model did.
    if (fill.isSet())
        o[QStringLiteral("fill")] = fill.toJson();
    if (line.isSet())
        o[QStringLiteral("line")] = line.toJson();
    if (transparency.isSet())
        o[QStringLiteral("transparency")] = transparency.toJson();
    if (border.isSet())
        o[QStringLiteral("border")] = border.toJson();
    if (effects.isSet() || !effects.on)
        o[QStringLiteral("effects")] = effects.toJson();
    if (!objectStyle.isEmpty())
        o[QStringLiteral("objectStyle")] = objectStyle;
    if (!qFuzzyIsNull(cornerRadius))
        o[QStringLiteral("cornerRadius")] = cornerRadius;
    if (!text.isEmpty())
        o[QStringLiteral("text")] = text;
    if (!source.isEmpty()) {
        o[QStringLiteral("source")] = source;
        if (type == ObjectType::Pdf)
            o[QStringLiteral("sourcePage")] = sourcePage;
    }

    // The `P3` additions. Each is written only when it is set, the same rule
    // the rest of the object follows (docs/FORMATS.md §2.1).
    if (!storyId.isEmpty())
        o[QStringLiteral("story")] = storyId;
    if (balanceColumns)
        o[QStringLiteral("balanceColumns")] = true;
    if (wrap.isOn())
        o[QStringLiteral("wrap")] = wrap.toJson();
    if (path.isOn())
        o[QStringLiteral("path")] = path.toJson();
    if (anchor.isAnchored())
        o[QStringLiteral("anchor")] = anchor.toJson();

    // The `P4` additions (docs/FORMATS.md §2.3).
    if (!curve.isEmpty())
        o[QStringLiteral("curve")] = curve.toJson();
    if (!shapeId.isEmpty()) {
        o[QStringLiteral("shape")] = shapeId;
        if (!shapeParameters.isEmpty()) {
            QJsonArray parameters;
            for (double v : shapeParameters)
                parameters.append(v);
            o[QStringLiteral("shapeParameters")] = parameters;
        }
    }
    if (mesh.isSet())
        o[QStringLiteral("mesh")] = mesh.toJson();
    if (!groupId.isEmpty())
        o[QStringLiteral("group")] = groupId;
    if (!gridCell.isNull())
        o[QStringLiteral("gridCell")] =
            QJsonArray{gridCell.x(), gridCell.y(), gridCell.width(), gridCell.height()};
    if (!clip.isEmpty())
        o[QStringLiteral("clip")] = clip.toJson();

    // The `P5` additions (docs/FORMATS.md §2.5). A picture that has not been
    // touched writes nothing, so a publication of ordinary placed photographs
    // carries no picture keys at all.
    if (type == ObjectType::Picture || type == ObjectType::Pdf)
        o[QStringLiteral("picture")] = picture.toJson();
    if (type == ObjectType::QrCode)
        o[QStringLiteral("qr")] = qr.toJson();

    if (isTextual(type) || !text.isEmpty()) {
        QJsonObject s;
        s[QStringLiteral("family")] = style.family;
        s[QStringLiteral("size")] = style.size;
        if (style.bold)
            s[QStringLiteral("bold")] = true;
        if (style.italic)
            s[QStringLiteral("italic")] = true;
        if (style.underline)
            s[QStringLiteral("underline")] = true;
        s[QStringLiteral("lineHeight")] = style.lineHeight;
        s[QStringLiteral("colour")] = style.colour.toJson();
        s[QStringLiteral("align")] = alignToken(style.align);
        s[QStringLiteral("inset")] = style.inset;
        if (style.columns != 1) {
            s[QStringLiteral("columns")] = style.columns;
            s[QStringLiteral("columnGap")] = style.columnGap;
        }
        // Written only when it is not the default, so a file written before
        // this control existed reads back byte for byte.
        if (style.verticalAlign != Text::VerticalAlign::Top)
            s[QStringLiteral("verticalAlign")] = Text::verticalAlignToken(style.verticalAlign);
        o[QStringLiteral("style")] = s;
    }

    // --- the `P7` structured content (parity F) ---------------------------
    // Each is written only when it is the object's own: a rectangle does not
    // carry an empty table, and a file written before this phase reads back
    // identically.
    if (hasTable() && !table.isEmpty())
        o[QStringLiteral("table")] = table.toJson();
    if (type == ObjectType::Calendar) {
        o[QStringLiteral("calendar")] = calendar.toJson();
        QJsonArray days;
        for (const Content::CalendarDay &day : calendarDays)
            days.append(day.toJson());
        o[QStringLiteral("calendarDays")] = days;
    }
    if (type == ObjectType::Chart)
        o[QStringLiteral("chart")] = chart.toJson();
    if (type == ObjectType::Connector) {
        o[QStringLiteral("connector")] = connector.toJson();
        QJsonArray route;
        for (const QPointF &point : connectorRoute) {
            route.append(point.x());
            route.append(point.y());
        }
        o[QStringLiteral("connectorRoute")] = route;
    }
    if (!connectionPoints.isEmpty()) {
        QJsonArray points;
        for (const Content::ConnectionPoint &point : connectionPoints)
            points.append(point.toJson());
        o[QStringLiteral("connectionPoints")] = points;
    }
    if (form.isSet())
        o[QStringLiteral("form")] = form.toJson();
    if (!link.isEmpty()) {
        o[QStringLiteral("link")] = link;
        if (!linkTooltip.isEmpty())
            o[QStringLiteral("linkTooltip")] = linkTooltip;
        if (linkNewWindow)
            o[QStringLiteral("linkNewWindow")] = true;
    }
    if (!altText.isEmpty())
        o[QStringLiteral("altText")] = altText;
    if (decorative)
        o[QStringLiteral("decorative")] = true;
    if (!credit.isEmpty())
        o[QStringLiteral("credit")] = credit.toJson();
    if (generated == Generated::Contents) {
        o[QStringLiteral("generated")] = QStringLiteral("contents");
        o[QStringLiteral("toc")] = toc.toJson();
    } else if (generated == Generated::Index) {
        o[QStringLiteral("generated")] = QStringLiteral("index");
        o[QStringLiteral("index")] = index.toJson();
    }
    return o;
}

PageObject PageObject::fromJson(const QJsonObject &o)
{
    PageObject obj;
    obj.id = o.value(QStringLiteral("id")).toString();
    if (obj.id.isEmpty())
        obj.id = newId();
    obj.type = typeFromToken(o.value(QStringLiteral("type")).toString());
    obj.name = o.value(QStringLiteral("name")).toString();
    obj.box = QRectF(o.value(QStringLiteral("x")).toDouble(),
                     o.value(QStringLiteral("y")).toDouble(),
                     o.value(QStringLiteral("w")).toDouble(),
                     o.value(QStringLiteral("h")).toDouble());
    obj.rotation = o.value(QStringLiteral("rotation")).toDouble(0.0);
    obj.shearX = o.value(QStringLiteral("shearX")).toDouble(0.0);
    obj.shearY = o.value(QStringLiteral("shearY")).toDouble(0.0);
    if (o.value(QStringLiteral("pivot")).isObject()) {
        const QJsonObject at = o.value(QStringLiteral("pivot")).toObject();
        obj.pivot = QPointF(at.value(QStringLiteral("x")).toDouble(),
                            at.value(QStringLiteral("y")).toDouble());
    }
    obj.flipH = o.value(QStringLiteral("flipH")).toBool(false);
    obj.flipV = o.value(QStringLiteral("flipV")).toBool(false);
    obj.opacity = o.value(QStringLiteral("opacity")).toDouble(1.0);
    obj.locked = o.value(QStringLiteral("locked")).toBool(false);
    obj.positionLocked = o.value(QStringLiteral("positionLocked")).toBool(false);
    obj.hidden = o.value(QStringLiteral("hidden")).toBool(false);
    obj.layerId = o.value(QStringLiteral("layer")).toString();
    obj.stuckTo = stringList(o.value(QStringLiteral("stuckTo")));
    obj.field = fieldFromToken(o.value(QStringLiteral("field")).toString());
    obj.fill = Ink::Fill::fromJson(o.value(QStringLiteral("fill")));
    obj.line = Ink::Stroke::fromJson(o.value(QStringLiteral("line")));
    // A version 1 or 2 file kept the line's width in a key of its own beside
    // a line colour that was a string. Both are read here, and a line colour
    // with no width is the half-pound rule those files meant by it.
    if (o.value(QStringLiteral("line")).isString()) {
        obj.line.width = o.value(QStringLiteral("lineWidth")).toDouble(0.0);
        if (obj.line.fill.isSet() && qFuzzyIsNull(obj.line.width))
            obj.line.width = 0.5;
    }
    obj.transparency =
        Ink::Transparency::fromJson(o.value(QStringLiteral("transparency")).toObject());
    obj.border = Ink::Border::fromJson(o.value(QStringLiteral("border")).toObject());
    if (o.contains(QStringLiteral("effects")))
        obj.effects = Effects::fromJson(o.value(QStringLiteral("effects")).toObject());
    obj.objectStyle = o.value(QStringLiteral("objectStyle")).toString();
    obj.cornerRadius = o.value(QStringLiteral("cornerRadius")).toDouble(0.0);
    obj.text = o.value(QStringLiteral("text")).toString();
    obj.source = o.value(QStringLiteral("source")).toString();
    obj.sourcePage = o.value(QStringLiteral("sourcePage")).toInt(1);
    obj.storyId = o.value(QStringLiteral("story")).toString();
    obj.balanceColumns = o.value(QStringLiteral("balanceColumns")).toBool(false);
    obj.wrap = TextWrap::fromJson(o.value(QStringLiteral("wrap")).toObject());
    obj.path = PathSettings::fromJson(o.value(QStringLiteral("path")).toObject());
    obj.anchor = Anchor::fromJson(o.value(QStringLiteral("anchor")).toObject());

    obj.curve = Curve::fromJson(o.value(QStringLiteral("curve")).toObject());
    obj.shapeId = o.value(QStringLiteral("shape")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("shapeParameters")).toArray())
        obj.shapeParameters.append(qBound(0.0, v.toDouble(), 1.0));
    // A Smart Shape whose parameters are missing — a file from before one was
    // added, or a hand edit — takes the shape's own defaults rather than zero,
    // which would square off every rounded corner in the publication.
    if (obj.type == ObjectType::SmartShape) {
        const QVector<double> fallback = Shapes::defaults(obj.shapeId);
        while (obj.shapeParameters.size() < fallback.size())
            obj.shapeParameters.append(fallback.at(obj.shapeParameters.size()));
    }
    obj.mesh = Mesh::fromJson(o.value(QStringLiteral("mesh")).toObject());
    obj.groupId = o.value(QStringLiteral("group")).toString();
    {
        const QJsonArray cell = o.value(QStringLiteral("gridCell")).toArray();
        if (cell.size() == 4 && cell.at(2).toInt() > 0 && cell.at(3).toInt() > 0)
            obj.gridCell = QRect(cell.at(0).toInt(), cell.at(1).toInt(), cell.at(2).toInt(),
                                 cell.at(3).toInt());
    }
    obj.clip = Curve::fromJson(o.value(QStringLiteral("clip")).toObject());
    obj.picture = Pic::Settings::fromJson(o.value(QStringLiteral("picture")).toObject());
    obj.qr = Pic::QrSettings::fromJson(o.value(QStringLiteral("qr")).toObject());

    const QJsonObject s = o.value(QStringLiteral("style")).toObject();
    if (!s.isEmpty()) {
        TextStyle st;
        st.family = s.value(QStringLiteral("family")).toString(st.family);
        st.size = s.value(QStringLiteral("size")).toDouble(st.size);
        st.bold = s.value(QStringLiteral("bold")).toBool(false);
        st.italic = s.value(QStringLiteral("italic")).toBool(false);
        st.underline = s.value(QStringLiteral("underline")).toBool(false);
        st.lineHeight = s.value(QStringLiteral("lineHeight")).toDouble(st.lineHeight);
        const Ink::Colour c = Ink::Colour::fromJson(s.value(QStringLiteral("colour")));
        if (c.isSet())
            st.colour = c;
        st.align = alignFromToken(s.value(QStringLiteral("align")).toString());
        st.inset = s.value(QStringLiteral("inset")).toDouble(st.inset);
        st.columns = qMax(1, s.value(QStringLiteral("columns")).toInt(1));
        st.columnGap = s.value(QStringLiteral("columnGap")).toDouble(st.columnGap);
        st.verticalAlign =
            Text::verticalAlignFromToken(s.value(QStringLiteral("verticalAlign")).toString());
        obj.style = st;
    }

    if (o.contains(QStringLiteral("table")))
        obj.table = Content::Table::fromJson(o.value(QStringLiteral("table")).toObject());
    if (o.contains(QStringLiteral("calendar")))
        obj.calendar =
            Content::CalendarSettings::fromJson(o.value(QStringLiteral("calendar")).toObject());
    for (const QJsonValue &v : o.value(QStringLiteral("calendarDays")).toArray())
        obj.calendarDays.append(Content::CalendarDay::fromJson(v.toObject()));
    if (o.contains(QStringLiteral("chart")))
        obj.chart = Content::Chart::fromJson(o.value(QStringLiteral("chart")).toObject());
    if (o.contains(QStringLiteral("connector")))
        obj.connector =
            Content::Connector::fromJson(o.value(QStringLiteral("connector")).toObject());
    {
        const QJsonArray route = o.value(QStringLiteral("connectorRoute")).toArray();
        for (int i = 0; i + 1 < route.size(); i += 2)
            obj.connectorRoute.append(QPointF(route.at(i).toDouble(),
                                              route.at(i + 1).toDouble()));
    }
    for (const QJsonValue &v : o.value(QStringLiteral("connectionPoints")).toArray())
        obj.connectionPoints.append(Content::ConnectionPoint::fromJson(v.toObject()));
    obj.form = Content::FormField::fromJson(o.value(QStringLiteral("form")).toObject());
    obj.link = o.value(QStringLiteral("link")).toString();
    obj.linkTooltip = o.value(QStringLiteral("linkTooltip")).toString();
    obj.linkNewWindow = o.value(QStringLiteral("linkNewWindow")).toBool(false);
    obj.altText = o.value(QStringLiteral("altText")).toString();
    obj.decorative = o.value(QStringLiteral("decorative")).toBool(false);
    obj.credit = Credit::fromJson(o.value(QStringLiteral("credit")).toObject());
    const QString generatedToken = o.value(QStringLiteral("generated")).toString();
    if (generatedToken == QLatin1String("contents")) {
        obj.generated = Generated::Contents;
        obj.toc = Content::TocSettings::fromJson(o.value(QStringLiteral("toc")).toObject());
    } else if (generatedToken == QLatin1String("index")) {
        obj.generated = Generated::Index;
        obj.index =
            Content::IndexSettings::fromJson(o.value(QStringLiteral("index")).toObject());
    }
    return obj;
}

// ----------------------------------------------------------------- PageSetup

PageSetup PageSetup::a4Portrait()
{
    PageSetup s;
    s.width = Units::pointsFrom(210.0, Units::Unit::Millimetres);
    s.height = Units::pointsFrom(297.0, Units::Unit::Millimetres);
    const double margin = Units::pointsFrom(15.0, Units::Unit::Millimetres);
    s.marginLeft = s.marginRight = s.marginTop = s.marginBottom = margin;
    s.bleed = Units::pointsFrom(3.0, Units::Unit::Millimetres);
    s.stockId = QStringLiteral("a4");
    // The dot grid is on ruler units (`X5` p. 58): five millimetres is the
    // division a millimetre ruler actually shows at a working zoom.
    s.gridSpacing = Units::pointsFrom(5.0, Units::Unit::Millimetres);
    // A baseline grid starts at the top margin and steps by the body size's
    // leading, which is the only starting point that is ever right.
    s.baselineSpacing = 12.0 * 1.4;
    s.baselineStart = margin;
    return s;
}

QRectF PageSetup::marginRect() const
{
    return QRectF(marginLeft, marginTop, qMax(0.0, width - marginLeft - marginRight),
                  qMax(0.0, height - marginTop - marginBottom));
}

QVector<double> PageSetup::columnGuides() const
{
    QVector<double> out;
    if (columns < 2)
        return out;
    const QRectF m = marginRect();
    const double usable = m.width() - (columns - 1) * columnGutter;
    if (usable <= 0)
        return out;
    const double column = usable / columns;
    for (int i = 1; i < columns; ++i) {
        const double left = m.left() + i * column + (i - 1) * columnGutter;
        out.append(left);
        if (columnGutter > 0)
            out.append(left + columnGutter);
    }
    return out;
}

QVector<double> PageSetup::rowGuides() const
{
    QVector<double> out;
    if (rows < 2)
        return out;
    const QRectF m = marginRect();
    const double usable = m.height() - (rows - 1) * rowGutter;
    if (usable <= 0)
        return out;
    const double row = usable / rows;
    for (int i = 1; i < rows; ++i) {
        const double top = m.top() + i * row + (i - 1) * rowGutter;
        out.append(top);
        if (rowGutter > 0)
            out.append(top + rowGutter);
    }
    return out;
}

Impose::Setup PageSetup::impositionSetup() const
{
    Impose::Setup s;
    s.kind = kind;
    s.mode = imposition;
    s.pageSize = size();
    if (sheetWidth > 0 && sheetHeight > 0)
        s.sheetSize = QSizeF(sheetWidth, sheetHeight);
    s.across = qMax(1, across);
    s.down = qMax(1, down);
    s.gapX = gapX;
    s.gapY = gapY;
    s.panels = qMax(2, panels);
    // A poster is tiled onto the sheet with enough overlap to butt the tiles
    // together; 10 mm is what `X5` p. 250's Tile Overlap defaults to in effect.
    if (imposition == Impose::Mode::Tiled)
        s.overlap = Units::pointsFrom(10.0, Units::Unit::Millimetres);
    return s;
}

void PageSetup::applyStock(const Impose::Stock &entry, bool landscape)
{
    width = entry.width;
    height = entry.height;
    stockId = entry.id;
    kind = entry.kind;
    imposition = entry.mode;
    sheetWidth = entry.sheetWidth;
    sheetHeight = entry.sheetHeight;
    across = entry.across;
    down = entry.down;
    gapX = entry.gapX;
    gapY = entry.gapY;
    panels = entry.panels;
    if (landscape != isLandscape())
        setLandscape(landscape);
}

void PageSetup::setLandscape(bool landscape)
{
    if (landscape == isLandscape())
        return;
    std::swap(width, height);
    // The margins turn with the page: a page with a deep foot, turned on its
    // side, has a deep side — not a deep foot that is now too deep to print.
    // Turning to landscape rotates the sheet clockwise, so the foot becomes
    // the left side; turning back rotates it the other way, so the two are
    // inverses and a page turned twice is the page it started as.
    const double l = marginLeft;
    const double t = marginTop;
    const double r = marginRight;
    const double b = marginBottom;
    if (landscape) {
        marginLeft = b;
        marginTop = l;
        marginRight = t;
        marginBottom = r;
    } else {
        marginLeft = t;
        marginTop = r;
        marginRight = b;
        marginBottom = l;
    }
    if (sheetWidth > 0 && sheetHeight > 0)
        std::swap(sheetWidth, sheetHeight);
}

QJsonObject PageSetup::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("width")] = width;
    o[QStringLiteral("height")] = height;
    o[QStringLiteral("facingPages")] = facingPages;
    if (dualMasters)
        o[QStringLiteral("dualMasters")] = true;
    QJsonObject m;
    m[QStringLiteral("left")] = marginLeft;
    m[QStringLiteral("right")] = marginRight;
    m[QStringLiteral("top")] = marginTop;
    m[QStringLiteral("bottom")] = marginBottom;
    o[QStringLiteral("margins")] = m;
    o[QStringLiteral("bleed")] = bleed;

    if (rows > 0 || columns > 0) {
        QJsonObject g;
        g[QStringLiteral("rows")] = rows;
        g[QStringLiteral("columns")] = columns;
        g[QStringLiteral("rowGutter")] = rowGutter;
        g[QStringLiteral("columnGutter")] = columnGutter;
        o[QStringLiteral("layoutGuides")] = g;
    }
    if (gridSpacing > 0)
        o[QStringLiteral("gridSpacing")] = gridSpacing;
    if (baselineSpacing > 0) {
        o[QStringLiteral("baselineSpacing")] = baselineSpacing;
        o[QStringLiteral("baselineStart")] = baselineStart;
    }
    if (notes != Text::NoteOptions())
        o[QStringLiteral("notes")] = notes.toJson();

    if (kind != Impose::Kind::Regular || imposition != Impose::Mode::None
        || !stockId.isEmpty()) {
        QJsonObject i;
        i[QStringLiteral("kind")] = Impose::kindToken(kind);
        i[QStringLiteral("mode")] = Impose::modeToken(imposition);
        if (!stockId.isEmpty())
            i[QStringLiteral("stock")] = stockId;
        if (sheetWidth > 0 && sheetHeight > 0) {
            i[QStringLiteral("sheetWidth")] = sheetWidth;
            i[QStringLiteral("sheetHeight")] = sheetHeight;
        }
        if (across != 1 || down != 1) {
            i[QStringLiteral("across")] = across;
            i[QStringLiteral("down")] = down;
        }
        if (gapX > 0 || gapY > 0) {
            i[QStringLiteral("gapX")] = gapX;
            i[QStringLiteral("gapY")] = gapY;
        }
        if (panels != 2)
            i[QStringLiteral("panels")] = panels;
        o[QStringLiteral("imposition")] = i;
    }
    return o;
}

PageSetup PageSetup::fromJson(const QJsonObject &o)
{
    PageSetup s;
    s.width = o.value(QStringLiteral("width")).toDouble();
    s.height = o.value(QStringLiteral("height")).toDouble();
    s.facingPages = o.value(QStringLiteral("facingPages")).toBool(false);
    s.dualMasters = o.value(QStringLiteral("dualMasters")).toBool(false);
    const QJsonObject m = o.value(QStringLiteral("margins")).toObject();
    s.marginLeft = m.value(QStringLiteral("left")).toDouble();
    s.marginRight = m.value(QStringLiteral("right")).toDouble();
    s.marginTop = m.value(QStringLiteral("top")).toDouble();
    s.marginBottom = m.value(QStringLiteral("bottom")).toDouble();
    s.bleed = o.value(QStringLiteral("bleed")).toDouble();

    const QJsonObject g = o.value(QStringLiteral("layoutGuides")).toObject();
    s.rows = g.value(QStringLiteral("rows")).toInt(0);
    s.columns = g.value(QStringLiteral("columns")).toInt(0);
    s.rowGutter = g.value(QStringLiteral("rowGutter")).toDouble(0);
    s.columnGutter = g.value(QStringLiteral("columnGutter")).toDouble(0);

    // A file written before the grid existed gets the defaults rather than a
    // grid of zero, which would be a dot grid that cannot be switched on.
    const PageSetup fallback = PageSetup::a4Portrait();
    s.gridSpacing = o.value(QStringLiteral("gridSpacing")).toDouble(fallback.gridSpacing);
    s.baselineSpacing =
        o.value(QStringLiteral("baselineSpacing")).toDouble(fallback.baselineSpacing);
    s.baselineStart = o.value(QStringLiteral("baselineStart")).toDouble(s.marginTop);
    s.notes = Text::NoteOptions::fromJson(o.value(QStringLiteral("notes")).toObject());

    const QJsonObject i = o.value(QStringLiteral("imposition")).toObject();
    s.kind = Impose::kindFromToken(i.value(QStringLiteral("kind")).toString());
    s.imposition = Impose::modeFromToken(i.value(QStringLiteral("mode")).toString());
    s.stockId = i.value(QStringLiteral("stock")).toString();
    s.sheetWidth = i.value(QStringLiteral("sheetWidth")).toDouble(0);
    s.sheetHeight = i.value(QStringLiteral("sheetHeight")).toDouble(0);
    s.across = i.value(QStringLiteral("across")).toInt(1);
    s.down = i.value(QStringLiteral("down")).toInt(1);
    s.gapX = i.value(QStringLiteral("gapX")).toDouble(0);
    s.gapY = i.value(QStringLiteral("gapY")).toDouble(0);
    s.panels = i.value(QStringLiteral("panels")).toInt(2);
    return s;
}

// --------------------------------------------------------------- Publication

QString newId()
{
    return QUuid::createUuid().toString(QUuid::Id128).left(8);
}

Publication::Publication(QObject *parent)
    : QObject(parent)
    , m_setup(PageSetup::a4Portrait())
{
    // A publication always has at least one page and one master. That is an
    // invariant and not a convenience: the canvas draws the current page and
    // objects are added to it, so "no pages" is a state with no sensible
    // behaviour at all. removePage() refuses to take the last one for the same
    // reason, and loadJson() refuses a file with none.
    Master m;
    m.id = newId();
    m.name = QStringLiteral("Master A");
    m_masters.append(m);

    Page page;
    page.id = newId();
    page.title = QStringLiteral("Page 1");
    page.masterIds = {m.id};
    m_pages.append(page);
    ensureLayers(m_pages[0]);
    m_currentLayer = m_pages[0].layers.first().id;

    m_textStyles = Text::StyleSheet::withDefaults();
}

Publication *Publication::createDefault(QObject *parent)
{
    return new Publication(parent);
}

void Publication::setName(const QString &name)
{
    if (m_name == name)
        return;
    m_name = name;
    touch();
}

void Publication::setUnit(Units::Unit unit)
{
    if (m_unit == unit)
        return;
    m_unit = unit;
    touch();
}

void Publication::setScale(double scale)
{
    if (qFuzzyCompare(m_scale, scale) || scale <= 0)
        return;
    m_scale = scale;
    touch();
}

void Publication::setSetup(const PageSetup &setup)
{
    m_setup = setup;
    touch();
    Q_EMIT structureChanged();
}

const Page &Publication::page(int index) const
{
    static const Page empty;
    if (index < 0 || index >= m_pages.size())
        return empty;
    return m_pages.at(index);
}

void Publication::setCurrentPageIndex(int index)
{
    const int clamped = qBound(0, index, qMax(0, m_pages.size() - 1));
    if (clamped == m_current)
        return;
    m_current = clamped;
    Q_EMIT currentPageChanged(m_current);
    Q_EMIT structureChanged();
    Q_EMIT changed();
}

const Master *Publication::master(const QString &id) const
{
    for (const Master &m : m_masters) {
        if (m.id == id)
            return &m;
    }
    return nullptr;
}

int Publication::indexOfMaster(const QString &id) const
{
    for (int i = 0; i < m_masters.size(); ++i) {
        if (m_masters.at(i).id == id)
            return i;
    }
    return -1;
}

const Master *Publication::masterForPage(int index) const
{
    if (index < 0 || index >= m_pages.size())
        return nullptr;
    return master(m_pages.at(index).masterId());
}

QVector<const Master *> Publication::mastersForPage(int index) const
{
    QVector<const Master *> out;
    if (index < 0 || index >= m_pages.size())
        return out;
    for (const QString &id : m_pages.at(index).masterIds) {
        if (const Master *m = master(id))
            out.append(m);
    }
    return out;
}

QVector<PageObject> Publication::masterObjectsForPage(int index) const
{
    QVector<PageObject> out;
    if (index < 0 || index >= m_pages.size())
        return out;
    const Page &page = m_pages.at(index);
    const bool right = isRightHandPage(index);
    for (const Master *m : mastersForPage(index)) {
        // A dual master is a spread: its left-hand component backs the verso
        // pages and its right-hand one the recto pages (`X5` p. 35).
        const QVector<PageObject> &source =
            (m->dual && right && !m->rightObjects.isEmpty()) ? m->rightObjects : m->objects;
        for (const PageObject &o : source) {
            if (o.hidden || page.overriddenMasterObjects.contains(o.id))
                continue;
            out.append(o);
        }
    }
    return out;
}

bool Publication::isRightHandPage(int pageIndex) const
{
    if (!m_setup.facingPages)
        return true;
    // Page 1 stands alone on the right; after that the odd indices are the
    // left-hand pages of their spreads.
    return pageIndex == 0 || pageIndex % 2 == 0;
}

Impose::Result Publication::imposition() const
{
    return Impose::impose(m_setup.impositionSetup(), m_pages.size());
}

void Publication::ensureLayers(Page &page)
{
    if (!page.layers.isEmpty())
        return;
    Layer l;
    l.id = newId();
    l.name = QStringLiteral("Layer 1");
    page.layers.append(l);
    // Everything already on the page belongs to it, which is what opening a
    // file written before layers existed has to mean.
    for (PageObject &o : page.objects) {
        if (o.layerId.isEmpty())
            o.layerId = l.id;
    }
}

Page *Publication::editablePage()
{
    if (isEditingMaster())
        return nullptr;
    if (m_current < 0 || m_current >= m_pages.size())
        return nullptr;
    return &m_pages[m_current];
}

Master *Publication::editableMaster()
{
    if (!isEditingMaster())
        return nullptr;
    const int at = indexOfMaster(m_editingMaster);
    return at < 0 ? nullptr : &m_masters[at];
}

int Publication::addPage(int afterIndex, const QString &title)
{
    Page p;
    p.id = newId();
    p.masterIds = m_masters.isEmpty() ? QStringList() : QStringList{m_masters.first().id};
    const int at = (afterIndex < 0 || afterIndex >= m_pages.size()) ? m_pages.size()
                                                                    : afterIndex + 1;
    p.title = title.isEmpty() ? QStringLiteral("Page %1").arg(at + 1) : title;
    ensureLayers(p);
    m_pages.insert(at, p);
    touch();
    Q_EMIT structureChanged();
    return at;
}

int Publication::addPages(int count, int afterIndex)
{
    if (count <= 0)
        return -1;
    int first = -1;
    int at = afterIndex;
    for (int i = 0; i < count; ++i) {
        at = addPage(at);
        if (first < 0)
            first = at;
    }
    return first;
}

void Publication::removePage(int index)
{
    removePages({index});
}

void Publication::removePages(const QVector<int> &indices)
{
    QVector<int> sorted = indices;
    std::sort(sorted.begin(), sorted.end(), std::greater<int>());
    sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());

    bool removed = false;
    for (int index : sorted) {
        // A publication always has at least one page: the canvas draws the
        // current page and objects are added to it, so "no pages" is a state
        // with no sensible behaviour at all.
        if (index < 0 || index >= m_pages.size() || m_pages.size() == 1)
            continue;
        m_pages.remove(index);
        removed = true;
    }
    if (!removed)
        return;
    m_current = qBound(0, m_current, m_pages.size() - 1);
    m_currentLayer.clear();
    touch();
    Q_EMIT currentPageChanged(m_current);
    Q_EMIT structureChanged();
    Q_EMIT layersChanged();
}

int Publication::duplicatePage(int index)
{
    if (index < 0 || index >= m_pages.size())
        return -1;
    Page copy = m_pages.at(index);
    copy.id = newId();
    copy.title = QStringLiteral("%1 copy").arg(copy.title);
    // Fresh ids throughout, or the copy and the original would be the same
    // objects as far as every selection and every layer assignment goes.
    QHash<QString, QString> layerMap;
    for (Layer &l : copy.layers) {
        const QString was = l.id;
        l.id = newId();
        layerMap.insert(was, l.id);
    }
    QHash<QString, QString> objectMap;
    for (PageObject &o : copy.objects) {
        const QString was = o.id;
        o.id = newId();
        objectMap.insert(was, o.id);
        o.layerId = layerMap.value(o.layerId, copy.layers.isEmpty() ? QString()
                                                                    : copy.layers.first().id);
        o.stuckTo.clear();
    }
    // The copy's text is its own writing, not the original's (JAN-1116). Two
    // pages showing one story are one chain, so the copy's frames would get
    // whatever the original's left over — usually nothing — and typing on one
    // page would change the other. Each story on the page becomes a fresh one,
    // flowing through the copies of the frames it flowed through here.
    QHash<QString, QString> storyMap;
    for (PageObject &o : copy.objects) {
        if (o.storyId.isEmpty())
            continue;
        auto made = storyMap.constFind(o.storyId);
        if (made == storyMap.cend()) {
            const Text::Story *original = story(o.storyId);
            if (!original)
                continue;
            Text::Story fresh = *original;
            fresh.id = newId();
            fresh.frames.clear();
            for (const QString &frame : original->frames)
                if (objectMap.contains(frame))
                    fresh.frames << objectMap.value(frame);
            // An object anchored in the text is copied with the page, so the
            // copy's text holds the copy of it. One that is not on this page
            // stays the original story's alone.
            for (Text::Paragraph &paragraph : fresh.paragraphs)
                for (Text::Run &run : paragraph.runs)
                    if (run.format.anchoredObject) {
                        const QString renamed = objectMap.value(*run.format.anchoredObject);
                        if (renamed.isEmpty())
                            run.format.anchoredObject.reset();
                        else
                            run.format.anchoredObject = renamed;
                    }
            setStory(fresh);
            made = storyMap.insert(o.storyId, fresh.id);
        }
        o.storyId = made.value();
    }
    for (PageObject &o : copy.objects)
        if (o.anchor.isAnchored()) {
            const QString renamed = storyMap.value(o.anchor.storyId);
            if (renamed.isEmpty())
                o.anchor = Anchor();
            else
                o.anchor.storyId = renamed;
        }
    QHash<QString, QString> guideMap;
    for (Guide &g : copy.guides) {
        const QString was = g.id;
        g.id = newId();
        guideMap.insert(was, g.id);
    }
    // The section starts with the page it was on, not with its copy.
    copy.section = Section();
    m_pages.insert(index + 1, copy);
    touch();
    Q_EMIT structureChanged();
    return index + 1;
}

void Publication::movePage(int from, int to)
{
    if (from < 0 || from >= m_pages.size())
        return;
    const int target = qBound(0, to, m_pages.size() - 1);
    if (from == target)
        return;
    const QString wasCurrent = m_pages.at(m_current).id;
    m_pages.move(from, target);
    // The current page follows the page, not the position: dragging page 7 to
    // the front should not leave the canvas showing a different page.
    for (int i = 0; i < m_pages.size(); ++i) {
        if (m_pages.at(i).id == wasCurrent) {
            m_current = i;
            break;
        }
    }
    touch();
    Q_EMIT currentPageChanged(m_current);
    Q_EMIT structureChanged();
}

void Publication::setPageTitle(int index, const QString &title)
{
    if (index < 0 || index >= m_pages.size() || m_pages.at(index).title == title)
        return;
    m_pages[index].title = title;
    touch();
    Q_EMIT structureChanged();
}

void Publication::setPageNotes(int index, const QString &notes)
{
    if (index < 0 || index >= m_pages.size() || m_pages.at(index).notes == notes)
        return;
    m_pages[index].notes = notes;
    touch();
}

void Publication::setPageMaster(int index, const QString &masterId)
{
    assignMaster({index}, masterId);
}

void Publication::assignMaster(const QVector<int> &indices, const QString &masterId)
{
    const QStringList want = masterId.isEmpty() ? QStringList() : QStringList{masterId};
    bool changed = false;
    for (int index : indices) {
        if (index < 0 || index >= m_pages.size() || m_pages.at(index).masterIds == want)
            continue;
        m_pages[index].masterIds = want;
        changed = true;
    }
    if (!changed)
        return;
    touch();
    Q_EMIT structureChanged();
}

void Publication::addMasterToPages(const QVector<int> &indices, const QString &masterId)
{
    if (masterId.isEmpty() || !master(masterId))
        return;
    bool changed = false;
    for (int index : indices) {
        if (index < 0 || index >= m_pages.size())
            continue;
        if (m_pages.at(index).masterIds.contains(masterId))
            continue;
        m_pages[index].masterIds.append(masterId);
        changed = true;
    }
    if (!changed)
        return;
    touch();
    Q_EMIT structureChanged();
}

int Publication::swapMaster(const QString &fromMasterId, const QString &toMasterId)
{
    if (fromMasterId.isEmpty() || !master(toMasterId))
        return 0;
    if (fromMasterId == toMasterId) {
        // Swapping a master for itself changes nothing. Saying so here is what
        // stops the loop below treating "the page already has it" as a reason
        // to take it off.
        int already = 0;
        for (const Page &p : m_pages)
            already += p.masterIds.contains(toMasterId) ? 1 : 0;
        return already;
    }
    int changed = 0;
    for (Page &p : m_pages) {
        for (int i = 0; i < p.masterIds.size(); ++i) {
            if (p.masterIds.at(i) != fromMasterId)
                continue;
            if (p.masterIds.contains(toMasterId))
                p.masterIds.removeAt(i--);
            else
                p.masterIds[i] = toMasterId;
            ++changed;
        }
    }
    if (changed) {
        touch();
        Q_EMIT structureChanged();
    }
    return changed;
}

QString Publication::overrideMasterObject(int index, const QString &objectId)
{
    if (index < 0 || index >= m_pages.size())
        return {};
    Page &page = m_pages[index];
    if (page.overriddenMasterObjects.contains(objectId))
        return {};
    for (const PageObject &o : masterObjectsForPage(index)) {
        if (o.id != objectId)
            continue;
        // The master keeps its object and the page gets an editable copy of it
        // with the master's own hidden here. That is what "master page objects
        // are editable only on the master" has to mean once a page needs to
        // change one: the master is not touched.
        PageObject copy = o;
        copy.id = newId();
        ensureLayers(page);
        copy.layerId = page.layers.first().id;
        page.objects.append(copy);
        page.overriddenMasterObjects.append(objectId);
        touch();
        Q_EMIT structureChanged();
        return copy.id;
    }
    return {};
}

bool Publication::isMasterObjectOverridden(int index, const QString &objectId) const
{
    if (index < 0 || index >= m_pages.size())
        return false;
    return m_pages.at(index).overriddenMasterObjects.contains(objectId);
}

QString Publication::addMaster(const QString &name)
{
    Master m;
    m.id = newId();
    // Master A, Master B, ... — the letter is the master's position, which is
    // what PagePlus names them by and what the status bar shows.
    m.name = name.isEmpty()
        ? QStringLiteral("Master %1")
              .arg(QChar(char16_t(u'A' + m_masters.size())))
        : name;
    m_masters.append(m);
    touch();
    Q_EMIT structureChanged();
    return m.id;
}

QString Publication::duplicateMaster(const QString &id)
{
    const int at = indexOfMaster(id);
    if (at < 0)
        return {};
    Master copy = m_masters.at(at);
    copy.id = newId();
    copy.name = QStringLiteral("%1 copy").arg(copy.name);
    for (PageObject &o : copy.objects)
        o.id = newId();
    for (PageObject &o : copy.rightObjects)
        o.id = newId();
    for (Guide &g : copy.guides)
        g.id = newId();
    m_masters.insert(at + 1, copy);
    touch();
    Q_EMIT structureChanged();
    return copy.id;
}

void Publication::removeMaster(const QString &id)
{
    const int at = indexOfMaster(id);
    if (at < 0 || m_masters.size() == 1)
        return;
    m_masters.remove(at);
    const QString fallback = m_masters.first().id;
    for (Page &p : m_pages) {
        p.masterIds.removeAll(id);
        if (p.masterIds.isEmpty())
            p.masterIds.append(fallback);
    }
    if (m_editingMaster == id) {
        m_editingMaster.clear();
        Q_EMIT editingMasterChanged(m_editingMaster);
    }
    touch();
    Q_EMIT structureChanged();
}

void Publication::setMasterName(const QString &id, const QString &name)
{
    const int at = indexOfMaster(id);
    if (at < 0 || name.isEmpty() || m_masters.at(at).name == name)
        return;
    m_masters[at].name = name;
    touch();
    Q_EMIT structureChanged();
}

void Publication::setMasterDual(const QString &id, bool dual)
{
    const int at = indexOfMaster(id);
    if (at < 0 || m_masters.at(at).dual == dual)
        return;
    m_masters[at].dual = dual;
    touch();
    Q_EMIT structureChanged();
}

void Publication::setEditingMaster(const QString &id)
{
    const QString next = master(id) ? id : QString();
    if (next == m_editingMaster)
        return;
    m_editingMaster = next;
    m_currentLayer.clear();
    Q_EMIT editingMasterChanged(m_editingMaster);
    Q_EMIT structureChanged();
    Q_EMIT changed();
}

// ------------------------------------------------------------------- guides

const QVector<Guide> &Publication::guides() const
{
    static const QVector<Guide> empty;
    if (isEditingMaster()) {
        const Master *m = master(m_editingMaster);
        return m ? m->guides : empty;
    }
    if (m_current < 0 || m_current >= m_pages.size())
        return empty;
    return m_pages.at(m_current).guides;
}

const Guide *Publication::guide(const QString &id) const
{
    for (const Guide &g : guides()) {
        if (g.id == id)
            return &g;
    }
    return nullptr;
}

QString Publication::addGuide(Qt::Orientation orientation, double position)
{
    Guide g;
    g.id = newId();
    g.orientation = orientation;
    g.position = position;
    if (Master *m = editableMaster())
        m->guides.append(g);
    else if (Page *p = editablePage())
        p->guides.append(g);
    else
        return {};
    touch();
    Q_EMIT guidesChanged();
    return g.id;
}

void Publication::moveGuide(const QString &id, double position)
{
    if (m_guidesLocked)
        return;
    QVector<Guide> *list = nullptr;
    QVector<PageObject> *objects = nullptr;
    if (Master *m = editableMaster()) {
        list = &m->guides;
        objects = &m->objects;
    } else if (Page *p = editablePage()) {
        list = &p->guides;
        objects = &p->objects;
    }
    if (!list)
        return;
    for (Guide &g : *list) {
        if (g.id != id)
            continue;
        const double delta = position - g.position;
        if (qFuzzyIsNull(delta))
            return;
        g.position = position;
        if (g.sticky) {
            // A sticky guide takes the objects snapped to it along — which is
            // the whole point of one (`X5` p. 55).
            for (PageObject &o : *objects) {
                if (!o.stuckTo.contains(id) || o.fixedInPlace())
                    continue;
                o.box.translate(g.orientation == Qt::Vertical ? QPointF(delta, 0)
                                                              : QPointF(0, delta));
            }
        }
        touch();
        Q_EMIT guidesChanged();
        return;
    }
}

bool Publication::setGuideOrientation(const QString &id, Qt::Orientation orientation)
{
    if (m_guidesLocked)
        return false;
    QVector<Guide> *list = nullptr;
    QVector<PageObject> *objects = nullptr;
    if (Master *m = editableMaster()) {
        list = &m->guides;
        objects = &m->objects;
    } else if (Page *p = editablePage()) {
        list = &p->guides;
        objects = &p->objects;
    }
    if (!list)
        return false;
    for (Guide &g : *list) {
        if (g.id != id)
            continue;
        if (g.orientation == orientation)
            return false;
        // The position comes across unchanged: a horizontal guide 100pt down
        // becomes a vertical one 100pt across, which is the only reading of
        // turning a guide that keeps the number the Position field shows.
        // What it *cannot* keep is the objects stuck to it — they were snapped
        // to a line running the other way — so the guide lets go of them.
        g.orientation = orientation;
        for (PageObject &o : *objects)
            o.stuckTo.removeAll(id);
        touch();
        Q_EMIT guidesChanged();
        return true;
    }
    return false;
}

void Publication::setGuideSticky(const QString &id, bool sticky)
{
    QVector<Guide> *list = nullptr;
    if (Master *m = editableMaster())
        list = &m->guides;
    else if (Page *p = editablePage())
        list = &p->guides;
    if (!list)
        return;
    for (Guide &g : *list) {
        if (g.id != id || g.sticky == sticky)
            continue;
        g.sticky = sticky;
        touch();
        Q_EMIT guidesChanged();
        return;
    }
}

void Publication::removeGuide(const QString &id)
{
    if (m_guidesLocked)
        return;
    QVector<Guide> *list = nullptr;
    QVector<PageObject> *objects = nullptr;
    if (Master *m = editableMaster()) {
        list = &m->guides;
        objects = &m->objects;
    } else if (Page *p = editablePage()) {
        list = &p->guides;
        objects = &p->objects;
    }
    if (!list)
        return;
    for (int i = 0; i < list->size(); ++i) {
        if (list->at(i).id != id)
            continue;
        list->remove(i);
        for (PageObject &o : *objects)
            o.stuckTo.removeAll(id);
        touch();
        Q_EMIT guidesChanged();
        return;
    }
}

void Publication::copyGuidesTo(const QStringList &ids, int pageIndex, const QString &masterId)
{
    QVector<Guide> picked;
    for (const QString &id : ids) {
        if (const Guide *g = guide(id))
            picked.append(*g);
    }
    if (picked.isEmpty())
        return;

    QVector<Guide> *target = nullptr;
    if (!masterId.isEmpty()) {
        const int at = indexOfMaster(masterId);
        if (at >= 0)
            target = &m_masters[at].guides;
    } else if (pageIndex >= 0 && pageIndex < m_pages.size()) {
        target = &m_pages[pageIndex].guides;
    }
    if (!target)
        return;
    for (Guide g : picked) {
        g.id = newId();
        target->append(g);
    }
    touch();
    Q_EMIT guidesChanged();
}

void Publication::distributeGuides(const QStringList &ids)
{
    if (ids.size() < 3 || m_guidesLocked)
        return;
    QVector<Guide> *list = nullptr;
    if (Master *m = editableMaster())
        list = &m->guides;
    else if (Page *p = editablePage())
        list = &p->guides;
    if (!list)
        return;

    // Each axis on its own: distributing a mixed selection means spacing the
    // horizontal ones evenly and the vertical ones evenly, not interleaving
    // two measurements that have nothing to do with each other.
    for (Qt::Orientation axis : {Qt::Horizontal, Qt::Vertical}) {
        QVector<Guide *> picked;
        for (Guide &g : *list) {
            if (ids.contains(g.id) && g.orientation == axis)
                picked.append(&g);
        }
        if (picked.size() < 3)
            continue;
        std::sort(picked.begin(), picked.end(),
                  [](const Guide *a, const Guide *b) { return a->position < b->position; });
        const double first = picked.first()->position;
        const double last = picked.last()->position;
        const double step = (last - first) / (picked.size() - 1);
        for (int i = 1; i < picked.size() - 1; ++i)
            picked[i]->position = first + i * step;
    }
    touch();
    Q_EMIT guidesChanged();
}

void Publication::setGuidesLocked(bool locked)
{
    if (m_guidesLocked == locked)
        return;
    m_guidesLocked = locked;
    Q_EMIT guidesChanged();
}

// ------------------------------------------------------------------- layers

const QVector<Layer> &Publication::layers() const
{
    static const QVector<Layer> empty;
    if (isEditingMaster() || m_current < 0 || m_current >= m_pages.size())
        return empty;
    return m_pages.at(m_current).layers;
}

const Layer *Publication::layer(const QString &id) const
{
    for (const Layer &l : layers()) {
        if (l.id == id)
            return &l;
    }
    return nullptr;
}

QString Publication::currentLayer() const
{
    const QVector<Layer> &list = layers();
    if (list.isEmpty())
        return {};
    for (const Layer &l : list) {
        if (l.id == m_currentLayer)
            return l.id;
    }
    // Nothing chosen, or the chosen layer belonged to another page: the top
    // layer is where a new object goes, which is what every drawing
    // application does.
    return list.last().id;
}

void Publication::setCurrentLayer(const QString &id)
{
    if (!layer(id) || m_currentLayer == id)
        return;
    m_currentLayer = id;
    Q_EMIT layersChanged();
}

QString Publication::addLayer(const QString &name)
{
    Page *page = editablePage();
    if (!page)
        return {};
    ensureLayers(*page);
    Layer l;
    l.id = newId();
    l.name = name.isEmpty() ? QStringLiteral("Layer %1").arg(page->layers.size() + 1) : name;
    page->layers.append(l);
    m_currentLayer = l.id;
    touch();
    Q_EMIT layersChanged();
    return l.id;
}

QString Publication::duplicateLayer(const QString &id)
{
    Page *page = editablePage();
    if (!page)
        return {};
    for (int i = 0; i < page->layers.size(); ++i) {
        if (page->layers.at(i).id != id)
            continue;
        Layer copy = page->layers.at(i);
        copy.id = newId();
        copy.name = QStringLiteral("%1 copy").arg(copy.name);
        page->layers.insert(i + 1, copy);
        // The objects come with it, or duplicating a layer would duplicate an
        // empty one.
        QVector<PageObject> made;
        for (const PageObject &o : page->objects) {
            if (o.layerId != id)
                continue;
            PageObject c = o;
            c.id = newId();
            c.layerId = copy.id;
            made.append(c);
        }
        page->objects += made;
        m_currentLayer = copy.id;
        touch();
        Q_EMIT layersChanged();
        return copy.id;
    }
    return {};
}

void Publication::removeLayer(const QString &id)
{
    Page *page = editablePage();
    if (!page || page->layers.size() <= 1)
        return;
    for (int i = 0; i < page->layers.size(); ++i) {
        if (page->layers.at(i).id != id)
            continue;
        page->layers.remove(i);
        for (int o = page->objects.size() - 1; o >= 0; --o) {
            if (page->objects.at(o).layerId == id)
                page->objects.remove(o);
        }
        m_currentLayer.clear();
        touch();
        Q_EMIT layersChanged();
        return;
    }
}

void Publication::setLayerName(const QString &id, const QString &name)
{
    Page *page = editablePage();
    if (!page || name.isEmpty())
        return;
    for (Layer &l : page->layers) {
        if (l.id != id || l.name == name)
            continue;
        l.name = name;
        touch();
        Q_EMIT layersChanged();
        return;
    }
}

void Publication::setLayerVisible(const QString &id, bool visible)
{
    Page *page = editablePage();
    if (!page)
        return;
    for (Layer &l : page->layers) {
        if (l.id != id || l.visible == visible)
            continue;
        l.visible = visible;
        touch();
        Q_EMIT layersChanged();
        return;
    }
}

void Publication::setLayerLocked(const QString &id, bool locked)
{
    Page *page = editablePage();
    if (!page)
        return;
    for (Layer &l : page->layers) {
        if (l.id != id || l.locked == locked)
            continue;
        l.locked = locked;
        touch();
        Q_EMIT layersChanged();
        return;
    }
}

void Publication::setLayerPrintable(const QString &id, bool printable)
{
    Page *page = editablePage();
    if (!page)
        return;
    for (Layer &l : page->layers) {
        if (l.id != id || l.printable == printable)
            continue;
        l.printable = printable;
        touch();
        Q_EMIT layersChanged();
        return;
    }
}

void Publication::setLayerOpacity(const QString &id, double opacity)
{
    Page *page = editablePage();
    if (!page)
        return;
    const double want = qBound(0.0, opacity, 1.0);
    for (Layer &l : page->layers) {
        if (l.id != id || qFuzzyCompare(l.opacity, want))
            continue;
        l.opacity = want;
        touch();
        Q_EMIT layersChanged();
        return;
    }
}

void Publication::moveLayer(const QString &id, int to)
{
    Page *page = editablePage();
    if (!page)
        return;
    for (int i = 0; i < page->layers.size(); ++i) {
        if (page->layers.at(i).id != id)
            continue;
        const int target = qBound(0, to, page->layers.size() - 1);
        if (i == target)
            return;
        page->layers.move(i, target);
        touch();
        Q_EMIT layersChanged();
        return;
    }
}

void Publication::mergeLayerDown(const QString &id)
{
    const QVector<Layer> &all = layers();
    for (int i = 1; i < all.size(); ++i) {
        if (all.at(i).id == id) {
            const QString below = all.at(i - 1).id;
            mergeLayers({below, id}, below);
            return;
        }
    }
}

QString Publication::mergeLayers(const QStringList &ids, const QString &into)
{
    Page *page = editablePage();
    if (!page)
        return {};
    QVector<Layer> &layers = page->layers;
    // Bottom to top, as the stack has them, whatever order @a ids came in.
    QVector<int> merged;
    int target = -1;
    for (int i = 0; i < layers.size(); ++i) {
        if (!ids.contains(layers.at(i).id))
            continue;
        merged.append(i);
        if (layers.at(i).id == into)
            target = i;
    }
    if (merged.size() < 2 || target < 0)
        return {};

    // The merged layer an object is on, or -1. An object with no layer is on
    // the bottom one, as objectsInPaintOrder() reads it.
    const auto layerOf = [&](const PageObject &o) {
        for (int i : merged) {
            if (o.layerId == layers.at(i).id || (o.layerId.isEmpty() && i == 0))
                return i;
        }
        return -1;
    };

    // Each merged object, in the order it painted in: by layer, then by its
    // place in the page's list. They go back into the very places the merged
    // objects held, so nothing else on the page moves in that list.
    QVector<int> places;
    QVector<std::pair<int, int>> order;   // (layer, place in the list)
    for (int j = 0; j < page->objects.size(); ++j) {
        const int l = layerOf(page->objects.at(j));
        if (l < 0)
            continue;
        places.append(j);
        order.append({l, j});
    }
    std::stable_sort(order.begin(), order.end());

    QVector<PageObject> moved;
    moved.reserve(order.size());
    bool printable = false;
    for (int i : merged)
        printable = printable || layers.at(i).printable;
    for (const auto &[l, j] : order) {
        PageObject o = page->objects.at(j);
        const Layer &from = layers.at(l);
        o.layerId = into;
        o.opacity = qBound(0.0, o.opacity * from.opacity, 1.0);
        if (from.locked)
            o.locked = true;
        moved.append(o);
    }
    for (int k = 0; k < places.size(); ++k)
        page->objects[places.at(k)] = moved.at(k);

    Layer &kept = layers[target];
    kept.visible = true;
    kept.locked = false;
    kept.opacity = 1.0;
    kept.printable = printable;
    for (int k = merged.size() - 1; k >= 0; --k) {
        if (merged.at(k) != target)
            layers.remove(merged.at(k));
    }
    m_currentLayer = into;
    touch();
    Q_EMIT layersChanged();
    return into;
}

void Publication::moveObjectsToLayer(const QStringList &objectIds, const QString &layerId)
{
    Page *page = editablePage();
    if (!page || !layer(layerId))
        return;
    bool changed = false;
    for (PageObject &o : page->objects) {
        if (!objectIds.contains(o.id) || o.layerId == layerId)
            continue;
        o.layerId = layerId;
        changed = true;
    }
    if (!changed)
        return;
    touch();
    Q_EMIT layersChanged();
}

void Publication::setEditAllLayers(bool on)
{
    if (m_editAllLayers == on)
        return;
    m_editAllLayers = on;
    Q_EMIT layersChanged();
}

QVector<PageObject> Publication::objectsInPaintOrder(int index) const
{
    QVector<PageObject> out;
    if (index < 0 || index >= m_pages.size())
        return out;
    const Page &page = m_pages.at(index);
    if (page.layers.isEmpty())
        return page.objects;

    out.reserve(page.objects.size());
    for (const Layer &l : page.layers) {
        if (!l.visible)
            continue;
        for (const PageObject &o : page.objects) {
            if (o.layerId != l.id && !(o.layerId.isEmpty() && l.id == page.layers.first().id))
                continue;
            PageObject copy = o;
            // A layer's opacity multiplies its objects' own, which is how a
            // layer of notes is faded without touching anything on it.
            copy.opacity = qBound(0.0, copy.opacity * l.opacity, 1.0);
            out.append(copy);
        }
    }
    return out;
}

bool Publication::isSelectable(const PageObject &object) const
{
    const Layer *l = layer(object.layerId);
    if (!l) {
        // No layer named, or a master's object: nothing stands in the way.
        return true;
    }
    if (!l->visible || l->locked)
        return false;
    return m_editAllLayers || l->id == currentLayer();
}

QString Publication::addAsset(const QString &dataUri)
{
    const QString key = QString::fromLatin1(
        QCryptographicHash::hash(dataUri.toUtf8(), QCryptographicHash::Sha1).toHex().left(12));
    if (!m_assets.contains(key)) {
        m_assets.insert(key, dataUri);
        touch();
    }
    return key;
}

void Publication::setAsset(const QString &key, const QString &dataUri)
{
    if (key.isEmpty() || m_assets.value(key) == dataUri)
        return;
    m_assets.insert(key, dataUri);
    touch();
}

void Publication::setDesign(const QString &key, const QJsonObject &design)
{
    if (key.isEmpty() || m_designs.value(key) == design)
        return;
    m_designs.insert(key, design);
    touch();
}

void Publication::removeDesign(const QString &key)
{
    if (m_designs.remove(key) > 0)
        touch();
}

void Publication::setVariable(const QString &name, const QString &value)
{
    if (name.isEmpty() || m_variables.value(name) == value)
        return;
    m_variables.insert(name, value);
    touch();
}

void Publication::removeVariable(const QString &name)
{
    if (m_variables.remove(name) > 0)
        touch();
}

int Publication::spreadCount() const
{
    if (!m_setup.facingPages)
        return m_pages.size();
    // Page 1 alone, then pairs: 1 | 2-3 | 4-5 | ...
    if (m_pages.isEmpty())
        return 0;
    return 1 + (m_pages.size() - 1 + 1) / 2;
}

int Publication::spreadOfPage(int pageIndex) const
{
    if (!m_setup.facingPages)
        return pageIndex;
    if (pageIndex <= 0)
        return 0;
    return 1 + (pageIndex - 1) / 2;
}

QVector<int> Publication::spread(int spreadIndex) const
{
    if (!m_setup.facingPages) {
        if (spreadIndex < 0 || spreadIndex >= m_pages.size())
            return {};
        return {spreadIndex};
    }
    if (spreadIndex == 0)
        return m_pages.isEmpty() ? QVector<int>{} : QVector<int>{0};
    const int left = 1 + (spreadIndex - 1) * 2;
    QVector<int> out;
    if (left < m_pages.size())
        out.append(left);
    if (left + 1 < m_pages.size())
        out.append(left + 1);
    return out;
}

QVector<int> Publication::spreadFor(int pageIndex) const
{
    return spread(spreadOfPage(pageIndex));
}

const QVector<PageObject> &Publication::objects() const
{
    static const QVector<PageObject> empty;
    // Editing a master page means the whole object-editing surface — the
    // canvas, the selection, undo, every one of the setters below — acts on
    // the master instead of on a page. That is exactly PagePlus's model: the
    // master is edited *as* a page, which is why its objects are "editable
    // only on the master" without a second editor existing anywhere.
    if (isEditingMaster()) {
        const Master *m = master(m_editingMaster);
        return m ? m->objects : empty;
    }
    if (m_current < 0 || m_current >= m_pages.size())
        return empty;
    return m_pages.at(m_current).objects;
}

QVector<PageObject> &Publication::mutableObjects()
{
    if (Master *m = editableMaster())
        return m->objects;
    // The constructor and loadJson() both guarantee at least one page, and
    // removePages() will not take the last — so this index is always valid.
    return m_pages[qBound(0, m_current, m_pages.size() - 1)].objects;
}

const QVector<PageObject> &Publication::objectsOfPage(int index) const
{
    static const QVector<PageObject> empty;
    if (index < 0 || index >= m_pages.size())
        return empty;
    return m_pages.at(index).objects;
}

const PageObject *Publication::object(const QString &id) const
{
    for (const PageObject &o : objects()) {
        if (o.id == id)
            return &o;
    }
    return nullptr;
}

int Publication::indexOfObject(const QString &id) const
{
    const QVector<PageObject> &objs = objects();
    for (int i = 0; i < objs.size(); ++i) {
        if (objs.at(i).id == id)
            return i;
    }
    return -1;
}

QString Publication::addObject(PageObject object)
{
    if (object.id.isEmpty())
        object.id = newId();
    if (object.layerId.isEmpty() && !isEditingMaster())
        object.layerId = currentLayer();
    mutableObjects().append(object);
    touch();
    return object.id;
}

void Publication::removeObject(const QString &id)
{
    const int at = indexOfObject(id);
    if (at < 0)
        return;
    mutableObjects().remove(at);
    touch();
}

void Publication::updateObject(const PageObject &object)
{
    const int at = indexOfObject(object.id);
    if (at < 0)
        return;
    PageObject &stored = mutableObjects()[at];
    // A connector's route is derived from the boxes of the shapes it joins,
    // so a shape that moved or changed size takes its connectors with it.
    // Here rather than in each caller, because drag, resize, nudge, align and
    // distribute all end in this call (JAN-1052).
    const bool reroute = object.type != ObjectType::Connector && stored.box != object.box;
    stored = object;
    touch();
    if (reroute)
        syncConnectors();
}

void Publication::reorderObject(const QString &id, int to)
{
    const int from = indexOfObject(id);
    QVector<PageObject> &objs = mutableObjects();
    if (from < 0)
        return;
    const int target = qBound(0, to, objs.size() - 1);
    if (from == target)
        return;
    objs.move(from, target);
    touch();
}

// ------------------------------------------------------------ page numbering

int Publication::sectionStartOfPage(int index) const
{
    if (index <= 0 || index >= m_pages.size())
        return 0;
    for (int i = index; i > 0; --i) {
        if (m_pages.at(i).section.start)
            return i;
    }
    return 0;
}

int Publication::pageNumber(int index) const
{
    if (index < 0 || index >= m_pages.size())
        return 0;
    // Walk forward from the first page rather than working back: a section can
    // continue the previous one, so the number of page 40 depends on every
    // section boundary before it.
    int number = 1;
    for (int i = 0; i <= index; ++i) {
        const Section &s = m_pages.at(i).section;
        const bool startsSection = (i == 0) || s.start;
        if (startsSection) {
            // "Continue from the previous chapter" on the *first* page means 1
            // unless the publication is a chapter of a book, which this one is
            // not (`X5` p. 59); anywhere else it means carry on counting.
            if (i == 0)
                number = s.continueNumbering ? 1 : s.startNumber;
            else
                number = s.continueNumbering ? number + 1 : s.startNumber;
        } else {
            ++number;
        }
    }
    return number;
}

QString Publication::pageNumberText(int index) const
{
    if (index < 0 || index >= m_pages.size())
        return {};
    const Section &s = m_pages.at(sectionStartOfPage(index)).section;
    return s.prefix + formatNumber(pageNumber(index), s.style);
}

QString Publication::fieldText(Field field, int index) const
{
    switch (field) {
    case Field::PageNumber:
        // On a master there is no page to number — the caller says so by
        // passing no page index — so the field shows the placeholder PagePlus
        // shows: a hash (`X5` p. 59).
        if (index < 0 || index >= m_pages.size())
            return QStringLiteral("#");
        return pageNumberText(index);
    case Field::PageCount:
        return QString::number(m_pages.size());
    case Field::None:
        break;
    }
    return {};
}

void Publication::setPageSection(int index, const Section &section)
{
    if (index < 0 || index >= m_pages.size())
        return;
    m_pages[index].section = section;
    touch();
    Q_EMIT structureChanged();
}

QStringList Publication::addHeaderFooter(const QString &masterId, const QString &headerText,
                                         const QString &footerText, bool pageNumberInFooter)
{
    const int at = indexOfMaster(masterId);
    if (at < 0)
        return {};
    Master &m = m_masters[at];
    QStringList made;

    const QRectF margins = m_setup.marginRect();
    // Above the top margin and below the bottom one: a header inside the text
    // area is not a header, it is a first line (`X5` p. 58's warning about
    // leaving room).
    const double band = 18.0;

    const auto text = [&](const QString &content, const QRectF &box, Qt::Alignment align,
                          Field field) {
        PageObject o;
        o.id = newId();
        o.type = ObjectType::ArtisticText;
        o.box = box;
        o.text = content;
        o.field = field;
        o.style.size = 9.0;
        o.style.inset = 0.0;
        o.style.align = align;
        o.name = field == Field::PageNumber ? QStringLiteral("Page number")
                                            : (content.isEmpty() ? QStringLiteral("Footer")
                                                                 : content.left(24));
        m.objects.append(o);
        made.append(o.id);
    };

    if (!headerText.isEmpty()) {
        text(headerText,
             QRectF(margins.left(), qMax(0.0, margins.top() - band - 4), margins.width(), band),
             Qt::AlignLeft, Field::None);
    }
    if (!footerText.isEmpty()) {
        text(footerText, QRectF(margins.left(), margins.bottom() + 4, margins.width(), band),
             Qt::AlignLeft, Field::None);
    }
    if (pageNumberInFooter) {
        text(QString(),
             QRectF(margins.left(), margins.bottom() + 4, margins.width(), band),
             Qt::AlignHCenter, Field::PageNumber);
    }

    if (made.isEmpty())
        return made;
    touch();
    Q_EMIT structureChanged();
    return made;
}

// ------------------------------------------------- repeated objects → master

namespace {

/** What makes two objects on different pages "the same object repeated": the
 *  kind of thing it is, where it is, and what is in it. Position is rounded to
 *  a tenth of a point, because two objects a thousandth of a point apart were
 *  pasted, not placed. */
QString repeatKey(const PageObject &o)
{
    return QStringLiteral("%1|%2|%3|%4|%5|%6|%7|%8|%9")
        .arg(typeToken(o.type))
        .arg(qRound(o.box.x() * 10))
        .arg(qRound(o.box.y() * 10))
        .arg(qRound(o.box.width() * 10))
        .arg(qRound(o.box.height() * 10))
        .arg(o.text, o.source,
             o.fill.isSet() ? QString::fromUtf8(QJsonDocument(o.fill.toJson()).toJson(
                                  QJsonDocument::Compact))
                            : QString(),
             o.line.isSet() ? QString::fromUtf8(QJsonDocument(o.line.toJson()).toJson(
                                  QJsonDocument::Compact))
                            : QString());
}

} // namespace

QVector<Publication::Repeated> Publication::repeatedObjects(int minimumPages) const
{
    QHash<QString, QVector<int>> pagesByKey;
    QHash<QString, PageObject> sample;
    QStringList order;

    for (int i = 0; i < m_pages.size(); ++i) {
        QSet<QString> seenOnThisPage;
        for (const PageObject &o : m_pages.at(i).objects) {
            const QString key = repeatKey(o);
            // Twice on one page is not a repeat across pages.
            if (seenOnThisPage.contains(key))
                continue;
            seenOnThisPage.insert(key);
            if (!pagesByKey.contains(key)) {
                sample.insert(key, o);
                order.append(key);
            }
            pagesByKey[key].append(i);
        }
    }

    QVector<Repeated> out;
    for (const QString &key : order) {
        const QVector<int> &pages = pagesByKey.value(key);
        if (pages.size() < qMax(2, minimumPages))
            continue;
        Repeated r;
        r.object = sample.value(key);
        r.pages = pages;
        out.append(r);
    }
    return out;
}

int Publication::promoteToMaster(const QVector<Repeated> &repeats, const QString &masterId)
{
    const int at = indexOfMaster(masterId);
    if (at < 0 || repeats.isEmpty())
        return 0;
    Master &m = m_masters[at];

    int taken = 0;
    for (const Repeated &r : repeats) {
        const QString key = repeatKey(r.object);
        PageObject copy = r.object;
        copy.id = newId();
        copy.layerId.clear();
        copy.stuckTo.clear();
        m.objects.append(copy);

        for (int pageIndex : r.pages) {
            if (pageIndex < 0 || pageIndex >= m_pages.size())
                continue;
            Page &page = m_pages[pageIndex];
            for (int i = page.objects.size() - 1; i >= 0; --i) {
                if (repeatKey(page.objects.at(i)) != key)
                    continue;
                page.objects.remove(i);
                ++taken;
                break; // one per page: the key was collected once per page
            }
            // The master has to be under the page for the promotion to show.
            if (!page.masterIds.contains(masterId))
                page.masterIds.append(masterId);
        }
    }
    if (taken) {
        touch();
        Q_EMIT structureChanged();
    }
    return taken;
}

QJsonObject Publication::toJson() const
{
    QJsonObject root;
    root[QStringLiteral("name")] = m_name;
    root[QStringLiteral("unit")] = Units::token(m_unit);
    root[QStringLiteral("scale")] = m_scale;
    root[QStringLiteral("page")] = m_setup.toJson();
    root[QStringLiteral("currentPage")] = m_current;
    // Where the user was, so reopening a publication — and undoing a change
    // made on a master — puts them back there.
    if (!m_editingMaster.isEmpty())
        root[QStringLiteral("editingMaster")] = m_editingMaster;
    if (!m_currentLayer.isEmpty())
        root[QStringLiteral("currentLayer")] = m_currentLayer;

    const auto objectArray = [](const QVector<PageObject> &objs) {
        QJsonArray a;
        for (const PageObject &o : objs)
            a.append(o.toJson());
        return a;
    };

    const auto guideArray = [](const QVector<Guide> &guides) {
        QJsonArray a;
        for (const Guide &g : guides)
            a.append(g.toJson());
        return a;
    };

    const auto groupArray = [](const QVector<Group> &groups) {
        QJsonArray a;
        for (const Group &g : groups)
            a.append(g.toJson());
        return a;
    };

    QJsonArray masters;
    for (const Master &m : m_masters) {
        QJsonObject o;
        o[QStringLiteral("id")] = m.id;
        o[QStringLiteral("name")] = m.name;
        o[QStringLiteral("objects")] = objectArray(m.objects);
        if (m.dual) {
            o[QStringLiteral("dual")] = true;
            o[QStringLiteral("rightObjects")] = objectArray(m.rightObjects);
        }
        if (!m.guides.isEmpty())
            o[QStringLiteral("guides")] = guideArray(m.guides);
        if (!m.groups.isEmpty())
            o[QStringLiteral("groups")] = groupArray(m.groups);
        masters.append(o);
    }
    root[QStringLiteral("masters")] = masters;

    QJsonArray pages;
    for (const Page &p : m_pages) {
        QJsonObject o;
        o[QStringLiteral("id")] = p.id;
        o[QStringLiteral("title")] = p.title;
        // `master` names the first master and `masters` the whole list. Both
        // are written: a reader that only knows about one master per page —
        // and version 2 as first published was one — still reads the right
        // one rather than none.
        o[QStringLiteral("master")] = p.masterId();
        if (p.masterIds.size() > 1)
            o[QStringLiteral("masters")] = stringArray(p.masterIds);
        if (!p.overriddenMasterObjects.isEmpty())
            o[QStringLiteral("overrides")] = stringArray(p.overriddenMasterObjects);
        o[QStringLiteral("objects")] = objectArray(p.objects);
        if (!p.guides.isEmpty())
            o[QStringLiteral("guides")] = guideArray(p.guides);
        if (!p.layers.isEmpty()) {
            QJsonArray a;
            for (const Layer &l : p.layers)
                a.append(l.toJson());
            o[QStringLiteral("layers")] = a;
        }
        if (!p.groups.isEmpty())
            o[QStringLiteral("groups")] = groupArray(p.groups);
        if (p.section.start)
            o[QStringLiteral("section")] = p.section.toJson();
        if (!p.notes.isEmpty())
            o[QStringLiteral("notes")] = p.notes;
        pages.append(o);
    }
    root[QStringLiteral("pages")] = pages;

    if (!m_assets.isEmpty()) {
        // Sorted, so two saves of the same publication are the same bytes and a
        // diff of a `.pagc` is readable.
        QJsonObject assets;
        QStringList keys = m_assets.keys();
        keys.sort();
        for (const QString &k : keys)
            assets[k] = m_assets.value(k);
        root[QStringLiteral("assets")] = assets;
    }

    // The publication's own designs and variables, both sorted for the same
    // reason the assets are (`P9`, docs/FORMATS.md §2.8).
    if (!m_designs.isEmpty()) {
        QJsonObject designs;
        QStringList keys = m_designs.keys();
        keys.sort();
        for (const QString &k : keys)
            designs[k] = m_designs.value(k);
        root[QStringLiteral("designs")] = designs;
    }
    if (!m_variables.isEmpty()) {
        QJsonObject variables;
        QStringList names = m_variables.keys();
        names.sort();
        for (const QString &n : names)
            variables[n] = m_variables.value(n);
        root[QStringLiteral("variables")] = variables;
    }

    // The stories, in the order they were made, and the style sheet. They are
    // publication-level and not page-level because a story is not on a page —
    // its frames are, and they can be on any number of them.
    if (!m_storyOrder.isEmpty()) {
        QJsonArray stories;
        for (const QString &id : m_storyOrder) {
            const auto found = m_stories.constFind(id);
            if (found != m_stories.cend())
                stories.append(found->toJson());
        }
        root[QStringLiteral("stories")] = stories;
    }
    root[QStringLiteral("textStyles")] = m_textStyles.toJson();

    // --- colour (parity H, docs/FORMATS.md §2.6) ---
    // The palette, the scheme and the object styles are the publication's,
    // not a page's: a spot ink is an ink the *job* prints with, and a scheme
    // that was per page would not be a scheme.
    if (!m_palette.swatches().isEmpty() || !m_palette.inks().isEmpty())
        root[QStringLiteral("palette")] = m_palette.toJson();
    if (!m_scheme.isEmpty())
        root[QStringLiteral("scheme")] = m_scheme.toJson();
    if (!m_objectStyles.isEmpty()) {
        QJsonArray styles;
        for (const ObjectStyle &s : m_objectStyles)
            styles.append(s.toJson());
        root[QStringLiteral("objectStyles")] = styles;
    }
    if (m_cmsSettings != Ink::CmsSettings())
        root[QStringLiteral("colourManagement")] = m_cmsSettings.toJson();

    // --- structured content (parity F) ---
    // The events, the saved AutoFormats and the merge list are the
    // publication's for the same reason the palette is: §9.15 says the event
    // types are switchable per publication, a format saved from one table is
    // offered to the next, and a merge list that had to be found again every
    // time the file was opened would be a merge list nobody used twice.
    root[QStringLiteral("events")] = m_events.toJson();
    if (!m_tableFormats.isEmpty()) {
        QJsonArray formats;
        for (const Content::TableFormat &f : m_tableFormats)
            formats.append(f.toJson());
        root[QStringLiteral("tableFormats")] = formats;
    }
    if (!m_merge.isEmpty())
        root[QStringLiteral("merge")] = m_merge.toJson();
    return root;
}

bool Publication::loadJson(const QJsonObject &root, QString *error)
{
    const QJsonArray pages = root.value(QStringLiteral("pages")).toArray();
    if (pages.isEmpty()) {
        if (error)
            *error = QStringLiteral("the publication has no pages");
        return false;
    }

    const auto readObjects = [](const QJsonArray &a) {
        QVector<PageObject> out;
        out.reserve(a.size());
        for (const QJsonValue &v : a)
            out.append(PageObject::fromJson(v.toObject()));
        return out;
    };

    m_name = root.value(QStringLiteral("name")).toString(QStringLiteral("Untitled Publication"));
    m_unit = Units::fromToken(root.value(QStringLiteral("unit")).toString());
    m_scale = root.value(QStringLiteral("scale")).toDouble(1.0);
    if (m_scale <= 0)
        m_scale = 1.0;
    m_setup = PageSetup::fromJson(root.value(QStringLiteral("page")).toObject());
    if (m_setup.width <= 0 || m_setup.height <= 0)
        m_setup = PageSetup::a4Portrait();

    const auto readGuides = [](const QJsonArray &a) {
        QVector<Guide> out;
        out.reserve(a.size());
        for (const QJsonValue &v : a)
            out.append(Guide::fromJson(v.toObject()));
        return out;
    };

    const auto readGroups = [](const QJsonArray &a) {
        QVector<Group> out;
        out.reserve(a.size());
        for (const QJsonValue &v : a) {
            const Group g = Group::fromJson(v.toObject());
            if (!g.id.isEmpty())
                out.append(g);
        }
        return out;
    };

    m_masters.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("masters")).toArray()) {
        const QJsonObject o = v.toObject();
        Master m;
        m.id = o.value(QStringLiteral("id")).toString();
        if (m.id.isEmpty())
            m.id = newId();
        m.name = o.value(QStringLiteral("name")).toString(QStringLiteral("Master"));
        m.objects = readObjects(o.value(QStringLiteral("objects")).toArray());
        m.dual = o.value(QStringLiteral("dual")).toBool(false);
        m.rightObjects = readObjects(o.value(QStringLiteral("rightObjects")).toArray());
        m.guides = readGuides(o.value(QStringLiteral("guides")).toArray());
        m.groups = readGroups(o.value(QStringLiteral("groups")).toArray());
        pruneGroups(m.groups, m.objects);
        m_masters.append(m);
    }
    if (m_masters.isEmpty()) {
        Master m;
        m.id = newId();
        m.name = QStringLiteral("Master A");
        m_masters.append(m);
    }

    m_pages.clear();
    for (const QJsonValue &v : pages) {
        const QJsonObject o = v.toObject();
        Page p;
        p.id = o.value(QStringLiteral("id")).toString();
        if (p.id.isEmpty())
            p.id = newId();
        p.title = o.value(QStringLiteral("title")).toString(
            QStringLiteral("Page %1").arg(m_pages.size() + 1));
        p.notes = o.value(QStringLiteral("notes")).toString();
        p.masterIds = stringList(o.value(QStringLiteral("masters")));
        if (p.masterIds.isEmpty()) {
            const QString one = o.value(QStringLiteral("master")).toString();
            if (!one.isEmpty())
                p.masterIds.append(one);
        }
        for (int i = p.masterIds.size() - 1; i >= 0; --i) {
            if (!master(p.masterIds.at(i)))
                p.masterIds.removeAt(i);
        }
        if (p.masterIds.isEmpty())
            p.masterIds.append(m_masters.first().id);
        p.overriddenMasterObjects = stringList(o.value(QStringLiteral("overrides")));
        p.objects = readObjects(o.value(QStringLiteral("objects")).toArray());
        p.guides = readGuides(o.value(QStringLiteral("guides")).toArray());
        for (const QJsonValue &lv : o.value(QStringLiteral("layers")).toArray())
            p.layers.append(Layer::fromJson(lv.toObject()));
        p.groups = readGroups(o.value(QStringLiteral("groups")).toArray());
        pruneGroups(p.groups, p.objects);
        p.section = Section::fromJson(o.value(QStringLiteral("section")).toObject());
        ensureLayers(p);
        // An object naming a layer the file does not have would be invisible,
        // so it is put on the bottom one instead.
        QStringList known;
        for (const Layer &l : p.layers)
            known.append(l.id);
        for (PageObject &obj : p.objects) {
            if (!known.contains(obj.layerId))
                obj.layerId = p.layers.first().id;
        }
        m_pages.append(p);
    }

    m_assets.clear();
    const QJsonObject assets = root.value(QStringLiteral("assets")).toObject();
    for (auto it = assets.constBegin(); it != assets.constEnd(); ++it)
        m_assets.insert(it.key(), it.value().toString());

    m_designs.clear();
    const QJsonObject designs = root.value(QStringLiteral("designs")).toObject();
    for (auto it = designs.constBegin(); it != designs.constEnd(); ++it)
        m_designs.insert(it.key(), it.value().toObject());

    m_variables.clear();
    const QJsonObject variables = root.value(QStringLiteral("variables")).toObject();
    for (auto it = variables.constBegin(); it != variables.constEnd(); ++it)
        m_variables.insert(it.key(), it.value().toString());

    m_stories.clear();
    m_storyOrder.clear();
    m_layouts.clear();
    const QJsonArray stories = root.value(QStringLiteral("stories")).toArray();
    for (const QJsonValue &value : stories) {
        Text::Story story = Text::Story::fromJson(value.toObject());
        if (story.id.isEmpty())
            story.id = newId();
        if (!m_stories.contains(story.id))
            m_storyOrder.append(story.id);
        m_stories.insert(story.id, story);
    }
    const QJsonObject styles = root.value(QStringLiteral("textStyles")).toObject();
    m_textStyles = styles.isEmpty() ? Text::StyleSheet::withDefaults()
                                    : Text::StyleSheet::fromJson(styles);
    // A text frame read from a file written before this phase has words in
    // `text` and no story. It gets one, so that every text object in a loaded
    // publication is the same kind of thing and nothing downstream has to
    // know which era its file came from.
    adoptLooseText();

    m_current = qBound(0, root.value(QStringLiteral("currentPage")).toInt(0), m_pages.size() - 1);
    // Undo restores a snapshot through here, and a snapshot taken while a
    // master was being edited has to come back to that master — otherwise
    // undoing a change made on a master drops the canvas onto a page.
    const QString editing = root.value(QStringLiteral("editingMaster")).toString();
    m_editingMaster = indexOfMaster(editing) >= 0 ? editing : QString();
    m_currentLayer = root.value(QStringLiteral("currentLayer")).toString();

    // --- colour (parity H) ---
    m_palette = root.contains(QStringLiteral("palette"))
        ? Ink::Palette::fromJson(root.value(QStringLiteral("palette")).toObject())
        : Ink::Palette::publicationPalette();
    m_scheme = Ink::Scheme::fromJson(root.value(QStringLiteral("scheme")).toObject());
    m_objectStyles.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("objectStyles")).toArray()) {
        const ObjectStyle style = ObjectStyle::fromJson(v.toObject());
        if (!style.name.isEmpty())
            m_objectStyles.append(style);
    }
    m_cmsSettings =
        Ink::CmsSettings::fromJson(root.value(QStringLiteral("colourManagement")).toObject());
    // The engine is a cache of the settings, so it goes when they do.
    m_cms.reset();

    // --- structured content (parity F) ---
    m_events = root.contains(QStringLiteral("events"))
        ? Content::EventStore::fromJson(root.value(QStringLiteral("events")).toObject())
        : Content::EventStore::defaults();
    m_tableFormats.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("tableFormats")).toArray()) {
        const Content::TableFormat format = Content::TableFormat::fromJson(v.toObject());
        if (!format.name.isEmpty())
            m_tableFormats.append(format);
    }
    m_merge = Content::MergeData::fromJson(root.value(QStringLiteral("merge")).toObject());
    // A connector read from a file has its route rebuilt from the shapes it
    // joins rather than trusted: the shapes may have been moved by a hand
    // edit, and the route is derived either way.
    syncConnectors();

    Q_EMIT currentPageChanged(m_current);
    Q_EMIT editingMasterChanged(m_editingMaster);
    Q_EMIT layersChanged();
    Q_EMIT guidesChanged();
    Q_EMIT storiesChanged();
    Q_EMIT structureChanged();
    Q_EMIT changed();
    return true;
}

void Publication::setFilePath(const QString &path)
{
    m_filePath = path;
}

void Publication::setModified(bool modified)
{
    if (m_modified == modified)
        return;
    m_modified = modified;
    Q_EMIT modifiedChanged(m_modified);
}

void Publication::beginBulk()
{
    if (m_bulk++ == 0) {
        m_bulkChanged = false;
        blockSignals(true);
    }
}

void Publication::endBulk()
{
    if (m_bulk <= 0)
        return;
    if (--m_bulk > 0)
        return;
    blockSignals(false);
    if (!m_bulkChanged)
        return;
    m_bulkChanged = false;
    // One of each, in the order the window expects: what changed, then what
    // moved, then what the text did.
    Q_EMIT modifiedChanged(m_modified);
    Q_EMIT structureChanged();
    Q_EMIT storiesChanged();
    Q_EMIT changed();
}

void Publication::touch()
{
    if (m_bulk > 0)
        m_bulkChanged = true;
    // The laid-out stories are a cache over the document and nothing else, so
    // any change at all invalidates the lot. Working out which stories a
    // change could possibly have affected would be a second model of the
    // dependencies between objects, frames and pages, and the first one it
    // got wrong would be a publication that drew stale text.
    m_layouts.clear();
    setModified(true);
    Q_EMIT changed();
}

} // namespace Doc
