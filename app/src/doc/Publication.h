#pragma once

#include "Imposition.h"
#include "Units.h"
#include "../text/PathText.h"
#include "../text/Story.h"
#include "../text/TextLayout.h"
#include "../text/TextStyles.h"

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPainterPath>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>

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

/** The field an object's text is generated from, rather than typed into. A
 *  page number on a master page is the whole reason this exists: one object,
 *  one number per page (`X5` p. 59). */
enum class Field {
    None,
    PageNumber,
    PageCount,
};

QString fieldToken(Field field);
Field fieldFromToken(const QString &token, bool *ok = nullptr);

/** How text keeps out of an object's way (parity E, "Text wrap around
 *  objects, with the crop outline and the wrap outline kept separate, and the
 *  wrap outline editable").
 *
 *  The separation matters and it is why `outline` is here rather than being
 *  read off the object's shape: a photograph cropped to a circle is still a
 *  rectangle as far as the layout is concerned until someone says otherwise,
 *  and a wrap outline drawn generously around a figure's silhouette is not a
 *  crop at all. One is what you see, the other is where the text goes. */
struct TextWrap
{
    Text::WrapMode mode = Text::WrapMode::None;
    /** Air between the outline and the text, per side. */
    double insetLeft = 0;
    double insetRight = 0;
    double insetTop = 0;
    double insetBottom = 0;
    /** The outline itself, in the object's own coordinates with the box's top
     *  left at the origin, or empty for "use the object's shape". Editing it
     *  is Text ▸ Edit Wrap Outline. */
    QPainterPath outline;

    bool isOn() const { return mode != Text::WrapMode::None; }
    QJsonObject toJson() const;
    static TextWrap fromJson(const QJsonObject &o);
};

/** An artistic-text object's path, when it has one (`X5` p. 114). */
struct PathSettings
{
    Text::PathKind kind = Text::PathKind::None;
    Text::PathFit fit = Text::PathFit::None;
    /** The points of a freehand or edited path, in the object's own
     *  coordinates. Empty means "derive the path from the box". */
    QVector<QPointF> points;

    bool isOn() const { return kind != Text::PathKind::None; }
    QJsonObject toJson() const;
    static PathSettings fromJson(const QJsonObject &o);
};

/** Where an anchored object sits relative to the text it is anchored in
 *  (UI spec §10's "Anchored in text" overlay). */
enum class AnchorPosition {
    /** In the line, taking up room on it like a very large character. */
    Inline,
    AboveLine,
    BelowLine,
    /** Anchored to a position in the text but placed by its own offsets, so
     *  the text flows round it rather than making room on a line. */
    Fixed,
};

enum class AnchorRelativeTo {
    Anchor,
    Column,
    Frame,
    Margin,
    Page,
};

QString anchorPositionToken(AnchorPosition value);
AnchorPosition anchorPositionFromToken(const QString &token);
QString anchorRelativeToken(AnchorRelativeTo value);
AnchorRelativeTo anchorRelativeFromToken(const QString &token);

/** An object anchored into a story (parity E, "Anchored objects"). */
struct Anchor
{
    /** The story the object is anchored in. Empty means it is not anchored. */
    QString storyId;
    AnchorPosition position = AnchorPosition::Inline;
    AnchorRelativeTo relativeTo = AnchorRelativeTo::Anchor;
    /** Offsets from whatever `relativeTo` names, for the positions that are
     *  not simply in the line. */
    double offsetX = 0;
    double offsetY = 0;

    bool isAnchored() const { return !storyId.isEmpty(); }
    QJsonObject toJson() const;
    static Anchor fromJson(const QJsonObject &o);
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
    /** Which layer of its page the object is on. Empty means the bottom layer
     *  — which is what every object in a file written before layers existed
     *  is on. */
    QString layerId;
    /** Objects stuck to a guide move with it (`X5` p. 55's sticky guides). */
    QStringList stuckTo;

