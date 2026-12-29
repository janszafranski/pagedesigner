#include "TextFormat.h"

#include <QJsonArray>
#include <QStringList>

#include <cmath>

namespace Text {

// The field lists. Every operation over a format — merge, compare, read,
// write, "what do these two have in common" — is the same walk over the same
// fields, so the fields are written down once and the operations are generated
// from them. Adding a property is one line here and one line in the JSON
// section, and no operation can be forgotten.
#define CHAR_FIELDS(F)                                                                            \
    F(family) F(size) F(bold) F(italic) F(underline) F(underlineStyle) F(strikethrough)           \
    F(colour) F(highlight) F(outline) F(outlineWidth) F(tracking) F(kerning) F(gposKerning)       \
    F(baselineShift)                                                                              \
    F(horizontalScale) F(verticalScale) F(textCase) F(position) F(language) F(noBreak)           \
    F(charStyle) F(anchoredObject) F(indexEntry) F(noteId) F(features)

// The subset ResolvedChar also has — everything but the style name, which is a
// reference to a style rather than a property of the text.
#define CHAR_VALUE_FIELDS(F)                                                                      \
    F(family) F(size) F(bold) F(italic) F(underline) F(underlineStyle) F(strikethrough)           \
    F(colour) F(highlight) F(outline) F(outlineWidth) F(tracking) F(kerning) F(gposKerning)       \
    F(baselineShift)                                                                              \
    F(horizontalScale) F(verticalScale) F(textCase) F(position) F(language) F(noBreak)           \
    F(anchoredObject) F(noteId) F(features)

#define PARA_FIELDS(F)                                                                            \
    F(align) F(indentLeft) F(indentRight) F(indentFirst) F(spaceBefore) F(spaceAfter)             \
    F(lineSpacingMode) F(lineSpacing) F(keepWithNext) F(keepTogether) F(orphanLines)              \
    F(widowLines) F(pageBreakBefore) F(hyphenate) F(hyphenMinWord) F(hyphenMinPrefix)             \
    F(hyphenMinSuffix) F(hyphenZone) F(hyphenMaxConsecutive) F(lockToBaseline)                    \
    F(suppressSpaceSameStyle) F(spaceBeforeAtFrameStart) F(combineSpacing) F(list)                \
    F(listLevel) F(tabs) F(defaultTabWidth)

#define F_MERGE(f) if (over.f) r.f = over.f;
#define F_EMPTY(f) && !f.has_value()
#define F_EQ(f) && f == o.f
#define F_COMMON(f) if (a.f != b.f) r.f.reset();
#define F_APPLY(f) if (format.f) f = *format.f;
#define F_DROP(f) if (r.f && *r.f == base.f) r.f.reset();
#define F_RESOLVED_EQ(f) && f == o.f

namespace {

// --- the token tables -------------------------------------------------------
// Each is a straight pair list rather than a switch so that the two directions
// cannot disagree, which is the one bug a hand-written pair of converters
// reliably has.
template <class Enum>
struct Token
{
    Enum value;
    const char *token;
};

template <class Enum, int N>
QString tokenOf(const Token<Enum> (&table)[N], Enum value)
{
    for (const auto &row : table)
        if (row.value == value)
            return QString::fromLatin1(row.token);
    return QString::fromLatin1(table[0].token);
}

template <class Enum, int N>
Enum valueOf(const Token<Enum> (&table)[N], const QString &token)
{
    for (const auto &row : table)
        if (token == QLatin1String(row.token))
            return row.value;
    return table[0].value;
}

constexpr Token<TextCase> kCases[] = {
    {TextCase::AsTyped, "as-typed"}, {TextCase::Sentence, "sentence"},
    {TextCase::Lower, "lower"},      {TextCase::Upper, "upper"},
    {TextCase::Title, "title"},      {TextCase::Toggle, "toggle"},
    {TextCase::SmallCaps, "small-caps"},
};

constexpr Token<Position> kPositions[] = {
    {Position::Normal, "normal"},
    {Position::Superscript, "superscript"},
    {Position::Subscript, "subscript"},
};

constexpr Token<UnderlineStyle> kUnderlines[] = {
    {UnderlineStyle::Single, "single"}, {UnderlineStyle::None, "none"},
    {UnderlineStyle::Double, "double"}, {UnderlineStyle::Thick, "thick"},
    {UnderlineStyle::Dotted, "dotted"}, {UnderlineStyle::Dashed, "dashed"},
    {UnderlineStyle::Wavy, "wavy"},
};

constexpr Token<Align> kAligns[] = {
    {Align::Left, "left"},       {Align::Centre, "centre"},
    {Align::Right, "right"},     {Align::Justify, "justify"},
    {Align::JustifyLastCentre, "justify-last-centre"},
    {Align::JustifyLastRight, "justify-last-right"},
    {Align::JustifyAll, "justify-all"},
};

constexpr Token<LineSpacing> kLineSpacings[] = {
    {LineSpacing::Multiple, "multiple"},
    {LineSpacing::Exact, "exact"},
    {LineSpacing::AtLeast, "at-least"},
    {LineSpacing::Proportional, "proportional"},
};

constexpr Token<ListKind> kListKinds[] = {
    {ListKind::None, "none"},
    {ListKind::Bullet, "bullet"},
    {ListKind::Number, "number"},
};

constexpr Token<NumberFormat> kNumberFormats[] = {
    {NumberFormat::Arabic, "arabic"},         {NumberFormat::RomanUpper, "roman-upper"},
    {NumberFormat::RomanLower, "roman-lower"}, {NumberFormat::AlphaUpper, "alpha-upper"},
    {NumberFormat::AlphaLower, "alpha-lower"},
};

constexpr Token<TabKind> kTabKinds[] = {
    {TabKind::Left, "left"},
    {TabKind::Centre, "centre"},
    {TabKind::Right, "right"},
    {TabKind::Decimal, "decimal"},
};

// --- JSON, one overload per property type -----------------------------------
// A property at its default is left out of the file, the rule docs/FORMATS.md
// §2.1 already follows — and here "unset" and "absent" are the same thing, so
// the rule falls out of the model rather than being applied on top of it.
void put(QJsonObject &o, const char *key, const std::optional<QString> &v)
{
    if (v)
        o[QLatin1String(key)] = *v;
}
void put(QJsonObject &o, const char *key, const std::optional<double> &v)
{
    if (v)
        o[QLatin1String(key)] = *v;
}
void put(QJsonObject &o, const char *key, const std::optional<int> &v)
{
    if (v)
        o[QLatin1String(key)] = *v;
}
void put(QJsonObject &o, const char *key, const std::optional<bool> &v)
{
    if (v)
        o[QLatin1String(key)] = *v;
}
void put(QJsonObject &o, const char *key, const std::optional<Ink::Colour> &v)
{
    if (v && v->isSet())
        o[QLatin1String(key)] = v->toJson();
}
void put(QJsonObject &o, const char *key, const std::optional<TextCase> &v)
{
    if (v)
        o[QLatin1String(key)] = caseToken(*v);
}
void put(QJsonObject &o, const char *key, const std::optional<Position> &v)
{
    if (v)
        o[QLatin1String(key)] = positionToken(*v);
}
void put(QJsonObject &o, const char *key, const std::optional<UnderlineStyle> &v)
{
    if (v)
        o[QLatin1String(key)] = underlineToken(*v);
}
void put(QJsonObject &o, const char *key, const std::optional<Align> &v)
{
    if (v)
        o[QLatin1String(key)] = alignToken(*v);
}
void put(QJsonObject &o, const char *key, const std::optional<LineSpacing> &v)
{
    if (v)
        o[QLatin1String(key)] = lineSpacingToken(*v);
}
void put(QJsonObject &o, const char *key, const std::optional<ListFormat> &v)
{
    if (v)
        o[QLatin1String(key)] = v->toJson();
}
void put(QJsonObject &o, const char *key, const std::optional<QVector<TabStop>> &v)
{
    if (!v)
        return;
    QJsonArray array;
    for (const TabStop &stop : *v) {
        QJsonObject t;
        t[QStringLiteral("at")] = stop.position;
        if (stop.kind != TabKind::Left)
            t[QStringLiteral("kind")] = tabKindToken(stop.kind);
        if (!stop.leader.isNull())
            t[QStringLiteral("leader")] = QString(stop.leader);
        array.append(t);
    }
    o[QLatin1String(key)] = array;
}

void put(QJsonObject &o, const char *key, const std::optional<QStringList> &v)
{
    if (!v)
        return;
    QJsonArray array;
    for (const QString &tag : *v)
        array.append(tag);
    o[QLatin1String(key)] = array;
}

void take(const QJsonObject &o, const char *key, std::optional<QStringList> &v)
{
    if (!o.contains(QLatin1String(key)))
        return;
    QStringList tags;
    for (const QJsonValue &one : o.value(QLatin1String(key)).toArray())
        tags.append(one.toString());
    v = tags;
}

void take(const QJsonObject &o, const char *key, std::optional<QString> &v)
{
    if (o.contains(QLatin1String(key)))
        v = o.value(QLatin1String(key)).toString();
}
void take(const QJsonObject &o, const char *key, std::optional<double> &v)
{
    if (o.contains(QLatin1String(key)))
        v = o.value(QLatin1String(key)).toDouble();
}
void take(const QJsonObject &o, const char *key, std::optional<int> &v)
{
    if (o.contains(QLatin1String(key)))
        v = o.value(QLatin1String(key)).toInt();
}
void take(const QJsonObject &o, const char *key, std::optional<bool> &v)
{
    if (o.contains(QLatin1String(key)))
        v = o.value(QLatin1String(key)).toBool();
}
void take(const QJsonObject &o, const char *key, std::optional<Ink::Colour> &v)
{
    // Ink::Colour::fromJson() takes both shapes — an object of this phase's
    // model, and the "#rrggbb" string every file written before it holds.
    if (o.contains(QLatin1String(key))) {
        const Ink::Colour c = Ink::Colour::fromJson(o.value(QLatin1String(key)));
        if (c.isSet())
            v = c;
    }
}
void take(const QJsonObject &o, const char *key, std::optional<TextCase> &v)
{
    if (o.contains(QLatin1String(key)))
        v = caseFromToken(o.value(QLatin1String(key)).toString());
}
void take(const QJsonObject &o, const char *key, std::optional<Position> &v)
{
    if (o.contains(QLatin1String(key)))
        v = positionFromToken(o.value(QLatin1String(key)).toString());
}
void take(const QJsonObject &o, const char *key, std::optional<UnderlineStyle> &v)
{
    if (o.contains(QLatin1String(key)))
        v = underlineFromToken(o.value(QLatin1String(key)).toString());
}
void take(const QJsonObject &o, const char *key, std::optional<Align> &v)
{
    if (o.contains(QLatin1String(key)))
        v = alignFromToken(o.value(QLatin1String(key)).toString());
}
void take(const QJsonObject &o, const char *key, std::optional<LineSpacing> &v)
{
    if (o.contains(QLatin1String(key)))
        v = lineSpacingFromToken(o.value(QLatin1String(key)).toString());
}
void take(const QJsonObject &o, const char *key, std::optional<ListFormat> &v)
{
    if (o.contains(QLatin1String(key)))
        v = ListFormat::fromJson(o.value(QLatin1String(key)).toObject());
}
void take(const QJsonObject &o, const char *key, std::optional<QVector<TabStop>> &v)
{
    if (!o.contains(QLatin1String(key)))
        return;
    QVector<TabStop> stops;
    const QJsonArray array = o.value(QLatin1String(key)).toArray();
    for (const QJsonValue &value : array) {
        const QJsonObject t = value.toObject();
        TabStop stop;
        stop.position = t.value(QStringLiteral("at")).toDouble();
        stop.kind = tabKindFromToken(t.value(QStringLiteral("kind")).toString());
        const QString leader = t.value(QStringLiteral("leader")).toString();
        if (!leader.isEmpty())
            stop.leader = leader.at(0);
        stops.append(stop);
    }
    v = stops;
}

QString roman(int number)
{
    static const struct { int value; const char *numeral; } table[] = {
        {1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"},
        {50, "L"},   {40, "XL"},  {10, "X"},  {9, "IX"},   {5, "V"},   {4, "IV"},
        {1, "I"},
    };
    QString out;
    int left = qMax(1, number);
    for (const auto &row : table) {
        while (left >= row.value) {
            out += QLatin1String(row.numeral);
            left -= row.value;
        }
    }
    return out;
}

QString alpha(int number)
{
    // 1-26 are A-Z, then AA, AB — spreadsheet column lettering, which is what
    // every application that offers alphabetic numbering actually does.
    QString out;
    int left = qMax(1, number);
    while (left > 0) {
        const int digit = (left - 1) % 26;
        out.prepend(QChar(QLatin1Char('A').unicode() + digit));
        left = (left - 1) / 26;
    }
    return out;
}

} // namespace

// ------------------------------------------------------------------ tokens ---

QString caseToken(TextCase value) { return tokenOf(kCases, value); }
TextCase caseFromToken(const QString &token) { return valueOf(kCases, token); }
QString positionToken(Position value) { return tokenOf(kPositions, value); }
Position positionFromToken(const QString &token) { return valueOf(kPositions, token); }
QString underlineToken(UnderlineStyle value) { return tokenOf(kUnderlines, value); }
UnderlineStyle underlineFromToken(const QString &token) { return valueOf(kUnderlines, token); }
QString alignToken(Align value) { return tokenOf(kAligns, value); }
Align alignFromToken(const QString &token) { return valueOf(kAligns, token); }
QString lineSpacingToken(LineSpacing value) { return tokenOf(kLineSpacings, value); }
LineSpacing lineSpacingFromToken(const QString &token) { return valueOf(kLineSpacings, token); }
QString listKindToken(ListKind value) { return tokenOf(kListKinds, value); }
ListKind listKindFromToken(const QString &token) { return valueOf(kListKinds, token); }
QString numberFormatToken(NumberFormat value) { return tokenOf(kNumberFormats, value); }
NumberFormat numberFormatFromToken(const QString &token) { return valueOf(kNumberFormats, token); }
QString tabKindToken(TabKind value) { return tokenOf(kTabKinds, value); }
TabKind tabKindFromToken(const QString &token) { return valueOf(kTabKinds, token); }

bool isJustified(Align value)
{
    switch (value) {
    case Align::Justify:
    case Align::JustifyLastCentre:
    case Align::JustifyLastRight:
    case Align::JustifyAll:
        return true;
    case Align::Left:
    case Align::Centre:
    case Align::Right:
        break;
    }
    return false;
}

Align lastLineAlign(Align value)
{
    switch (value) {
    case Align::JustifyLastCentre:
        return Align::Centre;
    case Align::JustifyLastRight:
        return Align::Right;
    case Align::Justify:
    case Align::JustifyAll:
        return Align::Left;
    case Align::Left:
    case Align::Centre:
    case Align::Right:
        break;
    }
    return value;
}

Qt::Alignment alignToQt(Align value)
{
    switch (value) {
    case Align::Centre:
        return Qt::AlignHCenter;
    case Align::Right:
        return Qt::AlignRight;
    case Align::Justify:
    case Align::JustifyLastCentre:
    case Align::JustifyLastRight:
    case Align::JustifyAll:
        return Qt::AlignJustify;
    case Align::Left:
        break;
    }
    return Qt::AlignLeft;
}

Align alignFromQt(Qt::Alignment flags)
{
    if (flags & Qt::AlignHCenter)
        return Align::Centre;
    if (flags & Qt::AlignRight)
        return Align::Right;
    if (flags & Qt::AlignJustify)
        return Align::Justify;
    return Align::Left;
}

QString formatListNumber(int number, const ListLevel &level, const QVector<int> &parents)
{
    if (level.kind == ListKind::Bullet)
        return level.prefix + level.bullet + level.suffix;
    if (level.kind == ListKind::None)
        return QString();

    const auto write = [&level](int n) {
        switch (level.format) {
        case NumberFormat::RomanUpper:
            return roman(n);
        case NumberFormat::RomanLower:
            return roman(n).toLower();
        case NumberFormat::AlphaUpper:
            return alpha(n);
        case NumberFormat::AlphaLower:
            return alpha(n).toLower();
        case NumberFormat::Arabic:
            break;
        }
        return QString::number(n);
    };

    QStringList parts;
    if (level.includeParentNumbers)
        for (int parent : parents)
            parts << write(parent);
    parts << write(number);
    return level.prefix + parts.join(QLatin1Char('.')) + level.suffix;
}

// -------------------------------------------------------------------- tabs ---

bool TabStop::operator==(const TabStop &o) const
{
    return qFuzzyCompare(position + 1.0, o.position + 1.0) && kind == o.kind && leader == o.leader;
}

// -------------------------------------------------------------------- lists ---

bool ListLevel::operator==(const ListLevel &o) const
{
    return kind == o.kind && bullet == o.bullet && format == o.format && startAt == o.startAt
        && prefix == o.prefix && suffix == o.suffix
        && includeParentNumbers == o.includeParentNumbers
        && qFuzzyCompare(markerIndent + 1.0, o.markerIndent + 1.0)
        && qFuzzyCompare(textIndent + 1.0, o.textIndent + 1.0);
}

QJsonObject ListLevel::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("kind")] = listKindToken(kind);
    if (kind == ListKind::Bullet)
        o[QStringLiteral("bullet")] = bullet;
    if (kind == ListKind::Number) {
        o[QStringLiteral("format")] = numberFormatToken(format);
        if (startAt != 1)
            o[QStringLiteral("startAt")] = startAt;
        if (includeParentNumbers)
            o[QStringLiteral("parents")] = true;
    }
    if (!prefix.isEmpty())
        o[QStringLiteral("prefix")] = prefix;
    if (suffix != QLatin1String("."))
        o[QStringLiteral("suffix")] = suffix;
    if (!qFuzzyIsNull(markerIndent))
        o[QStringLiteral("markerIndent")] = markerIndent;
    o[QStringLiteral("textIndent")] = textIndent;
    return o;
}

