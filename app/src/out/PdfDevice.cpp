#include "PdfDevice.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QtMath>

#include <algorithm>

namespace Out {
namespace {

QByteArray num(double value)
{
    if (!std::isfinite(value))
        value = 0;
    if (qAbs(value - qRound(value)) < 1e-6 && qAbs(value) < 1e9)
        return QByteArray::number(qint64(qRound(value)));
    QByteArray out = QByteArray::number(value, 'f', 4);
    while (out.endsWith('0'))
        out.chop(1);
    if (out.endsWith('.'))
        out.chop(1);
    return out;
}

/** A transform as PDF's six-number `cm` operand. PDF and Qt agree on the
 *  order: a b c d e f against m11 m12 m21 m22 dx dy. */
QByteArray matrix(const QTransform &t)
{
    return num(t.m11()) + ' ' + num(t.m12()) + ' ' + num(t.m21()) + ' ' + num(t.m22())
        + ' ' + num(t.dx()) + ' ' + num(t.dy());
}

/** A painter path as PDF path operators. Closed subpaths are closed with `h`,
 *  which matters: a stroked rectangle left open draws three sides and a
 *  mitre that is not there. */
QByteArray pathOps(const QPainterPath &path)
{
    QByteArray out;
    int subpathStart = -1;
    for (int i = 0; i < path.elementCount(); ++i) {
        const QPainterPath::Element e = path.elementAt(i);
        switch (e.type) {
        case QPainterPath::MoveToElement:
            if (subpathStart >= 0) {
                const QPainterPath::Element start = path.elementAt(subpathStart);
                if (qAbs(start.x - path.elementAt(i - 1).x) < 1e-6
                    && qAbs(start.y - path.elementAt(i - 1).y) < 1e-6)
                    out += "h\n";
            }
            subpathStart = i;
            out += num(e.x) + ' ' + num(e.y) + " m\n";
            break;
        case QPainterPath::LineToElement:
            out += num(e.x) + ' ' + num(e.y) + " l\n";
            break;
        case QPainterPath::CurveToElement: {
            const QPainterPath::Element c1 = e;
            const QPainterPath::Element c2 = path.elementAt(i + 1);
            const QPainterPath::Element to = path.elementAt(i + 2);
            out += num(c1.x) + ' ' + num(c1.y) + ' ' + num(c2.x) + ' ' + num(c2.y) + ' '
                + num(to.x) + ' ' + num(to.y) + " c\n";
            i += 2;
            break;
        }
        case QPainterPath::CurveToDataElement:
            break;
        }
    }
    if (subpathStart >= 0 && path.elementCount() > 1) {
        const QPainterPath::Element start = path.elementAt(subpathStart);
        const QPainterPath::Element last = path.elementAt(path.elementCount() - 1);
        if (qAbs(start.x - last.x) < 1e-6 && qAbs(start.y - last.y) < 1e-6)
            out += "h\n";
    }
    return out;
}

/** PDF's name for a Qt composition mode, or an empty string for the ones PDF
 *  has no blend mode for (which are the Porter-Duff operators; they are not
 *  blend modes and nothing in a publication uses them). */
QString blendName(QPainter::CompositionMode mode)
{
    switch (mode) {
    case QPainter::CompositionMode_SourceOver: return QStringLiteral("Normal");
    case QPainter::CompositionMode_Multiply: return QStringLiteral("Multiply");
    case QPainter::CompositionMode_Screen: return QStringLiteral("Screen");
    case QPainter::CompositionMode_Overlay: return QStringLiteral("Overlay");
    case QPainter::CompositionMode_Darken: return QStringLiteral("Darken");
    case QPainter::CompositionMode_Lighten: return QStringLiteral("Lighten");
    case QPainter::CompositionMode_ColorDodge: return QStringLiteral("ColorDodge");
    case QPainter::CompositionMode_ColorBurn: return QStringLiteral("ColorBurn");
    case QPainter::CompositionMode_HardLight: return QStringLiteral("HardLight");
    case QPainter::CompositionMode_SoftLight: return QStringLiteral("SoftLight");
    case QPainter::CompositionMode_Difference: return QStringLiteral("Difference");
    case QPainter::CompositionMode_Exclusion: return QStringLiteral("Exclusion");
    default: return QString();
    }
}

} // namespace

// --------------------------------------------------------------- internals

class PdfEngine;

/** The device QPainter draws onto. One device unit is one dot at the
 *  builder's resolution, which is what makes a rasterised fallback come out at
 *  that resolution; the painter the builder hands out is pre-scaled so the
 *  caller still works in points. */
class PdfPaintDevice : public QPaintDevice
{
public:
    PdfPaintDevice(PdfEngine *engine, const QSizeF &points, int dpi)
        : m_engine(engine), m_points(points), m_dpi(dpi)
    {
    }

    QPaintEngine *paintEngine() const override;
    int devType() const override { return QInternal::Printer; }

    int metric(PaintDeviceMetric metric) const override
    {
        const double perPoint = m_dpi / 72.0;
        switch (metric) {
        case PdmWidth: return qMax(1, qRound(m_points.width() * perPoint));
        case PdmHeight: return qMax(1, qRound(m_points.height() * perPoint));
        case PdmWidthMM: return qRound(m_points.width() / 72.0 * 25.4);
        case PdmHeightMM: return qRound(m_points.height() / 72.0 * 25.4);
        case PdmNumColors: return INT_MAX;
        case PdmDepth: return 32;
        case PdmDpiX:
        case PdmDpiY:
        case PdmPhysicalDpiX:
        case PdmPhysicalDpiY: return m_dpi;
        case PdmDevicePixelRatio: return 1;
        case PdmDevicePixelRatioScaled: return 1 * QPaintDevice::devicePixelRatioFScale();
        case PdmDevicePixelRatioF_EncodedA:
        case PdmDevicePixelRatioF_EncodedB: return QPaintDevice::encodeMetricF(metric, 1.0);
        }
        return 0;
    }

private:
    PdfEngine *m_engine;
    QSizeF m_points;
    int m_dpi;
};

/** The one page being written: its content stream and the resources it names.
 *
 *  Resources are collected per page rather than shared across the file.
 *  A publication's pages rarely share an image, and a shared resource
 *  dictionary would mean every page's `/Resources` naming every image in the
 *  document — which is what makes some PDF writers' output slow to open. */
struct PageBuild
{
    PageGeometry geometry;
    QByteArray content;
    Pdf::Ref ref = 0;
    /** name -> object, per resource kind. */
    QHash<QString, Pdf::Ref> images;
    QHash<QString, Pdf::Ref> states;
    QHash<QString, Pdf::Ref> shadings;
    /** Spot ink colour spaces used on this page: resource name -> ink name. */
    QHash<QString, QString> separations;
    int nextName = 0;
    /** The structure element each MCID on this page belongs to, by MCID. */
    QVector<int> mcids;
};

struct PdfBuilder::Private
{
    QIODevice *device = nullptr;
    std::unique_ptr<Pdf::Writer> writer;
    ColourModel model = ColourModel::Cmyk;
    Ink::Context ink;
    Ink::SpotRegistry registry;
    int dpi = 300;
    int downsample = 0;
    int jpegQuality = 0;

