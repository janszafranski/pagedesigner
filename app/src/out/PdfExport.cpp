#include "PdfExport.h"

#include "../content/Toc.h"
#include "../doc/Hyperlink.h"
#include "PdfPassThrough.h"
#include "../ui/Render.h"

#include <QBuffer>
#include <QDateTime>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QUuid>
#include <QtMath>

#include <algorithm>

namespace Out {
namespace {

struct ProfileEntry
{
    const char *token;
    const char *name;
    const char *what;
    const char *version;   //!< the PDF version written in the header
    const char *xVersion;  //!< /GTS_PDFXVersion, or ""
    const char *xConform;  //!< /GTS_PDFXConformance, or ""
    ColourModel colour;
    bool transparency;
};

const ProfileEntry kProfiles[] = {
    {"standard", "Standard PDF",
     "An ordinary PDF at screen resolution. No printing standard is claimed.",
     "1.6", "", "", ColourModel::Rgb, true},
    {"press", "Press quality",
     "Full resolution in process ink, with the job's bleed and marks. For a "
     "printer who has not asked for PDF/X.",
     "1.6", "", "", ColourModel::Cmyk, true},
    {"screen", "Smallest file",
     "RGB, downsampled to 96 dpi and JPEG-compressed. A file to email.",
     "1.6", "", "", ColourModel::Rgb, true},
    {"ebook", "Reading on a screen",
     "RGB at 150 dpi, bookmarks on, no marks and no bleed.",
     "1.6", "", "", ColourModel::Rgb, true},
    {"x1", "PDF/X-1 (ISO 15930-1)",
     "Process ink and spot ink only, no transparency, blind exchange. The "
     "oldest and strictest of the five.",
     "1.4", "PDF/X-1:2001", "PDF/X-1:2001", ColourModel::Cmyk, false},
    {"x1a", "PDF/X-1a (ISO 15930-4)",
     "As X-1, as most printers mean it. Everything is embedded and nothing is "
     "left for the printer to decide.",
     "1.4", "PDF/X-1a:2003", "PDF/X-1a:2003", ColourModel::Cmyk, false},
    {"x3", "PDF/X-3 (ISO 15930-6)",
     "As X-1a, and colour-managed RGB is allowed as well as ink. Still no "
     "transparency.",
     "1.4", "PDF/X-3:2003", "", ColourModel::Cmyk, false},
    {"x4", "PDF/X-4 (ISO 15930-7)",
     "Live transparency and layers, kept rather than flattened. What a modern "
     "press wants.",
     "1.6", "PDF/X-4", "", ColourModel::Cmyk, true},
    {"x5", "PDF/X-5 (ISO 15930-8)",
     "As X-4, and the printing condition may be referenced rather than "
     "embedded — for a printer who has told you which profile they use.",
     "1.6", "PDF/X-5", "", ColourModel::Cmyk, true},
};

const ProfileEntry &entryFor(PdfProfile profile)
{
    const int index = int(profile);
    return kProfiles[index >= 0 && index < int(std::size(kProfiles)) ? index : 0];
}

struct TransitionEntry
{
    const char *token;
    const char *name;
    const char *pdf; //!< the /S value, or "" for no transition
};

const TransitionEntry kTransitions[] = {
    {"none", "None", ""},
    {"split", "Split", "Split"},
    {"blinds", "Blinds", "Blinds"},
    {"box", "Box", "Box"},
    {"wipe", "Wipe", "Wipe"},
    {"dissolve", "Dissolve", "Dissolve"},
    {"glitter", "Glitter", "Glitter"},
    {"fade", "Fade", "Fade"},
    {"push", "Push", "Push"},
    {"cover", "Cover", "Cover"},
    {"uncover", "Uncover", "Uncover"},
};

/** The XMP packet.
 *
 *  Every PDF/X file has to have one and it has to agree with the Info
 *  dictionary, which is the single commonest reason a file fails preflight:
 *  the title in the XMP says one thing and `/Title` says another. So both are
 *  written from the same strings, here, and there is no second place either
 *  can be set. */
QByteArray xmpPacket(const PdfOptions &options, const QString &producer,
                     const QDateTime &when, bool tagged)
{
    const auto escape = [](const QString &text) {
        QString out = text;
        out.replace(QLatin1Char('&'), QLatin1String("&amp;"));
        out.replace(QLatin1Char('<'), QLatin1String("&lt;"));
        out.replace(QLatin1Char('>'), QLatin1String("&gt;"));
        return out;
    };
    const QString stamp = when.toString(Qt::ISODate);
    const ProfileEntry &entry = entryFor(options.profile);

    QString xmp;
    xmp += QStringLiteral("<?xpacket begin=\"\xEF\xBB\xBF\" id=\"W5M0MpCehiHzreSzNTczkc9d\"?>\n");
    xmp += QStringLiteral("<x:xmpmeta xmlns:x=\"adobe:ns:meta/\">\n");
    xmp += QStringLiteral(" <rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">\n");
    xmp += QStringLiteral("  <rdf:Description rdf:about=\"\"\n"
                          "      xmlns:dc=\"http://purl.org/dc/elements/1.1/\"\n"
                          "      xmlns:xmp=\"http://ns.adobe.com/xap/1.0/\"\n"
                          "      xmlns:pdf=\"http://ns.adobe.com/pdf/1.3/\"\n"
                          "      xmlns:pdfx=\"http://ns.adobe.com/pdfx/1.3/\"\n"
                          "      xmlns:pdfaid=\"http://www.aiim.org/pdfa/ns/id/\"\n"
                          "      xmlns:pdfxid=\"http://www.npes.org/pdfx/ns/id/\"\n"
                          "      xmlns:pdfuaid=\"http://www.aiim.org/pdfua/ns/id/\">\n");
    if (!options.title.isEmpty())
        xmp += QStringLiteral("   <dc:title><rdf:Alt><rdf:li xml:lang=\"x-default\">%1"
                              "</rdf:li></rdf:Alt></dc:title>\n")
                   .arg(escape(options.title));
    if (!options.author.isEmpty())
        xmp += QStringLiteral("   <dc:creator><rdf:Seq><rdf:li>%1</rdf:li></rdf:Seq>"
                              "</dc:creator>\n")
                   .arg(escape(options.author));
    if (!options.subject.isEmpty())
        xmp += QStringLiteral("   <dc:description><rdf:Alt><rdf:li xml:lang=\"x-default\">"
                              "%1</rdf:li></rdf:Alt></dc:description>\n")
                   .arg(escape(options.subject));
    if (!options.keywords.isEmpty())
        xmp += QStringLiteral("   <pdf:Keywords>%1</pdf:Keywords>\n")
                   .arg(escape(options.keywords));
    xmp += QStringLiteral("   <pdf:Producer>%1</pdf:Producer>\n").arg(escape(producer));
    xmp += QStringLiteral("   <pdf:Trapped>False</pdf:Trapped>\n");
    xmp += QStringLiteral("   <xmp:CreatorTool>%1</xmp:CreatorTool>\n").arg(escape(producer));
    xmp += QStringLiteral("   <xmp:CreateDate>%1</xmp:CreateDate>\n").arg(stamp);
    xmp += QStringLiteral("   <xmp:ModifyDate>%1</xmp:ModifyDate>\n").arg(stamp);
    xmp += QStringLiteral("   <xmp:MetadataDate>%1</xmp:MetadataDate>\n").arg(stamp);
    if (QLatin1String(entry.xVersion).size() > 0) {
        xmp += QStringLiteral("   <pdfxid:GTS_PDFXVersion>%1</pdfxid:GTS_PDFXVersion>\n")
                   .arg(QLatin1String(entry.xVersion));
        xmp += QStringLiteral("   <pdfx:GTS_PDFXVersion>%1</pdfx:GTS_PDFXVersion>\n")
                   .arg(QLatin1String(entry.xVersion));
        if (QLatin1String(entry.xConform).size() > 0)
            xmp += QStringLiteral("   <pdfx:GTS_PDFXConformance>%1"
                                  "</pdfx:GTS_PDFXConformance>\n")
                       .arg(QLatin1String(entry.xConform));
    }
    // A tagged file says which PDF/UA part it is written to (ISO 14289-1 §5).
    if (tagged)
        xmp += QStringLiteral("   <pdfuaid:part>1</pdfuaid:part>\n");
    xmp += QStringLiteral("  </rdf:Description>\n </rdf:RDF>\n</x:xmpmeta>\n");
    // The trailing whitespace is the convention: a packet with room in it can
    // be rewritten in place by a tool that only wants to change the date.
    xmp += QString(QStringLiteral(" ").repeated(100)) + QStringLiteral("\n");
    xmp += QStringLiteral("<?xpacket end=\"w\"?>");
    return xmp.toUtf8();
}

/** Build the outline tree from a flat, levelled list, and return the
 *  `/Outlines` object. */
Pdf::Ref writeOutline(Pdf::Writer &writer, const QVector<Bookmark> &bookmarks,
                      const QVector<Pdf::Ref> &pages)
{
    if (bookmarks.isEmpty())
        return 0;

    struct Node
    {
        Bookmark mark;
        Pdf::Ref ref = 0;
        QVector<int> children;
        int parent = -1;
    };
    QVector<Node> nodes;
    QVector<int> stack; // one index per level currently open
    for (const Bookmark &mark : bookmarks) {
        Node node;
        node.mark = mark;
        const int level = qMax(1, mark.level);
        while (stack.size() >= level)
            stack.removeLast();
        node.parent = stack.isEmpty() ? -1 : stack.last();
        const int index = nodes.size();
        nodes.append(node);
        if (node.parent >= 0)
            nodes[node.parent].children.append(index);
        stack.append(index);
    }

    const Pdf::Ref root = writer.reserve();
    for (Node &node : nodes)
        node.ref = writer.reserve();

    QVector<int> top;
    for (int i = 0; i < nodes.size(); ++i)
        if (nodes.at(i).parent < 0)
            top.append(i);

    const auto siblings = [&nodes, &top](int index) {
        return nodes.at(index).parent < 0 ? top : nodes.at(nodes.at(index).parent).children;
    };

    for (int i = 0; i < nodes.size(); ++i) {
        const Node &node = nodes.at(i);
        const QVector<int> &row = siblings(i);
        const int at = row.indexOf(i);
        QList<QPair<QString, Pdf::Value>> entries{
            {QStringLiteral("Title"), Pdf::textString(node.mark.title)},
            {QStringLiteral("Parent"),
             Pdf::reference(node.parent < 0 ? root : nodes.at(node.parent).ref)},
        };
        if (at > 0)
            entries.append({QStringLiteral("Prev"), Pdf::reference(nodes.at(row.at(at - 1)).ref)});
        if (at >= 0 && at + 1 < row.size())
            entries.append({QStringLiteral("Next"), Pdf::reference(nodes.at(row.at(at + 1)).ref)});
        if (!node.children.isEmpty()) {
            entries.append({QStringLiteral("First"), Pdf::reference(nodes.at(node.children.first()).ref)});
            entries.append({QStringLiteral("Last"), Pdf::reference(nodes.at(node.children.last()).ref)});
            // A negative count is a node that opens closed, which is PDF's own
            // way of saying it and is what `open` means.
            entries.append({QStringLiteral("Count"),
                            Pdf::integer(node.mark.open ? node.children.size()
                                                        : -node.children.size())});
        }
        const int page = qBound(0, node.mark.page, pages.size() - 1);
        if (!pages.isEmpty())
            entries.append({QStringLiteral("Dest"),
                            Pdf::array({Pdf::reference(pages.at(page)),
                                        Pdf::name(QStringLiteral("Fit"))})});
        writer.write(node.ref, Pdf::dictionary(entries));
    }

    QList<QPair<QString, Pdf::Value>> outline{
        {QStringLiteral("Type"), Pdf::name(QStringLiteral("Outlines"))},
    };
    if (!top.isEmpty()) {
        outline.append({QStringLiteral("First"), Pdf::reference(nodes.at(top.first()).ref)});
        outline.append({QStringLiteral("Last"), Pdf::reference(nodes.at(top.last()).ref)});
        outline.append({QStringLiteral("Count"), Pdf::integer(top.size())});
    }
    writer.write(root, Pdf::dictionary(outline));
    return root;
}

/** One form field's annotation, as a widget. Returns 0 for an object that is
 *  not a field. */
Pdf::Ref writeFormField(Pdf::Writer &writer, const Doc::PageObject &object,
                        const QRectF &pdfRect, Pdf::Ref page, Pdf::Ref acroForm,
                        const QList<QPair<QString, Pdf::Value>> &extra = {})
{
    const Content::FormField &field = object.form;
    if (!field.isSet())
        return 0;

    QList<QPair<QString, Pdf::Value>> annotation{
        {QStringLiteral("Type"), Pdf::name(QStringLiteral("Annot"))},
        {QStringLiteral("Subtype"), Pdf::name(QStringLiteral("Widget"))},
        {QStringLiteral("Rect"), Pdf::rectangle(pdfRect)},
        {QStringLiteral("P"), Pdf::reference(page)},
        {QStringLiteral("T"), Pdf::textString(field.name.isEmpty() ? object.id : field.name)},
        {QStringLiteral("F"), Pdf::integer(4)}, // printable
    };
    Q_UNUSED(acroForm);
    annotation.append(extra);
    if (!field.tooltip.isEmpty())
        annotation.append({QStringLiteral("TU"), Pdf::textString(field.tooltip)});

    // The field flags, from PDF 32000-1 table 221 onwards. Bit 1 is read-only,
    // bit 2 required, and the rest are per type.
    qint64 flags = 0;
    if (field.readOnly)
        flags |= 1;
    if (field.required)
        flags |= 2;

    switch (field.kind) {
    case Content::FieldKind::None:
        return 0;
    case Content::FieldKind::Text:
        annotation.append({QStringLiteral("FT"), Pdf::name(QStringLiteral("Tx"))});
        if (field.multiline)
            flags |= 1 << 12;
        if (field.password)
            flags |= 1 << 13;
        if (field.maximumLength > 0)
            annotation.append({QStringLiteral("MaxLen"), Pdf::integer(field.maximumLength)});
        if (!field.value.isEmpty())
            annotation.append({QStringLiteral("V"), Pdf::textString(field.value)});
        break;
    case Content::FieldKind::CheckBox:
        annotation.append({QStringLiteral("FT"), Pdf::name(QStringLiteral("Btn"))});
        annotation.append({QStringLiteral("V"),
                           Pdf::name(field.checked ? QStringLiteral("Yes")
                                                   : QStringLiteral("Off"))});
        annotation.append({QStringLiteral("AS"),
                           Pdf::name(field.checked ? QStringLiteral("Yes")
                                                   : QStringLiteral("Off"))});
        break;
    case Content::FieldKind::RadioButton:
        annotation.append({QStringLiteral("FT"), Pdf::name(QStringLiteral("Btn"))});
        flags |= 1 << 15; // radio
        flags |= 1 << 14; // no toggle to off
        annotation.append(
            {QStringLiteral("AS"),
             Pdf::name(field.checked ? (field.exportValue.isEmpty() ? field.name
                                                                    : field.exportValue)
                                     : QStringLiteral("Off"))});
        break;
    case Content::FieldKind::ComboBox:
    case Content::FieldKind::ListBox: {
        annotation.append({QStringLiteral("FT"), Pdf::name(QStringLiteral("Ch"))});
        if (field.kind == Content::FieldKind::ComboBox)
            flags |= 1 << 17;
        if (field.multiSelect)
            flags |= 1 << 21;
        QList<Pdf::Value> options;
        for (const QString &option : field.options)
            options.append(Pdf::textString(option));
        annotation.append({QStringLiteral("Opt"), Pdf::array(options)});
        if (!field.value.isEmpty())
            annotation.append({QStringLiteral("V"), Pdf::textString(field.value)});
        break;
    }
    case Content::FieldKind::Button: {
        annotation.append({QStringLiteral("FT"), Pdf::name(QStringLiteral("Btn"))});
        flags |= 1 << 16; // pushbutton
        QList<QPair<QString, Pdf::Value>> action;
        if (field.action == Content::ButtonAction::Submit) {
            qint64 submitFlags = 0;
            if (field.submitFormat == Content::SubmitFormat::Html)
                submitFlags |= 1 << 2;
            else if (field.submitFormat == Content::SubmitFormat::Pdf)
                submitFlags |= 1 << 8;
            action = {
                {QStringLiteral("Type"), Pdf::name(QStringLiteral("Action"))},
                {QStringLiteral("S"), Pdf::name(QStringLiteral("SubmitForm"))},
                {QStringLiteral("F"),
                 Pdf::dictionary({{QStringLiteral("FS"), Pdf::name(QStringLiteral("URL"))},
                                  {QStringLiteral("F"), Pdf::string(field.submitUrl)}})},
                {QStringLiteral("Flags"), Pdf::integer(submitFlags)},
            };
        } else if (field.action == Content::ButtonAction::Reset) {
            action = {
                {QStringLiteral("Type"), Pdf::name(QStringLiteral("Action"))},
                {QStringLiteral("S"), Pdf::name(QStringLiteral("ResetForm"))},
            };
        }
        if (!action.isEmpty())
            annotation.append({QStringLiteral("A"), Pdf::dictionary(action)});
        if (!field.caption.isEmpty() || !object.text.isEmpty())
            annotation.append(
                {QStringLiteral("MK"),
                 Pdf::dictionary({{QStringLiteral("CA"),
                                   Pdf::textString(field.caption.isEmpty() ? object.text
                                                                           : field.caption)}})});
        break;
    }
    case Content::FieldKind::Signature:
        annotation.append({QStringLiteral("FT"), Pdf::name(QStringLiteral("Sig"))});
        break;
    }

    annotation.append({QStringLiteral("Ff"), Pdf::integer(flags)});
    // The appearance is the object itself, already drawn into the page's
    // content stream. A widget with no /AP shows the viewer's own, which for
    // a field drawn on the page beneath it is exactly right.
    return writer.add(Pdf::dictionary(annotation));
}

/** §9.32's PDF Action tokens as PDF's own named actions. PDF names them in
 *  CamelCase and defines exactly these; a token that is not one of them gets
 *  no annotation rather than an action no viewer knows. */
QString namedAction(const QString &token)
{
    if (token == QLatin1String("first-page"))
        return QStringLiteral("FirstPage");
    if (token == QLatin1String("previous-page"))
        return QStringLiteral("PrevPage");
    if (token == QLatin1String("next-page"))
        return QStringLiteral("NextPage");
    if (token == QLatin1String("last-page"))
        return QStringLiteral("LastPage");
    if (token == QLatin1String("close"))
        return QStringLiteral("Close");
    return {};
}

Pdf::Ref writeLink(Pdf::Writer &writer, const Doc::PageObject &object, const QRectF &pdfRect,
                   const QVector<Pdf::Ref> &pages,
                   const QList<QPair<QString, Pdf::Value>> &extra = {})
{
    // An anchor — a link to a named object — has already been resolved to the
    // page that object is on by the caller, because this function has the
    // pages and not the publication.
    const QString link = object.link;
    if (link.isEmpty())
        return 0;
    QList<QPair<QString, Pdf::Value>> annotation{
        {QStringLiteral("Type"), Pdf::name(QStringLiteral("Annot"))},
        {QStringLiteral("Subtype"), Pdf::name(QStringLiteral("Link"))},
        {QStringLiteral("Rect"), Pdf::rectangle(pdfRect)},
        // No visible border: a link that draws its own box over the author's
        // artwork is a link nobody asked for.
        {QStringLiteral("Border"), Pdf::numbers({0, 0, 0})},
        {QStringLiteral("F"), Pdf::integer(4)},
    };
    // §9.32's Tooltip. `/Contents` is the key a viewer shows for an
    // annotation with no appearance of its own, which is what a link is.
    if (!object.linkTooltip.isEmpty())
        annotation.append({QStringLiteral("Contents"), Pdf::textString(object.linkTooltip)});
    annotation.append(extra);

    const QString target = Doc::linkTarget(link);
    switch (Doc::linkKind(link)) {
    case Doc::LinkKind::None:
        return 0;
    case Doc::LinkKind::Anchor:
        // Unresolved: the object it named has gone. A link annotation with no
        // destination is a hole in the page, so there is no annotation.
        return 0;
    case Doc::LinkKind::Page: {
        const int page = target.toInt() - 1;
        if (page < 0 || page >= pages.size() || pages.at(page) == 0)
            return 0;
        annotation.append({QStringLiteral("Dest"),
                           Pdf::array({Pdf::reference(pages.at(page)),
                                       Pdf::name(QStringLiteral("Fit"))})});
        break;
    }
    case Doc::LinkKind::PdfAction: {
        const QString action = namedAction(target);
        if (action.isEmpty())
            return 0;
        annotation.append(
            {QStringLiteral("A"),
             Pdf::dictionary({{QStringLiteral("Type"), Pdf::name(QStringLiteral("Action"))},
                              {QStringLiteral("S"), Pdf::name(QStringLiteral("Named"))},
                              {QStringLiteral("N"), Pdf::name(action)}})});
        break;
    }
    case Doc::LinkKind::File: {
        // A `/Launch` action, which is the one PDF action with a `/NewWindow`
        // entry — so §9.32's Open In has somewhere to go for this kind.
        QList<QPair<QString, Pdf::Value>> action{
            {QStringLiteral("Type"), Pdf::name(QStringLiteral("Action"))},
            {QStringLiteral("S"), Pdf::name(QStringLiteral("Launch"))},
            {QStringLiteral("F"), Pdf::string(target)},
        };
        if (object.linkNewWindow)
            action.append({QStringLiteral("NewWindow"), Pdf::boolean(true)});
        annotation.append({QStringLiteral("A"), Pdf::dictionary(action)});
        break;
    }
    case Doc::LinkKind::Email:
    case Doc::LinkKind::Internet:
        // Both are a URI action: `mailto:` is a URI, and PDF has no separate
        // email action. PDF defines no "new window" for a URI, so Open In is
        // stored and the viewer decides — which is what every PDF reader does
        // with an external link anyway.
        annotation.append(
            {QStringLiteral("A"),
             Pdf::dictionary({{QStringLiteral("Type"), Pdf::name(QStringLiteral("Action"))},
                              {QStringLiteral("S"), Pdf::name(QStringLiteral("URI"))},
                              {QStringLiteral("URI"), Pdf::string(link)}})});
        break;
    }
    return writer.add(Pdf::dictionary(annotation));
}

} // namespace

// ---------------------------------------------------------------- profiles

QString pdfProfileToken(PdfProfile profile)
{
    return QString::fromLatin1(entryFor(profile).token);
}

PdfProfile pdfProfileFromToken(const QString &token, bool *ok)
{
    for (int i = 0; i < int(std::size(kProfiles)); ++i) {
        if (QLatin1String(kProfiles[i].token) == token) {
            if (ok)
                *ok = true;
            return PdfProfile(i);
        }
    }
    if (ok)
        *ok = false;
    return PdfProfile::Press;
}

QString pdfProfileName(PdfProfile profile)
{
    return QString::fromLatin1(entryFor(profile).name);
}

QString pdfProfileWhat(PdfProfile profile)
{
    return QString::fromLatin1(entryFor(profile).what);
}

bool isPdfX(PdfProfile profile)
{
    return QLatin1String(entryFor(profile).xVersion).size() > 0;
}

QString pdfVersionFor(PdfProfile profile)
{
    return QString::fromLatin1(entryFor(profile).version);
}

ColourModel colourModelFor(PdfProfile profile)
{
    return entryFor(profile).colour;
}

bool carriesTransparency(PdfProfile profile)
{
    return entryFor(profile).transparency;
}

QString pdfXVersion(PdfProfile profile)
{
    return QString::fromLatin1(entryFor(profile).xVersion);
}

QString pdfXConformance(PdfProfile profile)
{
    return QString::fromLatin1(entryFor(profile).xConform);
}

const QVector<PdfProfile> &pdfProfiles()
{
    static const QVector<PdfProfile> all{
        PdfProfile::Standard, PdfProfile::Press, PdfProfile::Screen, PdfProfile::Ebook,
        PdfProfile::X1,       PdfProfile::X1a,   PdfProfile::X3,     PdfProfile::X4,
        PdfProfile::X5};
    return all;
}

QString transitionToken(Transition transition)
{
    return QString::fromLatin1(kTransitions[int(transition)].token);
}

Transition transitionFromToken(const QString &token, bool *ok)
{
    for (int i = 0; i < int(std::size(kTransitions)); ++i) {
        if (QLatin1String(kTransitions[i].token) == token) {
            if (ok)
                *ok = true;
            return Transition(i);
        }
    }
    if (ok)
        *ok = false;
    return Transition::None;
}

QString transitionName(Transition transition)
{
    return QString::fromLatin1(kTransitions[int(transition)].name);
}

PdfOptions PdfOptions::defaults()
{
    return {};
}

PdfOptions PdfOptions::forProfile(PdfProfile profile, const PdfOptions &base)
{
    PdfOptions options = base;
    options.profile = profile;
    switch (profile) {
    case PdfProfile::Standard:
        options.resolution = 150;
        options.imageDownsampling = 150;
        options.jpegQuality = 85;
        break;
    case PdfProfile::Screen:
        options.resolution = 96;
        options.imageDownsampling = 96;
        options.jpegQuality = 70;
        break;
    case PdfProfile::Ebook:
        options.resolution = 150;
        options.imageDownsampling = 150;
        options.jpegQuality = 85;
        options.bookmarks = true;
        break;
    case PdfProfile::Press:
    case PdfProfile::X1:
    case PdfProfile::X1a:
    case PdfProfile::X3:
    case PdfProfile::X4:
    case PdfProfile::X5:
        options.resolution = 300;
        options.imageDownsampling = 0;
        options.jpegQuality = 0;
        break;
    }
    if (isPdfX(profile)) {
        // A PDF/X file is for a press, not for a screen: a slideshow in one is
        // a contradiction, and so is a form.
        options.slideshow = false;
        options.forms = false;
        options.tagged = false;
    }
    return options;
}

// --------------------------------------------------------------- bookmarks

QVector<Bookmark> headingBookmarks(const Doc::Publication *publication)
{
    QVector<Bookmark> out;
    if (!publication)
        return out;
    const Content::TocSettings settings =
        Content::TocSettings::forStyles(publication->textStyles());
    for (const Content::TocEntry &entry : publication->collectContents(settings)) {
        Bookmark mark;
        mark.title = entry.text;
        mark.page = entry.page;
        mark.level = qMax(1, entry.level);
        out.append(mark);
    }
    if (!out.isEmpty())
        return out;

    // No headings: one bookmark per page, named by its title or its number.
    // Better than a file with an empty bookmark pane in it.
    for (int page = 0; page < publication->pageCount(); ++page) {
        Bookmark mark;
        const QString title = publication->page(page).title;
        mark.title = title.isEmpty()
                         ? QStringLiteral("Page %1").arg(publication->pageNumberText(page))
                         : title;
        mark.page = page;
        out.append(mark);
    }
    return out;
}

// ----------------------------------------------------------------- publish

namespace {

/** "en_GB" as PDF wants a language: "en-GB". */
QString pdfLanguage(const QString &locale)
{
    QString out = locale.trimmed();
    out.replace(QLatin1Char('_'), QLatin1Char('-'));
    return out;
}

/** Tagged PDF (JAN-1087): the structure tree, and the hooks that put the
 *  page's marks into it.
 *
 *  build() adds every structure element first, in reading order — the page
 *  order of the job, and on each page down then across, with a story's
 *  paragraphs read where its first frame is. The renderer then calls the
 *  hooks in **paint** order, and each hook attaches what is being drawn to an
 *  element that already exists. That split is the point: the order a page is
 *  painted in (masters, then layers, back to front) is not the order it is
 *  read in, and a tagged PDF has to give the second while drawing the first.
 *
 *  What is not real content is an artifact: everything from the master page
 *  (running heads, page numbers, the furniture), objects marked decorative,
 *  shapes nobody gave alt text, a frame's own fill and border. The builder
 *  makes anything painted outside a tagged sequence an artifact, so this
 *  class only has to say what *is* content. */
class PdfTagger : public Render::Tagger
{
public:
    PdfTagger(PdfBuilder &builder, const Doc::Publication *publication)
        : m_builder(builder), m_publication(publication)
    {
    }