    QColor fill;            // invalid == no fill
    QColor line;            // invalid == no line
    double lineWidth = 0.0; // points
    double cornerRadius = 0.0;

    QString text;
    /** When set, `text` is ignored and the displayed string comes from the
     *  publication — see Publication::fieldText(). */
    Field field = Field::None;
    TextStyle style;

    /** The story this frame shows (parity E, "the story as a model separate
     *  from the frames that show it").
     *
     *  A text frame or an artistic-text object holds an id and nothing else
     *  about the text — not the words, not the formatting, not where the
     *  words it shows begin and end. All three belong to the story, which is
     *  why deleting a frame reflows rather than destroying anything, and why
     *  several frames can show one piece of writing. Empty on an object read
     *  from a file written before stories existed; opening such a file makes
     *  a story out of `text` (see PagcFile).
     *
     *  `text` is kept for a field object, where the string genuinely does
     *  belong to the object, and so that a version 2 file we wrote before
     *  this phase still opens. */
    QString storyId;
    /** Even the columns of a frame out, rather than filling each in turn. */
    bool balanceColumns = false;
    TextWrap wrap;
    PathSettings path;
    Anchor anchor;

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
    /** Facing pages may have a master with a left and a right component, so a
     *  spread's background can run across the fold (`X5` p. 35). */
    bool dualMasters = false;
    double marginLeft = 0;
    double marginRight = 0;
    double marginTop = 0;
    double marginBottom = 0;
    double bleed = 0;

    // --- the layout guides (§14.3), which are a property of the publication
    //     and drawn on every page ---
    int rows = 0;
    int columns = 0;
    double rowGutter = 0;
    double columnGutter = 0;

    /** The dot grid's spacing, and the baseline grid's, both in points. */
    double gridSpacing = 0;
    double baselineSpacing = 0;
    double baselineStart = 0;

    // --- auto-imposition (parity C) ---
    Impose::Kind kind = Impose::Kind::Regular;
    Impose::Mode imposition = Impose::Mode::None;
    /** The stock entry the size came from — "a4", "business-card",
     *  "card-a5-side" — or empty for a custom size. */
    QString stockId;
    /** The sheet the imposition prints onto. Empty means "work it out". */
    double sheetWidth = 0;
    double sheetHeight = 0;
    int across = 1;
    int down = 1;
    double gapX = 0;
    double gapY = 0;
    int panels = 2;

    static PageSetup a4Portrait();
    QSizeF size() const { return {width, height}; }
    bool isLandscape() const { return width > height; }
    /** The margin rectangle in page coordinates. */
    QRectF marginRect() const;
    /** The x positions of the column guides, and the y positions of the row
     *  guides, inside the margins. Empty when none is set up. */
    QVector<double> columnGuides() const;
    QVector<double> rowGuides() const;
    /** The imposition this setup asks for, ready for Impose::impose(). */
    Impose::Setup impositionSetup() const;
    /** Take size, sheet and imposition from a stock entry, keeping the
     *  margins and the bleed. */
    void applyStock(const Impose::Stock &entry, bool landscape = false);
    /** Swap width and height, and the margins with them, so a portrait A4 with
     *  a wide foot becomes a landscape A4 with a wide side. */
    void setLandscape(bool landscape);

    QJsonObject toJson() const;
    static PageSetup fromJson(const QJsonObject &o);
};

/** A ruler guide: a line the user drags off a ruler and snaps things to. It
 *  belongs to a page or to a master, which is what makes "copy this guide to
 *  another page" a real operation (`X9` p. 10). */
struct Guide
{
    QString id;
    /** Horizontal is a line across the page at `position` down from the top;
     *  Vertical is a line down the page at `position` from the left. */
    Qt::Orientation orientation = Qt::Horizontal;
    double position = 0; // points
    /** A sticky guide drags the objects snapped to it along with it. */
    bool sticky = false;

    QJsonObject toJson() const;
    static Guide fromJson(const QJsonObject &o);
};

/** A layer of a page. Per page and not per publication, which is what `X5`
 *  p. 55 specifies and what makes a layer useful on a long document. */