ListLevel ListLevel::fromJson(const QJsonObject &o)
{
    ListLevel level;
    level.kind = listKindFromToken(o.value(QStringLiteral("kind")).toString());
    level.bullet = o.value(QStringLiteral("bullet")).toString(level.bullet);
    level.format = numberFormatFromToken(o.value(QStringLiteral("format")).toString());
    level.startAt = o.value(QStringLiteral("startAt")).toInt(1);
    level.includeParentNumbers = o.value(QStringLiteral("parents")).toBool(false);
    level.prefix = o.value(QStringLiteral("prefix")).toString();
    level.suffix = o.value(QStringLiteral("suffix")).toString(QStringLiteral("."));
    level.markerIndent = o.value(QStringLiteral("markerIndent")).toDouble(0);
    level.textIndent = o.value(QStringLiteral("textIndent")).toDouble(18);
    return level;
}

const ListLevel &ListFormat::level(int depth) const
{
    static const ListLevel fallback;
    if (levels.isEmpty())
        return fallback;
    return levels.at(qBound(0, depth, levels.size() - 1));
}

bool ListFormat::operator==(const ListFormat &o) const
{
    return name == o.name && levels == o.levels;
}

ListFormat ListFormat::bullets()
{
    ListFormat format;
    format.name = QStringLiteral("Bullets");
    static const char16_t marks[] = {0x2022, 0x25E6, 0x25AA}; // • ◦ ▪
    for (int depth = 0; depth < 3; ++depth) {
        ListLevel level;
        level.kind = ListKind::Bullet;
        level.bullet = QString(QChar(marks[depth]));
        level.suffix.clear();
        level.markerIndent = depth * 18.0;
        level.textIndent = (depth + 1) * 18.0;
        format.levels.append(level);
    }
    return format;
}