    /** The document's language: the first text's, or British English. */
    QString language() const { return m_language; }
    /** Pictures and graphics written as figures with no alt text. */
    int figuresWithoutAlt() const { return m_figuresWithoutAlt; }
    /** The Link element for an object's annotation, or −1. */
    int linkElement(const QString &objectId) const { return m_links.value(objectId, -1); }
    int formElement(const QString &objectId) const { return m_forms.value(objectId, -1); }
    /** A Link element for an annotation nothing was planned for — a note
     *  reference mark's — at the end of the document. */
    int addLateLink(const QString &description)
    {
        return m_builder.addElement(QStringLiteral("Link"), m_document, description);
    }

    void build(const QVector<Sheet> &sheets, const QSet<QString> &skip, bool links, bool forms)
    {
        const Text::StyleSheet &styles = m_publication->textStyles();
        m_language = QStringLiteral("en-GB");
        for (const QString &id : m_publication->storyIds()) {
            const Text::Story *story = m_publication->story(id);
            if (!story || story->isEmpty())
                continue;
            const Text::Paragraph &first = story->paragraphs.first();
            m_language = pdfLanguage(styles.resolve(*story, first, first.formatAt(0)).language);
            break;
        }
        m_document = m_builder.addElement(QStringLiteral("Document"));

        // The pages in the file, in the order they come out.
        QVector<int> pages;
        for (const Sheet &sheet : sheets)
            for (int page : sheet.layout.pages())
                if (page >= 0 && page < m_publication->pageCount() && !pages.contains(page))
                    pages.append(page);
        QSet<QString> published;
        for (int page : pages)
            for (const Doc::PageObject &o : m_publication->objectsOfPage(page))
                published.insert(o.id);

        int previousHeading = 0;
        QSet<QString> storiesDone;
        for (int page : pages) {
            QVector<const Doc::PageObject *> objects;
            for (const Doc::PageObject &o : m_publication->objectsOfPage(page))
                if (!o.hidden && !skip.contains(o.id))
                    objects.append(&o);
            // Down the page in bands of a few points, then across: two columns
            // whose tops are nearly level read left one first.
            std::stable_sort(objects.begin(), objects.end(),
                             [](const Doc::PageObject *a, const Doc::PageObject *b) {
                                 const QRectF ra = a->bounds();
                                 const QRectF rb = b->bounds();
                                 const int ba = qFloor(ra.top() / 6.0);
                                 const int bb = qFloor(rb.top() / 6.0);
                                 if (ba != bb)
                                     return ba < bb;
                                 return ra.left() < rb.left();
                             });

            for (const Doc::PageObject *o : objects) {
                const Text::Story *story =
                    o->storyId.isEmpty() ? nullptr : m_publication->story(o->storyId);
                const bool flowing = story && Doc::isTextual(o->type) && !o->path.isOn();
                if (flowing) {
                    if (!storiesDone.contains(o->storyId)) {
                        storiesDone.insert(o->storyId);
                        addStory(o->storyId, *story, published, &previousHeading);
                    }
                    m_flowing.insert(o->id);
                } else if (story && Doc::isTextual(o->type)) {
                    // Text on a path is laid out by its own code, a glyph at a
                    // time, so the whole object is one paragraph.
                    m_objects.insert(o->id, m_builder.addElement(
                                                QStringLiteral("P"), m_document, QString(),
                                                storyText(*story), QString()));
                } else if (o->hasTable()) {
                    const QString text = tableText(o->table);
                    if (!text.isEmpty() && !o->decorative)
                        m_objects.insert(o->id,
                                         m_builder.addElement(QStringLiteral("P"), m_document,
                                                              QString(), text, QString()));
                } else if (!o->decorative && (o->wantsAltText() || !o->altText.isEmpty())) {
                    const QString alt = o->altText.trimmed();
                    if (alt.isEmpty())
                        ++m_figuresWithoutAlt;
                    m_objects.insert(o->id, m_builder.addElement(QStringLiteral("Figure"),
                                                                 m_document, alt));
                }
                if (links && !o->link.isEmpty())
                    m_links.insert(o->id, m_builder.addElement(
                                              QStringLiteral("Link"), m_document,
                                              o->linkTooltip.isEmpty()
                                                  ? Doc::linkDescription(o->link)
                                                  : o->linkTooltip));
                if (forms && o->form.isSet())
                    m_forms.insert(o->id, m_builder.addElement(
                                              QStringLiteral("Form"), m_document,
                                              o->form.tooltip.isEmpty() ? o->form.name
                                                                        : o->form.tooltip));
            }
        }
    }

