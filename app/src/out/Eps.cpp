#include "Eps.h"

#include "../ui/Render.h"
#include "PictureExport.h"

#include <QDateTime>
#include <QFile>
#include <QPaintDevice>
#include <QPaintEngine>
#include <QPainter>
#include <QtMath>

#include <cmath>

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

/** A PostScript name literal, with the characters a name may not hold turned
 *  into their `#xx` form — the same escaping a PDF name needs, and for the
 *  same reason: a spot ink is called "PANTONE 2726 C". */
QByteArray psName(const QString &name)
{
    QByteArray out("/");
    for (char c : name.toLatin1()) {
        if (uchar(c) <= 32 || uchar(c) >= 127 || QByteArray("()<>[]{}/%#").contains(c))
            out += '#' + QByteArray::number(uchar(c), 16).rightJustified(2, '0').toUpper();
        else
            out += c;
    }
    return out;
}

QByteArray psString(const QString &text)
{
    QByteArray out("(");
    for (char c : text.toLatin1()) {
        if (c == '(' || c == ')' || c == '\\')
            out += '\\';
        out += (uchar(c) >= 32 && uchar(c) < 127) ? c : ' ';
    }
    return out + ')';
}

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
                const QPainterPath::Element last = path.elementAt(i - 1);
                if (qAbs(start.x - last.x) < 1e-6 && qAbs(start.y - last.y) < 1e-6)
                    out += "closepath\n";
            }
            subpathStart = i;
            out += num(e.x) + ' ' + num(e.y) + " moveto\n";
            break;
        case QPainterPath::LineToElement:
            out += num(e.x) + ' ' + num(e.y) + " lineto\n";
            break;
        case QPainterPath::CurveToElement: {
            const QPainterPath::Element c2 = path.elementAt(i + 1);
            const QPainterPath::Element to = path.elementAt(i + 2);
            out += num(e.x) + ' ' + num(e.y) + ' ' + num(c2.x) + ' ' + num(c2.y) + ' '
                + num(to.x) + ' ' + num(to.y) + " curveto\n";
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
            out += "closepath\n";
    }
    return out;
}

class EpsEngine;

class EpsPaintDevice : public QPaintDevice
{
public:
    EpsPaintDevice(EpsEngine *engine, const QSizeF &points, int dpi)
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
    EpsEngine *m_engine;
    QSizeF m_points;
    int m_dpi;
};

/** The PostScript engine.
 *
 *  Nearly the PDF engine with different operator names, and deliberately not
 *  factored into a shared base: the two formats disagree about enough —
 *  PostScript has no transparency, no soft mask, no blend mode, and its
 *  shadings are a Level 3 extension — that a shared base would be a sequence
 *  of `if (pdf)` branches. Two short engines are easier to read than one
 *  conditional one. What *is* shared is the thing that matters: both are
 *  driven by `Render::paintPage()`. */
class EpsEngine : public QPaintEngine
{
public:
    EpsEngine(const EpsOptions &options, const Ink::Context &ink, QByteArray *out,
              Ink::SpotRegistry *registry)
        : QPaintEngine(PrimitiveTransform | PainterPaths | PixmapTransform
                       | PaintOutsidePaintEvent | Antialiasing),
          m_options(options), m_ink(ink), m_out(out), m_registry(registry)
    {
    }

    bool begin(QPaintDevice *) override { return true; }
    bool end() override { return true; }
    Type type() const override { return QPaintEngine::User; }

    bool flattenedAnything() const { return m_flattened; }
    QStringList spotsUsed() const { return m_spots; }

    void updateState(const QPaintEngineState &state) override
    {
        const QPaintEngine::DirtyFlags flags = state.state();
        if (flags & DirtyTransform)
            m_transform = state.transform();
        if (flags & DirtyPen)
            m_pen = state.pen();
        if (flags & DirtyBrush)
            m_brush = state.brush();
        if (flags & DirtyOpacity)
            m_opacity = state.opacity();
        if (flags & (DirtyClipPath | DirtyClipRegion)) {
            switch (state.clipOperation()) {
            case Qt::NoClip:
                m_clipped = false;
                m_clip = QPainterPath();
                break;
            case Qt::ReplaceClip:
                m_clipped = true;
                m_clip = incoming(state);
                break;
            case Qt::IntersectClip:
                m_clip = m_clipped ? m_clip.intersected(incoming(state)) : incoming(state);
                m_clipped = true;
                break;
            }
        }
        if (flags & DirtyClipEnabled)
            m_clipEnabled = state.isClipEnabled();
    }

