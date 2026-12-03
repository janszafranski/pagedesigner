#include "Fill.h"

#include <QJsonArray>
#include <QtMath>

#include <algorithm>

namespace Ink {
namespace {

double store(double v)
{
    return qRound(v * 1e6) / 1e6;
}

bool same(double a, double b)
{
    return std::abs(a - b) < 5e-7;
}

QJsonArray pathToJson(const QVector<QPointF> &path)
{
    QJsonArray out;
    for (const QPointF &p : path) {
        out.append(store(p.x()));
        out.append(store(p.y()));
    }
    return out;
}

QVector<QPointF> pathFromJson(const QJsonArray &a)
{
    QVector<QPointF> out;
    for (int i = 0; i + 1 < a.size(); i += 2)
        out.append(QPointF(a.at(i).toDouble(), a.at(i + 1).toDouble()));
    return out;
}

bool pathsEqual(const QVector<QPointF> &a, const QVector<QPointF> &b)
{
    if (a.size() != b.size())
        return false;
    for (int i = 0; i < a.size(); ++i)
        if (!same(a[i].x(), b[i].x()) || !same(a[i].y(), b[i].y()))
            return false;
    return true;
}

} // namespace

// ------------------------------------------------------------- fill types

QString fillTypeToken(FillType type)
{
    switch (type) {
    case FillType::None:
        return QStringLiteral("none");
    case FillType::Solid:
        return QStringLiteral("solid");
    case FillType::Linear:
        return QStringLiteral("linear");
    case FillType::Radial:
        return QStringLiteral("radial");
    case FillType::Conical:
        return QStringLiteral("conical");
    case FillType::Ellipse:
        return QStringLiteral("ellipse");
    case FillType::Square:
        return QStringLiteral("square");
    case FillType::ThreeColour:
        return QStringLiteral("three-colour");
    case FillType::FourColour:
        return QStringLiteral("four-colour");
    case FillType::Plasma:
        return QStringLiteral("plasma");
    case FillType::Bitmap:
        return QStringLiteral("bitmap");
    }
    return QStringLiteral("none");
}

FillType fillTypeFromToken(const QString &token, bool *ok)
{
    static const QHash<QString, FillType> table = {
        {QStringLiteral("none"), FillType::None},
        {QStringLiteral("solid"), FillType::Solid},
        {QStringLiteral("linear"), FillType::Linear},
        {QStringLiteral("radial"), FillType::Radial},
        {QStringLiteral("conical"), FillType::Conical},
        {QStringLiteral("ellipse"), FillType::Ellipse},
        {QStringLiteral("square"), FillType::Square},
        {QStringLiteral("three-colour"), FillType::ThreeColour},
        {QStringLiteral("four-colour"), FillType::FourColour},
        {QStringLiteral("plasma"), FillType::Plasma},
        {QStringLiteral("bitmap"), FillType::Bitmap},
    };
    const auto at = table.constFind(token);
    if (ok)
        *ok = at != table.constEnd();
    return at == table.constEnd() ? FillType::None : *at;
}

QString fillTypeName(FillType type)
{
    switch (type) {
    case FillType::None:
        return QStringLiteral("None");
    case FillType::Solid:
        return QStringLiteral("Solid");
    case FillType::Linear:
        return QStringLiteral("Linear");
    case FillType::Radial:
        return QStringLiteral("Radial");
    case FillType::Conical:
        return QStringLiteral("Conical");
    case FillType::Ellipse:
        return QStringLiteral("Ellipse");
    case FillType::Square:
        return QStringLiteral("Square");
    case FillType::ThreeColour:
        return QStringLiteral("Three Colour");
    case FillType::FourColour:
        return QStringLiteral("Four Colour");
    case FillType::Plasma:
        return QStringLiteral("Plasma");
    case FillType::Bitmap:
        return QStringLiteral("Bitmap");
    }
    return QStringLiteral("None");
}

bool isGradient(FillType type)
{
    switch (type) {
    case FillType::Linear:
    case FillType::Radial:
    case FillType::Conical:
    case FillType::Ellipse:
    case FillType::Square:
    case FillType::ThreeColour:
    case FillType::FourColour:
    case FillType::Plasma:
        return true;
    case FillType::None:
    case FillType::Solid:
    case FillType::Bitmap:
        return false;
    }
    return false;
}

int handleCount(FillType type)
{
    switch (type) {
    case FillType::None:
    case FillType::Solid:
        return 0;
    case FillType::Linear:
    case FillType::Radial:
    case FillType::Conical:
    case FillType::Plasma:
        return 2;
    case FillType::Ellipse:
    case FillType::Square:
    case FillType::Bitmap:
    case FillType::ThreeColour:
        return 3;
    case FillType::FourColour:
        return 4;
    }
    return 0;
}

int keyColourCount(FillType type)
{
    switch (type) {
    case FillType::None:
    case FillType::Bitmap:
        return 0;
    case FillType::Solid:
        return 1;
    case FillType::ThreeColour:
        return 3;
    case FillType::FourColour:
        return 4;
    default:
        return 2;
    }
}

QString repeatToken(Repeat repeat)
{
    switch (repeat) {
    case Repeat::None:
        return QStringLiteral("none");
    case Repeat::Tile:
        return QStringLiteral("tile");
    case Repeat::Mirror:
        return QStringLiteral("mirror");
    case Repeat::Pad:
        return QStringLiteral("pad");
    }
    return QStringLiteral("tile");
}

Repeat repeatFromToken(const QString &token)
{
    if (token == QLatin1String("none"))
        return Repeat::None;
    if (token == QLatin1String("mirror"))
        return Repeat::Mirror;
    if (token == QLatin1String("pad"))
        return Repeat::Pad;
    return Repeat::Tile;
}

QString blendModeToken(BlendMode mode)
{
    switch (mode) {
    case BlendMode::Normal:
        return QStringLiteral("normal");
    case BlendMode::Multiply:
        return QStringLiteral("multiply");
    case BlendMode::Screen:
        return QStringLiteral("screen");
    case BlendMode::Overlay:
        return QStringLiteral("overlay");
    case BlendMode::Darken:
        return QStringLiteral("darken");
    case BlendMode::Lighten:
        return QStringLiteral("lighten");
    case BlendMode::Difference:
        return QStringLiteral("difference");
    case BlendMode::Hue:
        return QStringLiteral("hue");
    case BlendMode::Saturation:
        return QStringLiteral("saturation");
    case BlendMode::Colour:
        return QStringLiteral("colour");
    case BlendMode::Luminosity:
        return QStringLiteral("luminosity");
    }
    return QStringLiteral("normal");
}

BlendMode blendModeFromToken(const QString &token)
{
    static const QHash<QString, BlendMode> table = {
        {QStringLiteral("normal"), BlendMode::Normal},
        {QStringLiteral("multiply"), BlendMode::Multiply},
        {QStringLiteral("screen"), BlendMode::Screen},
        {QStringLiteral("overlay"), BlendMode::Overlay},
        {QStringLiteral("darken"), BlendMode::Darken},
        {QStringLiteral("lighten"), BlendMode::Lighten},
        {QStringLiteral("difference"), BlendMode::Difference},
        {QStringLiteral("hue"), BlendMode::Hue},
        {QStringLiteral("saturation"), BlendMode::Saturation},
        {QStringLiteral("colour"), BlendMode::Colour},
        {QStringLiteral("luminosity"), BlendMode::Luminosity},
    };
    return table.value(token, BlendMode::Normal);
}

QString blendModeName(BlendMode mode)
{
    switch (mode) {
    case BlendMode::Normal:
        return QStringLiteral("Normal");
    case BlendMode::Multiply:
        return QStringLiteral("Multiply");
    case BlendMode::Screen:
        return QStringLiteral("Screen");
    case BlendMode::Overlay:
        return QStringLiteral("Overlay");
    case BlendMode::Darken:
        return QStringLiteral("Darken");
    case BlendMode::Lighten:
        return QStringLiteral("Lighten");
    case BlendMode::Difference:
        return QStringLiteral("Difference");
    case BlendMode::Hue:
        return QStringLiteral("Hue");
    case BlendMode::Saturation:
        return QStringLiteral("Saturation");
    case BlendMode::Colour:
        return QStringLiteral("Colour");
    case BlendMode::Luminosity:
        return QStringLiteral("Luminosity");
    }
    return QStringLiteral("Normal");
}

// ------------------------------------------------------------------- stops

QJsonObject Stop::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("at")] = store(at);
    o[QStringLiteral("colour")] = colour.toJson();
    return o;
}

