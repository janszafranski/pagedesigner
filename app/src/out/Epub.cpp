#include "Epub.h"

#include "../colour/Pipeline.h"
#include "../pic/ImageStore.h"
#include "PictureExport.h"
#include "Zip.h"

#include <QBuffer>
#include <QRegularExpression>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <QSet>
#include <QUuid>

namespace Out {
namespace {

QString escape(const QString &text)
{
    QString out = text;
    out.replace(QLatin1Char('&'), QLatin1String("&amp;"));
    out.replace(QLatin1Char('<'), QLatin1String("&lt;"));
    out.replace(QLatin1Char('>'), QLatin1String("&gt;"));
    out.replace(QLatin1Char('"'), QLatin1String("&quot;"));
    return out;
}

/** A style name as a CSS class: "Heading 1" becomes "heading-1". */
QString cssClass(const QString &style)
{
    QString out;
    for (QChar c : style) {
        if (c.isLetterOrNumber())
            out += c.toLower();
        else if (!out.endsWith(QLatin1Char('-')))
            out += QLatin1Char('-');
    }
    while (out.endsWith(QLatin1Char('-')))
        out.chop(1);
    return out.isEmpty() ? QStringLiteral("body-text") : out;
}

/** The HTML element a style's level implies. A reflowable book without real
 *  headings is a book no reader can build a contents list from, so a style
 *  the publication treats as a heading becomes an `<h1>`…`<h6>`. */
QString elementFor(int level)
{
    return level >= 1 && level <= 6 ? QStringLiteral("h%1").arg(level)
                                    : QStringLiteral("p");
}

QString colourToHex(const Ink::Colour &colour, const Ink::Context &context)
{
    const QColor shown = Ink::display(colour, context);
    return shown.isValid() ? shown.name(QColor::HexRgb) : QStringLiteral("#000000");
}

/** The stylesheet, built from the publication's own text styles so that a
 *  book set in the author's styles reads as the author's book. */
QByteArray stylesheet(const Doc::Publication *publication)
{
    const Ink::Context ink = publication->inkContext();
    QString css;
    css += QStringLiteral(
        "html, body { margin: 0; padding: 0; }\n"
        "body { padding: 0.6em 1em; line-height: 1.45; }\n"
        "p { margin: 0 0 0.6em 0; }\n"
        "img { max-width: 100%; height: auto; }\n"
        "figure { margin: 1em 0; text-align: center; }\n"
        "figcaption { font-size: 0.85em; opacity: 0.8; }\n"
        ".page-break { page-break-before: always; }\n");

    const Text::StyleSheet &styles = publication->textStyles();
    for (const QString &name : styles.names(Text::StyleKind::Paragraph)) {
        const Text::ResolvedChar character = styles.resolveStyleChar(name);
        const Text::ResolvedPara paragraph = styles.resolveStylePara(name);
        QStringList rules;
        rules << QStringLiteral("font-family: \"%1\", serif").arg(escape(character.family));
        // Sizes are relative so that a reader's own font size still works —
        // an eBook set in absolute points is an eBook nobody can read on a
        // phone. The body style's size is the reference.
        const double base = styles.baseChar().size > 0 ? styles.baseChar().size : 12.0;
        rules << QStringLiteral("font-size: %1em").arg(character.size / base, 0, 'f', 2);
        if (character.bold)
            rules << QStringLiteral("font-weight: bold");
        if (character.italic)
            rules << QStringLiteral("font-style: italic");
        rules << QStringLiteral("color: %1").arg(colourToHex(character.colour, ink));
        if (paragraph.spaceBefore > 0)
            rules << QStringLiteral("margin-top: %1em")
                         .arg(paragraph.spaceBefore / base, 0, 'f', 2);
        if (paragraph.spaceAfter > 0)
            rules << QStringLiteral("margin-bottom: %1em")
                         .arg(paragraph.spaceAfter / base, 0, 'f', 2);
        if (paragraph.indentFirst > 0)
            rules << QStringLiteral("text-indent: %1em")
                         .arg(paragraph.indentFirst / base, 0, 'f', 2);
        // All four justified alignments are `text-align: justify`; what tells
        // them apart is the last line, which CSS spells `text-align-last`. Plain
        // Justify needs no rule — a ragged last line is the default — so only
        // the three that differ from it say anything (JAN-825).
        switch (paragraph.align) {
        case Text::Align::Centre: rules << QStringLiteral("text-align: center"); break;
        case Text::Align::Right: rules << QStringLiteral("text-align: right"); break;
        case Text::Align::Justify: rules << QStringLiteral("text-align: justify"); break;
        case Text::Align::JustifyLastCentre:
            rules << QStringLiteral("text-align: justify")
                  << QStringLiteral("text-align-last: center");
            break;
        case Text::Align::JustifyLastRight:
            rules << QStringLiteral("text-align: justify")
                  << QStringLiteral("text-align-last: right");
            break;
        case Text::Align::JustifyAll:
            rules << QStringLiteral("text-align: justify")
                  << QStringLiteral("text-align-last: justify");
            break;
        case Text::Align::Left: break;
        }
        // §11.3's page break before. A reflowable book has no pages of its own,
        // so this is the reader's page and not the publication's — which is the
        // same translation `spaceBefore` above gets, and the same rule the
        // `.page-break` class at the top of this sheet already carries for the
        // story's own break character (JAN-969).
        if (paragraph.pageBreakBefore)
            rules << QStringLiteral("page-break-before: always");
        css += QStringLiteral(".%1 { %2; }\n")
                   .arg(cssClass(name), rules.join(QStringLiteral("; ")));
    }
    return css.toUtf8();
}

QByteArray xhtml(const QString &title, const QString &language, const QString &body,
                 const QString &extraStyle = {})
{
    return QStringLiteral(
               "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
               "<!DOCTYPE html>\n"
               "<html xmlns=\"http://www.w3.org/1999/xhtml\" "
               "xmlns:epub=\"http://www.idpf.org/2007/ops\" xml:lang=\"%1\" lang=\"%1\">\n"
               "<head>\n<meta charset=\"utf-8\"/>\n<title>%2</title>\n"
               "<link rel=\"stylesheet\" type=\"text/css\" href=\"style.css\"/>\n%3"
               "</head>\n<body>\n%4</body>\n</html>\n")
        .arg(escape(language), escape(title), extraStyle, body)
        .toUtf8();
}

/** The chapters a reflowable book is made of: one per story, in the order the
 *  stories first appear on the pages, which is reading order. */
struct Chapter
{
    QString title;
    QString body;
    /** The page the chapter starts on, for the navigation document. */
    int page = 0;
};

/** One picture, carried into the book. */
struct Resource
{
    QString href;
    QString mediaType;
    QByteArray data;
};

QString mediaTypeFor(const QString &suffix)
{
    const QString s = suffix.toLower();
    if (s == QLatin1String("jpg") || s == QLatin1String("jpeg"))
        return QStringLiteral("image/jpeg");
    if (s == QLatin1String("gif"))
        return QStringLiteral("image/gif");
    if (s == QLatin1String("svg"))
        return QStringLiteral("image/svg+xml");
    return QStringLiteral("image/png");
}

} // namespace

QString epubLayoutToken(EpubLayout layout)
{
    return layout == EpubLayout::Reflowable ? QStringLiteral("reflowable")
                                            : QStringLiteral("fixed-layout");
}

EpubLayout epubLayoutFromToken(const QString &token, bool *ok)
{
    if (ok)
        *ok = true;
    if (token == QLatin1String("reflowable"))
        return EpubLayout::Reflowable;
    if (token == QLatin1String("fixed-layout"))
        return EpubLayout::FixedLayout;
    if (ok)
        *ok = false;
    return EpubLayout::Reflowable;
}

QString epubLayoutName(EpubLayout layout)
{
    return layout == EpubLayout::Reflowable
               ? QStringLiteral("Reflowable — the writing travels, the layout does not")
               : QStringLiteral("Fixed layout — the pages travel exactly as they are");
}

QString kindleAdvice()
{
    return QStringLiteral(
        "Amazon's own tools take EPUB: drop this file on Send to Kindle, or open it in "
        "Kindle Previewer to see it as a Kindle will. The old .mobi format was retired "
        "in 2022 and Kindle Direct Publishing no longer accepts it, so there is nothing "
        "else to write.");
}

EpubResult exportEpub(const Doc::Publication *publication, const EpubOptions &options,
                      const QString &path)
{
    EpubResult result;
    if (!publication || publication->pageCount() == 0) {
        result.error = QStringLiteral("there is no publication to publish");
        return result;
    }

    const QString title = options.title.isEmpty() ? publication->name() : options.title;
    QString identifier = options.identifier;
    if (identifier.isEmpty()) {
        // Derived rather than random: re-exporting the same book must not
        // look to a reader like a different book.
        const QByteArray seed = (title + QStringLiteral("|")
                                 + QString::number(publication->pageCount()))
                                    .toUtf8();
        identifier = QStringLiteral("urn:uuid:%1")
                         .arg(QString::fromLatin1(
                             QCryptographicHash::hash(seed, QCryptographicHash::Md5)
                                 .toHex()
                                 .insert(20, '-')
                                 .insert(16, '-')
                                 .insert(12, '-')
                                 .insert(8, '-')));
    }

    QVector<Chapter> chapters;
    QVector<Resource> resources;
    QSet<QString> usedHrefs;
    const Ink::Context ink = publication->inkContext();
    const Text::StyleSheet &styles = publication->textStyles();
    const Content::TocSettings headingLevels = Content::TocSettings::forStyles(styles);

    const auto addPicture = [&](const Doc::PageObject &object) -> QString {
        const Pic::Bits bits =
            object.source.startsWith(QLatin1String("asset:"))
                ? Pic::readDataUri(publication->asset(object.source.mid(6)))
                : Pic::read(object.source, object.sourcePage);
        if (bits.isNull())
            return QString();
        QImage image = bits.image;
        // Cap the longest side at what the asked-for resolution needs over
        // the size the picture was placed at. A 24-megapixel photograph in an
        // eBook is a book nobody can download.
        const double placedInches =
            qMax(object.box.width(), object.box.height()) / 72.0;
        const int cap = qMax(320, int(placedInches * options.imageDpi));
        if (qMax(image.width(), image.height()) > cap)
            image = image.scaled(cap, cap, Qt::KeepAspectRatio, Qt::SmoothTransformation);

        const bool alpha = image.hasAlphaChannel();
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, alpha ? "PNG" : "JPEG", alpha ? -1 : 85);
        if (bytes.isEmpty())
            return QString();

        QString base = QFileInfo(object.source).completeBaseName();
        if (base.isEmpty())
            base = QStringLiteral("picture");
        QString href = QStringLiteral("images/%1.%2")
                           .arg(cssClass(base), alpha ? QStringLiteral("png")
                                                      : QStringLiteral("jpg"));
        int n = 2;
        while (usedHrefs.contains(href)) {
            href = QStringLiteral("images/%1-%2.%3")
                       .arg(cssClass(base))
                       .arg(n++)
                       .arg(alpha ? QStringLiteral("png") : QStringLiteral("jpg"));
        }
        usedHrefs.insert(href);
        resources.append({href, mediaTypeFor(QFileInfo(href).suffix()), bytes});
        ++result.pictures;
        return href;
    };