    void beginObject(const Doc::PageObject &object, bool fromMaster) override
    {
        m_mode = Mode::None;
        if (fromMaster) {
            m_builder.beginArtifact();
            m_mode = Mode::Marked;
            return;
        }
        if (m_flowing.contains(object.id)) {
            m_mode = Mode::Lines;
            return;
        }
        const int element = m_objects.value(object.id, -1);
        if (element >= 0)
            m_builder.beginElementContent(element);
        else
            m_builder.beginArtifact();
        m_mode = Mode::Marked;
    }

    void endObject(const Doc::PageObject &) override
    {
        if (m_mode == Mode::Marked)
            m_builder.endMarkedContent();
        m_mode = Mode::None;
    }

    void beginLine(const Doc::PageObject &frame, const Text::Line &line) override
    {
        if (m_mode != Mode::Lines)
            return;
        const int element = m_paragraphs.value({frame.storyId, line.paragraph}, -1);
        if (element >= 0)
            m_builder.beginElementContent(element);
    }

    void endLine(const Doc::PageObject &) override
    {
        if (m_mode == Mode::Lines)
            m_builder.endMarkedContent();
    }

private:
    void addStory(const QString &storyId, const Text::Story &story,
                  const QSet<QString> &published, int *previousHeading)
    {
        // Only the paragraphs that are on a page in this file: a page range
        // that stops half way through a story stops its structure there too.
        QSet<int> shown;
        const Text::Result &flow = m_publication->layoutFor(storyId);
        for (const QString &frame : story.frames) {
            if (!published.contains(frame))
                continue;
            if (const Text::FrameResult *mine = flow.frame(frame))
                for (const Text::Line &line : mine->lines)
                    shown.insert(line.paragraph);
        }
        const Text::StyleSheet &styles = m_publication->textStyles();
        for (int i = 0; i < story.paragraphs.size(); ++i) {
            const Text::Paragraph &paragraph = story.paragraphs.at(i);
            if (!shown.contains(i) || paragraph.text.trimmed().isEmpty())
                continue;
            int level = Content::headingLevel(paragraph.style);
            QString type = QStringLiteral("P");
            if (level > 0) {
                // PDF/UA: the first heading is H1 and no level is skipped on
                // the way down, whatever the styles are called.
                level = qMin(level, *previousHeading + 1);
                *previousHeading = level;
                type = QStringLiteral("H%1").arg(level);
            }
            const QString lang = pdfLanguage(
                styles.resolve(story, paragraph, paragraph.formatAt(0)).language);
            m_paragraphs.insert({storyId, i},
                                m_builder.addElement(type, m_document, QString(), paragraph.text,
                                                     lang == m_language ? QString() : lang));
        }
    }

