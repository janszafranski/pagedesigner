#pragma once

#include "Curve.h"
#include "Effects.h"
#include "Imposition.h"
#include "MeshWarp.h"
#include "ObjectStyle.h"
#include "SmartShape.h"
#include "Units.h"
#include "../colour/Cms.h"
#include "../colour/Fill.h"
#include "../colour/Palette.h"
#include "../colour/Pipeline.h"
#include "../colour/Scheme.h"
#include "../content/Calendar.h"
#include "../content/Chart.h"
#include "../content/Connector.h"
#include "../content/Form.h"
#include "../content/Merge.h"
#include "../content/Table.h"
#include "../content/Toc.h"
#include "../pic/ImageStore.h"
#include "../pic/QrCode.h"
#include "../text/PathText.h"
#include "../text/Story.h"
#include "../text/TextLayout.h"
#include "../text/TextStyles.h"

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPainterPath>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QTransform>
#include <QVector>

#include <memory>
#include <optional>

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
    /** A Smart Shape: a shape that is still a shape, with its parameters in
     *  `shapeId` and `shapeParameters` (`P4`, parity B). */
    SmartShape,
    /** Nodes and segments — what the Pencil, the Pen and Convert to Curves
     *  make (`P4`, parity I). */
    Curves,
    /** A QR code: a grid of modules generated from what it says, not a
     *  picture of one (`P5`, parity G; `X9` p. 91). */
    QrCode,
    /** A table, with the spreadsheet in it (`P7`, parity F; `X9` p. 68). Its
     *  grid is in `table`. */
    Table,
    /** A chart, which is a live view of table data or of its own
     *  (`X9` p. 70). */
    Chart,
    /** A calendar. Table-based — `X9` p. 74 — so its grid is in `table` too
     *  and §9.13's cell controls work on it; what makes it a calendar is
     *  `calendar` and the day map beside it. */
    Calendar,
    /** A connector: a line that joins two objects and keeps joining them when
     *  they move (`X5` p. 232). */
    Connector,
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
    Ink::Colour colour = Ink::Colour::defaultInk();
    Qt::Alignment align = Qt::AlignLeft;
    double inset = 2.0; // points of air between the frame edge and the text
    int columns = 1;
    double columnGap = 12.0;
    /** Where the text sits in a column it does not fill (§9.11 control 6). */
    Text::VerticalAlign verticalAlign = Text::VerticalAlign::Top;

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
    /** The Curve slider, −100…100, for `PathKind::Arc` (JAN-1081). */
    int curve = 0;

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

/** Where a picture or icon from an online library came from, and on what
 *  terms (JAN-1097): Assets ▸ Online writes one on everything it inserts, and
 *  Insert ▸ Credits… and Preflight read it back. Empty on everything else. */
struct Credit
{
    /** The library it was found in — "Openverse" or "Iconify". */
    QString source;
    /** The page that shows the work, which is what a credit links to. */
    QString url;
    QString title;
    QString creator;
    QString creatorUrl;
    /** As people write it: "CC BY 2.0", "CC0 1.0", "Apache 2.0". */
    QString licence;
    QString licenceUrl;
    /** The line to print, ready made — Openverse writes its own. */
    QString attribution;

    bool isEmpty() const { return source.isEmpty() && url.isEmpty() && licence.isEmpty(); }
    /** True for the Creative Commons licences with BY in them, whose terms
     *  are that the work is credited where it is used. CC0, the Public Domain
     *  Mark and the MIT and Apache icon sets do not ask for that on a page. */
    bool requiresAttribution() const;
    QJsonObject toJson() const;
    static Credit fromJson(const QJsonObject &o);
};

struct PageObject
{
    QString id;
    QString name;
    ObjectType type = ObjectType::Rectangle;
    QRectF box;             // points, page coordinates
    double rotation = 0.0;  // degrees clockwise about the box centre
    /** Shear, in degrees, about the box centre — the Rotate tool's second
     *  gesture and the Transform panel's Shear X and Shear Y (`X5` p. 76). */
    double shearX = 0.0;
    double shearY = 0.0;
    /** Where the centre of rotation has been dragged to (JAN-1103), as an
     *  offset from the box centre in the object's own unturned frame — so it
     *  rides with the object when it is moved, turned or flipped. Unset is the
     *  box centre. pivotOnPage() is the same point on the page. */
    std::optional<QPointF> pivot;
    QPointF pivotOnPage() const;
    /** Mirrored left to right, or top to bottom. A flip is not a rotation and
     *  not a negative size: it is its own property, so that flipping twice
     *  gives back exactly what there was. */
    bool flipH = false;
    bool flipV = false;
    double opacity = 1.0;
    /** Arrange ▸ Lock Object: nothing about the object can be changed. */
    bool locked = false;
    /** Arrange ▸ Lock Position (JAN-1085): the object stays where it is and
     *  the size and angle it is, but can still be retyped, recoloured and
     *  given effects. */
    bool positionLocked = false;
    /** Whether the object may not be moved, resized, rotated, sheared or
     *  flipped — either lock does that. */
    bool fixedInPlace() const { return locked || positionLocked; }
    bool hidden = false;
    /** Which layer of its page the object is on. Empty means the bottom layer
     *  — which is what every object in a file written before layers existed
     *  is on. */
    QString layerId;
    /** Objects stuck to a guide move with it (`X5` p. 55's sticky guides). */
    QStringList stuckTo;

    // --- how the object looks (parity H, `P6`) ----------------------------
    /** The fill: a solid colour, a gradient with its own on-canvas path, or a
     *  bitmap. `Ink::FillType::None` is no fill, which is not the same as
     *  white. */
    Ink::Fill fill;
    /** The line: its own fill (so an outline can take a gradient, as X9's
     *  can), its width, its dash, its cap and join, and its two endings. */
    Ink::Stroke line;
    /** Gradient and bitmap transparency, and the blend mode. The uniform case
     *  is `opacity` above; the two multiply, so a 50% transparent object with
     *  a fade across it fades from 50% to clear. Two controls because the
     *  specification has two — §9.2's Opacity and §9.27's Transparency — and
     *  neither can be expressed by the other. */
    Ink::Transparency transparency;
    /** A photo-based border round the object (`X5` p. 196). */
    Ink::Border border;
    /** The non-destructive filter effects: the 2D stack, the 3D surface and
     *  Instant 3D. */
    Effects effects;
    /** The named object style applied, or empty. The *name*, not a copy of
     *  the style: changing the style's definition repaints every object using
     *  it, which is the point of having one (`X5` p. 214). */
    QString objectStyle;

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

    // --- the `P5` pictures (parity G) -------------------------------------
    /** How the picture sits in this frame, what crops it and what has been
     *  done to it. Read for ObjectType::Picture and ObjectType::Pdf; ignored
     *  for everything else. An empty picture frame is a Picture with no
     *  `source`, which is why there is no separate type for one — a frame and
     *  the picture in it are the same object at two moments. */
    Pic::Settings picture;
    /** What a QR code says and how it is drawn, for ObjectType::QrCode. */
    Pic::QrSettings qr;

