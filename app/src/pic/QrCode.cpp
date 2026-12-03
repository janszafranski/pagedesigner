#include "QrCode.h"

#include <QJsonArray>
#include <QUrl>

#include <algorithm>

namespace Pic {

namespace {

// ------------------------------------------------------------- the content

struct TypeName
{
    QrType type;
    const char *token;
    const char *label;
};

const TypeName kTypes[] = {
    {QrType::PlainText, "plain-text", "Plain Text"},
    {QrType::InternetPage, "internet-page", "Internet Page"},
    {QrType::Email, "email", "Email"},
    {QrType::Telephone, "telephone", "Telephone"},
    {QrType::Sms, "sms", "SMS"},
    {QrType::VCard, "vcard", "VCard"},
    {QrType::VEvent, "vevent", "VEvent"},
};

struct EccName
{
    QrEcc ecc;
    const char *token;
    const char *label;
    /** The two bits that go in the format information. Not in level order:
     *  the standard's numbering is L=01, M=00, Q=11, H=10. */
    int bits;
};

const EccName kEccs[] = {
    {QrEcc::Low, "low", "Low", 0b01},
    {QrEcc::Medium, "medium", "Medium", 0b00},
    {QrEcc::Quartile, "quartile", "Quartile", 0b11},
    {QrEcc::High, "high", "High", 0b10},
};

int eccIndex(QrEcc ecc)
{
    switch (ecc) {
    case QrEcc::Low:
        return 0;
    case QrEcc::Medium:
        return 1;
    case QrEcc::Quartile:
        return 2;
    case QrEcc::High:
        return 3;
    }
    return 1;
}

int eccFormatBits(QrEcc ecc)
{
    for (const EccName &e : kEccs)
        if (e.ecc == ecc)
            return e.bits;
    return 0;
}

/** The block layout, by version and then by level in L, M, Q, H order: the
 *  error-correction codewords per block, and the number of blocks.
 *
 *  Everything else the encoder needs is derived — see QrCode::totalCodewords()
 *  and the comment in QrCode.h. tst_pictures checks every row of this table
 *  against the module count the placement produces, so a mistyped number
 *  fails the suite rather than producing a code that will not scan. */
struct Blocks
{
    quint8 ecPerBlock;
    quint8 blocks;
};

const Blocks kBlocks[40][4] = {
    /*  1 */ {{7, 1}, {10, 1}, {13, 1}, {17, 1}},
    /*  2 */ {{10, 1}, {16, 1}, {22, 1}, {28, 1}},
    /*  3 */ {{15, 1}, {26, 1}, {18, 2}, {22, 2}},
    /*  4 */ {{20, 1}, {18, 2}, {26, 2}, {16, 4}},
    /*  5 */ {{26, 1}, {24, 2}, {18, 4}, {22, 4}},
    /*  6 */ {{18, 2}, {16, 4}, {24, 4}, {28, 4}},
    /*  7 */ {{20, 2}, {18, 4}, {18, 6}, {26, 5}},
    /*  8 */ {{24, 2}, {22, 4}, {22, 6}, {26, 6}},
    /*  9 */ {{30, 2}, {22, 5}, {20, 8}, {24, 8}},
    /* 10 */ {{18, 4}, {26, 5}, {24, 8}, {28, 8}},
    /* 11 */ {{20, 4}, {30, 5}, {28, 8}, {24, 11}},
    /* 12 */ {{24, 4}, {22, 8}, {26, 10}, {28, 11}},
    /* 13 */ {{26, 4}, {22, 9}, {24, 12}, {22, 16}},
    /* 14 */ {{30, 4}, {24, 9}, {20, 16}, {24, 16}},
    /* 15 */ {{22, 6}, {24, 10}, {30, 12}, {24, 18}},
    /* 16 */ {{24, 6}, {28, 10}, {24, 17}, {30, 16}},
    /* 17 */ {{28, 6}, {28, 11}, {28, 16}, {28, 19}},
    /* 18 */ {{30, 6}, {26, 13}, {28, 18}, {28, 21}},
    /* 19 */ {{28, 7}, {26, 14}, {26, 21}, {26, 25}},
    /* 20 */ {{28, 8}, {26, 16}, {30, 20}, {28, 25}},
    /* 21 */ {{28, 8}, {26, 17}, {28, 23}, {30, 25}},
    /* 22 */ {{28, 9}, {28, 17}, {30, 23}, {24, 34}},
    /* 23 */ {{30, 9}, {28, 18}, {30, 25}, {30, 30}},
    /* 24 */ {{30, 10}, {28, 20}, {30, 27}, {30, 32}},
    /* 25 */ {{26, 12}, {28, 21}, {30, 29}, {30, 35}},
    /* 26 */ {{28, 12}, {28, 23}, {28, 34}, {30, 37}},
    /* 27 */ {{30, 12}, {28, 25}, {30, 34}, {30, 40}},
    /* 28 */ {{30, 13}, {28, 26}, {30, 35}, {30, 42}},
    /* 29 */ {{30, 14}, {28, 28}, {30, 38}, {30, 45}},
    /* 30 */ {{30, 15}, {28, 29}, {30, 40}, {30, 48}},
    /* 31 */ {{30, 16}, {28, 31}, {30, 43}, {30, 51}},
    /* 32 */ {{30, 17}, {28, 33}, {30, 45}, {30, 54}},
    /* 33 */ {{30, 18}, {28, 35}, {30, 48}, {30, 57}},
    /* 34 */ {{30, 19}, {28, 37}, {30, 51}, {30, 60}},
    /* 35 */ {{30, 19}, {28, 38}, {30, 53}, {30, 63}},
    /* 36 */ {{30, 20}, {28, 40}, {30, 56}, {30, 66}},
    /* 37 */ {{30, 21}, {28, 43}, {30, 59}, {30, 70}},
    /* 38 */ {{30, 22}, {28, 45}, {30, 62}, {30, 74}},
    /* 39 */ {{30, 24}, {28, 47}, {30, 65}, {30, 77}},
    /* 40 */ {{30, 25}, {28, 49}, {30, 70}, {30, 81}},
};

// ---------------------------------------------------------- GF(256) and RS

struct GaloisField
{
    int exp[512];
    int log[256];