    std::unique_ptr<PdfEngine> engine;
    std::unique_ptr<PdfPaintDevice> paintDevice;
    std::unique_ptr<QPainter> painter;
    PageBuild page;
    bool pageOpen = false;

    QVector<Pdf::Ref> pageRefs;
    QVector<PageGeometry> pageGeometries;
    /** One per finished page: its object, its content stream and its
     *  resources. The page dictionaries themselves are written at the end,
     *  because each needs the page tree's object number as its parent. */
    struct Finished
    {
        Pdf::Ref page = 0;
        Pdf::Ref content = 0;
        Pdf::Value resources;
    };
    QVector<Finished> pageContents;
    /** The spot colour space object per ink, shared across pages. */
    QHash<QString, Pdf::Ref> separationSpaces;
    bool transparency = false;
    QString error;

    // --- tagged PDF ------------------------------------------------------
    bool tagged = false;
    /** One child of a structure element: another element, a marked-content
     *  reference on a page, or an annotation. */
    struct Kid
    {
        int element = -1;
        Pdf::Ref page = 0;
        int mcid = -1;
        int annotationKey = -1;
    };
    struct Element
    {
        QString type;
        int parent = -1;
        QString alt;
        QString actualText;
        QString lang;
        QVector<Kid> kids;
    };
    QVector<Element> elements;
    /** Per finished page, what its MCIDs belong to — the parent tree. */
    QVector<QVector<int>> pageMcids;
    struct Annotation
    {
        int element = -1;
        int page = 0;
        Pdf::Ref ref = 0;
    };
    /** By `/StructParent` key, less the page count. */
    QVector<Annotation> annotations;
    enum class Open { None, Auto, Explicit };
    Open open = Open::None;

    /** Called before every painting operator: in a tagged file, paint with
     *  nothing open goes into an artifact. */
    void markPainting()
    {
        if (tagged && open == Open::None) {
            page.content += "/Artifact BMC\n";
            open = Open::Auto;
        }
    }
    void closeMarked()
    {
        if (open != Open::None)
            page.content += "EMC\n";
        open = Open::None;
    }
};

/** The engine. Every primitive is written inside its own `q … Q`, with the
 *  clip, the transform, the colours and the line attributes set from scratch.
 *
 *  That is deliberate. A state-diffing engine writes a third fewer bytes
 *  before compression and nothing at all after it, and buys that with the one
 *  class of bug nobody finds by looking: a page that is right until the object
 *  before it leaves something set. Flate removes the repetition; nothing
 *  removes the bug. */
class PdfEngine : public QPaintEngine
{
public:
    explicit PdfEngine(PdfBuilder::Private *owner)
        : QPaintEngine(PrimitiveTransform | PainterPaths | AlphaBlend | ConstantOpacity
                       | LinearGradientFill | RadialGradientFill | PixmapTransform
                       | BlendModes | PaintOutsidePaintEvent | Antialiasing),
          d(owner)
    {
    }

    bool begin(QPaintDevice *) override
    {
        m_clip = QPainterPath();
        m_clipped = false;
        return true;
    }

    bool end() override { return true; }

    Type type() const override { return QPaintEngine::User; }

    void updateState(const QPaintEngineState &state) override
    {
        const QPaintEngine::DirtyFlags flags = state.state();
        if (flags & DirtyTransform)
            m_transform = state.transform();
        if (flags & DirtyPen)
            m_pen = state.pen();
        if (flags & DirtyBrush)
            m_brush = state.brush();
        if (flags & DirtyBrushOrigin)
            m_brushOrigin = state.brushOrigin();
        if (flags & DirtyOpacity)
            m_opacity = state.opacity();
        if (flags & DirtyCompositionMode)
            m_composition = state.compositionMode();
        if (flags & (DirtyClipPath | DirtyClipRegion)) {
            // The clip is kept in device coordinates, which is the space the
            // page's base transform has already put the content stream in.
            // Qt's own PDF engine does the same thing with the same product.
            switch (state.clipOperation()) {
            case Qt::NoClip:
                m_clipped = false;
                m_clip = QPainterPath();
                break;
            case Qt::ReplaceClip:
                m_clipped = true;
                m_clip = (flags & DirtyClipPath)
                             ? state.clipPath() * state.transform()
                             : regionPath(state.clipRegion(), state.transform());
                break;
            case Qt::IntersectClip: {
                const QPainterPath incoming =
                    (flags & DirtyClipPath) ? state.clipPath() * state.transform()
                                            : regionPath(state.clipRegion(), state.transform());
                m_clip = m_clipped ? m_clip.intersected(incoming) : incoming;
                m_clipped = true;
                break;
            }
            }
        }
        if (flags & DirtyClipEnabled)
            m_clipEnabled = state.isClipEnabled();
    }

    void drawPath(const QPainterPath &path) override
    {
        const bool fills = m_brush.style() != Qt::NoBrush;
        const bool strokes = m_pen.style() != Qt::NoPen && m_pen.brush().style() != Qt::NoBrush;
        if (!fills && !strokes)
            return;

        d->markPainting();
        QByteArray &out = d->page.content;
        out += "q\n";
        writeClip(out);
        out += matrix(m_transform) + " cm\n";
        writeGraphicsState(out, fills, strokes);

        // A gradient fill is a shading pattern, and a shading is painted
        // through the path rather than with a colour: the path becomes the
        // clip and `sh` fills it.
        const bool shading = fills && isGradient(m_brush);
        if (shading) {
            out += "q\n" + pathOps(path);
            out += path.fillRule() == Qt::WindingFill ? "W n\n" : "W* n\n";
            out += '/' + shadingName(m_brush, path.boundingRect()).toLatin1() + " sh\nQ\n";
        } else if (fills) {
            writeFillColour(out, m_brush.color());
        }
        if (strokes)
            writeStrokeColour(out, m_pen.brush().color());

        if ((fills && !shading) || strokes) {
            out += pathOps(path);
            if (fills && !shading && strokes)
                out += path.fillRule() == Qt::WindingFill ? "B\n" : "B*\n";
            else if (fills && !shading)
                out += path.fillRule() == Qt::WindingFill ? "f\n" : "f*\n";
            else
                out += "S\n";
        }
        out += "Q\n";
    }