Stop Stop::fromJson(const QJsonObject &o)
{
    Stop s;
    s.at = std::clamp(o.value(QStringLiteral("at")).toDouble(), 0.0, 1.0);
    s.colour = Colour::fromJson(o.value(QStringLiteral("colour")));
    return s;
}

bool Stop::operator==(const Stop &o) const
{
    return same(at, o.at) && colour == o.colour;
}

QJsonObject OpacityStop::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("at")] = store(at);
    o[QStringLiteral("opacity")] = store(opacity);
    return o;
}

OpacityStop OpacityStop::fromJson(const QJsonObject &o)
{
    OpacityStop s;
    s.at = std::clamp(o.value(QStringLiteral("at")).toDouble(), 0.0, 1.0);
    s.opacity = std::clamp(o.value(QStringLiteral("opacity")).toDouble(), 0.0, 1.0);
    return s;
}

bool OpacityStop::operator==(const OpacityStop &o) const
{
    return same(at, o.at) && same(opacity, o.opacity);
}

// -------------------------------------------------------------------- fill

QVector<QPointF> Fill::defaultPath(FillType type)
{
    // The default paths, in the unit box. A linear fill runs down the object
    // because that is the one a drop shadow, a sky and a panel heading all
    // want; the radial family starts at the centre.
    switch (type) {
    case FillType::None:
    case FillType::Solid:
        return {};
    case FillType::Linear:
        return {QPointF(0, 0), QPointF(0, 1)};
    case FillType::Conical:
    case FillType::Plasma:
        return {QPointF(0.5, 0.5), QPointF(1, 0.5)};
    case FillType::Radial:
        return {QPointF(0.5, 0.5), QPointF(1, 0.5)};
    case FillType::Ellipse:
    case FillType::Square:
    case FillType::Bitmap:
        return {QPointF(0.5, 0.5), QPointF(1, 0.5), QPointF(0.5, 1)};
    case FillType::ThreeColour:
        return {QPointF(0, 0), QPointF(1, 0), QPointF(0.5, 1)};
    case FillType::FourColour:
        return {QPointF(0, 0), QPointF(1, 0), QPointF(1, 1), QPointF(0, 1)};
    }
    return {};
}

