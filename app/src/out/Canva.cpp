#include "Canva.h"

#include "../pic/ImageStore.h"
#include "PdfExport.h"
#include "PictureExport.h"
#include "Zip.h"

#include <QBuffer>

#include <algorithm>
#include <array>
#include <QDir>
#include <QFileInfo>
#include <QXmlStreamReader>

namespace Out {
namespace {

/** English Metric Units per point. OOXML measures in EMU — 914400 to the
 *  inch — and a point is 1/72 inch, so this is the only conversion the
 *  bridge needs and it is exact. */
constexpr double kEmuPerPoint = 914400.0 / 72.0;

qint64 emu(double points)
{
    return qint64(qRound(points * kEmuPerPoint));
}

double pointsFromEmu(qint64 value)
{
    return value / kEmuPerPoint;
}

QString escape(const QString &text)
{
    QString out = text;
    out.replace(QLatin1Char('&'), QLatin1String("&amp;"));
    out.replace(QLatin1Char('<'), QLatin1String("&lt;"));
    out.replace(QLatin1Char('>'), QLatin1String("&gt;"));
    out.replace(QLatin1Char('"'), QLatin1String("&quot;"));
    return out;
}

const char *const kMaster =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<p:sldMaster xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" "
    "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" "
    "xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\">"
    "<p:cSld><p:spTree><p:nvGrpSpPr><p:cNvPr id=\"1\" name=\"\"/><p:cNvGrpSpPr/>"
    "<p:nvPr/></p:nvGrpSpPr><p:grpSpPr/></p:spTree></p:cSld>"
    "<p:clrMap bg1=\"lt1\" tx1=\"dk1\" bg2=\"lt2\" tx2=\"dk2\" accent1=\"accent1\" "
    "accent2=\"accent2\" accent3=\"accent3\" accent4=\"accent4\" accent5=\"accent5\" "
    "accent6=\"accent6\" hlink=\"hlink\" folHlink=\"folHlink\"/>"
    "<p:sldLayoutIdLst><p:sldLayoutId id=\"2147483649\" r:id=\"rId1\"/></p:sldLayoutIdLst>"
    "</p:sldMaster>";

const char *const kLayout =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<p:sldLayout xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" "
    "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" "
    "xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\" "
    "type=\"blank\" preserve=\"1\">"
    "<p:cSld name=\"Blank\"><p:spTree><p:nvGrpSpPr><p:cNvPr id=\"1\" name=\"\"/>"
    "<p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr><p:grpSpPr/></p:spTree></p:cSld>"
    "<p:clrMapOvr><a:overrideClrMapping/></p:clrMapOvr></p:sldLayout>";

const char *const kTheme =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<a:theme xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" "
    "name=\"Office Theme\"><a:themeElements><a:clrScheme name=\"Office\">"
    "<a:dk1><a:sysClr val=\"windowText\" lastClr=\"000000\"/></a:dk1>"
    "<a:lt1><a:sysClr val=\"window\" lastClr=\"FFFFFF\"/></a:lt1>"
    "<a:dk2><a:srgbClr val=\"44546A\"/></a:dk2><a:lt2><a:srgbClr val=\"E7E6E6\"/></a:lt2>"
    "<a:accent1><a:srgbClr val=\"4472C4\"/></a:accent1>"
    "<a:accent2><a:srgbClr val=\"ED7D31\"/></a:accent2>"
    "<a:accent3><a:srgbClr val=\"A5A5A5\"/></a:accent3>"
    "<a:accent4><a:srgbClr val=\"FFC000\"/></a:accent4>"
    "<a:accent5><a:srgbClr val=\"5B9BD5\"/></a:accent5>"
    "<a:accent6><a:srgbClr val=\"70AD47\"/></a:accent6>"
    "<a:hlink><a:srgbClr val=\"0563C1\"/></a:hlink>"
    "<a:folHlink><a:srgbClr val=\"954F72\"/></a:folHlink></a:clrScheme>"
    "<a:fontScheme name=\"Office\"><a:majorFont><a:latin typeface=\"Calibri Light\"/>"
    "<a:ea typeface=\"\"/><a:cs typeface=\"\"/></a:majorFont>"
    "<a:minorFont><a:latin typeface=\"Calibri\"/><a:ea typeface=\"\"/>"
    "<a:cs typeface=\"\"/></a:minorFont></a:fontScheme>"
    "<a:fmtScheme name=\"Office\"><a:fillStyleLst>"
    "<a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
    "<a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
    "<a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:fillStyleLst>"
    "<a:lnStyleLst><a:ln w=\"6350\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:ln>"
    "<a:ln w=\"12700\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:ln>"
    "<a:ln w=\"19050\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:ln>"
    "</a:lnStyleLst><a:effectStyleLst><a:effectStyle><a:effectLst/></a:effectStyle>"
    "<a:effectStyle><a:effectLst/></a:effectStyle>"
    "<a:effectStyle><a:effectLst/></a:effectStyle></a:effectStyleLst>"
    "<a:bgFillStyleLst><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
    "<a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
    "<a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:bgFillStyleLst>"
    "</a:fmtScheme></a:themeElements></a:theme>";

QString picture(int id, const QString &name, const QString &rid, const QRectF &box)
{
    return QStringLiteral(
               "<p:pic><p:nvPicPr><p:cNvPr id=\"%1\" name=\"%2\"/><p:cNvPicPr/><p:nvPr/>"
               "</p:nvPicPr><p:blipFill><a:blip r:embed=\"%3\"/><a:stretch><a:fillRect/>"
               "</a:stretch></p:blipFill><p:spPr><a:xfrm><a:off x=\"%4\" y=\"%5\"/>"
               "<a:ext cx=\"%6\" cy=\"%7\"/></a:xfrm>"
               "<a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom></p:spPr></p:pic>")
        .arg(id)
        .arg(escape(name), rid)
        .arg(emu(box.left()))
        .arg(emu(box.top()))
        .arg(emu(box.width()))
        .arg(emu(box.height()));
}

QString textBox(int id, const QString &name, const QRectF &box, const QString &text,
                double sizePoints, const QColor &colour)
{
    QString body;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        if (line.trimmed().isEmpty()) {
            body += QStringLiteral("<a:p/>");
            continue;
        }
        body += QStringLiteral(
                    "<a:p><a:r><a:rPr lang=\"en-GB\" dirty=\"0\" sz=\"%1\">"
                    "<a:solidFill><a:srgbClr val=\"%2\"/></a:solidFill></a:rPr>"
                    "<a:t>%3</a:t></a:r></a:p>")
                    .arg(qMax(100, int(sizePoints * 100)))
                    .arg(QStringLiteral("%1%2%3")
                             .arg(colour.red(), 2, 16, QLatin1Char('0'))
                             .arg(colour.green(), 2, 16, QLatin1Char('0'))
                             .arg(colour.blue(), 2, 16, QLatin1Char('0'))
                             .toUpper(),
                         escape(line));
    }
    if (body.isEmpty())
        body = QStringLiteral("<a:p/>");
    return QStringLiteral(
               "<p:sp><p:nvSpPr><p:cNvPr id=\"%1\" name=\"%2\"/><p:cNvSpPr txBox=\"1\"/>"
               "<p:nvPr/></p:nvSpPr><p:spPr><a:xfrm><a:off x=\"%3\" y=\"%4\"/>"
               "<a:ext cx=\"%5\" cy=\"%6\"/></a:xfrm>"
               "<a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom><a:noFill/></p:spPr>"
               "<p:txBody><a:bodyPr wrap=\"square\" rtlCol=\"0\"><a:spAutoFit/></a:bodyPr>"
               "<a:lstStyle/>%7</p:txBody></p:sp>")
        .arg(id)
        .arg(escape(name))
        .arg(emu(box.left()))
        .arg(emu(box.top()))
        .arg(emu(box.width()))
        .arg(emu(box.height()))
        .arg(body);
}

QString relationships(const QVector<std::array<QString, 3>> &rels)
{
    QString out = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Relationships "
        "xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">");
    for (const auto &rel : rels)
        out += QStringLiteral("<Relationship Id=\"%1\" Type=\"%2\" Target=\"%3\"/>")
                   .arg(rel[0], rel[1], rel[2]);
    return out + QStringLiteral("</Relationships>");
}

const QString kRelSlide =
    QStringLiteral("http://schemas.openxmlformats.org/officeDocument/2006/relationships/slide");
const QString kRelLayout = QStringLiteral(
    "http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideLayout");
const QString kRelMaster = QStringLiteral(
    "http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideMaster");
const QString kRelTheme =
    QStringLiteral("http://schemas.openxmlformats.org/officeDocument/2006/relationships/theme");
const QString kRelImage =
    QStringLiteral("http://schemas.openxmlformats.org/officeDocument/2006/relationships/image");

/** The plain text a text object shows, as the slide's text box will carry
 *  it. One paragraph per line, which is what PowerPoint means by a line. */
QString textOf(const Doc::Publication *publication, const Doc::PageObject &object)
{
    if (const Text::Story *story = publication->storyForFrame(object.id)) {
        QStringList lines;
        for (const Text::Paragraph &paragraph : story->paragraphs)
            lines << paragraph.text;
        return lines.join(QLatin1Char('\n')).trimmed();
    }
    if (object.field != Doc::Field::None)
        return publication->fieldText(object.field, publication->currentPageIndex());
    return object.text.trimmed();
}

} // namespace