    // --- the `P7` structured content (parity F) ---------------------------
    /** The grid, for ObjectType::Table **and** ObjectType::Calendar. One
     *  field for both because `X9` p. 74 is explicit that a calendar is a
     *  table and that "the properties of a selected calendar … can be
     *  modified identically": every cell operation, every AutoFormat and the
     *  whole renderer therefore work on one type and do not ask which this
     *  is. */
    Content::Table table;
    /** Which month, which layout, which events — for ObjectType::Calendar. */
    Content::CalendarSettings calendar;
    /** Where each date landed in `table`, so a click on a cell can be turned
     *  back into a date and so a rebuild can carry across what was typed
     *  under one (`Content::CalendarDay::generated`). */
    QVector<Content::CalendarDay> calendarDays;
    /** The chart, for ObjectType::Chart. It holds the id of the table it
     *  reads, or its own grid, and never a copy of a table's figures. */
    Content::Chart chart;
    /** Which objects this connector joins, for ObjectType::Connector. Its
     *  `box` is derived from the route and is not where its ends are. */
    Content::Connector connector;
    /** The route's corner points, in the object's own coordinates with the
     *  box's top left at the origin. Derived — `Publication::syncConnectors()`
     *  works it out from the two shapes — and stored only so that the outline,
     *  the hit test and the renderer can read it the way they read every other
     *  object's geometry, without the publication in hand. */
    QVector<QPointF> connectorRoute;
    /** The points a connector may attach to on **this** object (§9.31). Empty
     *  means the four defaults, which is what every object has without anyone
     *  adding one. */
    QVector<Content::ConnectionPoint> connectionPoints;

    /** The PDF form field this object is, or an unset one (`X5` ch. 10, and
     *  parity J's "PDF forms"). A field is a property of an object rather
     *  than a kind of object: a form's text box is a text frame with a fill,
     *  a line and a text style like any other, and the field is what the PDF
     *  writer puts an annotation over. */
    Content::FormField form;

    /** Where this object links to, for a PDF link annotation and for the
     *  hyperlinked contents list `Content::TocSettings::hyperlinks` asks for.
     *  One string, six readings — see `Doc::linkKind()` in Hyperlink.h. A `#`
     *  and a page number — "#4" — is a link within the publication, as it has
     *  been since `P1`; anything with no prefix is a URL, as it also has
     *  been. */
    QString link;
    /** §9.32's Tooltip: what the PDF viewer shows over the link. Written as
     *  the annotation's `/Contents`, which is the key viewers read for it. */
    QString linkTooltip;
    /** §9.32's Open In, for the kinds where the format has somewhere to put
     *  it — a File link becomes a `/Launch` action, which is the one PDF
     *  action with a `/NewWindow` entry. */
    bool linkNewWindow = false;

    /** Alternative text (JAN-1087): what a screen reader says in place of a
     *  picture or graphic, written into a tagged PDF as the figure's `/Alt`.
     *  `decorative` says the object carries no meaning — a rule, a flourish —
     *  so a tagged PDF marks it as an artifact and Preflight does not ask for
     *  words it should not have. */
    QString altText;
    bool decorative = false;
    /** Where an online picture or icon came from and its licence (JAN-1097). */
    Credit credit;
    /** True for the objects a reader would need described: pictures, placed
     *  PDFs, QR codes and charts. Shapes and curves count only once someone
     *  has given them alt text, because most are decoration. */
    bool wantsAltText() const;

    /** What generated this object's text, for a text frame that holds a
     *  contents list or an index rather than something a person typed. The
     *  settings beside it are what Update rebuilds from (`X5` p. 165's "run
     *  the Wizard again to update the information"). */
    enum class Generated {
        None,
        Contents,
        Index,
    };
    Generated generated = Generated::None;
    Content::TocSettings toc;
    Content::IndexSettings index;

    /** The calendar's table and day map together, which is the form
     *  `Content::build()` and `Content::rebuild()` speak in. */
    Content::BuiltCalendar builtCalendar() const;
    void setBuiltCalendar(const Content::BuiltCalendar &built);
    /** True for the two types whose contents are a `Content::Table`. */
    bool hasTable() const { return type == ObjectType::Table || type == ObjectType::Calendar; }

    /** Every colour this object holds: its fill's key colours, its line's,
     *  its effects', its text style's and a QR code's two. What the
     *  publication palette collects (`X9` p. 95) and what Replace Colour
     *  walks. */
    QVector<Ink::Colour> colours() const;
    /** Swap every use of @a from for @a to in this object. Returns how many
     *  uses changed. */
    int replaceColour(const Ink::Colour &from, const Ink::Colour &to);

    /** True for a picture frame with nothing in it — what §9.16's bar shows
     *  and what the preflight check flags. */
    bool isEmptyPictureFrame() const
    {
        return type == ObjectType::Picture && source.isEmpty();
    }
    /** Where this picture's pixels land inside its box, given the picture's
     *  natural size in points. @a natural comes from the image store, which
     *  is why it is passed in rather than read: an object must not have to
     *  decode a file to know where its own box is. */
    QRectF contentRect(const QSizeF &natural) const;

    // --- the `P4` geometry (parity B and I) -------------------------------
    /** The nodes, for ObjectType::Curves. In the object's own coordinates
     *  with the box's top left at the origin, so the box is the curve's
     *  bounding box and moving the object moves nothing but the box. */
    Curve curve;
    /** Which Smart Shape, for ObjectType::SmartShape, and its parameters —
     *  always 0…1, always in the shape's own order (see SmartShape.h). */
    QString shapeId;
    QVector<double> shapeParameters;
    /** The warp envelope over the object, or an unset mesh for none. */
    Mesh mesh;
    /** The group the object is in, or empty. Groups are listed on the page
     *  (see Group), and a group inside a group is expressed by the inner
     *  group's `parentId` rather than by nesting the objects — which is what
     *  keeps a page's objects one flat list in paint order. */
    QString groupId;
    /** Which cell of its picture grid this frame is (JAN-1083): the column
     *  and row it starts in as x and y, and how many it spans as width and
     *  height. Null for anything that is not a cell. Kept on the frame rather
     *  than as a list of ids in the grid, so that every route that copies
     *  objects and groups — duplicate, paste, a duplicated page, a template —
     *  carries the grid along without knowing it is one. */
    QRect gridCell;
    /** Crop to Shape's outline, in the object's own coordinates. Empty for an
     *  uncropped object. Kept apart from `wrap.outline` on purpose: one is
     *  what you see and the other is where the text goes (parity E). */
    Curve clip;

    /** Scale the geometry the box does not describe — the curve's nodes, the
     *  crop outline and the warp mesh — by the same factors a resize applies
     *  to the box. Without it a resized curve keeps its old nodes inside a new
     *  box, which is a shape that has come away from its handles. */
    void scaleGeometry(double sx, double sy);
    /** The transform the object's own geometry sits under: its rotation, its
     *  shear and its flips, about the box's centre. Everything that has to
     *  agree about where an object is — the bounds, the hit test, the
     *  renderer, the handles — goes through this one function. */
    QTransform transform() const;
    /** The object's outline in its own coordinates, box top left at the
     *  origin: the shape for a shape, the nodes for a curve, the box for
     *  everything else. Includes the mesh warp when one is on. */
    QPainterPath localPath() const;
    /** `localPath()` placed on the page: translated to the box and put under
     *  `transform()`. */
    QPainterPath outline() const;
    /** The box after rotation — what a marquee and a bounding box have to use. */
    QRectF bounds() const;
    /** True when @a point (page coordinates) is inside the object. */
    bool contains(const QPointF &point) const;

    QJsonObject toJson() const;
    static PageObject fromJson(const QJsonObject &o);
};

/** What makes a group a picture grid (JAN-1083, Insert ▸ Picture Grid): the
 *  relative widths of its columns and heights of its rows, the space between
 *  cells and the space round them. The cells are the group's picture frames,
 *  each carrying its own slot in PageObject::gridCell, so a cell is an
 *  ordinary picture frame in every other respect: a picture put into one fills
 *  it and is cropped to it, and its pan and zoom are the frame's own. */