    void drawPath(const QPainterPath &path) override
    {
        const bool fills = m_brush.style() != Qt::NoBrush;
        const bool strokes = m_pen.style() != Qt::NoPen
            && m_pen.brush().style() != Qt::NoBrush;
        if (!fills && !strokes)
            return;
        if (m_opacity < 0.999 || (fills && m_brush.color().alphaF() < 0.999)
            || (strokes && m_pen.color().alphaF() < 0.999))
            m_flattened = true;

        QByteArray &out = *m_out;
        out += "gsave\n";
        writeClip(out);
        out += '[' + matrix(m_transform) + "] concat\n";

        if (fills) {
            writeColour(out, m_brush.color());
            out += pathOps(path);
            out += path.fillRule() == Qt::WindingFill ? "fill\n" : "eofill\n";
        }
        if (strokes) {
            writeColour(out, m_pen.brush().color());
            double width = m_pen.widthF();
            if (m_pen.isCosmetic() || width <= 0)
                width = 72.0 / m_options.resolution;
            out += num(width) + " setlinewidth\n";
            out += QByteArray::number(m_pen.capStyle() == Qt::RoundCap ? 1
                                      : m_pen.capStyle() == Qt::SquareCap ? 2
                                                                          : 0)
                + " setlinecap\n";
            out += QByteArray::number(m_pen.joinStyle() == Qt::RoundJoin ? 1
                                      : m_pen.joinStyle() == Qt::BevelJoin ? 2
                                                                           : 0)
                + " setlinejoin\n";
            out += pathOps(path);
            out += "stroke\n";
        }
        out += "grestore\n";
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
        if (part.hasAlphaChannel()) {
            // PostScript has no alpha. The picture is composited onto white
            // here rather than being dropped, and the result says so.
            QImage flat(part.size(), QImage::Format_RGB32);
            flat.fill(Qt::white);
            QPainter painter(&flat);
            painter.drawImage(0, 0, part);
            painter.end();
            part = flat;
            m_flattened = true;
        }

        QByteArray &out = *m_out;
        const bool grey = m_options.colour == EpsColour::Grey;
        const QImage source8 = grey ? part.convertToFormat(QImage::Format_Grayscale8)
                                    : part.convertToFormat(QImage::Format_RGB888);
        const int components = grey ? 1 : 3;

        out += "gsave\n";
        writeClip(out);
        out += '[' + matrix(m_transform) + "] concat\n";
        // A PostScript image draws into the unit square with its first row at
        // the top, so the matrix is the same flip the PDF writer uses.
        out += num(rect.left()) + ' ' + num(rect.top() + rect.height()) + " translate\n";
        out += num(rect.width()) + ' ' + num(-rect.height()) + " scale\n";
        out += grey ? "/DeviceGray setcolorspace\n" : "/DeviceRGB setcolorspace\n";
        out += "<<\n/ImageType 1\n/Width " + QByteArray::number(source8.width())
            + "\n/Height " + QByteArray::number(source8.height())
            + "\n/BitsPerComponent 8\n/Decode ["
            + (grey ? QByteArray("0 1") : QByteArray("0 1 0 1 0 1"))
            + "]\n/ImageMatrix [" + QByteArray::number(source8.width()) + " 0 0 "
            + QByteArray::number(-source8.height()) + " 0 "
            + QByteArray::number(source8.height())
            + "]\n/DataSource currentfile /ASCII85Decode filter\n>> image\n";

        QByteArray raw;
        raw.reserve(source8.width() * source8.height() * components);
        for (int y = 0; y < source8.height(); ++y)
            raw.append(reinterpret_cast<const char *>(source8.constScanLine(y)),
                       source8.width() * components);
        out += ascii85(raw);
        out += "\ngrestore\n";
    }

private:
    QPainterPath incoming(const QPaintEngineState &state) const
    {
        if (state.state() & DirtyClipPath)
            return state.clipPath() * state.transform();
        QPainterPath path;
        for (const QRect &rect : state.clipRegion())
            path.addRect(rect);
        return path;
    }

