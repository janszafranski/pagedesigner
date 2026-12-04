#include "Collect.h"

#include "../doc/PagcFile.h"
#include "PdfExport.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QRawFont>
#include <QStandardPaths>

#include <memory>

namespace Out {
namespace {

/** Every font file on the machine, by the family it holds.
 *
 *  Built once. It reads each file's `name` table through `QRawFont`, which is
 *  the only public way to go from a file to a family — Qt's font database
 *  goes the other way and stops at the family. A hundred-odd files on a
 *  normal machine, read once per session. */
const QHash<QString, QString> &fontIndex()
{
    static const QHash<QString, QString> index = [] {
        QHash<QString, QString> map;
        QStringList roots = QStandardPaths::standardLocations(QStandardPaths::FontsLocation);
        roots << QStringLiteral("/usr/share/fonts") << QStringLiteral("/usr/local/share/fonts")
              << QDir::homePath() + QStringLiteral("/.fonts");
        QSet<QString> seenRoots;
        for (const QString &root : roots) {
            const QString canonical = QFileInfo(root).canonicalFilePath();
            if (canonical.isEmpty() || seenRoots.contains(canonical))
                continue;
            seenRoots.insert(canonical);
            QDirIterator it(canonical,
                            {QStringLiteral("*.ttf"), QStringLiteral("*.otf"),
                             QStringLiteral("*.ttc"), QStringLiteral("*.pfb")},
                            QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString path = it.next();
                const QRawFont font(path, 12.0);
                if (!font.isValid())
                    continue;
                const QString family = font.familyName();
                if (family.isEmpty())
                    continue;
                // The first file wins, and a regular weight beats an italic
                // because its name sorts first inside a family's folder —
                // which is good enough for "here is the font" and is not
                // trying to be a font manager.
                if (!map.contains(family))
                    map.insert(family, path);
            }
        }
        return map;
    }();
    return index;
}

qint64 copyInto(const QString &source, const QDir &folder, QStringList *copied,
                QStringList *warnings)
{
    const QFileInfo info(source);
    if (!info.exists() || !info.isFile())
        return 0;
    QString name = info.fileName();
    // Two pictures with the same name from different folders would overwrite
    // each other, which is how a collect quietly loses one of them.
    int n = 2;
    while (folder.exists(name) && QFileInfo(folder.filePath(name)).size() != info.size())
        name = QStringLiteral("%1-%2.%3")
                   .arg(info.completeBaseName())
                   .arg(n++)
                   .arg(info.suffix());
    const QString target = folder.filePath(name);
    if (QFileInfo::exists(target) && QFileInfo(target).size() == info.size()) {
        if (!copied->contains(name))
            copied->append(name);
        return 0;
    }
    if (!QFile::copy(source, target)) {
        warnings->append(QStringLiteral("“%1” could not be copied.").arg(info.fileName()));
        return 0;
    }
    copied->append(name);
    return info.size();
}

} // namespace

QString fontFileFor(const QString &family)
{
    return fontIndex().value(family);
}

CollectResult collect(const Doc::Publication *publication, const QString &folder,
                      const CollectOptions &options)
{
    CollectResult result;
    if (!publication) {
        result.error = QStringLiteral("there is no publication to collect");
        return result;
    }

    QDir root(folder);
    if (!root.exists() && !QDir().mkpath(folder)) {
        result.error = QStringLiteral("%1 could not be created").arg(folder);
        return result;
    }
    result.folder = root.absolutePath();

    // The publication is collected as a copy, so that rewriting its links
    // cannot touch the one on the author's disk.
    std::unique_ptr<Doc::Publication> copy(new Doc::Publication);
    if (!copy->loadJson(publication->toJson(), &result.error))
        return result;

    QDir pictureFolder(root.filePath(QStringLiteral("Pictures")));
    if (options.pictures && !options.embedPictures && !pictureFolder.exists())
        QDir().mkpath(pictureFolder.absolutePath());
    QDir fontFolder(root.filePath(QStringLiteral("Fonts")));
    if (options.fonts && !fontFolder.exists())
        QDir().mkpath(fontFolder.absolutePath());

    // --- pictures ---------------------------------------------------------
    if (options.pictures) {
        for (const Doc::Publication::PictureUse &use : publication->pictureReport()) {
            if (use.empty || use.embedded)
                continue;
            if (use.missing) {
                result.missingPictures << use.source;
                continue;
            }
            if (options.embedPictures) {
                copy->embedPicture(use.objectId);
                continue;
            }
            const int before = result.pictures.size();
            result.bytes +=
                copyInto(use.source, pictureFolder, &result.pictures, &result.warnings);
            if (result.pictures.size() > before) {
                // Point the collected copy at the copy beside it. A collect
                // whose publication still names the author's own disk is a
                // collect that looks like it worked and did not.
                copy->relinkPicture(use.objectId,
                                    pictureFolder.filePath(result.pictures.last()));
            }
        }
    }

    // --- fonts ------------------------------------------------------------
    if (options.fonts) {
        for (const QString &family : publication->fontsUsed()) {
            const QString file = fontFileFor(family);
            if (file.isEmpty()) {
                result.untracedFonts << family;
                continue;
            }
            result.bytes += copyInto(file, fontFolder, &result.fonts, &result.warnings);
        }
    }

    // --- the publication, and a proof -------------------------------------
    const QString name = publication->name().isEmpty() ? QStringLiteral("Publication")
                                                       : publication->name();
    QString safe;
    for (QChar c : name)
        safe += (c.isLetterOrNumber() || c == QLatin1Char(' ') || c == QLatin1Char('-')
                 || c == QLatin1Char('_'))
                    ? c
                    : QLatin1Char('-');
    safe = safe.simplified();
    if (safe.isEmpty())
        safe = QStringLiteral("Publication");

    result.publication = root.filePath(safe + QStringLiteral(".pagc"));
    if (!Doc::PagcFile::write(result.publication, copy.get(), &result.error))
        return result;
    result.bytes += QFileInfo(result.publication).size();

    if (options.proofPdf) {
        const QString pdfPath = root.filePath(safe + QStringLiteral(" (proof).pdf"));
        PdfOptions pdf = PdfOptions::forProfile(PdfProfile::Press);
        pdf.title = name;
        Job job;
        job.printBleed = true;
        job.marks = Marks::pressDefaults();
        const PdfResult written = publishPdf(copy.get(), job, pdf, pdfPath);
        if (written.ok)
            result.bytes += QFileInfo(pdfPath).size();
        else
            result.warnings << QStringLiteral("The proof PDF could not be written: %1")
                                   .arg(written.error);
    }

    // --- the report -------------------------------------------------------
    QString report;
    report += QStringLiteral("# %1 — collected for output\n\n").arg(name);
    report += QStringLiteral("Collected %1 by just a... PAGEdesigner %2.\n\n")
                  .arg(QDateTime::currentDateTime().toString(Qt::ISODate),
                       QStringLiteral(PAGEDESIGNER_VERSION));
    report += QStringLiteral("- Pages: %1\n").arg(publication->pageCount());
    const Doc::PageSetup setup = publication->setup();
    report += QStringLiteral("- Page size: %1 × %2 pt, bleed %3 pt\n")
                  .arg(setup.width, 0, 'f', 1)
                  .arg(setup.height, 0, 'f', 1)
                  .arg(setup.bleed, 0, 'f', 1);
    const QStringList plates = publication->plates();
    report += QStringLiteral("- Plates: %1\n")
                  .arg(plates.isEmpty() ? QStringLiteral("none") : plates.join(
                           QStringLiteral(", ")));

    report += QStringLiteral("\n## Pictures (%1)\n\n").arg(result.pictures.size());
    if (result.pictures.isEmpty())
        report += QStringLiteral("None linked — every picture is embedded in the "
                                 "publication.\n");
    for (const QString &picture : result.pictures)
        report += QStringLiteral("- Pictures/%1\n").arg(picture);
    if (!result.missingPictures.isEmpty()) {
        report += QStringLiteral("\n**Missing — these could not be collected and are not "
                                 "in the folder:**\n\n");
        for (const QString &missing : result.missingPictures)
            report += QStringLiteral("- %1\n").arg(missing);
    }

    report += QStringLiteral("\n## Fonts (%1)\n\n").arg(result.fonts.size());
    report += QStringLiteral("Check you are licensed to pass these on before you send "
                             "the folder anywhere.\n\n");
    for (const QString &font : result.fonts)
        report += QStringLiteral("- Fonts/%1\n").arg(font);
    if (!result.untracedFonts.isEmpty()) {
        report += QStringLiteral("\n**Used, and no file on this machine could be traced "
                                 "for them:**\n\n");
        for (const QString &font : result.untracedFonts)
            report += QStringLiteral("- %1\n").arg(font);
    }

    if (!result.warnings.isEmpty()) {
        report += QStringLiteral("\n## Warnings\n\n");
        for (const QString &warning : result.warnings)
            report += QStringLiteral("- %1\n").arg(warning);
    }
    result.summary = report;

    if (options.report) {
        QFile file(root.filePath(QStringLiteral("Collect report.md")));
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            file.write(report.toUtf8());
            file.close();
            result.bytes += QFileInfo(file).size();
        } else {
            result.warnings << QStringLiteral("The report could not be written.");
        }
    }

    result.ok = true;
    return result;
}

} // namespace Out