QVector<QPointF> Fill::effectivePath() const
{
    const int wanted = handleCount(type);
    if (path.size() == wanted)
        return path;
    QVector<QPointF> out = defaultPath(type);
    // A path that is the wrong length — a type changed under it, or a
    // hand-edited file — keeps the handles it has and takes the defaults for
    // the rest, so dragging one handle and then changing the type does not
    // throw the drag away.
    for (int i = 0; i < out.size() && i < path.size(); ++i)
        out[i] = path[i];
    return out;
}

Colour Fill::colour() const
{
    return stops.isEmpty() ? Colour::none() : stops.first().colour;
}

void Fill::setColour(const Colour &colour)
{
    if (stops.isEmpty())
        stops.append(Stop{0.0, colour});
    else
        stops.first().colour = colour;
}

Colour Fill::endColour() const
{
    return stops.isEmpty() ? Colour::none() : stops.last().colour;
}

void Fill::setEndColour(const Colour &colour)
{
    if (stops.size() < 2)
        stops.append(Stop{1.0, colour});
    else
        stops.last().colour = colour;
}

void Fill::normalise()
{
    std::stable_sort(stops.begin(), stops.end(),
                     [](const Stop &a, const Stop &b) { return a.at < b.at; });
    const int wanted = keyColourCount(type);
    if (wanted == 0) {
        if (type == FillType::None)
            stops.clear();
        return;
    }
    while (stops.size() < wanted) {
        // A gradient short of a stop grades to white, which is what X9's Fill
        // tool does when it is dragged across an object (`X9` p. 102,
        // "grading from the object's current colour to monochrome white"). A
        // fill with no colour at all starts from black, because a fill that
        // was asked for and drew nothing would read as a bug.
        if (stops.isEmpty())
            stops.append(Stop{0.0, Colour::grey(1.0)});
        else
            stops.append(Stop{1.0, Colour::grey(0.0)});
    }
    // The corner fills take exactly their own number: a fifth key colour has
    // no handle to live on.
    if ((type == FillType::ThreeColour || type == FillType::FourColour)
        && stops.size() > wanted)
        stops.resize(wanted);
    if (type == FillType::Solid && stops.size() > 1)
        stops.resize(1);
    if (!stops.isEmpty()) {
        stops.first().at = 0.0;
        if (stops.size() > 1 && isGradient(type) && type != FillType::ThreeColour
            && type != FillType::FourColour)
            stops.last().at = 1.0;
    }
}

void Fill::reverse()
{
    QVector<Stop> flipped;
    flipped.reserve(stops.size());
    for (int i = stops.size() - 1; i >= 0; --i)
        flipped.append(Stop{1.0 - stops[i].at, stops[i].colour});
    stops = flipped;
    normalise();
}

int Fill::addStop(double at)
{
    const double where = std::clamp(at, 0.0, 1.0);
    Stop s{where, colourAt(where)};
    stops.append(s);
    normalise();
    for (int i = 0; i < stops.size(); ++i)
        if (same(stops[i].at, where))
            return i;
    return stops.size() - 1;
}

bool Fill::removeStop(int index)
{
    if (index < 0 || index >= stops.size() || stops.size() <= keyColourCount(type))
        return false;
    stops.removeAt(index);
    normalise();
    return true;
}

Colour Fill::colourAt(double t) const
{
    if (stops.isEmpty())
        return Colour::none();
    const double where = std::clamp(t, 0.0, 1.0);
    if (stops.size() == 1 || where <= stops.first().at)
        return stops.first().colour;
    if (where >= stops.last().at)
        return stops.last().colour;

    for (int i = 1; i < stops.size(); ++i) {
        if (where > stops[i].at)
            continue;
        const Stop &a = stops[i - 1];
        const Stop &b = stops[i];
        const double span = b.at - a.at;
        const double f = span < 1e-9 ? 0.0 : (where - a.at) / span;

        // Two tints of one ink interpolate as that ink — a gradient from 20%
        // to 80% of a spot colour prints on one plate, and flattening it to
        // RGB here would lose exactly what the pipeline is for. The same goes
        // for two tints of one scheme slot.
        if (a.colour.space == b.colour.space && a.colour.isNamed()
            && ((a.colour.space == Space::Spot && a.colour.spot == b.colour.spot)
                || (a.colour.space == Space::Scheme && a.colour.slot == b.colour.slot))) {
            Colour out = a.colour;
            out.tint = a.colour.tint + (b.colour.tint - a.colour.tint) * f;
            out.alpha = a.colour.alpha + (b.colour.alpha - a.colour.alpha) * f;
            return out;
        }
        // Two colours in one space interpolate channel by channel, in that
        // space: a CMYK gradient is a gradient of ink.
        if (a.colour.space == b.colour.space && !a.colour.isNamed()) {
            const Colour from = a.colour.tinted();
            const Colour to = b.colour.tinted();
            Colour out = from;
            const int n = channelCount(from.space);
            for (int ch = 0; ch < n; ++ch)
                out.ch[ch] = from.ch[ch] + (to.ch[ch] - from.ch[ch]) * f;
            out.alpha = from.alpha + (to.alpha - from.alpha) * f;
            out.tint = 0;
            return out;
        }
        // Mixed spaces: the interpolation has to happen somewhere both can be
        // expressed, and that is RGB. It is the one lossy step in the model
        // and it only happens where the document itself asked for a gradient
        // between two different kinds of colour.
        const QColor from = a.colour.rgbApproximation();
        const QColor to = b.colour.rgbApproximation();
        return Colour::rgb(from.redF() + (to.redF() - from.redF()) * f,
                           from.greenF() + (to.greenF() - from.greenF()) * f,
                           from.blueF() + (to.blueF() - from.blueF()) * f,
                           from.alphaF() + (to.alphaF() - from.alphaF()) * f);
    }
    return stops.last().colour;
}

