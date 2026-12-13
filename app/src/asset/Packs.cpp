#include "Packs.h"

#include "../out/Zip.h"
#include "../pic/ImageStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>

namespace Asset {
namespace Packs {

namespace {

/** The marker that makes a pack key tellable from a generated one at a
 *  glance, and findable without parsing: `graphics/pack:birds:pp-graphics-1`. */
const QLatin1String kMarker("pack:");

/** How long the helper is given. A library walk over Jan's two discs reads
 *  120 Zip directories and catalogues 40 of them in under half a second; a
 *  single asset is tens of milliseconds. Thirty seconds is generous and still
 *  bounded, so a helper that hangs cannot hang the Assets panel. */
constexpr int kTimeoutMs = 30000;

QString expand(const QString &path)
{
    if (path.startsWith(QLatin1Char('~')))
        return QDir::homePath() + path.mid(1);
    return path;
}

QString python()
{
    const QString found = QStandardPaths::findExecutable(QStringLiteral("python3"));
    return found.isEmpty() ? QStringLiteral("python3") : found;
}

/** A name as a key fragment: lower case, words joined by hyphens, nothing a
 *  path or a JSON key would have to escape. */
QString slug(const QString &text)
{
    QString out;
    out.reserve(text.size());
    bool dash = false;
    for (const QChar c : text) {
        if (c.isLetterOrNumber()) {
            out.append(c.toLower());
            dash = false;
        } else if (!out.isEmpty() && !dash) {
            out.append(QLatin1Char('-'));
            dash = true;
        }
    }
    while (out.endsWith(QLatin1Char('-')))
        out.chop(1);
    return out;
}

QVector<Entry> &cachedEntries()
{
    static QVector<Entry> entries;
    return entries;
}

QStringList &cachedRoots()
{
    static QStringList roots;
    return roots;
}

bool &cacheIsWarm()
{
    static bool warm = false;
    return warm;
}

/** The last few designs read, so that previewing an asset and then inserting
 *  it is one helper process rather than two.
 *
 *  Small on purpose. A design is up to 753 objects — the biggest in the
 *  corpus, `Clipart/Food & Drink.ppack` — and the browser moves through them
 *  one at a time, so holding more than a handful buys nothing and costs the
 *  one thing a picture cache is already short of. */
constexpr int kKeptDesigns = 8;

QVector<QPair<QString, Design>> &keptDesigns()
{
    static QVector<QPair<QString, Design>> kept;
    return kept;
}

/** Run the helper with @a arguments and parse what it says. Empty on any
 *  failure — a pack that cannot be read is a pack that is not offered, which
 *  is the same answer as a pack that is not there. */
QJsonObject runHelper(const QStringList &arguments)
{
    const QString helper = helperPath();
    if (helper.isEmpty())
        return {};

    QProcess process;
    process.setProgram(python());
    process.setArguments(QStringList{helper} + arguments);
    process.start();
    if (!process.waitForStarted(10000))
        return {};
    if (!process.waitForFinished(kTimeoutMs)) {
        process.kill();
        process.waitForFinished(2000);
        return {};
    }
    const QJsonDocument document = QJsonDocument::fromJson(process.readAllStandardOutput());
    if (!document.isObject())
        return {};
    const QJsonObject root = document.object();
    return root.contains(QStringLiteral("error")) ? QJsonObject() : root;
}

Category categoryFor(const QString &token)
{
    bool ok = false;
    const Category category = categoryFromToken(token, &ok);
    return ok ? category : Category::Graphics;
}

/** One pack's catalogue, as the entries it contributes. */
void readPack(const QJsonObject &pack, QVector<Entry> &out, QStringList &usedKeys)
{
    const QJsonObject header = pack.value(QStringLiteral("pack")).toObject();
    const QString path = header.value(QStringLiteral("path")).toString();
    const QString name = header.value(QStringLiteral("name")).toString();
    if (path.isEmpty())
        return;

    // Two packs on the two discs are both called "Picture Frames" and three
    // are called "People". The pack's own name is what the Pack drop-down
    // shows; its *key* takes the directory above it as well, so the two
    // never collide in a saved publication.
    const QString family = QFileInfo(QFileInfo(path).path()).fileName();
    QString packSlug = slug(name);
    if (packSlug.isEmpty())
        packSlug = slug(QFileInfo(path).completeBaseName());

    for (const QJsonValue &value : pack.value(QStringLiteral("assets")).toArray()) {
        const QJsonObject asset = value.toObject();
        Entry entry;
        entry.category = categoryFor(asset.value(QStringLiteral("category")).toString());
        entry.name = asset.value(QStringLiteral("name")).toString();
        entry.pack = name;
        entry.packPath = path;
        entry.assetId = asset.value(QStringLiteral("id")).toString();
        entry.previewMember = asset.value(QStringLiteral("preview")).toString();
        for (const QJsonValue &word : asset.value(QStringLiteral("keywords")).toArray())
            entry.keywords.append(word.toString());
        if (entry.name.isEmpty() || entry.assetId.isEmpty())
            continue;

        entry.key = QStringLiteral("%1/%2%3:%4")
                        .arg(categoryToken(entry.category), kMarker, packSlug,
                             slug(entry.assetId));
        if (usedKeys.contains(entry.key)) {
            entry.key = QStringLiteral("%1/%2%3-%4:%5")
                            .arg(categoryToken(entry.category), kMarker, slug(family),
                                 packSlug, slug(entry.assetId));
        }
        if (usedKeys.contains(entry.key))
            continue;
        usedKeys.append(entry.key);
        out.append(entry);
    }
}

/** The nine-slice frame bitmap cut down to the one tile `Ink::Border` holds.
 *
 *  `Paint::paintBorder()` draws one tile as the top edge and rotates it for
 *  the other three, so a PagePlus picture frame — a PNG in a 3×3
 *  grid with its own corner artwork — cannot be expressed whole. The top
 *  edge's middle cell is the part that tiles, and it is what the border takes:
 *  the frame reads as itself along every edge, and its corners are the edge
 *  pattern turned rather than Serif's own corner drawing.
 *
 *  **That is a stated loss and not a hidden one.** A nine-slice border is a
 *  change to `Ink::Border`, which is parity H's model and not this reader's
 *  to make; it is recorded in docs/FORMATS.md §4.3.
 *
 *  @a edges are the four edge thicknesses in the bitmap's own pixels, in
 *  Serif's order (left, top, right, bottom). Returns a null image when the
 *  bitmap cannot be decoded, which leaves the border its whole picture — the
 *  previous behaviour, and still better than no frame at all.
 */
QImage frameTile(const QImage &bitmap, const QVector<int> &edges)
{
    if (bitmap.isNull())
        return {};
    const int top = edges.size() == 4 ? edges.at(1) : 0;
    const int left = edges.size() == 4 ? edges.at(0) : 0;
    const int right = edges.size() == 4 ? edges.at(2) : 0;
    const int height = qBound(1, top, bitmap.height());
    const int x = qBound(0, left, bitmap.width() - 1);
    const int width = qMax(1, bitmap.width() - x - qMax(0, right));
    if (top <= 0 || width <= 0)
        return {};
    return bitmap.copy(x, 0, width, height);
}

/** Replace a pack frame's whole bitmap with the tile the border model holds.
 *
 *  Done here and not in the helper because it needs the picture decoded, and
 *  the decoder — including the JPEG XR one 938 of this corpus's pictures need
 *  — is on this side.
 */
void cutFrameBorders(QJsonArray &objects)
{
    for (QJsonValueRef value : objects) {
        QJsonObject object = value.toObject();
        QJsonObject border = object.value(QStringLiteral("border")).toObject();
        const QJsonObject slice = border.value(QStringLiteral("pack")).toObject();
        if (border.isEmpty())
            continue;
        border.remove(QStringLiteral("pack"));

        QVector<int> edges;
        for (const QJsonValue &edge : slice.value(QStringLiteral("edges")).toArray())
            edges.append(edge.toInt());
        const QString uri = border.value(QStringLiteral("name")).toString();
        if (edges.size() == 4 && uri.startsWith(QLatin1String("data:"))) {
            const QImage tile = frameTile(Pic::readDataUri(uri).image, edges);
            if (!tile.isNull())
                border[QStringLiteral("name")] = Pic::toDataUri(tile);
        }
        object[QStringLiteral("border")] = border;
        value = object;
    }
}

} // namespace

QStringList searchPath()
{
    QStringList out;
    const QString named = QProcessEnvironment::systemEnvironment().value(
        QStringLiteral("PAGEDESIGNER_SERIF_PACKS"));
    if (!named.isEmpty()) {
        // Set, and it is the whole search path — not the first entry of it.
        // Naming a pack directory is how somebody says "read these and not
        // whatever else is on the machine", and a variable that only *added*
        // could not say that. More than one may be given, separated the way
        // the platform separates a path list.
        for (const QString &one : named.split(QDir::listSeparator(), Qt::SkipEmptyParts))
            out.append(expand(one));
        return out;
    }
    for (const QString &data :
         QStandardPaths::standardLocations(QStandardPaths::AppDataLocation))
        out.append(data + QStringLiteral("/serif-packs"));
    // Jan's own archive, where JAN-505 put the two discs. Both are offered:
    // the 31 PagePlus packs are this application's parity target and the nine
    // non-web WebPlus packs are the free extra JAN-506 asked for.
    out.append(expand(QStringLiteral("~/serif-archive/installers/pageplus-x8-disc/Asset Packs")));
    out.append(expand(QStringLiteral("~/serif-archive/installers/webplus-x8-disc/Assets")));
    return out;
}

QStringList roots()
{
    QStringList out;
    for (const QString &candidate : searchPath()) {
        const QFileInfo info(candidate);
        if (info.isDir())
            out.append(info.canonicalFilePath());
    }
    return out;
}

QString helperPath()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidates{
        appDir + QStringLiteral("/ppack-read.py"),
        appDir + QStringLiteral("/../share/pagedesigner/ppack-read.py"),
        QStringLiteral("/usr/share/pagedesigner/ppack-read.py"),
        QStringLiteral("/usr/local/share/pagedesigner/ppack-read.py"),
    };
#ifdef PAGEDESIGNER_SOURCE_DIR
    candidates.append(QStringLiteral(PAGEDESIGNER_SOURCE_DIR)
                      + QStringLiteral("/tools/ppack-read.py"));
#endif
    const QString env = qEnvironmentVariable("PAGEDESIGNER_PPACK_HELPER");
    if (!env.isEmpty())
        candidates.prepend(env);
    for (const QString &candidate : candidates) {
        const QFileInfo info(candidate);
        if (info.isFile())
            return info.canonicalFilePath();
    }
    return {};
}

bool available(QString *whyNot)
{
    if (roots().isEmpty()) {
        if (whyNot) {
            *whyNot = QStringLiteral("No Serif asset packs were found. Looked in:\n%1")
                          .arg(searchPath().join(QLatin1Char('\n')));
        }
        return false;
    }
    if (helperPath().isEmpty()) {
        if (whyNot)
            *whyNot = QStringLiteral("The asset-pack reader (ppack-read.py) is not "
                                     "installed beside the application.");
        return false;
    }
    if (QStandardPaths::findExecutable(QStringLiteral("python3")).isEmpty()) {
        if (whyNot)
            *whyNot = QStringLiteral("Reading Serif asset packs needs python3, which is "
                                     "not on the path.");
        return false;
    }
    if (entries().isEmpty()) {
        if (whyNot)
            *whyNot = QStringLiteral("No asset pack under %1 holds artwork this "
                                     "application can place.")
                          .arg(roots().join(QStringLiteral(", ")));
        return false;
    }
    return true;
}

const QVector<Entry> &entries()
{
    const QStringList here = roots();
    if (cacheIsWarm() && here == cachedRoots())
        return cachedEntries();

    cachedRoots() = here;
    cacheIsWarm() = true;
    cachedEntries().clear();
    keptDesigns().clear();

    QStringList usedKeys;
    for (const QString &root : here) {
        const QJsonObject library = runHelper({root, QStringLiteral("--library")});
        for (const QJsonValue &value : library.value(QStringLiteral("packs")).toArray())
            readPack(value.toObject(), cachedEntries(), usedKeys);
    }
    return cachedEntries();
}

QVector<Entry> items(Category category)
{
    QVector<Entry> out;
    for (const Entry &entry : entries()) {
        if (entry.category == category)
            out.append(entry);
    }
    return out;
}

Entry entry(const QString &key)
{
    const int slash = key.indexOf(QLatin1Char('/'));
    if (slash < 0 || !QStringView(key).mid(slash + 1).startsWith(kMarker))
        return {};
    for (const Entry &one : entries()) {
        if (one.key == key)
            return one;
    }
    return {};
}

QStringList packs()
{
    QStringList out;
    for (Category category : categories()) {
        for (const Entry &entry : Packs::items(category)) {
            if (!entry.pack.isEmpty() && !out.contains(entry.pack))
                out.append(entry.pack);
        }
    }
    return out;
}

Design design(const Entry &entry)
{
    if (entry.isNull())
        return {};
    for (const auto &kept : keptDesigns()) {
        if (kept.first == entry.key)
            return kept.second;
    }

    const QJsonObject read =
        runHelper({entry.packPath, QStringLiteral("--asset"), entry.assetId});
    QJsonObject designJson = read.value(QStringLiteral("design")).toObject();
    if (designJson.isEmpty())
        return {};

    // The helper hands pictures over by key and the design names them
    // `asset:<key>`, which only a publication can resolve. A design has no
    // publication, so the bytes go into the objects as `data:` URIs and
    // `Asset::place()` embeds them in whichever publication they land on —
    // content-addressed, so the same background placed twice is stored once.
    const QJsonObject pictures = read.value(QStringLiteral("pictures")).toObject();
    QJsonArray objects = designJson.value(QStringLiteral("objects")).toArray();
    for (QJsonValueRef value : objects) {
        QJsonObject object = value.toObject();
        const QString source = object.value(QStringLiteral("source")).toString();
        if (source.startsWith(QLatin1String("asset:")))
            object[QStringLiteral("source")] = pictures.value(source.mid(6)).toString();
        QJsonObject border = object.value(QStringLiteral("border")).toObject();
        if (!border.isEmpty()) {
            const QString name = border.value(QStringLiteral("name")).toString();
            if (name.startsWith(QLatin1String("asset:"))) {
                border[QStringLiteral("name")] = pictures.value(name.mid(6)).toString();
                object[QStringLiteral("border")] = border;
            }
        }
        value = object;
    }
    cutFrameBorders(objects);
    designJson[QStringLiteral("objects")] = objects;

    const Design design = fromJson(designJson);
    keptDesigns().append({entry.key, design});
    while (keptDesigns().size() > kKeptDesigns)
        keptDesigns().removeFirst();
    return design;
}

QImage preview(const Entry &entry, const QSize &size)
{
    if (entry.isNull() || size.isEmpty())
        return {};

    if (!entry.previewMember.isEmpty()) {
        // Serif's own thumbnail, out of the pack. Read straight from the Zip
        // rather than through the helper: it is one member of one archive,
        // and a Python start-up per grid cell would be forty of them before
        // the panel drew. The media type is `application/octet-stream` and
        // means it — `Pic::readDataUri()` sniffs, which is what gets them
        // decoded, because nearly every one of them is a `.wdp`.
        const QByteArray bytes = Out::Zip::read(entry.packPath, entry.previewMember);
        if (!bytes.isEmpty()) {
            const QImage bits =
                Pic::readDataUri(QStringLiteral("data:application/octet-stream;base64,")
                                     + QString::fromLatin1(bytes.toBase64()),
                                 size)
                    .image;
            if (!bits.isNull())
                return bits.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
    }

    // No thumbnail, or no decoder for it — which on a machine with no jxrlib
    // is every one of them. Draw the artwork instead, which costs a helper
    // process and is still a picture of the right thing.
    const Design one = design(entry);
    return one.isEmpty() ? QImage() : Asset::preview(one, size, /*paper=*/false);
}

void forget()
{
    cacheIsWarm() = false;
    cachedRoots().clear();
    cachedEntries().clear();
    keptDesigns().clear();
}

} // namespace Packs
} // namespace Asset