    void drawPolygon(const QPointF *points, int count, PolygonDrawMode mode) override
    {
        if (count < 2)
            return;
        QPainterPath path;
        path.moveTo(points[0]);
        for (int i = 1; i < count; ++i)
            path.lineTo(points[i]);
        if (mode != PolylineMode)
            path.closeSubpath();
        path.setFillRule(mode == WindingMode ? Qt::WindingFill : Qt::OddEvenFill);
        if (mode == PolylineMode) {
            const QBrush saved = m_brush;
            m_brush = QBrush(Qt::NoBrush);
            drawPath(path);
            m_brush = saved;
        } else {
            drawPath(path);
        }
    }

    void drawPixmap(const QRectF &rect, const QPixmap &pixmap, const QRectF &source) override
    {
        drawImage(rect, pixmap.toImage(), source, Qt::AutoColor);
    }

    void drawImage(const QRectF &rect, const QImage &image, const QRectF &source,
                   Qt::ImageConversionFlags) override
    {
        if (image.isNull() || rect.isEmpty())
            return;
        QImage part = source.isNull() || source == QRectF(image.rect())
                          ? image
                          : image.copy(source.toRect());
        if (part.isNull())
            return;

        const QString name = addImage(part, rect);
        if (name.isEmpty())
            return;

        d->markPainting();
        QByteArray &out = d->page.content;
        out += "q\n";
        writeClip(out);
        out += matrix(m_transform) + " cm\n";
        writeGraphicsState(out, true, false);
        // A PDF image is drawn into the unit square with its first row at the
        // top, so the matrix flips y — in a device space that is already y
        // down, that means a negative height and an origin at the foot.
        out += num(rect.width()) + " 0 0 " + num(-rect.height()) + ' ' + num(rect.left())
            + ' ' + num(rect.top() + rect.height()) + " cm\n";
        out += '/' + name.toLatin1() + " Do\nQ\n";
    }

private:
    static QPainterPath regionPath(const QRegion &region, const QTransform &transform)
    {
        QPainterPath path;
        for (const QRect &rect : region)
            path.addRect(rect);
        // A region comes in the painter's own coordinates, as a path does, and
        // goes through the transform the same way — Qt's own PDF engine does
        // too. QPainter turns a QRectF clip whose edges are whole numbers into
        // a region, so a page with no bleed and a size in whole points (US
        // Letter, a 400 pt square) came here, was taken as device dots, and
        // clipped the page to its top-left 72/150ths (JAN-1081).
        return transform.map(path);
    }

    static bool isGradient(const QBrush &brush)
    {
        return brush.style() == Qt::LinearGradientPattern
            || brush.style() == Qt::RadialGradientPattern;
    }

    void writeClip(QByteArray &out)
    {
        if (!m_clipped || !m_clipEnabled || m_clip.isEmpty())
            return;
        out += pathOps(m_clip);
        out += m_clip.fillRule() == Qt::WindingFill ? "W n\n" : "W* n\n";
    }

    /** The ExtGState for the current opacity and blend mode, and the line
     *  attributes. */
    void writeGraphicsState(QByteArray &out, bool fills, bool strokes)
    {
        const QString blend = blendName(m_composition);
        const double fillAlpha = m_opacity * (fills ? m_brush.color().alphaF() : 1.0);
        const double strokeAlpha = m_opacity * (strokes ? m_pen.brush().color().alphaF() : 1.0);
        if (fillAlpha < 0.999 || strokeAlpha < 0.999
            || (!blend.isEmpty() && blend != QLatin1String("Normal")))
            d->transparency = true;
        out += '/' + extGState(fillAlpha, strokeAlpha, blend).toLatin1() + " gs\n";

        if (!strokes)
            return;
        // A cosmetic pen is a hairline: one device dot, which in the page's
        // own space is however many points that is.
        double width = m_pen.widthF();
        if (m_pen.isCosmetic() || width <= 0)
            width = 72.0 / d->dpi;
        out += num(width) + " w\n";
        out += QByteArray::number(m_pen.capStyle() == Qt::RoundCap   ? 1
                                  : m_pen.capStyle() == Qt::SquareCap ? 2
                                                                      : 0)
            + " J\n";
        out += QByteArray::number(m_pen.joinStyle() == Qt::RoundJoin  ? 1
                                  : m_pen.joinStyle() == Qt::BevelJoin ? 2
                                                                       : 0)
            + " j\n";
        if (m_pen.joinStyle() == Qt::MiterJoin || m_pen.joinStyle() == Qt::SvgMiterJoin)
            out += num(qMax(1.0, m_pen.miterLimit())) + " M\n";
        if (m_pen.style() != Qt::SolidLine && !m_pen.dashPattern().isEmpty()) {
            QByteArray dashes = "[";
            const QList<qreal> pattern = m_pen.dashPattern();
            for (int i = 0; i < pattern.size(); ++i) {
                if (i)
                    dashes += ' ';
                dashes += num(pattern.at(i) * width);
            }
            dashes += "] " + num(m_pen.dashOffset() * width) + " d\n";
            out += dashes;
        } else {
            out += "[] 0 d\n";
        }
    }

    /** `c m y k k`, `r g b rg` or `g g` for a fill, choosing by what the
     *  colour actually is — and a `/Separation` space when the registry knows
     *  the colour stands for a spot ink. */
    void writeFillColour(QByteArray &out, const QColor &colour)
    {
        if (const Ink::SpotRegistry::Use *use = d->registry.lookup(colour)) {
            const QString space = separationSpace(use->ink);
            if (!space.isEmpty()) {
                out += '/' + space.toLatin1() + " cs " + num(use->coverage) + " scn\n";
                return;
            }
        }
        out += colourOps(colour, false);
    }

    void writeStrokeColour(QByteArray &out, const QColor &colour)
    {
        if (const Ink::SpotRegistry::Use *use = d->registry.lookup(colour)) {
            const QString space = separationSpace(use->ink);
            if (!space.isEmpty()) {
                out += '/' + space.toLatin1() + " CS " + num(use->coverage) + " SCN\n";
                return;
            }
        }
        out += colourOps(colour, true);
    }