    GaloisField()
    {
        int x = 1;
        for (int i = 0; i < 255; ++i) {
            exp[i] = x;
            log[x] = i;
            x <<= 1;
            if (x & 0x100)
                x ^= 0x11d; // the QR code's primitive polynomial
        }
        for (int i = 255; i < 512; ++i)
            exp[i] = exp[i - 255];
        log[0] = 0;
    }

    int multiply(int a, int b) const
    {
        if (a == 0 || b == 0)
            return 0;
        return exp[log[a] + log[b]];
    }
};

const GaloisField &field()
{
    static const GaloisField gf;
    return gf;
}

QVector<int> generatorPolynomial(int degree)
{
    const GaloisField &gf = field();
    QVector<int> g{1};
    for (int i = 0; i < degree; ++i) {
        QVector<int> next(g.size() + 1, 0);
        for (int j = 0; j < g.size(); ++j) {
            next[j] ^= gf.multiply(g[j], 1);
            next[j + 1] ^= gf.multiply(g[j], gf.exp[i]);
        }
        g = next;
    }
    return g;
}

QVector<int> remainder(const QVector<int> &data, int degree)
{
    const GaloisField &gf = field();
    const QVector<int> g = generatorPolynomial(degree);
    QVector<int> work = data;
    work.resize(data.size() + degree);
    for (int i = 0; i < data.size(); ++i) {
        const int c = work[i];
        if (!c)
            continue;
        for (int j = 0; j < g.size(); ++j)
            work[i + j] ^= gf.multiply(g[j], c);
    }
    return work.mid(data.size());
}

// ----------------------------------------------------- the module geometry

int sizeForVersion(int version)
{
    return 17 + 4 * version;
}

/** The alignment-pattern centres for @a version, by the standard's rule
 *  rather than by a second table: one more pattern every seven versions,
 *  evenly spaced between 6 and size − 7, the spacing rounded up to an even
 *  number. Version 32 is the one case the rule has to be told about. */
QVector<int> alignmentCentres(int version)
{
    if (version == 1)
        return {};
    const int count = version / 7 + 2;
    const int size = sizeForVersion(version);
    const int step = version == 32 ? 26 : ((version * 4 + count * 2 + 1) / (count * 2 - 2)) * 2;
    QVector<int> out;
    for (int position = size - 7; out.size() < count - 1; position -= step)
        out.prepend(position);
    out.prepend(6);
    return out;
}

/** The grid being built: the modules, and which of them are function patterns
 *  that the data must not be written over and the mask must not flip. */
struct Grid
{
    int size = 0;
    QVector<bool> dark;
    QVector<bool> reserved;

