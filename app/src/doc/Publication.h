#pragma once

#include "Units.h"

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QRectF>
#include <QString>
#include <QVector>

// The publication: pages, spreads, masters and the objects on them.
//
// All geometry is in points, page coordinates, y down from the top-left corner
// of the page. See docs/FORMATS.md.
namespace Doc {

enum class ObjectType {
    Rectangle,
    Ellipse,
    Line,
    TextFrame,
    ArtisticText,
    Picture,
    Pdf,
};

QString typeToken(ObjectType type);
ObjectType typeFromToken(const QString &token, bool *ok = nullptr);
/** The name the status bar and the Layers panel call this kind of object. */
QString typeName(ObjectType type);
/** Whether this kind of object holds text a person types into it. */
bool isTextual(ObjectType type);

struct TextStyle
{
    QString family = QStringLiteral("Noto Sans");
    double size = 12.0; // points
    bool bold = false;
    bool italic = false;
    bool underline = false;
    double lineHeight = 1.4; // multiple of the point size
    QColor colour = QColor(QStringLiteral("#1b2026"));
    Qt::Alignment align = Qt::AlignLeft;
    double inset = 2.0; // points of air between the frame edge and the text
    int columns = 1;
    double columnGap = 12.0;

    bool operator==(const TextStyle &o) const;
    bool operator!=(const TextStyle &o) const { return !(*this == o); }
};

struct PageObject
{
    QString id;
    QString name;
    ObjectType type = ObjectType::Rectangle;
    QRectF box;             // points, page coordinates
    double rotation = 0.0;  // degrees clockwise about the box centre
    double opacity = 1.0;
    bool locked = false;
    bool hidden = false;

    QColor fill;            // invalid == no fill
    QColor line;            // invalid == no line
    double lineWidth = 0.0; // points
    double cornerRadius = 0.0;

    QString text;
    TextStyle style;

    /** Where the picture or PDF comes from: a filesystem path, or
     *  `asset:<key>` naming an entry in Publication::assets() — which is how
     *  the Python PAGEdesigner embedded pictures and how its files still do. */
    QString source;
    int sourcePage = 1; // which page of a placed PDF

    /** The box after rotation — what a marquee and a bounding box have to use. */
    QRectF bounds() const;
    /** True when @a point (page coordinates) is inside the object. */
    bool contains(const QPointF &point) const;

    QJsonObject toJson() const;
    static PageObject fromJson(const QJsonObject &o);
};

struct PageSetup
{
    double width = 0;  // points
    double height = 0;
    bool facingPages = false;
    double marginLeft = 0;
    double marginRight = 0;
    double marginTop = 0;
    double marginBottom = 0;
    double bleed = 0;

    static PageSetup a4Portrait();
    QSizeF size() const { return {width, height}; }
    /** The margin rectangle in page coordinates. */
    QRectF marginRect() const;
    QJsonObject toJson() const;
    static PageSetup fromJson(const QJsonObject &o);
};

struct Master
{
    QString id;
    QString name;
    QVector<PageObject> objects;
};

struct Page
{
    QString id;
    QString title;
    QString masterId;
    QVector<PageObject> objects;
};

/** A fresh id — eight hex digits, the same shape the Python PAGEdesigner uses,
 *  so an imported file's ids and ours are indistinguishable. */
QString newId();

/** The publication. One instance per open window.
 *
 *  Mutation goes through the setters, each of which emits `changed()`; undo is
 *  a layer above (see UndoStack) and works by snapshotting `toJson()`, so there
 *  is no way to change the document without undo seeing it. */
class Publication : public QObject
{
    Q_OBJECT

public:
    explicit Publication(QObject *parent = nullptr);

    /** A new publication: A4 portrait, 15mm margins, one page, one master. */
    static Publication *createDefault(QObject *parent = nullptr);

    QString name() const { return m_name; }
    void setName(const QString &name);

    Units::Unit unit() const { return m_unit; }
    void setUnit(Units::Unit unit);

    /** The publication scale — 1.0 is full size; 0.02 is a 1:50 plan. */
    double scale() const { return m_scale; }
    void setScale(double scale);

    PageSetup setup() const { return m_setup; }
    void setSetup(const PageSetup &setup);

    int pageCount() const { return m_pages.size(); }
    const QVector<Page> &pages() const { return m_pages; }
    const Page &page(int index) const;
    int currentPageIndex() const { return m_current; }
    void setCurrentPageIndex(int index);
    const Page &currentPage() const { return page(m_current); }

    const QVector<Master> &masters() const { return m_masters; }
    const Master *master(const QString &id) const;
    /** The master assigned to page @a index, or nullptr. */
    const Master *masterForPage(int index) const;

    /** Add a page after @a afterIndex (-1 appends) and return its index. */
    int addPage(int afterIndex = -1, const QString &title = {});
    void removePage(int index);
    void setPageTitle(int index, const QString &title);
    void setPageMaster(int index, const QString &masterId);
    QString addMaster(const QString &name = {});

    /** Embedded pictures, keyed the way `asset:<key>` sources name them. The
     *  values are `data:` URIs — the form the Python PAGEdesigner wrote, kept
     *  so its files open without their pictures going missing. */
    const QHash<QString, QString> &assets() const { return m_assets; }
    /** Embed @a dataUri and return the key an object's `source` should use —
     *  content-addressed, so embedding the same picture twice stores it once. */
    QString addAsset(const QString &dataUri);
    void setAsset(const QString &key, const QString &dataUri);
    QString asset(const QString &key) const { return m_assets.value(key); }

    /** Spreads: with facing pages on, page 1 stands alone on the right and the
     *  rest pair up, which is how a bound publication actually reads. Returns
     *  the page indices in the spread that contains @a pageIndex. */
    QVector<int> spreadFor(int pageIndex) const;
    int spreadCount() const;
    /** The page indices of spread @a spreadIndex. */
    QVector<int> spread(int spreadIndex) const;
    /** Which spread page @a pageIndex falls in. */
    int spreadOfPage(int pageIndex) const;

    // --- objects on the current page -------------------------------------
    const QVector<PageObject> &objects() const;
    QVector<PageObject> &mutableObjects();
    const PageObject *object(const QString &id) const;
    int indexOfObject(const QString &id) const;

    /** Add @a object to the current page and return its id, assigning one if
     *  it has none. */
    QString addObject(PageObject object);
    void removeObject(const QString &id);
    void updateObject(const PageObject &object);
    /** Move @a id to position @a to in the current page's z-order. */
    void reorderObject(const QString &id, int to);

    // --- whole-document state --------------------------------------------
    QJsonObject toJson() const;
    /** Replace everything. Used by file loading and by undo. */
    bool loadJson(const QJsonObject &root, QString *error = nullptr);

    QString filePath() const { return m_filePath; }
    void setFilePath(const QString &path);
    bool isModified() const { return m_modified; }
    void setModified(bool modified);

Q_SIGNALS:
    /** Anything about the content changed. */
    void changed();
    /** Pages were added, removed or reordered, or the current page moved. */
    void structureChanged();
    void modifiedChanged(bool modified);
    void currentPageChanged(int index);

private:
    void touch();

    QString m_name = QStringLiteral("Untitled Publication");
    Units::Unit m_unit = Units::Unit::Millimetres;
    double m_scale = 1.0;
    PageSetup m_setup;
    QVector<Page> m_pages;
    QVector<Master> m_masters;
    QHash<QString, QString> m_assets;
    int m_current = 0;
    QString m_filePath;
    bool m_modified = false;
};

} // namespace Doc