    if (options.layout == EpubLayout::Reflowable) {
        // Reading order: the stories as the pages meet them, each one whole
        // however many frames or pages it runs across — which is the thing a
        // reflowable book needs and a page-by-page conversion destroys.
        QSet<QString> seen;
        for (int page = 0; page < publication->pageCount(); ++page) {
            QString body;
            QString chapterTitle;
            bool anything = false;
            for (const Doc::PageObject &object : publication->objectsInPaintOrder(page)) {
                if (object.hidden)
                    continue;
                if (object.type == Doc::ObjectType::Picture
                    && !object.source.isEmpty()) {
                    const QString href = addPicture(object);
                    if (!href.isEmpty()) {
                        body += QStringLiteral("<figure><img src=\"%1\" alt=\"%2\"/></figure>\n")
                                    .arg(escape(href),
                                         escape(object.name.isEmpty()
                                                    ? QStringLiteral("Picture")
                                                    : object.name));
                        anything = true;
                    }
                    continue;
                }
                const Text::Story *story = publication->storyForFrame(object.id);
                if (!story || seen.contains(story->id))
                    continue;
                seen.insert(story->id);
                for (const Text::Paragraph &paragraph : story->paragraphs) {
                    const QString text = paragraph.text.trimmed();
                    if (text.isEmpty())
                        continue;
                    const QString style = paragraph.style.isEmpty() ? story->baseStyle
                                                                    : paragraph.style;
                    const int level = headingLevels.levels.value(style, 0);
                    const QString element = elementFor(level);
                    if (level > 0 && chapterTitle.isEmpty())
                        chapterTitle = text;
                    body += QStringLiteral("<%1 class=\"%2\">%3</%1>\n")
                                .arg(element, cssClass(style), escape(text));
                    result.words += text.split(QRegularExpression(QStringLiteral("\\s+")),
                                               Qt::SkipEmptyParts)
                                        .size();
                    anything = true;
                }
            }
            if (!anything)
                continue;
            Chapter chapter;
            chapter.page = page;
            chapter.title = chapterTitle.isEmpty()
                                ? QStringLiteral("Page %1")
                                      .arg(publication->pageNumberText(page))
                                : chapterTitle;
            chapter.body = body;
            if (!options.chapterPerPage && !chapters.isEmpty()
                && chapterTitle.isEmpty()) {
                // No heading started here, so it is a continuation rather
                // than a chapter of its own.
                chapters.last().body += body;
                continue;
            }
            chapters.append(chapter);
        }
    } else {
        // Fixed layout: each page as a picture, positioned to fill the
        // viewport. EPUB 3's pre-paginated rendition is exactly this.
        for (int page = 0; page < publication->pageCount(); ++page) {
            PictureRequest request;
            request.format = QStringLiteral("png");
            request.area = PictureArea::Page;
            request.page = page;
            request.sizeBy = SizeBy::Dpi;
            request.dpi = options.imageDpi;
            request.supersample = false;
            const QImage image = renderPicture(publication, request);
            if (image.isNull())
                continue;
            QByteArray bytes;
            QBuffer buffer(&bytes);
            buffer.open(QIODevice::WriteOnly);
            image.save(&buffer, "PNG");
            const QString href =
                QStringLiteral("images/page-%1.png")
                    .arg(QString::number(page + 1).rightJustified(4, QLatin1Char('0')));
            resources.append({href, QStringLiteral("image/png"), bytes});
            ++result.pictures;

            Chapter chapter;
            chapter.page = page;
            chapter.title = publication->page(page).title.isEmpty()
                                ? QStringLiteral("Page %1")
                                      .arg(publication->pageNumberText(page))
                                : publication->page(page).title;
            chapter.body = QStringLiteral("<div class=\"page\"><img src=\"%1\" alt=\"%2\"/>"
                                          "</div>\n")
                               .arg(escape(href), escape(chapter.title));
            chapters.append(chapter);
        }
    }

