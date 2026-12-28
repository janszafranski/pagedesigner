#pragma once

#include "Story.h"
#include "TextFormat.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

// Text styles: paragraph styles, character styles, and the based-on chains
// between them (parity E, "Text styles: paragraph and character styles,
// based-on chains, update-from-selection").
//
// A **paragraph style** carries both paragraph and character properties — it
// is what "Heading 1" means: 20pt bold, centred, 12pt of space above. A
// **character style** carries character properties only, and is applied to a
// run inside a paragraph without disturbing the paragraph's own style. Both
// may be *based on* another style of the same kind, which is the only
// mechanism in the whole phase that lets changing the body face change every
// derived style with it.
//
// Resolution is a single ordered walk, and the order is the thing to get
// right:
//
//   1. the application defaults
//   2. the paragraph style's chain, base first — character *and* paragraph
//      properties, because a paragraph style sets both
//   3. the paragraph's own local paragraph formatting
//   4. the run's character style chain, base first
//   5. the run's own local character formatting
//
// Later wins. "Clear Formatting" empties 3, 4 and 5: the local formatting
// *and* the character style go, and only the paragraph style is left. That is
// the guide's own definition — "where Clear Formatting reverts the text to
// Normal style, Reapply styles reverts the text back to its current name
// style" (X5 p. 138), which UI-SPEC §14 writes down as "reverts to Normal".
// A character style is the one named style that sits *in* the run, so if
// Clear Formatting kept it, nothing would take it off except applying another.
// (JAN-975: this paragraph used to say "leaves the styles alone", and the code
// has never done that.)
namespace Text {

enum class StyleKind {
    Paragraph,
    Character,
};

QString styleKindToken(StyleKind kind);
StyleKind styleKindFromToken(const QString &token);

struct Style
{
    QString name;
    StyleKind kind = StyleKind::Paragraph;
    /** The style this one inherits from, by name. Empty is "nothing". */
    QString basedOn;
    /** The style the paragraph after this one takes — pressing Return at the
     *  end of a Heading gives you Body, not another Heading. Paragraph styles
     *  only. */
    QString nextStyle;
    CharFormat character;
    /** Empty for a character style, and ignored if set. */
    ParaFormat paragraph;
    /** A style the application ships. It can be edited, but it cannot be
     *  deleted, and `Normal` is the root of every chain. */
    bool builtIn = false;

    QJsonObject toJson() const;
    static Style fromJson(const QJsonObject &o);
};

class StyleSheet
{
public:
    StyleSheet();

    /** The styles the application ships: the six presets the Python
     *  PAGEdesigner's Format ▸ Text Styles menu offers (`TEXT_STYLE_PRESETS`,
     *  docs/CARRY-OVER.md §2), the two list styles the list toggles apply, and
     *  three character styles. `Normal` is the root. */
    static StyleSheet withDefaults();

    const QVector<Style> &styles() const { return m_styles; }
    QStringList names(StyleKind kind) const;
    bool contains(const QString &name) const;
    const Style *style(const QString &name) const;
    int indexOf(const QString &name) const;

    /** Add or replace @a style. Returns false when the name is empty or the
     *  based-on would make a cycle. */
    bool setStyle(const Style &style);
    /** Rename @a from to @a to, following every based-on and next-style
     *  reference. Returns false if @a to is taken or @a from is unknown. */
    bool rename(const QString &from, const QString &to);
    /** Delete @a name. A built-in style is kept. Styles based on it are
     *  re-based onto its own base, so the chain does not break. Returns false
     *  when nothing was removed. */
    bool remove(const QString &name);

    /** @a name's chain, base first and @a name last. Stops at a cycle rather
     *  than looping, so a file that somehow holds one still opens. */
    QVector<const Style *> chain(const QString &name) const;
    /** The style names that are based on @a name, directly or not. */
    QStringList descendants(const QString &name) const;

    /** Everything @a name resolves to on its own — what the Text Styles panel
     *  previews a style with. */
    ResolvedChar resolveStyleChar(const QString &name) const;
    ResolvedPara resolveStylePara(const QString &name) const;

    /** The paragraph properties of @a paragraph in @a story. */
    ResolvedPara resolve(const Story &story, const Paragraph &paragraph) const;
    /** The character properties of a run with @a format inside @a paragraph. */
    ResolvedChar resolve(const Story &story, const Paragraph &paragraph,
                         const CharFormat &format) const;

    /** The defaults every chain starts from — the publication's base text
     *  properties. Setting these is how "the body face is Minion" is said
     *  once rather than on every style. */
    ResolvedChar baseChar() const { return m_baseChar; }
    ResolvedPara basePara() const { return m_basePara; }
    void setBaseChar(const ResolvedChar &base) { m_baseChar = base; }
    void setBasePara(const ResolvedPara &base) { m_basePara = base; }

    /** Swap every use of @a from for @a to in the styles and in the base
     *  properties — Replace Colour's share of the text (`X9` p. 96). Returns
     *  how many uses changed. */
    int replaceColour(const Ink::Colour &from, const Ink::Colour &to);

    QJsonObject toJson() const;
    static StyleSheet fromJson(const QJsonObject &o);

private:
    bool wouldCycle(const QString &name, const QString &basedOn) const;

    QVector<Style> m_styles;
    ResolvedChar m_baseChar;
    ResolvedPara m_basePara;
};

} // namespace Text