struct Layer
{
    QString id;
    QString name;
    bool visible = true;
    bool locked = false;
    /** A layer that is visible on screen but kept off the press — the usual
     *  home for notes to the printer. */
    bool printable = true;
    double opacity = 1.0;
    /** The colour the Layers panel marks this layer's objects in. */
    QColor colour;

    QJsonObject toJson() const;
    static Layer fromJson(const QJsonObject &o);
};

/** How a page number is written. */
enum class NumberStyle {
    Arabic,     //!< 1, 2, 3
    RomanUpper, //!< I, II, III
    RomanLower, //!< i, ii, iii
    AlphaUpper, //!< A, B, C
    AlphaLower, //!< a, b, c
};

QString numberStyleToken(NumberStyle style);
NumberStyle numberStyleFromToken(const QString &token, bool *ok = nullptr);
QString numberStyleName(NumberStyle style);
/** @a number written in @a style. Numbers below 1 come out as "1"'s
 *  equivalent, because a page number of zero is not a thing. */
QString formatNumber(int number, NumberStyle style);

/** A publication section: a run of pages with its own numbering (`X5` p. 60).
 *  It lives on the page that starts it. */
struct Section
{
    /** True when this page begins a new section. The first page of a
     *  publication always does, implicitly. */
    bool start = false;
    QString name;
    /** Carry on from the previous section rather than restarting. */
    bool continueNumbering = true;
    /** The number the section's first page takes when it does not continue. */
    int startNumber = 1;
    NumberStyle style = NumberStyle::Arabic;
    /** Printed before the number — "A-" gives A-1, A-2. */
    QString prefix;

    QJsonObject toJson() const;
    static Section fromJson(const QJsonObject &o);
};

struct Master
{
    QString id;
    QString name;
    QVector<PageObject> objects;
    QVector<Guide> guides;
    /** A dual master has a left and a right component; its left-hand objects
     *  are the ones in `objects` and the right-hand ones are here. */
    QVector<PageObject> rightObjects;
    bool dual = false;
};

struct Page
{
    QString id;
    QString title;
    /** The masters under this page, back to front. X9 can add a second master
     *  to a page without replacing the first, which is why this is a list
     *  (`X9` p. 10). */
    QStringList masterIds;
    /** Which of the page's own master objects have been overridden here —
     *  an id in this set is hidden on the page, so the page's own copy of it
     *  shows instead. */
    QStringList overriddenMasterObjects;
    QVector<PageObject> objects;
    QVector<Guide> guides;
    QVector<Layer> layers;
    Section section;

    /** The first master, which is "the" master in every place that needs one
     *  name — the status bar, the Pages panel's badge. */
    QString masterId() const { return masterIds.isEmpty() ? QString() : masterIds.first(); }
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
    int indexOfMaster(const QString &id) const;
    /** The first master assigned to page @a index, or nullptr. */
    const Master *masterForPage(int index) const;
    /** Every master under page @a index, back to front. */
    QVector<const Master *> mastersForPage(int index) const;
    /** The master objects that show through page @a index, in paint order,
     *  with the page's overrides left out and a dual master's left or right
     *  component chosen by where the page falls in its spread. */
    QVector<PageObject> masterObjectsForPage(int index) const;

