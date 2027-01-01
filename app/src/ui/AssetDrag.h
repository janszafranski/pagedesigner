#pragma once

/** What a cell dragged out of the Assets or Gallery grid carries (JAN-1159).
 *
 *  A plain `QListWidget` drags Qt's own item-model data, which nothing on the
 *  page understands, so both grids put the cell's key under one of these and
 *  the canvas hands the key back to the panel it came from, with the point it
 *  was dropped at. The bytes are the key in UTF-8 and nothing else.
 */
namespace AssetDrag {
inline constexpr char kAssetMime[] = "application/x-pagedesigner-asset";
inline constexpr char kGalleryMime[] = "application/x-pagedesigner-gallery-item";
}
