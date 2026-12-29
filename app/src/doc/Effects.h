#pragma once

#include "../colour/Fill.h"

#include <QJsonObject>
#include <QString>
#include <QVector>

// Filter effects — UI spec §14.6, §9.28 and §9.34, and `X5` pp. 204-213.
//
// Every effect here is **non-destructive**: it is a description stored on the
// object, applied when the object is drawn, and the object underneath stays
// exactly what it was. That is the parity requirement ("non-destructive,
// original object editable") and it is also the only way a shadow can be
// adjusted a week later.
//
// The 2D effects are a *stack*: an object may have a shadow and a glow and a
// bevel, and the order they are listed in is the order they are drawn. The 3D
// effects are a single description rather than a stack, because they all
// contribute to one surface — a bump map and a pattern map on the same object
// are two parts of one lighting calculation, not two coats of paint.
namespace Doc {

/** The sixteen 2D filter effects of `X5` p. 204, in its order, and the
 *  Background Box the text effects added after them (JAN-1080). */
enum class EffectKind {
    DropShadow,
    InnerShadow,
    OuterGlow,
    InnerGlow,
    InnerBevel,
    OuterBevel,
    Emboss,
    PillowEmboss,
    GaussianBlur,
    ZoomBlur,
    RadialBlur,
    MotionBlur,
    ColourFill,
    Feather,
    Outline,
    Reflection,
    /** A padded, rounded box behind the object, the size of the object's own
     *  box — the Background Box text effect. Ours, not `X5`'s. */
    BackgroundBox,
};

QString effectKindToken(EffectKind kind);
EffectKind effectKindFromToken(const QString &token, bool *ok = nullptr);
QString effectKindName(EffectKind kind);
/** Every kind, in the dialog's order — the list down the left of §14.6. */
QVector<EffectKind> allEffectKinds();
/** True for the effects drawn behind the object (a drop shadow, an outer glow,
 *  an outer bevel's shade, a reflection), which is what decides whether the
 *  renderer puts them down before or after the object itself. */
bool isBehindObject(EffectKind kind);

/** One effect, with every parameter any of the sixteen needs.
 *
 *  One struct rather than sixteen, because the dialog is one dialog whose
 *  controls change and because an effect's parameters are nearly all the same
 *  four — a colour, a blur, an offset and an opacity. Which fields a kind
 *  reads is documented per field; `defaults()` gives each kind the values
 *  §9.28 and §14.6 specify. */
struct Effect
{
    EffectKind kind = EffectKind::DropShadow;
    /** Unchecked in the dialog's list: kept, with its settings, and not
     *  drawn. Switching an effect off must not lose how it was set up. */
    bool on = true;

    /** Shadows, glows, embosses, the outline and the colour fill. */
    Ink::Colour colour = Ink::Colour::grey(0.5);
    double opacity = 0.6;
    /** Points of blur. Every effect uses it; a blur of zero is a hard edge. */
    double blur = 4.0;
    /** Points. The shadow's offset, the reflection's gap, and the direction a
     *  motion blur runs in (with `angle`). */
    double offsetX = 0;
    double offsetY = 0;
    /** Degrees. The light's direction for a bevel or an emboss, the streak
     *  direction for a motion blur, the centre-out angle for a zoom blur. */
    double angle = 135.0;
    /** Points — the width of a glow, a bevel, an outline or a feather, and a
     *  background box's padding. For a reflection it is the height as a
     *  fraction of the object (0…1). */
    double size = 4.0;
    /** Points. A background box's corner radius. */
    double radius = 0;
    /** A drop shadow drawn this many times, the n-th at n times the offset
     *  and fainter each time — the Echo text effect. 1 is an ordinary
     *  shadow. */
    int copies = 1;
    /** The Shadow tool's scaling, per cent (§9.28). */
    double scaleX = 100.0;
    double scaleY = 100.0;
    /** Degrees, −89…89. The skewed shadow's shear (§9.28's Shadow Kind). */
    double shear = 0;
    /** A skewed shadow is cast from the object's edge rather than from behind
     *  its centre — §9.28's two kinds. */
    bool skewed = false;
    /** The outline's fill, which may be a gradient or a bitmap ("For any
     *  outline, you can set the outline width, colour fill, transparency, and
     *  blend mode… The outline can also take a gradient fill", `X5` p. 206).
     *  An unset fill means "use `colour`". */
    Ink::Fill fill;
    /** Where the outline sits relative to the object's edge. */
    Ink::StrokeAlignment alignment = Ink::StrokeAlignment::Outside;
    Ink::BlendMode blend = Ink::BlendMode::Normal;