struct PictureGrid
{
    QVector<double> columns;
    QVector<double> rows;
    double gap = 0;    // points between neighbouring cells
    double margin = 0; // points between the outer cells and the grid's edge

    bool isOn() const { return !columns.isEmpty() && !rows.isEmpty(); }
    QJsonObject toJson() const;
    static PictureGrid fromJson(const QJsonObject &o);
};

/** One of Insert ▸ Picture Grid's layouts: a grid's tracks, and the cells
 *  laid over them. A plain rows-by-columns grid is one of these with a cell
 *  in every slot; a collage is one where some cells span several. */
struct PictureGridLayout
{
    QString id;
    QString name;
    QVector<double> columns;
    QVector<double> rows;
    QVector<QRect> cells;
};

/** A plain @a rows by @a columns grid, every track the same size. */
PictureGridLayout uniformPictureGrid(int rows, int columns);
/** The ready-made collages Insert ▸ Picture Grid offers beside the plain
 *  grid. Our own arrangements, named for what they look like. */
const QVector<PictureGridLayout> &pictureGridCollages();
/** Where each of @a cells goes in @a box: the box less @a grid's margin,
 *  shared out between the tracks by their weights with the gap between
 *  them. A cell spanning tracks takes the gaps it spans too. */
QVector<QRectF> pictureGridRects(const QRectF &box, const PictureGrid &grid,
                                 const QVector<QRect> &cells);

/** A group of objects (parity I, "Group / ungroup; enter a group to edit one
 *  member").
 *
 *  A group is a name for a set of objects and not a container of them: the
 *  objects stay in the page's one flat list, in paint order, and each carries
 *  the id of the group it is in. That is what makes "group these four things"
 *  leave the page looking exactly as it did, and what stops a group from
 *  having a z-order of its own that its members could contradict. */
struct Group
{
    QString id;
    QString name;
    /** The group this one is inside, for nested groups. */
    QString parentId;
    /** Whether resizing the group scales its members' line widths and type
     *  (UI spec §9.33). */
    bool scaleLineWidths = true;
    bool scaleText = true;
    /** Resize keeps the group's proportions unless Shift is held — the other
     *  way round from everything else — because the group is artwork whose
     *  words would come away from its background if it were stretched: a
     *  banner (JAN-1154). */
    bool keepProportions = false;
    /** Set when the group is a picture grid (JAN-1083). */
    PictureGrid grid;

    QJsonObject toJson() const;
    static Group fromJson(const QJsonObject &o);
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

    /** How footnotes and endnotes are numbered and set (§14.43). A property of
     *  the publication and not of a story: "numbering restarts per page" is an
     *  answer about the whole document, and a book whose chapters disagreed
     *  about it would be a book nobody could read. */
    Text::NoteOptions notes;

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
    /** The colour the Layers panel marks this layer's objects in. A QColor
     *  and not an Ink::Colour on purpose: it is screen furniture, it is never
     *  ink, and it has no business in a separation. */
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
    QVector<Group> groups;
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
    QVector<Group> groups;
    Section section;
    /** Speaker notes (JAN-1089): what the presenter window shows beside the
     *  page during View ▸ Present. Kept in the file and never drawn — no
     *  renderer reads it, so it cannot reach a PDF, a print or a picture. */
    QString notes;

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

    /** What `resizePublication()` did, for the hint that reports it. */
    struct ResizeResult
    {
        bool ok = false;
        /** The one factor every object was scaled by. */
        double scale = 1.0;
        /** Where the old page's top-left corner landed on the new page. */
        QPointF offset;
        /** Rectangles that reached right across the page — a band, or a
         *  whole background — and background pictures, stretched to reach across
         *  the new one, rather than scaled and centred like the rest. */
        int stretched = 0;
    };
    /** File ▸ Resize Publication (JAN-1082): make every page @a size points,
     *  and refit what is on them, masters included, rather than leaving it
     *  where it was.
     *
     *  Everything is scaled by one factor — the smaller of the two the sizes
     *  call for — and centred, so a change of shape never distorts a thing:
     *  a picture stays in proportion, and a text frame is the same frame at
     *  another size with its type scaled with it, so its words fall on the
     *  same lines. The exception is a rectangle that reached from one
     *  page edge to the other — a band across the page, or a whole
     *  background — which is stretched along that axis to reach the new
     *  page's edges; and a picture that covered the whole page, which is
     *  stretched to cover the new one and keeps its proportions by being
     *  cropped. Guides, margins and the layout grid follow. @a stockId names
     *  the stock size the new one came from, or is empty for a custom size.
     *  One change; the caller wraps it in undo. */
    ResizeResult resizePublication(const QSizeF &size, const QString &stockId = {});

    /** What `translateText()` did, for the dialog that reports it. */
    struct TranslateResult
    {
        int stories = 0;   ///< stories (and their notes) with words changed
        int cells = 0;     ///< table cells
        int altTexts = 0;  ///< objects' alt text
        /** Sentences whose formatting changed inside them, which now take
         *  the formatting most of the sentence had. */
        int mixed = 0;
        /** A text frame whose story overflows now and did not before: the
         *  last frame of its chain, and where it is. */
        struct Overflow
        {
            QString objectId;
            int page = -1;     ///< zero-based, or -1 on a master
            QString masterId;  ///< when on a master
        };
        QVector<Overflow> overflowing;
    };
    /** Text ▸ Translate Publication (JAN-1095): every sentence of every
     *  story and its notes, every table cell typed rather than calculated,
     *  and every alt text, each once — what translateText() will look up. */
    QStringList sentencesToTranslate() const;
    /** Put each of those sentences into another language: @a done maps each
     *  to its translation, and a sentence it lacks is left as it was. Styles
     *  and formatting are kept; translated words are marked @a locale, so
     *  spelling and hyphenation follow them. One change, made on a copy of
     *  the publication by the caller. */
    TranslateResult translateText(const QHash<QString, QString> &done, const QString &locale);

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
    /** Page @a index's speaker notes. Emits `changed()` and nothing about the
     *  structure: the Pages panel has nothing to redraw for a note. */
    void setPageNotes(int index, const QString &notes);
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
    /** Turn a guide the other way — §9.8's Orientation. The position comes
     *  across unchanged, so a horizontal guide 100pt down the page becomes a
     *  vertical one 100pt across it, and the objects that were snapped to it
     *  are let go. False when there is no such guide, when it is that way
     *  already, or when the guides are locked. */
    bool setGuideOrientation(const QString &id, Qt::Orientation orientation);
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
    /** Merge layer @a id into the one below it: mergeLayers() of the two,
     *  into the lower. */
    void mergeLayerDown(const QString &id);
    /** Merge the layers @a ids of the current page into layer @a into, which
     *  is one of them and keeps its name, its id and its place in the stack
     *  (JAN-1108, the Layers panel's Flatten). Every object is kept, where it
     *  is, and in the order it painted in: the objects of a lower layer stay
     *  behind those of a higher one, whatever order the page's object list
     *  had them in.
     *
     *  What was the layer's is made the objects' own, so the page looks as it
     *  did: a layer's opacity multiplies into each object's, and a locked
     *  layer's objects are each locked. The merged layer is shown, unlocked,
     *  at full opacity, and prints if any of the merged layers did. A hidden
     *  layer's objects are therefore shown — there is no per-object way back
     *  to hidden on the page — which is why the panel asks first.
     *
     *  Returns @a into, or an empty string when fewer than two of @a ids are
     *  layers of the page or @a into is not among them. */
    QString mergeLayers(const QStringList &ids, const QString &into);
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

