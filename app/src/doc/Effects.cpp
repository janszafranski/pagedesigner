#include "Effects.h"

#include <QColor>
#include <QHash>
#include <QSet>
#include <QJsonArray>
#include <QtMath>

#include <algorithm>

namespace Doc {
namespace {

double store(double v)
{
    return qRound(v * 1e6) / 1e6;
}

bool same(double a, double b)
{
    return std::abs(a - b) < 5e-7;
}

/** A smooth 0…1 ramp, used by several of the bevel profiles. */
double smoothStep(double t)
{
    const double x = std::clamp(t, 0.0, 1.0);
    return x * x * (3.0 - 2.0 * x);
}

} // namespace

// ------------------------------------------------------------ effect kinds

QString effectKindToken(EffectKind kind)
{
    switch (kind) {
    case EffectKind::DropShadow:
        return QStringLiteral("drop-shadow");
    case EffectKind::InnerShadow:
        return QStringLiteral("inner-shadow");
    case EffectKind::OuterGlow:
        return QStringLiteral("outer-glow");
    case EffectKind::InnerGlow:
        return QStringLiteral("inner-glow");
    case EffectKind::InnerBevel:
        return QStringLiteral("inner-bevel");
    case EffectKind::OuterBevel:
        return QStringLiteral("outer-bevel");
    case EffectKind::Emboss:
        return QStringLiteral("emboss");
    case EffectKind::PillowEmboss:
        return QStringLiteral("pillow-emboss");
    case EffectKind::GaussianBlur:
        return QStringLiteral("gaussian-blur");
    case EffectKind::ZoomBlur:
        return QStringLiteral("zoom-blur");
    case EffectKind::RadialBlur:
        return QStringLiteral("radial-blur");
    case EffectKind::MotionBlur:
        return QStringLiteral("motion-blur");
    case EffectKind::ColourFill:
        return QStringLiteral("colour-fill");
    case EffectKind::Feather:
        return QStringLiteral("feather");
    case EffectKind::Outline:
        return QStringLiteral("outline");
    case EffectKind::Reflection:
        return QStringLiteral("reflection");
    case EffectKind::BackgroundBox:
        return QStringLiteral("background-box");
    }
    return QStringLiteral("drop-shadow");
}

EffectKind effectKindFromToken(const QString &token, bool *ok)
{
    static QHash<QString, EffectKind> table;
    if (table.isEmpty())
        for (EffectKind kind : allEffectKinds())
            table.insert(effectKindToken(kind), kind);
    const auto at = table.constFind(token);
    if (ok)
        *ok = at != table.constEnd();
    return at == table.constEnd() ? EffectKind::DropShadow : *at;
}

QString effectKindName(EffectKind kind)
{
    switch (kind) {
    case EffectKind::DropShadow:
        return QStringLiteral("Drop Shadow");
    case EffectKind::InnerShadow:
        return QStringLiteral("Inner Shadow");
    case EffectKind::OuterGlow:
        return QStringLiteral("Outer Glow");
    case EffectKind::InnerGlow:
        return QStringLiteral("Inner Glow");
    case EffectKind::InnerBevel:
        return QStringLiteral("Inner Bevel");
    case EffectKind::OuterBevel:
        return QStringLiteral("Outer Bevel");
    case EffectKind::Emboss:
        return QStringLiteral("Emboss");
    case EffectKind::PillowEmboss:
        return QStringLiteral("Pillow Emboss");
    case EffectKind::GaussianBlur:
        return QStringLiteral("Gaussian Blur");
    case EffectKind::ZoomBlur:
        return QStringLiteral("Zoom Blur");
    case EffectKind::RadialBlur:
        return QStringLiteral("Radial Blur");
    case EffectKind::MotionBlur:
        return QStringLiteral("Motion Blur");
    case EffectKind::ColourFill:
        return QStringLiteral("Colour Fill");
    case EffectKind::Feather:
        return QStringLiteral("Feather");
    case EffectKind::Outline:
        return QStringLiteral("Outline");
    case EffectKind::Reflection:
        return QStringLiteral("Reflection");
    case EffectKind::BackgroundBox:
        return QStringLiteral("Background Box");
    }
    return QStringLiteral("Drop Shadow");
}

QVector<EffectKind> allEffectKinds()
{
    return {EffectKind::DropShadow,   EffectKind::InnerShadow,  EffectKind::OuterGlow,
            EffectKind::InnerGlow,    EffectKind::InnerBevel,   EffectKind::OuterBevel,
            EffectKind::Emboss,       EffectKind::PillowEmboss, EffectKind::GaussianBlur,
            EffectKind::ZoomBlur,     EffectKind::RadialBlur,   EffectKind::MotionBlur,
            EffectKind::ColourFill,   EffectKind::Feather,      EffectKind::Outline,
            EffectKind::Reflection,   EffectKind::BackgroundBox};
}

bool isBehindObject(EffectKind kind)
{
    switch (kind) {
    case EffectKind::DropShadow:
    case EffectKind::OuterGlow:
    case EffectKind::OuterBevel:
    case EffectKind::Reflection:
    case EffectKind::Outline:
    case EffectKind::BackgroundBox:
        return true;
    default:
        return false;
    }
}

Effect Effect::defaults(EffectKind kind)
{
    Effect e;
    e.kind = kind;
    switch (kind) {
    case EffectKind::DropShadow:
        // §9.28's defaults: 50% black at 60%, 4pt of blur, 2mm across and
        // down. 2mm is 5.67pt, and the offset is in points like everything
        // else in the document.
        e.colour = Ink::Colour::grey(0.5);
        e.opacity = 0.6;
        e.blur = 4.0;
        e.offsetX = 5.669;
        e.offsetY = 5.669;
        break;
    case EffectKind::InnerShadow:
        e.colour = Ink::Colour::grey(0.6);
        e.opacity = 0.6;
        e.blur = 4.0;
        e.offsetX = 2.835;
        e.offsetY = 2.835;
        break;
    case EffectKind::OuterGlow:
        e.colour = Ink::Colour::rgb(1.0, 0.92, 0.4);
        e.opacity = 0.75;
        e.blur = 6.0;
        e.size = 6.0;
        break;
    case EffectKind::InnerGlow:
        e.colour = Ink::Colour::rgb(1.0, 1.0, 0.75);
        e.opacity = 0.75;
        e.blur = 5.0;
        e.size = 5.0;
        break;
    case EffectKind::InnerBevel:
    case EffectKind::OuterBevel:
        e.colour = Ink::Colour::grey(0.55);
        e.opacity = 0.8;
        e.blur = 2.0;
        e.size = 5.0;
        e.angle = 135.0;
        break;
    case EffectKind::Emboss:
    case EffectKind::PillowEmboss:
        e.colour = Ink::Colour::grey(0.5);
        e.opacity = 0.7;
        e.blur = 2.0;
        e.size = 4.0;
        e.angle = 135.0;
        break;
    case EffectKind::GaussianBlur:
        e.blur = 5.0;
        e.opacity = 1.0;
        break;
    case EffectKind::ZoomBlur:
    case EffectKind::RadialBlur:
        e.blur = 8.0;
        e.opacity = 1.0;
        break;
    case EffectKind::MotionBlur:
        e.blur = 8.0;
        e.angle = 0.0;
        e.opacity = 1.0;
        break;
    case EffectKind::ColourFill:
        e.colour = Ink::Colour::cmykPercent(0, 0, 0, 100);
        e.opacity = 1.0;
        e.blur = 0.0;
        break;
    case EffectKind::Feather:
        e.blur = 6.0;
        e.size = 6.0;
        e.opacity = 1.0;
        break;
    case EffectKind::Outline:
        e.colour = Ink::Colour::cmykPercent(0, 0, 0, 100);
        e.opacity = 1.0;
        e.blur = 0.0;
        e.size = 2.0;
        e.alignment = Ink::StrokeAlignment::Outside;
        break;
    case EffectKind::Reflection:
        // Height as a fraction of the object, a small gap under it, and a
        // fade — the four settings `X5` p. 206 names.
        e.size = 0.6;
        e.opacity = 0.45;
        e.blur = 1.5;
        e.offsetY = 2.0;
        break;
    case EffectKind::BackgroundBox:
        // A pale yellow box, 6pt of padding and 6pt corners: a label, not a
        // shadow.
        e.colour = Ink::Colour::rgb(1.0, 0.93, 0.55);
        e.opacity = 1.0;
        e.blur = 0.0;
        e.size = 6.0;
        e.radius = 6.0;
        break;
    }
    return e;
}

QJsonObject Effect::toJson() const
{
    const Effect base = defaults(kind);
    QJsonObject o;
    o[QStringLiteral("kind")] = effectKindToken(kind);
    if (!on)
        o[QStringLiteral("on")] = false;
    // Only what differs from this kind's own defaults, which keeps a file
    // readable — a drop shadow that was left alone is two keys.
    if (!(colour == base.colour))
        o[QStringLiteral("colour")] = colour.toJson();
    if (!same(opacity, base.opacity))
        o[QStringLiteral("opacity")] = store(opacity);
    if (!same(blur, base.blur))
        o[QStringLiteral("blur")] = store(blur);
    if (!same(offsetX, base.offsetX))
        o[QStringLiteral("offsetX")] = store(offsetX);
    if (!same(offsetY, base.offsetY))
        o[QStringLiteral("offsetY")] = store(offsetY);
    if (!same(angle, base.angle))
        o[QStringLiteral("angle")] = store(angle);
    if (!same(size, base.size))
        o[QStringLiteral("size")] = store(size);
    if (!same(radius, base.radius))
        o[QStringLiteral("radius")] = store(radius);
    if (copies != base.copies)
        o[QStringLiteral("copies")] = copies;
    if (!same(scaleX, base.scaleX))
        o[QStringLiteral("scaleX")] = store(scaleX);
    if (!same(scaleY, base.scaleY))
        o[QStringLiteral("scaleY")] = store(scaleY);
    if (!same(shear, base.shear))
        o[QStringLiteral("shear")] = store(shear);
    if (skewed)
        o[QStringLiteral("skewed")] = true;
    if (fill.isSet())
        o[QStringLiteral("fill")] = fill.toJson();
    if (alignment != base.alignment)
        o[QStringLiteral("alignment")] = Ink::strokeAlignmentToken(alignment);
    if (blend != base.blend)
        o[QStringLiteral("blend")] = Ink::blendModeToken(blend);
    return o;
}

Effect Effect::fromJson(const QJsonObject &o)
{
    bool ok = false;
    const EffectKind kind = effectKindFromToken(o.value(QStringLiteral("kind")).toString(), &ok);
    Effect e = defaults(kind);
    if (!ok)
        return e;
    e.on = o.value(QStringLiteral("on")).toBool(true);
    if (o.contains(QStringLiteral("colour")))
        e.colour = Ink::Colour::fromJson(o.value(QStringLiteral("colour")));
    if (o.contains(QStringLiteral("opacity")))
        e.opacity = std::clamp(o.value(QStringLiteral("opacity")).toDouble(), 0.0, 1.0);
    if (o.contains(QStringLiteral("blur")))
        e.blur = std::max(0.0, o.value(QStringLiteral("blur")).toDouble());
    if (o.contains(QStringLiteral("offsetX")))
        e.offsetX = o.value(QStringLiteral("offsetX")).toDouble();
    if (o.contains(QStringLiteral("offsetY")))
        e.offsetY = o.value(QStringLiteral("offsetY")).toDouble();
    if (o.contains(QStringLiteral("angle")))
        e.angle = o.value(QStringLiteral("angle")).toDouble();
    if (o.contains(QStringLiteral("size")))
        e.size = std::max(0.0, o.value(QStringLiteral("size")).toDouble());
    if (o.contains(QStringLiteral("radius")))
        e.radius = std::max(0.0, o.value(QStringLiteral("radius")).toDouble());
    if (o.contains(QStringLiteral("copies")))
        e.copies = std::clamp(o.value(QStringLiteral("copies")).toInt(), 1, 20);
    if (o.contains(QStringLiteral("scaleX")))
        e.scaleX = std::clamp(o.value(QStringLiteral("scaleX")).toDouble(), 10.0, 400.0);
    if (o.contains(QStringLiteral("scaleY")))
        e.scaleY = std::clamp(o.value(QStringLiteral("scaleY")).toDouble(), 10.0, 400.0);
    if (o.contains(QStringLiteral("shear")))
        e.shear = std::clamp(o.value(QStringLiteral("shear")).toDouble(), -89.0, 89.0);
    e.skewed = o.value(QStringLiteral("skewed")).toBool();
    e.fill = Ink::Fill::fromJson(o.value(QStringLiteral("fill")));
    if (o.contains(QStringLiteral("alignment")))
        e.alignment =
            Ink::strokeAlignmentFromToken(o.value(QStringLiteral("alignment")).toString());
    if (o.contains(QStringLiteral("blend")))
        e.blend = Ink::blendModeFromToken(o.value(QStringLiteral("blend")).toString());
    return e;
}

bool Effect::operator==(const Effect &o) const
{
    return kind == o.kind && on == o.on && colour == o.colour && same(opacity, o.opacity)
        && same(blur, o.blur) && same(offsetX, o.offsetX) && same(offsetY, o.offsetY)
        && same(angle, o.angle) && same(size, o.size) && same(radius, o.radius)
        && copies == o.copies && same(scaleX, o.scaleX)
        && same(scaleY, o.scaleY) && same(shear, o.shear) && skewed == o.skewed
        && fill == o.fill && alignment == o.alignment && blend == o.blend;
}

// -------------------------------------------------------------- 3D profiles

QString bevelToken(Bevel bevel)
{
    switch (bevel) {
    case Bevel::None:
        return QStringLiteral("none");
    case Bevel::Round:
        return QStringLiteral("round");
    case Bevel::Chisel:
        return QStringLiteral("chisel");
    case Bevel::Chamfer:
        return QStringLiteral("chamfer");
    case Bevel::Ridge:
        return QStringLiteral("ridge");
    case Bevel::Groove:
        return QStringLiteral("groove");
    case Bevel::Soft:
        return QStringLiteral("soft");
    case Bevel::Steps:
        return QStringLiteral("steps");
    }
    return QStringLiteral("round");
}

Bevel bevelFromToken(const QString &token)
{
    static QHash<QString, Bevel> table;
    if (table.isEmpty())
        for (Bevel b : allBevels())
            table.insert(bevelToken(b), b);
    return table.value(token, Bevel::Round);
}

QString bevelName(Bevel bevel)
{
    switch (bevel) {
    case Bevel::None:
        return QStringLiteral("None");
    case Bevel::Round:
        return QStringLiteral("Round");
    case Bevel::Chisel:
        return QStringLiteral("Chisel");
    case Bevel::Chamfer:
        return QStringLiteral("Chamfer");
    case Bevel::Ridge:
        return QStringLiteral("Ridge");
    case Bevel::Groove:
        return QStringLiteral("Groove");
    case Bevel::Soft:
        return QStringLiteral("Soft");
    case Bevel::Steps:
        return QStringLiteral("Steps");
    }
    return QStringLiteral("Round");
}

QVector<Bevel> allBevels()
{
    return {Bevel::None,  Bevel::Round, Bevel::Chisel, Bevel::Chamfer,
            Bevel::Ridge, Bevel::Groove, Bevel::Soft,  Bevel::Steps};
}

QString latheToken(Lathe lathe)
{
    switch (lathe) {
    case Lathe::None:
        return QStringLiteral("none");
    case Lathe::Round:
        return QStringLiteral("round");
    case Lathe::Cork:
        return QStringLiteral("cork");
    case Lathe::Bottle:
        return QStringLiteral("bottle");
    case Lathe::Baluster:
        return QStringLiteral("baluster");
    case Lathe::Bead:
        return QStringLiteral("bead");
    case Lathe::Dish:
        return QStringLiteral("dish");
    case Lathe::Spindle:
        return QStringLiteral("spindle");
    }
    return QStringLiteral("none");
}

Lathe latheFromToken(const QString &token)
{
    static QHash<QString, Lathe> table;
    if (table.isEmpty())
        for (Lathe l : allLathes())
            table.insert(latheToken(l), l);
    return table.value(token, Lathe::None);
}

QString latheName(Lathe lathe)
{
    switch (lathe) {
    case Lathe::None:
        return QStringLiteral("None");
    case Lathe::Round:
        return QStringLiteral("Round");
    case Lathe::Cork:
        return QStringLiteral("Cork");
    case Lathe::Bottle:
        return QStringLiteral("Bottle");
    case Lathe::Baluster:
        return QStringLiteral("Baluster");
    case Lathe::Bead:
        return QStringLiteral("Bead");
    case Lathe::Dish:
        return QStringLiteral("Dish");
    case Lathe::Spindle:
        return QStringLiteral("Spindle");
    }
    return QStringLiteral("None");
}

QVector<Lathe> allLathes()
{
    return {Lathe::None, Lathe::Round, Lathe::Cork, Lathe::Bottle,
            Lathe::Baluster, Lathe::Bead, Lathe::Dish, Lathe::Spindle};
}

double bevelProfile(Bevel bevel, double t)
{
    // t is 0 at the object's edge and 1 where the bevel meets the flat
    // interior. The answer is the height there, 0…1. These are the profiles,
    // and they are functions rather than tables so that a bevel is exact at
    // every size and every zoom.
    const double x = std::clamp(t, 0.0, 1.0);
    switch (bevel) {
    case Bevel::None:
        return 1.0;
    case Bevel::Round:
        // A quarter circle: steep at the edge, flat at the top.
        return std::sqrt(std::max(0.0, 1.0 - (1.0 - x) * (1.0 - x)));
    case Bevel::Chisel:
        return x;
    case Bevel::Chamfer:
        // Flat face, then a sharp step up to the interior.
        return x < 0.65 ? x * 0.5 / 0.65 : 0.5 + (x - 0.65) * 0.5 / 0.35;
    case Bevel::Ridge:
        // Up to a crest halfway along, then back down a little.
        return x < 0.5 ? x * 2.0 : 1.0 - (x - 0.5) * 0.5;
    case Bevel::Groove:
        // Down into a channel and back out.
        return x < 0.5 ? 1.0 - x * 1.6 : 0.2 + (x - 0.5) * 1.6;
    case Bevel::Soft:
        return smoothStep(x);
    case Bevel::Steps: {
        // Four terraces, each with a rounded nose, so the steps read as steps
        // rather than as aliasing.
        const int steps = 4;
        const double tread = std::floor(x * steps) / steps;
        return std::clamp(tread + smoothStep(std::fmod(x * steps, 1.0)) / steps, 0.0, 1.0);
    }
    }
    return x;
}

double latheProfile(Lathe lathe, double t)
{
    const double x = std::clamp(t, 0.0, 1.0);
    switch (lathe) {
    case Lathe::None:
        return 1.0;
    case Lathe::Round:
        return std::sin(x * M_PI);
    case Lathe::Cork:
        // Slightly tapered, as a cork is.
        return 0.8 + 0.2 * (1.0 - x);
    case Lathe::Bottle:
        // A full body, then a shoulder into a neck.
        return x < 0.6 ? 1.0 : 0.35 + 0.65 * (1.0 - (x - 0.6) / 0.4);
    case Lathe::Baluster:
        return 0.45 + 0.55 * std::abs(std::sin(x * M_PI * 1.5));
    case Lathe::Bead:
        return 0.5 + 0.5 * std::abs(std::sin(x * M_PI * 3.0));
    case Lathe::Dish:
        return 0.35 + 0.65 * x * x;
    case Lathe::Spindle:
        return 0.25 + 0.75 * std::sin(x * M_PI) * std::sin(x * M_PI);
    }
    return 1.0;
}

// ------------------------------------------------------------ 3D surfaces

QString surfaceToken(Surface3D surface)
{
    switch (surface) {
    case Surface3D::None:
        return QStringLiteral("none");
    case Surface3D::BumpFunction:
        return QStringLiteral("bump-function");
    case Surface3D::BumpMap:
        return QStringLiteral("bump-map");
    case Surface3D::PatternFunction:
        return QStringLiteral("pattern-function");
    case Surface3D::PatternMap:
        return QStringLiteral("pattern-map");
    case Surface3D::ReflectionMap:
        return QStringLiteral("reflection-map");
    }
    return QStringLiteral("none");
}

Surface3D surfaceFromToken(const QString &token)
{
    static const QHash<QString, Surface3D> table = {
        {QStringLiteral("none"), Surface3D::None},
        {QStringLiteral("bump-function"), Surface3D::BumpFunction},
        {QStringLiteral("bump-map"), Surface3D::BumpMap},
        {QStringLiteral("pattern-function"), Surface3D::PatternFunction},
        {QStringLiteral("pattern-map"), Surface3D::PatternMap},
        {QStringLiteral("reflection-map"), Surface3D::ReflectionMap},
    };
    return table.value(token, Surface3D::None);
}

QString surfaceName(Surface3D surface)
{
    switch (surface) {
    case Surface3D::None:
        return QStringLiteral("None");
    case Surface3D::BumpFunction:
        return QStringLiteral("3D Bump Map");
    case Surface3D::BumpMap:
        return QStringLiteral("2D Bump Map");
    case Surface3D::PatternFunction:
        return QStringLiteral("3D Pattern Map");
    case Surface3D::PatternMap:
        return QStringLiteral("2D Pattern Map");
    case Surface3D::ReflectionMap:
        return QStringLiteral("3D Reflection Map");
    }
    return QStringLiteral("None");
}

QString functionToken(Function3D function)
{
    switch (function) {
    case Function3D::Sine:
        return QStringLiteral("sine");
    case Function3D::Rings:
        return QStringLiteral("rings");
    case Function3D::Waves:
        return QStringLiteral("waves");
    case Function3D::Mosaic:
        return QStringLiteral("mosaic");
    case Function3D::Marble:
        return QStringLiteral("marble");
    case Function3D::Crumple:
        return QStringLiteral("crumple");
    case Function3D::Weave:
        return QStringLiteral("weave");
    case Function3D::Bricks:
        return QStringLiteral("bricks");
    }
    return QStringLiteral("sine");
}

Function3D functionFromToken(const QString &token)
{
    static QHash<QString, Function3D> table;
    if (table.isEmpty())
        for (Function3D f : allFunctions())
            table.insert(functionToken(f), f);
    return table.value(token, Function3D::Sine);
}

QString functionName(Function3D function)
{
    switch (function) {
    case Function3D::Sine:
        return QStringLiteral("Sine");
    case Function3D::Rings:
        return QStringLiteral("Rings");
    case Function3D::Waves:
        return QStringLiteral("Waves");
    case Function3D::Mosaic:
        return QStringLiteral("Mosaic");
    case Function3D::Marble:
        return QStringLiteral("Marble");
    case Function3D::Crumple:
        return QStringLiteral("Crumple");
    case Function3D::Weave:
        return QStringLiteral("Weave");
    case Function3D::Bricks:
        return QStringLiteral("Bricks");
    }
    return QStringLiteral("Sine");
}

QVector<Function3D> allFunctions()
{
    return {Function3D::Sine,   Function3D::Rings,   Function3D::Waves,
            Function3D::Mosaic, Function3D::Marble,  Function3D::Crumple,
            Function3D::Weave,  Function3D::Bricks};
}

double surfaceFunction(Function3D function, double x, double y, double scale)
{
    // Position in the object's unit box, scaled by the pattern's own scale.
    // Everything here is a closed-form function of position: no noise table,
    // no random seed, so the same settings give the same surface on every
    // machine — which matters because this ends up on a plate.
    const double k = std::max(0.05, scale / 100.0);
    const double u = x / k * 8.0;
    const double v = y / k * 8.0;
    switch (function) {
    case Function3D::Sine:
        return 0.5 + 0.5 * std::sin(u) * std::sin(v);
    case Function3D::Rings: {
        const double r = std::hypot(x - 0.5, y - 0.5) / k * 24.0;
        return 0.5 + 0.5 * std::sin(r);
    }
    case Function3D::Waves:
        return 0.5 + 0.5 * std::sin(u + 1.5 * std::sin(v));
    case Function3D::Mosaic: {
        const double fu = std::fmod(std::abs(u), 2.0) - 1.0;
        const double fv = std::fmod(std::abs(v), 2.0) - 1.0;
        return std::clamp(1.0 - std::hypot(fu, fv), 0.0, 1.0);
    }
    case Function3D::Marble:
        return 0.5
            + 0.5 * std::sin(u + 3.0 * std::sin(v * 0.7) + 1.5 * std::sin(u * 2.3 + v));
    case Function3D::Crumple:
        return 0.5
            + 0.5
                * (std::sin(u * 1.7 + std::cos(v * 2.3)) * std::cos(v * 1.3 + std::sin(u * 1.9)));
    case Function3D::Weave: {
        const double a = std::sin(u);
        const double b = std::sin(v);
        return 0.5 + 0.5 * (std::abs(a) > std::abs(b) ? a : b);
    }
    case Function3D::Bricks: {
        const double row = std::floor(v / 1.0);
        const double offset = std::fmod(std::abs(row), 2.0) < 1.0 ? 0.0 : 0.5;
        const double fu = std::fmod(std::abs(u / 2.0 + offset), 1.0);
        const double fv = std::fmod(std::abs(v), 1.0);
        const double edge = std::min(std::min(fu, 1.0 - fu), std::min(fv, 1.0 - fv));
        return std::clamp(edge * 8.0, 0.0, 1.0);
    }
    }
    return 0.5;
}

// ------------------------------------------------------------------ light

QJsonObject Light::toJson() const
{
    QJsonObject o;
    if (!on)
        o[QStringLiteral("on")] = false;
    o[QStringLiteral("angle")] = store(angle);
    o[QStringLiteral("elevation")] = store(elevation);
    if (!same(intensity, 1.0))
        o[QStringLiteral("intensity")] = store(intensity);
    o[QStringLiteral("colour")] = colour.toJson();
    return o;
}

Light Light::fromJson(const QJsonObject &o)
{
    Light l;
    l.on = o.value(QStringLiteral("on")).toBool(true);
    l.angle = o.value(QStringLiteral("angle")).toDouble(135.0);
    l.elevation = std::clamp(o.value(QStringLiteral("elevation")).toDouble(45.0), 0.0, 90.0);
    l.intensity = std::clamp(o.value(QStringLiteral("intensity")).toDouble(1.0), 0.0, 4.0);
    if (o.contains(QStringLiteral("colour")))
        l.colour = Ink::Colour::fromJson(o.value(QStringLiteral("colour")));
    return l;
}

bool Light::operator==(const Light &o) const
{
    return on == o.on && same(angle, o.angle) && same(elevation, o.elevation)
        && same(intensity, o.intensity) && colour == o.colour;
}

// -------------------------------------------------------------- effects 3d

QVector<Light> Effects3D::effectiveLights() const
{
    QVector<Light> on;
    for (const Light &l : lights)
        if (l.on)
            on.append(l);
    if (!on.isEmpty())
        return on;
    // Without a light source "any depth information in the effect wouldn't be
    // visible" (`X5` p. 209), so switching 3D on with no lights set up gives
    // the one default light rather than a flat object and a puzzled user.
    return {Light()};
}

QJsonObject Effects3D::toJson() const
{
    QJsonObject o;
    if (on)
        o[QStringLiteral("on")] = true;
    if (instant)
        o[QStringLiteral("instant")] = true;
    o[QStringLiteral("depth")] = store(depth);
    o[QStringLiteral("blur")] = store(blur);
    if (!linked)
        o[QStringLiteral("linked")] = false;
    if (bevel != Bevel::Round)
        o[QStringLiteral("bevel")] = bevelToken(bevel);
    if (lathe != Lathe::None)
        o[QStringLiteral("lathe")] = latheToken(lathe);
    if (surface != Surface3D::None)
        o[QStringLiteral("surface")] = surfaceToken(surface);
    if (surface == Surface3D::BumpFunction || surface == Surface3D::PatternFunction)
        o[QStringLiteral("function")] = functionToken(function);
    if (!map.isEmpty())
        o[QStringLiteral("map")] = map;
    if (!same(mapScale, 100.0))
        o[QStringLiteral("mapScale")] = store(mapScale);
    if (!lights.isEmpty()) {
        QJsonArray a;
        for (const Light &l : lights)
            a.append(l.toJson());
        o[QStringLiteral("lights")] = a;
    }
    if (!same(ambient, 0.3))
        o[QStringLiteral("ambient")] = store(ambient);
    if (!same(diffuse, 0.6))
        o[QStringLiteral("diffuse")] = store(diffuse);
    if (!same(specular, 0.4))
        o[QStringLiteral("specular")] = store(specular);
    if (!same(gloss, 0.5))
        o[QStringLiteral("gloss")] = store(gloss);
    if (!qFuzzyIsNull(transparency))
        o[QStringLiteral("transparency")] = store(transparency);
    if (!qFuzzyIsNull(edgeTransparency))
        o[QStringLiteral("edgeTransparency")] = store(edgeTransparency);
    if (!qFuzzyIsNull(reflection))
        o[QStringLiteral("reflection")] = store(reflection);
    if (!qFuzzyIsNull(rotateX))
        o[QStringLiteral("rotateX")] = store(rotateX);
    if (!qFuzzyIsNull(rotateY))
        o[QStringLiteral("rotateY")] = store(rotateY);
    if (!qFuzzyIsNull(rotateZ))
        o[QStringLiteral("rotateZ")] = store(rotateZ);
    return o;
}

Effects3D Effects3D::fromJson(const QJsonObject &o)
{
    Effects3D e;
    e.on = o.value(QStringLiteral("on")).toBool();
    e.instant = o.value(QStringLiteral("instant")).toBool();
    e.depth = std::max(0.0, o.value(QStringLiteral("depth")).toDouble(6.0));
    e.blur = std::clamp(o.value(QStringLiteral("blur")).toDouble(20.0), 0.0, 100.0);
    e.linked = o.value(QStringLiteral("linked")).toBool(true);
    e.bevel = o.contains(QStringLiteral("bevel"))
        ? bevelFromToken(o.value(QStringLiteral("bevel")).toString())
        : Bevel::Round;
    e.lathe = latheFromToken(o.value(QStringLiteral("lathe")).toString());
    e.surface = surfaceFromToken(o.value(QStringLiteral("surface")).toString());
    e.function = functionFromToken(o.value(QStringLiteral("function")).toString());
    e.map = o.value(QStringLiteral("map")).toString();
    e.mapScale = o.value(QStringLiteral("mapScale")).toDouble(100.0);
    const QJsonArray lights = o.value(QStringLiteral("lights")).toArray();
    for (const QJsonValue &v : lights)
        e.lights.append(Light::fromJson(v.toObject()));
    e.ambient = std::clamp(o.value(QStringLiteral("ambient")).toDouble(0.3), 0.0, 1.0);
    e.diffuse = std::clamp(o.value(QStringLiteral("diffuse")).toDouble(0.6), 0.0, 1.0);
    e.specular = std::clamp(o.value(QStringLiteral("specular")).toDouble(0.4), 0.0, 1.0);
    e.gloss = std::clamp(o.value(QStringLiteral("gloss")).toDouble(0.5), 0.0, 1.0);
    e.transparency = std::clamp(o.value(QStringLiteral("transparency")).toDouble(), 0.0, 1.0);
    e.edgeTransparency =
        std::clamp(o.value(QStringLiteral("edgeTransparency")).toDouble(), 0.0, 1.0);
    e.reflection = std::clamp(o.value(QStringLiteral("reflection")).toDouble(), 0.0, 1.0);
    e.rotateX = o.value(QStringLiteral("rotateX")).toDouble();
    e.rotateY = o.value(QStringLiteral("rotateY")).toDouble();
    e.rotateZ = o.value(QStringLiteral("rotateZ")).toDouble();
    return e;
}

bool Effects3D::operator==(const Effects3D &o) const
{
    if (lights.size() != o.lights.size())
        return false;
    for (int i = 0; i < lights.size(); ++i)
        if (!(lights[i] == o.lights[i]))
            return false;
    return on == o.on && instant == o.instant && same(depth, o.depth) && same(blur, o.blur)
        && linked == o.linked && bevel == o.bevel && lathe == o.lathe
        && surface == o.surface && function == o.function && map == o.map
        && same(mapScale, o.mapScale) && same(ambient, o.ambient)
        && same(diffuse, o.diffuse) && same(specular, o.specular) && same(gloss, o.gloss)
        && same(transparency, o.transparency)
        && same(edgeTransparency, o.edgeTransparency) && same(reflection, o.reflection)
        && same(rotateX, o.rotateX) && same(rotateY, o.rotateY) && same(rotateZ, o.rotateZ);
}

// ---------------------------------------------------------------- effects

bool Effects::isActive() const
{
    if (!on)
        return false;
    for (const Effect &e : twoD)
        if (e.on)
            return true;
    return threeD.isSet();
}

const Effect *Effects::effect(EffectKind kind) const
{
    for (const Effect &e : twoD)
        if (e.kind == kind)
            return &e;
    return nullptr;
}

Effect *Effects::effect(EffectKind kind)
{
    for (Effect &e : twoD)
        if (e.kind == kind)
            return &e;
    return nullptr;
}

Effect &Effects::add(EffectKind kind)
{
    if (Effect *existing = effect(kind))
        return *existing;
    twoD.append(Effect::defaults(kind));
    return twoD.last();
}

void Effects::set(const Effect &effect)
{
    for (Effect &e : twoD) {
        if (e.kind == effect.kind) {
            e = effect;
            return;
        }
    }
    twoD.append(effect);
}

bool Effects::remove(EffectKind kind)
{
    for (int i = 0; i < twoD.size(); ++i) {
        if (twoD[i].kind == kind) {
            twoD.removeAt(i);
            return true;
        }
    }
    return false;
}

QVector<Ink::Colour> Effects::colours() const
{
    QVector<Ink::Colour> out;
    for (const Effect &e : twoD) {
        if (e.colour.isSet())
            out.append(e.colour);
        for (const Ink::Stop &s : e.fill.stops)
            if (s.colour.isSet())
                out.append(s.colour);
    }
    for (const Light &l : threeD.lights)
        if (l.colour.isSet())
            out.append(l.colour);
    return out;
}

int Effects::replaceColour(const Ink::Colour &from, const Ink::Colour &to)
{
    int changed = 0;
    for (Effect &e : twoD) {
        if (e.colour == from) {
            e.colour = to;
            ++changed;
        }
        for (Ink::Stop &s : e.fill.stops) {
            if (s.colour == from) {
                s.colour = to;
                ++changed;
            }
        }
    }
    for (Light &l : threeD.lights) {
        if (l.colour == from) {
            l.colour = to;
            ++changed;
        }
    }
    return changed;
}

QJsonObject Effects::toJson() const
{
    QJsonObject o;
    if (!on)
        o[QStringLiteral("on")] = false;
    if (!twoD.isEmpty()) {
        QJsonArray a;
        for (const Effect &e : twoD)
            a.append(e.toJson());
        o[QStringLiteral("effects")] = a;
    }
    if (threeD.isSet())
        o[QStringLiteral("threeD")] = threeD.toJson();
    return o;
}

Effects Effects::fromJson(const QJsonObject &o)
{
    Effects e;
    e.on = o.value(QStringLiteral("on")).toBool(true);
    const QJsonArray effects = o.value(QStringLiteral("effects")).toArray();
    for (const QJsonValue &v : effects)
        e.twoD.append(Effect::fromJson(v.toObject()));
    if (o.contains(QStringLiteral("threeD")))
        e.threeD = Effects3D::fromJson(o.value(QStringLiteral("threeD")).toObject());
    return e;
}

bool Effects::operator==(const Effects &o) const
{
    if (on != o.on || twoD.size() != o.twoD.size())
        return false;
    for (int i = 0; i < twoD.size(); ++i)
        if (!(twoD[i] == o.twoD[i]))
            return false;
    return threeD == o.threeD;
}

// ------------------------------------------------------------ text effects

QVector<TextEffect> allTextEffects()
{
    return {TextEffect::None,  TextEffect::Echo,   TextEffect::Hollow,
            TextEffect::Splice, TextEffect::Neon,  TextEffect::Glitch,
            TextEffect::BackgroundBox};
}

QString textEffectName(TextEffect look)
{
    switch (look) {
    case TextEffect::None:
        return QStringLiteral("None");
    case TextEffect::Echo:
        return QStringLiteral("Echo");
    case TextEffect::Hollow:
        return QStringLiteral("Hollow");
    case TextEffect::Splice:
        return QStringLiteral("Splice");
    case TextEffect::Neon:
        return QStringLiteral("Neon");
    case TextEffect::Glitch:
        return QStringLiteral("Glitch");
    case TextEffect::BackgroundBox:
        return QStringLiteral("Background Box");
    case TextEffect::Custom:
        return QStringLiteral("Custom");
    }
    return QStringLiteral("None");
}

QVector<Effect> textEffect(TextEffect look, const Ink::Colour &ink)
{
    const Ink::Colour text = ink.isSet() ? ink : Ink::Colour::defaultInk();

    // Hollow is the letters' own coverage made invisible, which keeps the
    // mask every other effect is drawn from, and an outline round it in the
    // text's colour. Colour Fill at 0% is the existing effect that does the
    // first half, so both halves still show in the dialog.
    const auto knockOut = [] {
        Effect e = Effect::defaults(EffectKind::ColourFill);
        e.opacity = 0.0;
        return e;
    };
    const auto outline = [&text] {
        Effect e = Effect::defaults(EffectKind::Outline);
        e.colour = text;
        e.size = 1.5;
        return e;
    };
    const auto hardShadow = [](const Ink::Colour &colour, double dx, double dy,
                               double opacity) {
        Effect e = Effect::defaults(EffectKind::DropShadow);
        e.colour = colour;
        e.opacity = opacity;
        e.blur = 0.0;
        e.offsetX = dx;
        e.offsetY = dy;
        return e;
    };

    switch (look) {
    case TextEffect::None:
    case TextEffect::Custom:
        return {};
    case TextEffect::Echo: {
        // Three copies of the text in its own colour, each further away and
        // fainter: 75%, 50%, 25%.
        Effect e = hardShadow(text, 3.0, 3.0, 0.75);
        e.copies = 3;
        return {e};
    }
    case TextEffect::Hollow:
        return {knockOut(), outline()};
    case TextEffect::Splice:
        // The outline, and a solid copy offset from it that shows through the
        // hollow letters.
        return {knockOut(), outline(),
                hardShadow(Ink::Colour::rgb(0.25, 0.75, 0.95), 3.0, 3.0, 1.0)};
    case TextEffect::Neon: {
        // A pale core and a glow in the colour. Text in black or a grey has
        // no colour to glow in, so it glows pink.
        const QColor seen = text.rgbApproximation();
        const Ink::Colour tube = seen.hsvSaturationF() < 0.2
            ? Ink::Colour::rgb(1.0, 0.25, 0.75)
            : text;
        Effect core = Effect::defaults(EffectKind::ColourFill);
        core.colour = tube.withTint(70);
        Effect glow = Effect::defaults(EffectKind::OuterGlow);
        glow.colour = tube;
        glow.opacity = 0.95;
        glow.size = 3.0;
        glow.blur = 8.0;
        return {core, glow};
    }
    case TextEffect::Glitch: {
        // Two colour channels slipped sideways: a cyan copy out to the right
        // and a magenta edge cut into the left of each letter.
        Effect cut = Effect::defaults(EffectKind::InnerShadow);
        cut.colour = Ink::Colour::rgb(1.0, 0.0, 0.6);
        cut.opacity = 1.0;
        cut.blur = 0.0;
        cut.offsetX = 2.0;
        cut.offsetY = 0.0;
        return {hardShadow(Ink::Colour::rgb(0.0, 0.9, 1.0), 2.0, 0.0, 1.0), cut};
    }
    case TextEffect::BackgroundBox:
        return {Effect::defaults(EffectKind::BackgroundBox)};
    }
    return {};
}

void applyTextEffect(Effects &effects, TextEffect look, const Ink::Colour &ink)
{
    effects.twoD = textEffect(look, ink);
    effects.on = true;
}

TextEffect textEffectOf(const Effects &effects)
{
    QSet<int> on;
    const Effect *shadow = nullptr;
    const Effect *fill = nullptr;
    for (const Effect &e : effects.twoD) {
        if (!e.on)
            continue;
        on.insert(int(e.kind));
        if (e.kind == EffectKind::DropShadow)
            shadow = &e;
        if (e.kind == EffectKind::ColourFill)
            fill = &e;
    }
    if (on.isEmpty())
        return TextEffect::None;
    const auto only = [&on](std::initializer_list<EffectKind> kinds) {
        QSet<int> want;
        for (EffectKind k : kinds)
            want.insert(int(k));
        return on == want;
    };
    using K = EffectKind;
    const bool knockedOut = fill && fill->opacity <= 0.0;
    if (only({K::DropShadow}))
        return shadow->copies > 1 ? TextEffect::Echo : TextEffect::Custom;
    if (only({K::ColourFill, K::Outline}))
        return knockedOut ? TextEffect::Hollow : TextEffect::Custom;
    if (only({K::ColourFill, K::Outline, K::DropShadow}))
        return knockedOut ? TextEffect::Splice : TextEffect::Custom;
    if (only({K::ColourFill, K::OuterGlow}))
        return knockedOut ? TextEffect::Custom : TextEffect::Neon;
    if (only({K::DropShadow, K::InnerShadow}))
        return TextEffect::Glitch;
    if (only({K::BackgroundBox}))
        return TextEffect::BackgroundBox;
    return TextEffect::Custom;
}

} // namespace Doc