    explicit Grid(int version)
        : size(sizeForVersion(version))
        , dark(size * size, false)
        , reserved(size * size, false)
    {
    }

    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < size && y < size; }
    void set(int x, int y, bool value, bool function)
    {
        if (!inside(x, y))
            return;
        dark[y * size + x] = value;
        if (function)
            reserved[y * size + x] = true;
    }
    bool isReserved(int x, int y) const { return inside(x, y) && reserved[y * size + x]; }
    bool isDark(int x, int y) const { return inside(x, y) && dark[y * size + x]; }
};

void placeFinder(Grid &grid, int x, int y)
{
    // The 7×7 eye and its one-module light separator.
    for (int dy = -1; dy <= 7; ++dy) {
        for (int dx = -1; dx <= 7; ++dx) {
            const bool withinEye = dx >= 0 && dx <= 6 && dy >= 0 && dy <= 6;
            const bool ring = dx == 0 || dx == 6 || dy == 0 || dy == 6;
            const bool core = dx >= 2 && dx <= 4 && dy >= 2 && dy <= 4;
            grid.set(x + dx, y + dy, withinEye && (ring || core), true);
        }
    }
}

void placeFunctionPatterns(Grid &grid, int version)
{
    const int size = grid.size;
    placeFinder(grid, 0, 0);
    placeFinder(grid, size - 7, 0);
    placeFinder(grid, 0, size - 7);

    // Timing: the alternating runs along row 6 and column 6.
    for (int i = 0; i < size; ++i) {
        if (!grid.isReserved(i, 6))
            grid.set(i, 6, i % 2 == 0, true);
        if (!grid.isReserved(6, i))
            grid.set(6, i, i % 2 == 0, true);
    }

    // Alignment: a 5×5 pattern at every pair of centres except the three
    // corners, where the finders already are.
    //
    // By index, and not by asking whether the centre is already reserved: the
    // patterns at (6, …) and (…, 6) sit *on* the timing lines, so a
    // reservation test skips two of them, and a symbol five codewords short of
    // the standard's size is one that will not scan.
    const QVector<int> centres = alignmentCentres(version);
    const int last = centres.size() - 1;
    for (int iy = 0; iy <= last; ++iy) {
        for (int ix = 0; ix <= last; ++ix) {
            if ((ix == 0 && iy == 0) || (ix == 0 && iy == last) || (ix == last && iy == 0))
                continue;
            const int cx = centres.at(ix);
            const int cy = centres.at(iy);
            for (int dy = -2; dy <= 2; ++dy)
                for (int dx = -2; dx <= 2; ++dx) {
                    const bool ring = dx == -2 || dx == 2 || dy == -2 || dy == 2;
                    const bool centre = dx == 0 && dy == 0;
                    grid.set(cx + dx, cy + dy, ring || centre, true);
                }
        }
    }

    // The dark module, and the format-information areas, which are reserved
    // now and filled per mask later.
    grid.set(8, size - 8, true, true);
    for (int i = 0; i <= 8; ++i) {
        if (!grid.isReserved(i, 8))
            grid.set(i, 8, false, true);
        if (!grid.isReserved(8, i))
            grid.set(8, i, false, true);
    }
    for (int i = 0; i < 8; ++i) {
        grid.set(size - 1 - i, 8, grid.isDark(size - 1 - i, 8), true);
        grid.set(8, size - 1 - i, grid.isDark(8, size - 1 - i), true);
    }

    // Version information: two 3×6 blocks, present from version 7. Without
    // them a scanner cannot tell a version 7 code from a version 8 one, which
    // is the whole reason the blocks exist.
    if (version >= 7) {
        int value = version << 12;
        for (int i = 17; i >= 12; --i)
            if ((value >> i) & 1)
                value ^= 0x1f25 << (i - 12);
        const int bits = (version << 12) | (value & 0xfff);
        for (int i = 0; i < 18; ++i) {
            const bool on = (bits >> i) & 1;
            grid.set(i / 3, size - 11 + i % 3, on, true);
            grid.set(size - 11 + i % 3, i / 3, on, true);
        }
    }
}

/** The fifteen format-information bits for @a ecc and @a mask: five data bits,
 *  a ten-bit BCH remainder, and the standard's fixed XOR mask. */
int formatBits(QrEcc ecc, int mask)
{
    const int data = (eccFormatBits(ecc) << 3) | mask;
    int value = data << 10;
    for (int i = 14; i >= 10; --i)
        if ((value >> i) & 1)
            value ^= 0x537 << (i - 10);
    return ((data << 10) | (value & 0x3ff)) ^ 0x5412;
}

void placeFormatBits(Grid &grid, QrEcc ecc, int mask)
{
    const int size = grid.size;
    const int bits = formatBits(ecc, mask);
    // The standard's two copies, bit for bit. Both carry the same fifteen
    // bits so that a code with one corner torn off still reads.
    for (int i = 0; i < 6; ++i)
        grid.set(i, 8, (bits >> (14 - i)) & 1, true);
    grid.set(7, 8, (bits >> 8) & 1, true);
    grid.set(8, 8, (bits >> 7) & 1, true);
    grid.set(8, 7, (bits >> 6) & 1, true);
    for (int i = 9; i < 15; ++i)
        grid.set(8, 14 - i, (bits >> (14 - i)) & 1, true);
    // The second copy: the low eight bits along row 8 beside the top-right
    // finder, the high seven down column 8 above the bottom-left one. The
    // split is 8 and 7 in that order and not the other way round — with two
    // copies and a BCH code that corrects three errors, getting it backwards
    // still scans, which is exactly why it is worth being right about.
    for (int i = 0; i < 8; ++i)
        grid.set(size - 1 - i, 8, (bits >> i) & 1, true);
    for (int i = 8; i < 15; ++i)
        grid.set(8, size - 15 + i, (bits >> i) & 1, true);
    // And the dark module, which sits inside the area the copy runs through
    // and is always on.
    grid.set(8, size - 8, true, true);
}

bool maskBit(int mask, int x, int y)
{
    switch (mask) {
    case 0:
        return (x + y) % 2 == 0;
    case 1:
        return y % 2 == 0;
    case 2:
        return x % 3 == 0;
    case 3:
        return (x + y) % 3 == 0;
    case 4:
        return (y / 2 + x / 3) % 2 == 0;
    case 5:
        return (x * y) % 2 + (x * y) % 3 == 0;
    case 6:
        return ((x * y) % 2 + (x * y) % 3) % 2 == 0;
    default:
        return ((x + y) % 2 + (x * y) % 3) % 2 == 0;
    }
}

/** The standard's four penalty rules, scored over the whole symbol. The mask
 *  with the lowest score wins, which is how a QR code avoids large flat
 *  patches and anything that looks like a finder. */
int penalty(const Grid &grid)
{
    const int size = grid.size;
    int score = 0;

    const int finderA[11] = {1, 0, 1, 1, 1, 0, 1, 0, 0, 0, 0};
    const int finderB[11] = {0, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1};

    const auto scoreLine = [&](auto at) {
        int run = 1;
        for (int i = 1; i < size; ++i) {
            if (at(i) == at(i - 1)) {
                ++run;
            } else {
                if (run >= 5)
                    score += 3 + (run - 5);
                run = 1;
            }
        }
        if (run >= 5)
            score += 3 + (run - 5);
        for (int i = 0; i + 11 <= size; ++i) {
            bool a = true;
            bool b = true;
            for (int k = 0; k < 11; ++k) {
                const int value = at(i + k) ? 1 : 0;
                a = a && value == finderA[k];
                b = b && value == finderB[k];
            }
            if (a || b)
                score += 40;
        }
    };

    for (int y = 0; y < size; ++y)
        scoreLine([&](int x) { return grid.isDark(x, y); });
    for (int x = 0; x < size; ++x)
        scoreLine([&](int y) { return grid.isDark(x, y); });

    for (int y = 0; y + 1 < size; ++y)
        for (int x = 0; x + 1 < size; ++x) {
            const bool v = grid.isDark(x, y);
            if (v == grid.isDark(x + 1, y) && v == grid.isDark(x, y + 1)
                && v == grid.isDark(x + 1, y + 1))
                score += 3;
        }

    // Rule 4: how far the proportion of dark modules is from half, in steps of
    // 5%. Done in whole numbers over the module count rather than by working
    // out a percentage first — truncating the percentage puts 45.01% in the
    // same step as 45.00%, which is one step out, worth ten points, and enough
    // to pick a different mask than the standard's.
    int dark = 0;
    for (bool on : grid.dark)
        if (on)
            ++dark;
    const int total = size * size;
    const int steps = (qAbs(dark * 20 - total * 10) + total - 1) / total - 1;
    score += qMax(0, steps) * 10;
    return score;
}

QString ensureScheme(const QString &address)
{
    const QString trimmed = address.trimmed();
    if (trimmed.isEmpty())
        return trimmed;
    // A web address typed without its scheme is the commonest thing a person
    // puts in this box, and a code that reads `www.example.com` opens nothing
    // on most phones.
    if (trimmed.contains(QLatin1String("://")) || trimmed.startsWith(QLatin1String("mailto:"))
        || trimmed.startsWith(QLatin1String("tel:")))
        return trimmed;
    return QStringLiteral("https://") + trimmed;
}

QString escapeICalendar(const QString &text)
{
    QString out = text;
    out.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
    out.replace(QLatin1Char(';'), QLatin1String("\\;"));
    out.replace(QLatin1Char(','), QLatin1String("\\,"));
    out.replace(QLatin1Char('\n'), QLatin1String("\\n"));
    return out;
}

} // namespace

