#include "Publication.h"

#include "../pic/ImageStore.h"

#include <QDateTime>
#include <QFileInfo>

// The publication's pictures: placing them, embedding and linking them,
// relinking, updating, the report the Images panel shows, AutoFlow into
// frames, and QR codes.
//
// These are members of Doc::Publication, defined here rather than in
// Publication.cpp for the same reason TextFlow.cpp and Arrange.cpp exist: it
// is one class split where the subject changes.
//
// The division of labour matches those two as well. `app/src/pic/` knows how
// to read a picture file, where a picture sits in a rectangle, how to run a
// filter over it and how to encode a QR code — and knows nothing about
// publications. This file knows which page a picture is on, which frames are
// empty, what `asset:` resolves to, and what counts as one undo entry.
namespace Doc {

namespace {

/** The source form an embedded picture takes, or an empty string when
 *  @a source is a path. */
QString assetKeyOf(const QString &source)
{
    return source.startsWith(QLatin1String("asset:")) ? source.mid(6) : QString();
}

/** The default size a picture frame or a QR code is made at, in points. Big
 *  enough to see and to drop something into, which is all a default has to
 *  be — the first thing a person does to either is resize it. */
QSizeF defaultPictureSize()
{
    return QSizeF(180, 135);
}

QSizeF defaultQrSize()
{
    return QSizeF(96, 96);
}

} // namespace

QRectF PageObject::contentRect(const QSizeF &natural) const
{
    return Pic::contentRect(QRectF(QPointF(0, 0), box.size()), natural, picture)
        .translated(box.topLeft());
}

// --------------------------------------------------------- reading a picture

Pic::Bits pictureBits(const Publication *publication, const PageObject &o, const QSize &hint)
{
    if (o.source.isEmpty())
        return Pic::Bits();
    const QString key = assetKeyOf(o.source);
    const QString embedded = key.isEmpty() || !publication ? QString() : publication->asset(key);
    if (!key.isEmpty() && embedded.isEmpty()) {
        // An `asset:` source whose asset is not in the publication: a
        // hand-edited file, or one truncated in transit. Saying which key is
        // missing is more use than an empty frame.
        Pic::Bits bits;
        bits.error = QStringLiteral("That embedded picture is not in this publication (%1).")
                         .arg(key);
        return bits;
    }
    return Pic::Store::instance().raw(o.source, embedded, o.sourcePage, hint);
}

QImage pictureImage(const Publication *publication, const PageObject &o, const QSize &hint)
{
    if (o.source.isEmpty())
        return QImage();
    const QString key = assetKeyOf(o.source);
    const QString embedded = key.isEmpty() || !publication ? QString() : publication->asset(key);
    if (!key.isEmpty() && embedded.isEmpty())
        return QImage();
    return Pic::Store::instance().processed(o.source, embedded, o.sourcePage, o.picture, hint);
}

QSizeF pictureNaturalSize(const Publication *publication, const PageObject &o)
{
    if (o.source.isEmpty())
        return QSizeF();
    // A straightened picture is turned inside its frame, so the size the fit
    // has to work from is the turned picture's — which is bigger, and is what
    // makes a straightened photograph scale up a little instead of showing its
    // corners.
    const auto turned = [&o](QSizeF size) {
        if (qFuzzyIsNull(o.picture.straighten) || size.isEmpty())
            return size;
        const double radians = qDegreesToRadians(qAbs(o.picture.straighten));
        const double c = qCos(radians);
        const double s = qSin(radians);
        return QSizeF(size.width() * c + size.height() * s,
                      size.width() * s + size.height() * c);
    };

    if (assetKeyOf(o.source).isEmpty() && o.type != ObjectType::Pdf) {
        QSize pixels;
        QSizeF natural;
        if (Pic::probe(o.source, &pixels, &natural))
            return turned(natural);
    }
    // An embedded picture, a PDF page, or a file the probe could not read
    // without decoding. The store has it cached after the first time.
    const Pic::Bits bits = pictureBits(publication, o);
    return turned(bits.natural);
}

// ------------------------------------------------------------ placing them

bool Publication::setPictureSource(const QString &id, const QString &path, bool embed,
                                   QString *error)
{
    PageObject *target = nullptr;
    for (PageObject &object : mutableObjects())
        if (object.id == id)
            target = &object;
    if (!target) {
        if (error)
            *error = QStringLiteral("There is no such object on this page.");
        return false;
    }

    const Pic::Bits bits = Pic::read(path);
    if (bits.isNull()) {
        if (error)
            *error = bits.error.isEmpty() ? QStringLiteral("That picture could not be read.")
                                          : bits.error;
        return false;
    }

    const QFileInfo info(path);
    PageObject edited = *target;
    edited.type = info.suffix().compare(QLatin1String("pdf"), Qt::CaseInsensitive) == 0
        ? ObjectType::Pdf
        : ObjectType::Picture;
    if (embed) {
        const QString uri = Pic::toDataUri(bits.image);
        if (uri.isEmpty()) {
            if (error)
                *error = QStringLiteral("That picture could not be embedded.");
            return false;
        }
        edited.source = QStringLiteral("asset:") + addAsset(uri);
        edited.picture.link = Pic::Link::Embedded;
        edited.picture.fileSize = 0;
        edited.picture.fileModified = 0;
    } else {
        edited.source = info.absoluteFilePath();
        edited.picture.link = Pic::Link::Linked;
        edited.picture.fileSize = info.size();
        edited.picture.fileModified = info.lastModified().toSecsSinceEpoch();
    }
    edited.picture.pixelWidth = bits.pixels.width();
    edited.picture.pixelHeight = bits.pixels.height();
    // A new picture in a frame starts without the previous one's pan, zoom and
    // crop: those were measured against a different photograph.
    edited.picture.pan = QPointF();
    edited.picture.zoom = 1.0;

    if (edited.box.isEmpty() && !bits.natural.isEmpty())
        edited.box.setSize(bits.natural);

    updateObject(edited);
    return true;
}

QString Publication::placePicture(const QRectF &box, const QString &path, bool embed,
                                  QString *error)
{
    const Pic::Bits bits = Pic::read(path);
    if (bits.isNull()) {
        if (error)
            *error = bits.error.isEmpty() ? QStringLiteral("That picture could not be read.")
                                          : bits.error;
        return QString();
    }

    PageObject object;
    object.type = ObjectType::Picture;
    object.box = box;
    if (object.box.size().isEmpty()) {
        // Clicking rather than dragging places the picture at its own size
        // (§15's "Picture" hint), which is the whole point of knowing a
        // picture's resolution.
        object.box.setSize(bits.natural.isEmpty() ? defaultPictureSize() : bits.natural);
    } else {
        // A dragged box gets the picture's aspect rather than the drag's, so
        // that a careless drag does not letterbox or crop a photograph the
        // person has not even seen yet. The drag's **width** is kept, because
        // that is the measurement a person is thinking about on a page.
        if (!bits.natural.isEmpty())
            object.box.setHeight(object.box.width() * bits.natural.height()
                                 / bits.natural.width());
    }

    beginBulk();
    const QString id = addObject(object);
    if (!setPictureSource(id, path, embed, error)) {
        removeObject(id);
        endBulk();
        return QString();
    }
    endBulk();
    return id;
}

QString Publication::addPictureFrame(const QRectF &box, const QString &shapeId)
{
    PageObject object;
    object.type = ObjectType::Picture;
    object.box = box;
    if (object.box.size().isEmpty())
        object.box.setSize(defaultPictureSize());
    if (!shapeId.isEmpty() && Shapes::find(shapeId)) {
        // §9.16's fourteen frame shapes are the Smart Shape table's, so a
        // diamond frame is a picture frame whose outline is the diamond shape.
        // One shape table, one localPath(), fourteen frames for nothing.
        object.shapeId = shapeId;
        object.shapeParameters = Shapes::defaults(shapeId);
    }
    return addObject(object);
}

// ------------------------------------------------------- embed, link, update

bool Publication::embedPicture(const QString &id)
{
    const PageObject *object = this->object(id);
    if (!object || object->source.isEmpty() || object->picture.isEmbedded())
        return false;
    const Pic::Bits bits = Pic::read(object->source, object->sourcePage);
    if (bits.isNull())
        return false;
    const QString uri = Pic::toDataUri(bits.image);
    if (uri.isEmpty())
        return false;

    PageObject edited = *object;
    edited.source = QStringLiteral("asset:") + addAsset(uri);
    edited.picture.link = Pic::Link::Embedded;
    edited.picture.fileSize = 0;
    edited.picture.fileModified = 0;
    edited.picture.pixelWidth = bits.pixels.width();
    edited.picture.pixelHeight = bits.pixels.height();
    updateObject(edited);
    return true;
}

bool Publication::extractPicture(const QString &id, const QString &path, QString *error)
{
    const PageObject *object = this->object(id);
    if (!object || !object->picture.isEmbedded() || object->source.isEmpty()) {
        if (error)
            *error = QStringLiteral("That picture is not embedded.");
        return false;
    }
    const Pic::Bits bits = pictureBits(this, *object);
    if (bits.isNull()) {
        if (error)
            *error = bits.error;
        return false;
    }
    if (!bits.image.save(path)) {
        if (error)
            *error = QStringLiteral("Could not write %1.").arg(path);
        return false;
    }
    // Extracting writes the file out *and* links to it, which is what makes it
    // useful: the publication gets smaller and the picture is now a file that
    // can be edited in another application and updated here.
    return relinkPicture(id, path, error);
}

bool Publication::relinkPicture(const QString &id, const QString &path, QString *error)
{
    const PageObject *object = this->object(id);
    if (!object) {
        if (error)
            *error = QStringLiteral("There is no such object on this page.");
        return false;
    }
    const Pic::Bits bits = Pic::read(path);
    if (bits.isNull()) {
        if (error)
            *error = bits.error;
        return false;
    }
    const QFileInfo info(path);
    PageObject edited = *object;
    edited.source = info.absoluteFilePath();
    edited.picture.link = Pic::Link::Linked;
    edited.picture.fileSize = info.size();
    edited.picture.fileModified = info.lastModified().toSecsSinceEpoch();
    edited.picture.pixelWidth = bits.pixels.width();
    edited.picture.pixelHeight = bits.pixels.height();
    // The pan, the zoom, the crop and the filters stay: relinking a file that
    // has moved is not replacing the picture, and throwing the crop away would
    // undo somebody's afternoon.
    updateObject(edited);
    return true;
}

int Publication::updateChangedPictures()
{
    int changed = 0;
    beginBulk();
    const QVector<PictureUse> uses = pictureReport();
    for (const PictureUse &use : uses) {
        if (!use.outOfDate)
            continue;
        // The file is the same file; only its contents have moved on. So the
        // cache entry has to go and the remembered size and stamp have to be
        // read again — and nothing else about the picture changes.
        Pic::Store::instance().forget(use.source);
        const QFileInfo info(use.source);
        QSize pixels;
        QSizeF natural;
        if (!Pic::probe(use.source, &pixels, &natural))
            continue;
        // The object may be on a page that is not current, so it is found and
        // written through the page it is on rather than through objects().
        const int wasCurrent = m_current;
        const QString wasMaster = m_editingMaster;
        if (!use.masterId.isEmpty())
            m_editingMaster = use.masterId;
        else {
            m_editingMaster.clear();
            m_current = use.page;
        }
        if (const PageObject *object = this->object(use.objectId)) {
            PageObject edited = *object;
            edited.picture.fileSize = info.size();
            edited.picture.fileModified = info.lastModified().toSecsSinceEpoch();
            edited.picture.pixelWidth = pixels.width();
            edited.picture.pixelHeight = pixels.height();
            updateObject(edited);
            ++changed;
        }
        m_current = wasCurrent;
        m_editingMaster = wasMaster;
    }
    endBulk();
    return changed;
}

QVector<Publication::PictureUse> Publication::pictureReport() const
{
    QVector<PictureUse> out;

    const auto consider = [this, &out](const PageObject &object, int page,
                                       const QString &masterId) {
        if (object.type != ObjectType::Picture && object.type != ObjectType::Pdf)
            return;
        PictureUse use;
        use.objectId = object.id;
        use.page = page;
        use.masterId = masterId;
        use.source = object.source;
        use.box = object.box;
        use.embedded = object.picture.isEmbedded();
        use.pixels = QSize(object.picture.pixelWidth, object.picture.pixelHeight);
        use.empty = object.source.isEmpty();

        if (use.empty) {
            use.name = QStringLiteral("Empty frame");
        } else if (use.embedded || object.source.startsWith(QLatin1String("asset:"))) {
            use.embedded = true;
            use.name = QStringLiteral("Embedded picture");
        } else {
            const QFileInfo info(object.source);
            use.name = info.fileName();
            use.missing = !info.exists();
            // Out of date means the file is there and is not the file that was
            // placed. Both halves are checked, because a file restored from a
            // backup has a new modification time and the same contents, and a
            // file edited in place can keep its size.
            if (!use.missing && object.picture.fileModified) {
                const qint64 modified = info.lastModified().toSecsSinceEpoch();
                use.outOfDate = modified != object.picture.fileModified
                    || info.size() != object.picture.fileSize;
            }
        }

        if (!use.empty && !use.missing) {
            const QSizeF natural = pictureNaturalSize(this, object);
            use.dpi = Pic::effectiveDpi(QRectF(QPointF(0, 0), object.box.size()), natural,
                                        object.picture);
        }
        out.append(use);
    };

    for (int page = 0; page < m_pages.size(); ++page)
        for (const PageObject &object : m_pages.at(page).objects)
            consider(object, page, QString());
    for (const Master &master : m_masters) {
        for (const PageObject &object : master.objects)
            consider(object, -1, master.id);
        for (const PageObject &object : master.rightObjects)
            consider(object, -1, master.id);
    }
    return out;
}

// -------------------------------------------------------------- AutoFlow

int Publication::autoFlowPictures(const QStringList &paths, QStringList *unplaced)
{
    if (paths.isEmpty())
        return 0;

    // The frames to fill, in the order a person reads them: the current page
    // first, then the pages after it, then the pages before it. Starting at
    // the current page is what makes "I have twelve photographs and a
    // twelve-frame spread" work; carrying on round is what stops the command
    // from stopping dead at the last page.
    // Named `openFrames` and not `slots`: `slots` is one of Qt's keyword
    // macros, and a local variable of that name does not compile.
    struct OpenFrame
    {
        int page;
        QString objectId;
    };
    QVector<OpenFrame> openFrames;
    const auto collect = [this, &openFrames](int page) {
        for (const PageObject &object : m_pages.at(page).objects)
            if (object.isEmptyPictureFrame() && !object.locked)
                openFrames.append({page, object.id});
    };
    for (int page = m_current; page < m_pages.size(); ++page)
        collect(page);
    for (int page = 0; page < m_current; ++page)
        collect(page);

    beginBulk();
    const int wasCurrent = m_current;
    const QString wasMaster = m_editingMaster;
    m_editingMaster.clear();

    int placed = 0;
    for (const QString &path : paths) {
        if (placed >= openFrames.size())
            break;
        const OpenFrame &frame = openFrames.at(placed);
        m_current = frame.page;
        // Linked, not embedded: AutoFlow is for a folder of photographs, and
        // embedding twelve of them would put eighty megabytes in the file.
        if (setPictureSource(frame.objectId, path, false))
            ++placed;
        else
            break;
    }

    m_current = wasCurrent;
    m_editingMaster = wasMaster;
    endBulk();

    if (unplaced)
        *unplaced = paths.mid(placed);
    return placed;
}

// -------------------------------------------------------------- QR codes

QString Publication::addQrCode(const QRectF &box, const Pic::QrSettings &settings)
{
    PageObject object;
    object.type = ObjectType::QrCode;
    object.box = box;
    if (object.box.size().isEmpty())
        object.box.setSize(defaultQrSize());
    if (settings.lockSquare) {
        const double side = qMin(object.box.width(), object.box.height());
        object.box.setSize(QSizeF(side, side));
    }
    object.qr = settings;
    return addObject(object);
}

bool Publication::setQrSettings(const QString &id, const Pic::QrSettings &settings, QString *error)
{
    const PageObject *object = this->object(id);
    if (!object || object->type != ObjectType::QrCode) {
        if (error)
            *error = QStringLiteral("That is not a QR code.");
        return false;
    }
    const QString text = settings.content.encoded();
    if (!text.isEmpty() && !Pic::QrCode::encode(text, settings.ecc).isValid()) {
        // Refused rather than drawn empty: a code that is too long is a thing
        // to shorten or to drop the error correction for, and a blank square
        // would not say so.
        if (error)
            *error = QStringLiteral(
                         "That is %1 characters, which will not fit in a QR code at %2 error "
                         "correction. The most is %3.")
                         .arg(text.size())
                         .arg(Pic::qrEccName(settings.ecc))
                         .arg(Pic::QrCode::capacity(40, settings.ecc));
        return false;
    }

    PageObject edited = *object;
    edited.qr = settings;
    if (settings.lockSquare) {
        const double side = qMin(edited.box.width(), edited.box.height());
        edited.box.setSize(QSizeF(side, side));
    }
    updateObject(edited);
    return true;
}

} // namespace Doc