    /** The publication's own designs — the Assets panel's "Add to This
     *  Publication" (`P9`, parity K). A design kept here travels with the
     *  file, which is what distinguishes it from My Designs: one is the
     *  publication's furniture, the other is the machine's. The value is an
     *  `Asset::Design` as JSON; this class knows nothing about what is in it,
     *  which is why it is stored opaquely rather than modelled here. */
    const QHash<QString, QJsonObject> &designs() const { return m_designs; }
    QJsonObject design(const QString &key) const { return m_designs.value(key); }
    void setDesign(const QString &key, const QJsonObject &design);
    void removeDesign(const QString &key);

    /** The publication's own variables — Insert ▸ Variable, and the
     *  publication half of §14.12's User Details (`P9`, parity E). Global
     *  details live in the preferences; these live in the file, because "the
     *  client's name" belongs to the job and not to the machine. */
    const QHash<QString, QString> &variables() const { return m_variables; }
    QString variable(const QString &name) const { return m_variables.value(name); }
    void setVariable(const QString &name, const QString &value);
    void removeVariable(const QString &name);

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

    /** The stories behind the textual objects among @a ids — one entry per
     *  story, not per frame, because two frames of one chain hold one story
     *  and a whole-object format has to apply to it once. Fields are left
     *  out: their text is generated. */
    QStringList storiesOfTextObjects(const QStringList &ids) const;
    /** Apply @a format to the whole of each of @a storyIds — what a character
     *  format means for a selected text object with no caret in it (§9.9,
     *  JAN-644, JAN-1027). Runs the autofit and places the anchored objects,
     *  as every text edit does. Empty stories are skipped. Returns how many
     *  stories changed. The caller owns the undo entry. */
    int applyCharFormatToStories(const QStringList &storyIds, const Text::CharFormat &format);
    /** What a whole story looks like: its first paragraph's formatting over
     *  its runs, which is what the Character panel and the text bars show for
     *  a selected object. Default-constructed for a missing or empty story. */
    Text::ResolvedChar storyCharFormat(const QString &storyId) const;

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
     *  makes it fit, and size an artistic-text object's box to its text.
     *  Returns true when either changed. */
    bool applyAutofit(const QString &storyId);
    /** Size the box of the artistic-text object showing @a storyId to the
     *  text in it — no wrap, no dropped line — keeping the edge its text is
     *  aligned to. Bent by the Curve slider, the box is the bent text's room
     *  about the same middle. Artistic text on any other path, a frame, an
     *  empty story: nothing to do. Returns true when the box changed. */
    bool hugArtisticText(const QString &storyId);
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
    /** True when a click at @a point (page coordinates) lands on @a object.
     *  `PageObject::contains()` for everything but artistic text, which is
     *  hit on its letters and not on its box: artistic text overhangs
     *  its box as it pleases, so the box says nothing about where the letters
     *  are, and a box six times the page took every click on it (JAN-1031).
     *  A line of artistic text no taller than @a lineBoxBelow (page units) is
     *  hit anywhere on its own box instead — the hole in an e, the gap between
     *  two letters — because at that size the letters are too thin to aim at
     *  (JAN-1072). The canvas passes a size on screen; zero is letters only. */
    bool hits(const PageObject &object, const QPointF &point, double lineBoxBelow = 0) const;
    /** True when @a storyId has more text than its frames hold. */
    bool storyOverflows(const QString &storyId) const;
    /** @a object's story set along its path (`X5` p. 114), character by
     *  character. Here rather than in the renderer because it is a
     *  measurement of the document and not a drawing of it: the canvas, the
     *  thumbnail and Convert to Curves all have to agree about where the
     *  letters sit, and only one of them is a painter. Empty for an object
     *  with no path or no words. */
    Text::PathLayout pathTextLayout(const PageObject &object) const;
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

    // --- objects: order, alignment, groups and transforms (parity I) ------
    // The implementation of this section is in Arrange.cpp. It is the same
    // class; Publication.cpp is long enough already.

    /** Which end of the z-order, for the four Arrange menu commands. */
    enum class Order {
        Front,
        Forward,
        Backward,
        Back,
    };
    /** Reorder @a ids, keeping their order relative to one another — which is
     *  what makes "bring these three to the front" leave the three looking as
     *  they did. Returns true when anything moved. */
    bool reorderObjects(const QStringList &ids, Order order);

    /** The edge or centre an alignment lines up. */
    enum class AlignEdge {
        Left,
        HorizontalCentre,
        Right,
        Top,
        VerticalCentre,
        Bottom,
    };
    /** What the alignment is measured against (UI spec §9.3's Relative To). */
    enum class AlignTo {
        Selection,
        Page,
        Spread,
        Margins,
        FirstObject,
        LastObject,
    };
    /** Align @a ids. Returns how many objects moved. */
    int alignObjects(const QStringList &ids, AlignEdge edge, AlignTo relativeTo);
    /** What a distribution makes equal: the gaps between the objects, or the
     *  distance between one of their edges or their centres. Space Evenly
     *  Across is `Gaps`; the Align panel's Distribute Horizontally run is the
     *  other three (UI spec §11.3). */
    enum class DistributeBy {
        Gaps,
        LeadingEdges,
        Centres,
        TrailingEdges,
    };
    /** Space @a ids evenly along @a axis. A @a spacing of less than zero
     *  divides the space they already occupy; zero or more sets an explicit
     *  gap between them, which is the Align panel's Spacing field and which
     *  only applies to `Gaps`. Returns how many moved. */
    int distributeObjects(const QStringList &ids, Qt::Orientation axis, AlignTo relativeTo,
                          double spacing = -1.0, DistributeBy by = DistributeBy::Gaps);
    /** Arrange ▸ Tidy Up (JAN-1084): read @a units — each a list of objects
     *  that move as one, a group or a single object — as a row, a column or a
     *  grid, and snap them to it. Units whose centres lie within half the
     *  median height of each other share a row; one row is a row, one per row
     *  is a column, anything else is a grid in reading order. Columns are as
     *  wide as their widest unit and rows as tall as their tallest, each unit
     *  centred in its cell. The gap across is the average of the gaps now
     *  between neighbours in a row and the gap down the average between rows,
     *  neither below zero, and the whole keeps its centre. A unit with a
     *  locked object is left out. Returns how many units moved. */
    int tidyObjects(const QVector<QStringList> &units);
    /** Move @a ids by @a delta, leaving locked objects alone. Returns how many
     *  moved. The arithmetic of "move this lot" belongs here rather than in
     *  each surface that offers it. */
    int moveObjects(const QStringList &ids, const QPointF &delta);
    /** The rectangle @a relativeTo names, for the current page. */
    QRectF alignmentRect(const QStringList &ids, AlignTo relativeTo) const;
    /** The bounding box of @a ids on the current page. */
    QRectF boundsOf(const QStringList &ids) const;

