#include "Notes.h"

#include "Story.h"

#include <QJsonArray>

namespace Text {

QString noteKindToken(NoteKind kind)
{
    return kind == NoteKind::Endnote ? QStringLiteral("endnote") : QStringLiteral("footnote");
}

NoteKind noteKindFromToken(const QString &token)
{
    return token == QLatin1String("endnote") ? NoteKind::Endnote : NoteKind::Footnote;
}

QString noteScopeToken(NoteScope scope)
{
    switch (scope) {
    case NoteScope::PerPage:
        return QStringLiteral("per-page");
    case NoteScope::PerSection:
        return QStringLiteral("per-section");
    case NoteScope::PerChapter:
        return QStringLiteral("per-chapter");
    case NoteScope::Continuous:
        break;
    }
    return QStringLiteral("continuous");
}

NoteScope noteScopeFromToken(const QString &token)
{
    if (token == QLatin1String("per-page"))
        return NoteScope::PerPage;
    if (token == QLatin1String("per-section"))
        return NoteScope::PerSection;
    if (token == QLatin1String("per-chapter"))
        return NoteScope::PerChapter;
    return NoteScope::Continuous;
}

QString noteFormatToken(NoteFormat format)
{
    switch (format) {
    case NoteFormat::LowerRoman:
        return QStringLiteral("lower-roman");
    case NoteFormat::UpperRoman:
        return QStringLiteral("upper-roman");
    case NoteFormat::LowerAlpha:
        return QStringLiteral("lower-alpha");
    case NoteFormat::UpperAlpha:
        return QStringLiteral("upper-alpha");
    case NoteFormat::Symbols:
        return QStringLiteral("symbols");
    case NoteFormat::Decimal:
        break;
    }
    return QStringLiteral("decimal");
}

NoteFormat noteFormatFromToken(const QString &token)
{
    if (token == QLatin1String("lower-roman"))
        return NoteFormat::LowerRoman;
    if (token == QLatin1String("upper-roman"))
        return NoteFormat::UpperRoman;
    if (token == QLatin1String("lower-alpha"))
        return NoteFormat::LowerAlpha;
    if (token == QLatin1String("upper-alpha"))
        return NoteFormat::UpperAlpha;
    if (token == QLatin1String("symbols"))
        return NoteFormat::Symbols;
    return NoteFormat::Decimal;
}

namespace {

QString romanNumeral(int index)
{
    // Past 3,999 there is no standard numeral, and a 4,000th footnote in one
    // sequence is a document problem rather than a numbering one. The decimal
    // is the honest answer.
    if (index <= 0 || index > 3999)
        return QString::number(index);
    static const struct { int value; const char *numeral; } table[] = {
        {1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"},
        {50, "L"},   {40, "XL"},  {10, "X"},  {9, "IX"},   {5, "V"},   {4, "IV"},
        {1, "I"},
    };
    QString out;
    int left = index;
    for (const auto &row : table) {
        while (left >= row.value) {
            out += QLatin1String(row.numeral);
            left -= row.value;
        }
    }
    return out;
}

/** a, b, … z, aa, ab, … — bijective base 26, which is what a lettered sequence
 *  is. Not base 26: there is no zero letter, so `z` is followed by `aa` and
 *  not by `ba`. */
QString alphaNumeral(int index)
{
    if (index <= 0)
        return QString::number(index);
    QString out;
    int left = index;
    while (left > 0) {
        const int digit = (left - 1) % 26;
        out.prepend(QChar(QLatin1Char('a').unicode() + digit));
        left = (left - 1) / 26;
    }
    return out;
}

/** `*`, `†`, `‡`, `§`, `¶`, then two of each, then three. The traditional
 *  sequence, and the reason a symbol scheme is usually set to restart per page:
 *  `***` is a worse answer than `12`, and the way to avoid it is to number by
 *  page rather than to lengthen the table. */
QString symbolNumeral(int index)
{
    if (index <= 0)
        return QString::number(index);
    static const QChar symbols[] = {QChar(0x002A), QChar(0x2020), QChar(0x2021), QChar(0x00A7),
                                    QChar(0x00B6)};
    constexpr int count = int(sizeof(symbols) / sizeof(symbols[0]));
    const int which = (index - 1) % count;
    const int repeat = (index - 1) / count + 1;
    return QString(repeat, symbols[which]);
}

} // namespace

QString formatNoteNumber(int index, NoteFormat format)
{
    switch (format) {
    case NoteFormat::LowerRoman:
        return romanNumeral(index).toLower();
    case NoteFormat::UpperRoman:
        return romanNumeral(index);
    case NoteFormat::LowerAlpha:
        return alphaNumeral(index);
    case NoteFormat::UpperAlpha:
        return alphaNumeral(index).toUpper();
    case NoteFormat::Symbols:
        return symbolNumeral(index);
    case NoteFormat::Decimal:
        break;
    }
    return QString::number(index);
}

QString noteScopeKey(NoteKind kind, int page, const NoteOptions &options)
{
    const NoteScope scope =
        kind == NoteKind::Endnote ? options.endnoteScope : options.footnoteScope;
    const QString prefix = noteKindToken(kind) + QLatin1Char('/');
    switch (scope) {
    case NoteScope::PerPage:
        return prefix + QStringLiteral("page:") + QString::number(page);
    case NoteScope::PerSection:
        return prefix + QStringLiteral("section:")
            + QString::number(options.sectionOfPage.value(page, 0));
    case NoteScope::PerChapter:
        // The book facility is a separate card. Until it lands there is one
        // chapter, so this answers like Continuous rather than refusing — a
        // file written by a later version must still open here.
        return prefix + QStringLiteral("chapter:0");
    case NoteScope::Continuous:
        break;
    }
    return prefix + QStringLiteral("all");
}

QJsonObject Note::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")] = id;
    o[QStringLiteral("kind")] = noteKindToken(kind);
    QJsonArray array;
    for (const Paragraph &paragraph : paragraphs)
        array.append(paragraph.toJson());
    o[QStringLiteral("paragraphs")] = array;
    return o;
}

Note Note::fromJson(const QJsonObject &o)
{
    Note note;
    note.id = o.value(QStringLiteral("id")).toString();
    note.kind = noteKindFromToken(o.value(QStringLiteral("kind")).toString());
    const QJsonArray array = o.value(QStringLiteral("paragraphs")).toArray();
    for (const QJsonValue &value : array)
        note.paragraphs.append(Paragraph::fromJson(value.toObject()));
    if (note.paragraphs.isEmpty())
        note.paragraphs.append(Paragraph());
    return note;
}

bool NoteOptions::operator==(const NoteOptions &o) const
{
    return footnoteScope == o.footnoteScope && footnoteFormat == o.footnoteFormat
        && footnoteStart == o.footnoteStart && endnoteScope == o.endnoteScope
        && endnoteFormat == o.endnoteFormat && endnoteStart == o.endnoteStart
        && footnoteStyle == o.footnoteStyle && endnoteStyle == o.endnoteStyle
        && qFuzzyCompare(separatorLength + 1.0, o.separatorLength + 1.0)
        && qFuzzyCompare(separatorThickness + 1.0, o.separatorThickness + 1.0)
        && qFuzzyCompare(separatorSpaceAbove + 1.0, o.separatorSpaceAbove + 1.0)
        && qFuzzyCompare(separatorSpaceBelow + 1.0, o.separatorSpaceBelow + 1.0)
        && qFuzzyCompare(noteSpacing + 1.0, o.noteSpacing + 1.0);
}

QJsonObject NoteOptions::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("footnoteScope")] = noteScopeToken(footnoteScope);
    o[QStringLiteral("footnoteFormat")] = noteFormatToken(footnoteFormat);
    o[QStringLiteral("footnoteStart")] = footnoteStart;
    o[QStringLiteral("endnoteScope")] = noteScopeToken(endnoteScope);
    o[QStringLiteral("endnoteFormat")] = noteFormatToken(endnoteFormat);
    o[QStringLiteral("endnoteStart")] = endnoteStart;
    o[QStringLiteral("footnoteStyle")] = footnoteStyle;
    o[QStringLiteral("endnoteStyle")] = endnoteStyle;
    o[QStringLiteral("separatorLength")] = separatorLength;
    o[QStringLiteral("separatorThickness")] = separatorThickness;
    o[QStringLiteral("separatorSpaceAbove")] = separatorSpaceAbove;
    o[QStringLiteral("separatorSpaceBelow")] = separatorSpaceBelow;
    o[QStringLiteral("noteSpacing")] = noteSpacing;
    return o;
}