QString canvaFormatToken(CanvaFormat format)
{
    switch (format) {
    case CanvaFormat::PowerPoint: return QStringLiteral("pptx");
    case CanvaFormat::Pdf: return QStringLiteral("pdf");
    case CanvaFormat::Images: return QStringLiteral("images");
    }
    return QStringLiteral("pptx");
}

CanvaFormat canvaFormatFromToken(const QString &token, bool *ok)
{
    if (ok)
        *ok = true;
    if (token == QLatin1String("pptx"))
        return CanvaFormat::PowerPoint;
    if (token == QLatin1String("pdf"))
        return CanvaFormat::Pdf;
    if (token == QLatin1String("images"))
        return CanvaFormat::Images;
    if (ok)
        *ok = false;
    return CanvaFormat::PowerPoint;
}

QString canvaFormatName(CanvaFormat format)
{
    switch (format) {
    case CanvaFormat::PowerPoint: return QStringLiteral("PowerPoint (.pptx)");
    case CanvaFormat::Pdf: return QStringLiteral("PDF");
    case CanvaFormat::Images: return QStringLiteral("Images — one PNG per page");
    }
    return QString();
}

QString canvaFormatWhat(CanvaFormat format)
{
    switch (format) {
    case CanvaFormat::PowerPoint:
        return QStringLiteral(
            "The round trip. Canva both reads and writes PowerPoint, and your text "
            "frames arrive as real text boxes you can still edit. The rest of the "
            "design comes across as the slide's background picture.");
    case CanvaFormat::Pdf:
        return QStringLiteral(
            "One page per sheet. Canva's Upload takes it, and what arrives is a "
            "picture of each page rather than anything editable.");
    case CanvaFormat::Images:
        return QStringLiteral(
            "One PNG per page, into a folder. Upload them as elements when you want "
            "to build something new around the design rather than edit it.");
    }
    return QString();
}