    QByteArray colourOps(const QColor &colour, bool stroke) const
    {
        switch (d->model) {
        case ColourModel::Cmyk: {
            const QColor c = colour.spec() == QColor::Cmyk ? colour : colour.toCmyk();
            return num(c.cyanF()) + ' ' + num(c.magentaF()) + ' ' + num(c.yellowF()) + ' '
                + num(c.blackF()) + (stroke ? " K\n" : " k\n");
        }
        case ColourModel::Grey: {
            const QColor c = colour.toRgb();
            const double grey = qGray(c.rgb()) / 255.0;
            return num(grey) + (stroke ? " G\n" : " g\n");
        }
        case ColourModel::Rgb:
            break;
        }
        const QColor c = colour.toRgb();
        return num(c.redF()) + ' ' + num(c.greenF()) + ' ' + num(c.blueF())
            + (stroke ? " RG\n" : " rg\n");
    }

    /** The resource name for a `/Separation` space over @a ink, adding the
     *  object the first time it is asked for. */
    QString separationSpace(const QString &ink)
    {
        auto existing = d->page.separations.constBegin();
        for (; existing != d->page.separations.constEnd(); ++existing)
            if (existing.value() == ink)
                return existing.key();

        Pdf::Ref space = d->separationSpaces.value(ink);
        if (space == 0) {
            const Ink::Spot *spot = d->ink.palette ? d->ink.palette->ink(ink) : nullptr;
            // The tint transform: a one-input, four-output exponential
            // function from no ink to the ink's own alternate value. Type 2 is
            // exactly a ramp, which is what a tint of a solid ink is.
            Ink::Colour alternate = spot ? spot->alternate : Ink::Colour::grey(0.5);
            Ink::Context flat = d->ink;
            flat.spotsToProcess = true;
            flat.spots = nullptr;
            flat.preserveCmyk = true;
            const Ink::Separation separation = Ink::separate(alternate, flat);

            const Pdf::Ref function = d->writer->add(Pdf::dictionary({
                {QStringLiteral("FunctionType"), Pdf::integer(2)},
                {QStringLiteral("Domain"), Pdf::numbers({0, 1})},
                {QStringLiteral("C0"), Pdf::numbers({0, 0, 0, 0})},
                {QStringLiteral("C1"), Pdf::numbers({separation.process[0],
                                                     separation.process[1],
                                                     separation.process[2],
                                                     separation.process[3]})},
                {QStringLiteral("N"), Pdf::integer(1)},
            }));
            space = d->writer->add(Pdf::array({
                Pdf::name(QStringLiteral("Separation")),
                Pdf::name(ink),
                Pdf::name(QStringLiteral("DeviceCMYK")),
                Pdf::reference(function),
            }));
            d->separationSpaces.insert(ink, space);
        }
        const QString resourceName = QStringLiteral("Sep%1").arg(d->page.nextName++);
        d->page.separations.insert(resourceName, ink);
        pageSeparationRefs.insert(resourceName, space);
        return resourceName;
    }

    QString extGState(double fillAlpha, double strokeAlpha, const QString &blend)
    {
        const QString key = QStringLiteral("%1/%2/%3")
                                .arg(qRound(fillAlpha * 1000))
                                .arg(qRound(strokeAlpha * 1000))
                                .arg(blend);
        auto it = m_stateCache.constFind(key);
        if (it != m_stateCache.constEnd())
            return it.value();

        QList<QPair<QString, Pdf::Value>> entries{
            {QStringLiteral("Type"), Pdf::name(QStringLiteral("ExtGState"))},
            {QStringLiteral("ca"), Pdf::number(qBound(0.0, fillAlpha, 1.0))},
            {QStringLiteral("CA"), Pdf::number(qBound(0.0, strokeAlpha, 1.0))},
        };
        if (!blend.isEmpty())
            entries.append({QStringLiteral("BM"), Pdf::name(blend)});
        const Pdf::Ref ref = d->writer->add(Pdf::dictionary(entries));
        const QString name = QStringLiteral("GS%1").arg(d->page.nextName++);
        d->page.states.insert(name, ref);
        m_stateCache.insert(key, name);
        return name;
    }

    /** An axial or radial shading over @a box, as a resource name. */
    QString shadingName(const QBrush &brush, const QRectF &box)
    {
        const QGradient *gradient = brush.gradient();
        if (!gradient)
            return QString();

        // The stops as a stitching function over the ramp. One exponential
        // segment per gap, which is exactly how a gradient interpolates.
        QGradientStops stops = gradient->stops();
        if (stops.size() < 2)
            stops = {{0.0, brush.color()}, {1.0, brush.color()}};

        QList<Pdf::Value> functions;
        QList<Pdf::Value> bounds;
        QList<Pdf::Value> encode;
        const auto channels = [this](const QColor &colour) {
            QVector<double> out;
            switch (d->model) {
            case ColourModel::Cmyk: {
                const QColor c = colour.spec() == QColor::Cmyk ? colour : colour.toCmyk();
                out = {c.cyanF(), c.magentaF(), c.yellowF(), c.blackF()};
                break;
            }
            case ColourModel::Grey:
                out = {qGray(colour.toRgb().rgb()) / 255.0};
                break;
            case ColourModel::Rgb: {
                const QColor c = colour.toRgb();
                out = {c.redF(), c.greenF(), c.blueF()};
                break;
            }
            }
            return out;
        };
        for (int i = 1; i < stops.size(); ++i) {
            functions.append(Pdf::reference(d->writer->add(Pdf::dictionary({
                {QStringLiteral("FunctionType"), Pdf::integer(2)},
                {QStringLiteral("Domain"), Pdf::numbers({0, 1})},
                {QStringLiteral("C0"), Pdf::numbers(channels(stops.at(i - 1).second))},
                {QStringLiteral("C1"), Pdf::numbers(channels(stops.at(i).second))},
                {QStringLiteral("N"), Pdf::integer(1)},
            }))));
            if (i < stops.size() - 1)
                bounds.append(Pdf::number(qBound(0.0, double(stops.at(i).first), 1.0)));
            encode.append(Pdf::number(0));
            encode.append(Pdf::number(1));
        }
        Pdf::Value function;
        if (functions.size() == 1) {
            function = functions.first();
        } else {
            function = Pdf::reference(d->writer->add(Pdf::dictionary({
                {QStringLiteral("FunctionType"), Pdf::integer(3)},
                {QStringLiteral("Domain"), Pdf::numbers({0, 1})},
                {QStringLiteral("Functions"), Pdf::array(functions)},
                {QStringLiteral("Bounds"), Pdf::array(bounds)},
                {QStringLiteral("Encode"), Pdf::array(encode)},
            })));
        }

        QString space;
        switch (d->model) {
        case ColourModel::Cmyk: space = QStringLiteral("DeviceCMYK"); break;
        case ColourModel::Grey: space = QStringLiteral("DeviceGray"); break;
        case ColourModel::Rgb: space = QStringLiteral("DeviceRGB"); break;
        }

        QList<QPair<QString, Pdf::Value>> shading{
            {QStringLiteral("ColorSpace"), Pdf::name(space)},
            {QStringLiteral("Function"), function},
            {QStringLiteral("Extend"), Pdf::array({Pdf::boolean(true), Pdf::boolean(true)})},
        };
        if (gradient->type() == QGradient::LinearGradient) {
            const auto *linear = static_cast<const QLinearGradient *>(gradient);
            shading.append({QStringLiteral("ShadingType"), Pdf::integer(2)});
            shading.append({QStringLiteral("Coords"),
                            Pdf::numbers({linear->start().x(), linear->start().y(),
                                          linear->finalStop().x(), linear->finalStop().y()})});
        } else {
            const auto *radial = static_cast<const QRadialGradient *>(gradient);
            shading.append({QStringLiteral("ShadingType"), Pdf::integer(3)});
            shading.append({QStringLiteral("Coords"),
                            Pdf::numbers({radial->focalPoint().x(), radial->focalPoint().y(),
                                          0.0, radial->center().x(), radial->center().y(),
                                          qMax(1.0, double(radial->radius()))})});
        }
        Q_UNUSED(box);

        const Pdf::Ref ref = d->writer->add(Pdf::dictionary(shading));
        const QString name = QStringLiteral("Sh%1").arg(d->page.nextName++);
        d->page.shadings.insert(name, ref);
        return name;
    }