    /** The groups of the current page or master. */
    const QVector<Group> &groups() const;
    const Group *group(const QString &id) const;
    /** Group @a ids. A member that is already in a group brings its whole
     *  group in, nested, so grouping does not tear an existing group apart.
     *  Returns the new group's id, or empty for fewer than two things. */
    QString groupObjects(const QStringList &ids);
    /** Dissolve @a groupId, putting its members back where they were — into
     *  its own parent group when it had one. Returns the ids freed. */
    QStringList ungroup(const QString &groupId);
    /** Every object in @a groupId, including the members of groups inside it,
     *  in the page's paint order. */
    QStringList objectsInGroup(const QString &groupId) const;
    /** The outermost group @a objectId is in, or empty. This is what a click
     *  selects: clicking one member of a group selects the group. */
    QString outermostGroup(const QString &objectId) const;
    /** The group @a objectId is in that sits directly inside @a within, or
     *  empty — how Enter Group descends one level at a time. */
    QString groupWithin(const QString &objectId, const QString &within) const;
    void setGroupProperties(const QString &groupId, bool scaleLineWidths, bool scaleText);
    /** What the Layers panel calls @a groupId. */
    void setGroupName(const QString &groupId, const QString &name);
    void setGroupKeepsProportions(const QString &groupId, bool keep);
    /** Put @a group on the page or master being edited, keeping its id — what
     *  pasting a grouped selection needs, and the only way a group arrives
     *  other than by grouping objects. */
    void addGroup(const Group &group);

    // --- picture grids (JAN-1083) ------------------------------------------
    // The implementation is in PictureGrid.cpp.
    /** Insert ▸ Picture Grid: one empty picture frame per cell of @a layout,
     *  laid out in @a box with @a gap between them and @a margin round them,
     *  grouped as a grid. Returns the group's id. */
    QString insertPictureGrid(const QRectF &box, const PictureGridLayout &layout, double gap,
                              double margin);
    /** The grid @a groupId is, or null when it is not one. */
    const PictureGrid *pictureGrid(const QString &groupId) const;
    /** Change a grid's spacing and lay its cells out again. The grid keeps
     *  its outer edge, wherever it has been moved or resized to; the cells
     *  are what give way. False when @a groupId is not a grid. */
    bool setPictureGridSpacing(const QString &groupId, double gap, double margin);
    /** Put @a paths into the empty cells of grid @a groupId in reading order,
     *  linked, each filling and cropped to its cell. With @a firstCell the
     *  first picture goes into that cell whether it is empty or not, and the
     *  rest into the empty ones after it and then before it. Returns how many
     *  were placed; @a unplaced gets the rest. */
    int fillPictureGrid(const QString &groupId, const QStringList &paths,
                        const QString &firstCell = {}, QStringList *unplaced = nullptr);

    void setObjectsLocked(const QStringList &ids, bool locked);
    /** Arrange ▸ Lock Position: fix @a ids where they are, keeping them
     *  editable (JAN-1085). */
    void setObjectsPositionLocked(const QStringList &ids, bool locked);
    /** Format ▸ Alt Text… (JAN-1087): what a screen reader says for @a ids,
     *  or that they are decorative and say nothing. Returns how many changed. */
    int setAltText(const QStringList &ids, const QString &text, bool decorative);
    /** Unlock every locked object on the current page — both locks. Returns
     *  how many. */
    int unlockAll();

    /** Rotate @a ids by @a degrees about @a centre, or about the selection's
     *  own centre when @a centre is null — so rotating several objects turns
     *  them as one thing rather than each on the spot. */
    int rotateObjects(const QStringList &ids, double degrees, const QPointF &centre = QPointF(),
                      bool haveCentre = false);
    int shearObjects(const QStringList &ids, double degreesX, double degreesY);
    /** Mirror @a ids about the centre of their bounding box. */
    int flipObjects(const QStringList &ids, Qt::Orientation axis);

    /** Copy @a ids, offset by @a offset. Returns the copies' ids. Groups are
     *  copied as groups. */
    QStringList duplicateObjects(const QStringList &ids, const QPointF &offset);
    /** Replicate (step and repeat), §14.8. */
    struct Replication
    {
        int across = 2;
        int down = 1;
        /** The step from one copy to the next. When `useGap` is set these are
         *  the *gaps* between the copies instead, and the step is the object's
         *  size plus the gap. */
        double offsetX = 0;
        double offsetY = 0;
        bool useGap = false;
        /** Stagger alternate rows by half a step — a brick pattern. */
        bool stagger = false;
    };
    QStringList replicateObjects(const QStringList &ids, const Replication &setup);

    // --- curves ----------------------------------------------------------
    /** Turn @a id into an ObjectType::Curves object with the same outline.
     *  Returns false for something that has no outline to convert — a text
     *  frame's story, for one, which is what convertTextToCurves() is for. */
    bool convertToCurves(const QString &id);
    /** Turn the *words* of text object @a id into one curve: the outline of
     *  the glyphs the flow laid out, as `Text::glyphOutline()` asks the font
     *  for them (UI spec §9.9 control 12, §9.11, `X5` p. 117).
     *
     *  This is a different operation from convertToCurves() and not a special
     *  case of it. Everything else converts the shape it already has; text has
     *  a story rather than an outline, so this is the only conversion that
     *  *makes* one — and it is one way, because the story is what carries the
     *  words and a curve cannot hold them. The story goes when the frame does.
     *
     *  The curve is filled in the colour of the first characters, because a
     *  curve has one fill and the letters are the thing being kept; the
     *  frame's own background fill and border are not, for the same reason.
     *
     *  Refuses, rather than losing or duplicating words, when there is no way
     *  to convert all of them: an object that is not textual, one with nothing
     *  typed in it, one whose text overflows what it shows, and one frame of a
     *  linked chain. @a reason, when given, is filled in with a sentence a bar
     *  or a dialog can show — "it did nothing" is the failure UI spec §9.9's
     *  row is a census of. */
    bool convertTextToCurves(const QString &id, QString *reason = nullptr);
    /** Tools ▸ Convert to ▸ Text Frame and ▸ Artistic Text (JAN-1070): text
     *  object @a id becomes the other kind, holding the same story, with its
     *  lines where they were on the page.
     *
     *  Artistic text → frame grows the box by the frame's inset on every side,
     *  because artistic text's box is exactly its text (hugArtisticText()) and
     *  a frame that took the inset out of that would wrap the longest line.
     *
     *  Frame → artistic is PhotoCraft's Convert to Point Text
     *  (`type_extra_cmds.rs` `to_point`): artistic text does not wrap, so every
     *  place the frame wrapped a paragraph becomes a soft return — replacing
     *  the space it broke at — and text the frame could not show is dropped,
     *  its character count going to @a dropped. One frame of a linked chain is
     *  refused, for convertTextToCurves()'s reason. */
    bool convertTextObject(const QString &id, ObjectType to, QString *reason = nullptr,
                           int *dropped = nullptr);
    /** Make @a ids into one curve of several subpaths, even-odd filled — so
     *  two overlapping discs become a ring. Returns the surviving object's
     *  id. */
    QString combineCurves(const QStringList &ids);
    /** Join @a ids' outlines with @a op. The bottom object's properties are
     *  the ones that survive, as they do in PagePlus. */
    QString joinOutlines(const QStringList &ids, BooleanOp op);
    /** Crop the objects in @a ids to the topmost one's outline, and take the
     *  topmost away. Returns how many were cropped. */
    int cropToShape(const QStringList &ids);
    /** Split a curve's subpaths into separate objects — Arrange ▸ Split.
     *  Returns the ids the split produced, the original's included. */
    QStringList splitCurve(const QString &id);
    /** Give @a id a warp, or take its warp away with an unset mesh. */
    bool setMesh(const QString &id, const Mesh &mesh);

    // --- pictures (parity G) ---------------------------------------------
    // The implementation of this section is in Pictures.cpp. It is the same
    // class; Publication.cpp is long enough already.