    static QString storyText(const Text::Story &story)
    {
        QStringList lines;
        for (const Text::Paragraph &paragraph : story.paragraphs)
            lines << paragraph.text;
        return lines.join(QLatin1Char('\n')).trimmed();
    }

    /** A table read row by row, a cell at a time. */
    static QString tableText(const Content::Table &table)
    {
        QStringList rows;
        for (const QVector<Content::Cell> &row : table.cells) {
            QStringList cells;
            for (const Content::Cell &cell : row) {
                const QString text = cell.text().simplified();
                if (!text.isEmpty())
                    cells << text;
            }
            if (!cells.isEmpty())
                rows << cells.join(QStringLiteral("; "));
        }
        return rows.join(QLatin1Char('\n'));
    }

    enum class Mode { None, Marked, Lines };

    PdfBuilder &m_builder;
    const Doc::Publication *m_publication;
    QString m_language;
    int m_document = -1;
    int m_figuresWithoutAlt = 0;
    QSet<QString> m_flowing;
    QHash<QString, int> m_objects;
    QHash<QPair<QString, int>, int> m_paragraphs;
    QHash<QString, int> m_links;
    QHash<QString, int> m_forms;
    Mode m_mode = Mode::None;
};

PdfResult publishOne(const Doc::Publication *publication, const Job &job,
                     const PdfOptions &options, const QString &path,
                     const QStringList &selection, const QString &plate)
{
    PdfResult result;
    const ProfileEntry &entry = entryFor(options.profile);

    Job sheetJob = job;
    if (!plate.isEmpty()) {
        sheetJob.colour = ColourOutput::Separations;
        sheetJob.plates = {plate};
    }

    std::unique_ptr<Doc::Publication> merged;
    const Doc::Publication *source = printable(publication, sheetJob, &merged, &result.error);
    if (!source)
        return result;

    const QVector<Sheet> sheets = Out::sheets(source, sheetJob, selection);
    if (sheets.isEmpty()) {
        result.error = QStringLiteral("the page range does not select any pages");
        return result;
    }

    // A protected file is made in memory and only its encrypted form is
    // written, so the unprotected bytes never reach the disk (JAN-1088).
    const bool encrypted = options.security.isSet();
    if (encrypted && isPdfX(options.profile)) {
        result.error = QStringLiteral("%1 does not allow a password: PDF/X forbids encryption")
                           .arg(pdfProfileName(options.profile));
        return result;
    }
    if (encrypted && !pdfEncryptionSupported()) {
        result.error = pdfEncryptionUnsupportedReason();
        return result;
    }
    QFile disk(path);
    QBuffer memory;
    QIODevice &file = encrypted ? static_cast<QIODevice &>(memory) : disk;
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        result.error = QStringLiteral("%1 could not be opened for writing: %2")
                           .arg(path, file.errorString());
        return result;
    }