    if (chapters.isEmpty()) {
        result.error = QStringLiteral("the publication has no text or pictures to publish");
        return result;
    }
    result.chapters = chapters.size();

    // --- the package ------------------------------------------------------
    QVector<Zip::Entry> entries;
    // `mimetype` first, uncompressed, no extra field. That is not a
    // convention: EPUB requires it so a reader can identify the file from its
    // first thirty bytes without unpacking anything.
    entries.append({QStringLiteral("mimetype"),
                    QByteArrayLiteral("application/epub+zip"), true});
    entries.append({QStringLiteral("META-INF/container.xml"),
                    QByteArrayLiteral(
                        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                        "<container version=\"1.0\" "
                        "xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">\n"
                        "  <rootfiles>\n"
                        "    <rootfile full-path=\"OEBPS/content.opf\" "
                        "media-type=\"application/oebps-package+xml\"/>\n"
                        "  </rootfiles>\n</container>\n"),
                    false});

    QByteArray css = stylesheet(publication);
    if (options.layout == EpubLayout::FixedLayout) {
        css += QByteArrayLiteral(
            "\n.page { margin: 0; padding: 0; }\n"
            ".page img { width: 100%; height: 100%; object-fit: contain; }\n");
    }
    entries.append({QStringLiteral("OEBPS/style.css"), css, false});

