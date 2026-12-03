#include "ObjectStyle.h"

#include "Publication.h"

namespace Doc {

bool ObjectStyle::applyTo(PageObject &object) const
{
    bool changed = false;
    if (hasFill && object.fill != fill) {
        object.fill = fill;
        changed = true;
    }
    if (hasLine && object.line != line) {
        object.line = line;
        changed = true;
    }
    if (hasTransparency && object.transparency != transparency) {
        object.transparency = transparency;
        changed = true;
    }
    if (hasEffects && object.effects != effects) {
        object.effects = effects;
        changed = true;
    }
    if (hasBorder && object.border != border) {
        object.border = border;
        changed = true;
    }
    if (object.objectStyle != name) {
        object.objectStyle = name;
        changed = true;
    }
    return changed;
}

ObjectStyle ObjectStyle::fromObject(const QString &name, const PageObject &object,
                                    const QString &category)
{
    ObjectStyle s;
    s.name = name;
    s.category = category.isEmpty() ? QStringLiteral("My Styles") : category;
    // Every attribute the object actually has. An attribute it has not got is
    // excluded rather than included as "none": a style saved off a shape with
    // no border should not take the border off everything it is applied to.
    s.hasFill = object.fill.isSet();
    s.fill = object.fill;
    s.hasLine = object.line.isSet();
    s.line = object.line;
    s.hasTransparency = object.transparency.isSet();
    s.transparency = object.transparency;
    s.hasEffects = object.effects.isSet();
    s.effects = object.effects;
    s.hasBorder = object.border.isSet();
    s.border = object.border;
    return s;
}

QJsonObject ObjectStyle::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("name")] = name;
    if (!category.isEmpty())
        o[QStringLiteral("category")] = category;
    if (hasFill)
        o[QStringLiteral("fill")] = fill.toJson();
    if (hasLine)
        o[QStringLiteral("line")] = line.toJson();
    if (hasTransparency)
        o[QStringLiteral("transparency")] = transparency.toJson();
    if (hasEffects)
        o[QStringLiteral("effects")] = effects.toJson();
    if (hasBorder)
        o[QStringLiteral("border")] = border.toJson();
    return o;
}

ObjectStyle ObjectStyle::fromJson(const QJsonObject &o)
{
    ObjectStyle s;
    s.name = o.value(QStringLiteral("name")).toString();
    s.category = o.value(QStringLiteral("category")).toString();
    // The presence of the key *is* the include flag, which is what makes a
    // saved style say exactly what it carries.
    if (o.contains(QStringLiteral("fill"))) {
        s.hasFill = true;
        s.fill = Ink::Fill::fromJson(o.value(QStringLiteral("fill")));
    }
    if (o.contains(QStringLiteral("line"))) {
        s.hasLine = true;
        s.line = Ink::Stroke::fromJson(o.value(QStringLiteral("line")));
    }
    if (o.contains(QStringLiteral("transparency"))) {
        s.hasTransparency = true;
        s.transparency =
            Ink::Transparency::fromJson(o.value(QStringLiteral("transparency")).toObject());
    }
    if (o.contains(QStringLiteral("effects"))) {
        s.hasEffects = true;
        s.effects = Effects::fromJson(o.value(QStringLiteral("effects")).toObject());
    }
    if (o.contains(QStringLiteral("border"))) {
        s.hasBorder = true;
        s.border = Ink::Border::fromJson(o.value(QStringLiteral("border")).toObject());
    }
    return s;
}

bool ObjectStyle::operator==(const ObjectStyle &o) const
{
    return name == o.name && category == o.category && hasFill == o.hasFill
        && hasLine == o.hasLine && hasTransparency == o.hasTransparency
        && hasEffects == o.hasEffects && hasBorder == o.hasBorder && fill == o.fill
        && line == o.line && transparency == o.transparency && effects == o.effects
        && border == o.border;
}

QStringList presetStyleCategories()
{
    return {QStringLiteral("Shadows"), QStringLiteral("Glows"),  QStringLiteral("Bevels"),
            QStringLiteral("Blurs"),   QStringLiteral("Edges"),  QStringLiteral("Materials"),
            QStringLiteral("3D"),      QStringLiteral("My Styles")};
}