    PdfBuilder builder(&file);
    builder.setVersion(QString::fromLatin1(entry.version));
    builder.setColourModel(plate.isEmpty() ? entry.colour : ColourModel::Grey);
    builder.setResolution(options.resolution);
    builder.setImageDownsampling(options.imageDownsampling);
    builder.setJpegQuality(options.jpegQuality);

    Ink::Context ink = sheetJob.inkContext(source, plate);
    builder.setInk(ink);

    // Tagged PDF (JAN-1087): the structure goes in before the first page.
    const bool tagged = options.tagged && !isPdfX(options.profile);
    builder.setTagged(tagged);
    PdfTagger tagger(builder, source);
    if (tagged) {
        QSet<QString> skip;
        if (sheetJob.selectionOnly && !selection.isEmpty())
            for (int page = 0; page < source->pageCount(); ++page)
                for (const Doc::PageObject &o : source->objectsOfPage(page))
                    if (!selection.contains(o.id))
                        skip.insert(o.id);
        tagger.build(sheets, skip, options.links, options.forms);
    }

    // The trim and the bleed are the same on every sheet of a job, so they are
    // worked out once from the first.
    const double bleed = sheetJob.printBleed ? source->setup().bleed : 0.0;

    QHash<int, QList<QPair<QString, Pdf::Value>>> perPage;
    /** One entry per object that wants an annotation: which sheet it is on,
     *  the object, and where it lands on that sheet in PDF coordinates. The
     *  annotations are written after every page exists, because an internal
     *  link names the page object it goes to and a link on sheet one may go
     *  to sheet nine. */
    struct Annotated
    {
        int sheet = 0;
        /** By value rather than by pointer because not every annotation has an
         *  object behind it: a footnote reference mark is a *character*, and
         *  the entry for it is a synthetic object carrying the link the mark
         *  stands for (§14.43). */
        Doc::PageObject object;
        QRectF inPdf;
        int targetPage = -1;
    };
    QVector<Annotated> annotated;