ListFormat ListFormat::numbers()
{
    ListFormat format;
    format.name = QStringLiteral("Numbers");
    static const NumberFormat styles[] = {NumberFormat::Arabic, NumberFormat::AlphaLower,
                                          NumberFormat::RomanLower};
    for (int depth = 0; depth < 3; ++depth) {
        ListLevel level;
        level.kind = ListKind::Number;
        level.format = styles[depth];
        level.markerIndent = depth * 18.0;
        level.textIndent = (depth + 1) * 18.0;
        format.levels.append(level);
    }
    return format;
}

QJsonObject ListFormat::toJson() const
{
    QJsonObject o;
    if (!name.isEmpty())
        o[QStringLiteral("name")] = name;
    QJsonArray array;
    for (const ListLevel &level : levels)
        array.append(level.toJson());
    o[QStringLiteral("levels")] = array;
    return o;
}

ListFormat ListFormat::fromJson(const QJsonObject &o)
{
    ListFormat format;
    format.name = o.value(QStringLiteral("name")).toString();
    const QJsonArray array = o.value(QStringLiteral("levels")).toArray();
    for (const QJsonValue &value : array)
        format.levels.append(ListLevel::fromJson(value.toObject()));
    return format;
}

// --------------------------------------------------------------- CharFormat ---