Fill Fill::solid(const Colour &colour)
{
    Fill f;
    if (!colour.isSet())
        return f;
    f.type = FillType::Solid;
    f.stops.append(Stop{0.0, colour});
    return f;
}

Fill Fill::solidRgb(const QColor &colour)
{
    return solid(Colour::fromQColor(colour));
}

Fill Fill::none()
{
    return Fill();
}

Fill Fill::gradient(FillType type, const Colour &from, const Colour &to)
{
    Fill f;
    f.type = type;
    f.stops.append(Stop{0.0, from});
    f.stops.append(Stop{1.0, to});
    f.normalise();
    return f;
}

Fill Fill::automatic(const Colour &colour, bool toWhite)
{
    // `X9` p. 101: a gradient that blends from the current colour to white or
    // black. "To white" is the colour at a tint of 100 and "to black" at
    // −100, which keeps the far end in the same space as the near one — an
    // automatic gradient on a CMYK fill stays CMYK.
    return gradient(FillType::Linear, colour, colour.withTint(toWhite ? 100 : -100).tinted());
}

Fill Fill::bitmapFill(const QString &bitmap)
{
    Fill f;
    f.type = FillType::Bitmap;
    f.bitmap = bitmap;
    return f;
}

QJsonObject Fill::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("type")] = fillTypeToken(type);
    if (!stops.isEmpty()) {
        // A solid fill writes one colour rather than a one-entry stop list:
        // it is the commonest thing in any publication and `"colour": {…}` is
        // what a person reading the file expects to see.
        if (type == FillType::Solid) {
            o[QStringLiteral("colour")] = stops.first().colour.toJson();
        } else {
            QJsonArray a;
            for (const Stop &s : stops)
                a.append(s.toJson());
            o[QStringLiteral("stops")] = a;
        }
    }
    if (!path.isEmpty())
        o[QStringLiteral("path")] = pathToJson(path);
    if (!bitmap.isEmpty())
        o[QStringLiteral("bitmap")] = bitmap;
    if (!qFuzzyCompare(scale, 100.0))
        o[QStringLiteral("scale")] = store(scale);
    if (!qFuzzyIsNull(rotation))
        o[QStringLiteral("rotation")] = store(rotation);
    if (repeat != Repeat::Tile)
        o[QStringLiteral("repeat")] = repeatToken(repeat);
    return o;
}

Fill Fill::fromJson(const QJsonValue &v)
{
    // A string is a version 1 or 2 file's fill — "#rrggbb" or "none" — and
    // becomes a solid fill of that colour. That is the whole of the migration
    // for the commonest case, and it is why the key did not have to change
    // name when the model did.
    if (v.isString())
        return solid(Colour::fromJson(v));
    if (!v.isObject())
        return Fill();

    const QJsonObject o = v.toObject();
    Fill f;
    bool ok = false;
    f.type = fillTypeFromToken(o.value(QStringLiteral("type")).toString(), &ok);
    if (!ok)
        return Fill();
    if (o.contains(QStringLiteral("colour")))
        f.stops.append(Stop{0.0, Colour::fromJson(o.value(QStringLiteral("colour")))});
    const QJsonArray stops = o.value(QStringLiteral("stops")).toArray();
    for (const QJsonValue &s : stops)
        f.stops.append(Stop::fromJson(s.toObject()));
    f.path = pathFromJson(o.value(QStringLiteral("path")).toArray());
    f.bitmap = o.value(QStringLiteral("bitmap")).toString();
    f.scale = o.contains(QStringLiteral("scale"))
        ? std::clamp(o.value(QStringLiteral("scale")).toDouble(), 1.0, 10000.0)
        : 100.0;
    f.rotation = o.value(QStringLiteral("rotation")).toDouble();
    f.repeat = o.contains(QStringLiteral("repeat"))
        ? repeatFromToken(o.value(QStringLiteral("repeat")).toString())
        : Repeat::Tile;
    f.normalise();
    return f;
}

bool Fill::operator==(const Fill &o) const
{
    return type == o.type && stops == o.stops && pathsEqual(path, o.path)
        && bitmap == o.bitmap && same(scale, o.scale) && same(rotation, o.rotation)
        && repeat == o.repeat;
}

// ----------------------------------------------------------- transparency

double Transparency::opacity() const
{
    return stops.isEmpty() ? 1.0 : stops.first().opacity;
}

void Transparency::setOpacity(double opacity)
{
    if (stops.isEmpty())
        stops.append(OpacityStop{0.0, std::clamp(opacity, 0.0, 1.0)});
    else
        stops.first().opacity = std::clamp(opacity, 0.0, 1.0);
}

double Transparency::endOpacity() const
{
    return stops.isEmpty() ? 1.0 : stops.last().opacity;
}

void Transparency::setEndOpacity(double opacity)
{
    if (stops.size() < 2)
        stops.append(OpacityStop{1.0, std::clamp(opacity, 0.0, 1.0)});
    else
        stops.last().opacity = std::clamp(opacity, 0.0, 1.0);
}