    // PDF pass-through (parity C, `docs/FORMATS.md` §5). A placed PDF is
    // written as the vector form it is rather than rasterised, in paint order,
    // so what is over it stays over it.
    //
    // **Off for the PDF/X profiles**, deliberately. A PDF/X file makes claims
    // about what is in it — no transparency for X-1a, every font embedded,
    // every colour in the output intent's space — and copying an arbitrary
    // PDF's objects into one is copying claims nobody has checked. The rule
    // this writer has followed since `P8` is that it does not write a file
    // claiming a conformance it does not have, so for those profiles a placed
    // PDF is drawn, as it has been all along.
    PassThrough::Forms forms(builder.writer());
    forms.setStripMarkedContent(options.tagged && !isPdfX(options.profile));
    const bool allowPassThrough = options.passThrough && !isPdfX(options.profile);
    PassThroughHook hook;
    if (allowPassThrough) {
        hook = [&](QPainter &painter, const Doc::PageObject &object,
                   const QRectF &box) -> bool {
            if (object.source.isEmpty())
                return false;
            // What pass-through cannot also do: bytes copied through are not
            // cropped, warped, faded or filtered. Every one of these falls
            // back to the raster the renderer would have drawn anyway.
            const bool plain = object.clip.isEmpty() && !object.effects.isActive()
                && object.transparency.type == Ink::FillType::None
                && qFuzzyCompare(object.opacity + 1.0, 2.0) && !object.mesh.isSet()
                && object.border.name.isEmpty()
                && qFuzzyIsNull(object.picture.straighten)
                && object.picture.pan.isNull()
                && qFuzzyCompare(object.picture.zoom, 1.0);
            if (!plain)
                return false;

            const int page = qMax(1, object.sourcePage);
            const Pdf::Ref form = forms.form(object.source, page);
            if (form == 0)
                return false;
            const QSizeF media = forms.boxSize(object.source, page);
            if (media.isEmpty() || box.isEmpty())
                return false;

            // The form's own space is points, y **up** from its BBox's lower
            // left; `box` is the object's rectangle in the painter's, y down.
            // The painter's world transform carries the sheet's imposition
            // and the object's own rotation and flips, so composing with it is
            // all that is needed for either.
            const double sx = box.width() / media.width();
            const double sy = box.height() / media.height();
            const QTransform toPainter(sx, 0, 0, -sy, box.left(), box.bottom());
            builder.drawForm(form, toPainter * painter.worldTransform());
            return true;
        };
    }

    for (int i = 0; i < sheets.size(); ++i) {
        const Sheet &sheet = sheets.at(i);
        PageGeometry geometry;
        geometry.size = sheet.paperSize;
        geometry.trim = sheet.sheetRect;
        geometry.bleed = sheet.sheetRect.adjusted(-bleed, -bleed, bleed, bleed)
                             .intersected(QRectF(QPointF(0, 0), sheet.paperSize));

        QPainter *painter = builder.beginPage(geometry);
        if (!painter) {
            result.error = builder.error();
            return result;
        }
        // The ink context is the builder's, not the job's: it is the one
        // carrying the spot registry, and a sheet drawn without it has had
        // its spot inks flattened before the writer ever sees them.
        const Ink::Context pageInk = builder.ink();
        paintSheet(*painter, source, sheetJob, sheet, selection, &pageInk, hook,
                   tagged ? &tagger : nullptr);
        builder.endPage();

        if (!options.forms && !options.links)
            continue;
        const double scale = sheet.sheetRect.width() / sheet.layout.size.width();
        for (const Doc::Impose::Place &place : sheet.layout.places) {
            if (place.page < 0 || place.page >= source->pageCount())
                continue;
            for (const Doc::PageObject &object : source->objectsOfPage(place.page)) {
                const bool wantsField = options.forms && object.form.isSet();
                const bool wantsLink = options.links && !object.link.isEmpty();
                if (!wantsField && !wantsLink)
                    continue;
                const QRectF bounds = object.bounds();
                const QRectF onSheet(sheet.sheetRect.topLeft()
                                         + (place.rect.topLeft() + bounds.topLeft()) * scale,
                                     bounds.size() * scale);
                // PDF measures up from the foot of the media.
                Annotated entry;
                entry.sheet = i;
                entry.object = object;
                entry.inPdf = QRectF(onSheet.left(),
                                     geometry.size.height() - onSheet.bottom(),
                                     onSheet.width(), onSheet.height());
                annotated.append(entry);
            }

            // Note reference marks as live links (§14.43). Only where the note
            // is not on the mark's own page: an endnote collected at the back
            // of the document is somewhere a reader wants taking to, while a
            // link from a footnote mark to the foot of the page it is already
            // looking at is an annotation nobody will ever press.
            if (!options.links)
                continue;
            for (const Doc::PageObject &object : source->objectsOfPage(place.page)) {
                if (object.storyId.isEmpty() || object.path.isOn())
                    continue;
                const Text::Result &flow = source->layoutFor(object.storyId);
                const Text::FrameResult *mine = flow.frame(object.id);
                if (!mine)
                    continue;
                for (const Text::Line &line : mine->lines) {
                    for (const Text::Item &item : line.items) {
                        if (item.noteId.isEmpty())
                            continue;
                        const Text::NotePlacement *note = flow.note(item.noteId);
                        if (!note || note->page == place.page)
                            continue;
                        const QRectF mark(item.x, line.top, qMax(1.0, item.width), line.height);
                        const QRectF onSheet(sheet.sheetRect.topLeft()
                                                 + (place.rect.topLeft() + mark.topLeft()) * scale,
                                             mark.size() * scale);
                        Annotated entry;
                        entry.sheet = i;
                        entry.object.id = item.noteId;
                        entry.object.link =
                            Doc::makeLink(Doc::LinkKind::Page, QString::number(note->page + 1));
                        entry.object.linkTooltip =
                            QStringLiteral("Note %1").arg(note->number);
                        entry.inPdf = QRectF(onSheet.left(),
                                             geometry.size.height() - onSheet.bottom(),
                                             onSheet.width(), onSheet.height());
                        annotated.append(entry);
                    }
                }
            }
        }
    }