bool isPdf(const QString &path)
{
    return path.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive);
}

QString canvaOpenFilter()
{
    return QStringLiteral(
        "Everything Canva writes (*.pptx *.pdf *.png *.jpg *.jpeg *.svg);;"
        "PowerPoint (*.pptx);;PDF (*.pdf);;Pictures (*.png *.jpg *.jpeg *.svg);;"
        "All files (*)");
}

// ------------------------------------------------------------------- export

CanvaResult exportForCanva(const Doc::Publication *publication,
                           const CanvaExportOptions &options, const QString &path)
{
    CanvaResult result;
    if (!publication || publication->pageCount() == 0) {
        result.error = QStringLiteral("there is no publication to export");
        return result;
    }

    if (options.format == CanvaFormat::Pdf) {
        // Canva's Upload wants an ordinary RGB PDF, not a press file.
        PdfOptions pdf = PdfOptions::forProfile(PdfProfile::Standard);
        pdf.title = publication->name();
        const PdfResult written = publishPdf(publication, Job::composite(), pdf, path);
        result.ok = written.ok;
        result.error = written.error;
        result.warnings = written.warnings;
        result.files = written.files;
        result.pages = written.pages;
        return result;
    }

    if (options.format == CanvaFormat::Images) {
        PictureRequest request;
        request.format = QStringLiteral("png");
        request.area = PictureArea::Publication;
        request.sizeBy = SizeBy::Scale;
        request.scale = options.rasterScale * 100.0;
        const QDir folder(path);
        if (!folder.exists() && !QDir().mkpath(path)) {
            result.error = QStringLiteral("%1 could not be created").arg(path);
            return result;
        }
        const PictureResult written =
            exportPicture(publication, request, folder.filePath(QStringLiteral("page.png")));
        result.ok = written.ok;
        result.error = written.error;
        result.files = written.files;
        result.pages = written.files.size();
        return result;
    }

    // --- PowerPoint -------------------------------------------------------
    const Doc::PageSetup setup = publication->setup();
    const int pages = publication->pageCount();
    QVector<Zip::Entry> entries;
    QStringList slideOverrides;
    QString slideIds;
    QVector<std::array<QString, 3>> presentationRels;

    for (int page = 0; page < pages; ++page) {
        // 1. the page as the slide's background picture.
        PictureRequest request;
        request.format = QStringLiteral("png");
        request.area = PictureArea::Page;
        request.page = page;
        request.sizeBy = SizeBy::Scale;
        request.scale = options.rasterScale * 100.0;
        const QImage raster = renderPicture(publication, request);
        QByteArray png;
        if (!raster.isNull()) {
            QBuffer buffer(&png);
            buffer.open(QIODevice::WriteOnly);
            raster.save(&buffer, "PNG");
        }
        const QString media = QStringLiteral("media/image%1.png").arg(page + 1);
        if (!png.isEmpty())
            entries.append({QStringLiteral("ppt/") + media, png, false});

        QString shapes =
            png.isEmpty()
                ? QString()
                : picture(10, QStringLiteral("Background"), QStringLiteral("rId2"),
                          QRectF(0, 0, setup.width, setup.height));

        // 2. every text frame as a real, editable PowerPoint text box over
        //    the top. This is what makes the round trip worth taking: the
        //    design is visible and the words are still words.
        int id = 11;
        if (options.editableText) {
            for (const Doc::PageObject &object : publication->objectsInPaintOrder(page)) {
                if (object.hidden || !Doc::isTextual(object.type))
                    continue;
                const QString text = textOf(publication, object);
                if (text.isEmpty())
                    continue;
                double size = object.style.size;
                QColor colour = Ink::display(object.style.colour, publication->inkContext());
                if (const Text::Story *story = publication->storyForFrame(object.id)) {
                    if (!story->paragraphs.isEmpty()) {
                        const Text::ResolvedChar resolved = publication->textStyles().resolve(
                            *story, story->paragraphs.first(),
                            story->paragraphs.first().formatAt(0));
                        size = resolved.size;
                        colour = Ink::display(resolved.colour, publication->inkContext());
                    }
                }
                if (!colour.isValid())
                    colour = QColor(Qt::black);
                shapes += textBox(id, QStringLiteral("Text %1").arg(id), object.box, text,
                                  size, colour);
                ++id;
            }
        }

        const QString slide =
            QStringLiteral(
                "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
                "<p:sld xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" "
                "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/"
                "relationships\" "
                "xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\">"
                "<p:cSld><p:spTree><p:nvGrpSpPr><p:cNvPr id=\"1\" name=\"\"/>"
                "<p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr><p:grpSpPr/>%1</p:spTree></p:cSld>"
                "<p:clrMapOvr><a:overrideClrMapping/></p:clrMapOvr></p:sld>")
                .arg(shapes);
        entries.append({QStringLiteral("ppt/slides/slide%1.xml").arg(page + 1),
                        slide.toUtf8(), false});

        QVector<std::array<QString, 3>> rels{
            {QStringLiteral("rId1"), kRelLayout,
             QStringLiteral("../slideLayouts/slideLayout1.xml")}};
        if (!png.isEmpty())
            rels.append({QStringLiteral("rId2"), kRelImage, QStringLiteral("../") + media});
        entries.append({QStringLiteral("ppt/slides/_rels/slide%1.xml.rels").arg(page + 1),
                        relationships(rels).toUtf8(), false});

        slideOverrides
            << QStringLiteral("<Override PartName=\"/ppt/slides/slide%1.xml\" "
                              "ContentType=\"application/vnd.openxmlformats-officedocument."
                              "presentationml.slide+xml\"/>")
                   .arg(page + 1);
        slideIds += QStringLiteral("<p:sldId id=\"%1\" r:id=\"rId%2\"/>")
                        .arg(255 + page + 1)
                        .arg(page + 1);
        presentationRels.append({QStringLiteral("rId%1").arg(page + 1), kRelSlide,
                                 QStringLiteral("slides/slide%1.xml").arg(page + 1)});
    }

    presentationRels.append({QStringLiteral("rId%1").arg(pages + 1), kRelMaster,
                             QStringLiteral("slideMasters/slideMaster1.xml")});
    presentationRels.append({QStringLiteral("rId%1").arg(pages + 2), kRelTheme,
                             QStringLiteral("theme/theme1.xml")});

    entries.append(
        {QStringLiteral("ppt/presentation.xml"),
         QStringLiteral(
             "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
             "<p:presentation "
             "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" "
             "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/"
             "relationships\" "
             "xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\">"
             "<p:sldMasterIdLst><p:sldMasterId id=\"2147483648\" r:id=\"rId%1\"/>"
             "</p:sldMasterIdLst><p:sldIdLst>%2</p:sldIdLst>"
             "<p:sldSz cx=\"%3\" cy=\"%4\"/><p:notesSz cx=\"6858000\" cy=\"9144000\"/>"
             "</p:presentation>")
             .arg(pages + 1)
             .arg(slideIds)
             .arg(emu(setup.width))
             .arg(emu(setup.height))
             .toUtf8(),
         false});
    entries.append({QStringLiteral("ppt/_rels/presentation.xml.rels"),
                    relationships(presentationRels).toUtf8(), false});
    entries.append({QStringLiteral("ppt/slideMasters/slideMaster1.xml"),
                    QByteArray(kMaster), false});
    entries.append({QStringLiteral("ppt/slideMasters/_rels/slideMaster1.xml.rels"),
                    relationships({{QStringLiteral("rId1"), kRelLayout,
                                    QStringLiteral("../slideLayouts/slideLayout1.xml")},
                                   {QStringLiteral("rId2"), kRelTheme,
                                    QStringLiteral("../theme/theme1.xml")}})
                        .toUtf8(),
                    false});
    entries.append({QStringLiteral("ppt/slideLayouts/slideLayout1.xml"),
                    QByteArray(kLayout), false});
    entries.append({QStringLiteral("ppt/slideLayouts/_rels/slideLayout1.xml.rels"),
                    relationships({{QStringLiteral("rId1"), kRelMaster,
                                    QStringLiteral("../slideMasters/slideMaster1.xml")}})
                        .toUtf8(),
                    false});
    entries.append({QStringLiteral("ppt/theme/theme1.xml"), QByteArray(kTheme), false});
    entries.append(
        {QStringLiteral("_rels/.rels"),
         relationships({{QStringLiteral("rId1"),
                         QStringLiteral("http://schemas.openxmlformats.org/"
                                        "officeDocument/2006/relationships/officeDocument"),
                         QStringLiteral("ppt/presentation.xml")}})
             .toUtf8(),
         false});

    const QString contentTypes =
        QStringLiteral(
            "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
            "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
            "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-"
            "package.relationships+xml\"/>"
            "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
            "<Default Extension=\"png\" ContentType=\"image/png\"/>"
            "<Override PartName=\"/ppt/presentation.xml\" ContentType=\"application/vnd."
            "openxmlformats-officedocument.presentationml.presentation.main+xml\"/>"
            "<Override PartName=\"/ppt/slideMasters/slideMaster1.xml\" ContentType="
            "\"application/vnd.openxmlformats-officedocument.presentationml.slideMaster+"
            "xml\"/>"
            "<Override PartName=\"/ppt/slideLayouts/slideLayout1.xml\" ContentType="
            "\"application/vnd.openxmlformats-officedocument.presentationml.slideLayout+"
            "xml\"/>"
            "<Override PartName=\"/ppt/theme/theme1.xml\" ContentType=\"application/vnd."
            "openxmlformats-officedocument.theme+xml\"/>%1</Types>")
            .arg(slideOverrides.join(QString()));
    // `[Content_Types].xml` first: it is not required to be, and enough
    // readers assume it that putting it anywhere else is asking for trouble.
    entries.prepend({QStringLiteral("[Content_Types].xml"), contentTypes.toUtf8(), false});

    if (!Zip::writeFile(path, entries, &result.error))
        return result;

    result.ok = true;
    result.files << path;
    result.pages = pages;
    if (!options.editableText)
        result.warnings << QStringLiteral(
            "The slides are pictures only. Nothing on them can be edited in Canva.");
    else
        result.warnings << QStringLiteral(
            "Text frames arrive in Canva as editable text boxes over a picture of the "
            "page. Shapes, pictures and effects are in that picture rather than being "
            "objects of their own.");
    return result;
}