    // --- pages ------------------------------------------------------------
    /** Add a page after @a afterIndex (-1 appends) and return its index. */
    int addPage(int afterIndex = -1, const QString &title = {});
    /** Insert @a count pages after @a afterIndex — the Page Manager's bulk
     *  insert. Returns the index of the first one. */
    int addPages(int count, int afterIndex = -1);
    void removePage(int index);
    /** Remove several pages at once, by index. Never takes the last page. */
    void removePages(const QVector<int> &indices);
    /** Copy page @a index, objects, guides, layers and masters together, and
     *  put the copy straight after it. Returns the copy's index. */
    int duplicatePage(int index);
    /** Move page @a from to position @a to — the Pages panel's drag. */
    void movePage(int from, int to);
    void setPageTitle(int index, const QString &title);
    /** Replace page @a index's masters with @a masterId alone. An empty id
     *  leaves the page with none. */
    void setPageMaster(int index, const QString &masterId);
    /** Assign @a masterId to every page in @a indices in one operation —
     *  X9's bulk assignment (`X9` p. 10). */
    void assignMaster(const QVector<int> &indices, const QString &masterId);
    /** Add @a masterId under the masters a page already has, rather than
     *  replacing them — X9's "add additional master". */
    void addMasterToPages(const QVector<int> &indices, const QString &masterId);
    /** Replace @a fromMasterId with @a toMasterId everywhere it is assigned —
     *  X9's "swap out master". Returns how many pages changed. */
    int swapMaster(const QString &fromMasterId, const QString &toMasterId);
    /** Hide master object @a objectId on page @a index and put an editable copy
     *  of it on the page — the per-page override. Returns the copy's id. */
    QString overrideMasterObject(int index, const QString &objectId);
    bool isMasterObjectOverridden(int index, const QString &objectId) const;

    // --- masters ----------------------------------------------------------
    QString addMaster(const QString &name = {});
    /** Copy master @a id, objects and guides together. Returns the copy's id. */
    QString duplicateMaster(const QString &id);
    /** Delete a master, and unassign it from every page that used it. Refuses
     *  to take the last one. */
    void removeMaster(const QString &id);
    void setMasterName(const QString &id, const QString &name);
    void setMasterDual(const QString &id, bool dual);
    /** The master being edited, or empty when the canvas is on a page. */
    QString editingMaster() const { return m_editingMaster; }
    void setEditingMaster(const QString &id);
    bool isEditingMaster() const { return !m_editingMaster.isEmpty(); }

    // --- guides -----------------------------------------------------------
    /** The guides of the page or master currently being edited. */
    const QVector<Guide> &guides() const;
    const Guide *guide(const QString &id) const;
    QString addGuide(Qt::Orientation orientation, double position);
    void moveGuide(const QString &id, double position);
    void setGuideSticky(const QString &id, bool sticky);
    void removeGuide(const QString &id);
    /** Copy @a ids onto page @a pageIndex, or onto the master @a masterId when
     *  that is given — §9.8's "Copy to Page". */
    void copyGuidesTo(const QStringList &ids, int pageIndex, const QString &masterId = {});
    /** Space @a ids evenly between the outermost two of them. */
    void distributeGuides(const QStringList &ids);
    bool guidesLocked() const { return m_guidesLocked; }
    void setGuidesLocked(bool locked);

    // --- layers -----------------------------------------------------------
    /** The layers of the current page, bottom first. */
    const QVector<Layer> &layers() const;
    const Layer *layer(const QString &id) const;
    /** The layer new objects go onto. Always a real layer of the current
     *  page. */
    QString currentLayer() const;
    void setCurrentLayer(const QString &id);
    QString addLayer(const QString &name = {});
    QString duplicateLayer(const QString &id);
    void removeLayer(const QString &id);
    void setLayerName(const QString &id, const QString &name);
    void setLayerVisible(const QString &id, bool visible);
    void setLayerLocked(const QString &id, bool locked);
    void setLayerPrintable(const QString &id, bool printable);
    void setLayerOpacity(const QString &id, double opacity);
    /** Move layer @a id to position @a to, counted from the bottom. */
    void moveLayer(const QString &id, int to);
    /** Merge layer @a id into the one below it, keeping the objects' order. */
    void mergeLayerDown(const QString &id);
    void moveObjectsToLayer(const QStringList &objectIds, const QString &layerId);
    /** Whether a selection may cross layers. Off means only the current
     *  layer's objects can be picked (the Layers panel's Edit All Layers). */
    bool editAllLayers() const { return m_editAllLayers; }
    void setEditAllLayers(bool on);

