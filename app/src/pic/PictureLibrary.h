#pragma once

#include <QPixmap>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

// The shared `just a...` picture library.
//
// docs/CARRY-OVER.md §1 lists two lines that come across here:
//
//   - **Shared `just a...` folders** in Documents and Pictures, created on
//     demand (`pagecreator.py:45`). One picture library across the whole
//     collection, so a photograph dropped in from GRAPHICartist is there in
//     PAGEdesigner without being copied.
//   - **Picture from Library…**, the picker over it
//     (`picture_from_library()`).
//
// Both are Jan's own code and both are ported rather than redesigned. Two
// things are deliberately kept exactly as they are, because changing either
// would break the sharing that is the point:
//
//   - the folder is `~/Pictures/just a...`, spelled with the ellipsis, which
//     is what the current app creates and what the other apps in the
//     collection look in;
//   - the stock library root is `~/.local/share/justapps/images`, under the
//     collection's shared directory and not under this application's.
//
// The library is **read, never copied**. A photograph inserted from it is
// linked to where it lives, so a 6 MB original stays one 6 MB file however
// many publications place it.
namespace Pic {

/** Which of the two shared folders. */
enum class SharedFolder {
    /** `~/Documents/just a...` — where the collection's apps save. */
    Documents,
    /** `~/Pictures/just a...` — the shared picture library. */
    Pictures,
};

/** The folder's path, created if it is not there. Returns an empty string
 *  only if it could not be created, which is a read-only home directory and
 *  is worth saying out loud rather than crashing. */
QString sharedFolder(SharedFolder which);

/** The root the stock-photo library is scanned from. */
QString libraryRoot();

/** One pickable category: a directory that directly holds pictures. */
struct Category
{
    /** The path relative to the root, with separators spelled " / " — which
     *  is how a person reads "Premium Image Collection 6 / People". */
    QString label;
    QString path;
    int count = 0;
};

/** Every leaf directory under @a root that directly contains pictures, sorted
 *  by label. Leaf directories rather than every directory, because a
 *  collection's top level is a list of collections and picking it would show
 *  nothing.
 *
 *  @a root defaults to `libraryRoot()` and then the shared Pictures folder, so
 *  a machine with no stock library still has somewhere to pick from: whatever
 *  the person has put in `~/Pictures/just a...`. A partial or absent library
 *  gives an empty list rather than an error — a copy may still be coming
 *  across from the NAS. */
QVector<Category> categories(const QString &root = QString());

/** The pictures in @a directory, by full path, sorted. */
QStringList picturesIn(const QString &directory);

/** A thumbnail of @a path, no bigger than @a side pixels.
 *
 *  Decoded small by `QImageReader::setScaledSize` rather than loaded and
 *  scaled: Jan's note in `library_thumbnail()` is that the stock photographs
 *  are about 6.7 MB each, so a grid of forty of them loaded at full size is a
 *  gigabyte and several seconds. This is the same function, in C++. */
QPixmap thumbnail(const QString &path, int side = 96);

} // namespace Pic