NoteOptions NoteOptions::fromJson(const QJsonObject &o)
{
    NoteOptions n;
    const auto number = [&o](const char *key, double fallback) {
        return o.value(QLatin1String(key)).toDouble(fallback);
    };
    if (o.contains(QStringLiteral("footnoteScope")))
        n.footnoteScope = noteScopeFromToken(o.value(QStringLiteral("footnoteScope")).toString());
    if (o.contains(QStringLiteral("footnoteFormat")))
        n.footnoteFormat = noteFormatFromToken(o.value(QStringLiteral("footnoteFormat")).toString());
    n.footnoteStart = o.value(QStringLiteral("footnoteStart")).toInt(n.footnoteStart);
    if (o.contains(QStringLiteral("endnoteScope")))
        n.endnoteScope = noteScopeFromToken(o.value(QStringLiteral("endnoteScope")).toString());
    if (o.contains(QStringLiteral("endnoteFormat")))
        n.endnoteFormat = noteFormatFromToken(o.value(QStringLiteral("endnoteFormat")).toString());
    n.endnoteStart = o.value(QStringLiteral("endnoteStart")).toInt(n.endnoteStart);
    if (o.contains(QStringLiteral("footnoteStyle")))
        n.footnoteStyle = o.value(QStringLiteral("footnoteStyle")).toString();
    if (o.contains(QStringLiteral("endnoteStyle")))
        n.endnoteStyle = o.value(QStringLiteral("endnoteStyle")).toString();
    n.separatorLength = number("separatorLength", n.separatorLength);
    n.separatorThickness = number("separatorThickness", n.separatorThickness);
    n.separatorSpaceAbove = number("separatorSpaceAbove", n.separatorSpaceAbove);
    n.separatorSpaceBelow = number("separatorSpaceBelow", n.separatorSpaceBelow);
    n.noteSpacing = number("noteSpacing", n.noteSpacing);
    return n;
}

} // namespace Text