    // --- page numbering ---------------------------------------------------
    /** The number page @a index carries, counting sections and restarts. */
    int pageNumber(int index) const;
    /** That number written out, with its section's style and prefix. */
    QString pageNumberText(int index) const;
    /** What a field object shows on page @a index. A negative index means
     *  "no page" — a master being edited — and a page-number field there shows
     *  the `#` placeholder. */
    QString fieldText(Field field, int index) const;
    void setPageSection(int index, const Section &section);
    /** The index of the page that starts the section page @a index is in. */
    int sectionStartOfPage(int index) const;

    /** Put a header, a footer, or both on master @a masterId — the wizard's
     *  job in PagePlus (`X5` p. 58). @a headerText and @a footerText may hold
     *  a `#`, which becomes a page-number field. Returns the ids made. */
    QStringList addHeaderFooter(const QString &masterId, const QString &headerText,
                                const QString &footerText, bool pageNumberInFooter);

    /** Objects that appear on three or more pages at the same place with the
     *  same content — the candidates for promotion to a master
     *  (docs/CARRY-OVER.md §1, "Move Repeated Objects to Master Page"). Each
     *  entry is the object as it appears, and the pages it appears on. */
    struct Repeated
    {
        PageObject object;
        QVector<int> pages;
    };
    QVector<Repeated> repeatedObjects(int minimumPages = 2) const;
    /** Move @a repeats onto master @a masterId, removing them from the pages
     *  they came from. Returns how many objects were taken off pages. */
    int promoteToMaster(const QVector<Repeated> &repeats, const QString &masterId);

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
    /** True when page @a pageIndex sits on the right of its spread — which is
     *  the odd-numbered page of a publication read left to right, and what a
     *  dual master's right-hand component applies to. */
    bool isRightHandPage(int pageIndex) const;

    /** The imposition this publication's setup asks for, over its own page
     *  count. */
    Impose::Result imposition() const;

    // --- objects on the current page, or on the master being edited ------
    const QVector<PageObject> &objects() const;
    QVector<PageObject> &mutableObjects();
    /** The objects of page @a index, whichever page is current. */
    const QVector<PageObject> &objectsOfPage(int index) const;
    /** Page @a index's objects in paint order: the layers bottom to top, and
     *  within a layer the objects' own order. Objects on a hidden layer are
     *  left out. */
    QVector<PageObject> objectsInPaintOrder(int index) const;
    /** True when the layer @a object is on allows it to be picked, given the
     *  current layer and whether selection may cross layers. */
    bool isSelectable(const PageObject &object) const;
    const PageObject *object(const QString &id) const;
    int indexOfObject(const QString &id) const;

    // --- text: stories, the frame chain, and the flow (parity E) ----------
    // The implementation of this section is in TextFlow.cpp rather than in
    // Publication.cpp, which is long enough already. It is the same class.

    const Text::StyleSheet &textStyles() const { return m_textStyles; }
    void setTextStyles(const Text::StyleSheet &styles);

    /** Every story in the publication, in a stable order. */
    QStringList storyIds() const;
    const Text::Story *story(const QString &id) const;
    /** Replace a story wholesale — what every text edit does, so that undo
     *  sees one change and the layout cache is dropped once. */
    void setStory(const Text::Story &story);
    /** A new, empty story. Returns its id. */
    QString addStory();
    void removeStory(const QString &id);

    /** The story frame @a frameId shows, and its id. */
    const Text::Story *storyForFrame(const QString &frameId) const;
    QString storyIdForFrame(const QString &frameId) const;

    /** A text frame on the current page or master, with a story of its own.
     *  Returns the object's id. */
    QString addTextFrame(const QRectF &box, ObjectType type = ObjectType::TextFrame);