// ------------------------------------------------------------ the vocabulary

QString qrTypeToken(QrType type)
{
    for (const TypeName &t : kTypes)
        if (t.type == type)
            return QString::fromLatin1(t.token);
    return QStringLiteral("internet-page");
}

QrType qrTypeFromToken(const QString &token, bool *ok)
{
    for (const TypeName &t : kTypes) {
        if (token == QLatin1String(t.token)) {
            if (ok)
                *ok = true;
            return t.type;
        }
    }
    if (ok)
        *ok = false;
    return QrType::InternetPage;
}

QString qrTypeName(QrType type)
{
    for (const TypeName &t : kTypes)
        if (t.type == type)
            return QString::fromLatin1(t.label);
    return QString();
}

const QVector<QrType> &qrTypes()
{
    static const QVector<QrType> all = {QrType::PlainText, QrType::InternetPage, QrType::Email,
                                        QrType::Telephone, QrType::Sms,          QrType::VCard,
                                        QrType::VEvent};
    return all;
}

QString qrEccToken(QrEcc ecc)
{
    for (const EccName &e : kEccs)
        if (e.ecc == ecc)
            return QString::fromLatin1(e.token);
    return QStringLiteral("medium");
}

QrEcc qrEccFromToken(const QString &token, bool *ok)
{
    for (const EccName &e : kEccs) {
        if (token == QLatin1String(e.token)) {
            if (ok)
                *ok = true;
            return e.ecc;
        }
    }
    if (ok)
        *ok = false;
    return QrEcc::Medium;
}

