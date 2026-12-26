#pragma once

#include "../colour/Pipeline.h"
#include "../text/FontCatalogue.h"
#include "../text/TextFormat.h"
#include "../text/TextStyles.h"

#include <QHash>
#include <QPointer>
#include <QSet>
#include <QWidget>

class CanvasView;
class TextEditor;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QSpinBox;
class QToolButton;
class QTreeWidget;

namespace Doc {
class Publication;
}

// The four Studio panels this phase owns: Character, Paragraph, Text Styles
// and Fonts (UI spec §11.3, parity E's "Text properties", "Paragraph
// properties", "Text styles" and "Fonts panel").
//
// Each is a view over the caret: it reads what TextEditor says the selection
// looks like and writes changes back through the same object, so the panel,
// the context toolbar and the Format menu are three faces of one set of
// operations rather than three implementations of them.
//
// A panel with no caret in any story is disabled rather than hidden. The
// window is the specified window from the first phase and a control that is
// not available says so (the same rule markUnimplemented() follows).

/** The base: holds the canvas, follows the caret, and keeps the panel's own
 *  signals from writing back while it is being refreshed. */
class TextPanel : public QWidget
{
    Q_OBJECT

public:
    explicit TextPanel(QWidget *parent = nullptr);

    void setCanvas(CanvasView *canvas);
    CanvasView *canvas() const { return m_canvas; }

public Q_SLOTS:
    /** Put the controls back in step with the caret. */
    virtual void refresh() = 0;

protected:
    Doc::Publication *publication() const;
    TextEditor *editor() const;
    /** The publication's palette, scheme and colour management, for drawing a
     *  swatch of what the text actually is. An empty context when there is no
     *  publication, which draws a named colour as the grey that says "no
     *  palette" rather than crashing. */
    Ink::Context inkContext() const;
    /** True while refresh() is running, so a control's valueChanged does not
     *  apply the value it was just given. */
    bool updating() const { return m_updating; }
    void setUpdating(bool updating) { m_updating = updating; }

    /** A labelled row, the shape every one of these panels is built out of. */
    QWidget *row(const QString &label, QWidget *control);
    /** A row of several small controls under one label. */
    QWidget *row(const QString &label, const QList<QWidget *> &controls);

    QPointer<CanvasView> m_canvas;

private:
    bool m_updating = false;
};

/** Character — group 2, 232px (UI spec §11.3). Every character property,
 *  because each is independently settable and each belongs in a text style. */
class CharacterPanel : public TextPanel
{
    Q_OBJECT

public:
    explicit CharacterPanel(QWidget *parent = nullptr);
    void refresh() override;

protected:
    /** The font list is filled in the first time the panel is looked at. The
     *  Studio is a tab bar: only one of its panels is visible at a time, and
     *  building a seven-hundred-row font list for the two that are not is
     *  work nobody asked for and a window that is slow to open. */
    void showEvent(QShowEvent *event) override;

private:
    void apply();
    /** The non-empty stories of the selected text objects — what the panel
     *  formats when there is no caret. */
    QStringList selectedStories() const;
    /** What the panel shows and compares against: the caret's formatting, or
     *  the first selected story's, or the publication's Normal. */
    Text::ResolvedChar shown() const;
    void fillFontList();
    /** Refill the OpenType tree with the features @a font offers, keeping the
     *  ticks @a on asks for. Called from `refresh()`, because which features
     *  are on offer is a question about the face under the caret and the face
     *  changes as the caret moves. */
    void fillFeatures(const QFont &font, const QStringList &on);
    bool m_fontsFilled = false;