    result.pages = builder.pageCount();
    result.spotInks = builder.spotInksUsed();
    // Every placed PDF that could not be passed through says so, once.
    result.warnings += forms.reasons();

    // --- the things that go in the catalogue ------------------------------
    Pdf::Writer &writer = *builder.writer();
    QList<QPair<QString, Pdf::Value>> catalogue;

    // The OutputIntent. Every PDF/X profile needs one; the press profile gets
    // one too, because a printer with a profile in the file has one fewer
    // question to ask.
    if (isPdfX(options.profile) || options.profile == PdfProfile::Press) {
        QByteArray icc = Pdf::profileFile(options.outputIntentProfile);
        QString condition = options.outputIntentName;
        if (icc.isEmpty()) {
            if (!options.outputIntentProfile.isEmpty())
                result.warnings << QStringLiteral(
                                       "The colour profile “%1” could not be read, so the "
                                       "built-in generic CMYK profile was embedded instead.")
                                       .arg(QFileInfo(options.outputIntentProfile).fileName());
            icc = entry.colour == ColourModel::Rgb ? Pdf::builtInRgbProfile()
                                                   : Pdf::builtInCmykProfile();
            if (condition.isEmpty())
                condition = QStringLiteral("just a... PAGEdesigner generic %1")
                                .arg(entry.colour == ColourModel::Rgb ? QStringLiteral("RGB")
                                                                      : QStringLiteral("CMYK"));
        } else if (condition.isEmpty()) {
            condition = QFileInfo(options.outputIntentProfile).completeBaseName();
        }
        result.outputIntent = condition;

        const int components = entry.colour == ColourModel::Rgb ? 3
                             : entry.colour == ColourModel::Grey ? 1
                                                                 : 4;
        const Pdf::Ref profileStream = writer.addStream(
            icc, {{QStringLiteral("N"), Pdf::integer(components)}});
        const Pdf::Ref intent = writer.add(Pdf::dictionary({
            {QStringLiteral("Type"), Pdf::name(QStringLiteral("OutputIntent"))},
            {QStringLiteral("S"), Pdf::name(QStringLiteral("GTS_PDFX"))},
            {QStringLiteral("OutputCondition"), Pdf::textString(condition)},
            {QStringLiteral("OutputConditionIdentifier"), Pdf::textString(condition)},
            {QStringLiteral("RegistryName"), Pdf::textString(options.outputIntentRegistry)},
            {QStringLiteral("Info"), Pdf::textString(condition)},
            {QStringLiteral("DestOutputProfile"), Pdf::reference(profileStream)},
        }));
        catalogue.append({QStringLiteral("OutputIntents"), Pdf::array({Pdf::reference(intent)})});
    }

    // The bookmarks.
    if (options.bookmarks) {
        QVector<Bookmark> marks = options.bookmarksFromHeadings
                                      ? headingBookmarks(source)
                                      : options.ownBookmarks;
        // A bookmark names a page of the publication; the file's pages are
        // sheets, so the two have to be mapped. An imposed file has no useful
        // bookmarks and says so rather than pointing them all at sheet one.
        QHash<int, int> pageToSheet;
        for (int i = 0; i < sheets.size(); ++i)
            for (int page : sheets.at(i).layout.pages())
                if (page >= 0 && !pageToSheet.contains(page))
                    pageToSheet.insert(page, i);
        QVector<Bookmark> mapped;
        for (Bookmark mark : marks) {
            if (!pageToSheet.contains(mark.page))
                continue;
            mark.page = pageToSheet.value(mark.page);
            mapped.append(mark);
        }
        QVector<Pdf::Ref> bookmarkTargets;
        for (int i = 0; i < builder.pageCount(); ++i)
            bookmarkTargets.append(builder.pageRef(i));
        if (const Pdf::Ref outline = writeOutline(writer, mapped, bookmarkTargets)) {
            catalogue.append({QStringLiteral("Outlines"), Pdf::reference(outline)});
            catalogue.append({QStringLiteral("PageMode"), Pdf::name(QStringLiteral("UseOutlines"))});
        }
    }

    // The slideshow.
    if (options.slideshow) {
        catalogue.append({QStringLiteral("PageMode"), Pdf::name(QStringLiteral("FullScreen"))});
        const char *style = kTransitions[int(options.transition)].pdf;
        for (int i = 0; i < builder.pageCount(); ++i) {
            QList<QPair<QString, Pdf::Value>> page{
                {QStringLiteral("Dur"), Pdf::number(qMax(0.5, options.slideSeconds))},
            };
            if (QLatin1String(style).size() > 0)
                page.append({QStringLiteral("Trans"),
                             Pdf::dictionary({{QStringLiteral("Type"),
                                               Pdf::name(QStringLiteral("Trans"))},
                                              {QStringLiteral("S"),
                                               Pdf::name(QString::fromLatin1(style))},
                                              {QStringLiteral("D"), Pdf::number(1.0)}})});
            perPage[i].append(page);
        }
    }

    // The form fields, and the links. Written here, where every page object
    // exists, because an internal link names the page it goes to.
    QVector<Pdf::Ref> pageRefs;
    for (int i = 0; i < builder.pageCount(); ++i)
        pageRefs.append(builder.pageRef(i));
    // Which sheet each page of the publication came out on, so a link to
    // "page 9" finds the sheet page 9 was printed on.
    QVector<Pdf::Ref> linkTargets;
    for (int page = 0; page < source->pageCount(); ++page) {
        Pdf::Ref ref = 0;
        for (int i = 0; i < sheets.size() && ref == 0; ++i)
            if (sheets.at(i).layout.pages().contains(page))
                ref = pageRefs.value(i);
        linkTargets.append(ref);
    }