    static QByteArray matrix(const QTransform &t)
    {
        return num(t.m11()) + ' ' + num(t.m12()) + ' ' + num(t.m21()) + ' ' + num(t.m22())
            + ' ' + num(t.dx()) + ' ' + num(t.dy());
    }

    void writeClip(QByteArray &out)
    {
        if (!m_clipped || !m_clipEnabled || m_clip.isEmpty())
            return;
        out += pathOps(m_clip);
        out += m_clip.fillRule() == Qt::WindingFill ? "clip newpath\n" : "eoclip newpath\n";
    }

    void writeColour(QByteArray &out, const QColor &colour)
    {
        if (m_options.keepSpotInks && m_registry) {
            if (const Ink::SpotRegistry::Use *use = m_registry->lookup(colour)) {
                // A PostScript Separation space, which is Level 2 and is how
                // a spot ink reaches a RIP as its own plate.
                if (!m_spots.contains(use->ink))
                    m_spots.append(use->ink);
                const QColor alternate = colour.toCmyk();
                out += "[/Separation " + psName(use->ink) + " /DeviceCMYK {dup "
                    + num(alternate.cyanF()) + " mul exch dup " + num(alternate.magentaF())
                    + " mul exch dup " + num(alternate.yellowF()) + " mul exch "
                    + num(alternate.blackF()) + " mul} ] setcolorspace\n";
                out += num(use->coverage) + " setcolor\n";
                return;
            }
        }
        switch (m_options.colour) {
        case EpsColour::Cmyk: {
            const QColor c = colour.spec() == QColor::Cmyk ? colour : colour.toCmyk();
            if (m_options.overprintBlack && c.cyanF() < 0.01 && c.magentaF() < 0.01
                && c.yellowF() < 0.01 && c.blackF() > 0.5)
                out += "true setoverprint\n";
            else
                out += "false setoverprint\n";
            out += num(c.cyanF()) + ' ' + num(c.magentaF()) + ' ' + num(c.yellowF()) + ' '
                + num(c.blackF()) + " setcmykcolor\n";
            break;
        }
        case EpsColour::Grey: {
            const QColor c = colour.toRgb();
            out += num(qGray(c.rgb()) / 255.0) + " setgray\n";
            break;
        }
        case EpsColour::Rgb: {
            const QColor c = colour.toRgb();
            out += num(c.redF()) + ' ' + num(c.greenF()) + ' ' + num(c.blueF())
                + " setrgbcolor\n";
            break;
        }
        }
    }

    /** ASCII85, which is what keeps an EPS a text file. */
    static QByteArray ascii85(const QByteArray &data)
    {
        QByteArray out;
        out.reserve(data.size() * 5 / 4 + 32);
        int column = 0;
        int at = 0;
        while (at < data.size()) {
            quint32 word = 0;
            int bytes = 0;
            for (int i = 0; i < 4; ++i) {
                word <<= 8;
                if (at + i < data.size()) {
                    word |= uchar(data.at(at + i));
                    ++bytes;
                }
            }
            at += 4;
            if (word == 0 && bytes == 4) {
                out += 'z';
                column += 1;
            } else {
                char group[5];
                for (int i = 4; i >= 0; --i) {
                    group[i] = char('!' + (word % 85));
                    word /= 85;
                }
                out.append(group, bytes + 1);
                column += bytes + 1;
            }
            if (column >= 70) {
                out += '\n';
                column = 0;
            }
        }
        out += "~>";
        return out;
    }

    EpsOptions m_options;
    Ink::Context m_ink;
    QByteArray *m_out;
    Ink::SpotRegistry *m_registry;
    QTransform m_transform;
    QPen m_pen;
    QBrush m_brush;
    double m_opacity = 1.0;
    QPainterPath m_clip;
    bool m_clipped = false;
    bool m_clipEnabled = true;
    bool m_flattened = false;
    QStringList m_spots;
};

QPaintEngine *EpsPaintDevice::paintEngine() const
{
    return m_engine;
}

} // namespace