    QStringList spine;
    QStringList manifest;
    QString coverHref;
    if (options.cover) {
        PictureRequest request;
        request.format = QStringLiteral("jpg");
        request.area = PictureArea::Page;
        request.page = 0;
        request.sizeBy = SizeBy::Width;
        request.pixelWidth = 1200;
        request.supersample = true;
        const QImage image = renderPicture(publication, request);
        if (!image.isNull()) {
            QByteArray bytes;
            QBuffer buffer(&bytes);
            buffer.open(QIODevice::WriteOnly);
            image.save(&buffer, "JPEG", 86);
            coverHref = QStringLiteral("images/cover.jpg");
            resources.append({coverHref, QStringLiteral("image/jpeg"), bytes});
        }
    }

    for (int i = 0; i < chapters.size(); ++i) {
        const QString href =
            QStringLiteral("chapter-%1.xhtml")
                .arg(QString::number(i + 1).rightJustified(3, QLatin1Char('0')));
        QString extraStyle;
        if (options.layout == EpubLayout::FixedLayout) {
            const Doc::PageSetup setup = publication->setup();
            const double perPoint = options.imageDpi / 72.0;
            extraStyle = QStringLiteral("<meta name=\"viewport\" content=\"width=%1, "
                                        "height=%2\"/>\n")
                             .arg(qRound(setup.width * perPoint))
                             .arg(qRound(setup.height * perPoint));
        }
        entries.append({QStringLiteral("OEBPS/") + href,
                        xhtml(chapters.at(i).title, options.language, chapters.at(i).body,
                              extraStyle),
                        false});
        manifest << QStringLiteral(
                        "    <item id=\"ch%1\" href=\"%2\" "
                        "media-type=\"application/xhtml+xml\"/>")
                        .arg(i + 1)
                        .arg(escape(href));
        spine << QStringLiteral("    <itemref idref=\"ch%1\"/>").arg(i + 1);
    }

