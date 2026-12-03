#pragma once

#include "../colour/Colour.h"

#include <QColor>
#include <QJsonObject>
#include <QMap>
#include <QPainterPath>
#include <QString>
#include <QStringList>
#include <QVector>

// QR codes — `X9` p. 91, one of X9's own new features, and one the current
// Python PAGEdesigner already has (`qr_dialog()`, docs/CARRY-OVER.md §1).
//
// Two halves, and they are deliberately separate:
//
//   - **The content.** Seven kinds of thing a code can carry — plain text, a
//     web address, an email, a telephone number, an SMS, a contact card and a
//     calendar event — each a handful of named fields that are assembled into
//     one string. This is the half a person edits (§14.17), and the only part
//     of it that is not obvious is that the conventions are other people's:
//     `mailto:` is RFC 6068, a contact card is vCard 3.0 and an event is an
//     iCalendar `VEVENT`. A phone that scans the code has to recognise them.
//   - **The encoder.** The string turned into a grid of modules, to
//     ISO/IEC 18004: byte mode, versions 1 to 40, all four error-correction
//     levels, Reed–Solomon over GF(256), and the eight data masks scored by
//     the standard's four penalty rules.
//
// The encoder is **Jan's own**, ported: `qr_matrix()` in `pagecreator.py` is
// his code and docs/CLEAN-ROOM.md puts no limit on reading or lifting it. What
// the port adds is the three error-correction levels it did not have, the
// versions above 10 — a contact card does not fit in version 10 — and the
// version-information block that versions 7 and up need.
//
// The block table is two numbers per version and level, not five, because the
// rest is arithmetic: the total number of codewords a version holds is the
// number of modules left over after the finder, timing, alignment, format and
// version patterns are placed, and the standard's "group 1 / group 2" split
// falls out of dividing the data codewords by the block count. So the table
// that has to be right by hand is small, and a test checks every one of its
// 160 entries against the module count the placement actually produces.
namespace Pic {

/** The seven kinds of content §9.20 and §14.17 list. */
enum class QrType {
    PlainText,
    InternetPage,
    Email,
    Telephone,
    Sms,
    VCard,
    VEvent,
};

QString qrTypeToken(QrType type);
QrType qrTypeFromToken(const QString &token, bool *ok = nullptr);
QString qrTypeName(QrType type);
const QVector<QrType> &qrTypes();

/** Error-correction level: how much of the code can be dirty, torn or printed
 *  over and still read. Low recovers about 7%, High about 30%, at the cost of
 *  a bigger code for the same content. */
enum class QrEcc {
    Low,
    Medium,
    Quartile,
    High,
};

QString qrEccToken(QrEcc ecc);
QrEcc qrEccFromToken(const QString &token, bool *ok = nullptr);
QString qrEccName(QrEcc ecc);

/** What the code says, as named fields. */
struct QrContent
{
    QrType type = QrType::InternetPage;
    /** The fields, by the names `fieldsFor()` gives. A field that is not there
     *  is simply left out of the assembled string. */
    QMap<QString, QString> fields;

    /** The field names @a type takes, in the order §14.17 shows them. The
     *  first is the one §9.20's in-place Content box edits for the
     *  single-field types. */
    static QStringList fieldsFor(QrType type);
    /** Whether @a type is one field — so §9.20 can edit it in place — or
     *  several, which need §14.17. */
    static bool isSingleField(QrType type);
    /** The string that actually goes into the code. */
    QString encoded() const;
    /** A short description for the status bar and the Images report. */
    QString summary() const;

    QJsonObject toJson() const;
    static QrContent fromJson(const QJsonObject &o);
};

/** A QR code: a square grid of light and dark modules. */
struct QrCode
{
    /** The modules across and down — 21 for version 1, 177 for version 40. */
    int size = 0;
    /** Row-major, `size * size` entries; true is dark. */
    QVector<bool> modules;
    int version = 0;
    QrEcc ecc = QrEcc::Medium;
    /** Which of the eight data masks scored best. */
    int mask = 0;

    bool isValid() const { return size > 0 && modules.size() == size * size; }
    bool at(int x, int y) const;

    /** @a text encoded in byte mode at @a ecc, in the smallest version that
     *  holds it. Returns an invalid code when the text does not fit in version
     *  40 at that level, which the caller has to say out loud rather than
     *  draw an empty square. */
    static QrCode encode(const QString &text, QrEcc ecc = QrEcc::Medium);
    /** How many bytes of content fit at @a version and @a ecc, in byte mode.
     *  The §14.17 dialog shows the remaining room with this. */
    static int capacity(int version, QrEcc ecc);
    /** The total codewords @a version holds — the modules left after the
     *  function patterns, divided by eight. Public because the table's own
     *  test checks itself against it. */
    static int totalCodewords(int version);
    /** The error-correction codewords per block, and how many blocks, at
     *  @a version and @a ecc. The two numbers the table holds. */
    static bool blockLayout(int version, QrEcc ecc, int *ecPerBlock, int *blocks);
};

/** A QR code object, as it is stored: what it says, and how it is drawn.
 *
 *  §9.20's bar is exactly these eight controls, which is not a coincidence —
 *  the bar was specified from what a QR code actually has. */
struct QrSettings
{
    QrContent content;
    QrEcc ecc = QrEcc::Medium;
    /** The light margin round the code, in modules. Four is the standard's
     *  minimum and §9.20's default. */
    int quietZone = 4;
    /** The two colours a code is printed in. Ink::Colour and not QColor,
     *  because a QR code on a two-colour job is printed in one of its two
     *  inks like everything else on the page (parity H). */
    Ink::Colour foreground = Ink::Colour::cmykPercent(0, 0, 0, 100);
    Ink::Colour background = Ink::Colour::rgb(1, 1, 1);
    /** Keep the object square when it is resized. On by default, because a
     *  stretched QR code is one a scanner has to work at. */
    bool lockSquare = true;

    /** The code this says, encoded. Invalid when the content is empty or does
     *  not fit — both of which the drawing has to show rather than hide. */
    QrCode code() const;

    QJsonObject toJson() const;
    static QrSettings fromJson(const QJsonObject &o);
};

/** The dark modules of @a code as one path, drawn to fill @a side points
 *  including @a quietZone modules of margin all round.
 *
 *  One path rather than a rectangle per module, because a QR code at version
 *  40 is 31,329 modules and a PDF with thirty thousand filled rectangles in it
 *  is a PDF that takes a second to open. The path's rectangles are also
 *  snapped so that neighbouring dark modules share an edge exactly — a hairline
 *  of white between two dark modules is the commonest reason a printed code
 *  will not scan. */
QPainterPath qrPath(const QrCode &code, double side, int quietZone = 4);

} // namespace Pic