QString postScriptLevelToken(PostScriptLevel level)
{
    return level == PostScriptLevel::Level2 ? QStringLiteral("level-2")
                                            : QStringLiteral("level-3");
}

PostScriptLevel postScriptLevelFromToken(const QString &token, bool *ok)
{
    if (ok)
        *ok = true;
    if (token == QLatin1String("level-2"))
        return PostScriptLevel::Level2;
    if (token == QLatin1String("level-3"))
        return PostScriptLevel::Level3;
    if (ok)
        *ok = false;
    return PostScriptLevel::Level3;
}

QString postScriptLevelName(PostScriptLevel level)
{
    return level == PostScriptLevel::Level2
               ? QStringLiteral("PostScript Level 2 — safest for an unknown device")
               : QStringLiteral("PostScript Level 3 — smooth shadings");
}

QString epsColourToken(EpsColour colour)
{
    switch (colour) {
    case EpsColour::Cmyk: return QStringLiteral("cmyk");
    case EpsColour::Rgb: return QStringLiteral("rgb");
    case EpsColour::Grey: return QStringLiteral("grey");
    }
    return QStringLiteral("cmyk");
}

EpsColour epsColourFromToken(const QString &token, bool *ok)
{
    if (ok)
        *ok = true;
    if (token == QLatin1String("cmyk"))
        return EpsColour::Cmyk;
    if (token == QLatin1String("rgb"))
        return EpsColour::Rgb;
    if (token == QLatin1String("grey"))
        return EpsColour::Grey;
    if (ok)
        *ok = false;
    return EpsColour::Cmyk;
}

QString epsColourName(EpsColour colour)
{
    switch (colour) {
    case EpsColour::Cmyk: return QStringLiteral("Process ink (CMYK)");
    case EpsColour::Rgb: return QStringLiteral("RGB");
    case EpsColour::Grey: return QStringLiteral("Greyscale");
    }
    return QString();
}