    // The navigation document, which EPUB 3 requires and which is also the
    // reader's contents list.
    QString nav;
    nav += QStringLiteral("<nav epub:type=\"toc\" id=\"toc\"><h1>Contents</h1><ol>\n");
    for (int i = 0; i < chapters.size(); ++i)
        nav += QStringLiteral("<li><a href=\"chapter-%1.xhtml\">%2</a></li>\n")
                   .arg(QString::number(i + 1).rightJustified(3, QLatin1Char('0')),
                        escape(chapters.at(i).title));
    nav += QStringLiteral("</ol></nav>\n");
    entries.append({QStringLiteral("OEBPS/nav.xhtml"),
                    xhtml(QStringLiteral("Contents"), options.language, nav), false});

    for (const Resource &resource : resources) {
        entries.append({QStringLiteral("OEBPS/") + resource.href, resource.data, false});
        manifest << QStringLiteral("    <item id=\"%1\" href=\"%2\" media-type=\"%3\"%4/>")
                        .arg(cssClass(resource.href), escape(resource.href),
                             resource.mediaType,
                             resource.href == coverHref
                                 ? QStringLiteral(" properties=\"cover-image\"")
                                 : QString());
    }

    QString opf;
    opf += QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\" "
        "unique-identifier=\"book-id\" xml:lang=\"%1\">\n"
        "  <metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">\n"
        "    <dc:identifier id=\"book-id\">%2</dc:identifier>\n"
        "    <dc:title>%3</dc:title>\n"
        "    <dc:language>%1</dc:language>\n")
                  .arg(escape(options.language), escape(identifier), escape(title));
    if (!options.author.isEmpty())
        opf += QStringLiteral("    <dc:creator>%1</dc:creator>\n").arg(escape(options.author));
    if (!options.publisher.isEmpty())
        opf += QStringLiteral("    <dc:publisher>%1</dc:publisher>\n")
                   .arg(escape(options.publisher));
    if (!options.description.isEmpty())
        opf += QStringLiteral("    <dc:description>%1</dc:description>\n")
                   .arg(escape(options.description));
    opf += QStringLiteral("    <meta property=\"dcterms:modified\">%1</meta>\n")
               .arg(QDateTime::currentDateTimeUtc().toString(
                   QStringLiteral("yyyy-MM-ddTHH:mm:ssZ")));
    if (options.layout == EpubLayout::FixedLayout) {
        opf += QStringLiteral("    <meta property=\"rendition:layout\">pre-paginated"
                              "</meta>\n"
                              "    <meta property=\"rendition:spread\">auto</meta>\n");
    }
    opf += QStringLiteral("  </metadata>\n  <manifest>\n"
                          "    <item id=\"nav\" href=\"nav.xhtml\" "
                          "media-type=\"application/xhtml+xml\" properties=\"nav\"/>\n"
                          "    <item id=\"css\" href=\"style.css\" media-type=\"text/css\"/>\n");
    opf += manifest.join(QStringLiteral("\n"));
    opf += QStringLiteral("\n  </manifest>\n  <spine>\n");
    opf += spine.join(QStringLiteral("\n"));
    opf += QStringLiteral("\n  </spine>\n</package>\n");
    entries.append({QStringLiteral("OEBPS/content.opf"), opf.toUtf8(), false});

    if (!Zip::writeFile(path, entries, &result.error))
        return result;

    if (options.layout == EpubLayout::Reflowable)
        result.warnings << QStringLiteral(
            "A reflowable book carries the writing, not the layout: the frames, the "
            "columns and the positions are gone, and every reader will set it "
            "differently. Choose fixed layout if the design is the point.");
    if (!options.contents && options.layout == EpubLayout::Reflowable)
        result.warnings << QStringLiteral(
            "EPUB 3 requires a navigation document, so one was written anyway.");
    result.ok = true;
    result.file = path;
    return result;
}

} // namespace Out