    /** Put the picture at @a path into frame @a id, embedded or linked.
     *
     *  This is one operation and not two because "insert a picture" and "drop
     *  a picture into an empty frame" are the same thing in X9, and because
     *  the awkward part — reading the file's size so the frame can be given
     *  the picture's own aspect — has to happen either way. Returns false when
     *  the file cannot be read, and says why in @a error. */
    bool setPictureSource(const QString &id, const QString &path, bool embed,
                          QString *error = nullptr);
    /** A new picture frame holding @a path. @a box of zero size takes the
     *  picture's own size; a box with a size keeps it. Returns the object's
     *  id, or empty when the file cannot be read. */
    QString placePicture(const QRectF &box, const QString &path, bool embed,
                         QString *error = nullptr);
    /** An empty picture frame, optionally in the shape of a Smart Shape —
     *  §9.16's fourteen frame shapes are the shape table's, so a diamond
     *  frame is `shapeId == "diamond"` and nothing else. */
    QString addPictureFrame(const QRectF &box, const QString &shapeId = {});

    /** Take @a id's linked picture into the publication, or write an embedded
     *  one out to @a path and link it. The two halves of parity G's "embed or
     *  link". Both return false when there is nothing to move. */
    bool embedPicture(const QString &id);
    bool extractPicture(const QString &id, const QString &path, QString *error = nullptr);

    /** What a picture in the publication is, for the Images panel, the
     *  embedded/linked report and the preflight check. */
    struct PictureUse
    {
        QString objectId;
        /** The page it is on, or -1 with `masterId` set for a master. */
        int page = -1;
        QString masterId;
        QString source;
        /** The name to show: the file's name, or "Embedded picture". */
        QString name;
        bool embedded = false;
        /** A linked file that is not there. */
        bool missing = false;
        /** A linked file that has changed since it was placed — what
         *  updateChangedPictures() acts on. */
        bool outOfDate = false;
        /** A frame with no picture in it. */
        bool empty = false;
        QSize pixels;
        /** The effective resolution at the size it is placed, or 0 when
         *  unknown. */
        double dpi = 0;
        QRectF box;
    };
    /** Every picture in the publication, pages then masters, in page order. */
    QVector<PictureUse> pictureReport() const;
    /** Re-read every linked picture whose file has changed, and update what
     *  the object remembers about it. Returns how many changed — parity G's
     *  "update". */
    int updateChangedPictures();
    /** Point @a id at a new file, keeping everything else about the picture —
     *  §9.17's Relink. Unlike setPictureSource() this keeps the frame's size
     *  and the pan, zoom, crop and filters, because relinking a moved file is
     *  not replacing the picture. */
    bool relinkPicture(const QString &id, const QString &path, QString *error = nullptr);

    /** AutoFlow Pictures (§9.16): put @a paths into the empty picture frames,
     *  in the publication's order, starting at the current page. Returns how
     *  many were placed; leftover paths are reported in @a unplaced so the
     *  caller can say "four more pictures than frames" rather than losing
     *  them. */
    int autoFlowPictures(const QStringList &paths, QStringList *unplaced = nullptr);

    /** A QR code object (§9.20). @a box of zero size takes a square the size
     *  of §14.17's default. */
    QString addQrCode(const QRectF &box, const Pic::QrSettings &settings);
    /** Change a QR code's content or appearance. Returns false when @a id is
     *  not a QR code, or when the new content does not fit in a symbol — which
     *  is a thing to say rather than to draw. */
    bool setQrSettings(const QString &id, const Pic::QrSettings &settings,
                       QString *error = nullptr);

    // --- structured content (parity F, `P7`) ------------------------------
    // The implementation of this section is in Content.cpp. It is the same
    // class; Publication.cpp is long enough already.

    /** A table on the current page or master. @a box of zero size takes the
     *  table's natural size; a box with a size scales the table into it.
     *  @a formatName names one of `tableFormats()`. Returns the object's id. */
    QString addTable(const QRectF &box, int rows = 4, int columns = 3,
                     const QString &formatName = {});
    /** The table or calendar grid @a id holds, or nullptr. */
    const Content::Table *tableOf(const QString &id) const;
    /** Replace it. The object's box is set from the table's own size, which is
     *  what keeps the handles round a table that has grown a row. Returns
     *  false when @a id is not a table or a calendar. */
    bool setTable(const QString &id, const Content::Table &table);
    /** Type into a cell. Grows the row when the text needs more room, which is
     *  what typing into a table does. */
    bool setCellText(const QString &id, int row, int column, const QString &text);
    /** Put a formula in a cell, or take it away with an empty string. */
    bool setCellFormula(const QString &id, int row, int column, const QString &formula);
    /** Work out every formula in every table in the publication — `F9`.
     *  Returns how many cells came out as an error. */
    int recalculateTables() const;

    /** The AutoFormats available: the presets, then the publication's own
     *  saved ones (§14.4). */
    QVector<Content::TableFormat> tableFormats() const;
    const Content::TableFormat *tableFormat(const QString &name) const;
    /** Save a custom format with the publication — §9.13's Save Format, and
     *  §14.4's "design your own". Returns false for an unnamed one or for a
     *  name a preset already has. */
    bool saveTableFormat(const Content::TableFormat &format);
    bool removeTableFormat(const QString &name);
    /** Apply a format to @a id, by name. Returns false when the name is not a
     *  format or @a id is not a table. */
    bool applyTableFormat(const QString &id, const QString &name);

    /** Convert a text frame's text into a table — `X9` p. 69's Create Table
     *  from Selection. The frame is replaced by the table, in the same place.
     *  Returns the table's id, or empty when @a frameId holds no text. */
    QString convertTextToTable(const QString &frameId, Content::Delimiter delimiter,
                               int columns = 1);
    /** The other way: §9.13's Convert Table to Text. Returns the frame's id. */
    QString convertTableToText(const QString &tableId, Content::Delimiter delimiter);

    /** A chart. With no @a sourceTable it starts as `X9` p. 72's placeholder,
     *  on the sample data the Chart Data panel then edits. */
    QString addChart(const QRectF &box, Content::ChartType type = Content::ChartType::Column,
                     const QString &sourceTable = {});
    const Content::Chart *chartOf(const QString &id) const;
    bool setChart(const QString &id, const Content::Chart &chart);
    /** @a id's series and categories, with its source table resolved —
     *  wherever in the publication that table is. This is the only place that
     *  resolution happens, which is what makes "the chart updates when the
     *  table changes" true by construction rather than by a signal. */
    QVector<Content::Series> chartSeries(const QString &id) const;
    QStringList chartCategories(const QString &id) const;
    /** Every table in the publication, by id and with a name for a menu — what
     *  the Chart Data panel's Source drop-down lists. */
    QVector<QPair<QString, QString>> tableObjects() const;

    /** A calendar, built from @a settings and the publication's events. */
    QString addCalendar(const QRectF &box, const Content::CalendarSettings &settings = {});
    const Content::CalendarSettings *calendarOf(const QString &id) const;
    /** Change a calendar's settings and rebuild its table, carrying across
     *  anything typed into a day that is still in the calendar. */
    bool setCalendarSettings(const QString &id, const Content::CalendarSettings &settings);
    /** Rebuild every calendar in the publication — what changing the events
     *  has to do. Returns how many were rebuilt. */
    int rebuildCalendars();

    /** The publication's events: the colour-coded types and the events in
     *  them (§14.13's Event Manager). Per publication, because §9.15 row 13
     *  says the types are "switchable per publication". */
    const Content::EventStore &events() const { return m_events; }
    void setEvents(const Content::EventStore &events);