bool CharFormat::isEmpty() const
{
    return true CHAR_FIELDS(F_EMPTY);
}

CharFormat CharFormat::mergedWith(const CharFormat &over) const
{
    CharFormat r = *this;
    CHAR_FIELDS(F_MERGE)
    return r;
}

CharFormat CharFormat::withoutMatching(const ResolvedChar &base) const
{
    CharFormat r = *this;
    CHAR_VALUE_FIELDS(F_DROP)
    return r;
}

CharFormat CharFormat::common(const CharFormat &a, const CharFormat &b)
{
    CharFormat r = a;
    CHAR_FIELDS(F_COMMON)
    return r;
}

bool CharFormat::operator==(const CharFormat &o) const
{
    return true CHAR_FIELDS(F_EQ);
}

QJsonObject CharFormat::toJson() const
{
    QJsonObject o;
    put(o, "family", family);
    put(o, "size", size);
    put(o, "bold", bold);
    put(o, "italic", italic);
    put(o, "underline", underline);
    put(o, "underlineStyle", underlineStyle);
    put(o, "strikethrough", strikethrough);
    put(o, "colour", colour);
    put(o, "highlight", highlight);
    put(o, "outline", outline);
    put(o, "outlineWidth", outlineWidth);
    put(o, "tracking", tracking);
    put(o, "kerning", kerning);
    put(o, "gposKerning", gposKerning);
    put(o, "baselineShift", baselineShift);
    put(o, "hScale", horizontalScale);
    put(o, "vScale", verticalScale);
    put(o, "case", textCase);
    put(o, "position", position);
    put(o, "language", language);
    put(o, "noBreak", noBreak);
    put(o, "charStyle", charStyle);
    put(o, "anchor", anchoredObject);
    put(o, "index", indexEntry);
    put(o, "note", noteId);
    put(o, "features", features);
    return o;
}

