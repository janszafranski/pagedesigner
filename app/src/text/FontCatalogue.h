#pragma once

#include <QHash>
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
    QStringList favourites() const { return m_favourites; }
    bool isFavourite(const QString &family) const { return m_favourites.contains(family); }
    void setFavourite(const QString &family, bool favourite);

    /** Read and write both lists. The panel calls `load()` once and `save()`
     *  whenever either changes. */
    void load();
    void save() const;

private:
    QStringList m_recent;
    QStringList m_favourites;
};

} // namespace Text