    /** A connector joining two objects. Either end may be left free by
     *  passing an empty id and a page position. Returns the object's id. */
    QString addConnector(const Content::Connector &connector);
    const Content::Connector *connectorOf(const QString &id) const;
    /** Change a connector, and bring its box back into step with its route. */
    bool setConnector(const QString &id, const Content::Connector &connector);
    /** Where @a connector's two ends are now, read off the objects it is
     *  attached to. The renderer, the hit test and the box all go through
     *  this one function. */
    bool connectorEnds(const Content::Connector &connector, Content::ConnectorEnd *from,
                       Content::ConnectorEnd *to) const;
    /** @a id's route in page coordinates, or an empty path. */
    QPainterPath connectorPath(const QString &id) const;
    /** Put every connector's box back round its route — called after anything
     *  moves. Returns how many changed. */
    int syncConnectors();
    /** @a id's connection points, with the four defaults when it has none. */
    QVector<Content::ConnectionPoint> connectionPointsOf(const QString &id) const;
    bool setConnectionPoints(const QString &id,
                             const QVector<Content::ConnectionPoint> &points);
    /** The object and point a connector should attach to at @a point on the
     *  page, or false. What dragging a connector end onto a shape needs. */
    bool connectionTargetAt(const QPointF &point, QString *objectId, int *pointIndex,
                            const QString &ignoreId = {}) const;

    /** A contents list, generated into a new text frame — Insert ▸ Table of
     *  Contents (`X5` p. 164). Returns the frame's id. */
    QString insertContents(const QRectF &box, const Content::TocSettings &settings);
    /** An index, from the marks in the publication's text (`X5` p. 165).  */
    QString insertIndex(const QRectF &box, const Content::IndexSettings &settings);
    /** The entries a contents list would hold, in publication order. */
    QVector<Content::TocEntry> collectContents(const Content::TocSettings &settings) const;
    /** The index marks in the publication's text, each with the pages it is
     *  marked on. */
    QVector<Content::IndexEntry> collectIndex() const;
    /** Regenerate every contents list and index in the publication —
     *  update-in-place. Returns how many were rebuilt. */
    int updateGeneratedText();
    /** Mark @a range of @a storyId as an index entry, or clear it with an
     *  empty @a mark. Returns false when the story is not there. */
    bool setIndexMark(const QString &storyId, const Text::Range &range, const QString &mark);

    /** The merge list (§14.24): the data, the records that are in, and where
     *  it came from. */
    const Content::MergeData &mergeData() const { return m_merge; }
    void setMergeData(const Content::MergeData &data);
    /** Every merge field the publication's pages actually use — in text, in a
     *  picture frame's source and in a QR code's content. What the dialog
     *  checks the data against before it merges. */
    QStringList mergeFieldsUsed() const;

    /** What a merge produces. */
    enum class MergeTarget {
        /** One copy of the template pages per record, in one publication —
         *  what Merge to Print prints. */
        Pages,
        /** The template's objects repeated across a sheet, @a across by
         *  @a down, one record per label — Merge to Labels. */
        Labels,
    };
    struct MergeOptions
    {
        MergeTarget target = MergeTarget::Pages;
        int across = 1;
        int down = 1;
        /** The gap between labels, in points. */
        double gapX = 0;
        double gapY = 0;
        /** Only these records, or every selected one when empty. */
        QVector<int> records;
    };
    /** Merge the publication against its own data and return the result as a
     *  **new** publication, leaving this one alone. The caller owns it.
     *
     *  Every `«Field»` in every story, every `merge:Field` picture source and
     *  every merge field in a QR code's content is replaced by the record's
     *  value. Returns nullptr having said why in @a error. */
    Publication *merge(const MergeOptions &options, QString *error = nullptr) const;

    // --- colour (parity H) ------------------------------------------------
    // The implementation of this section is in Colours.cpp. It is the same
    // class; Publication.cpp is long enough already.

    /** The publication palette: its named swatches, the colours collected
     *  from use, and the spot inks the job prints with. */
    const Ink::Palette &palette() const { return m_palette; }
    void setPalette(const Ink::Palette &palette);
    /** Collect every colour the publication uses into the palette — the
     *  Swatches panel's Add Used Colours, and what X9 does automatically
     *  (`X9` p. 95). Returns how many were new. */
    int collectUsedColours();
    /** Every colour in the publication, deduplicated, in the order they are
     *  met walking pages then masters: the objects, the text, and the named
     *  text styles — which hold colour that is in the publication even where
     *  nothing is using them yet, and which is what the Publication Palette
     *  wants. */
    QVector<Ink::Colour> coloursUsed() const;
    /** The colours that are actually **on the page**: the objects, the text,
     *  and the styles the text refers to, but not a style nothing uses. What
     *  the plate list and `P8`'s separations are built from — an unused style
     *  must not put a plate on the press. */
    QVector<Ink::Colour> coloursOnPage() const;
    /** Define or redefine a spot ink. Returns false for an ink with no
     *  name. */
    bool defineInk(const Ink::Spot &ink);
    /** Turn an existing palette swatch into a spot colour (`X9` p. 96). */
    bool makeSpot(const QString &swatchName);

    /** Swap every use of @a from for @a to, through every object on every page
     *  and master, every text run, the palette and the scheme — `X9` p. 96's
     *  Replace Colour. Returns how many uses changed.
     *
     *  This is the operation that cannot be done at all by a pipeline that
     *  stores colours as screen colours: "every use of this exact CMYK value"
     *  is not a question an `#rrggbb` can answer. */
    int replaceColour(const Ink::Colour &from, const Ink::Colour &to);

    /** The publication's colour scheme — five numbered colours, applied
     *  publication-wide (`X9` p. 97). */
    const Ink::Scheme &scheme() const { return m_scheme; }
    /** Apply @a scheme. Every object holding a scheme number is repainted by
     *  this one call, because the object holds the number and not the colour.
     *  Objects themselves are not touched, so this cannot be undone wrongly
     *  and cannot drift. */
    void setScheme(const Ink::Scheme &scheme);
    /** Set one slot of the current scheme. */
    void setSchemeColour(int slot, const Ink::Colour &colour);
    /** Assign scheme numbers to a publication that was not built from a
     *  template, by matching the colours already in use to the scheme's five
     *  (`X9` p. 100's "how can you extend the current colour scheme to the new
     *  objects"). The @a scheme's colours are matched to the publication's
     *  most-used colours, nearest first. Returns how many uses were turned
     *  into scheme references. */
    int applySchemeToExistingColours(const Ink::Scheme &scheme);

    /** Colour management: the profiles, the intent and the primary colour
     *  mode. */
    const Ink::CmsSettings &colourManagement() const { return m_cmsSettings; }
    void setColourManagement(const Ink::CmsSettings &settings);
    /** The engine the settings describe, built once and cached. */
    const Ink::Cms &cms() const;
    /** Everything a colour needs to be understood: this publication's
     *  palette, its scheme and its colour management. Every call that draws or
     *  separates a colour takes one of these. */
    Ink::Context inkContext() const;

    /** The plates this publication prints on: the process plates it actually
     *  uses, then one per spot ink. What a separated print run and `P8`'s
     *  preflight read. */
    QStringList plates() const;

    // --- hyperlinks (parity I, UI spec §9.32) -----------------------------
    // Implemented in Hyperlink.cpp with the encoding of a target, because
    // Publication.cpp is long enough already. It is the same class.

