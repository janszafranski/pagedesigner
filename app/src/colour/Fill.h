#pragma once

#include "Colour.h"

#include <QJsonObject>
#include <QPointF>
#include <QString>
#include <QVector>

// Fills, transparency and lines — UI spec §9.26, §9.27 and §11.3, and `X9`
// pp. 100-108.
//
// Three things share one vocabulary here, and that is the point rather than an
// economy:
//
//   - a **fill** is a colour, a gradient of colours or a bitmap;
//   - a **transparency** is the same shapes applied to opacity — "fills that
//     use disappearing ink instead of colour" (`X9` p. 106);
//   - a **line** has a fill of its own, because X9 lets a gradient run along
//     an outline just as it lets one across a shape.
//
// So the gradient types, the fill path and its handles are defined once and
// used by all three. A transparency that had its own private idea of what
// "radial" meant would be a second geometry to keep in step with the first.
namespace Ink {

/** The eleven fill types of §9.26's drop-down, in its order. */
enum class FillType {
    None,
    Solid,
    Linear,
    Radial,
    Conical,
    Ellipse,
    Square,
    /** Three and four key colours at the corners of the object rather than
     *  along a path — PagePlus's three- and four-colour fills. */
    ThreeColour,
    FourColour,
    /** A cloud rather than a ramp: the key colours scattered through a
     *  smoothly varying field. */
    Plasma,
    Bitmap,
};

QString fillTypeToken(FillType type);
FillType fillTypeFromToken(const QString &token, bool *ok = nullptr);
QString fillTypeName(FillType type);
/** True for everything that grades between key colours — so not None, not
 *  Solid and not Bitmap. */
bool isGradient(FillType type);
/** How many handles the fill path has for this type:
 *
 *  | Type | Handles |
 *  | --- | --- |
 *  | Linear, Conical, Plasma | 2 — where the gradient starts and ends |
 *  | Radial | 2 — the centre and the edge |
 *  | Ellipse, Square, Bitmap | 3 — the centre and both axes |
 *  | Three Colour | 3 — one per key colour |
 *  | Four Colour | 4 — one per key colour |
 *  | None, Solid | 0 |
 */
int handleCount(FillType type);
/** How many key colours this type takes: 1 for Solid, 2 or more for a ramp,
 *  exactly 3 or 4 for the corner fills, 0 for None and Bitmap. */
int keyColourCount(FillType type);

/** How a bitmap fill repeats outside its own rectangle. */
enum class Repeat {
    None,
    Tile,
    Mirror,
    /** The edge pixels stretched out — what a photographic background wants
     *  rather than a visible seam. */
    Pad,
};

QString repeatToken(Repeat repeat);
Repeat repeatFromToken(const QString &token);

/** How a transparency composites with what is under it — the Transparency
 *  panel's Blend Mode. The eleven are Qt's own composition modes, which is
 *  what makes them exact rather than approximated. */
enum class BlendMode {
    Normal,
    Multiply,
    Screen,
    Overlay,
    Darken,
    Lighten,
    Difference,
    Hue,
    Saturation,
    Colour,
    Luminosity,
};

QString blendModeToken(BlendMode mode);
BlendMode blendModeFromToken(const QString &token);
QString blendModeName(BlendMode mode);

/** One key colour of a gradient, at a position along the fill path. */
struct Stop
{
    /** 0…1 along the path. Ignored by the three- and four-colour fills, where
     *  the stop's position is its handle. */
    double at = 0;
    Colour colour;

    QJsonObject toJson() const;
    static Stop fromJson(const QJsonObject &o);
    bool operator==(const Stop &o) const;
};

/** One stop of a gradient transparency: the same thing with opacity in place
 *  of colour. */
struct OpacityStop
{
    double at = 0;
    /** 0 is clear, 1 is opaque. */
    double opacity = 1.0;

    QJsonObject toJson() const;
    static OpacityStop fromJson(const QJsonObject &o);
    bool operator==(const OpacityStop &o) const;
};

/** An object's fill.
 *
 *  The fill path is in the object's **own unit box** — 0…1 across the box and
 *  0…1 down it — and not in points. That is what makes a gradient survive a
 *  resize, a rotation and a flip without arithmetic of its own: the box moves,
 *  the fill goes with it. A path handle may sit outside 0…1, which is how a
 *  gradient that starts off the object is expressed. */
struct Fill
{
    FillType type = FillType::None;
    /** The key colours, in path order. A Solid fill has exactly one. */
    QVector<Stop> stops;
    /** The handles, `handleCount(type)` of them, in the object's unit box.
     *  Empty means "the default path for this type", which is what a fill
     *  applied from a swatch has until someone drags a handle (§9.26's Reset
     *  Fill Path puts it back to empty). */
    QVector<QPointF> path;