QVector<QPointF> Transparency::effectivePath() const
{
    const int wanted = handleCount(type);
    if (path.size() == wanted)
        return path;
    QVector<QPointF> out = Fill::defaultPath(type);
    for (int i = 0; i < out.size() && i < path.size(); ++i)
        out[i] = path[i];
    return out;
}

void Transparency::normalise()
{
    std::stable_sort(stops.begin(), stops.end(),
                     [](const OpacityStop &a, const OpacityStop &b) { return a.at < b.at; });
    const int wanted = keyColourCount(type);
    if (wanted == 0) {
        if (type == FillType::None)
            stops.clear();
        return;
    }
    while (stops.size() < wanted) {
        // A gradient transparency that has lost a stop fades to clear, which
        // is §9.27's default end opacity of 0%.
        const double at = stops.isEmpty() ? 0.0 : 1.0;
        stops.append(OpacityStop{at, stops.isEmpty() ? 1.0 : 0.0});
    }
    if ((type == FillType::ThreeColour || type == FillType::FourColour)
        && stops.size() > wanted)
        stops.resize(wanted);
    if (type == FillType::Solid && stops.size() > 1)
        stops.resize(1);
    if (!stops.isEmpty()) {
        stops.first().at = 0.0;
        if (stops.size() > 1 && isGradient(type) && type != FillType::ThreeColour
            && type != FillType::FourColour)
            stops.last().at = 1.0;
    }
}

void Transparency::reverse()
{
    QVector<OpacityStop> flipped;
    flipped.reserve(stops.size());
    for (int i = stops.size() - 1; i >= 0; --i)
        flipped.append(OpacityStop{1.0 - stops[i].at, stops[i].opacity});
    stops = flipped;
    normalise();
}

int Transparency::addStop(double at)
{
    const double where = std::clamp(at, 0.0, 1.0);
    stops.append(OpacityStop{where, opacityAt(where)});
    normalise();
    for (int i = 0; i < stops.size(); ++i)
        if (same(stops[i].at, where))
            return i;
    return stops.size() - 1;
}

bool Transparency::removeStop(int index)
{
    if (index < 0 || index >= stops.size() || stops.size() <= keyColourCount(type))
        return false;
    stops.removeAt(index);
    normalise();
    return true;
}

double Transparency::opacityAt(double t) const
{
    if (stops.isEmpty())
        return 1.0;
    const double where = std::clamp(t, 0.0, 1.0);
    if (stops.size() == 1 || where <= stops.first().at)
        return stops.first().opacity;
    if (where >= stops.last().at)
        return stops.last().opacity;
    for (int i = 1; i < stops.size(); ++i) {
        if (where > stops[i].at)
            continue;
        const double span = stops[i].at - stops[i - 1].at;
        const double f = span < 1e-9 ? 0.0 : (where - stops[i - 1].at) / span;
        return stops[i - 1].opacity + (stops[i].opacity - stops[i - 1].opacity) * f;
    }
    return stops.last().opacity;
}

Transparency Transparency::solid(double opacity)
{
    Transparency t;
    t.type = FillType::Solid;
    t.stops.append(OpacityStop{0.0, std::clamp(opacity, 0.0, 1.0)});
    return t;
}

Transparency Transparency::gradient(FillType type, double from, double to)
{
    Transparency t;
    t.type = type;
    t.stops.append(OpacityStop{0.0, std::clamp(from, 0.0, 1.0)});
    t.stops.append(OpacityStop{1.0, std::clamp(to, 0.0, 1.0)});
    t.normalise();
    return t;
}

Transparency Transparency::bitmapTransparency(const QString &bitmap)
{
    Transparency t;
    t.type = FillType::Bitmap;
    t.bitmap = bitmap;
    return t;
}

QJsonObject Transparency::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("type")] = fillTypeToken(type);
    if (!stops.isEmpty()) {
        if (type == FillType::Solid) {
            o[QStringLiteral("opacity")] = store(stops.first().opacity);
        } else {
            QJsonArray a;
            for (const OpacityStop &s : stops)
                a.append(s.toJson());
            o[QStringLiteral("stops")] = a;
        }
    }
    if (!path.isEmpty())
        o[QStringLiteral("path")] = pathToJson(path);
    if (!bitmap.isEmpty())
        o[QStringLiteral("bitmap")] = bitmap;
    if (!qFuzzyCompare(scale, 100.0))
        o[QStringLiteral("scale")] = store(scale);
    if (!qFuzzyIsNull(rotation))
        o[QStringLiteral("rotation")] = store(rotation);
    if (repeat != Repeat::Tile)
        o[QStringLiteral("repeat")] = repeatToken(repeat);
    if (blend != BlendMode::Normal)
        o[QStringLiteral("blend")] = blendModeToken(blend);
    return o;
}