    // --- linking (parity E, "Linking text frames") ------------------------
    /** Put @a toFrameId on the end of the chain @a fromFrameId is in, so the
     *  text overflowing the first flows into the second. The second frame's
     *  own story goes away if it was empty, and is appended to the first's if
     *  it was not — which is what linking two frames that both have text has
     *  to mean. Returns false when either frame is not a text frame. */
    bool linkFrames(const QString &fromFrameId, const QString &toFrameId);
    /** Take @a frameId out of its chain and give it a story of its own. The
     *  text stays where it was: in the story, which the other frames still
     *  show. */
    void unlinkFrame(const QString &frameId);
    /** The frame after @a frameId in its chain, or empty. */
    QString nextFrame(const QString &frameId) const;
    QString previousFrame(const QString &frameId) const;

    /** AutoFlow (parity E): fill the chain @a frameId is in, making frames —
     *  and, when @a makePages is true, pages — until the story fits. Returns
     *  how many frames were added. New frames take the shape of the one they
     *  follow, which is what makes a chain of body frames come out even. */
    int autoFlow(const QString &frameId, bool makePages = true);

    /** X9's auto-flowing frames: keep the chain exactly long enough for the
     *  story, adding frames and pages as it grows and taking the empty ones
     *  away as it shrinks. Called after every edit to a story whose autofit
     *  is Autofit::AutoFrame. Returns the change in the number of frames. */
    int reflowAutoFrames(const QString &storyId);

    /** Apply the story's autofit, working out and storing the scale that
     *  makes it fit. Returns true when the scale changed. */
    bool applyAutofit(const QString &storyId);
    /** The one-off fitting operations on the Text menu: scale the text in
     *  @a storyId's frames so it exactly fills them. Unlike autofit this
     *  changes the type sizes in the story and leaves no scale behind. */
    bool fitTextToFrames(const QString &storyId, bool allowGrow, bool allowShrink);
    /** Grow or shrink @a frameId to the height its share of the story needs —
     *  Fit Frame to Text. Only sensible for the last frame of a chain. */
    bool fitFrameToText(const QString &frameId);

    // --- the flow ---------------------------------------------------------
    /** @a storyId laid out through its frames, cached until the publication
     *  changes. This is what the canvas paints and what the caret walks. */
    const Text::Result &layoutFor(const QString &storyId) const;
    /** True when @a storyId has more text than its frames hold. */
    bool storyOverflows(const QString &storyId) const;
    /** Where a frame is: which page (or master), and its box. A story's
     *  frames can be on any page, which is the only reason this is needed. */
    struct FrameSite
    {
        int page = -1;
        QString masterId;
        QRectF box;
        bool found = false;
    };
    FrameSite frameSite(const QString &frameId) const;
    /** The text area of @a frame — its box less its inset. */
    static QRectF frameTextRect(const PageObject &frame);
    /** The frame boxes @a storyId flows through, in chain order, ready for
     *  Text::layout(). Public because the Text Frame Properties dialog and
     *  the tests both want to see them. */
    QVector<Text::FrameBox> frameBoxesFor(const QString &storyId) const;
    /** The layout options this publication lays text out with: its styles,
     *  its baseline grid and a hyphenator per language in use. */
    Text::LayoutOptions layoutOptions(const QString &storyId) const;

    /** Anchor @a objectId into @a storyId at @a at. */
    bool anchorObject(const QString &objectId, const QString &storyId, const Text::Caret &at,
                      AnchorPosition position = AnchorPosition::Inline);
    void unanchorObject(const QString &objectId);
    /** Put every anchored object where the flow says it goes. Called after a
     *  story changes; returns how many objects moved. */
    int placeAnchoredObjects(const QString &storyId);

    /** Every font family the publication's text asks for, for the
     *  substitution report on open and for Collect for Output. */
    QStringList fontsUsed() const;
    /** Replace every use of @a from with @a to, in stories and in object
     *  defaults — the Fonts panel's swap-all-instances, and what font
     *  substitution on open applies. Returns how many runs changed. */
    int replaceFont(const QString &from, const QString &to);

    /** Add @a object to the current page and return its id, assigning one if
     *  it has none. */
    QString addObject(PageObject object);
    void removeObject(const QString &id);
    void updateObject(const PageObject &object);
    /** Move @a id to position @a to in the current page's z-order. */
    void reorderObject(const QString &id, int to);