    /** An image XObject, as a resource name. */
    QString addImage(const QImage &image, const QRectF &placedAt)
    {
        QImage source = image;
        // Downsampling, when asked for: the placed size in points gives the
        // pixels a given resolution needs, and a picture with more than that
        // is detail nothing can image.
        if (d->downsample > 0 && !placedAt.isEmpty()) {
            const double widthPoints = placedAt.width() * 72.0 / d->dpi;
            const double heightPoints = placedAt.height() * 72.0 / d->dpi;
            const int wanted = qMax(1, qRound(widthPoints / 72.0 * d->downsample));
            const int wantedHigh = qMax(1, qRound(heightPoints / 72.0 * d->downsample));
            if (source.width() > wanted * 1.15 && source.height() > wantedHigh * 1.15)
                source = source.scaled(wanted, wantedHigh, Qt::IgnoreAspectRatio,
                                       Qt::SmoothTransformation);
        }

        const bool hasAlpha = source.hasAlphaChannel();
        if (hasAlpha)
            d->transparency = true;

        QByteArray data;
        QString filter;
        QString space;
        int components = 3;
        if (d->jpegQuality > 0 && !hasAlpha) {
            QBuffer buffer(&data);
            buffer.open(QIODevice::WriteOnly);
            QImage rgb = source.convertToFormat(QImage::Format_RGB888);
            if (!rgb.save(&buffer, "JPEG", d->jpegQuality))
                data.clear();
            if (!data.isEmpty()) {
                filter = QStringLiteral("DCTDecode");
                space = QStringLiteral("DeviceRGB");
            }
        }
        if (data.isEmpty()) {
            if (d->model == ColourModel::Grey) {
                const QImage grey = source.convertToFormat(QImage::Format_Grayscale8);
                components = 1;
                space = QStringLiteral("DeviceGray");
                data.reserve(grey.width() * grey.height());
                for (int y = 0; y < grey.height(); ++y)
                    data.append(reinterpret_cast<const char *>(grey.constScanLine(y)),
                                grey.width());
            } else if (d->model == ColourModel::Cmyk) {
                // A placed picture in a CMYK job is written as CMYK: PDF/X-1a
                // forbids any other space, and an RGB image in a four-colour
                // file is a conversion the printer would have to guess at.
                const QImage rgb = source.convertToFormat(QImage::Format_RGB888);
                components = 4;
                space = QStringLiteral("DeviceCMYK");
                data.reserve(rgb.width() * rgb.height() * 4);
                for (int y = 0; y < rgb.height(); ++y) {
                    const uchar *line = rgb.constScanLine(y);
                    for (int x = 0; x < rgb.width(); ++x) {
                        const int r = line[x * 3];
                        const int g = line[x * 3 + 1];
                        const int b = line[x * 3 + 2];
                        const int k = 255 - qMax(r, qMax(g, b));
                        const int paper = 255 - k;
                        const auto ink = [paper](int channel) {
                            return paper > 0 ? char(255 - channel * 255 / paper) : char(0);
                        };
                        data.append(ink(r));
                        data.append(ink(g));
                        data.append(ink(b));
                        data.append(char(k));
                    }
                }
            } else {
                const QImage rgb = source.convertToFormat(QImage::Format_RGB888);
                components = 3;
                space = QStringLiteral("DeviceRGB");
                data.reserve(rgb.width() * rgb.height() * 3);
                for (int y = 0; y < rgb.height(); ++y)
                    data.append(reinterpret_cast<const char *>(rgb.constScanLine(y)),
                                rgb.width() * 3);
            }
        }
        if (data.isEmpty())
            return QString();

        QList<QPair<QString, Pdf::Value>> entries{
            {QStringLiteral("Type"), Pdf::name(QStringLiteral("XObject"))},
            {QStringLiteral("Subtype"), Pdf::name(QStringLiteral("Image"))},
            {QStringLiteral("Width"), Pdf::integer(source.width())},
            {QStringLiteral("Height"), Pdf::integer(source.height())},
            {QStringLiteral("ColorSpace"), Pdf::name(space)},
            {QStringLiteral("BitsPerComponent"), Pdf::integer(8)},
        };
        Q_UNUSED(components);
        if (hasAlpha) {
            // The alpha channel as a soft mask: one DeviceGray image the same
            // size, which is how PDF carries per-pixel transparency.
            QByteArray mask;
            mask.reserve(source.width() * source.height());
            const QImage argb = source.convertToFormat(QImage::Format_ARGB32);
            for (int y = 0; y < argb.height(); ++y) {
                const QRgb *line = reinterpret_cast<const QRgb *>(argb.constScanLine(y));
                for (int x = 0; x < argb.width(); ++x)
                    mask.append(char(qAlpha(line[x])));
            }
            const Pdf::Ref maskRef = d->writer->addStream(
                mask, {{QStringLiteral("Type"), Pdf::name(QStringLiteral("XObject"))},
                       {QStringLiteral("Subtype"), Pdf::name(QStringLiteral("Image"))},
                       {QStringLiteral("Width"), Pdf::integer(argb.width())},
                       {QStringLiteral("Height"), Pdf::integer(argb.height())},
                       {QStringLiteral("ColorSpace"), Pdf::name(QStringLiteral("DeviceGray"))},
                       {QStringLiteral("BitsPerComponent"), Pdf::integer(8)}});
            entries.append({QStringLiteral("SMask"), Pdf::reference(maskRef)});
        }
        if (!filter.isEmpty())
            entries.append({QStringLiteral("Filter"), Pdf::name(filter)});

        const Pdf::Ref ref =
            d->writer->addStream(data, entries, filter.isEmpty());
        const QString name = QStringLiteral("Im%1").arg(d->page.nextName++);
        d->page.images.insert(name, ref);
        return name;
    }

public:
    /** Separation resource names used on the page being built, and their
     *  objects. Public because the builder reads it when it writes the page's
     *  resource dictionary. */
    QHash<QString, Pdf::Ref> pageSeparationRefs;