    // --- bitmap fills ------------------------------------------------------
    /** The bitmap: a key in the texture library, or `asset:<key>` or a
     *  filesystem path for one of the user's own pictures (parity H, "Bitmap
     *  fills, including from the user's own pictures"). */
    QString bitmap;
    /** Per cent, 10…1000 (§9.26). */
    double scale = 100.0;
    /** Degrees. Applies to a gradient as well as to a bitmap — §9.26's
     *  Rotation is not marked "Bitmap type only". */
    double rotation = 0;
    Repeat repeat = Repeat::Tile;

    bool isNone() const { return type == FillType::None; }
    bool isSet() const { return type != FillType::None; }
    /** The first key colour — "the fill colour" for everything that only has
     *  one, and the start colour of a gradient. */
    Colour colour() const;
    void setColour(const Colour &colour);
    /** The last key colour: §9.26's End Colour. */
    Colour endColour() const;
    void setEndColour(const Colour &colour);
    /** The path this fill actually uses: `path` when it is set, the default
     *  for its type when it is not. Always `handleCount(type)` points. */
    QVector<QPointF> effectivePath() const;
    /** The default path for @a type, in the unit box. */
    static QVector<QPointF> defaultPath(FillType type);
    /** Put the stops in order of position, and make sure there are as many as
     *  the type needs — called after every edit so that no part of the
     *  application has to cope with a two-stop four-colour fill. */
    void normalise();
    /** Swap the stops end for end: §9.26's Reverse Gradient. */
    void reverse();
    /** A stop at @a at, taking the colour the gradient already has there.
     *  Returns its index. */
    int addStop(double at);
    /** Returns false when there are only the type's minimum left. */
    bool removeStop(int index);
    /** The colour at @a t along the path, 0…1, interpolated between the
     *  stops. Named colours are interpolated *as references* where both ends
     *  are the same reference — a gradient from 40% to 90% of one spot ink is
     *  still that ink — and otherwise resolved by the caller. */
    Colour colourAt(double t) const;

    static Fill solid(const Colour &colour);
    /** A solid fill of a QColor. For the two places a QColor is honestly
     *  where a colour comes from: a system colour picker, and the design
     *  tokens the application draws its own defaults from. Everything else
     *  builds a Colour in the space it was authored in. */
    static Fill solidRgb(const QColor &colour);
    static Fill none();
    /** A simple two-stop gradient of @a type between two colours. */
    static Fill gradient(FillType type, const Colour &from, const Colour &to);
    /** An automatic gradient from @a colour to white or to black — X9's
     *  "automatic gradient fills based on applied solid colours" (`X9`
     *  p. 101). */
    static Fill automatic(const Colour &colour, bool toWhite);
    static Fill bitmapFill(const QString &bitmap);

    QJsonObject toJson() const;
    static Fill fromJson(const QJsonValue &v);
    bool operator==(const Fill &o) const;
    bool operator!=(const Fill &o) const { return !(*this == o); }
};

/** An object's transparency: a fill made of "disappearing ink" (`X9` p. 106).
 *
 *  It shares the fill vocabulary exactly, which is what makes the on-canvas
 *  handles the same handles and the §9.27 bar the §9.26 bar with opacity in
 *  place of colour. */
struct Transparency
{
    FillType type = FillType::None;
    /** The opacity ramp. A Solid transparency has one stop, and that stop's
     *  opacity is the whole of it. */
    QVector<OpacityStop> stops;
    QVector<QPointF> path;
    QString bitmap;
    double scale = 100.0;
    double rotation = 0;
    Repeat repeat = Repeat::Tile;
    BlendMode blend = BlendMode::Normal;

    bool isNone() const { return type == FillType::None && blend == BlendMode::Normal; }
    bool isSet() const { return !isNone(); }
    /** The uniform opacity: the first stop's, or 1 when there is none. What
     *  §9.27's Opacity slider reads and writes. */
    double opacity() const;
    void setOpacity(double opacity);
    double endOpacity() const;
    void setEndOpacity(double opacity);
    QVector<QPointF> effectivePath() const;
    void normalise();
    void reverse();
    int addStop(double at);
    bool removeStop(int index);
    /** The opacity at @a t along the path, 0…1. */
    double opacityAt(double t) const;

    static Transparency solid(double opacity);
    static Transparency gradient(FillType type, double from, double to);
    static Transparency bitmapTransparency(const QString &bitmap);