    QList<Pdf::Value> allFields;
    QHash<int, QList<Pdf::Value>> annotationsPerPage;
    for (const Annotated &entry : annotated) {
        const Doc::PageObject &object = entry.object;
        Pdf::Ref ref = 0;
        // In a tagged file every annotation belongs to an element — Form for
        // a field, Link for a link — and says which by `/StructParent`.
        int key = -1;
        QList<QPair<QString, Pdf::Value>> structParent;
        if (tagged) {
            int element = -1;
            if (options.forms && object.form.isSet())
                element = tagger.formElement(object.id);
            else if (options.links && !object.link.isEmpty()) {
                element = tagger.linkElement(object.id);
                if (element < 0)
                    element = tagger.addLateLink(object.linkTooltip.isEmpty()
                                                     ? Doc::linkDescription(object.link)
                                                     : object.linkTooltip);
            }
            key = builder.annotationKey(element, entry.sheet);
            if (key >= 0)
                structParent.append({QStringLiteral("StructParent"), Pdf::integer(key)});
        }
        if (options.forms && object.form.isSet()) {
            ref = writeFormField(writer, object, entry.inPdf, pageRefs.value(entry.sheet), 0,
                                 structParent);
            if (ref)
                allFields.append(Pdf::reference(ref));
        } else if (options.links && !object.link.isEmpty()) {
            // An anchor names an object; the page that object is on is what
            // PDF can be told about, so it is resolved to a page link here
            // where the publication is still in hand.
            Doc::PageObject resolved = object;
            if (Doc::linkKind(object.link) == Doc::LinkKind::Anchor) {
                const int page = source->pageForAnchor(Doc::linkTarget(object.link));
                resolved.link = page > 0 ? Doc::makeLink(Doc::LinkKind::Page,
                                                         QString::number(page))
                                         : QString();
            }
            // PDF/UA 7.18.5: a link says where it goes in words.
            if (tagged && resolved.linkTooltip.isEmpty())
                resolved.linkTooltip = Doc::linkDescription(object.link);
            ref = writeLink(writer, resolved, entry.inPdf, linkTargets, structParent);
        }
        if (key >= 0)
            builder.setAnnotation(key, ref);
        if (ref)
            annotationsPerPage[entry.sheet].append(Pdf::reference(ref));
    }
    for (auto it = annotationsPerPage.constBegin(); it != annotationsPerPage.constEnd(); ++it)
        perPage[it.key()].append({QStringLiteral("Annots"), Pdf::array(it.value())});

    if (options.forms && !allFields.isEmpty()) {
        const Pdf::Ref acroForm = writer.add(Pdf::dictionary({
            {QStringLiteral("Fields"), Pdf::array(allFields)},
            {QStringLiteral("NeedAppearances"), Pdf::boolean(true)},
        }));
        catalogue.append({QStringLiteral("AcroForm"), Pdf::reference(acroForm)});
    }

    // The metadata, written once into two places that have to agree.
    const QString producer =
        QStringLiteral("just a... PAGEdesigner %1").arg(QStringLiteral(PAGEDESIGNER_VERSION));
    const QDateTime now = QDateTime::currentDateTime();
    PdfOptions metadata = options;
    if (metadata.title.isEmpty())
        metadata.title = source->name();
    const Pdf::Ref xmp = writer.addStream(
        xmpPacket(metadata, producer, now, builder.isTagged()),
        {{QStringLiteral("Type"), Pdf::name(QStringLiteral("Metadata"))},
         {QStringLiteral("Subtype"), Pdf::name(QStringLiteral("XML"))}},
        false);
    catalogue.append({QStringLiteral("Metadata"), Pdf::reference(xmp)});
    if (tagged) {
        catalogue.append({QStringLiteral("Lang"), Pdf::textString(tagger.language())});
        // PDF/UA 7.1: the window shows the title, not the file name.
        catalogue.append({QStringLiteral("ViewerPreferences"),
                          Pdf::dictionary({{QStringLiteral("DisplayDocTitle"),
                                            Pdf::boolean(true)}})});
    }

    QList<QPair<QString, Pdf::Value>> info{
        {QStringLiteral("Title"), Pdf::textString(metadata.title)},
        {QStringLiteral("Producer"), Pdf::textString(producer)},
        {QStringLiteral("Creator"), Pdf::textString(producer)},
        {QStringLiteral("CreationDate"), Pdf::date(now)},
        {QStringLiteral("ModDate"), Pdf::date(now)},
        {QStringLiteral("Trapped"), Pdf::name(QStringLiteral("False"))},
    };
    if (!metadata.author.isEmpty())
        info.append({QStringLiteral("Author"), Pdf::textString(metadata.author)});
    if (!metadata.subject.isEmpty())
        info.append({QStringLiteral("Subject"), Pdf::textString(metadata.subject)});
    if (!metadata.keywords.isEmpty())
        info.append({QStringLiteral("Keywords"), Pdf::textString(metadata.keywords)});
    if (isPdfX(options.profile)) {
        info.append({QStringLiteral("GTS_PDFXVersion"),
                     Pdf::string(QString::fromLatin1(entry.xVersion))});
        if (QLatin1String(entry.xConform).size() > 0)
            info.append({QStringLiteral("GTS_PDFXConformance"),
                         Pdf::string(QString::fromLatin1(entry.xConform))});
    }

    if (!builder.finish(catalogue, info, perPage)) {
        result.error = builder.error();
        return result;
    }
    file.close();
    if (encrypted && !encryptPdf(memory.data(), options.security, path, &result.error))
        return result;

    // What the author needs to be told.
    if (tagged && tagger.figuresWithoutAlt() > 0)
        result.warnings << QStringLiteral(
            "%1 picture%2 or graphic%2 %3 no alt text, so a screen reader has nothing to say "
            "for %4. Preflight lists them; Format ▸ Alt Text… fixes them.")
                               .arg(tagger.figuresWithoutAlt())
                               .arg(tagger.figuresWithoutAlt() == 1 ? QString() : QStringLiteral("s"))
                               .arg(tagger.figuresWithoutAlt() == 1 ? QStringLiteral("has")
                                                                    : QStringLiteral("have"))
                               .arg(tagger.figuresWithoutAlt() == 1 ? QStringLiteral("it")
                                                                    : QStringLiteral("them"));
    if (!carriesTransparency(options.profile) && builder.usedTransparency())
        result.warnings << QStringLiteral(
            "%1 cannot carry transparency, so the transparent objects were flattened "
            "against what was behind them.")
                               .arg(pdfProfileName(options.profile));
    if (encrypted && !options.security.permissionsPassword.isEmpty()
        && options.security.permissionsPassword == options.security.openPassword)
        result.warnings << QStringLiteral(
            "The permissions password is the same as the password to open the file, so "
            "anyone who can open it can also print, copy and edit it.");
    if (!result.spotInks.isEmpty() && options.profile == PdfProfile::Screen)
        result.warnings << QStringLiteral(
            "The spot inks %1 are in the file as separation colour spaces. A screen "
            "profile is not where they belong.")
                               .arg(result.spotInks.join(QStringLiteral(", ")));

    result.ok = true;
    result.files << path;
    return result;
}

} // namespace

PdfResult publishPdf(const Doc::Publication *publication, const Job &job,
                     const PdfOptions &options, const QString &path,
                     const QStringList &selection)
{
    PdfResult result;
    if (!publication) {
        result.error = QStringLiteral("there is no publication to publish");
        return result;
    }

    if (!options.separateFiles)
        return publishOne(publication, job, options, path, selection, QString());

    // One file per plate: the file name grows the plate's name, which is what
    // an imagesetter's hot folder expects to see.
    Ink::Context context = publication->inkContext();
    context.spotsToProcess = job.spotsToProcess;
    QStringList plates = Ink::platesFor(publication->coloursUsed(), context);
    if (!job.plates.isEmpty()) {
        QStringList filtered;
        for (const QString &plate : plates)
            if (job.plates.contains(plate))
                filtered.append(plate);
        plates = filtered;
    }
    if (plates.isEmpty())
        plates = Ink::processPlates();

    const QFileInfo info(path);
    for (const QString &plate : plates) {
        const QString platePath =
            info.dir().filePath(QStringLiteral("%1 (%2).%3")
                                    .arg(info.completeBaseName(), plate, info.suffix()));
        const PdfResult one =
            publishOne(publication, job, options, platePath, selection, plate);
        if (!one.ok) {
            result.error = one.error;
            return result;
        }
        result.files << one.files;
        result.warnings << one.warnings;
        result.pages += one.pages;
        for (const QString &ink : one.spotInks)
            if (!result.spotInks.contains(ink))
                result.spotInks << ink;
        result.outputIntent = one.outputIntent;
    }
    result.ok = true;
    return result;
}

} // namespace Out
