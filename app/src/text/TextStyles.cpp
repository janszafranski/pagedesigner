#include "TextStyles.h"

#include <QJsonArray>
#include <QSet>

namespace Text {

QString styleKindToken(StyleKind kind)
{
    return kind == StyleKind::Character ? QStringLiteral("character")
                                        : QStringLiteral("paragraph");
}

StyleKind styleKindFromToken(const QString &token)
{
    return token == QLatin1String("character") ? StyleKind::Character : StyleKind::Paragraph;
}

QJsonObject Style::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("name")] = name;
    o[QStringLiteral("kind")] = styleKindToken(kind);
    if (!basedOn.isEmpty())
        o[QStringLiteral("basedOn")] = basedOn;
    if (!nextStyle.isEmpty())
        o[QStringLiteral("next")] = nextStyle;
    const QJsonObject c = character.toJson();
    if (!c.isEmpty())
        o[QStringLiteral("character")] = c;
    if (kind == StyleKind::Paragraph) {
        const QJsonObject p = paragraph.toJson();
        if (!p.isEmpty())
            o[QStringLiteral("paragraph")] = p;
    }
    if (builtIn)
        o[QStringLiteral("builtIn")] = true;
    return o;
}

Style Style::fromJson(const QJsonObject &o)
{
    Style style;
    style.name = o.value(QStringLiteral("name")).toString();
    style.kind = styleKindFromToken(o.value(QStringLiteral("kind")).toString());
    style.basedOn = o.value(QStringLiteral("basedOn")).toString();
    style.nextStyle = o.value(QStringLiteral("next")).toString();
    style.character = CharFormat::fromJson(o.value(QStringLiteral("character")).toObject());
    style.paragraph = ParaFormat::fromJson(o.value(QStringLiteral("paragraph")).toObject());
    style.builtIn = o.value(QStringLiteral("builtIn")).toBool();
    return style;
}

StyleSheet::StyleSheet() = default;