CharFormat CharFormat::fromJson(const QJsonObject &o)
{
    CharFormat f;
    take(o, "family", f.family);
    take(o, "size", f.size);
    take(o, "bold", f.bold);
    take(o, "italic", f.italic);
    take(o, "underline", f.underline);
    take(o, "underlineStyle", f.underlineStyle);
    take(o, "strikethrough", f.strikethrough);
    take(o, "colour", f.colour);
    take(o, "highlight", f.highlight);
    take(o, "outline", f.outline);
    take(o, "outlineWidth", f.outlineWidth);
    take(o, "tracking", f.tracking);
    take(o, "kerning", f.kerning);
    take(o, "gposKerning", f.gposKerning);
    take(o, "baselineShift", f.baselineShift);
    take(o, "hScale", f.horizontalScale);
    take(o, "vScale", f.verticalScale);
    take(o, "case", f.textCase);
    take(o, "position", f.position);
    take(o, "language", f.language);
    take(o, "noBreak", f.noBreak);
    take(o, "charStyle", f.charStyle);
    take(o, "anchor", f.anchoredObject);
    take(o, "index", f.indexEntry);
    take(o, "note", f.noteId);
    take(o, "features", f.features);
    return f;
}

// ------------------------------------------------------------- ResolvedChar ---