// ------------------------------------------------------------------- import

namespace {

/** A slide's shapes, read out of its XML. Only the two things a Canva or
 *  PowerPoint slide actually carries that a page can hold: pictures, and
 *  shapes with text in them. */
struct Shape
{
    bool isPicture = false;
    QString embedId;
    QString text;
    QRectF box;
    double size = 12;
    QColor colour = QColor(Qt::black);
};

QVector<Shape> readSlide(const QByteArray &xml)
{
    QVector<Shape> shapes;
    QXmlStreamReader reader(xml);
    Shape current;
    bool inShape = false;
    bool inPicture = false;
    QStringList paragraphs;
    QString paragraph;
    bool haveBox = false;

    const auto flush = [&] {
        if (!inShape && !inPicture)
            return;
        if (!paragraph.isEmpty())
            paragraphs << paragraph;
        current.isPicture = inPicture;
        current.text = paragraphs.join(QLatin1Char('\n')).trimmed();
        if (current.isPicture ? !current.embedId.isEmpty() : !current.text.isEmpty())
            shapes.append(current);
        current = Shape();
        paragraphs.clear();
        paragraph.clear();
        inShape = inPicture = false;
        haveBox = false;
    };

    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            const QStringView name = reader.name();
            if (name == QLatin1String("sp")) {
                flush();
                inShape = true;
            } else if (name == QLatin1String("pic")) {
                flush();
                inPicture = true;
            } else if (name == QLatin1String("blip")) {
                current.embedId = reader.attributes()
                                      .value(QStringLiteral("http://schemas.openxmlformats"
                                                            ".org/officeDocument/2006/"
                                                            "relationships"),
                                             QStringLiteral("embed"))
                                      .toString();
            } else if (name == QLatin1String("off") && !haveBox) {
                current.box.moveLeft(
                    pointsFromEmu(reader.attributes().value(QStringLiteral("x")).toLongLong()));
                current.box.moveTop(
                    pointsFromEmu(reader.attributes().value(QStringLiteral("y")).toLongLong()));
            } else if (name == QLatin1String("ext") && !haveBox) {
                current.box.setWidth(pointsFromEmu(
                    reader.attributes().value(QStringLiteral("cx")).toLongLong()));
                current.box.setHeight(pointsFromEmu(
                    reader.attributes().value(QStringLiteral("cy")).toLongLong()));
                haveBox = true;
            } else if (name == QLatin1String("rPr")) {
                const auto size = reader.attributes().value(QStringLiteral("sz"));
                if (!size.isEmpty())
                    current.size = qMax(4.0, size.toDouble() / 100.0);
            } else if (name == QLatin1String("srgbClr")) {
                const QString value = reader.attributes().value(QStringLiteral("val")).toString();
                if (value.size() == 6)
                    current.colour = QColor(QStringLiteral("#") + value);
            } else if (name == QLatin1String("p")) {
                if (!paragraph.isEmpty())
                    paragraphs << paragraph;
                paragraph.clear();
            } else if (name == QLatin1String("t")) {
                paragraph += reader.readElementText();
            }
        } else if (reader.isEndElement()) {
            const QStringView name = reader.name();
            if (name == QLatin1String("sp") || name == QLatin1String("pic"))
                flush();
        }
    }
    flush();
    return shapes;
}

} // namespace

