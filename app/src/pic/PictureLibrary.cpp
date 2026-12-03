#include "PictureLibrary.h"

#include "ImageStore.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QImageReader>
#include <QStandardPaths>

namespace Pic {

namespace {

/** The folder name, with its ellipsis. Spelled once: it is a compatibility
 *  promise with the rest of the collection, not a label. */
QString justFolderName()
{
    return QStringLiteral("just a...");
}

/** The suffixes the library is scanned for. Narrower than everything
 *  `ImageStore` can read, on purpose: a stock library is photographs, and
 *  walking a NAS copy looking for `.psd` and thirty RAW suffixes is slow for
 *  no gain. Anything else can still be reached with Browse. */
const char *const kLibrarySuffixes[] = {"jpg", "jpeg", "png", "webp", "tif", "tiff", "bmp", "gif"};

bool isLibraryPicture(const QString &name)
{
    const QString suffix = QFileInfo(name).suffix().toLower();
    for (const char *s : kLibrarySuffixes)
        if (suffix == QLatin1String(s))
            return true;
    return false;
}

} // namespace

QString sharedFolder(SharedFolder which)
{
    const QStandardPaths::StandardLocation location = which == SharedFolder::Documents
        ? QStandardPaths::DocumentsLocation
        : QStandardPaths::PicturesLocation;
    QString base = QStandardPaths::writableLocation(location);
    if (base.isEmpty())
        base = QDir::homePath() + (which == SharedFolder::Documents
                                       ? QStringLiteral("/Documents")
                                       : QStringLiteral("/Pictures"));
    const QString path = base + QLatin1Char('/') + justFolderName();
    QDir dir;
    if (!dir.exists(path) && !dir.mkpath(path))
        return QString();
    return path;
}

QString libraryRoot()
{
    // Under the collection's shared data directory, not this application's:
    // `~/.local/share/justapps/images` is where the current app looks and
    // where a library installed for one app is found by all of them.
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QString home = base.isEmpty() ? QDir::homePath() + QStringLiteral("/.local/share")
                                        : base;
    return home + QStringLiteral("/justapps/images");
}

QVector<Category> categories(const QString &rootIn)
{
    QStringList roots;
    if (!rootIn.isEmpty())
        roots << rootIn;
    else
        roots << libraryRoot() << sharedFolder(SharedFolder::Pictures);

    QVector<Category> out;
    for (const QString &root : roots) {
        const QFileInfo info(root);
        if (root.isEmpty() || !info.isDir())
            continue;
        const QString canonical = info.canonicalFilePath();
        QDirIterator it(canonical, QDir::Dirs | QDir::NoDotAndDotDot,
                        QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        QStringList directories{canonical};
        while (it.hasNext())
            directories << it.next();
        for (const QString &directory : directories) {
            const QStringList pictures = picturesIn(directory);
            if (pictures.isEmpty())
                continue;
            Category category;
            const QString relative = QDir(canonical).relativeFilePath(directory);
            category.label = relative == QLatin1String(".")
                ? QFileInfo(canonical).fileName()
                : QString(relative).replace(QLatin1Char('/'), QStringLiteral(" / "));
            category.path = directory;
            category.count = pictures.size();
            out.append(category);
        }
    }
    std::sort(out.begin(), out.end(), [](const Category &a, const Category &b) {
        return a.label.compare(b.label, Qt::CaseInsensitive) < 0;
    });
    return out;
}

QStringList picturesIn(const QString &directory)
{
    QStringList out;
    QDir dir(directory);
    if (!dir.exists())
        return out;
    const QFileInfoList files = dir.entryInfoList(QDir::Files, QDir::Name);
    for (const QFileInfo &file : files)
        if (isLibraryPicture(file.fileName()))
            out.append(file.absoluteFilePath());
    return out;
}

QPixmap thumbnail(const QString &path, int side)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (size.isValid() && !size.isEmpty() && (size.width() > side || size.height() > side))
        reader.setScaledSize(size.scaled(QSize(side, side), Qt::KeepAspectRatio));
    const QImage image = reader.read();
    return image.isNull() ? QPixmap() : QPixmap::fromImage(image);
}

} // namespace Pic