void ResolvedChar::apply(const CharFormat &format)
{
    CHAR_VALUE_FIELDS(F_APPLY)
}

bool ResolvedChar::operator==(const ResolvedChar &o) const
{
    return true CHAR_VALUE_FIELDS(F_RESOLVED_EQ);
}

double ResolvedChar::effectiveSize() const
{
    // Superscript and subscript are set in a smaller face, not in the same one
    // moved up and down. 58% is the proportion a DTP application uses; a word
    // processor's two thirds reads too heavy beside body text.
    if (position != Position::Normal)
        return size * 0.58;
    return size;
}

double ResolvedChar::baselineOffset() const
{
    // Page coordinates run y down, and a baseline shift is quoted the way a
    // typographer quotes it — positive is up — so the sign flips here once
    // rather than at every call site.
    double offset = -baselineShift;
    if (position == Position::Superscript)
        offset -= size * 0.33;
    else if (position == Position::Subscript)
        offset += size * 0.16;
    return offset;
}

QFont ResolvedChar::font(double scale) const
{
    QFont f(family);
    // Pixel size and not point size: Qt would re-apply the screen's DPI on top
    // of our own scale, and the whole model is in points already (the same
    // reasoning as Render::fontFor, which this replaces for story text).
    const double vertical = verticalScale > 0 ? verticalScale / 100.0 : 1.0;
    f.setPixelSize(qMax(1, int(qRound(effectiveSize() * vertical * scale))));
    f.setBold(bold);
    f.setItalic(italic);
    // Underline and strikethrough are drawn by the renderer, not by the font:
    // the specification lists seven underline styles (§11.3's Character panel)
    // and QFont has one. Measurement is unaffected either way.
    f.setKerning(gposKerning);

    // A horizontal scale of h% on glyphs already v% tall is a stretch of h/v:
    // this is the one place the two interact, and doing it here means
    // QFontMetricsF measures the text the renderer will actually draw.
    const double horizontal = horizontalScale > 0 ? horizontalScale / 100.0 : 1.0;
    const int stretch = qBound(1, int(qRound(100.0 * horizontal / vertical)), 4000);
    if (stretch != 100)
        f.setStretch(stretch);

    // Tracking and manual kerning are both thousandths of an em, and both are
    // space added after every character, so they add up before being handed to
    // Qt as a percentage of the character's own width.
    const double thousandths = tracking + kerning;
    if (!qFuzzyIsNull(thousandths))
        f.setLetterSpacing(QFont::AbsoluteSpacing, effectiveSize() * vertical * scale
                                                       * thousandths / 1000.0);
    if (textCase == TextCase::SmallCaps)
        f.setCapitalization(QFont::SmallCaps);
    // The OpenType features last, because they are the font's own switches
    // rather than anything this function computes — and here rather than in
    // the renderer, so the layout measures the text it draws.
    applyFeatures(&f, features);
    return f;
}