EpsResult exportEps(const Doc::Publication *publication, const EpsOptions &options,
                    const QString &path, const QStringList &selection)
{
    EpsResult result;
    if (!publication || publication->pageCount() == 0) {
        result.error = QStringLiteral("there is no publication to export");
        return result;
    }
    const int page = qBound(0, options.page, publication->pageCount() - 1);
    const Doc::PageSetup setup = publication->setup();
    const double bleed = options.includeBleed ? setup.bleed : 0.0;

    QRectF box(-bleed, -bleed, setup.width + 2 * bleed, setup.height + 2 * bleed);
    if (options.selectionOnly && !selection.isEmpty()) {
        const QRectF bounds = publication->boundsOf(selection);
        if (bounds.isValid() && !bounds.isEmpty())
            box = bounds;
    }
    if (box.isEmpty()) {
        result.error = QStringLiteral("there is nothing in that area to export");
        return result;
    }
    result.boundingBox = box;

    Ink::SpotRegistry registry;
    Ink::Context ink = publication->inkContext();
    ink.spots = options.keepSpotInks ? &registry : nullptr;
    ink.preserveCmyk = options.colour == EpsColour::Cmyk;

    QByteArray body;
    EpsEngine engine(options, ink, &body, options.keepSpotInks ? &registry : nullptr);
    EpsPaintDevice device(&engine, box.size(), options.resolution);
    QPainter painter;
    if (!painter.begin(&device)) {
        result.error = QStringLiteral("a painter could not be started on the EPS page");
        return result;
    }
    painter.setRenderHint(QPainter::Antialiasing, true);
    const double perPoint = options.resolution / 72.0;
    painter.scale(perPoint, perPoint);
    painter.translate(-box.left(), -box.top());

    Render::Options render;
    render.frameEdges = false;
    render.formattingMarks = false;
    render.flowIndicators = false;
    render.pageIndex = page;
    render.ink = ink;
    if (options.selectionOnly && !selection.isEmpty()) {
        for (const Doc::PageObject &o : publication->objectsOfPage(page))
            if (!selection.contains(o.id))
                render.skip.insert(o.id);
        render.showMaster = false;
    }
    Render::paintPage(painter, publication, page, render);
    painter.end();

    // --- the file ---------------------------------------------------------
    QByteArray eps;
    eps += "%!PS-Adobe-3.0 EPSF-3.0\n";
    eps += "%%Creator: just a... PAGEdesigner " PAGEDESIGNER_VERSION "\n";
    eps += "%%Title: " + psString(publication->name()).mid(1).chopped(1) + "\n";
    eps += "%%CreationDate: "
        + QDateTime::currentDateTime().toString(Qt::ISODate).toLatin1() + "\n";
    // The bounding box in whole points, rounded outwards — a host application
    // reads this without interpreting a line of PostScript, so a box one
    // point too small is a design one point clipped.
    eps += "%%BoundingBox: 0 0 " + QByteArray::number(int(std::ceil(box.width()))) + ' '
        + QByteArray::number(int(std::ceil(box.height()))) + "\n";
    eps += "%%HiResBoundingBox: 0 0 " + num(box.width()) + ' ' + num(box.height()) + "\n";
    eps += "%%LanguageLevel: "
        + QByteArray::number(options.level == PostScriptLevel::Level2 ? 2 : 3) + "\n";
    if (!engine.spotsUsed().isEmpty()) {
        QByteArray inks;
        for (const QString &spot : engine.spotsUsed())
            inks += ' ' + psString(spot).mid(1).chopped(1);
        eps += "%%DocumentCustomColors:" + inks + "\n";
    }
    eps += "%%DocumentProcessColors: Cyan Magenta Yellow Black\n";
    eps += "%%EndComments\n";

    if (options.preview) {
        // An EPSI preview: the page as hex, in a comment block, for a host
        // that cannot interpret PostScript. It is in `%` lines so a RIP never
        // sees it.
        PictureRequest request;
        request.format = QStringLiteral("png");
        request.area = options.selectionOnly ? PictureArea::Selection : PictureArea::Page;
        request.page = page;
        request.includeBleed = options.includeBleed;
        request.sizeBy = SizeBy::Dpi;
        request.dpi = qBound(36, options.previewDpi, 150);
        request.supersample = false;
        const QImage preview = renderPicture(publication, request, selection);
        if (!preview.isNull()) {
            const QImage grey = preview.convertToFormat(QImage::Format_Grayscale8);
            const int lines = (grey.width() + 31) / 32; // 8 bits per char, 64 chars a line
            eps += "%%BeginPreview: " + QByteArray::number(grey.width()) + ' '
                + QByteArray::number(grey.height()) + " 8 "
                + QByteArray::number(grey.height() * lines) + "\n";
            for (int y = 0; y < grey.height(); ++y) {
                const uchar *line = grey.constScanLine(y);
                QByteArray hex;
                for (int x = 0; x < grey.width(); ++x)
                    hex += QByteArray(1, char(line[x])).toHex();
                for (int at = 0; at < hex.size(); at += 64)
                    eps += "% " + hex.mid(at, 64) + "\n";
            }
            eps += "%%EndPreview\n";
        }
    }

    eps += "%%BeginProlog\n%%EndProlog\n%%Page: 1 1\n";
    eps += "save\n";
    // PostScript measures up from the foot; the application measures down
    // from the head, so the page is turned over once here and the engine
    // never has to think about it again.
    eps += "0 " + num(box.height()) + " translate\n";
    eps += num(1.0 / perPoint) + ' ' + num(-1.0 / perPoint) + " scale\n";
    if (options.overprintBlack)
        eps += "/setoverprint where {pop} {/setoverprint {pop} def} ifelse\n";
    else
        eps += "/setoverprint {pop} def\n";
    eps += body;
    eps += "restore\n%%EOF\n";

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        result.error = QStringLiteral("%1 could not be opened for writing: %2")
                           .arg(path, file.errorString());
        return result;
    }
    file.write(eps);
    file.close();

    result.ok = true;
    result.file = path;
    result.spotInks = engine.spotsUsed();
    if (engine.flattenedAnything())
        result.warnings << QStringLiteral(
            "PostScript has no transparency, so the transparent objects and the "
            "pictures with an alpha channel were composited against white.");
    if (options.level == PostScriptLevel::Level2)
        result.warnings << QStringLiteral(
            "Level 2 has no smooth shadings, so gradients were written as the flat "
            "colours either side of them. Choose Level 3 to keep them.");
    return result;
}

} // namespace Out
