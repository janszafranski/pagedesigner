#pragma once

#include "Design.h"
#include "../colour/Palette.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

// The Brand Kit (JAN-1086): a person's own colours, fonts and logos, kept on
// this computer rather than in any one publication, so they are the same in
// every file that is opened.
//
// A colour scheme recolours one publication; a kit is what carries from one
// file to the next. It is shown in three places, each of which already
// existed for something else: its colours are a palette in the Swatches
// panel's drop-down, its logos and its three fonts are the Assets panel's
// Brand Kit category, and the one dialog that edits it is Format ▸ Brand Kit.
//
// The whole store is one JSON file, `assets/brand-kits.json` in the session
// data directory, beside My Designs. A logo is kept *in* that file as a `data:`
// URI rather than as a path to wherever it was chosen from: a kit that broke
// when somebody tidied their Downloads folder would not be a kit, and it
// means an exported kit is that same JSON and nothing else.
namespace Asset {

/** One logo in a kit. */
struct BrandLogo
{
    QString name;
    /** The picture itself, as a `data:` URI (`Pic::toDataUri`). */
    QString dataUri;

    QJsonObject toJson() const;
    static BrandLogo fromJson(const QJsonObject &o);
    bool operator==(const BrandLogo &o) const;
};

/** Which of a kit's three fonts. */
enum class BrandFont {
    Heading,
    Subheading,
    Body,
};

QVector<BrandFont> brandFonts();
/** "Heading", "Subheading", "Body". */
QString brandFontName(BrandFont role);
/** `heading`, `subheading`, `body` — what an asset key and the file say. */
QString brandFontToken(BrandFont role);
/** The point size a new text object in @a role is made at, when a font is
 *  clicked with no text selected: 36, 24 and 12. */
double brandFontSize(BrandFont role);

/** A brand kit. */
struct BrandKit
{
    /** Stable, and what the Swatches drop-down and an asset key name. */
    QString id;
    QString name;
    /** Named colours. Every one has a name: a brand colour with no name is not
     *  a brand colour. */
    QVector<Ink::Swatch> colours;
    QString headingFont;
    QString subheadingFont;
    QString bodyFont;
    QVector<BrandLogo> logos;

    bool isNull() const { return id.isEmpty(); }
    QString font(BrandFont role) const;
    void setFont(BrandFont role, const QString &family);
    /** The colours as a palette for the Swatches panel — not editable there,
     *  because the kit is edited in its own dialog and a palette edit that
     *  changed every other publication on the machine would be a surprise. */
    Ink::Palette palette() const;

    QJsonObject toJson() const;
    static BrandKit fromJson(const QJsonObject &o);
    bool operator==(const BrandKit &o) const;
};

// --- the store ------------------------------------------------------------
/** Every kit, in the order they were made. Read from the file each call, so a
 *  kit saved in one window is in the next window's Swatches panel. */
QVector<BrandKit> brandKits();
/** The kit @a id names, or a null one. */
BrandKit brandKit(const QString &id);
/** Replace the whole store with @a kits. A kit with no id is given one. */
bool saveBrandKits(const QVector<BrandKit> &kits, QString *error = nullptr);
/** A new id no kit in @a kits has, made from @a name. */
QString newBrandKitId(const QString &name, const QVector<BrandKit> &kits);
/** Where the kits are kept. */
QString brandKitsPath();

/** @a path read as a logo named after the file, or a null one with the
 *  reason in @a error. Anything `Pic::read()` can open will do, SVG included;
 *  SVG and PDF are drawn at @a longestSide pixels on their longer side. */
BrandLogo logoFromFile(const QString &path, QString *error = nullptr,
                       int longestSide = 1200);

// --- export and import ----------------------------------------------------
/** The file extension for an exported kit, without the dot. */
QString brandKitSuffix();
/** Write @a kit to @a path on its own, logos and all. */
bool exportBrandKit(const BrandKit &kit, const QString &path, QString *error = nullptr);
/** Read the kit in @a path without storing it — what the Brand Kit dialog's
 *  Import does, since the dialog saves on OK. Null, with the reason in
 *  @a error, for a file that is not a kit or is from a newer version. */
BrandKit readBrandKitFile(const QString &path, QString *error = nullptr);
/** Read the kit in @a path and add it to the store. Its id is changed when it
 *  would collide with one already there, so importing the same file twice
 *  gives two kits rather than silently replacing the first. Returns the kit
 *  as stored, or a null one with the reason in @a error. */
BrandKit importBrandKit(const QString &path, QString *error = nullptr);

// --- on the page ----------------------------------------------------------
/** What logo @a index of @a kit puts on the page: one picture, 200pt on its
 *  longer side, embedded when it is placed. */
Design brandLogoDesign(const BrandKit &kit, int index);
/** What a font click makes when nothing is selected: one artistic text
 *  object saying "Heading", "Subheading" or "Body text" in that face. */
Design brandFontDesign(const BrandKit &kit, BrandFont role);

/** Set @a role's font of @a kit on the whole of every text object among
 *  @a targets. Returns the ids changed. The caller owns the undo entry. */
QStringList applyBrandFont(Doc::Publication *publication, const BrandKit &kit, BrandFont role,
                           const QStringList &targets);

} // namespace Asset