Transparency Transparency::fromJson(const QJsonObject &o)
{
    Transparency t;
    bool ok = false;
    t.type = fillTypeFromToken(o.value(QStringLiteral("type")).toString(), &ok);
    if (!ok)
        t.type = FillType::None;
    if (o.contains(QStringLiteral("opacity")))
        t.stops.append(OpacityStop{0.0, std::clamp(o.value(QStringLiteral("opacity")).toDouble(),
                                                   0.0, 1.0)});
    const QJsonArray stops = o.value(QStringLiteral("stops")).toArray();
    for (const QJsonValue &s : stops)
        t.stops.append(OpacityStop::fromJson(s.toObject()));
    t.path = pathFromJson(o.value(QStringLiteral("path")).toArray());
    t.bitmap = o.value(QStringLiteral("bitmap")).toString();
    t.scale = o.contains(QStringLiteral("scale"))
        ? std::clamp(o.value(QStringLiteral("scale")).toDouble(), 1.0, 10000.0)
        : 100.0;
    t.rotation = o.value(QStringLiteral("rotation")).toDouble();
    t.repeat = o.contains(QStringLiteral("repeat"))
        ? repeatFromToken(o.value(QStringLiteral("repeat")).toString())
        : Repeat::Tile;
    t.blend = blendModeFromToken(o.value(QStringLiteral("blend")).toString());
    t.normalise();
    return t;
}

bool Transparency::operator==(const Transparency &o) const
{
    return type == o.type && stops == o.stops && pathsEqual(path, o.path)
        && bitmap == o.bitmap && same(scale, o.scale) && same(rotation, o.rotation)
        && repeat == o.repeat && blend == o.blend;
}

// ------------------------------------------------------------ line styles

QString lineStyleToken(LineStyle style)
{
    switch (style) {
    case LineStyle::None:
        return QStringLiteral("none");
    case LineStyle::Single:
        return QStringLiteral("single");
    case LineStyle::Calligraphic:
        return QStringLiteral("calligraphic");
    case LineStyle::Dash:
        return QStringLiteral("dash");
    case LineStyle::DashLong:
        return QStringLiteral("dash-long");
    case LineStyle::DashDot:
        return QStringLiteral("dash-dot");
    case LineStyle::DashDotDot:
        return QStringLiteral("dash-dot-dot");
    case LineStyle::DashFine:
        return QStringLiteral("dash-fine");
    case LineStyle::Double:
        return QStringLiteral("double");
    case LineStyle::DoubleThickThin:
        return QStringLiteral("double-thick-thin");
    case LineStyle::DoubleThinThick:
        return QStringLiteral("double-thin-thick");
    }
    return QStringLiteral("single");
}

LineStyle lineStyleFromToken(const QString &token, bool *ok)
{
    static const QHash<QString, LineStyle> table = {
        {QStringLiteral("none"), LineStyle::None},
        {QStringLiteral("single"), LineStyle::Single},
        {QStringLiteral("calligraphic"), LineStyle::Calligraphic},
        {QStringLiteral("dash"), LineStyle::Dash},
        {QStringLiteral("dash-long"), LineStyle::DashLong},
        {QStringLiteral("dash-dot"), LineStyle::DashDot},
        {QStringLiteral("dash-dot-dot"), LineStyle::DashDotDot},
        {QStringLiteral("dash-fine"), LineStyle::DashFine},
        {QStringLiteral("double"), LineStyle::Double},
        {QStringLiteral("double-thick-thin"), LineStyle::DoubleThickThin},
        {QStringLiteral("double-thin-thick"), LineStyle::DoubleThinThick},
    };
    const auto at = table.constFind(token);
    if (ok)
        *ok = at != table.constEnd();
    return at == table.constEnd() ? LineStyle::Single : *at;
}

QString lineStyleName(LineStyle style)
{
    switch (style) {
    case LineStyle::None:
        return QStringLiteral("None");
    case LineStyle::Single:
        return QStringLiteral("Single");
    case LineStyle::Calligraphic:
        return QStringLiteral("Calligraphic");
    case LineStyle::Dash:
        return QStringLiteral("Dashed");
    case LineStyle::DashLong:
        return QStringLiteral("Long Dashed");
    case LineStyle::DashDot:
        return QStringLiteral("Dash Dot");
    case LineStyle::DashDotDot:
        return QStringLiteral("Dash Dot Dot");
    case LineStyle::DashFine:
        return QStringLiteral("Fine Dashed");
    case LineStyle::Double:
        return QStringLiteral("Double");
    case LineStyle::DoubleThickThin:
        return QStringLiteral("Thick and Thin");
    case LineStyle::DoubleThinThick:
        return QStringLiteral("Thin and Thick");
    }
    return QStringLiteral("Single");
}

QVector<double> dashPattern(LineStyle style)
{
    // In units of the line width, which is what Qt's setDashPattern() takes —
    // so a dash pattern scales with the line rather than becoming a dotted
    // line at 4pt and a chain at 12pt.
    switch (style) {
    case LineStyle::Dash:
        return {4, 3};
    case LineStyle::DashLong:
        return {8, 4};
    case LineStyle::DashDot:
        return {6, 3, 1, 3};
    case LineStyle::DashDotDot:
        return {6, 3, 1, 3, 1, 3};
    case LineStyle::DashFine:
        return {1, 2};
    default:
        return {};
    }
}

bool isDouble(LineStyle style)
{
    return style == LineStyle::Double || style == LineStyle::DoubleThickThin
        || style == LineStyle::DoubleThinThick;
}

// ---------------------------------------------------------------- endings