QVector<ObjectStyle> presetObjectStyles()
{
    QVector<ObjectStyle> out;

    /** A style of one or more 2D effects. */
    const auto effectStyle = [&out](const char *category, const char *name,
                                    const QVector<Effect> &effects) {
        ObjectStyle s;
        s.category = QString::fromLatin1(category);
        s.name = QString::fromLatin1(name);
        s.hasEffects = true;
        s.effects.twoD = effects;
        out.append(s);
    };
    const auto tweak = [](EffectKind kind, double blur, double opacity, double offset = 0,
                          double size = 0, const Ink::Colour &colour = Ink::Colour::none()) {
        Effect e = Effect::defaults(kind);
        e.blur = blur;
        e.opacity = opacity;
        if (!qFuzzyIsNull(offset)) {
            e.offsetX = offset;
            e.offsetY = offset;
        }
        if (!qFuzzyIsNull(size))
            e.size = size;
        if (colour.isSet())
            e.colour = colour;
        return e;
    };

    // --- Shadows ---
    effectStyle("Shadows", "Soft Shadow",
                {tweak(EffectKind::DropShadow, 8, 0.45, 4)});
    effectStyle("Shadows", "Hard Shadow",
                {tweak(EffectKind::DropShadow, 0, 0.7, 6)});
    effectStyle("Shadows", "Long Shadow",
                {tweak(EffectKind::DropShadow, 3, 0.35, 18)});
    effectStyle("Shadows", "Inner Shadow",
                {tweak(EffectKind::InnerShadow, 5, 0.55, 3)});
    {
        // A floating object: a soft shadow cast on the page rather than
        // behind the object, which is a skewed shadow squashed flat.
        Effect e = Effect::defaults(EffectKind::DropShadow);
        e.skewed = true;
        e.blur = 10;
        e.opacity = 0.35;
        e.offsetX = 0;
        e.offsetY = 8;
        e.scaleY = 30;
        effectStyle("Shadows", "Floating", {e});
    }

    // --- Glows ---
    effectStyle("Glows", "Warm Glow",
                {tweak(EffectKind::OuterGlow, 9, 0.8, 0, 9,
                       Ink::Colour::rgb(1.0, 0.78, 0.3))});
    effectStyle("Glows", "Cool Glow",
                {tweak(EffectKind::OuterGlow, 9, 0.8, 0, 9,
                       Ink::Colour::rgb(0.4, 0.78, 1.0))});
    effectStyle("Glows", "Halo",
                {tweak(EffectKind::OuterGlow, 16, 0.6, 0, 16, Ink::Colour::rgb(1, 1, 1))});
    effectStyle("Glows", "Inner Glow",
                {tweak(EffectKind::InnerGlow, 7, 0.8, 0, 7,
                       Ink::Colour::rgb(1.0, 1.0, 0.85))});

    // --- Bevels ---
    effectStyle("Bevels", "Round Bevel", {tweak(EffectKind::InnerBevel, 3, 0.8, 0, 6)});
    effectStyle("Bevels", "Deep Bevel", {tweak(EffectKind::InnerBevel, 2, 0.9, 0, 12)});
    effectStyle("Bevels", "Outer Bevel", {tweak(EffectKind::OuterBevel, 3, 0.8, 0, 6)});
    effectStyle("Bevels", "Emboss", {tweak(EffectKind::Emboss, 2, 0.7, 0, 5)});
    effectStyle("Bevels", "Pillow Emboss", {tweak(EffectKind::PillowEmboss, 3, 0.7, 0, 5)});

    // --- Blurs ---
    effectStyle("Blurs", "Soft Blur", {tweak(EffectKind::GaussianBlur, 4, 1.0)});
    effectStyle("Blurs", "Heavy Blur", {tweak(EffectKind::GaussianBlur, 12, 1.0)});
    {
        Effect e = Effect::defaults(EffectKind::MotionBlur);
        e.blur = 10;
        e.angle = 0;
        effectStyle("Blurs", "Motion", {e});
    }
    effectStyle("Blurs", "Zoom", {tweak(EffectKind::ZoomBlur, 10, 1.0)});
    effectStyle("Blurs", "Spin", {tweak(EffectKind::RadialBlur, 10, 1.0)});

    // --- Edges ---
    effectStyle("Edges", "Feathered", {tweak(EffectKind::Feather, 8, 1.0, 0, 8)});
    {
        Effect e = Effect::defaults(EffectKind::Outline);
        e.size = 3;
        e.colour = Ink::Colour::cmykPercent(0, 0, 0, 100);
        effectStyle("Edges", "Outlined", {e});
    }
    {
        Effect e = Effect::defaults(EffectKind::Outline);
        e.size = 8;
        e.colour = Ink::Colour::rgb(1, 1, 1);
        effectStyle("Edges", "Thick White Outline", {e});
    }
    effectStyle("Edges", "Reflected", {Effect::defaults(EffectKind::Reflection)});

    // --- Materials: a fill and a 3D surface together, which is what makes
    //     them materials rather than effects (`X5` p. 208: "none of these 3D
    //     effects will do anything to an unfilled object").
    const auto material = [&out](const char *name, const Ink::Fill &fill,
                                 Surface3D surface, Function3D function, double depth,
                                 double blur, double specular, double gloss) {
        ObjectStyle s;
        s.category = QStringLiteral("Materials");
        s.name = QString::fromLatin1(name);
        s.hasFill = true;
        s.fill = fill;
        s.hasEffects = true;
        s.effects.threeD.on = true;
        s.effects.threeD.surface = surface;
        s.effects.threeD.function = function;
        s.effects.threeD.depth = depth;
        s.effects.threeD.blur = blur;
        s.effects.threeD.specular = specular;
        s.effects.threeD.gloss = gloss;
        out.append(s);
    };
    material("Brushed Metal",
             Ink::Fill::gradient(Ink::FillType::Linear, Ink::Colour::grey(0.25),
                                 Ink::Colour::grey(0.55)),
             Surface3D::BumpFunction, Function3D::Waves, 2.0, 10.0, 0.8, 0.8);
    material("Glass",
             Ink::Fill::gradient(Ink::FillType::Linear, Ink::Colour::rgb(0.85, 0.93, 0.97),
                                 Ink::Colour::rgb(0.55, 0.75, 0.85)),
             Surface3D::BumpFunction, Function3D::Sine, 4.0, 45.0, 0.95, 0.95);
    material("Stone", Ink::Fill::solid(Ink::Colour::cmykPercent(10, 8, 12, 35)),
             Surface3D::BumpFunction, Function3D::Crumple, 6.0, 25.0, 0.2, 0.2);
    material("Wood",
             Ink::Fill::gradient(Ink::FillType::Linear, Ink::Colour::cmykPercent(20, 55, 80, 20),
                                 Ink::Colour::cmykPercent(15, 45, 70, 10)),
             Surface3D::BumpFunction, Function3D::Marble, 3.0, 20.0, 0.3, 0.4);
    material("Weave", Ink::Fill::solid(Ink::Colour::cmykPercent(35, 20, 10, 5)),
             Surface3D::BumpFunction, Function3D::Weave, 3.0, 15.0, 0.25, 0.3);
    material("Brickwork", Ink::Fill::solid(Ink::Colour::cmykPercent(15, 70, 70, 10)),
             Surface3D::BumpFunction, Function3D::Bricks, 5.0, 12.0, 0.15, 0.2);

    // --- 3D: Instant 3D, which is the same machinery applied from the bar.
    const auto instant = [&out](const char *name, Bevel bevel, Lathe lathe, double depth,
                                double blur) {
        ObjectStyle s;
        s.category = QStringLiteral("3D");
        s.name = QString::fromLatin1(name);
        s.hasEffects = true;
        s.effects.threeD.instant = true;
        s.effects.threeD.bevel = bevel;
        s.effects.threeD.lathe = lathe;
        s.effects.threeD.depth = depth;
        s.effects.threeD.blur = blur;
        out.append(s);
    };
    instant("Round Edge", Bevel::Round, Lathe::None, 6, 20);
    instant("Chiselled", Bevel::Chisel, Lathe::None, 8, 5);
    instant("Soft Dome", Bevel::Soft, Lathe::None, 14, 40);
    instant("Stepped", Bevel::Steps, Lathe::None, 10, 10);
    instant("Turned Bead", Bevel::Round, Lathe::Bead, 12, 25);
    instant("Cork", Bevel::Chamfer, Lathe::Cork, 10, 15);
    return out;
}

} // namespace Doc