    QComboBox *m_font = nullptr;
    QDoubleSpinBox *m_size = nullptr;
    QToolButton *m_bold = nullptr;
    QToolButton *m_italic = nullptr;
    QToolButton *m_underline = nullptr;
    QToolButton *m_strikethrough = nullptr;
    QToolButton *m_colour = nullptr;
    Ink::Colour m_colourValue;
    QToolButton *m_highlight = nullptr;
    /** The highlight the panel is showing. Unset is a value here and not an
     *  absence — `ResolvedChar::highlight` is a plain `Ink::Colour` whose unset
     *  state *means* no highlight — which is why this is not an
     *  `std::optional`: the panel always knows what it is showing, and "none"
     *  is one of the things it can show. */
    Ink::Colour m_highlightValue;
    QTreeWidget *m_features = nullptr;
    /** The feature tags the tree is showing as ticked. Held beside the tree
     *  because `apply()` sends the panel's whole state at once and has to
     *  compare against the run's, and reading check states back out of the
     *  tree would ask the widget a question the panel already knows. */
    QStringList m_featuresValue;
    /** The face the tree's rows were built for — family, weight and slant, the
     *  same three `Text::featuresOffered()` keys its cache on. `refresh()` runs
     *  on every keystroke and the rows can only change when this does. */
    QString m_featuresFace;
    QDoubleSpinBox *m_tracking = nullptr;
    QDoubleSpinBox *m_kerning = nullptr;
    QCheckBox *m_gpos = nullptr;
    QCheckBox *m_noBreak = nullptr;
    QComboBox *m_position = nullptr;
    QDoubleSpinBox *m_baselineShift = nullptr;
    QDoubleSpinBox *m_hScale = nullptr;
    QDoubleSpinBox *m_vScale = nullptr;
    QComboBox *m_case = nullptr;
    QComboBox *m_underlineStyle = nullptr;
    QComboBox *m_language = nullptr;
};

/** Paragraph — group 2, 232px. */
class ParagraphPanel : public TextPanel
{
    Q_OBJECT

public:
    explicit ParagraphPanel(QWidget *parent = nullptr);
    void refresh() override;

Q_SIGNALS:
    /** The Bullets and Numbering…, Tabs… and Baseline Grid… buttons, which open
     *  dialogs the window owns. */
    void bulletsRequested();
    void tabsRequested();
    void baselineGridRequested();

private:
    void apply();

    /** The alignment the Justification drop is showing — one of the four
     *  members of `Text::Align` that justify. What the Justify button writes,
     *  so that pressing it preserves a last-line treatment the drop is already
     *  displaying instead of flattening it (JAN-825). */
    Text::Align chosenJustification() const;

    QHash<QString, QToolButton *> m_align;
    QComboBox *m_justification = nullptr;
    QDoubleSpinBox *m_indentLeft = nullptr;
    QDoubleSpinBox *m_indentRight = nullptr;
    QDoubleSpinBox *m_indentFirst = nullptr;
    QDoubleSpinBox *m_spaceBefore = nullptr;
    QDoubleSpinBox *m_spaceAfter = nullptr;
    QComboBox *m_spacingMode = nullptr;
    QDoubleSpinBox *m_spacing = nullptr;
    QCheckBox *m_keepWithNext = nullptr;
    QCheckBox *m_keepTogether = nullptr;
    QSpinBox *m_widows = nullptr;
    QSpinBox *m_orphans = nullptr;
    QCheckBox *m_pageBreakBefore = nullptr;
    QCheckBox *m_hyphenate = nullptr;
    QDoubleSpinBox *m_hyphenZone = nullptr;
    QSpinBox *m_hyphenMaxConsecutive = nullptr;
    QCheckBox *m_lockToBaseline = nullptr;
    QCheckBox *m_suppressSameStyle = nullptr;
    QCheckBox *m_spaceAtFrameStart = nullptr;
    QCheckBox *m_combineSpacing = nullptr;
};

/** Text Styles — paragraph and character styles, the based-on chain, and
 *  update-from-selection. */