    /** Run a composite operation as **one** change.
     *
     *  Between `beginBulk()` and `endBulk()` the change signals are held
     *  back, and `endBulk()` emits one of each. That is not an optimisation of
     *  the model — it is an optimisation of everything watching it. AutoFlow
     *  over a hundred-page manuscript adds a hundred pages; a Pages panel
     *  that rebuilt its thumbnail strip after each one would redraw ten
     *  thousand thumbnails to show a hundred. Nested calls are counted.
     *
     *  The layout cache is still dropped on every change inside the bulk, so
     *  an operation that reads the flow part way through reads a current one. */
    void beginBulk();
    void endBulk();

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
    /** The canvas moved between a page and a master, or between masters. */
    void editingMasterChanged(const QString &masterId);
    /** Layers were added, removed, reordered or changed on the current page. */
    void layersChanged();
    /** A guide was added, moved or removed. */
    void guidesChanged();
    /** A story's text or its frame chain changed: the Character, Paragraph
     *  and Text Styles panels, the Fonts panel and the overflow indicator all
     *  follow this. */
    void storiesChanged();

private:
    void touch();
    /** The page or master the editing operations act on. Exactly one of the
     *  two is non-null. */
    Page *editablePage();
    Master *editableMaster();
    /** Give @a page a layer if it has none, so "the current layer" is always a
     *  real layer. */
    void ensureLayers(Page &page);
    /** Give every text object that has words in `PageObject::text` but no
     *  story one of its own — the migration a file written before `P3` needs.
     *  Also drops stories nothing refers to and frames that name a story that
     *  is not there, so a hand-edited or truncated file still opens. Defined
     *  in TextFlow.cpp with the rest of the text model. */
    void adoptLooseText();
    /** Take an AutoFlow frame back out of the chain, and its page with it when
     *  the frame was all that was on it. Shared by AutoFlow — which overshoots
     *  on purpose and trims — and by the auto-flowing frames, which shrink. */
    bool dropAutoFrame(const QString &storyId, const QString &frameId);
    /** Every text object in the publication, pages and masters together, for
     *  the operations that are about frames rather than about one page. */
    QVector<PageObject *> allTextObjects();
    QVector<const PageObject *> allTextObjects() const;

    QString m_name = QStringLiteral("Untitled Publication");
    Units::Unit m_unit = Units::Unit::Millimetres;
    double m_scale = 1.0;
    PageSetup m_setup;
    QVector<Page> m_pages;
    QVector<Master> m_masters;
    QHash<QString, QString> m_assets;

    // --- text -------------------------------------------------------------
    /** The stories, by id, and the order they were made in — so that a saved
     *  file lists them the same way twice and a diff of two saves shows only
     *  what changed. */
    QHash<QString, Text::Story> m_stories;
    QStringList m_storyOrder;
    Text::StyleSheet m_textStyles;
    /** The laid-out stories, dropped whole whenever the publication changes.
     *  A cache and nothing else: everything in it is derivable from the
     *  document, which is what lets undo work by snapshotting `toJson()`.
     *
     *  Held behind a shared pointer because `layoutFor()` hands out a
     *  reference to what is in it, and a later `insert()` can rehash a QHash
     *  and move its values. Laying one story out while a reference to
     *  another's result is alive is not a contrived case — the renderer does
     *  it on every page with two stories on it. */
    mutable QHash<QString, std::shared_ptr<const Text::Result>> m_layouts;
    /** One hyphenator per language the publication's text uses, loaded the
     *  first time that language is laid out. */
    mutable QHash<QString, Text::Hyphenator> m_hyphenators;
    int m_current = 0;
    QString m_editingMaster;
    QString m_currentLayer;
    bool m_editAllLayers = true;
    bool m_guidesLocked = false;
    QString m_filePath;
    bool m_modified = false;
    /** How deep in beginBulk() we are, and what happened while we were. */
    int m_bulk = 0;
    bool m_bulkChanged = false;
};

} // namespace Doc
