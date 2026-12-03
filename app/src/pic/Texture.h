#pragma once

#include <QImage>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

// The texture library: the bitmaps a bitmap fill, a bitmap transparency and a
// photo border are made of.
//
// **Every one of them is generated.** PagePlus ships hundreds of texture and
// border bitmaps and they are Serif's artwork, so `docs/CLEAN-ROOM.md` puts
// them out of reach — and that is just as well, because a library of
// photographs is megabytes of resource for something a function can produce at
// exactly the size it is wanted. Each texture is a closed-form function of
// position with a fixed hash in place of a random seed, so the same name gives
// the same bitmap on every machine, at every size and in every print run.
//
// The same approach the icon set takes (`docs/ICONS.md`): geometry in code,
// nothing to licence, nothing to keep in step.
namespace Pic {

/** One entry in the library. */
struct Texture
{
    /** The key an Ink::Fill's `bitmap`, an Ink::Transparency's `bitmap` or an
     *  Ink::Border's `name` holds. */
    QString key;
    QString name;
    QString category;
};

/** The bitmap fills, in gallery order (§9.26's Bitmap gallery). */
QVector<Texture> fillTextures();
/** The transparency bitmaps — greyscale, where white is opaque (§9.27). */
QVector<Texture> transparencyTextures();
/** The photo-based borders (`X5` p. 196). */
QVector<Texture> borderTextures();

/** The categories of the bitmap fills, in gallery order. */
QStringList fillCategories();

/** The texture named @a key, drawn at @a size. An unknown key gives a null
 *  image rather than a guess: a fill that silently became a different texture
 *  would be worse than one that visibly drew nothing. */
QImage fillTexture(const QString &key, const QSize &size);

/** The transparency mask named @a key at @a size, `QImage::Format_Grayscale8`
 *  where 255 is opaque. */
QImage transparencyMask(const QString &key, const QSize &size);

/** One tile of the border named @a key, as it appears along the **top** edge:
 *  @a size wide and the border's thickness tall, with alpha. The renderer
 *  rotates it for the other three edges, which is what makes a border that
 *  meets at the corners. */
QImage borderTile(const QString &key, const QSize &size);

/** True when @a key names something in the library, as opposed to a path or
 *  an `asset:` key for one of the user's own pictures. */
bool isLibraryTexture(const QString &key);

} // namespace Pic