QString qrEccName(QrEcc ecc)
{
    for (const EccName &e : kEccs)
        if (e.ecc == ecc)
            return QString::fromLatin1(e.label);
    return QString();
}

// --------------------------------------------------------------- the content

QStringList QrContent::fieldsFor(QrType type)
{
    switch (type) {
    case QrType::PlainText:
        return {QStringLiteral("Text")};
    case QrType::InternetPage:
        return {QStringLiteral("Address")};
    case QrType::Email:
        return {QStringLiteral("Address"), QStringLiteral("Subject"), QStringLiteral("Message")};
    case QrType::Telephone:
        return {QStringLiteral("Number")};
    case QrType::Sms:
        return {QStringLiteral("Number"), QStringLiteral("Message")};
    case QrType::VCard:
        return {QStringLiteral("Name"),      QStringLiteral("Organisation"),
                QStringLiteral("Job Title"), QStringLiteral("Telephone"),
                QStringLiteral("Email"),     QStringLiteral("Website"),
                QStringLiteral("Address")};
    case QrType::VEvent:
        return {QStringLiteral("Summary"),  QStringLiteral("Location"), QStringLiteral("Starts"),
                QStringLiteral("Ends"),     QStringLiteral("Description")};
    }
    return {};
}

bool QrContent::isSingleField(QrType type)
{
    return fieldsFor(type).size() == 1;
}