StyleSheet StyleSheet::withDefaults()
{
    StyleSheet sheet;

    const auto paragraphStyle = [](const QString &name, const QString &basedOn,
                                   const CharFormat &character, const ParaFormat &paragraph,
                                   const QString &next = {}) {
        Style style;
        style.name = name;
        style.kind = StyleKind::Paragraph;
        style.basedOn = basedOn;
        style.nextStyle = next;
        style.character = character;
        style.paragraph = paragraph;
        style.builtIn = true;
        return style;
    };

    // Normal is the root: it names the face and the size, and every other
    // style says only how it differs. That is what makes changing the body
    // face one edit.
    {
        CharFormat character;
        character.family = QStringLiteral("Noto Serif");
        character.size = 11.0;
        character.colour = Ink::Colour::defaultInk();
        ParaFormat paragraph;
        paragraph.align = Align::Left;
        paragraph.lineSpacingMode = LineSpacing::Multiple;
        paragraph.lineSpacing = 1.2;
        paragraph.hyphenate = false;
        sheet.m_styles.append(paragraphStyle(QStringLiteral("Normal"), {}, character, paragraph));
    }

    // The six presets the Python PAGEdesigner's Format ▸ Text Styles menu has
    // (`TEXT_STYLE_PRESETS`), ported rather than redesigned — docs/CARRY-OVER.md
    // §2 — with the point sizes taken off its 96-dpi pixel values.
    {
        CharFormat character;
        character.family = QStringLiteral("Noto Sans");
        character.size = 27.0;
        character.bold = true;
        character.colour = Ink::Colour::rgb8(0x1f, 0x2a, 0x30);
        ParaFormat paragraph;
        paragraph.spaceAfter = 8.0;
        paragraph.keepWithNext = true;
        sheet.m_styles.append(paragraphStyle(QStringLiteral("Title"), QStringLiteral("Normal"),
                                             character, paragraph, QStringLiteral("Body")));
    }
    struct Heading { const char *name; double size; double before; double after; };
    static const Heading headings[] = {
        {"Heading 1", 19.5, 14.0, 6.0},
        {"Heading 2", 15.0, 12.0, 5.0},
        {"Heading 3", 12.0, 10.0, 4.0},
        // JAN-1143: the text bar's block type list goes to four headings.
        {"Heading 4", 11.0, 8.0, 3.0},
    };
    for (const Heading &heading : headings) {
        CharFormat character;
        character.family = QStringLiteral("Noto Sans");
        character.size = heading.size;
        character.bold = true;
        ParaFormat paragraph;
        paragraph.spaceBefore = heading.before;
        paragraph.spaceAfter = heading.after;
        paragraph.keepWithNext = true;
        // A heading suppresses the space between two of itself, which is X9's
        // first spacing option and the reason two stacked headings do not
        // drift apart (`X9` p. 10).
        paragraph.suppressSpaceSameStyle = true;
        sheet.m_styles.append(paragraphStyle(QString::fromLatin1(heading.name),
                                             QStringLiteral("Normal"), character, paragraph,
                                             QStringLiteral("Body")));
    }
    {
        CharFormat character;
        character.size = 10.5;
        character.colour = Ink::Colour::rgb8(0x2b, 0x2b, 0x2b);
        ParaFormat paragraph;
        paragraph.spaceAfter = 6.0;
        paragraph.hyphenate = true;
        paragraph.orphanLines = 2;
        paragraph.widowLines = 2;
        sheet.m_styles.append(paragraphStyle(QStringLiteral("Body"), QStringLiteral("Normal"),
                                             character, paragraph, QStringLiteral("Body")));
    }
    {
        CharFormat character;
        character.size = 8.25;
        character.italic = true;
        character.colour = Ink::Colour::rgb8(0x5d, 0x6a, 0x71);
        ParaFormat paragraph;
        paragraph.spaceAfter = 4.0;
        sheet.m_styles.append(paragraphStyle(QStringLiteral("Caption"), QStringLiteral("Normal"),
                                             character, paragraph, QStringLiteral("Body")));
    }
    {
        ParaFormat paragraph;
        paragraph.list = ListFormat::bullets();
        paragraph.spaceAfter = 3.0;
        sheet.m_styles.append(paragraphStyle(QStringLiteral("Bulleted List"),
                                             QStringLiteral("Body"), {}, paragraph,
                                             QStringLiteral("Bulleted List")));
    }
    {
        ParaFormat paragraph;
        paragraph.list = ListFormat::numbers();
        paragraph.spaceAfter = 3.0;
        sheet.m_styles.append(paragraphStyle(QStringLiteral("Numbered List"),
                                             QStringLiteral("Body"), {}, paragraph,
                                             QStringLiteral("Numbered List")));
    }

    // JAN-1143: the three block types the text bar offers that the presets
    // above had no style for. Each says only how it differs from Body.
    {
        CharFormat character;
        character.family = QStringLiteral("Noto Sans Mono");
        character.size = 9.5;
        character.gposKerning = false;
        ParaFormat paragraph;
        paragraph.indentLeft = 12.0;
        paragraph.hyphenate = false;
        sheet.m_styles.append(paragraphStyle(QStringLiteral("Code"), QStringLiteral("Body"),
                                             character, paragraph, QStringLiteral("Code")));
    }
    {
        CharFormat character;
        character.family = QStringLiteral("Noto Sans");
        character.colour = Ink::Colour::rgb8(0x1d, 0x4f, 0x6e);
        ParaFormat paragraph;
        paragraph.indentLeft = 18.0;
        paragraph.indentRight = 18.0;
        paragraph.spaceBefore = 6.0;
        paragraph.spaceAfter = 6.0;
        sheet.m_styles.append(paragraphStyle(QStringLiteral("Callout"), QStringLiteral("Body"),
                                             character, paragraph, QStringLiteral("Body")));
    }
    {
        CharFormat character;
        character.italic = true;
        character.colour = Ink::Colour::rgb8(0x4a, 0x55, 0x5c);
        ParaFormat paragraph;
        paragraph.indentLeft = 24.0;
        paragraph.indentRight = 24.0;
        paragraph.spaceBefore = 4.0;
        paragraph.spaceAfter = 8.0;
        sheet.m_styles.append(paragraphStyle(QStringLiteral("Quote"), QStringLiteral("Body"),
                                             character, paragraph, QStringLiteral("Body")));
    }

    // The note area's own styles (§14.43). Named styles rather than six fields
    // on the footnote options, so that "the note area's font and size are
    // stylable" is the Text Styles palette doing its job: a publication that
    // wants its notes set in 7.5pt Minion says so by editing Footnote Text,
    // and every note in it follows.
    {
        CharFormat character;
        character.size = 8.5;
        ParaFormat paragraph;
        paragraph.spaceAfter = 0.0;
        paragraph.hyphenate = true;
        // A note is short and sits in a shallow strip: an orphan rule that
        // tries to keep two lines together has nothing to keep them in.
        paragraph.orphanLines = 1;
        paragraph.widowLines = 1;
        sheet.m_styles.append(paragraphStyle(QStringLiteral("Footnote Text"),
                                             QStringLiteral("Normal"), character, paragraph,
                                             QStringLiteral("Footnote Text")));
    }
    {
        CharFormat character;
        character.size = 9.0;
        ParaFormat paragraph;
        paragraph.spaceAfter = 3.0;
        paragraph.hyphenate = true;
        sheet.m_styles.append(paragraphStyle(QStringLiteral("Endnote Text"),
                                             QStringLiteral("Normal"), character, paragraph,
                                             QStringLiteral("Endnote Text")));
    }

    const auto characterStyle = [](const QString &name, const CharFormat &character) {
        Style style;
        style.name = name;
        style.kind = StyleKind::Character;
        style.character = character;
        style.builtIn = true;
        return style;
    };
    {
        CharFormat character;
        character.italic = true;
        sheet.m_styles.append(characterStyle(QStringLiteral("Emphasis"), character));
    }
    {
        CharFormat character;
        character.bold = true;
        sheet.m_styles.append(characterStyle(QStringLiteral("Strong"), character));
    }
    {
        CharFormat character;
        character.family = QStringLiteral("Noto Sans Mono");
        character.gposKerning = false;
        sheet.m_styles.append(characterStyle(QStringLiteral("Monospace"), character));
    }

    return sheet;
}