Doc::Publication *importFromCanva(const QString &path, QString *error)
{
    const auto fail = [error](const QString &why) -> Doc::Publication * {
        if (error)
            *error = why;
        return nullptr;
    };
    if (isPdf(path))
        return fail(QStringLiteral("A PDF goes through File ▸ Import ▸ PDF, which already "
                                   "reads one properly."));

    if (!path.endsWith(QLatin1String(".pptx"), Qt::CaseInsensitive)) {
        // A picture: one page the size of the picture, with the picture on
        // it. Exactly what the Python app does, and the right answer — a
        // flattened Canva download has nothing else in it to find.
        const Pic::Bits bits = Pic::read(path);
        if (bits.isNull())
            return fail(QStringLiteral("%1 could not be read as a picture.")
                            .arg(QFileInfo(path).fileName()));
        auto *publication = Doc::Publication::createDefault();
        publication->setName(QFileInfo(path).completeBaseName());
        Doc::PageSetup setup = publication->setup();
        setup.width = qMax(1.0, bits.natural.width());
        setup.height = qMax(1.0, bits.natural.height());
        setup.marginLeft = setup.marginRight = setup.marginTop = setup.marginBottom = 0;
        publication->setSetup(setup);
        publication->placePicture(QRectF(0, 0, setup.width, setup.height), path, true);
        publication->setModified(true);
        return publication;
    }

    QString zipError;
    const QHash<QString, QByteArray> parts = Zip::readAll(path, &zipError);
    if (parts.isEmpty())
        return fail(zipError.isEmpty()
                        ? QStringLiteral("%1 is not a PowerPoint file.")
                              .arg(QFileInfo(path).fileName())
                        : zipError);

    // The slide size, and the slide order, both come out of presentation.xml
    // — a `.pptx` whose slides are read in file-name order is a deck in the
    // wrong order as soon as anyone has moved a slide.
    double width = 960;
    double height = 540;
    QStringList slideParts;
    QHash<QString, QString> relationshipTargets;

    QXmlStreamReader presentation(parts.value(QStringLiteral("ppt/presentation.xml")));
    QStringList slideRelIds;
    while (!presentation.atEnd()) {
        presentation.readNext();
        if (!presentation.isStartElement())
            continue;
        if (presentation.name() == QLatin1String("sldSz")) {
            width = pointsFromEmu(
                presentation.attributes().value(QStringLiteral("cx")).toLongLong());
            height = pointsFromEmu(
                presentation.attributes().value(QStringLiteral("cy")).toLongLong());
        } else if (presentation.name() == QLatin1String("sldId")) {
            slideRelIds << presentation.attributes()
                               .value(QStringLiteral("http://schemas.openxmlformats.org/"
                                                     "officeDocument/2006/relationships"),
                                      QStringLiteral("id"))
                               .toString();
        }
    }
    QXmlStreamReader presentationRels(
        parts.value(QStringLiteral("ppt/_rels/presentation.xml.rels")));
    while (!presentationRels.atEnd()) {
        presentationRels.readNext();
        if (presentationRels.isStartElement()
            && presentationRels.name() == QLatin1String("Relationship"))
            relationshipTargets.insert(
                presentationRels.attributes().value(QStringLiteral("Id")).toString(),
                presentationRels.attributes().value(QStringLiteral("Target")).toString());
    }
    for (const QString &id : slideRelIds) {
        QString target = relationshipTargets.value(id);
        if (target.isEmpty())
            continue;
        while (target.startsWith(QLatin1String("../")))
            target = target.mid(3);
        slideParts << QStringLiteral("ppt/") + target;
    }
    if (slideParts.isEmpty()) {
        QStringList found;
        for (auto it = parts.constBegin(); it != parts.constEnd(); ++it)
            if (it.key().startsWith(QLatin1String("ppt/slides/slide"))
                && it.key().endsWith(QLatin1String(".xml")))
                found << it.key();
        std::sort(found.begin(), found.end(), [](const QString &a, const QString &b) {
            const auto number = [](const QString &name) {
                QString digits;
                for (QChar c : name)
                    if (c.isDigit())
                        digits += c;
                return digits.toInt();
            };
            return number(a) < number(b);
        });
        slideParts = found;
    }
    if (slideParts.isEmpty())
        return fail(QStringLiteral("%1 has no slides in it.").arg(QFileInfo(path).fileName()));

    auto *publication = Doc::Publication::createDefault();
    publication->setName(QFileInfo(path).completeBaseName());
    Doc::PageSetup setup = publication->setup();
    setup.width = qMax(50.0, width);
    setup.height = qMax(50.0, height);
    setup.marginLeft = setup.marginRight = setup.marginTop = setup.marginBottom = 0;
    setup.kind = Doc::Impose::Kind::Regular;
    setup.imposition = Doc::Impose::Mode::None;
    publication->setSetup(setup);
    while (publication->pageCount() < slideParts.size())
        publication->addPage();

    for (int index = 0; index < slideParts.size(); ++index) {
        publication->setCurrentPageIndex(index);
        const QString part = slideParts.at(index);
        // The slide's own relationships, so `r:embed` finds the media.
        const QString relsPart = QStringLiteral("ppt/slides/_rels/%1.rels")
                                     .arg(QFileInfo(part).fileName());
        QHash<QString, QString> media;
        QXmlStreamReader rels(parts.value(relsPart));
        while (!rels.atEnd()) {
            rels.readNext();
            if (!rels.isStartElement() || rels.name() != QLatin1String("Relationship"))
                continue;
            if (!rels.attributes().value(QStringLiteral("Type")).endsWith(
                    QLatin1String("/image")))
                continue;
            QString target = rels.attributes().value(QStringLiteral("Target")).toString();
            while (target.startsWith(QLatin1String("../")))
                target = target.mid(3);
            media.insert(rels.attributes().value(QStringLiteral("Id")).toString(),
                         QStringLiteral("ppt/") + target);
        }

        for (const Shape &shape : readSlide(parts.value(part))) {
            QRectF box = shape.box;
            if (box.isEmpty())
                box = QRectF(0, 0, setup.width, setup.height);
            if (shape.isPicture) {
                const QString mediaPart = media.value(shape.embedId);
                const QByteArray bytes = parts.value(mediaPart);
                if (bytes.isEmpty())
                    continue;
                const QString suffix = QFileInfo(mediaPart).suffix().toLower();
                const QString mime = suffix == QLatin1String("jpg")
                                             || suffix == QLatin1String("jpeg")
                                         ? QStringLiteral("jpeg")
                                     : suffix == QLatin1String("gif") ? QStringLiteral("gif")
                                     : suffix == QLatin1String("svg")
                                         ? QStringLiteral("svg+xml")
                                         : QStringLiteral("png");
                const QString key = publication->addAsset(
                    QStringLiteral("data:image/%1;base64,%2")
                        .arg(mime, QString::fromLatin1(bytes.toBase64())));
                Doc::PageObject object;
                object.type = Doc::ObjectType::Picture;
                object.name = QFileInfo(mediaPart).fileName();
                object.box = box;
                object.source = QStringLiteral("asset:") + key;
                object.picture.fit = Pic::Fit::StretchToFit;
                publication->addObject(object);
                continue;
            }
            const QString frame = publication->addTextFrame(box);
            const QString storyId = publication->storyIdForFrame(frame);
            if (const Text::Story *existing = publication->story(storyId)) {
                Text::Story story = *existing;
                story.paragraphs.clear();
                for (const QString &line : shape.text.split(QLatin1Char('\n'))) {
                    Text::Paragraph paragraph;
                    paragraph.text = line;
                    paragraph.normalise();
                    story.paragraphs.append(paragraph);
                }
                publication->setStory(story);
            }
            if (const Doc::PageObject *object = publication->object(frame)) {
                Doc::PageObject edited = *object;
                edited.style.size = shape.size;
                edited.style.colour = Ink::Colour::fromQColor(shape.colour);
                publication->updateObject(edited);
            }
        }
    }

    publication->setCurrentPageIndex(0);
    publication->setModified(true);
    return publication;
}

} // namespace Out