QString QrContent::encoded() const
{
    const auto value = [this](const char *name) {
        return fields.value(QString::fromLatin1(name)).trimmed();
    };

    switch (type) {
    case QrType::PlainText:
        return fields.value(QStringLiteral("Text"));
    case QrType::InternetPage:
        return ensureScheme(value("Address"));
    case QrType::Email: {
        const QString address = value("Address");
        if (address.isEmpty())
            return QString();
        QStringList query;
        if (!value("Subject").isEmpty())
            query.append(QStringLiteral("subject=%1")
                             .arg(QString::fromLatin1(
                                 QUrl::toPercentEncoding(value("Subject")))));
        if (!value("Message").isEmpty())
            query.append(QStringLiteral("body=%1")
                             .arg(QString::fromLatin1(
                                 QUrl::toPercentEncoding(value("Message")))));
        QString out = QStringLiteral("mailto:") + address;
        if (!query.isEmpty())
            out += QLatin1Char('?') + query.join(QLatin1Char('&'));
        return out;
    }
    case QrType::Telephone: {
        const QString number = value("Number");
        return number.isEmpty() ? QString() : QStringLiteral("tel:") + number.simplified();
    }
    case QrType::Sms: {
        const QString number = value("Number");
        if (number.isEmpty())
            return QString();
        // SMSTO: is the form Android and iOS both recognise; `sms:` with a
        // body is handled inconsistently.
        QString out = QStringLiteral("SMSTO:") + number.simplified();
        if (!value("Message").isEmpty())
            out += QLatin1Char(':') + value("Message");
        return out;
    }
    case QrType::VCard: {
        // vCard 3.0, which is what phones scanning a QR code expect. 4.0
        // exists and is better specified; 3.0 is what is actually read.
        QStringList lines;
        lines << QStringLiteral("BEGIN:VCARD") << QStringLiteral("VERSION:3.0");
        const QString name = value("Name");
        if (!name.isEmpty()) {
            lines << QStringLiteral("FN:%1").arg(name);
            // N wants family;given;…, so a plain "Jan Szafranski" is split on
            // its last space and anything more elaborate is left to FN.
            const int space = name.lastIndexOf(QLatin1Char(' '));
            if (space > 0)
                lines << QStringLiteral("N:%1;%2;;;").arg(name.mid(space + 1), name.left(space));
            else
                lines << QStringLiteral("N:%1;;;;").arg(name);
        }
        if (!value("Organisation").isEmpty())
            lines << QStringLiteral("ORG:%1").arg(value("Organisation"));
        if (!value("Job Title").isEmpty())
            lines << QStringLiteral("TITLE:%1").arg(value("Job Title"));
        if (!value("Telephone").isEmpty())
            lines << QStringLiteral("TEL;TYPE=WORK,VOICE:%1").arg(value("Telephone"));
        if (!value("Email").isEmpty())
            lines << QStringLiteral("EMAIL;TYPE=INTERNET:%1").arg(value("Email"));
        if (!value("Website").isEmpty())
            lines << QStringLiteral("URL:%1").arg(ensureScheme(value("Website")));
        if (!value("Address").isEmpty())
            lines << QStringLiteral("ADR;TYPE=WORK:;;%1")
                         .arg(QString(value("Address")).replace(QLatin1Char('\n'),
                                                                QLatin1String(";")));
        lines << QStringLiteral("END:VCARD");
        return lines.join(QStringLiteral("\r\n"));
    }
    case QrType::VEvent: {
        // iCalendar (RFC 5545) — one of the open standards docs/CLEAN-ROOM.md
        // names, and the same one the Event Manager will use in P7.
        QStringList lines;
        lines << QStringLiteral("BEGIN:VEVENT");
        if (!value("Summary").isEmpty())
            lines << QStringLiteral("SUMMARY:%1").arg(escapeICalendar(value("Summary")));
        if (!value("Location").isEmpty())
            lines << QStringLiteral("LOCATION:%1").arg(escapeICalendar(value("Location")));
        if (!value("Starts").isEmpty())
            lines << QStringLiteral("DTSTART:%1").arg(value("Starts"));
        if (!value("Ends").isEmpty())
            lines << QStringLiteral("DTEND:%1").arg(value("Ends"));
        if (!value("Description").isEmpty())
            lines << QStringLiteral("DESCRIPTION:%1").arg(escapeICalendar(value("Description")));
        lines << QStringLiteral("END:VEVENT");
        return lines.join(QStringLiteral("\r\n"));
    }
    }
    return QString();
}

QString QrContent::summary() const
{
    const QStringList names = fieldsFor(type);
    const QString first = names.isEmpty() ? QString() : fields.value(names.first()).trimmed();
    if (first.isEmpty())
        return QStringLiteral("%1 — empty").arg(qrTypeName(type));
    return QStringLiteral("%1 — %2").arg(qrTypeName(type), first.left(48));
}

QJsonObject QrContent::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("type")] = qrTypeToken(type);
    QJsonObject values;
    for (auto it = fields.cbegin(); it != fields.cend(); ++it)
        if (!it.value().isEmpty())
            values[it.key()] = it.value();
    if (!values.isEmpty())
        o[QStringLiteral("fields")] = values;
    return o;
}

QrContent QrContent::fromJson(const QJsonObject &o)
{
    QrContent content;
    content.type = qrTypeFromToken(o.value(QStringLiteral("type")).toString());
    const QJsonObject values = o.value(QStringLiteral("fields")).toObject();
    for (auto it = values.constBegin(); it != values.constEnd(); ++it)
        content.fields.insert(it.key(), it.value().toString());
    return content;
}

// --------------------------------------------------------------- the encoder