    /** Where an object is, for the two operations that are about the whole
     *  publication rather than about the page being edited. */
    struct ObjectSite
    {
        QString objectId;
        QString name;
        /** The page index, or -1 for an object on a master. */
        int page = -1;
        /** The master's id, for an object on one. */
        QString masterId;
        /** The right-hand component of a dual master. */
        bool masterRight = false;
        /** Where it is, in words: "Page 4", "Master A", "Master A (right)". */
        QString where;
    };
    struct LinkSite : ObjectSite
    {
        QString link;
        QString tooltip;
        bool newWindow = false;
    };

    /** Every hyperlink in the publication, the pages in order and then the
     *  masters — what the Hyperlink Manager lists (parity I). */
    QVector<LinkSite> hyperlinks() const;
    /** The objects a §9.32 Anchor target may name: every **named** object,
     *  anywhere in the publication. An object has a name when a person has
     *  given it one, which is exactly the set worth offering as a target. */
    QVector<ObjectSite> anchorTargets() const;
    /** Give @a id the link @a link, with §9.32's tooltip and Open In. An
     *  empty @a link takes the link away. Searches the whole publication
     *  rather than the page being edited, so the Hyperlink Manager can edit a
     *  link on a page the window is not on. False when @a id is not there, or
     *  when nothing changed. */
    bool setHyperlink(const QString &id, const QString &link, const QString &tooltip = QString(),
                      bool newWindow = false);
    bool removeHyperlink(const QString &id) { return setHyperlink(id, QString()); }
    /** The one-based page a `@objectId` anchor resolves to, or 0 for an
     *  anchor whose object has gone. An object on a master resolves to the
     *  first page that master is on: a master is not somewhere a reader can
     *  be sent. */
    int pageForAnchor(const QString &objectId) const;

    // --- object styles (parity H) -----------------------------------------
    const QVector<ObjectStyle> &objectStyles() const { return m_objectStyles; }
    const ObjectStyle *objectStyle(const QString &name) const;
    /** Define or redefine a style. Redefining one **repaints every object
     *  using it**, which is the whole reason an object stores a name. Returns
     *  false for a style with no name. */
    bool setObjectStyle(const ObjectStyle &style);
    bool removeObjectStyle(const QString &name);
    /** Apply the style called @a name to @a ids. Returns how many objects
     *  changed. */
    int applyObjectStyle(const QStringList &ids, const QString &name);
    /** Save @a objectId's appearance as a style called @a name — the Styles
     *  panel's Save Current as Style. */
    bool saveObjectStyle(const QString &name, const QString &objectId,
                         const QString &category = {});
    /** Take the style off @a ids, leaving their appearance as it is — the
     *  panel's Clear Style, and `X5` p. 215's Unlink. */
    int clearObjectStyle(const QStringList &ids);
    /** Re-read every object that uses @a name. Called by setObjectStyle();
     *  public because the Styles panel's Update Style is the same operation.
     *  Returns how many objects changed. */
    int refreshObjectStyle(const QString &name);

    // --- appearance, as operations on the selection ------------------------
    /** Give @a ids this fill, line, transparency, border or effect stack.
     *  Each returns how many objects changed. They are here rather than in
     *  each surface that offers them because the Colour panel, the Swatches
     *  panel, the Fill tool, the Format menu and the Styles panel all do the
     *  same thing, and one of them doing it differently would be a bug nobody
     *  would find. */
    int setObjectFill(const QStringList &ids, const Ink::Fill &fill);
    int setObjectStroke(const QStringList &ids, const Ink::Stroke &stroke);
    int setObjectTransparency(const QStringList &ids, const Ink::Transparency &transparency);
    int setObjectBorder(const QStringList &ids, const Ink::Border &border);
    int setObjectEffects(const QStringList &ids, const Effects &effects);
    /** Set the fill colour, keeping the fill's type — so applying a swatch to
     *  an object with a gradient changes its start colour rather than
     *  flattening it. */
    int setObjectFillColour(const QStringList &ids, const Ink::Colour &colour);
    int setObjectLineColour(const QStringList &ids, const Ink::Colour &colour);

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
    /** Which File ▸ Version History this publication's saves belong to
     *  (JAN-1096). Written into the `.pagc` and read back, so the history
     *  follows the file through a rename or a move; empty until the first
     *  save gives it one. Like the file path it is not part of the document:
     *  `toJson()` leaves it out, so a copy made through the JSON — Resize's,
     *  Translate's, a restored version — starts a history of its own. */
    QString historyId() const { return m_historyId; }
    void setHistoryId(const QString &id) { m_historyId = id; }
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
    /** The shared body of coloursUsed() and coloursOnPage(). */
    QVector<Ink::Colour> colourSweep(bool includeUnusedStyles) const;
    /** The groups of the page or master being edited, to change. */
    QVector<Group> &mutableGroups();
    /** Drop groups nothing is in, free objects that name a group which is not
     *  there, and break a parent cycle — so a hand-edited or truncated file
     *  opens with a group structure that makes sense. Defined in Arrange.cpp
     *  with the rest of the object operations. */
    static void pruneGroups(QVector<Group> &groups, QVector<PageObject> &objects);

    QString m_name = QStringLiteral("Untitled Publication");
    Units::Unit m_unit = Units::Unit::Millimetres;
    double m_scale = 1.0;
    PageSetup m_setup;
    QVector<Page> m_pages;
    QVector<Master> m_masters;
    QHash<QString, QString> m_assets;
    QHash<QString, QJsonObject> m_designs;
    QHash<QString, QString> m_variables;

    // --- colour (parity H) ------------------------------------------------
    // --- structured content (parity F) ------------------------------------
    /** The events a calendar in this publication can show, and the types they
     *  are in. */
    Content::EventStore m_events = Content::EventStore::defaults();
    /** The AutoFormats the user has saved into this publication, over and
     *  above the presets. */
    QVector<Content::TableFormat> m_tableFormats;
    /** The merge list, saved with the publication so that reopening it does
     *  not mean finding the spreadsheet again. */
    Content::MergeData m_merge;

    Ink::Palette m_palette = Ink::Palette::publicationPalette();
    Ink::Scheme m_scheme;
    QVector<ObjectStyle> m_objectStyles;
    Ink::CmsSettings m_cmsSettings;
    /** The engine, built from `m_cmsSettings` the first time a colour is
     *  drawn and thrown away whenever the settings change. A cache, like the
     *  text layouts: everything in it is derivable from the document, so undo
     *  by snapshot still works. Behind a shared pointer because `cms()` hands
     *  out a reference and a const method has to be able to build it. */
    mutable std::shared_ptr<Ink::Cms> m_cms;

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
    QString m_historyId;
    bool m_modified = false;
    /** How deep in beginBulk() we are, and what happened while we were. */
    int m_bulk = 0;
    bool m_bulkChanged = false;
};

/** @a o's picture, decoded, cut out, filtered and straightened, at no more
 *  than @a hint pixels. Resolves `asset:` sources against @a publication's
 *  embedded pictures, which is the only reason this is not a member of
 *  `Pic::Store`: the store knows about pictures and nothing about
 *  publications, and it stays that way. */
QImage pictureImage(const Publication *publication, const PageObject &o,
                    const QSize &hint = QSize());
/** The same picture before anything was done to it, and what is known about
 *  it — what the Cutout and Photo Filters dialogs work on, and where a
 *  frame's natural size comes from. */
Pic::Bits pictureBits(const Publication *publication, const PageObject &o,
                      const QSize &hint = QSize());
/** @a o's picture's natural size in points, or an empty size when there is
 *  none. Probed rather than decoded where it can be: a report over a
 *  hundred-page publication must not decode a hundred photographs. */
QSizeF pictureNaturalSize(const Publication *publication, const PageObject &o);

} // namespace Doc