QStringList StyleSheet::names(StyleKind kind) const
{
    QStringList out;
    for (const Style &style : m_styles)
        if (style.kind == kind)
            out << style.name;
    return out;
}

bool StyleSheet::contains(const QString &name) const
{
    return indexOf(name) >= 0;
}

int StyleSheet::indexOf(const QString &name) const
{
    for (int i = 0; i < m_styles.size(); ++i)
        if (m_styles.at(i).name == name)
            return i;
    return -1;
}

const Style *StyleSheet::style(const QString &name) const
{
    const int index = indexOf(name);
    return index < 0 ? nullptr : &m_styles.at(index);
}

bool StyleSheet::wouldCycle(const QString &name, const QString &basedOn) const
{
    if (basedOn.isEmpty())
        return false;
    if (basedOn == name)
        return true;
    QSet<QString> seen{name};
    QString at = basedOn;
    while (!at.isEmpty()) {
        if (seen.contains(at))
            return true;
        seen.insert(at);
        const Style *parent = style(at);
        if (!parent)
            return false;
        at = parent->basedOn;
    }
    return false;
}

bool StyleSheet::setStyle(const Style &style)
{
    if (style.name.isEmpty())
        return false;
    if (wouldCycle(style.name, style.basedOn))
        return false;
    const int index = indexOf(style.name);
    if (index < 0) {
        m_styles.append(style);
    } else {
        // A built-in style stays built-in however it is edited, so that a
        // publication saved after restyling Body still cannot delete it.
        Style updated = style;
        updated.builtIn = updated.builtIn || m_styles.at(index).builtIn;
        m_styles[index] = updated;
    }
    return true;
}

bool StyleSheet::rename(const QString &from, const QString &to)
{
    const int index = indexOf(from);
    if (index < 0 || to.isEmpty() || contains(to))
        return false;
    m_styles[index].name = to;
    for (Style &style : m_styles) {
        if (style.basedOn == from)
            style.basedOn = to;
        if (style.nextStyle == from)
            style.nextStyle = to;
    }
    return true;
}

bool StyleSheet::remove(const QString &name)
{
    const int index = indexOf(name);
    if (index < 0 || m_styles.at(index).builtIn)
        return false;
    const QString parent = m_styles.at(index).basedOn;
    m_styles.remove(index);
    for (Style &style : m_styles) {
        if (style.basedOn == name)
            style.basedOn = parent;
        if (style.nextStyle == name)
            style.nextStyle.clear();
    }
    return true;
}