bool QrCode::at(int x, int y) const
{
    if (x < 0 || y < 0 || x >= size || y >= size)
        return false;
    return modules.at(y * size + x);
}

int QrCode::totalCodewords(int version)
{
    if (version < 1 || version > 40)
        return 0;
    // Derived rather than tabulated: lay the function patterns out and count
    // what is left. The remainder bits — the 0, 3, 4 or 7 modules a version
    // has over a whole number of codewords — fall out of the division.
    Grid grid(version);
    placeFunctionPatterns(grid, version);
    int free = 0;
    for (bool reserved : grid.reserved)
        if (!reserved)
            ++free;
    return free / 8;
}

bool QrCode::blockLayout(int version, QrEcc ecc, int *ecPerBlock, int *blocks)
{
    if (version < 1 || version > 40)
        return false;
    const Blocks &entry = kBlocks[version - 1][eccIndex(ecc)];
    if (ecPerBlock)
        *ecPerBlock = entry.ecPerBlock;
    if (blocks)
        *blocks = entry.blocks;
    return true;
}

int QrCode::capacity(int version, QrEcc ecc)
{
    int ecPerBlock = 0;
    int blocks = 0;
    if (!blockLayout(version, ecc, &ecPerBlock, &blocks))
        return 0;
    const int dataCodewords = totalCodewords(version) - ecPerBlock * blocks;
    if (dataCodewords <= 0)
        return 0;
    // Four bits of mode indicator, then the character count — eight bits up
    // to version 9 and sixteen from version 10.
    const int headerBits = 4 + (version < 10 ? 8 : 16);
    return (dataCodewords * 8 - headerBits) / 8;
}

QrCode QrCode::encode(const QString &text, QrEcc ecc)
{
    QrCode code;
    const QByteArray payload = text.toUtf8();

    int version = 0;
    for (int v = 1; v <= 40; ++v) {
        if (capacity(v, ecc) >= payload.size()) {
            version = v;
            break;
        }
    }
    if (!version)
        return code; // does not fit, even at version 40: the caller says so

    int ecPerBlock = 0;
    int blocks = 0;
    blockLayout(version, ecc, &ecPerBlock, &blocks);
    const int total = totalCodewords(version);
    const int dataCodewords = total - ecPerBlock * blocks;

    // --- the bit stream: mode, length, the bytes, a terminator and padding
    QVector<bool> bits;
    const auto put = [&bits](int value, int length) {
        for (int i = length - 1; i >= 0; --i)
            bits.append((value >> i) & 1);
    };
    put(0b0100, 4); // byte mode
    put(payload.size(), version < 10 ? 8 : 16);
    for (char byte : payload)
        put(uchar(byte), 8);
    const int capacityBits = dataCodewords * 8;
    for (int i = 0; i < qMin(4, capacityBits - bits.size()); ++i)
        bits.append(false);
    while (bits.size() % 8)
        bits.append(false);

    QVector<int> codewords;
    for (int i = 0; i + 7 < bits.size(); i += 8) {
        int value = 0;
        for (int k = 0; k < 8; ++k)
            value = (value << 1) | (bits.at(i + k) ? 1 : 0);
        codewords.append(value);
    }
    // The standard's two pad codewords, alternating, to fill the data area.
    const int pads[2] = {0xec, 0x11};
    for (int i = 0; codewords.size() < dataCodewords; ++i)
        codewords.append(pads[i % 2]);

    // --- the blocks. Short blocks first, then the long ones, which is what
    //     the standard's group 1 / group 2 split means — and which is
    //     arithmetic rather than a table: the long blocks are the remainder.
    const int shortLength = dataCodewords / blocks;
    const int longBlocks = dataCodewords % blocks;
    QVector<QVector<int>> data;
    QVector<QVector<int>> parity;
    int cursor = 0;
    for (int b = 0; b < blocks; ++b) {
        const int length = shortLength + (b >= blocks - longBlocks ? 1 : 0);
        const QVector<int> block = codewords.mid(cursor, length);
        cursor += length;
        data.append(block);
        parity.append(remainder(block, ecPerBlock));
    }

    // --- interleave: a codeword from each block in turn, then the parity the
    //     same way. This is what makes a tear across the symbol damage a
    //     little of every block rather than all of one.
    QVector<int> stream;
    const int longest = shortLength + (longBlocks ? 1 : 0);
    for (int i = 0; i < longest; ++i)
        for (const QVector<int> &block : data)
            if (i < block.size())
                stream.append(block.at(i));
    for (int i = 0; i < ecPerBlock; ++i)
        for (const QVector<int> &block : parity)
            stream.append(block.at(i));

    QVector<bool> dataBits;
    dataBits.reserve(stream.size() * 8);
    for (int word : stream)
        for (int i = 7; i >= 0; --i)
            dataBits.append((word >> i) & 1);

    // --- place the data: two modules wide, up the right-hand side and back
    //     down the next, skipping the timing column.
    Grid grid(version);
    placeFunctionPatterns(grid, version);
    int index = 0;
    bool upward = true;
    for (int column = grid.size - 1; column > 0; column -= 2) {
        if (column == 6)
            --column; // the vertical timing pattern is not a data column
        for (int step = 0; step < grid.size; ++step) {
            const int y = upward ? grid.size - 1 - step : step;
            for (int x : {column, column - 1}) {
                if (grid.isReserved(x, y))
                    continue;
                const bool bit = index < dataBits.size() ? dataBits.at(index) : false;
                ++index;
                grid.set(x, y, bit, false);
            }
        }
        upward = !upward;
    }

    // --- choose the mask: all eight, scored, lowest wins.
    int bestMask = 0;
    int bestScore = -1;
    Grid best = grid;
    for (int mask = 0; mask < 8; ++mask) {
        Grid candidate = grid;
        for (int y = 0; y < candidate.size; ++y)
            for (int x = 0; x < candidate.size; ++x)
                if (!candidate.isReserved(x, y) && maskBit(mask, x, y))
                    candidate.dark[y * candidate.size + x] =
                        !candidate.dark[y * candidate.size + x];
        placeFormatBits(candidate, ecc, mask);
        const int score = penalty(candidate);
        if (bestScore < 0 || score < bestScore) {
            bestScore = score;
            bestMask = mask;
            best = candidate;
        }
    }

    code.size = best.size;
    code.modules = best.dark;
    code.version = version;
    code.ecc = ecc;
    code.mask = bestMask;
    return code;
}