    void startPage()
    {
        m_stateCache.clear();
        pageSeparationRefs.clear();
        m_transform = QTransform();
        m_clip = QPainterPath();
        m_clipped = false;
        m_clipEnabled = true;
        m_opacity = 1.0;
        m_composition = QPainter::CompositionMode_SourceOver;
        m_pen = QPen();
        m_brush = QBrush();
    }

private:
    PdfBuilder::Private *d;
    QTransform m_transform;
    QPen m_pen;
    QBrush m_brush;
    QPointF m_brushOrigin;
    double m_opacity = 1.0;
    QPainter::CompositionMode m_composition = QPainter::CompositionMode_SourceOver;
    QPainterPath m_clip;
    bool m_clipped = false;
    bool m_clipEnabled = true;
    QHash<QString, QString> m_stateCache;
};

QPaintEngine *PdfPaintDevice::paintEngine() const
{
    return m_engine;
}

// ----------------------------------------------------------------- builder

PdfBuilder::PdfBuilder(QIODevice *device) : d(new Private)
{
    d->device = device;
    d->writer = std::make_unique<Pdf::Writer>(device);
    d->engine = std::make_unique<PdfEngine>(d.get());
    d->ink.preserveCmyk = true;
    d->ink.spots = &d->registry;
}

PdfBuilder::~PdfBuilder() = default;

void PdfBuilder::setColourModel(ColourModel model)
{
    d->model = model;
    d->ink.preserveCmyk = model == ColourModel::Cmyk;
}

const Ink::Context &PdfBuilder::ink() const
{
    return d->ink;
}

ColourModel PdfBuilder::colourModel() const
{
    return d->model;
}

void PdfBuilder::setInk(const Ink::Context &context)
{
    d->ink = context;
    d->ink.plate.clear();
    d->ink.plateInInk = false;
    d->ink.spots = &d->registry;
    d->ink.preserveCmyk = d->model == ColourModel::Cmyk;
}

void PdfBuilder::setResolution(int dpi)
{
    d->dpi = qBound(72, dpi, 2400);
}

int PdfBuilder::resolution() const
{
    return d->dpi;
}

void PdfBuilder::setVersion(const QString &version)
{
    d->writer->setVersion(version);
}

void PdfBuilder::setImageDownsampling(int dpi)
{
    d->downsample = qMax(0, dpi);
}

void PdfBuilder::setJpegQuality(int quality)
{
    d->jpegQuality = qBound(0, quality, 100);
}

QPainter *PdfBuilder::beginPage(const PageGeometry &geometry)
{
    endPage();

    d->page = PageBuild();
    d->page.geometry = geometry;
    if (!d->page.geometry.trim.isValid() || d->page.geometry.trim.isEmpty())
        d->page.geometry.trim = QRectF(QPointF(0, 0), geometry.size);
    if (!d->page.geometry.bleed.isValid() || d->page.geometry.bleed.isEmpty())
        d->page.geometry.bleed = d->page.geometry.trim;
    d->page.ref = d->writer->reserve();
    d->pageOpen = true;

    d->engine->startPage();
    d->paintDevice = std::make_unique<PdfPaintDevice>(d->engine.get(), geometry.size, d->dpi);
    d->painter = std::make_unique<QPainter>();

    // The page's base transform, written once and never inside a q/Q, maps
    // device dots to PDF points and turns y the right way up. Everything the
    // engine writes after this is in device coordinates with y down, which is
    // the space the application thinks in.
    const double perPoint = d->dpi / 72.0;
    d->page.content += num(1.0 / perPoint) + " 0 0 " + num(-1.0 / perPoint) + " 0 "
        + num(geometry.size.height()) + " cm\n";

    if (!d->painter->begin(d->paintDevice.get())) {
        d->error = QStringLiteral("could not start a painter on the PDF page");
        d->pageOpen = false;
        return nullptr;
    }
    d->painter->setRenderHint(QPainter::Antialiasing, true);
    d->painter->setRenderHint(QPainter::TextAntialiasing, true);
    d->painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    // The caller works in points; the device is in dots.
    d->painter->scale(perPoint, perPoint);
    return d->painter.get();
}

void PdfBuilder::drawForm(Pdf::Ref form, const QTransform &transform)
{
    if (!d->pageOpen || form <= 0)
        return;
    // The page's content stream is in device dots with y down — beginPage()
    // put that `cm` on it — and so is the painter's world transform, which is
    // what the caller composed this with.
    const QTransform &toDots = transform;

    const QString name = QStringLiteral("Pt%1").arg(d->page.nextName++);
    d->page.images.insert(name, form);
    d->markPainting();
    d->page.content += "q\n";
    d->page.content += num(toDots.m11()) + " " + num(toDots.m12()) + " " + num(toDots.m21())
        + " " + num(toDots.m22()) + " " + num(toDots.dx()) + " " + num(toDots.dy()) + " cm\n";
    d->page.content += "/" + name.toLatin1() + " Do\nQ\n";
}

void PdfBuilder::endPage()
{
    if (!d->pageOpen)
        return;
    d->pageOpen = false;
    if (d->painter) {
        d->painter->end();
        d->painter.reset();
    }
    d->paintDevice.reset();
    d->closeMarked();
    if (d->tagged)
        d->pageMcids.append(d->page.mcids);

    const Pdf::Ref content = d->writer->addStream(d->page.content);

    QList<QPair<QString, Pdf::Value>> xobjects;
    for (auto it = d->page.images.constBegin(); it != d->page.images.constEnd(); ++it)
        xobjects.append({it.key(), Pdf::reference(it.value())});
    QList<QPair<QString, Pdf::Value>> states;
    for (auto it = d->page.states.constBegin(); it != d->page.states.constEnd(); ++it)
        states.append({it.key(), Pdf::reference(it.value())});
    QList<QPair<QString, Pdf::Value>> shadings;
    for (auto it = d->page.shadings.constBegin(); it != d->page.shadings.constEnd(); ++it)
        shadings.append({it.key(), Pdf::reference(it.value())});
    QList<QPair<QString, Pdf::Value>> spaces;
    for (auto it = d->engine->pageSeparationRefs.constBegin();
         it != d->engine->pageSeparationRefs.constEnd(); ++it)
        spaces.append({it.key(), Pdf::reference(it.value())});

    QList<QPair<QString, Pdf::Value>> resources{
        {QStringLiteral("ProcSet"), Pdf::array({Pdf::name(QStringLiteral("PDF")),
                                                Pdf::name(QStringLiteral("Text")),
                                                Pdf::name(QStringLiteral("ImageB")),
                                                Pdf::name(QStringLiteral("ImageC")),
                                                Pdf::name(QStringLiteral("ImageI"))})},
    };
    if (!xobjects.isEmpty())
        resources.append({QStringLiteral("XObject"), Pdf::dictionary(xobjects)});
    if (!states.isEmpty())
        resources.append({QStringLiteral("ExtGState"), Pdf::dictionary(states)});
    if (!shadings.isEmpty())
        resources.append({QStringLiteral("Shading"), Pdf::dictionary(shadings)});
    if (!spaces.isEmpty())
        resources.append({QStringLiteral("ColorSpace"), Pdf::dictionary(spaces)});

    d->pageContents.append({d->page.ref, content, Pdf::dictionary(resources)});
    d->pageRefs.append(d->page.ref);
    d->pageGeometries.append(d->page.geometry);
    d->page = PageBuild();
}

void PdfBuilder::setTagged(bool on)
{
    d->tagged = on;
}

bool PdfBuilder::isTagged() const
{
    return d->tagged;
}

int PdfBuilder::addElement(const QString &type, int parent, const QString &alt,
                           const QString &actualText, const QString &lang)
{
    Private::Element element;
    element.type = type;
    element.parent = parent >= 0 && parent < d->elements.size() ? parent : -1;
    element.alt = alt;
    element.actualText = actualText;
    element.lang = lang;
    const int index = d->elements.size();
    d->elements.append(element);
    if (element.parent >= 0) {
        Private::Kid kid;
        kid.element = index;
        d->elements[element.parent].kids.append(kid);
    }
    return index;
}

void PdfBuilder::beginElementContent(int element)
{
    if (!d->tagged || !d->pageOpen || element < 0 || element >= d->elements.size())
        return;
    d->closeMarked();
    const int mcid = d->page.mcids.size();
    d->page.mcids.append(element);
    Private::Kid kid;
    kid.page = d->page.ref;
    kid.mcid = mcid;
    d->elements[element].kids.append(kid);
    d->page.content += Pdf::name(d->elements.at(element).type).bytes()
        + " <</MCID " + QByteArray::number(mcid) + ">> BDC\n";
    d->open = Private::Open::Explicit;
}

void PdfBuilder::beginArtifact()
{
    if (!d->tagged || !d->pageOpen)
        return;
    d->closeMarked();
    d->page.content += "/Artifact BMC\n";
    d->open = Private::Open::Explicit;
}

void PdfBuilder::endMarkedContent()
{
    if (d->open == Private::Open::Explicit)
        d->closeMarked();
}

int PdfBuilder::annotationKey(int element, int pageIndex)
{
    if (!d->tagged || element < 0 || element >= d->elements.size())
        return -1;
    const int key = d->pageRefs.size() + d->annotations.size();
    d->annotations.append({element, pageIndex, 0});
    Private::Kid kid;
    kid.annotationKey = key;
    kid.page = pageRef(pageIndex);
    d->elements[element].kids.append(kid);
    return key;
}

void PdfBuilder::setAnnotation(int key, Pdf::Ref annotation)
{
    const int at = key - d->pageRefs.size();
    if (at >= 0 && at < d->annotations.size())
        d->annotations[at].ref = annotation;
}

int PdfBuilder::pageCount() const
{
    return d->pageRefs.size();
}

Pdf::Ref PdfBuilder::pageRef(int index) const
{
    return index >= 0 && index < d->pageRefs.size() ? d->pageRefs.at(index) : 0;
}

QStringList PdfBuilder::spotInksUsed() const
{
    return d->registry.inks();
}

bool PdfBuilder::usedTransparency() const
{
    return d->transparency;
}

Pdf::Ref PdfBuilder::writeStructure()
{
    Pdf::Writer &writer = *d->writer;
    const Pdf::Ref treeRoot = writer.reserve();
    QVector<Pdf::Ref> refs;
    for (int i = 0; i < d->elements.size(); ++i)
        refs.append(writer.reserve());

    QList<Pdf::Value> top;
    for (int i = 0; i < d->elements.size(); ++i) {
        const Private::Element &element = d->elements.at(i);
        if (element.parent < 0)
            top.append(Pdf::reference(refs.at(i)));
        QList<Pdf::Value> kids;
        for (const Private::Kid &kid : element.kids) {
            if (kid.element >= 0) {
                kids.append(Pdf::reference(refs.at(kid.element)));
            } else if (kid.annotationKey >= 0) {
                const int at = kid.annotationKey - d->pageRefs.size();
                const Pdf::Ref annotation = d->annotations.value(at).ref;
                if (annotation == 0)
                    continue;
                kids.append(Pdf::dictionary({
                    {QStringLiteral("Type"), Pdf::name(QStringLiteral("OBJR"))},
                    {QStringLiteral("Obj"), Pdf::reference(annotation)},
                    {QStringLiteral("Pg"), Pdf::reference(kid.page)},
                }));
            } else {
                kids.append(Pdf::dictionary({
                    {QStringLiteral("Type"), Pdf::name(QStringLiteral("MCR"))},
                    {QStringLiteral("Pg"), Pdf::reference(kid.page)},
                    {QStringLiteral("MCID"), Pdf::integer(kid.mcid)},
                }));
            }
        }
        QList<QPair<QString, Pdf::Value>> entries{
            {QStringLiteral("Type"), Pdf::name(QStringLiteral("StructElem"))},
            {QStringLiteral("S"), Pdf::name(element.type)},
            {QStringLiteral("P"),
             Pdf::reference(element.parent >= 0 ? refs.at(element.parent) : treeRoot)},
            {QStringLiteral("K"), Pdf::array(kids)},
        };
        if (!element.alt.isEmpty())
            entries.append({QStringLiteral("Alt"), Pdf::textString(element.alt)});
        if (!element.actualText.isEmpty())
            entries.append({QStringLiteral("ActualText"), Pdf::textString(element.actualText)});
        if (!element.lang.isEmpty())
            entries.append({QStringLiteral("Lang"), Pdf::textString(element.lang)});
        writer.write(refs.at(i), Pdf::dictionary(entries));
    }

    // The parent tree: for each page, the element each MCID belongs to; for
    // each annotation, the element it belongs to.
    QList<Pdf::Value> nums;
    for (int page = 0; page < d->pageMcids.size(); ++page) {
        QList<Pdf::Value> owners;
        for (int element : d->pageMcids.at(page))
            owners.append(Pdf::reference(refs.at(element)));
        nums.append(Pdf::integer(page));
        nums.append(Pdf::array(owners));
    }
    for (int i = 0; i < d->annotations.size(); ++i) {
        if (d->annotations.at(i).ref == 0)
            continue;
        nums.append(Pdf::integer(d->pageRefs.size() + i));
        nums.append(Pdf::reference(refs.at(d->annotations.at(i).element)));
    }
    const Pdf::Ref parentTree =
        writer.add(Pdf::dictionary({{QStringLiteral("Nums"), Pdf::array(nums)}}));
    writer.write(treeRoot, Pdf::dictionary({
                               {QStringLiteral("Type"), Pdf::name(QStringLiteral("StructTreeRoot"))},
                               {QStringLiteral("K"), Pdf::array(top)},
                               {QStringLiteral("ParentTree"), Pdf::reference(parentTree)},
                               {QStringLiteral("ParentTreeNextKey"),
                                Pdf::integer(d->pageRefs.size() + d->annotations.size())},
                           }));
    return treeRoot;
}

QString PdfBuilder::error() const
{
    return d->error.isEmpty() ? d->writer->error() : d->error;
}

Pdf::Writer *PdfBuilder::writer()
{
    return d->writer.get();
}

bool PdfBuilder::finish(const QList<QPair<QString, Pdf::Value>> &catalogue,
                        const QList<QPair<QString, Pdf::Value>> &info,
                        const QHash<int, QList<QPair<QString, Pdf::Value>>> &perPage)
{
    endPage();
    if (d->pageRefs.isEmpty()) {
        d->error = QStringLiteral("there are no pages to write");
        return false;
    }

    const Pdf::Ref pages = d->writer->reserve();
    QList<Pdf::Value> kids;
    for (int i = 0; i < d->pageContents.size(); ++i) {
        const auto &entry = d->pageContents.at(i);
        const PageGeometry &geometry = d->pageGeometries.at(i);
        // PDF measures from the bottom left, the application from the top
        // left, so a trim rectangle has to be turned over on the way out.
        const auto flip = [&geometry](const QRectF &rect) {
            return QRectF(rect.left(), geometry.size.height() - rect.bottom(), rect.width(),
                          rect.height());
        };
        QList<QPair<QString, Pdf::Value>> page{
            {QStringLiteral("Type"), Pdf::name(QStringLiteral("Page"))},
            {QStringLiteral("Parent"), Pdf::reference(pages)},
            {QStringLiteral("MediaBox"),
             Pdf::numbers({0, 0, geometry.size.width(), geometry.size.height()})},
            {QStringLiteral("TrimBox"), Pdf::rectangle(flip(geometry.trim))},
            {QStringLiteral("BleedBox"), Pdf::rectangle(flip(geometry.bleed))},
            {QStringLiteral("Contents"), Pdf::reference(entry.content)},
            {QStringLiteral("Resources"), entry.resources},
        };
        if (d->tagged) {
            page.append({QStringLiteral("StructParents"), Pdf::integer(i)});
            // PDF/UA 7.18.3: annotations are visited in structure order.
            page.append({QStringLiteral("Tabs"), Pdf::name(QStringLiteral("S"))});
        }
        for (const auto &extra : perPage.value(i))
            page.append(extra);
        d->writer->write(entry.page, Pdf::dictionary(page));
        kids.append(Pdf::reference(entry.page));
    }

    d->writer->write(pages, Pdf::dictionary({
                                {QStringLiteral("Type"), Pdf::name(QStringLiteral("Pages"))},
                                {QStringLiteral("Kids"), Pdf::array(kids)},
                                {QStringLiteral("Count"), Pdf::integer(kids.size())},
                            }));

    QList<QPair<QString, Pdf::Value>> root{
        {QStringLiteral("Type"), Pdf::name(QStringLiteral("Catalog"))},
        {QStringLiteral("Pages"), Pdf::reference(pages)},
    };
    if (d->tagged) {
        root.append({QStringLiteral("MarkInfo"),
                     Pdf::dictionary({{QStringLiteral("Marked"), Pdf::boolean(true)}})});
        root.append({QStringLiteral("StructTreeRoot"), Pdf::reference(writeStructure())});
    }
    root.append(catalogue);
    const Pdf::Ref catalogueRef = d->writer->add(Pdf::dictionary(root));

    Pdf::Ref infoRef = 0;
    if (!info.isEmpty())
        infoRef = d->writer->add(Pdf::dictionary(info));

    // The file identifier: a hash of what is in the file rather than a random
    // number, so writing the same publication twice gives the same id and a
    // version-controlled PDF does not change on every export.
    QByteArray seed;
    for (const auto &entry : info)
        seed += entry.first.toUtf8() + entry.second.bytes();
    seed += QByteArray::number(d->pageRefs.size());
    const QByteArray id =
        QCryptographicHash::hash(seed, QCryptographicHash::Md5);

    if (!d->writer->finish(catalogueRef, infoRef, id)) {
        d->error = d->writer->error();
        return false;
    }
    return true;
}

} // namespace Out