QString ResolvedChar::applyCase(const QString &text) const
{
    switch (textCase) {
    case TextCase::Lower:
        return text.toLower();
    case TextCase::Upper:
        return text.toUpper();
    case TextCase::Sentence: {
        QString out = text.toLower();
        bool atStart = true;
        for (int i = 0; i < out.size(); ++i) {
            const QChar c = out.at(i);
            if (atStart && c.isLetter()) {
                out[i] = c.toUpper();
                atStart = false;
            } else if (c == QLatin1Char('.') || c == QLatin1Char('!') || c == QLatin1Char('?')) {
                atStart = true;
            }
        }
        return out;
    }
    case TextCase::Title: {
        QString out = text.toLower();
        bool atStart = true;
        for (int i = 0; i < out.size(); ++i) {
            const QChar c = out.at(i);
            if (c.isLetter() || c == QLatin1Char('\'')) {
                if (atStart) {
                    out[i] = c.toUpper();
                    atStart = false;
                }
            } else {
                atStart = true;
            }
        }
        return out;
    }
    case TextCase::Toggle: {
        QString out = text;
        for (int i = 0; i < out.size(); ++i) {
            const QChar c = out.at(i);
            out[i] = c.isUpper() ? c.toLower() : c.toUpper();
        }
        return out;
    }
    case TextCase::SmallCaps: // the font does it
    case TextCase::AsTyped:
        break;
    }
    return text;
}

// --------------------------------------------------------------- ParaFormat ---

bool ParaFormat::isEmpty() const
{
    return true PARA_FIELDS(F_EMPTY);
}

ParaFormat ParaFormat::mergedWith(const ParaFormat &over) const
{
    ParaFormat r = *this;
    PARA_FIELDS(F_MERGE)
    return r;
}

ParaFormat ParaFormat::common(const ParaFormat &a, const ParaFormat &b)
{
    ParaFormat r = a;
    PARA_FIELDS(F_COMMON)
    return r;
}

bool ParaFormat::operator==(const ParaFormat &o) const
{
    return true PARA_FIELDS(F_EQ);
}

