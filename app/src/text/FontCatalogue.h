#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

// The Fonts panel's model (parity E, "Fonts panel: installed set, recently
// used, favourites, hover for in-situ preview, swap-all-instances"), and font
// substitution on open ("Font substitution when a publication names a font
// that is not installed").
//
// The panel is a view over this; the substitution happens at load time and has
// no panel at all. They live together because they are the same question asked
// twice — "what have we actually got, and what is the nearest thing to what
// was asked for".
namespace Text {

class FontCatalogue
{
public:
    FontCatalogue();

    /** Every installed family, sorted. Cached: QFontDatabase's first call is
     *  slow and the Fonts panel asks on every keystroke of its filter. */
    static QStringList installed();
    static bool isInstalled(const QString &family);
    /** "OpenType", "TrueType" or an empty string — what the Font control marks
     *  a row with (UI spec §9.12 row 2). */
    static QString technology(const QString &family);
    /** Families holding @a filter, case-insensitively. */
    static QStringList matching(const QString &filter);

    /** The nearest installed family to @a family, by Qt's own substitution
     *  table first and then by a serif/sans/monospace reading of the name.
     *  Never empty: there is always some font to set text in. */
    static QString substituteFor(const QString &family);
    /** Which of @a families are missing, and what each would be set in
     *  instead — the report the dialog shows when a publication is opened on
     *  a machine without its fonts. */
    static QHash<QString, QString> substitutions(const QStringList &families);

    // --- the panel's own lists, which persist between sessions -----------
    QStringList recent() const { return m_recent; }
    void noteUsed(const QString &family);

    /** The favourite families, sorted. Read from the settings on every call
     *  rather than held, because two places keep a catalogue — the Fonts
     *  panel and the text bar's Font pulldown — and a favourite added in one
     *  has to be a favourite in the other (JAN-1155). */
    static QStringList favourites();
    static bool isFavourite(const QString &family);
    /** Add or remove @a family, and say so through `FontFavourites` when that
     *  changed anything. */
    static void setFavourite(const QString &family, bool favourite);

    /** Read and write the recent list. The panel calls `load()` once and
     *  `save()` whenever it changes. */
    void load();
    void save() const;

private:
    QStringList m_recent;
};

/** Says when the favourite fonts change, wherever they were changed from, so
 *  every list showing them can redraw. One for the process. */
class FontFavourites : public QObject
{
    Q_OBJECT

public:
    static FontFavourites &instance();

Q_SIGNALS:
    void changed();
};

} // namespace Text