    QJsonObject toJson() const;
    static Transparency fromJson(const QJsonObject &o);
    bool operator==(const Transparency &o) const;
    bool operator!=(const Transparency &o) const { return !(*this == o); }
};

/** The line styles of §9.21's drop-down: none, single, calligraphic, five
 *  dashed and three double (`X5` p. 199). */
enum class LineStyle {
    None,
    Single,
    /** A pen held at an angle: the line is thick across the angle and thin
     *  along it. */
    Calligraphic,
    Dash,
    DashLong,
    DashDot,
    DashDotDot,
    DashFine,
    Double,
    DoubleThickThin,
    DoubleThinThick,
};

QString lineStyleToken(LineStyle style);
LineStyle lineStyleFromToken(const QString &token, bool *ok = nullptr);
QString lineStyleName(LineStyle style);
/** The dash pattern in units of line width, for Qt's `setDashPattern`. Empty
 *  for a style that is not dashed. */
QVector<double> dashPattern(LineStyle style);
bool isDouble(LineStyle style);

/** A line ending: the arrowheads, diamonds and quills of parity H. */
enum class Ending {
    None,
    Arrow,
    ArrowOpen,
    ArrowConcave,
    Triangle,
    TriangleHollow,
    Diamond,
    DiamondHollow,
    Circle,
    CircleHollow,
    Square,
    Bar,
    /** A feathered tail, for the end a line comes *from*. */
    Quill,
    Fork,
};

QString endingToken(Ending ending);
Ending endingFromToken(const QString &token, bool *ok = nullptr);
QString endingName(Ending ending);
/** Every ending, in the order the Line panel's gallery shows them. */
QVector<Ending> allEndings();

/** Where the stroke sits relative to the outline. */
enum class StrokeAlignment {
    Inside,
    Centre,
    Outside,
};

QString strokeAlignmentToken(StrokeAlignment alignment);
StrokeAlignment strokeAlignmentFromToken(const QString &token);

/** An object's line.
 *
 *  It holds a `Fill` rather than a colour because X9's gradients apply to an
 *  outline as readily as to a shape, and a transparency of its own because the
 *  Transparency panel's Fill/Line pair says they are separate. */
struct Stroke
{
    Fill fill;
    /** Points. A hairline is `hairline`, not a width of zero: zero is "no
     *  line" everywhere else in the model and a hairline is a real line that
     *  prints as thin as the device can manage. */
    double width = 1.0;
    bool hairline = false;
    LineStyle style = LineStyle::Single;
    Qt::PenCapStyle cap = Qt::FlatCap;
    Qt::PenJoinStyle join = Qt::MiterJoin;
    double mitreLimit = 4.0;
    StrokeAlignment alignment = StrokeAlignment::Centre;
    Ending startEnding = Ending::None;
    Ending endEnding = Ending::None;
    /** Per cent, 10…400 (§11.3's End Scale). */
    double endingScale = 100.0;
    /** Degrees, 0…180, for the Calligraphic style. */
    double calligraphicAngle = 45.0;
    Transparency transparency;

    bool isNone() const { return style == LineStyle::None || fill.isNone() || width <= 0; }
    bool isSet() const { return !isNone(); }
    /** The line's colour: its fill's first key colour. */
    Colour colour() const { return fill.colour(); }
    void setColour(const Colour &colour) { fill = Fill::solid(colour); }
    /** The width a device at @a dotsPerPoint should draw, with a hairline
     *  coming out as one device dot. */
    double effectiveWidth(double dotsPerPoint = 1.0) const;

    static Stroke none();
    static Stroke solid(const Colour &colour, double width = 1.0);
    /** As Fill::solidRgb(): for a picker's answer and for a design token. */
    static Stroke solidRgb(const QColor &colour, double width = 1.0);

    QJsonObject toJson() const;
    static Stroke fromJson(const QJsonValue &v);
    bool operator==(const Stroke &o) const;
    bool operator!=(const Stroke &o) const { return !(*this == o); }
};

/** A photo-based border: a picture used as a frame round an object (`X5`
 *  p. 196). Applies to text frames, tables and pictures as well as to shapes,
 *  which is why it is not part of `Stroke`. */
struct Border
{
    /** The border's name in the texture library, `asset:<key>` for one saved
     *  from the user's own picture, or empty for none. */
    QString name;
    /** Points. */
    double width = 12.0;
    /** Which edges it is on — `X5`'s Edge drop-down. */
    bool left = true;
    bool right = true;
    bool top = true;
    bool bottom = true;
    /** Tile repeats the edge design; Stretch fits one copy to each edge. */
    bool stretch = false;
    StrokeAlignment alignment = StrokeAlignment::Outside;
    /** The inner half of the border sits behind the object's contents rather
     *  than over them. */
    bool behindContents = false;
    /** Resize the border with the object, or keep its width. */
    bool scaleWithObject = true;
    /** The border is drawn in this colour where it is a shape rather than a
     *  photograph. A `None` colour leaves a photographic border its own
     *  colours. */
    Colour colour;

    bool isNone() const { return name.isEmpty() || width <= 0; }
    bool isSet() const { return !isNone(); }
    /** True when no edge is switched on, which is a border that draws
     *  nothing. */
    bool hasNoEdges() const { return !left && !right && !top && !bottom; }

    QJsonObject toJson() const;
    static Border fromJson(const QJsonObject &o);
    bool operator==(const Border &o) const;
    bool operator!=(const Border &o) const { return !(*this == o); }
};

} // namespace Ink