QJsonObject ParaFormat::toJson() const
{
    QJsonObject o;
    put(o, "align", align);
    put(o, "indentLeft", indentLeft);
    put(o, "indentRight", indentRight);
    put(o, "indentFirst", indentFirst);
    put(o, "spaceBefore", spaceBefore);
    put(o, "spaceAfter", spaceAfter);
    put(o, "lineSpacingMode", lineSpacingMode);
    put(o, "lineSpacing", lineSpacing);
    put(o, "keepWithNext", keepWithNext);
    put(o, "keepTogether", keepTogether);
    put(o, "orphanLines", orphanLines);
    put(o, "widowLines", widowLines);
    put(o, "pageBreakBefore", pageBreakBefore);
    put(o, "hyphenate", hyphenate);
    put(o, "hyphenMinWord", hyphenMinWord);
    put(o, "hyphenMinPrefix", hyphenMinPrefix);
    put(o, "hyphenMinSuffix", hyphenMinSuffix);
    put(o, "hyphenZone", hyphenZone);
    put(o, "hyphenMaxConsecutive", hyphenMaxConsecutive);
    put(o, "lockToBaseline", lockToBaseline);
    put(o, "suppressSpaceSameStyle", suppressSpaceSameStyle);
    put(o, "spaceBeforeAtFrameStart", spaceBeforeAtFrameStart);
    put(o, "combineSpacing", combineSpacing);
    put(o, "list", list);
    put(o, "listLevel", listLevel);
    put(o, "tabs", tabs);
    put(o, "defaultTabWidth", defaultTabWidth);
    return o;
}

ParaFormat ParaFormat::fromJson(const QJsonObject &o)
{
    ParaFormat f;
    take(o, "align", f.align);
    take(o, "indentLeft", f.indentLeft);
    take(o, "indentRight", f.indentRight);
    take(o, "indentFirst", f.indentFirst);
    take(o, "spaceBefore", f.spaceBefore);
    take(o, "spaceAfter", f.spaceAfter);
    take(o, "lineSpacingMode", f.lineSpacingMode);
    take(o, "lineSpacing", f.lineSpacing);
    take(o, "keepWithNext", f.keepWithNext);
    take(o, "keepTogether", f.keepTogether);
    take(o, "orphanLines", f.orphanLines);
    take(o, "widowLines", f.widowLines);
    take(o, "pageBreakBefore", f.pageBreakBefore);
    take(o, "hyphenate", f.hyphenate);
    take(o, "hyphenMinWord", f.hyphenMinWord);
    take(o, "hyphenMinPrefix", f.hyphenMinPrefix);
    take(o, "hyphenMinSuffix", f.hyphenMinSuffix);
    take(o, "hyphenZone", f.hyphenZone);
    take(o, "hyphenMaxConsecutive", f.hyphenMaxConsecutive);
    take(o, "lockToBaseline", f.lockToBaseline);
    take(o, "suppressSpaceSameStyle", f.suppressSpaceSameStyle);
    take(o, "spaceBeforeAtFrameStart", f.spaceBeforeAtFrameStart);
    take(o, "combineSpacing", f.combineSpacing);
    take(o, "list", f.list);
    take(o, "listLevel", f.listLevel);
    take(o, "tabs", f.tabs);
    take(o, "defaultTabWidth", f.defaultTabWidth);
    return f;
}

// ------------------------------------------------------------- ResolvedPara ---

void ResolvedPara::apply(const ParaFormat &format)
{
    PARA_FIELDS(F_APPLY)
}

bool ResolvedPara::operator==(const ResolvedPara &o) const
{
    return true PARA_FIELDS(F_RESOLVED_EQ);
}

double ResolvedPara::baselineStep(double naturalHeight, double pointSize) const
{
    switch (lineSpacingMode) {
    case LineSpacing::Exact:
        return qMax(1.0, lineSpacing);
    case LineSpacing::AtLeast:
        return qMax(naturalHeight, lineSpacing);
    case LineSpacing::Proportional:
        return qMax(1.0, pointSize * lineSpacing / 100.0);
    case LineSpacing::Multiple:
        break;
    }
    return qMax(1.0, naturalHeight * lineSpacing);
}

} // namespace Text