QString endingToken(Ending ending)
{
    switch (ending) {
    case Ending::None:
        return QStringLiteral("none");
    case Ending::Arrow:
        return QStringLiteral("arrow");
    case Ending::ArrowOpen:
        return QStringLiteral("arrow-open");
    case Ending::ArrowConcave:
        return QStringLiteral("arrow-concave");
    case Ending::Triangle:
        return QStringLiteral("triangle");
    case Ending::TriangleHollow:
        return QStringLiteral("triangle-hollow");
    case Ending::Diamond:
        return QStringLiteral("diamond");
    case Ending::DiamondHollow:
        return QStringLiteral("diamond-hollow");
    case Ending::Circle:
        return QStringLiteral("circle");
    case Ending::CircleHollow:
        return QStringLiteral("circle-hollow");
    case Ending::Square:
        return QStringLiteral("square");
    case Ending::Bar:
        return QStringLiteral("bar");
    case Ending::Quill:
        return QStringLiteral("quill");
    case Ending::Fork:
        return QStringLiteral("fork");
    }
    return QStringLiteral("none");
}

Ending endingFromToken(const QString &token, bool *ok)
{
    static QHash<QString, Ending> table;
    if (table.isEmpty())
        for (Ending e : allEndings())
            table.insert(endingToken(e), e);
    const auto at = table.constFind(token);
    if (ok)
        *ok = at != table.constEnd();
    return at == table.constEnd() ? Ending::None : *at;
}

QString endingName(Ending ending)
{
    switch (ending) {
    case Ending::None:
        return QStringLiteral("None");
    case Ending::Arrow:
        return QStringLiteral("Arrow");
    case Ending::ArrowOpen:
        return QStringLiteral("Open Arrow");
    case Ending::ArrowConcave:
        return QStringLiteral("Concave Arrow");
    case Ending::Triangle:
        return QStringLiteral("Triangle");
    case Ending::TriangleHollow:
        return QStringLiteral("Hollow Triangle");
    case Ending::Diamond:
        return QStringLiteral("Diamond");
    case Ending::DiamondHollow:
        return QStringLiteral("Hollow Diamond");
    case Ending::Circle:
        return QStringLiteral("Circle");
    case Ending::CircleHollow:
        return QStringLiteral("Hollow Circle");
    case Ending::Square:
        return QStringLiteral("Square");
    case Ending::Bar:
        return QStringLiteral("Bar");
    case Ending::Quill:
        return QStringLiteral("Quill");
    case Ending::Fork:
        return QStringLiteral("Fork");
    }
    return QStringLiteral("None");
}

QVector<Ending> allEndings()
{
    return {Ending::None,     Ending::Arrow,          Ending::ArrowOpen,
            Ending::ArrowConcave, Ending::Triangle,   Ending::TriangleHollow,
            Ending::Diamond,  Ending::DiamondHollow,  Ending::Circle,
            Ending::CircleHollow, Ending::Square,     Ending::Bar,
            Ending::Quill,    Ending::Fork};
}

QString strokeAlignmentToken(StrokeAlignment alignment)
{
    switch (alignment) {
    case StrokeAlignment::Inside:
        return QStringLiteral("inside");
    case StrokeAlignment::Centre:
        return QStringLiteral("centre");
    case StrokeAlignment::Outside:
        return QStringLiteral("outside");
    }
    return QStringLiteral("centre");
}

StrokeAlignment strokeAlignmentFromToken(const QString &token)
{
    if (token == QLatin1String("inside"))
        return StrokeAlignment::Inside;
    if (token == QLatin1String("outside"))
        return StrokeAlignment::Outside;
    return StrokeAlignment::Centre;
}

// ------------------------------------------------------------------ stroke

double Stroke::effectiveWidth(double dotsPerPoint) const
{
    if (hairline)
        return dotsPerPoint > 0 ? 1.0 / dotsPerPoint : 0.1;
    return width;
}

Stroke Stroke::none()
{
    Stroke s;
    s.style = LineStyle::None;
    s.width = 0;
    return s;
}

Stroke Stroke::solid(const Colour &colour, double width)
{
    Stroke s;
    s.fill = Fill::solid(colour);
    s.width = width;
    return s;
}

Stroke Stroke::solidRgb(const QColor &colour, double width)
{
    return solid(Colour::fromQColor(colour), width);
}

QJsonObject Stroke::toJson() const
{
    QJsonObject o;
    if (fill.isSet())
        o[QStringLiteral("fill")] = fill.toJson();
    o[QStringLiteral("width")] = store(width);
    if (hairline)
        o[QStringLiteral("hairline")] = true;
    if (style != LineStyle::Single)
        o[QStringLiteral("style")] = lineStyleToken(style);
    if (cap != Qt::FlatCap)
        o[QStringLiteral("cap")] = cap == Qt::RoundCap ? QStringLiteral("round")
                                                       : QStringLiteral("square");
    if (join != Qt::MiterJoin)
        o[QStringLiteral("join")] = join == Qt::RoundJoin ? QStringLiteral("round")
                                                          : QStringLiteral("bevel");
    if (!qFuzzyCompare(mitreLimit, 4.0))
        o[QStringLiteral("mitreLimit")] = store(mitreLimit);
    if (alignment != StrokeAlignment::Centre)
        o[QStringLiteral("alignment")] = strokeAlignmentToken(alignment);
    if (startEnding != Ending::None)
        o[QStringLiteral("startEnding")] = endingToken(startEnding);
    if (endEnding != Ending::None)
        o[QStringLiteral("endEnding")] = endingToken(endEnding);
    if (!qFuzzyCompare(endingScale, 100.0))
        o[QStringLiteral("endingScale")] = store(endingScale);
    if (!qFuzzyCompare(calligraphicAngle, 45.0))
        o[QStringLiteral("calligraphicAngle")] = store(calligraphicAngle);
    if (transparency.isSet())
        o[QStringLiteral("transparency")] = transparency.toJson();
    return o;
}