QrCode QrSettings::code() const
{
    const QString text = content.encoded();
    if (text.isEmpty())
        return QrCode();
    return QrCode::encode(text, ecc);
}

QJsonObject QrSettings::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("content")] = content.toJson();
    o[QStringLiteral("ecc")] = qrEccToken(ecc);
    o[QStringLiteral("quietZone")] = quietZone;
    if (foreground != Ink::Colour::cmykPercent(0, 0, 0, 100))
        o[QStringLiteral("foreground")] = foreground.toJson();
    if (background != Ink::Colour::rgb(1, 1, 1))
        o[QStringLiteral("background")] = background.toJson();
    if (!lockSquare)
        o[QStringLiteral("lockSquare")] = false;
    return o;
}

QrSettings QrSettings::fromJson(const QJsonObject &o)
{
    QrSettings settings;
    settings.content = QrContent::fromJson(o.value(QStringLiteral("content")).toObject());
    settings.ecc = qrEccFromToken(o.value(QStringLiteral("ecc")).toString());
    settings.quietZone = qBound(0, o.value(QStringLiteral("quietZone")).toInt(4), 8);
    // Both shapes read: an object of the colour model, and the "#rrggbb" a
    // file written before `P6` holds.
    if (o.contains(QStringLiteral("foreground")))
        settings.foreground = Ink::Colour::fromJson(o.value(QStringLiteral("foreground")));
    if (o.contains(QStringLiteral("background")))
        settings.background = Ink::Colour::fromJson(o.value(QStringLiteral("background")));
    settings.lockSquare = o.value(QStringLiteral("lockSquare")).toBool(true);
    return settings;
}

QPainterPath qrPath(const QrCode &code, double side, int quietZone)
{
    QPainterPath path;
    if (!code.isValid() || side <= 0)
        return path;
    const int quiet = qBound(0, quietZone, 8);
    const int units = code.size + 2 * quiet;
    const double cell = side / units;
    // Runs of dark modules along each row become one rectangle. That is fewer
    // path elements and, more to the point, it removes every internal seam —
    // two adjacent rectangles that share an edge can still show a hairline
    // when a PDF is rasterised, and a hairline through a QR code is a code
    // that will not scan.
    for (int y = 0; y < code.size; ++y) {
        int run = -1;
        for (int x = 0; x <= code.size; ++x) {
            const bool dark = x < code.size && code.at(x, y);
            if (dark && run < 0) {
                run = x;
            } else if (!dark && run >= 0) {
                path.addRect(QRectF((quiet + run) * cell, (quiet + y) * cell, (x - run) * cell,
                                    cell));
                run = -1;
            }
        }
    }
    return path;
}

} // namespace Pic