class TextStylesPanel : public TextPanel
{
    Q_OBJECT

public:
    explicit TextStylesPanel(QWidget *parent = nullptr);
    void refresh() override;

Q_SIGNALS:
    /** The Modify Style… and Text Style Palette… buttons, which open windows
     *  the window owns — the arrangement ParagraphPanel's three already use,
     *  and for the same reason: a panel that opened its own modal dialog would
     *  be a second way in beside the Format menu's. */
    void modifyStyleRequested(const QString &name);
    void paletteRequested();

private:
    void applySelected();
    void defineNew();
    void updateFromSelection();
    void removeSelected();
    QString selectedStyle() const;
    /** Put the buttons in step with the caret and the selected style, without
     *  rebuilding the list. Apply To calls this and `refresh()` does not,
     *  because rebuilding would re-select the style the caret is in and a
     *  person changing the scope has usually just chosen a different one. */
    void syncEnabled();
    /** Which of §11.3's four Filter values the list is showing. */
    QString filter() const;
    /** The kind of style the panel is working at, which is Apply To's answer
     *  and not Filter's: Filter may name no kind at all now. Both defines a
     *  paragraph style, that being the kind which carries both halves of the
     *  formatting. */
    Text::StyleKind workingKind() const;
    /** The style names used by a paragraph or a run anywhere in the
     *  publication — Filter ▸ In Use. */
    QSet<QString> stylesInUse() const;
    /** True when `Apply` can write @a style at the scope Apply To names: a
     *  character style cannot go in a paragraph's style slot, and a paragraph
     *  style cannot go in a run's. */
    bool applicable(const QString &style) const;
    /** What the Current Format readout says — "Strong over Body", and
     *  "+ local formatting" where the caret has overrides over the top. */
    QString currentFormat() const;

    QLabel *m_current = nullptr;
    QListWidget *m_list = nullptr;
    QLineEdit *m_name = nullptr;
    QToolButton *m_apply = nullptr;
    QComboBox *m_scope = nullptr;
    QToolButton *m_new = nullptr;
    QToolButton *m_update = nullptr;
    QToolButton *m_modify = nullptr;
    QToolButton *m_delete = nullptr;
    QToolButton *m_clear = nullptr;
    QToolButton *m_reapply = nullptr;
    QToolButton *m_palette = nullptr;
    QComboBox *m_kind = nullptr;
};

/** Fonts — the installed set, recently used, favourites, in-situ preview on
 *  hover, the specimen the rows are drawn with, swap-all-instances, and the
 *  report of what this publication names and this machine has not got. */
class FontsPanel : public TextPanel
{
    Q_OBJECT

public:
    explicit FontsPanel(QWidget *parent = nullptr);
    void refresh() override;

protected:
    /** Filled the first time the panel is looked at, for the same reason the
     *  Character panel's font list is. */
    void showEvent(QShowEvent *event) override;

Q_SIGNALS:
    /** Hovering a row previews that face in the text on the page, which is
     *  what "in-situ preview" means (`X9` p. 60). An empty family ends the
     *  preview. */
    void previewRequested(const QString &family);

private:
    void rebuild();
    void applySelected();
    void swapAllInstances();
    void showSubstitutions();
    QString selectedFamily() const;
    /** §11.3's Preview Text, or the family's own name where it is empty —
     *  what every row is drawn with, at `previewSize()` points. */
    QString specimen(const QString &family) const;
    int previewSize() const;
    /** The selected text in the story, which is what Preview Text defaults to,
     *  or an empty string when nothing is being edited. */
    QString selectionSpecimen() const;

    QLineEdit *m_filter = nullptr;
    QComboBox *m_scope = nullptr;
    QListWidget *m_list = nullptr;
    QLineEdit *m_previewText = nullptr;
    QComboBox *m_previewSize = nullptr;
    QToolButton *m_favourite = nullptr;
    QToolButton *m_apply = nullptr;
    QToolButton *m_swap = nullptr;
    QToolButton *m_substitutions = nullptr;
    Text::FontCatalogue m_catalogue;
    bool m_filled = false;
    /** True until the person types a specimen of their own, which is what
     *  stops §11.3's "defaults to the selection" overwriting what they typed
     *  on the next refresh. */
    bool m_specimenIsTheSelection = true;
};
