#include "Publication.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QTransform>
#include <QUuid>
#include <QtMath>

namespace Doc {

namespace {

struct TypeRow
{
    ObjectType type;
    const char *token;
    const char *name;
};

const TypeRow kTypes[] = {
    {ObjectType::Rectangle, "rect", "Rectangle"},
    {ObjectType::Ellipse, "ellipse", "Ellipse"},
    {ObjectType::Line, "line", "Line"},
    {ObjectType::TextFrame, "text", "Text frame"},
    {ObjectType::ArtisticText, "artistic", "Artistic text"},
    {ObjectType::Picture, "picture", "Picture"},
    {ObjectType::Pdf, "pdf", "Placed PDF"},
};

QString colourToJson(const QColor &c)
{
    return c.isValid() ? c.name(QColor::HexRgb) : QString();
}

QColor colourFromJson(const QJsonValue &v)
{
    const QString s = v.toString();
    if (s.isEmpty())
        return {};
    const QColor c(s);
    return c.isValid() ? c : QColor();
}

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

bool TextStyle::operator==(const TextStyle &o) const
{
    return family == o.family && qFuzzyCompare(size, o.size) && bold == o.bold
        && italic == o.italic && underline == o.underline
        && qFuzzyCompare(lineHeight, o.lineHeight) && colour == o.colour && align == o.align
        && qFuzzyCompare(inset, o.inset) && columns == o.columns
        && qFuzzyCompare(columnGap, o.columnGap);
}

// ---------------------------------------------------------------- PageObject

QRectF PageObject::bounds() const
{
    if (qFuzzyIsNull(rotation))
        return box.normalized();
    QTransform t;
    t.translate(box.center().x(), box.center().y());
    t.rotate(rotation);
    t.translate(-box.center().x(), -box.center().y());
    return t.mapRect(box.normalized());
}

bool PageObject::contains(const QPointF &point) const
{
    const QRectF b = box.normalized();
    if (qFuzzyIsNull(rotation)) {
        if (type == ObjectType::Line) {
            // A line has no area, so a hit is "within a few points of it".
            const QLineF l(b.topLeft(), b.bottomRight());
            const double tolerance = qMax(3.0, lineWidth);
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

    // Rotate the point back into the object's own frame and test there.
    QTransform t;
    t.translate(b.center().x(), b.center().y());
    t.rotate(-rotation);
    t.translate(-b.center().x(), -b.center().y());
    PageObject unrotated = *this;
    unrotated.rotation = 0;
    return unrotated.contains(t.map(point));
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
    if (!qFuzzyCompare(opacity, 1.0))
        o[QStringLiteral("opacity")] = opacity;
    if (locked)
        o[QStringLiteral("locked")] = true;
    if (hidden)
        o[QStringLiteral("hidden")] = true;
    if (fill.isValid())
        o[QStringLiteral("fill")] = colourToJson(fill);
    if (line.isValid())
        o[QStringLiteral("line")] = colourToJson(line);
    if (!qFuzzyIsNull(lineWidth))
        o[QStringLiteral("lineWidth")] = lineWidth;
    if (!qFuzzyIsNull(cornerRadius))
        o[QStringLiteral("cornerRadius")] = cornerRadius;
    if (!text.isEmpty())
        o[QStringLiteral("text")] = text;
    if (!source.isEmpty()) {
        o[QStringLiteral("source")] = source;
        if (type == ObjectType::Pdf)
            o[QStringLiteral("sourcePage")] = sourcePage;
    }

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
        s[QStringLiteral("colour")] = colourToJson(style.colour);
        s[QStringLiteral("align")] = alignToken(style.align);
        s[QStringLiteral("inset")] = style.inset;
        if (style.columns != 1) {
            s[QStringLiteral("columns")] = style.columns;
            s[QStringLiteral("columnGap")] = style.columnGap;
        }
        o[QStringLiteral("style")] = s;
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
    obj.opacity = o.value(QStringLiteral("opacity")).toDouble(1.0);
    obj.locked = o.value(QStringLiteral("locked")).toBool(false);
    obj.hidden = o.value(QStringLiteral("hidden")).toBool(false);
    obj.fill = colourFromJson(o.value(QStringLiteral("fill")));
    obj.line = colourFromJson(o.value(QStringLiteral("line")));
    obj.lineWidth = o.value(QStringLiteral("lineWidth")).toDouble(0.0);
    obj.cornerRadius = o.value(QStringLiteral("cornerRadius")).toDouble(0.0);
    obj.text = o.value(QStringLiteral("text")).toString();
    obj.source = o.value(QStringLiteral("source")).toString();
    obj.sourcePage = o.value(QStringLiteral("sourcePage")).toInt(1);

    const QJsonObject s = o.value(QStringLiteral("style")).toObject();
    if (!s.isEmpty()) {
        TextStyle st;
        st.family = s.value(QStringLiteral("family")).toString(st.family);
        st.size = s.value(QStringLiteral("size")).toDouble(st.size);
        st.bold = s.value(QStringLiteral("bold")).toBool(false);
        st.italic = s.value(QStringLiteral("italic")).toBool(false);
        st.underline = s.value(QStringLiteral("underline")).toBool(false);
        st.lineHeight = s.value(QStringLiteral("lineHeight")).toDouble(st.lineHeight);
        const QColor c = colourFromJson(s.value(QStringLiteral("colour")));
        if (c.isValid())
            st.colour = c;
        st.align = alignFromToken(s.value(QStringLiteral("align")).toString());
        st.inset = s.value(QStringLiteral("inset")).toDouble(st.inset);
        st.columns = qMax(1, s.value(QStringLiteral("columns")).toInt(1));
        st.columnGap = s.value(QStringLiteral("columnGap")).toDouble(st.columnGap);
        obj.style = st;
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
    return s;
}

QRectF PageSetup::marginRect() const
{
    return QRectF(marginLeft, marginTop, qMax(0.0, width - marginLeft - marginRight),
                  qMax(0.0, height - marginTop - marginBottom));
}

QJsonObject PageSetup::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("width")] = width;
    o[QStringLiteral("height")] = height;
    o[QStringLiteral("facingPages")] = facingPages;
    QJsonObject m;
    m[QStringLiteral("left")] = marginLeft;
    m[QStringLiteral("right")] = marginRight;
    m[QStringLiteral("top")] = marginTop;
    m[QStringLiteral("bottom")] = marginBottom;
    o[QStringLiteral("margins")] = m;
    o[QStringLiteral("bleed")] = bleed;
    return o;
}

PageSetup PageSetup::fromJson(const QJsonObject &o)
{
    PageSetup s;
    s.width = o.value(QStringLiteral("width")).toDouble();
    s.height = o.value(QStringLiteral("height")).toDouble();
    s.facingPages = o.value(QStringLiteral("facingPages")).toBool(false);
    const QJsonObject m = o.value(QStringLiteral("margins")).toObject();
    s.marginLeft = m.value(QStringLiteral("left")).toDouble();
    s.marginRight = m.value(QStringLiteral("right")).toDouble();
    s.marginTop = m.value(QStringLiteral("top")).toDouble();
    s.marginBottom = m.value(QStringLiteral("bottom")).toDouble();
    s.bleed = o.value(QStringLiteral("bleed")).toDouble();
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
    page.masterId = m.id;
    m_pages.append(page);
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

const Master *Publication::masterForPage(int index) const
{
    if (index < 0 || index >= m_pages.size())
        return nullptr;
    return master(m_pages.at(index).masterId);
}

int Publication::addPage(int afterIndex, const QString &title)
{
    Page p;
    p.id = newId();
    p.masterId = m_masters.isEmpty() ? QString() : m_masters.first().id;
    const int at = (afterIndex < 0 || afterIndex >= m_pages.size()) ? m_pages.size()
                                                                    : afterIndex + 1;
    p.title = title.isEmpty() ? QStringLiteral("Page %1").arg(at + 1) : title;
    m_pages.insert(at, p);
    touch();
    Q_EMIT structureChanged();
    return at;
}

void Publication::removePage(int index)
{
    if (index < 0 || index >= m_pages.size() || m_pages.size() == 1)
        return;
    m_pages.remove(index);
    m_current = qBound(0, m_current, m_pages.size() - 1);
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

void Publication::setPageMaster(int index, const QString &masterId)
{
    if (index < 0 || index >= m_pages.size() || m_pages.at(index).masterId == masterId)
        return;
    m_pages[index].masterId = masterId;
    touch();
    Q_EMIT structureChanged();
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
    if (m_current < 0 || m_current >= m_pages.size())
        return empty;
    return m_pages.at(m_current).objects;
}

QVector<PageObject> &Publication::mutableObjects()
{
    // The constructor and loadJson() both guarantee at least one page, and
    // removePage() will not take the last — so this index is always valid.
    return m_pages[qBound(0, m_current, m_pages.size() - 1)].objects;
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
    mutableObjects()[at] = object;
    touch();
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

QJsonObject Publication::toJson() const
{
    QJsonObject root;
    root[QStringLiteral("name")] = m_name;
    root[QStringLiteral("unit")] = Units::token(m_unit);
    root[QStringLiteral("scale")] = m_scale;
    root[QStringLiteral("page")] = m_setup.toJson();
    root[QStringLiteral("currentPage")] = m_current;

    const auto objectArray = [](const QVector<PageObject> &objs) {
        QJsonArray a;
        for (const PageObject &o : objs)
            a.append(o.toJson());
        return a;
    };

    QJsonArray masters;
    for (const Master &m : m_masters) {
        QJsonObject o;
        o[QStringLiteral("id")] = m.id;
        o[QStringLiteral("name")] = m.name;
        o[QStringLiteral("objects")] = objectArray(m.objects);
        masters.append(o);
    }
    root[QStringLiteral("masters")] = masters;

    QJsonArray pages;
    for (const Page &p : m_pages) {
        QJsonObject o;
        o[QStringLiteral("id")] = p.id;
        o[QStringLiteral("title")] = p.title;
        o[QStringLiteral("master")] = p.masterId;
        o[QStringLiteral("objects")] = objectArray(p.objects);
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

    m_masters.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("masters")).toArray()) {
        const QJsonObject o = v.toObject();
        Master m;
        m.id = o.value(QStringLiteral("id")).toString();
        if (m.id.isEmpty())
            m.id = newId();
        m.name = o.value(QStringLiteral("name")).toString(QStringLiteral("Master"));
        m.objects = readObjects(o.value(QStringLiteral("objects")).toArray());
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
        p.masterId = o.value(QStringLiteral("master")).toString();
        if (!master(p.masterId))
            p.masterId = m_masters.first().id;
        p.objects = readObjects(o.value(QStringLiteral("objects")).toArray());
        m_pages.append(p);
    }

    m_assets.clear();
    const QJsonObject assets = root.value(QStringLiteral("assets")).toObject();
    for (auto it = assets.constBegin(); it != assets.constEnd(); ++it)
        m_assets.insert(it.key(), it.value().toString());

    m_current = qBound(0, root.value(QStringLiteral("currentPage")).toInt(0), m_pages.size() - 1);

    Q_EMIT currentPageChanged(m_current);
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

void Publication::touch()
{
    setModified(true);
    Q_EMIT changed();
}

} // namespace Doc
