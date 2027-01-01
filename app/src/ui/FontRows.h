#pragma once

#include <QSize>
#include <QString>
#include <QStringList>

#include <functional>

class QFont;
class QFontMetrics;
class QListWidget;
class QListWidgetItem;
class QMenu;
class QWidget;

/** The rows of a font list, as the Fonts panel and the text bar's Font
 *  pulldown both draw them: each family in its own face, the favourites in a
 *  section of their own at the top under a heading that folds, and a
 *  right-click on any row to add it to the favourites or take it off
 *  (JAN-1155). One implementation, so the two lists cannot come to disagree
 *  about what a favourite looks like or where it goes. */
namespace FontRows {

/** Where a Fonts row keeps the family it stands for. §11.3's Preview Text is
 *  "what the rows render", so once a specimen is set the row's *label* is the
 *  specimen and the family is no longer readable off it — and five places used
 *  to read it off it. One role, read through `familyOf()`, is what keeps
 *  `selectedFamily()`, the hover preview, the tooltip, the favourite toggle
 *  and `refresh()`'s "show me where the caret's font is" all answering about
 *  the font rather than about the sample sentence. */
constexpr int kFamilyRole = Qt::UserRole;
/** On a heading row: "favourites" for the one that folds, "all" for the one
 *  over the full list. Empty on a font row. */
constexpr int kHeadingRole = Qt::UserRole + 1;

QString familyOf(const QListWidgetItem *item);
QString headingOf(const QListWidgetItem *item);

/** The size a row of @a text drawn in @a face takes, measured from @a base.
 *
 *  This exists to keep a list of *every installed family* out of Qt's text
 *  shaper, and it is worth a great deal more than it looks (JAN-364).
 *
 *  A row with a font of its own and no size hint is measured by
 *  `QCommonStylePrivate::viewItemSize`, which shapes the row's text in that
 *  font. Shaping a string the font cannot spell — and a symbol or icon or
 *  CJK-only face cannot spell its own Latin name — sends Qt to fontconfig for
 *  fallback families, which is an `FcFontSort` across every font installed on
 *  the machine. One row of that is cheap. Seven hundred rows of it, re-measured
 *  every time the whole application is restyled, is not: measured here on 711
 *  families, one `QApplication::setStyleSheet` took 20 seconds, and the third
 *  in a row took 50. That is what a wallpaper change cost, and it is why
 *  `tst_theme`'s `aWallpaperChangeRepaintsAnOpenWindow` could not finish.
 *
 *  A hint set up front avoids all of it, because `QStyledItemDelegate::sizeHint`
 *  returns `Qt::SizeHintRole` without shaping anything. The height is the
 *  face's own, so rows still differ the way the faces do; only the width is
 *  approximated from @a base, and width in a list decides a scrollbar. Both are
 *  pure `QFontMetrics` — ascent and descent off the primary engine, no shaping
 *  and so no fallback query. The row is still *drawn* in its own face, and the
 *  dozen rows on screen shape as they always did. */
QSize fontRowHint(const QFontMetrics &base, const QFont &face, const QString &text);

/** Whether the Favourites section is open. Saved, and shared by both lists. */
bool favouritesOpen();
void setFavouritesOpen(bool open);

struct Fill
{
    /** The size every font row is drawn at. */
    int pointSize = 12;
    /** What a row says for @a family; the family's own name when unset. */
    std::function<QString(const QString &)> label;
    /** Put the Favourites section at the top. Off for a list that is already
     *  only the favourites. */
    bool favourites = true;
};

/** Empty @a list and fill it with @a families holding @a filter,
 *  case-insensitively — preceded, when @a how asks and any favourite holds the
 *  filter, by a folding "Favourites" heading, the favourites (greyed, and not
 *  choosable, when one is no longer installed) and an "All fonts" heading. */
void fill(QListWidget *list, const QStringList &families, const QString &filter,
          const Fill &how = {});

/** When @a item is the Favourites heading, fold or unfold it and say so. The
 *  caller fills the list again. */
bool toggleHeading(const QListWidgetItem *item);

/** The right-click menu for @a family: Add to Favourites, or Remove from
 *  Favourites when it is one. Deletes itself when closed. */
QMenu *favouriteMenu(QWidget *parent, const QString &family);

/** Give @a list that menu on a right-click over a font row. */
void offerFavouriteMenu(QListWidget *list);

} // namespace FontRows