    static Effect defaults(EffectKind kind);
    QJsonObject toJson() const;
    static Effect fromJson(const QJsonObject &o);
    bool operator==(const Effect &o) const;
    bool operator!=(const Effect &o) const { return !(*this == o); }
};

/** A bevel profile for Instant 3D. Ours, named for their shape. */
enum class Bevel {
    None,
    Round,
    Chisel,
    Chamfer,
    Ridge,
    Groove,
    Soft,
    Steps,
};

/** A lathe profile: the contour an object is turned to, "e.g. a bottle cork"
 *  (`X5` p. 212). */
enum class Lathe {
    None,
    Round,
    Cork,
    Bottle,
    Baluster,
    Bead,
    Dish,
    Spindle,
};

QString bevelToken(Bevel bevel);
Bevel bevelFromToken(const QString &token);
QString bevelName(Bevel bevel);
QVector<Bevel> allBevels();
QString latheToken(Lathe lathe);
Lathe latheFromToken(const QString &token);
QString latheName(Lathe lathe);
QVector<Lathe> allLathes();

/** The height of @a bevel at @a t, 0 at the object's edge to 1 at its
 *  interior — the profile as a function, which is what the renderer builds a
 *  height field from. Returns 0…1. */
double bevelProfile(Bevel bevel, double t);
/** The radius of @a lathe at @a t, 0 at one end of the turned object to 1 at
 *  the other. Returns 0…1. */
double latheProfile(Lathe lathe, double t);

/** What a 3D surface's depth or colour variation comes from (`X5` pp. 210-211). */
enum class Surface3D {
    None,
    /** Depth from a mathematical function — the 3D Bump Map effect. */
    BumpFunction,
    /** Depth from a greyscale bitmap — the 2D Bump Map effect. */
    BumpMap,
    /** Colour variation from a function — the 3D Pattern Map effect. */
    PatternFunction,
    /** Colour variation from a bitmap — the 2D Pattern Map effect. */
    PatternMap,
    /** A shiny surface wrapped round the object — the 3D Reflection Map. */
    ReflectionMap,
};

/** The functions a bump or pattern map can be made from. Each is a cheap,
 *  exactly reproducible function of position, so the same settings give the
 *  same surface on every machine and at every zoom. */
enum class Function3D {
    Sine,
    Rings,
    Waves,
    Mosaic,
    Marble,
    Crumple,
    Weave,
    Bricks,
};

QString surfaceToken(Surface3D surface);
Surface3D surfaceFromToken(const QString &token);
QString surfaceName(Surface3D surface);
QString functionToken(Function3D function);
Function3D functionFromToken(const QString &token);
QString functionName(Function3D function);
QVector<Function3D> allFunctions();
/** @a function at a point in the object's unit box, as a height 0…1. */
double surfaceFunction(Function3D function, double x, double y, double scale);

/** One light source. Up to three on the Instant 3D bar (§9.34), each with its
 *  own colour — "multiple coloured light sources" is the parity line. */
struct Light
{
    bool on = true;
    /** Degrees, 0…360: where the light is, round the object. */
    double angle = 135.0;
    /** Degrees, 0…90: how high above the page it is. 90 is straight down. */
    double elevation = 45.0;
    double intensity = 1.0;
    Ink::Colour colour = Ink::Colour::rgb(1, 1, 1);

    QJsonObject toJson() const;
    static Light fromJson(const QJsonObject &o);
    bool operator==(const Light &o) const;
};

/** The 3D effects: lighting, surface and Instant 3D, which are one
 *  description because they are one surface.
 *
 *  `X5` p. 209's overview is the model: 3D Effects is a master switch whose
 *  Blur and Depth "make a great difference", and 3D Lighting is what makes any
 *  of the depth visible. Both are here, and so is the link between Blur and
 *  Depth that the dialog's "+" button breaks. */
struct Effects3D
{
    /** The 3D filter effects master switch (§14.6's 3D Effects box). */
    bool on = false;
    /** Instant 3D, applied from the Attributes toolbar rather than from the
     *  dialog (§9.34). The same machinery: a bevel or a lathe profile, lit.
     *  Two switches because they are two ways in and either may be off while
     *  the other is on. */
    bool instant = false;