Stroke Stroke::fromJson(const QJsonValue &v)
{
    Stroke s;
    // A string is a version 1 or 2 file's line colour. Its width came from a
    // separate `lineWidth` key, which the object reader puts in afterwards —
    // see PageObject::fromJson().
    if (v.isString()) {
        s.fill = Fill::solid(Colour::fromJson(v));
        if (s.fill.isNone())
            return none();
        return s;
    }
    if (!v.isObject())
        return none();

    const QJsonObject o = v.toObject();
    s.fill = Fill::fromJson(o.value(QStringLiteral("fill")));
    s.width = o.contains(QStringLiteral("width"))
        ? std::max(0.0, o.value(QStringLiteral("width")).toDouble())
        : 1.0;
    s.hairline = o.value(QStringLiteral("hairline")).toBool();
    s.style = lineStyleFromToken(o.value(QStringLiteral("style")).toString(QStringLiteral("single")));
    const QString cap = o.value(QStringLiteral("cap")).toString();
    s.cap = cap == QLatin1String("round") ? Qt::RoundCap
                                          : (cap == QLatin1String("square") ? Qt::SquareCap
                                                                            : Qt::FlatCap);
    const QString join = o.value(QStringLiteral("join")).toString();
    s.join = join == QLatin1String("round") ? Qt::RoundJoin
                                            : (join == QLatin1String("bevel") ? Qt::BevelJoin
                                                                              : Qt::MiterJoin);
    s.mitreLimit = o.contains(QStringLiteral("mitreLimit"))
        ? std::clamp(o.value(QStringLiteral("mitreLimit")).toDouble(), 1.0, 20.0)
        : 4.0;
    s.alignment = strokeAlignmentFromToken(o.value(QStringLiteral("alignment")).toString());
    s.startEnding = endingFromToken(o.value(QStringLiteral("startEnding")).toString());
    s.endEnding = endingFromToken(o.value(QStringLiteral("endEnding")).toString());
    s.endingScale = o.contains(QStringLiteral("endingScale"))
        ? std::clamp(o.value(QStringLiteral("endingScale")).toDouble(), 10.0, 400.0)
        : 100.0;
    s.calligraphicAngle = o.contains(QStringLiteral("calligraphicAngle"))
        ? std::clamp(o.value(QStringLiteral("calligraphicAngle")).toDouble(), 0.0, 180.0)
        : 45.0;
    s.transparency =
        Transparency::fromJson(o.value(QStringLiteral("transparency")).toObject());
    return s;
}

bool Stroke::operator==(const Stroke &o) const
{
    return fill == o.fill && same(width, o.width) && hairline == o.hairline
        && style == o.style && cap == o.cap && join == o.join
        && same(mitreLimit, o.mitreLimit) && alignment == o.alignment
        && startEnding == o.startEnding && endEnding == o.endEnding
        && same(endingScale, o.endingScale)
        && same(calligraphicAngle, o.calligraphicAngle) && transparency == o.transparency;
}

// ------------------------------------------------------------------ border

QJsonObject Border::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("name")] = name;
    o[QStringLiteral("width")] = store(width);
    if (!left)
        o[QStringLiteral("left")] = false;
    if (!right)
        o[QStringLiteral("right")] = false;
    if (!top)
        o[QStringLiteral("top")] = false;
    if (!bottom)
        o[QStringLiteral("bottom")] = false;
    if (stretch)
        o[QStringLiteral("stretch")] = true;
    if (alignment != StrokeAlignment::Outside)
        o[QStringLiteral("alignment")] = strokeAlignmentToken(alignment);
    if (behindContents)
        o[QStringLiteral("behindContents")] = true;
    if (!scaleWithObject)
        o[QStringLiteral("scaleWithObject")] = false;
    if (colour.isSet())
        o[QStringLiteral("colour")] = colour.toJson();
    return o;
}

Border Border::fromJson(const QJsonObject &o)
{
    Border b;
    b.name = o.value(QStringLiteral("name")).toString();
    b.width = o.contains(QStringLiteral("width"))
        ? std::max(0.0, o.value(QStringLiteral("width")).toDouble())
        : 12.0;
    b.left = o.value(QStringLiteral("left")).toBool(true);
    b.right = o.value(QStringLiteral("right")).toBool(true);
    b.top = o.value(QStringLiteral("top")).toBool(true);
    b.bottom = o.value(QStringLiteral("bottom")).toBool(true);
    b.stretch = o.value(QStringLiteral("stretch")).toBool();
    b.alignment = o.contains(QStringLiteral("alignment"))
        ? strokeAlignmentFromToken(o.value(QStringLiteral("alignment")).toString())
        : StrokeAlignment::Outside;
    b.behindContents = o.value(QStringLiteral("behindContents")).toBool();
    b.scaleWithObject = o.value(QStringLiteral("scaleWithObject")).toBool(true);
    b.colour = Colour::fromJson(o.value(QStringLiteral("colour")));
    return b;
}

bool Border::operator==(const Border &o) const
{
    return name == o.name && same(width, o.width) && left == o.left && right == o.right
        && top == o.top && bottom == o.bottom && stretch == o.stretch
        && alignment == o.alignment && behindContents == o.behindContents
        && scaleWithObject == o.scaleWithObject && colour == o.colour;
}

} // namespace Ink