QVector<const Style *> StyleSheet::chain(const QString &name) const
{
    QVector<const Style *> out;
    QSet<QString> seen;
    QString at = name;
    while (!at.isEmpty() && !seen.contains(at)) {
        seen.insert(at);
        const Style *style = this->style(at);
        if (!style)
            break;
        out.prepend(style);
        at = style->basedOn;
    }
    return out;
}

QStringList StyleSheet::descendants(const QString &name) const
{
    QStringList out;
    for (const Style &style : m_styles) {
        if (style.name == name)
            continue;
        for (const Style *ancestor : chain(style.name)) {
            if (ancestor->name == name) {
                out << style.name;
                break;
            }
        }
    }
    return out;
}

ResolvedChar StyleSheet::resolveStyleChar(const QString &name) const
{
    ResolvedChar resolved = m_baseChar;
    for (const Style *style : chain(name))
        resolved.apply(style->character);
    return resolved;
}

ResolvedPara StyleSheet::resolveStylePara(const QString &name) const
{
    ResolvedPara resolved = m_basePara;
    for (const Style *style : chain(name))
        resolved.apply(style->paragraph);
    return resolved;
}

ResolvedPara StyleSheet::resolve(const Story &story, const Paragraph &paragraph) const
{
    const QString name = paragraph.style.isEmpty() ? story.baseStyle : paragraph.style;
    ResolvedPara resolved = resolveStylePara(name);
    resolved.apply(paragraph.format);
    return resolved;
}

ResolvedChar StyleSheet::resolve(const Story &story, const Paragraph &paragraph,
                                 const CharFormat &format) const
{
    const QString name = paragraph.style.isEmpty() ? story.baseStyle : paragraph.style;
    ResolvedChar resolved = resolveStyleChar(name);
    if (format.charStyle && !format.charStyle->isEmpty())
        for (const Style *style : chain(*format.charStyle))
            resolved.apply(style->character);
    resolved.apply(format);
    return resolved;
}

int StyleSheet::replaceColour(const Ink::Colour &from, const Ink::Colour &to)
{
    int changed = 0;
    const auto swap = [&from, &to, &changed](std::optional<Ink::Colour> &c) {
        if (c && *c == from) {
            c = to;
            ++changed;
        }
    };
    for (Style &style : m_styles) {
        swap(style.character.colour);
        swap(style.character.highlight);
        swap(style.character.outline);
    }
    // The base properties, which are where the publication's body colour
    // actually lives: a style that says nothing about colour inherits it from
    // here, so a replace that missed this would miss most of the text.
    if (m_baseChar.colour == from) {
        m_baseChar.colour = to;
        ++changed;
    }
    if (m_baseChar.highlight == from) {
        m_baseChar.highlight = to;
        ++changed;
    }
    return changed;
}

QJsonObject StyleSheet::toJson() const
{
    QJsonObject o;
    QJsonArray array;
    for (const Style &style : m_styles)
        array.append(style.toJson());
    o[QStringLiteral("styles")] = array;

    // The base properties are written as a format rather than as a resolved
    // value, so the file says "11pt Noto Serif" and not every field of
    // ResolvedChar — and a later version adding a property reads an old file
    // with that property at its own default.
    CharFormat base;
    base.family = m_baseChar.family;
    base.size = m_baseChar.size;
    base.colour = m_baseChar.colour;
    base.language = m_baseChar.language;
    base.gposKerning = m_baseChar.gposKerning;
    o[QStringLiteral("base")] = base.toJson();
    ParaFormat basePara;
    basePara.align = m_basePara.align;
    basePara.lineSpacingMode = m_basePara.lineSpacingMode;
    basePara.lineSpacing = m_basePara.lineSpacing;
    o[QStringLiteral("baseParagraph")] = basePara.toJson();
    return o;
}

StyleSheet StyleSheet::fromJson(const QJsonObject &o)
{
    StyleSheet sheet;
    const QJsonArray array = o.value(QStringLiteral("styles")).toArray();
    for (const QJsonValue &value : array)
        sheet.m_styles.append(Style::fromJson(value.toObject()));
    if (sheet.m_styles.isEmpty())
        sheet = withDefaults();
    sheet.m_baseChar.apply(CharFormat::fromJson(o.value(QStringLiteral("base")).toObject()));
    sheet.m_basePara.apply(
        ParaFormat::fromJson(o.value(QStringLiteral("baseParagraph")).toObject()));
    return sheet;
}

} // namespace Text