    /** Points. How steep the changes in depth appear. */
    double depth = 6.0;
    /** Per cent. How much the height field is smoothed — "larger blur sizes
     *  give the impression of broader, more gradual changes in height". */
    double blur = 20.0;
    /** Blur follows depth, which is the dialog's "+" button down. */
    bool linked = true;

    Bevel bevel = Bevel::Round;
    Lathe lathe = Lathe::None;

    Surface3D surface = Surface3D::None;
    Function3D function = Function3D::Sine;
    /** The bitmap for a 2D bump, pattern or reflection map: a key in the
     *  texture library, `asset:<key>`, or a path. */
    QString map;
    double mapScale = 100.0;

    /** Up to three. An empty list means the one default light, so that
     *  switching 3D on produces something lit rather than something flat. */
    QVector<Light> lights;
    /** Material, 0…1 each (§9.34's Material category). */
    double ambient = 0.3;
    double diffuse = 0.6;
    double specular = 0.4;
    double gloss = 0.5;

    /** 3D transparency: how transparent the flat areas and the reflective
     *  edges are, independently — `X5` p. 210's glass. 0 is opaque. */
    double transparency = 0;
    double edgeTransparency = 0;
    /** How much of the reflection map shows, 0…1. */
    double reflection = 0;

    /** The red orbit circle's rotations, in degrees (`X5` p. 213). */
    double rotateX = 0;
    double rotateY = 0;
    double rotateZ = 0;

    bool isSet() const { return on || instant; }
    /** The lights actually used: the list, or the one default light. */
    QVector<Light> effectiveLights() const;

    QJsonObject toJson() const;
    static Effects3D fromJson(const QJsonObject &o);
    bool operator==(const Effects3D &o) const;
    bool operator!=(const Effects3D &o) const { return !(*this == o); }
};

/** Everything an object's appearance adds on top of its fill and its line. */
struct Effects
{
    /** The §10 overlay's Effects On toggle: the whole stack off in one click,
     *  with every setting kept. */
    bool on = true;
    /** The 2D stack, in the order it is drawn. */
    QVector<Effect> twoD;
    Effects3D threeD;

    bool isSet() const { return !twoD.isEmpty() || threeD.isSet(); }
    /** True when anything will actually be drawn. */
    bool isActive() const;
    /** The effect of @a kind, or nullptr. */
    const Effect *effect(EffectKind kind) const;
    Effect *effect(EffectKind kind);
    /** Add @a kind with its defaults, or return the one already there. */
    Effect &add(EffectKind kind);
    void set(const Effect &effect);
    bool remove(EffectKind kind);
    /** Every colour the effects use, for Replace Colour and for the
     *  publication palette. */
    QVector<Ink::Colour> colours() const;
    /** Swap every use of @a from for @a to. Returns how many changed. */
    int replaceColour(const Ink::Colour &from, const Ink::Colour &to);

    QJsonObject toJson() const;
    static Effects fromJson(const QJsonObject &o);
    bool operator==(const Effects &o) const;
    bool operator!=(const Effects &o) const { return !(*this == o); }
};

/** The one-click text looks (JAN-1080). Each is a set of the effects above,
 *  so once applied it is edited in the Filter Effects dialog like any other
 *  and saved the same way; nothing about a look is stored apart from its
 *  effects. */
enum class TextEffect {
    None,
    Echo,
    Hollow,
    Splice,
    Neon,
    Glitch,
    BackgroundBox,
    /** Effects that are none of the looks — what textEffectOf() reports for
     *  a stack someone has built or changed by hand. Not in the list. */
    Custom,
};

/** None and the six looks, in the menu's order. */
QVector<TextEffect> allTextEffects();
QString textEffectName(TextEffect look);
/** The 2D effects for @a look, coloured from @a ink — the text's own colour,
 *  which Echo repeats and Hollow and Splice outline in. Empty for None. */
QVector<Effect> textEffect(TextEffect look, const Ink::Colour &ink);
/** Put @a look on @a effects: its 2D stack replaced by the look's, the 3D
 *  effects left alone, and the stack switched on. None takes the 2D stack
 *  off. */
void applyTextEffect(Effects &effects, TextEffect look, const Ink::Colour &ink);
/** Which look @a effects is, judged by which effects are on — so a look
 *  whose colours or sizes have been adjusted is still that look. None when
 *  no 2D effect is on, Custom when the stack is not one of the looks. */
TextEffect textEffectOf(const Effects &effects);

} // namespace Doc
