#include "TextPanels.h"

#include "../Hints.h"
#include "../IconLoader.h"
#include "../Tokens.h"
#include "../doc/Publication.h"
#include "../text/Hyphenator.h"
#include "../text/OpenType.h"
#include "../text/SpellChecker.h"
#include "CanvasView.h"
#include "ElidingLabel.h"
#include "PanelCensus.h"
#include "TextEditor.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QShowEvent>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFontMetrics>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QSpinBox>
#include <QStyleOptionButton>
#include <QStylePainter>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

int pad()
{
    return Tokens::px(QStringLiteral("space-4"), 8);   // the panel body inset — see ColourPanels
}

// §11.3's panel ids, for the per-control census (JAN-632).
const QLatin1String kCharacter("character");
const QLatin1String kParagraph("paragraph");
const QLatin1String kTextStyles("text-styles");
const QLatin1String kFonts("fonts");

/** @a label is §11.3's own label for the control. It used to be seated on the
 *  tooltip unchanged, so Bold, Italic, Underline and Strikethrough — four
 *  icon-only buttons whose glyphs are the only thing naming them — said their
 *  own name on hover and nothing else (JAN-726). */
QToolButton *toggle(QWidget *parent, const QString &icon, const QString &label,
                    const QString &run = {})
{
    auto *button = new QToolButton(parent);
    button->setCheckable(true);
    Hints::seat(button, label,
                run.isEmpty() ? Hints::tipFor(label) : Hints::tipForMember(run, label));
    button->setAutoRaise(true);
    const QIcon loaded = Icons::icon(icon);
    if (loaded.isNull())
        button->setText(label.left(1));
    else
        button->setIcon(loaded);
    button->setObjectName(QStringLiteral("text:%1").arg(icon));
    return button;
}

/** §11.4's check boxes carry prose on them — "Keep with the next paragraph" —
 *  which is better than a label and is still not a tooltip: every one of them
 *  showed nothing at all on hover. This seats the authored sentence and the
 *  specification label the suite reads them back by (JAN-726). */
void hinted(QWidget *box, const QString &label)
{
    Hints::seat(box, label, Hints::tipFor(label));
}

QDoubleSpinBox *spin(QWidget *parent, double from, double to, const QString &suffix,
                     int decimals = 2)
{
    auto *box = new QDoubleSpinBox(parent);
    box->setRange(from, to);
    box->setDecimals(decimals);
    box->setSuffix(suffix);
    box->setKeyboardTracking(false);
    return box;
}

/** A swatch of the colour, drawn into an icon — the `swatch` control type the
 *  specification names (§1.2). */
QIcon swatchIcon(const QColor &colour)
{
    QPixmap pixmap(16, 16);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setPen(QPen(QColor(0, 0, 0, 60), 1));
    p.setBrush(colour.isValid() ? colour : QColor(Qt::white));
    p.drawRect(0, 0, 15, 15);
    return QIcon(pixmap);
}

/** A swatch for a control whose value can be *none*, drawn as an empty box with
 *  a diagonal through it when it is.
 *
 *  Separate from `swatchIcon()` above rather than a flag on it, because the two
 *  answer different questions about the same invalid QColor. For `Text Colour`
 *  an unset colour is text whose colour nobody has said, and a white box is the
 *  honest drawing of that. For `Highlight` an unset colour is *the* common
 *  value and means no wash at all — so a white box would read as a white
 *  highlight, which is a different thing the control can also be set to. The
 *  diagonal is `ColourDialogs.cpp`'s own idiom for "no colour" and is borrowed
 *  rather than invented. */
QIcon noneSwatchIcon(const QColor &colour)
{
    if (colour.isValid())
        return swatchIcon(colour);
    QPixmap pixmap(16, 16);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setPen(QPen(QColor(0, 0, 0, 60), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(0, 0, 15, 15);
    p.setPen(QPen(QColor(200, 60, 60), 1.5));
    p.drawLine(1, 14, 14, 1);
    return QIcon(pixmap);
}

/** The size a row of @a text drawn in @a face takes, measured from @a base.
 *
 *  This exists to keep a list of *every installed family* out of Qt's text
 *  shaper, and it is worth a great deal more than it looks (JAN-364).
 *
 *  A row with a font of its own and no size hint is measured by
 *  `QCommonStylePrivate::viewItemSize`, which shapes the row's text in that
 *  font. Shaping a string the font cannot spell — and a symbol or icon or
 *  CJK-only face cannot spell its own Latin name — sends Qt to fontconfig for
 *  fallback families, which is an `FcFontSort` across every font installed on
 *  the machine. One row of that is cheap. Seven hundred rows of it, re-measured
 *  every time the whole application is restyled, is not: measured here on 711
 *  families, one `QApplication::setStyleSheet` took 20 seconds, and the third
 *  in a row took 50. That is what a wallpaper change cost, and it is why
 *  `tst_theme`'s `aWallpaperChangeRepaintsAnOpenWindow` could not finish.
 *
 *  A hint set up front avoids all of it, because `QStyledItemDelegate::sizeHint`
 *  returns `Qt::SizeHintRole` without shaping anything. The height is the
 *  face's own, so rows still differ the way the faces do; only the width is
 *  approximated from @a base, and width in a list decides a scrollbar. Both are
 *  pure `QFontMetrics` — ascent and descent off the primary engine, no shaping
 *  and so no fallback query. The row is still *drawn* in its own face, and the
 *  dozen rows on screen shape as they always did. */
QSize fontRowHint(const QFontMetrics &base, const QFont &face, const QString &text)
{
    return QSize(base.horizontalAdvance(text) + pad() * 2,
                 QFontMetrics(face).height() + 2);
}

/** Where a Fonts row keeps the family it stands for. §11.3's Preview Text is
 *  "what the rows render", so once a specimen is set the row's *label* is the
 *  specimen and the family is no longer readable off it — and five places used
 *  to read it off it. One role, read through `familyOf()`, is what keeps
 *  `selectedFamily()`, the hover preview, the tooltip, the favourite toggle
 *  and `refresh()`'s "show me where the caret's font is" all answering about
 *  the font rather than about the sample sentence. */
const int kFontFamilyRole = Qt::UserRole;

QString familyOf(const QListWidgetItem *item)
{
    return item ? item->data(kFontFamilyRole).toString() : QString();
}

/** §11.3's Preview Size: "12, 18, 24, 36 pt", in that order. */
const int kPreviewSizes[] = {12, 18, 24, 36};

/** A check box whose label wraps onto a second line instead of insisting on
 *  the whole sentence across one.
 *
 *  A Studio group is 272px wide (§11.1), which is 256px of viewport and 240px
 *  of row once the panel's inset is off. A `QCheckBox` will not fit inside
 *  that on request: `QCheckBox::minimumSizeHint()` *is* its `sizeHint()`, and
 *  that is its text measured on a single line, so the box's minimum is its
 *  whole sentence however little room the panel has. The options below are
 *  sentences — "Keep the space above at a frame or column start" is 298px of
 *  words — so the Paragraph page asked 314px of its 256px viewport, was laid
 *  out past it, and was clipped with a horizontal scroll bar underneath.
 *  That is the fault Jan reported as half-drawn chevrons in the Character
 *  panel next door (JAN-450, JAN-463).
 *
 *  Shortening the labels was the other way out and it is a wording decision,
 *  which this is not; this keeps every word. Qt has no wrapping check box
 *  because `CE_CheckBoxLabel` is drawn without `Qt::TextWordWrap`, so the
 *  label is painted here and everything else — background, indicator, focus
 *  ring, and the rect the label goes in — is still the style's, which is what
 *  keeps `app.qss`'s `QCheckBox` rule and `ModernStyle`'s indicator. Where the
 *  text does fit on one line this is a `QCheckBox` in every respect. */
class WrappingCheckBox : public QCheckBox
{
public:
    explicit WrappingCheckBox(const QString &text, QWidget *parent = nullptr)
        : QCheckBox(text, parent)
    {
        QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Minimum);
        policy.setHeightForWidth(true);
        setSizePolicy(policy);
    }

    QSize minimumSizeHint() const override
    {
        // The narrowest this can honestly be is its longest single word: below
        // that there is nowhere left for a wrap to go and the word is clipped
        // again, which is the thing being fixed.
        const int narrowest = inset() + longestWord();
        return QSize(narrowest, heightForWidth(narrowest));
    }

    int heightForWidth(int width) const override
    {
        const int oneLine = QCheckBox::sizeHint().height();
        const QRect wrapped = fontMetrics().boundingRect(
            QRect(0, 0, qMax(1, width - inset()), 0), Qt::TextWordWrap, text());
        // Whatever the one-line hint holds above and below the text — the
        // indicator is often the taller of the two — is held for every line.
        return qMax(oneLine, wrapped.height() + oneLine - fontMetrics().height());
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QStylePainter painter(this);
        QStyleOptionButton option;
        initStyleOption(&option);

        // Everything but the words. `CE_CheckBoxLabel` draws nothing for an
        // empty string, so this is the whole control minus its label, placed
        // by the style rather than by arithmetic here.
        QStyleOptionButton chrome = option;
        chrome.text.clear();
        painter.drawControl(QStyle::CE_CheckBox, chrome);

        // And the words, in the rect the style set aside for them. These are
        // `QCommonStyle`'s own flags for a check box label with the wrap added.
        int alignment = QStyle::visualAlignment(option.direction,
                                                Qt::AlignLeft | Qt::AlignVCenter);
        if (!style()->styleHint(QStyle::SH_UnderlineShortcut, &option, this))
            alignment |= Qt::TextHideMnemonic;
        painter.drawItemText(style()->subElementRect(QStyle::SE_CheckBoxContents, &option, this),
                             alignment | Qt::TextShowMnemonic | Qt::TextWordWrap, option.palette,
                             isEnabled(), option.text, QPalette::WindowText);
    }

private:
    /** The part of the one-line hint that is not the words: the indicator, the
     *  label spacing, and whatever the style adds around them. Taken out of
     *  the hint rather than read off `PM_IndicatorWidth` and
     *  `PM_CheckBoxLabelSpacing`, so a style or a sheet that pads differently
     *  is accounted for without being asked about. */
    int inset() const { return QCheckBox::sizeHint().width() - labelWidth(text()); }

    int labelWidth(const QString &words) const
    {
        return style()->itemTextRect(fontMetrics(), QRect(), Qt::TextShowMnemonic, false, words)
            .width();
    }

    int longestWord() const
    {
        int widest = 0;
        const QStringList words = text().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (const QString &word : words)
            widest = qMax(widest, labelWidth(word));
        return widest;
    }
};

} // namespace

// ----------------------------------------------------------------- TextPanel ---

TextPanel::TextPanel(QWidget *parent)
    : QWidget(parent)
{
}

void TextPanel::setCanvas(CanvasView *canvas)
{
    if (m_canvas) {
        disconnect(m_canvas, nullptr, this, nullptr);
        if (m_canvas->publication())
            disconnect(m_canvas->publication(), nullptr, this, nullptr);
    }
    m_canvas = canvas;
    if (m_canvas) {
        connect(m_canvas, &CanvasView::textEditingChanged, this, &TextPanel::refresh);
        connect(m_canvas, &CanvasView::selectionChanged, this, &TextPanel::refresh);
        if (Doc::Publication *doc = m_canvas->publication()) {
            connect(doc, &Doc::Publication::storiesChanged, this, &TextPanel::refresh);
            connect(doc, &Doc::Publication::changed, this, &TextPanel::refresh);
        }
    }
    refresh();
}

Ink::Context TextPanel::inkContext() const
{
    const Doc::Publication *p = publication();
    return p ? p->inkContext() : Ink::Context();
}

Doc::Publication *TextPanel::publication() const
{
    return m_canvas ? m_canvas->publication() : nullptr;
}

TextEditor *TextPanel::editor() const
{
    return m_canvas ? m_canvas->textEditor() : nullptr;
}

QWidget *TextPanel::row(const QString &label, QWidget *control)
{
    return row(label, QList<QWidget *>{control});
}

QWidget *TextPanel::row(const QString &label, const QList<QWidget *> &controls)
{
    auto *holder = new QWidget(this);
    auto *layout = new QHBoxLayout(holder);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(Tokens::px(QStringLiteral("space-2"), 4));
    if (!label.isEmpty()) {
        // One width for every row, so the controls line up down the panel
        // rather than each starting wherever its own label ended. The column
        // is kept — it is what the alignment is — but a plain QLabel capped
        // below its text clips it and says nothing, which made "Widow/orphan"
        // into "Widow/orpha" (JAN-464). ElidingLabel ends it in an ellipsis
        // and carries the whole label as its tooltip.
        auto *text = new ElidingLabel(label, holder);
        text->setMinimumWidth(76);
        text->setMaximumWidth(76);
        layout->addWidget(text);
    }
    for (QWidget *control : controls) {
        // A Studio panel has §11.1's 272px and no more, and a row that insists
        // on every control's *preferred* width cannot hold a label and two spin
        // boxes inside it. QAbstractSpinBox ships `QSizePolicy::Minimum`, which
        // means "my size hint is my minimum" — so the Scale row demanded 242 of
        // the 240px a row actually has, the page answered with a horizontal
        // scroll bar, and every field in the Character panel was drawn 2px past
        // the viewport and lost the right half of its chevron. That is the
        // clipping Jan sees, and it is a layout fault rather than a paint one.
        //
        // Preferred keeps the same width wherever there is room and lets the
        // row fall back to the controls' real minimums where there is not
        // (JAN-450).
        QSizePolicy policy = control->sizePolicy();
        if (policy.horizontalPolicy() == QSizePolicy::Minimum) {
            policy.setHorizontalPolicy(QSizePolicy::Preferred);
            control->setSizePolicy(policy);
        }
        layout->addWidget(control, controls.size() == 1 ? 1 : 0);
    }
    if (controls.size() != 1)
        layout->addStretch(1);
    return holder;
}

// ------------------------------------------------------------ CharacterPanel ---

CharacterPanel::CharacterPanel(QWidget *parent)
    : TextPanel(parent)
{
    setObjectName(QStringLiteral("panel:character"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(pad(), pad(), pad(), pad());
    layout->setSpacing(Tokens::px(QStringLiteral("space-2"), 4));

    m_font = new QComboBox(this);
    m_font->setEditable(true);
    // An editable QComboBox sizes its own *minimum* to the longest item it
    // holds, and this one holds every family on the machine — so with the Noto
    // set installed the fontbox demanded more width than the Studio dock has,
    // and the panel answered with a horizontal scroll bar and a chevron clipped
    // off its right edge. --field-w-font is the width DESIGN-TOKENS §5.2 gives
    // a fontbox; the row still stretches it past that whenever there is room,
    // it just may not ask for more (JAN-450).
    m_font->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_font->setMinimumContentsLength(1);
    m_font->setMinimumWidth(Tokens::px(QStringLiteral("field-w-font"), 160));
    layout->addWidget(row(QStringLiteral("Font"), m_font));

    m_size = spin(this, 1, 1638, QStringLiteral(" pt"), 2);
    layout->addWidget(row(QStringLiteral("Size"), m_size));

    m_bold = toggle(this, QStringLiteral("text-bold"), QStringLiteral("Bold"));
    m_italic = toggle(this, QStringLiteral("text-italic"), QStringLiteral("Italic"));
    m_underline = toggle(this, QStringLiteral("text-underline"), QStringLiteral("Underline"));
    m_strikethrough =
        toggle(this, QStringLiteral("text-strikethrough"), QStringLiteral("Strikethrough"));
    layout->addWidget(row(QStringLiteral("Style"),
                          {m_bold, m_italic, m_underline, m_strikethrough}));

    m_colour = new QToolButton(this);
    m_colour->setAutoRaise(true);
    m_colour->setToolTip(Hints::tipFor(QStringLiteral("Text Colour")));
    layout->addWidget(row(QStringLiteral("Colour"), m_colour));

    // §11.3's second swatch, and the one `CharFormat::highlight`'s own comment
    // has been naming since before it existed (JAN-824). Everything behind it
    // was already built — painted by `Render.cpp`, counted among the
    // publication's inks by `Colours.cpp`, round-tripped by `TextFormat.cpp`,
    // carried through a text style — so this control is the whole of the
    // repair.
    //
    // It opens a menu where `Text Colour` is a plain button, which is the one
    // place the two swatches have to differ. A highlight's commonest value is
    // *none*, and `QColorDialog` has no none: every colour it can return is a
    // highlight, so a dialog alone can set one and never take one away. The
    // menu carries that second verb. The whole button opens it (JAN-976: the
    // split button's arrow was too small to hit), and Colour… is first.
    m_highlight = new QToolButton(this);
    m_highlight->setAutoRaise(true);
    m_highlight->setPopupMode(QToolButton::InstantPopup);
    m_highlight->setToolTip(Hints::tipFor(QStringLiteral("Highlight")));
    // Named and hinted as the Fill control's menu is — `Fill ▸ No Fill` is the
    // same two verbs over the same kind of value, and a second convention
    // beside it would be a second thing to look up.
    auto *highlightMenu = new QMenu(m_highlight);
    // A hint on an action is only half of a hint: `QMenu` drops tool tips
    // unless the menu is told to show them, so without this the two below are
    // seated and invisible. `everyMenuOffTheMenuBarSaysWhatItDoesAndQtWillShowIt`
    // caught exactly that here.
    Hints::showOnHover(highlightMenu);
    QAction *highlightColour = highlightMenu->addAction(QStringLiteral("Colour…"));
    highlightColour->setToolTip(
        Hints::forMenuItem(QStringLiteral("Highlight"), QStringLiteral("Colour…")));
    QAction *highlightNone = highlightMenu->addAction(QStringLiteral("No Highlight"));
    highlightNone->setToolTip(
        Hints::forMenuItem(QStringLiteral("Highlight"), QStringLiteral("No Highlight")));
    m_highlight->setMenu(highlightMenu);
    layout->addWidget(row(QStringLiteral("Highlight"), m_highlight));

    m_underlineStyle = new QComboBox(this);
    m_underlineStyle->addItem(QStringLiteral("None"), int(Text::UnderlineStyle::None));
    m_underlineStyle->addItem(QStringLiteral("Single"), int(Text::UnderlineStyle::Single));
    m_underlineStyle->addItem(QStringLiteral("Double"), int(Text::UnderlineStyle::Double));
    m_underlineStyle->addItem(QStringLiteral("Thick"), int(Text::UnderlineStyle::Thick));
    m_underlineStyle->addItem(QStringLiteral("Dotted"), int(Text::UnderlineStyle::Dotted));
    m_underlineStyle->addItem(QStringLiteral("Dashed"), int(Text::UnderlineStyle::Dashed));
    m_underlineStyle->addItem(QStringLiteral("Wavy"), int(Text::UnderlineStyle::Wavy));
    layout->addWidget(row(QStringLiteral("Underline"), m_underlineStyle));

    m_tracking = spin(this, -500, 500, QStringLiteral(" /1000 em"), 0);
    layout->addWidget(row(QStringLiteral("Tracking"), m_tracking));

    m_kerning = spin(this, -200, 200, QStringLiteral(" /1000 em"), 0);
    layout->addWidget(row(QStringLiteral("Kerning"), m_kerning));

    // X9's GPOS kerning (`X9` p. 10): use the font's own OpenType pair table.
    // Qt's shaper does it when QFont::kerning is on, so this is a real switch
    // and not a label.
    //
    // Not one of §11.3's sixteen, and so not lent one of their labels. The
    // specification's Kerning is a spin box and nothing else, and naming this
    // `Kerning ▸ …` would assert that the specification counts the switch
    // inside that control — claiming a control this panel does not have, which
    // is the false-positive direction JAN-632 called worse than no census. It
    // keeps its own name, as `TextStylesPanel`'s name field does.
    m_gpos = new QCheckBox(QStringLiteral("Use the font's kerning pairs"), this);
    m_gpos->setObjectName(QStringLiteral("character:gpos"));
    layout->addWidget(m_gpos);

    m_position = new QComboBox(this);
    m_position->addItem(QStringLiteral("Normal"), int(Text::Position::Normal));
    m_position->addItem(QStringLiteral("Superscript"), int(Text::Position::Superscript));
    m_position->addItem(QStringLiteral("Subscript"), int(Text::Position::Subscript));
    layout->addWidget(row(QStringLiteral("Position"), m_position));

    m_baselineShift = spin(this, -300, 300, QStringLiteral(" pt"), 2);
    layout->addWidget(row(QStringLiteral("Baseline"), m_baselineShift));

    // One row, but two of §11.3's controls — Horizontal Scale and Vertical
    // Scale are specified apart and are wired apart, so each is claimed by the
    // field that is it. The row label is the shared word and names neither.
    m_hScale = spin(this, 10, 1000, QStringLiteral(" %"), 1);
    m_vScale = spin(this, 10, 1000, QStringLiteral(" %"), 1);
    layout->addWidget(row(QStringLiteral("Scale"), {m_hScale, m_vScale}));

    m_case = new QComboBox(this);
    m_case->addItem(QStringLiteral("As typed"), int(Text::TextCase::AsTyped));
    m_case->addItem(QStringLiteral("Sentence case"), int(Text::TextCase::Sentence));
    m_case->addItem(QStringLiteral("lower case"), int(Text::TextCase::Lower));
    m_case->addItem(QStringLiteral("UPPER CASE"), int(Text::TextCase::Upper));
    m_case->addItem(QStringLiteral("Title Case"), int(Text::TextCase::Title));
    m_case->addItem(QStringLiteral("tOGGLE cASE"), int(Text::TextCase::Toggle));
    m_case->addItem(QStringLiteral("Small caps"), int(Text::TextCase::SmallCaps));
    layout->addWidget(row(QStringLiteral("Case"), m_case));

    // Per run, which is what makes X9's cross-language spelling and
    // hyphenation possible at all.
    m_language = new QComboBox(this);
    m_language->setEditable(true);
    QStringList languages = Text::Hyphenator::available().keys();
    languages += Text::SpellChecker::availableLanguages();
    languages << QStringLiteral("en_GB") << QStringLiteral("en_US");
    languages.removeDuplicates();
    languages.sort();
    m_language->addItems(languages);
    layout->addWidget(row(QStringLiteral("Language"), m_language));

    // §11.3's No Break, over `CharFormat::noBreak` — a property of the run
    // that `TextLayout` refuses to break inside, and not U+00A0 typed into the
    // story, for the reason Paragraph's Page Break Before is a property and not
    // U+001D: it travels in a text style and survives the text around it being
    // edited (JAN-972).
    m_noBreak = new WrappingCheckBox(QStringLiteral("Keep this text together on one line"), this);
    hinted(m_noBreak, QStringLiteral("No Break"));
    layout->addWidget(m_noBreak);

    // §11.3's `tree`, over the same two calls Format ▸ OpenType Features has
    // always used: `Text::featuresOffered()` for the rows and
    // `Text::toggleFeature()` for the tick (JAN-824). No enumeration work and
    // no new model — `CharFormat::features` is applied to the QFont by
    // `Text::applyFeatures()` and round-trips already, so the features a run
    // asks for have always been honoured by the shaper with nothing in the
    // Studio able to ask.
    //
    // Rows and not a flat list because the specification types it `tree`, and
    // because what is on offer is a property of the *face*: the tree is refilled
    // from `refresh()` as the caret moves between runs, so it is always the
    // current font's features and never the last font's.
    m_features = new QTreeWidget(this);
    m_features->setToolTip(Hints::tipFor(QStringLiteral("OpenType Features")));
    m_features->setHeaderHidden(true);
    m_features->setRootIsDecorated(false);
    m_features->setUniformRowHeights(true);
    m_features->setSelectionMode(QAbstractItemView::NoSelection);
    // A Studio panel is §11.1's 272px and the panel already scrolls; a tree
    // that sizes itself to its contents would push every control below it off
    // the page on a face that offers a dozen features. Six rows and then its
    // own scroll bar.
    m_features->setMaximumHeight(6 * m_features->fontMetrics().height() + 2 * pad());
    layout->addWidget(row(QStringLiteral("OpenType"), m_features));

    layout->addStretch(1);

    const auto onChange = [this] {
        if (!updating())
            apply();
    };
    PanelCensus::wire(m_font, kCharacter, QStringLiteral("Font"),
                      &QComboBox::currentTextChanged, this, onChange);
    PanelCensus::wire(m_size, kCharacter, QStringLiteral("Size"),
                      &QDoubleSpinBox::valueChanged, this, onChange);
    PanelCensus::wire(m_tracking, kCharacter, QStringLiteral("Tracking"),
                      &QDoubleSpinBox::valueChanged, this, onChange);
    PanelCensus::wire(m_kerning, kCharacter, QStringLiteral("Kerning"),
                      &QDoubleSpinBox::valueChanged, this, onChange);
    PanelCensus::wire(m_baselineShift, kCharacter, QStringLiteral("Baseline Shift"),
                      &QDoubleSpinBox::valueChanged, this, onChange);
    PanelCensus::wire(m_hScale, kCharacter, QStringLiteral("Horizontal Scale"),
                      &QDoubleSpinBox::valueChanged, this, onChange);
    PanelCensus::wire(m_vScale, kCharacter, QStringLiteral("Vertical Scale"),
                      &QDoubleSpinBox::valueChanged, this, onChange);
    // §11.3 types Style as one `radio` and the panel builds four independent
    // toggles, so each is a part and all four must be wired before the control
    // is claimed — an Underline nobody connected cannot ride in on the three
    // beside it.
    const QString style = QStringLiteral("Style");
    const QStringList styleParts = {QStringLiteral("Bold"), QStringLiteral("Italic"),
                                    QStringLiteral("Underline"),
                                    QStringLiteral("Strikethrough")};
    const QList<QToolButton *> styleButtons = {m_bold, m_italic, m_underline, m_strikethrough};
    for (int i = 0; i < styleButtons.size(); ++i) {
        PanelCensus::wire(styleButtons.at(i), kCharacter,
                          PanelCensus::part(style, styleParts.at(i)), &QToolButton::toggled, this,
                          onChange);
    }
    connect(m_gpos, &QCheckBox::toggled, this, onChange);
    PanelCensus::wire(m_noBreak, kCharacter, QStringLiteral("No Break"), &QCheckBox::toggled,
                      this, onChange);
    PanelCensus::wire(m_position, kCharacter, QStringLiteral("Position"),
                      &QComboBox::currentIndexChanged, this, onChange);
    PanelCensus::wire(m_case, kCharacter, QStringLiteral("Case"),
                      &QComboBox::currentIndexChanged, this, onChange);
    PanelCensus::wire(m_underlineStyle, kCharacter, QStringLiteral("Underline Style"),
                      &QComboBox::currentIndexChanged, this, onChange);
    // Editable, so it answers to both — a language picked from the list and one
    // typed into it. Two connections, one control: the name and the claim settle
    // on the same values again.
    PanelCensus::wire(m_language, kCharacter, QStringLiteral("Language"),
                      &QComboBox::currentIndexChanged, this, onChange);
    PanelCensus::wire(m_language, kCharacter, QStringLiteral("Language"),
                      &QComboBox::currentTextChanged, this, onChange);
    PanelCensus::wire(m_colour, kCharacter, QStringLiteral("Text Colour"),
                      &QToolButton::clicked, this, [this] {
        const QColor chosen = QColorDialog::getColor(
            m_colourValue.isSet() ? Ink::display(m_colourValue, inkContext())
                                  : QColor(Qt::black),
            this,
            QStringLiteral("Text Colour"));
        if (!chosen.isValid())
            return;
        m_colourValue = Ink::Colour::fromQColor(chosen);
        m_colour->setIcon(swatchIcon(chosen));
        apply();
    });

    // One connection for both items, through the button's own `triggered`, so
    // the census claims the control by what a person can actually do with it.
    const auto pickHighlight = [this] {
        const QColor chosen = QColorDialog::getColor(
            m_highlightValue.isSet() ? Ink::display(m_highlightValue, inkContext())
                                     : QColor(Qt::yellow),
            this,
            QStringLiteral("Highlight"));
        if (!chosen.isValid())
            return;
        m_highlightValue = Ink::Colour::fromQColor(chosen);
        m_highlight->setIcon(noneSwatchIcon(chosen));
        apply();
    };
    const auto clearHighlight = [this] {
        // An unset Ink::Colour, which `ResolvedChar::highlight` reads as no
        // highlight. `apply()` sends it as a *set* `CharFormat::highlight`
        // holding an unset colour — "this run has no highlight" — which is a
        // different statement from `std::nullopt`'s "say nothing about the
        // highlight", and is the only one of the two that can take an inherited
        // highlight off a run.
        m_highlightValue = Ink::Colour();
        m_highlight->setIcon(noneSwatchIcon(QColor()));
        apply();
    };
    PanelCensus::wire(m_highlight, kCharacter, QStringLiteral("Highlight"),
                      &QToolButton::triggered, this,
                      [=](QAction *a) {
                          if (a == highlightColour)
                              pickHighlight();
                          else if (a == highlightNone)
                              clearHighlight();
                      });

    // One connection for the whole tree. The census claims the control, and
    // `itemChanged` is the only signal a check box in a tree has — Qt reports
    // the tick as a change to the item rather than as a signal of its own.
    PanelCensus::wire(m_features, kCharacter, QStringLiteral("OpenType Features"),
                      &QTreeWidget::itemChanged, this,
                      [this](QTreeWidgetItem *item, int column) {
        if (updating() || !item || column != 0)
            return;
        const QString tag = item->data(0, Qt::UserRole).toString();
        if (tag.isEmpty())
            return;
        m_featuresValue = Text::toggleFeature(m_featuresValue, tag,
                                              item->checkState(0) == Qt::Checked);
        apply();
    });

    refresh();
}

void CharacterPanel::fillFontList()
{
    if (m_fontsFilled)
        return;
    m_fontsFilled = true;
    const QString was = m_font->currentText();
    const QSignalBlocker block(m_font);
    m_font->addItems(Text::FontCatalogue::installed());
    // Each row drawn in its own face — the `fontbox` control type, which is
    // one of the two this application has that Qt does not (§1.2).
    const QFontMetrics base(m_font->font());
    for (int i = 0; i < m_font->count(); ++i) {
        const QString family = m_font->itemText(i);
        QFont face(family);
        face.setPointSize(10);
        m_font->setItemData(i, face, Qt::FontRole);
        m_font->setItemData(i, fontRowHint(base, face, family), Qt::SizeHintRole);
    }
    m_font->setCurrentText(was);
}

void CharacterPanel::fillFeatures(const QFont &font, const QStringList &on)
{
    // `refresh()` is connected to `Publication::changed`, so this runs on every
    // keystroke — and which features are on offer cannot change between two
    // keystrokes, because it is a question about the face. So the rows are
    // rebuilt only when the face changes and otherwise only re-ticked. Without
    // this the panel would clear and refill a tree under the reader's cursor
    // once per character typed, which is both wasted work and a visible flicker.
    //
    // Keyed on exactly what `Text::featuresOffered()` keys its own cache on —
    // family, weight and slant, and deliberately not size — so the two can
    // never disagree about whether this is the same question.
    const QString face = QStringLiteral("%1/%2/%3")
                                 .arg(font.family())
                                 .arg(font.weight())
                                 .arg(font.italic() ? 1 : 0);
    if (face == m_featuresFace && m_features->topLevelItemCount() > 0) {
        for (int i = 0; i < m_features->topLevelItemCount(); ++i) {
            QTreeWidgetItem *item = m_features->topLevelItem(i);
            const QString tag = item->data(0, Qt::UserRole).toString();
            if (tag.isEmpty())
                continue;
            item->setCheckState(0, on.contains(tag) ? Qt::Checked : Qt::Unchecked);
        }
        return;
    }
    m_featuresFace = face;
    m_features->clear();

    // Never absent, and never present and silently doing nothing — the rule
    // Format ▸ OpenType Features follows, for the same two reasons it has to.
    // A disabled row saying why is the honest answer; an empty tree is not,
    // because an empty tree is indistinguishable from one that failed to fill.
    // One column for these, so the note reads as a sentence across the panel
    // rather than as a feature with an empty preview beside it.
    const auto note = [this](const QString &text, const QString &tip) {
        m_features->setColumnCount(1);
        auto *item = new QTreeWidgetItem(m_features, {text});
        item->setFlags(Qt::NoItemFlags);
        item->setToolTip(0, tip);
    };

    if (!Text::featuresAvailable()) {
        note(QStringLiteral("Not in this build"),
             QStringLiteral("Applying a feature is Qt 6.7's QFont::setFeature, and this "
                            "build has an older Qt"));
        return;
    }

    const QStringList offered = Text::featuresOffered(font);
    if (offered.isEmpty()) {
        // §9.12's control 27: "empty and disabled when the font offers none".
        // Which font, because the answer is about the font and not about the
        // application.
        note(QStringLiteral("%1 offers none").arg(font.family()),
             QStringLiteral("Another face may; the list is read out of the font itself "
                            "and not out of the application"));
        return;
    }

    // The name, and the sample drawn in the face that offers it with the
    // feature on — the "each previewed" half of §11.3's cell, which a menu
    // action could not show and a tree row can.
    m_features->setColumnCount(2);
    for (const Text::OpenTypeFeature &feature : Text::openTypeFeatures()) {
        if (!offered.contains(feature.tag))
            continue;
        auto *item = new QTreeWidgetItem(m_features, {feature.name});
        item->setData(0, Qt::UserRole, feature.tag);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        item->setCheckState(0, on.contains(feature.tag) ? Qt::Checked : Qt::Unchecked);
        // The hover preview §9.12 asks for, said the way the menu says it.
        item->setToolTip(0, QStringLiteral("Set the selected text with %1, as in %2")
                                 .arg(feature.name.toLower(), feature.sample));
        QFont shown = font;
        shown.setPointSize(m_features->font().pointSize());
        // This feature over the face's *defaults*, and not over whatever the
        // run currently asks for. "What does this feature do" is a question
        // about the feature and the face, so the answer must not change when a
        // different row is ticked — which is also what lets the rebuild above
        // be skipped on a re-tick.
        Text::applyFeatures(&shown,
                            Text::toggleFeature(Text::defaultFeatures(), feature.tag, true));
        item->setText(1, feature.sample);
        item->setFont(1, shown);
    }
    m_features->resizeColumnToContents(0);
}

void CharacterPanel::showEvent(QShowEvent *event)
{
    fillFontList();
    TextPanel::showEvent(event);
    refresh();
}

QStringList CharacterPanel::selectedStories() const
{
    Doc::Publication *doc = publication();
    if (!doc || !m_canvas)
        return {};
    QStringList out;
    for (const QString &id : doc->storiesOfTextObjects(m_canvas->selection())) {
        const Text::Story *story = doc->story(id);
        if (story && !story->isEmpty())
            out << id;
    }
    return out;
}

Text::ResolvedChar CharacterPanel::shown() const
{
    if (TextEditor *text = editor(); text && text->isActive())
        return text->resolvedCharFormat();
    Doc::Publication *doc = publication();
    if (!doc)
        return {};
    const QStringList stories = selectedStories();
    if (!stories.isEmpty())
        return doc->storyCharFormat(stories.first());
    return doc->textStyles().resolveStyleChar(QStringLiteral("Normal"));
}

void CharacterPanel::refresh()
{
    TextEditor *text = editor();
    // Live with a caret, and live with a text object selected and no caret,
    // when it formats the whole story — the same reading of §9.9 the context
    // bar has had since JAN-644. Greyed out over a selected "6" was the last
    // place a person looked for its colour (JAN-1027).
    const bool live = (text && text->isActive()) || !selectedStories().isEmpty();
    setEnabled(live);

    // With nothing to format the panel is disabled but still shows something
    // true: the publication's own base formatting. A disabled control reading
    // "1.00 pt" because that is its minimum looks like a bug, and a panel that
    // looks broken is one nobody trusts when it is working.
    setUpdating(true);
    const Text::ResolvedChar resolved = shown();
    if (m_fontsFilled)
        m_font->setCurrentText(resolved.family);
    else if (m_font->count() == 0)
        m_font->setEditText(resolved.family);
    m_size->setValue(resolved.size);
    m_bold->setChecked(resolved.bold);
    m_italic->setChecked(resolved.italic);
    m_underline->setChecked(resolved.underline);
    m_strikethrough->setChecked(resolved.strikethrough);
    m_colourValue = resolved.colour;
    m_colour->setIcon(swatchIcon(Ink::display(resolved.colour, inkContext())));
    m_highlightValue = resolved.highlight;
    m_highlight->setIcon(noneSwatchIcon(resolved.highlight.isSet()
                                                ? Ink::display(resolved.highlight, inkContext())
                                                : QColor()));
    m_tracking->setValue(resolved.tracking);
    m_kerning->setValue(resolved.kerning);
    m_gpos->setChecked(resolved.gposKerning);
    m_position->setCurrentIndex(m_position->findData(int(resolved.position)));
    m_baselineShift->setValue(resolved.baselineShift);
    m_hScale->setValue(resolved.horizontalScale);
    m_vScale->setValue(resolved.verticalScale);
    m_case->setCurrentIndex(m_case->findData(int(resolved.textCase)));
    m_underlineStyle->setCurrentIndex(m_underlineStyle->findData(int(resolved.underlineStyle)));
    m_language->setCurrentText(resolved.language);
    m_noBreak->setChecked(resolved.noBreak);
    // Inside `setUpdating`, and that is load-bearing rather than tidy: every
    // `setCheckState` in `fillFeatures()` emits `itemChanged`, so without it
    // the panel would read its own repopulation as a person ticking every row
    // and write the result back to the story.
    m_featuresValue = resolved.features;
    fillFeatures(resolved.font(), m_featuresValue);
    setUpdating(false);
}

void CharacterPanel::apply()
{
    TextEditor *text = editor();
    const bool caret = text && text->isActive();
    const QStringList stories = caret ? QStringList() : selectedStories();
    if (!caret && stories.isEmpty())
        return;

    // Everything the panel shows, as one format. Only what differs from the
    // resolved value is sent, so touching the size does not also stamp the
    // inherited face onto the run as a local override.
    const Text::ResolvedChar before = shown();
    Text::CharFormat format;
    if (m_font->currentText() != before.family && !m_font->currentText().isEmpty())
        format.family = m_font->currentText();
    if (!qFuzzyCompare(m_size->value(), before.size))
        format.size = m_size->value();
    if (m_bold->isChecked() != before.bold)
        format.bold = m_bold->isChecked();
    if (m_italic->isChecked() != before.italic)
        format.italic = m_italic->isChecked();
    if (m_underline->isChecked() != before.underline)
        format.underline = m_underline->isChecked();
    if (m_strikethrough->isChecked() != before.strikethrough)
        format.strikethrough = m_strikethrough->isChecked();
    if (m_colourValue.isSet() && m_colourValue != before.colour)
        format.colour = m_colourValue;
    // No `isSet()` guard, unlike the colour above, and that is the whole
    // difference between the two swatches: an unset highlight is a value this
    // control can be *set to*, so sending it is how a run gets its highlight
    // taken off. The guard on `colour` is there because `Text Colour` has no
    // such value — an unset one there would be the panel having nothing to say,
    // not the person asking for colourless text.
    if (m_highlightValue != before.highlight)
        format.highlight = m_highlightValue;
    if (!qFuzzyCompare(m_tracking->value() + 1.0, before.tracking + 1.0))
        format.tracking = m_tracking->value();
    if (!qFuzzyCompare(m_kerning->value() + 1.0, before.kerning + 1.0))
        format.kerning = m_kerning->value();
    if (m_gpos->isChecked() != before.gposKerning)
        format.gposKerning = m_gpos->isChecked();
    const auto position = Text::Position(m_position->currentData().toInt());
    if (position != before.position)
        format.position = position;
    if (!qFuzzyCompare(m_baselineShift->value() + 1.0, before.baselineShift + 1.0))
        format.baselineShift = m_baselineShift->value();
    if (!qFuzzyCompare(m_hScale->value(), before.horizontalScale))
        format.horizontalScale = m_hScale->value();
    if (!qFuzzyCompare(m_vScale->value(), before.verticalScale))
        format.verticalScale = m_vScale->value();
    const auto textCase = Text::TextCase(m_case->currentData().toInt());
    if (textCase != before.textCase)
        format.textCase = textCase;
    const auto underline = Text::UnderlineStyle(m_underlineStyle->currentData().toInt());
    if (underline != before.underlineStyle)
        format.underlineStyle = underline;
    if (m_language->currentText() != before.language && !m_language->currentText().isEmpty())
        format.language = m_language->currentText();
    if (m_noBreak->isChecked() != before.noBreak)
        format.noBreak = m_noBreak->isChecked();
    if (m_featuresValue != before.features)
        format.features = m_featuresValue;

    if (caret) {
        text->applyCharFormat(format, QStringLiteral("Character Formatting"));
        return;
    }
    // No caret: the whole of every selected object's story, as one undo entry.
    Doc::UndoStack *undo = m_canvas->undoStack();
    if (format.isEmpty() || !undo)
        return;
    undo->begin();
    if (publication()->applyCharFormatToStories(stories, format) == 0) {
        undo->abandon();
        return;
    }
    undo->commit(QStringLiteral("Character Formatting"));
    undo->breakMerge();
}

// ------------------------------------------------------------ ParagraphPanel ---

ParagraphPanel::ParagraphPanel(QWidget *parent)
    : TextPanel(parent)
{
    setObjectName(QStringLiteral("panel:paragraph"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(pad(), pad(), pad(), pad());
    layout->setSpacing(Tokens::px(QStringLiteral("space-2"), 4));

    struct Align { const char *name; const char *icon; Text::Align value; };
    static const Align aligns[] = {
        {"Left", "text-left", Text::Align::Left},
        {"Centre", "text-centre", Text::Align::Centre},
        {"Right", "text-right", Text::Align::Right},
        {"Justify", "text-justify", Text::Align::Justify},
    };
    QList<QWidget *> alignButtons;
    for (const Align &one : aligns) {
        QToolButton *button = toggle(this, QLatin1String(one.icon), QLatin1String(one.name),
                                     QStringLiteral("Align"));
        m_align.insert(QString::fromLatin1(one.name), button);
        alignButtons << button;
        const Text::Align value = one.value;
        // §11.3's one Alignment `radio`, built as four exclusive buttons, so
        // each is a part under that label and all four must be wired for the
        // control to be claimed. The hint run stays "Align" — that is §11.4's
        // wording for the hover sentences and not the specification's control
        // label, and the two are allowed to differ.
        PanelCensus::wire(button, kParagraph,
                          PanelCensus::part(QStringLiteral("Alignment"),
                                            QString::fromLatin1(one.name)),
                          &QToolButton::clicked, this, [this, value] {
            if (updating())
                return;
            Text::ParaFormat format;
            // Justify is four alignments behind one button, and which of them
            // this click means is the Justification drop's answer — not a flat
            // `Align::Justify`. Writing the flat value is what silently threw
            // away a force-justified paragraph's last line the first time
            // anybody visited this panel and pressed the button it already
            // showed as checked (JAN-825).
            format.align = value == Text::Align::Justify ? chosenJustification() : value;
            if (TextEditor *text = editor())
                text->applyParaFormat(format, QStringLiteral("Alignment"));
        });
    }
    layout->addWidget(row(QStringLiteral("Align"), alignButtons));

    // §11.3's Justification: what becomes of the last line of a justified
    // paragraph. Its four values are the four justified members of `Align`, so
    // the drop and the Justify button above write the one field between them
    // rather than two that could disagree.
    m_justification = new QComboBox(this);
    m_justification->addItem(QStringLiteral("Last Line Left"), int(Text::Align::Justify));
    m_justification->addItem(QStringLiteral("Last Line Centre"),
                             int(Text::Align::JustifyLastCentre));
    m_justification->addItem(QStringLiteral("Last Line Right"),
                             int(Text::Align::JustifyLastRight));
    m_justification->addItem(QStringLiteral("Last Line Justified"), int(Text::Align::JustifyAll));
    // The same device as the Line Spacing Mode box below, and for the same
    // reason: a QComboBox insists on the width of its longest item, and "Last
    // Line Justified" is wider than §11.1's 272px Studio has to give (JAN-450).
    m_justification->setMinimumContentsLength(4);
    hinted(m_justification, QStringLiteral("Justification"));
    layout->addWidget(row(QStringLiteral("Justification"), m_justification));

    m_indentLeft = spin(this, -999, 999, QStringLiteral(" pt"));
    m_indentRight = spin(this, -999, 999, QStringLiteral(" pt"));
    m_indentFirst = spin(this, -999, 999, QStringLiteral(" pt"));
    layout->addWidget(row(QStringLiteral("Indent"), {m_indentLeft, m_indentRight}));
    layout->addWidget(row(QStringLiteral("First line"), m_indentFirst));

    m_spaceBefore = spin(this, 0, 999, QStringLiteral(" pt"));
    m_spaceAfter = spin(this, 0, 999, QStringLiteral(" pt"));
    layout->addWidget(row(QStringLiteral("Space"), {m_spaceBefore, m_spaceAfter}));

    m_spacingMode = new QComboBox(this);
    m_spacingMode->addItem(QStringLiteral("Multiple"), int(Text::LineSpacing::Multiple));
    m_spacingMode->addItem(QStringLiteral("Exactly"), int(Text::LineSpacing::Exact));
    m_spacingMode->addItem(QStringLiteral("At least"), int(Text::LineSpacing::AtLeast));
    m_spacingMode->addItem(QStringLiteral("Proportional"), int(Text::LineSpacing::Proportional));
    // A QComboBox's *minimum* width is its longest item, and "Proportional" is
    // 100px of it — so this row, which is the only one in the panel with a
    // label and a drop-down and a spin box in §11.1's 240px, insisted on 249px
    // and was the next thing to clip the page once the check boxes above
    // stopped doing it (JAN-463). The same device as the fontbox in the
    // Character panel: the box still prefers its longest item and gets it
    // wherever there is room, it just may not insist on it. The floor is four
    // characters' worth rather than the fontbox's one, because this box has
    // four short modes to tell apart and no second place to read them.
    m_spacingMode->setMinimumContentsLength(4);
    m_spacing = spin(this, 0.1, 999, QString(), 2);
    layout->addWidget(row(QStringLiteral("Line spacing"), {m_spacingMode, m_spacing}));

    m_keepWithNext = new WrappingCheckBox(QStringLiteral("Keep with the next paragraph"), this);
    hinted(m_keepWithNext, QStringLiteral("Keep With Next"));
    m_keepTogether = new WrappingCheckBox(QStringLiteral("Keep the lines together"), this);
    hinted(m_keepTogether, QStringLiteral("Keep Lines Together"));
    layout->addWidget(m_keepWithNext);
    layout->addWidget(m_keepTogether);

    m_widows = new QSpinBox(this);
    m_widows->setRange(1, 10);
    m_orphans = new QSpinBox(this);
    m_orphans->setRange(1, 10);
    layout->addWidget(row(QStringLiteral("Widow/orphan"), {m_widows, m_orphans}));

    // §11.3's Page Break Before, which the application had no field for at all.
    // What it had was the page break *character* the Insert menu writes into
    // the story, and that is a different thing: it sits between two paragraphs
    // and moves when the text around it is edited, and it cannot travel in a
    // text style. So the box drives `ParaFormat::pageBreakBefore`, a paragraph
    // property honoured by `TextLayout` and round-tripped by the file format,
    // and deliberately not the character — a panel control that writes into the
    // story is the shape JAN-632's census was built to find (JAN-969).
    m_pageBreakBefore =
        new WrappingCheckBox(QStringLiteral("Start this paragraph on a new page"), this);
    hinted(m_pageBreakBefore, QStringLiteral("Page Break Before"));
    layout->addWidget(m_pageBreakBefore);

    m_hyphenate = new WrappingCheckBox(QStringLiteral("Hyphenate this paragraph"), this);
    hinted(m_hyphenate, QStringLiteral("Hyphenate"));
    layout->addWidget(m_hyphenate);

    // §11.3's Hyphenation Zone, and the one control of this panel's five that
    // had nothing behind it anywhere: `ParaFormat` carried four hyphenation
    // numbers and not one of them was a zone, so this spin box arrives with the
    // field and with the break decision in `TextLayout` that reads it, rather
    // than being the whole of the repair the way the four before it were
    // (JAN-970).
    //
    // Points, carrying the same ` pt` as the indents and the space boxes above,
    // because it is a distance from the right margin and the panel has no other
    // unit for a distance. §11.3 names no range for it at all, so this is
    // 0…999 — the same as Space Before and Space After, the other two one-sided
    // distances here — and the Hyphenation dialog offers the identical range
    // over the identical field, so neither surface can clamp the other's value.
    m_hyphenZone = spin(this, 0, 999, QStringLiteral(" pt"));
    // 0 is not "no hyphens": it is the absence of a zone, so every break the
    // dictionary offers is allowed, which is what the layout did before the
    // field existed. Said on the widget rather than left for a person to infer
    // from a bare "0.00 pt" that reads like the opposite.
    m_hyphenZone->setSpecialValueText(QStringLiteral("any break"));
    hinted(m_hyphenZone, QStringLiteral("Hyphenation Zone"));
    // "Hyphen zone" and not §11.3's "Hyphenation Zone", for the reason the box
    // below carries "Max hyphens": `row()` caps every label at 76px and the
    // specification's wording elides there. The specification label travels on
    // the widget through `hinted()` and `wire()`, which is where the suite
    // reads it back from.
    layout->addWidget(row(QStringLiteral("Hyphen zone"), {m_hyphenZone}));

    // The setting already worked end to end — `ResolvedPara::hyphenMaxConsecutive`
    // is honoured by `TextLayout` and editable in the Hyphenation dialog as
    // "Hyphens in a row, at most". Only the panel spin box §11.3 asks for was
    // absent (JAN-825).
    //
    // 0…10 and not §11.3's "0 … 9": the dialog has always offered 10, so a
    // paragraph on this machine can already hold it. A panel box capped at 9
    // would silently clamp such a paragraph down the moment it was shown —
    // which is the same shape of quiet downgrade as the Justification bug this
    // card was opened for. The built range wins over the specification's, and
    // the wording matches the dialog's so the two surfaces cannot disagree.
    m_hyphenMaxConsecutive = new QSpinBox(this);
    m_hyphenMaxConsecutive->setRange(0, 10);
    m_hyphenMaxConsecutive->setSpecialValueText(QStringLiteral("no limit"));
    hinted(m_hyphenMaxConsecutive, QStringLiteral("Max Consecutive Hyphens"));
    // "Max hyphens" rather than the dialog's "Hyphens in a row, at most" or
    // §11.3's own "Max Consecutive Hyphens": `row()` caps every label at 76px,
    // and either of those elides to nothing useful there. The specification
    // label travels on the widget through `hinted()` and `wire()`, which is
    // where the suite reads it back from — the same way the Alignment run shows
    // "Align" and Widow and Orphan Control shows "Widow/orphan".
    layout->addWidget(row(QStringLiteral("Max hyphens"), {m_hyphenMaxConsecutive}));

    m_lockToBaseline = new WrappingCheckBox(QStringLiteral("Lock to the baseline grid"), this);
    hinted(m_lockToBaseline, QStringLiteral("Lock to Baseline"));
    layout->addWidget(m_lockToBaseline);

    // §11.3 puts this button here, directly under the check box that locks to
    // the grid, and the dialog it opens is §14.18 — which exists, works, and
    // was reachable only from the Format menu (JAN-825). The button is the
    // whole of the repair: it emits, and the window calls the same
    // `TextDialogs::baselineGrid` the menu item already calls.
    auto *baselineGrid = new QToolButton(this);
    baselineGrid->setText(QStringLiteral("Baseline Grid…"));
    hinted(baselineGrid, QStringLiteral("Baseline Grid"));
    layout->addWidget(baselineGrid);

    // X9's three spacing options (`X9` p. 10), which are paragraph properties
    // and therefore belong in a text style — which is why they are here
    // rather than being a preference.
    m_suppressSameStyle =
        new WrappingCheckBox(QStringLiteral("No space between paragraphs of this style"), this);
    m_spaceAtFrameStart = new WrappingCheckBox(
        QStringLiteral("Keep the space above at a frame or column start"), this);
    m_combineSpacing =
        new WrappingCheckBox(QStringLiteral("Add the space above to the space below"), this);
    hinted(m_suppressSameStyle, QStringLiteral("Suppress Space Between Same Style"));
    hinted(m_spaceAtFrameStart, QStringLiteral("Keep Space Before at Frame Start"));
    hinted(m_combineSpacing, QStringLiteral("Combine Space After and Before"));
    for (QCheckBox *box : {m_suppressSameStyle, m_spaceAtFrameStart, m_combineSpacing})
        layout->addWidget(box);

    // Not one of §11.3's twenty-two either: the specification puts Bullets and
    // Numbering on the Format menu and gives the Paragraph panel no button for
    // it. The panel offering one as well is not a fault — it keeps its own name
    // rather than a label the specification did not put here.
    auto *bullets = new QToolButton(this);
    bullets->setText(QStringLiteral("Bullets and Numbering…"));
    bullets->setObjectName(QStringLiteral("paragraph:bullets"));
    connect(bullets, &QToolButton::clicked, this, &ParagraphPanel::bulletsRequested);
    layout->addWidget(bullets);

    auto *tabs = new QToolButton(this);
    tabs->setText(QStringLiteral("Tabs…"));
    layout->addWidget(tabs);

    layout->addStretch(1);

    const auto onChange = [this] {
        if (!updating())
            apply();
    };
    // Every control wired by its specification label, which is also its claim.
    // The loops this replaced connected by *type* — every QDoubleSpinBox, every
    // QCheckBox — which is a connection that names no control and so could
    // claim none; it would equally have connected a later box of that type that
    // was never meant to apply.
    const struct { QDoubleSpinBox *box; const char *label; } doubles[] = {
        {m_indentLeft, "Left Indent"},
        {m_indentRight, "Right Indent"},
        {m_indentFirst, "First Line Indent"},
        {m_spaceBefore, "Space Before"},
        {m_spaceAfter, "Space After"},
        {m_spacing, "Line Spacing"},
    };
    for (const auto &one : doubles) {
        PanelCensus::wire(one.box, kParagraph, QLatin1String(one.label),
                          &QDoubleSpinBox::valueChanged, this, onChange);
    }
    // §11.3 types Widow and Orphan Control as one `check` and the panel builds
    // two counts, which is the better control and still one specified control:
    // both parts, both wired.
    const QString widowOrphan = QStringLiteral("Widow and Orphan Control");
    PanelCensus::wire(m_widows, kParagraph,
                      PanelCensus::part(widowOrphan, QStringLiteral("Widows")),
                      &QSpinBox::valueChanged, this, onChange);
    PanelCensus::wire(m_orphans, kParagraph,
                      PanelCensus::part(widowOrphan, QStringLiteral("Orphans")),
                      &QSpinBox::valueChanged, this, onChange);
    const struct { QCheckBox *box; const char *label; } checks[] = {
        {m_keepWithNext, "Keep With Next"},
        {m_keepTogether, "Keep Lines Together"},
        {m_pageBreakBefore, "Page Break Before"},
        {m_hyphenate, "Hyphenate"},
        {m_lockToBaseline, "Lock to Baseline"},
        {m_suppressSameStyle, "Suppress Space Between Same Style"},
        {m_spaceAtFrameStart, "Keep Space Before at Frame Start"},
        {m_combineSpacing, "Combine Space After and Before"},
    };
    for (const auto &one : checks) {
        PanelCensus::wire(one.box, kParagraph, QLatin1String(one.label), &QCheckBox::toggled, this,
                          onChange);
    }
    PanelCensus::wire(m_spacingMode, kParagraph, QStringLiteral("Line Spacing Mode"),
                      &QComboBox::currentIndexChanged, this, onChange);
    // The drop writes `align` and nothing else, so it does not go through
    // `apply()` — which compares every *other* field against the paragraph and
    // would have no alignment to compare.
    PanelCensus::wire(m_justification, kParagraph, QStringLiteral("Justification"),
                      &QComboBox::currentIndexChanged, this, [this] {
        if (updating())
            return;
        Text::ParaFormat format;
        format.align = chosenJustification();
        if (TextEditor *text = editor())
            text->applyParaFormat(format, QStringLiteral("Justification"));
    });
    PanelCensus::wire(m_hyphenZone, kParagraph, QStringLiteral("Hyphenation Zone"),
                      &QDoubleSpinBox::valueChanged, this, onChange);
    PanelCensus::wire(m_hyphenMaxConsecutive, kParagraph,
                      QStringLiteral("Max Consecutive Hyphens"), &QSpinBox::valueChanged, this,
                      onChange);
    PanelCensus::wire(tabs, kParagraph, QStringLiteral("Tabs"), &QToolButton::clicked, this,
                      &ParagraphPanel::tabsRequested);
    PanelCensus::wire(baselineGrid, kParagraph, QStringLiteral("Baseline Grid"),
                      &QToolButton::clicked, this, &ParagraphPanel::baselineGridRequested);

    refresh();
}

void ParagraphPanel::refresh()
{
    TextEditor *text = editor();
    const bool live = text && text->isActive();
    setEnabled(live);

    setUpdating(true);
    const Text::ResolvedPara para = live
        ? text->resolvedParaFormat()
        : (publication() ? publication()->textStyles().resolveStylePara(QStringLiteral("Normal"))
                         : Text::ResolvedPara());
    // All four justified alignments show the Justify button checked, which is
    // true of all four — and the drop below says *which*, so nothing is hidden
    // behind the shared button any more. It showing them identically while
    // nothing else distinguished them is what made the next click on it a
    // silent downgrade (JAN-825).
    const QHash<Text::Align, QString> names = {{Text::Align::Left, QStringLiteral("Left")},
                                               {Text::Align::Centre, QStringLiteral("Centre")},
                                               {Text::Align::Right, QStringLiteral("Right")},
                                               {Text::Align::Justify, QStringLiteral("Justify")},
                                               {Text::Align::JustifyLastCentre,
                                                QStringLiteral("Justify")},
                                               {Text::Align::JustifyLastRight,
                                                QStringLiteral("Justify")},
                                               {Text::Align::JustifyAll,
                                                QStringLiteral("Justify")}};
    const QString active = names.value(para.align);
    for (auto it = m_align.cbegin(); it != m_align.cend(); ++it)
        it.value()->setChecked(it.key() == active);

    // Only a justified paragraph has a last line to treat. For one that is not
    // justified the drop keeps Last Line Left — the value the Justify button
    // will write — rather than a stale treatment from the previous paragraph.
    const bool justified = Text::isJustified(para.align);
    m_justification->setCurrentIndex(
        m_justification->findData(int(justified ? para.align : Text::Align::Justify)));
    m_justification->setEnabled(live && justified);

    m_indentLeft->setValue(para.indentLeft);
    m_indentRight->setValue(para.indentRight);
    m_indentFirst->setValue(para.indentFirst);
    m_spaceBefore->setValue(para.spaceBefore);
    m_spaceAfter->setValue(para.spaceAfter);
    m_spacingMode->setCurrentIndex(m_spacingMode->findData(int(para.lineSpacingMode)));
    m_spacing->setValue(para.lineSpacing);
    m_keepWithNext->setChecked(para.keepWithNext);
    m_keepTogether->setChecked(para.keepTogether);
    m_widows->setValue(para.widowLines);
    m_orphans->setValue(para.orphanLines);
    m_pageBreakBefore->setChecked(para.pageBreakBefore);
    m_hyphenate->setChecked(para.hyphenate);
    m_hyphenZone->setValue(para.hyphenZone);
    m_hyphenMaxConsecutive->setValue(para.hyphenMaxConsecutive);
    m_lockToBaseline->setChecked(para.lockToBaseline);
    m_suppressSameStyle->setChecked(para.suppressSpaceSameStyle);
    m_spaceAtFrameStart->setChecked(para.spaceBeforeAtFrameStart);
    m_combineSpacing->setChecked(para.combineSpacing);
    setUpdating(false);
}

Text::Align ParagraphPanel::chosenJustification() const
{
    const QVariant chosen = m_justification->currentData();
    return chosen.isValid() ? Text::Align(chosen.toInt()) : Text::Align::Justify;
}

void ParagraphPanel::apply()
{
    TextEditor *text = editor();
    if (!text || !text->isActive())
        return;
    const Text::ResolvedPara before = text->resolvedParaFormat();
    Text::ParaFormat format;
    if (!qFuzzyCompare(m_indentLeft->value() + 1.0, before.indentLeft + 1.0))
        format.indentLeft = m_indentLeft->value();
    if (!qFuzzyCompare(m_indentRight->value() + 1.0, before.indentRight + 1.0))
        format.indentRight = m_indentRight->value();
    if (!qFuzzyCompare(m_indentFirst->value() + 1.0, before.indentFirst + 1.0))
        format.indentFirst = m_indentFirst->value();
    if (!qFuzzyCompare(m_spaceBefore->value() + 1.0, before.spaceBefore + 1.0))
        format.spaceBefore = m_spaceBefore->value();
    if (!qFuzzyCompare(m_spaceAfter->value() + 1.0, before.spaceAfter + 1.0))
        format.spaceAfter = m_spaceAfter->value();
    const auto mode = Text::LineSpacing(m_spacingMode->currentData().toInt());
    if (mode != before.lineSpacingMode)
        format.lineSpacingMode = mode;
    if (!qFuzzyCompare(m_spacing->value(), before.lineSpacing))
        format.lineSpacing = m_spacing->value();
    if (m_keepWithNext->isChecked() != before.keepWithNext)
        format.keepWithNext = m_keepWithNext->isChecked();
    if (m_keepTogether->isChecked() != before.keepTogether)
        format.keepTogether = m_keepTogether->isChecked();
    if (m_widows->value() != before.widowLines)
        format.widowLines = m_widows->value();
    if (m_orphans->value() != before.orphanLines)
        format.orphanLines = m_orphans->value();
    if (m_pageBreakBefore->isChecked() != before.pageBreakBefore)
        format.pageBreakBefore = m_pageBreakBefore->isChecked();
    if (m_hyphenate->isChecked() != before.hyphenate)
        format.hyphenate = m_hyphenate->isChecked();
    if (!qFuzzyCompare(m_hyphenZone->value() + 1.0, before.hyphenZone + 1.0))
        format.hyphenZone = m_hyphenZone->value();
    if (m_hyphenMaxConsecutive->value() != before.hyphenMaxConsecutive)
        format.hyphenMaxConsecutive = m_hyphenMaxConsecutive->value();
    if (m_lockToBaseline->isChecked() != before.lockToBaseline)
        format.lockToBaseline = m_lockToBaseline->isChecked();
    if (m_suppressSameStyle->isChecked() != before.suppressSpaceSameStyle)
        format.suppressSpaceSameStyle = m_suppressSameStyle->isChecked();
    if (m_spaceAtFrameStart->isChecked() != before.spaceBeforeAtFrameStart)
        format.spaceBeforeAtFrameStart = m_spaceAtFrameStart->isChecked();
    if (m_combineSpacing->isChecked() != before.combineSpacing)
        format.combineSpacing = m_combineSpacing->isChecked();

    text->applyParaFormat(format, QStringLiteral("Paragraph Formatting"));
}

// ----------------------------------------------------------- TextStylesPanel ---

TextStylesPanel::TextStylesPanel(QWidget *parent)
    : TextPanel(parent)
{
    setObjectName(QStringLiteral("panel:text-styles"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(pad(), pad(), pad(), pad());
    layout->setSpacing(Tokens::px(QStringLiteral("space-2"), 4));

    // §11.3's Current Format: the readout saying what the caret is actually
    // in, which is the control that makes the other eleven safe to use —
    // before it, the panel never said what it was about to change (JAN-823).
    m_current = new ElidingLabel(QString(), this);
    layout->addWidget(m_current);

    // §11.3's Filter: which styles the list is showing. Four values and not
    // two, because the scope `Apply` acts at is Apply To's below and no longer
    // this drop's — a list filter that also decided what Apply wrote could not
    // offer All at all.
    m_kind = new QComboBox(this);
    m_kind->addItem(QStringLiteral("All styles"), QStringLiteral("all"));
    m_kind->addItem(QStringLiteral("Paragraph styles"), QStringLiteral("paragraph"));
    m_kind->addItem(QStringLiteral("Character styles"), QStringLiteral("character"));
    m_kind->addItem(QStringLiteral("Styles in use"), QStringLiteral("in-use"));
    m_kind->setCurrentIndex(m_kind->findData(QStringLiteral("paragraph")));
    layout->addWidget(m_kind);

    m_list = new QListWidget(this);
    layout->addWidget(m_list, 1);

    // Not one of §11.3's twelve: the specification defines a style from the
    // selection and never names a field to type the name into. It keeps its
    // own name rather than borrowing a specification label it is not, which
    // would have claimed a control this panel does not have.
    m_name = new QLineEdit(this);
    m_name->setPlaceholderText(QStringLiteral("New style name…"));
    m_name->setObjectName(QStringLiteral("styles:name"));
    layout->addWidget(m_name);

    // §11.3's Apply To: the scope `Apply` writes at. The list holds both kinds
    // once Filter is All, so which of the caret's two style slots a click
    // fills has to be a choice rather than a by-product of the filter.
    m_scope = new QComboBox(this);
    m_scope->addItem(QStringLiteral("Apply to both"), QStringLiteral("both"));
    m_scope->addItem(QStringLiteral("Apply to the paragraph"), QStringLiteral("paragraph"));
    m_scope->addItem(QStringLiteral("Apply to the characters"), QStringLiteral("character"));

    m_apply = new QToolButton(this);
    m_apply->setText(QStringLiteral("Apply"));
    m_new = new QToolButton(this);
    m_new->setText(QStringLiteral("New from selection"));
    m_update = new QToolButton(this);
    m_update->setText(QStringLiteral("Update from selection"));
    m_modify = new QToolButton(this);
    m_modify->setText(QStringLiteral("Modify style…"));
    m_delete = new QToolButton(this);
    m_delete->setText(QStringLiteral("Delete"));
    m_clear = new QToolButton(this);
    m_clear->setText(QStringLiteral("Clear formatting"));
    m_reapply = new QToolButton(this);
    m_reapply->setText(QStringLiteral("Reapply style"));
    m_palette = new QToolButton(this);
    m_palette->setText(QStringLiteral("Text style palette…"));
    // One control per row, the shape this panel has always had. Two to a row
    // would halve the column to 120px, and a QToolButton's minimum size hint
    // is its own text — "Update from selection" would set a floor past §11.1's
    // 272px Studio and clip the page, which is JAN-450 again.
    layout->addWidget(m_apply);
    layout->addWidget(m_scope);
    for (QToolButton *button :
         {m_new, m_update, m_modify, m_delete, m_clear, m_reapply, m_palette})
        layout->addWidget(button);

    // §11.3 types Current Format a `label`, and a label is written by the
    // panel rather than signalling to it, so there is no connection to make.
    PanelCensus::claimShows(m_current, kTextStyles, QStringLiteral("Current Format"),
                            QStringLiteral("shown by refresh() from currentFormat()"));
    PanelCensus::wire(m_kind, kTextStyles, QStringLiteral("Filter"),
                      &QComboBox::currentIndexChanged, this, &TextStylesPanel::refresh);
    PanelCensus::wire(m_list, kTextStyles, QStringLiteral("Styles"),
                      &QListWidget::itemDoubleClicked, this, [this] { applySelected(); });
    // The second of the list's two connections, and the one that keeps Apply,
    // Modify and Delete honest: their enablement is a property of the selected
    // style, and before this it was only recomputed when the *document*
    // changed — so selecting a built-in style left Delete sensitive.
    PanelCensus::wire(m_list, kTextStyles, QStringLiteral("Styles"),
                      &QListWidget::currentRowChanged, this, &TextStylesPanel::syncEnabled);
    PanelCensus::wire(m_apply, kTextStyles, QStringLiteral("Apply"), &QToolButton::clicked, this,
                      &TextStylesPanel::applySelected);
    PanelCensus::wire(m_scope, kTextStyles, QStringLiteral("Apply To"),
                      &QComboBox::currentIndexChanged, this, &TextStylesPanel::syncEnabled);
    PanelCensus::wire(m_new, kTextStyles, QStringLiteral("New Style"), &QToolButton::clicked,
                      this, &TextStylesPanel::defineNew);
    PanelCensus::wire(m_update, kTextStyles, QStringLiteral("Update from Selection"),
                      &QToolButton::clicked, this, &TextStylesPanel::updateFromSelection);
    PanelCensus::wire(m_modify, kTextStyles, QStringLiteral("Modify Style"),
                      &QToolButton::clicked, this,
                      [this] { Q_EMIT modifyStyleRequested(selectedStyle()); });
    PanelCensus::wire(m_delete, kTextStyles, QStringLiteral("Delete Style"),
                      &QToolButton::clicked, this, &TextStylesPanel::removeSelected);
    // The two commands the Format menu has always had and this panel has
    // never offered. `TextEditor` owns both; neither is copied here.
    PanelCensus::wire(m_clear, kTextStyles, QStringLiteral("Clear Formatting"),
                      &QToolButton::clicked, this, [this] {
        if (TextEditor *text = editor(); text && text->isActive())
            text->clearFormatting();
    });
    PanelCensus::wire(m_reapply, kTextStyles, QStringLiteral("Reapply Style"),
                      &QToolButton::clicked, this, [this] {
        if (TextEditor *text = editor(); text && text->isActive())
            text->reapplyStyle();
    });
    PanelCensus::wire(m_palette, kTextStyles, QStringLiteral("Text Style Palette"),
                      &QToolButton::clicked, this, [this] { Q_EMIT paletteRequested(); });

    // Each of the six says what it does on hover, out of the sentences
    // `data/control-hints.json` already holds for them — Jan, 16 December:
    // "remember to add them whenever something new is added to any of the
    // apps." The six that were already here are deliberately left bare: their
    // labels are shared with other panels in a map keyed by label alone, and
    // *Apply*'s row reads "Attach the link you have described to the
    // selection" and *Styles*' "Saved looks, each drawn on a sample" — the
    // Hyperlink dialog's and the Object Styles grid's. Seating a sentence
    // about another control is worse than seating none, and splitting that map
    // is not this card.
    const auto hint = [](QWidget *widget, const QString &label) {
        Hints::seat(widget, label, Hints::tipFor(label));
    };
    hint(m_current, QStringLiteral("Current Format"));
    hint(m_scope, QStringLiteral("Apply To"));
    hint(m_modify, QStringLiteral("Modify Style"));
    hint(m_clear, QStringLiteral("Clear Formatting"));
    hint(m_reapply, QStringLiteral("Reapply Style"));
    hint(m_palette, QStringLiteral("Text Style Palette"));

    refresh();
}

QString TextStylesPanel::filter() const
{
    return m_kind->currentData().toString();
}

QSet<QString> TextStylesPanel::stylesInUse() const
{
    QSet<QString> used;
    Doc::Publication *doc = publication();
    if (!doc)
        return used;
    for (const QString &id : doc->storyIds()) {
        const Text::Story *story = doc->story(id);
        if (!story)
            continue;
        if (!story->baseStyle.isEmpty())
            used.insert(story->baseStyle);
        for (const Text::Paragraph &paragraph : story->paragraphs) {
            if (!paragraph.style.isEmpty())
                used.insert(paragraph.style);
            for (const Text::Run &run : paragraph.runs) {
                if (run.format.charStyle && !run.format.charStyle->isEmpty())
                    used.insert(*run.format.charStyle);
            }
        }
    }
    return used;
}

bool TextStylesPanel::applicable(const QString &style) const
{
    Doc::Publication *doc = publication();
    const Text::Style *found = doc && !style.isEmpty() ? doc->textStyles().style(style) : nullptr;
    if (!found)
        return false;
    const QString scope = m_scope->currentData().toString();
    if (scope == QLatin1String("paragraph"))
        return found->kind == Text::StyleKind::Paragraph;
    if (scope == QLatin1String("character"))
        return found->kind == Text::StyleKind::Character;
    return true;   // Both: the style's own kind decides the slot it fills
}

QString TextStylesPanel::currentFormat() const
{
    TextEditor *text = editor();
    if (!text || !text->isActive())
        return QStringLiteral("No text being edited");

    const QString paragraph = text->shownParagraphStyle();
    const Text::CharFormat shown = text->shownCharFormat();
    const QString character = shown.charStyle.value_or(QString());

    QString what = paragraph.isEmpty() ? QStringLiteral("Normal") : paragraph;
    if (!character.isEmpty())
        what = QStringLiteral("%1 over %2").arg(character, what);

    // What the styles do not account for. A style slot and a local override
    // read identically on the page and behave nothing alike, and the one the
    // panel is about to overwrite is the override — so it is named.
    Text::CharFormat local = shown;
    local.charStyle.reset();
    if (!local.isEmpty() || !text->shownParaFormat().isEmpty())
        what += QStringLiteral(" + local formatting");
    return what;
}

QString TextStylesPanel::selectedStyle() const
{
    QListWidgetItem *item = m_list->currentItem();
    return item ? item->text() : QString();
}

Text::StyleKind TextStylesPanel::workingKind() const
{
    return m_scope->currentData().toString() == QLatin1String("character")
        ? Text::StyleKind::Character
        : Text::StyleKind::Paragraph;
}

void TextStylesPanel::refresh()
{
    Doc::Publication *doc = publication();
    TextEditor *text = editor();
    const bool live = text && text->isActive();
    m_current->setText(currentFormat());
    m_list->setEnabled(doc != nullptr);
    if (!doc) {
        m_list->clear();
        syncEnabled();
        return;
    }

    setUpdating(true);
    const QString was = selectedStyle();
    m_list->clear();
    const QString showing = filter();
    const QSet<QString> used =
        showing == QLatin1String("in-use") ? stylesInUse() : QSet<QString>();
    for (const Text::Style &style : doc->textStyles().styles()) {
        if (showing == QLatin1String("paragraph") && style.kind != Text::StyleKind::Paragraph)
            continue;
        if (showing == QLatin1String("character") && style.kind != Text::StyleKind::Character)
            continue;
        if (showing == QLatin1String("in-use") && !used.contains(style.name))
            continue;
        auto *item = new QListWidgetItem(style.name, m_list);
        // Each row in its own formatting — the `stylebox` control type (§1.2),
        // and the reason a style list is worth looking at.
        const Text::ResolvedChar resolved = doc->textStyles().resolveStyleChar(style.name);
        QFont face(resolved.family);
        face.setPointSizeF(qBound(8.0, resolved.size, 18.0));
        face.setBold(resolved.bold);
        face.setItalic(resolved.italic);
        item->setFont(face);
        // Which kind it is, now that All and In Use put both kinds in one list
        // and the row's own formatting cannot tell them apart.
        QStringList about{style.kind == Text::StyleKind::Paragraph
                              ? QStringLiteral("Paragraph style")
                              : QStringLiteral("Character style")};
        if (!style.basedOn.isEmpty())
            about << QStringLiteral("based on %1").arg(style.basedOn);
        item->setToolTip(about.join(QStringLiteral(", ")));
        if (style.builtIn)
            item->setData(Qt::UserRole, true);
    }
    // The style the caret is in, selected, so the panel says where you are —
    // and the selection that was there when the list does not hold it, which
    // is what keeps a chosen character style through a paragraph-only filter.
    const auto select = [this](const QString &name) {
        if (name.isEmpty())
            return false;
        for (int i = 0; i < m_list->count(); ++i) {
            if (m_list->item(i)->text() == name) {
                m_list->setCurrentRow(i);
                return true;
            }
        }
        return false;
    };
    if (!select(live ? text->shownParagraphStyle() : QString()))
        select(was);
    setUpdating(false);
    syncEnabled();
}

void TextStylesPanel::syncEnabled()
{
    Doc::Publication *doc = publication();
    TextEditor *text = editor();
    const bool live = text && text->isActive();
    const QString selected = selectedStyle();
    const Text::Style *style =
        doc && !selected.isEmpty() ? doc->textStyles().style(selected) : nullptr;

    for (QWidget *w : {static_cast<QWidget *>(m_name), static_cast<QWidget *>(m_scope),
                       static_cast<QWidget *>(m_new), static_cast<QWidget *>(m_clear),
                       static_cast<QWidget *>(m_reapply)})
        w->setEnabled(live);
    // Apply wants a caret *and* a style that can go where Apply To points: a
    // character style has no business in a paragraph's style slot, and saying
    // so by going grey is better than a click that quietly does nothing.
    m_apply->setEnabled(live && applicable(selected));
    m_update->setEnabled(live && style != nullptr);
    // These two are about the style sheet rather than the caret, and the sheet
    // is a property of the publication — worth editing with nothing being
    // typed into, exactly as Format ▸ Text Style Palette… is.
    m_modify->setEnabled(style != nullptr);
    m_palette->setEnabled(doc != nullptr);
    m_delete->setEnabled(style && !style->builtIn);
}

void TextStylesPanel::applySelected()
{
    TextEditor *text = editor();
    const QString name = selectedStyle();
    if (!text || !text->isActive() || !applicable(name))
        return;
    Doc::Publication *doc = publication();
    const bool paragraphStyle =
        doc->textStyles().style(name)->kind == Text::StyleKind::Paragraph;
    const QString scope = m_scope->currentData().toString();
    if (scope == QLatin1String("both") && paragraphStyle) {
        // Both means "this style and nothing over the top of it": the
        // paragraph slot takes the style and the run's character slot is
        // emptied, so what is on the page is what the list row showed. One
        // undo entry — `UndoStack::begin()` counts its nesting, so the two
        // edits below collapse into the one a person took.
        Doc::UndoStack *undo = m_canvas ? m_canvas->undoStack() : nullptr;
        if (undo)
            undo->begin();
        text->setParagraphStyle(name);
        text->setCharacterStyle(QString());
        if (undo)
            undo->commit(QStringLiteral("Apply Text Style"));
    } else if (paragraphStyle) {
        text->setParagraphStyle(name);
    } else {
        text->setCharacterStyle(name);
    }
    refresh();
}

void TextStylesPanel::defineNew()
{
    TextEditor *text = editor();
    if (!text || !text->isActive())
        return;
    QString name = m_name->text().trimmed();
    if (name.isEmpty()) {
        bool ok = false;
        name = QInputDialog::getText(this, QStringLiteral("New Text Style"),
                                     QStringLiteral("Name for the style:"), QLineEdit::Normal,
                                     QString(), &ok)
                   .trimmed();
        if (!ok || name.isEmpty())
            return;
    }
    if (!text->defineStyleFromSelection(name, workingKind())) {
        QMessageBox::information(this, QStringLiteral("New Text Style"),
                                 QStringLiteral("That name is already a style, or it would "
                                                "make a style based on itself."));
        return;
    }
    m_name->clear();
    refresh();
}

void TextStylesPanel::updateFromSelection()
{
    TextEditor *text = editor();
    const QString name = selectedStyle();
    if (!text || !text->isActive() || name.isEmpty())
        return;
    text->updateStyleFromSelection(name);
    refresh();
}

void TextStylesPanel::removeSelected()
{
    Doc::Publication *doc = publication();
    const QString name = selectedStyle();
    if (!doc || name.isEmpty())
        return;
    Text::StyleSheet sheet = doc->textStyles();
    if (!sheet.remove(name)) {
        QMessageBox::information(this, QStringLiteral("Delete Text Style"),
                                 QStringLiteral("That is one of the styles the application "
                                                "ships. It can be changed but not deleted."));
        return;
    }
    // Through undo, which it was not: every other edit to the style sheet in
    // this tree brackets itself, and a delete that cannot be taken back is the
    // one of them where that matters most (JAN-823).
    Doc::UndoStack *undo = m_canvas ? m_canvas->undoStack() : nullptr;
    if (undo)
        undo->begin();
    doc->setTextStyles(sheet);
    if (undo) {
        undo->commit(QStringLiteral("Delete Text Style"));
        undo->breakMerge();
    }
    refresh();
}

// ----------------------------------------------------------------- FontsPanel ---

FontsPanel::FontsPanel(QWidget *parent)
    : TextPanel(parent)
{
    setObjectName(QStringLiteral("panel:fonts"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(pad(), pad(), pad(), pad());
    layout->setSpacing(Tokens::px(QStringLiteral("space-2"), 4));

    m_filter = new QLineEdit(this);
    m_filter->setPlaceholderText(QStringLiteral("Search fonts…"));
    layout->addWidget(m_filter);

    // §11.3 types this one `seg` and the port built a drop-down. The census
    // asks whether the control is reached, not which widget was chosen for it,
    // so it is claimed under the specification's own label.
    m_scope = new QComboBox(this);
    m_scope->addItem(QStringLiteral("Installed"));
    m_scope->addItem(QStringLiteral("Recently used"));
    m_scope->addItem(QStringLiteral("Favourites"));
    m_scope->addItem(QStringLiteral("Used in this publication"));
    layout->addWidget(m_scope);

    m_list = new QListWidget(this);
    m_list->setMouseTracking(true);
    layout->addWidget(m_list, 1);

    // §11.3's Preview Text and Preview Size, in the specification's own order —
    // under the list, because that is where the table puts them. Bare and
    // side by side rather than in two labelled `row()`s: this panel explains
    // its controls with placeholder text and its own contents ("Search fonts…",
    // "Installed"), and a 76px label column either side of a 240px row would
    // leave the specimen field too narrow to type a sentence in.
    m_previewText = new QLineEdit(this);
    m_previewText->setPlaceholderText(QStringLiteral("Preview text…"));
    m_previewSize = new QComboBox(this);
    for (int size : kPreviewSizes)
        m_previewSize->addItem(QStringLiteral("%1 pt").arg(size), size);
    auto *preview = new QHBoxLayout;
    preview->setContentsMargins(0, 0, 0, 0);
    preview->setSpacing(Tokens::px(QStringLiteral("space-2"), 4));
    preview->addWidget(m_previewText, 1);
    preview->addWidget(m_previewSize);
    layout->addLayout(preview);

    m_favourite = new QToolButton(this);
    m_favourite->setText(QStringLiteral("Favourite"));
    m_favourite->setCheckable(true);
    m_apply = new QToolButton(this);
    m_apply->setText(QStringLiteral("Apply to the selection"));
    m_swap = new QToolButton(this);
    m_swap->setText(QStringLiteral("Swap all instances…"));
    m_substitutions = new QToolButton(this);
    m_substitutions->setText(QStringLiteral("Substitutions…"));
    for (QToolButton *button : {m_favourite, m_apply, m_swap, m_substitutions})
        layout->addWidget(button);

    PanelCensus::wire(m_filter, kFonts, QStringLiteral("Filter"), &QLineEdit::textChanged, this,
                      [this] { rebuild(); });
    PanelCensus::wire(m_scope, kFonts, QStringLiteral("Category"),
                      &QComboBox::currentIndexChanged, this, [this] { rebuild(); });
    PanelCensus::wire(m_list, kFonts, QStringLiteral("Fonts"), &QListWidget::currentRowChanged,
                      this, [this] {
                          const QString family = selectedFamily();
                          m_favourite->setChecked(!family.isEmpty()
                                                  && m_catalogue.isFavourite(family));
                      });
    // `textEdited` and not `textChanged`, which is the whole of how the
    // specimen and §11.3's "defaults to the selection" stay out of each
    // other's way: Qt emits `textEdited` only for a person's own typing, so
    // this handler is the one place that knows the default has been taken over
    // and `refresh()` can go on setting the field from the caret until it has.
    PanelCensus::wire(m_previewText, kFonts, QStringLiteral("Preview Text"),
                      &QLineEdit::textEdited, this, [this] {
                          m_specimenIsTheSelection = false;
                          rebuild();
                      });
    PanelCensus::wire(m_previewSize, kFonts, QStringLiteral("Preview Size"),
                      &QComboBox::currentIndexChanged, this, [this] { rebuild(); });
    // Hovering a row previews that face in the text on the page (`X9` p. 60),
    // and fills in what kind of font it is. The tooltip is worked out here
    // rather than when the list is built: asking QFontInfo about a family
    // loads it, and loading seven hundred faces to populate a panel nobody
    // has looked at yet is how a window comes to take a second to open.
    connect(m_list, &QListWidget::itemEntered, this, [this](QListWidgetItem *item) {
        const QString family = familyOf(item);
        if (item && item->toolTip().isEmpty()) {
            // The family leads the tooltip now. With a specimen set the row
            // label is the sample sentence, so the hover is the only place left
            // that says which face is under the pointer, and a font browser
            // that cannot name the font it is showing is not one.
            QString tip = Text::FontCatalogue::technology(family);
            tip = tip.isEmpty() ? QStringLiteral("%1 — not installed, it would be set in %2")
                                      .arg(family, Text::FontCatalogue::substituteFor(family))
                                : QStringLiteral("%1 — %2").arg(family, tip);
            item->setToolTip(tip);
        }
        Q_EMIT previewRequested(family);
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this] { applySelected(); });
    PanelCensus::wire(m_apply, kFonts, QStringLiteral("Apply"), &QToolButton::clicked, this,
                      &FontsPanel::applySelected);
    PanelCensus::wire(m_swap, kFonts, QStringLiteral("Swap All Instances"),
                      &QToolButton::clicked, this, &FontsPanel::swapAllInstances);
    PanelCensus::wire(m_substitutions, kFonts, QStringLiteral("Substitutions"),
                      &QToolButton::clicked, this, &FontsPanel::showSubstitutions);
    PanelCensus::wire(m_favourite, kFonts, QStringLiteral("Add to Favourites"),
                      &QToolButton::toggled, this, [this](bool on) {
                          const QString family = selectedFamily();
                          if (family.isEmpty())
                              return;
                          m_catalogue.setFavourite(family, on);
                      });

    refresh();
}

QString FontsPanel::selectedFamily() const
{
    return familyOf(m_list->currentItem());
}

QString FontsPanel::specimen(const QString &family) const
{
    const QString text = m_previewText->text();
    return text.isEmpty() ? family : text;
}

int FontsPanel::previewSize() const
{
    return m_previewSize->currentData().toInt();
}

QString FontsPanel::selectionSpecimen() const
{
    TextEditor *text = editor();
    Doc::Publication *doc = publication();
    if (!text || !text->isActive() || !doc)
        return QString();
    const Text::Story *story = doc->story(text->storyId());
    if (!story)
        return QString();
    // Simplified and capped. A selection is whatever the person dragged over —
    // it can be a chapter, and it arrives with its paragraph breaks in it — and
    // a row label is one line of a 232px panel. 32 characters is enough to read
    // a face by and short enough that the list does not grow a horizontal
    // scroll bar out of the default.
    const QString selected = story->textOf(text->selection()).simplified();
    return selected.left(32);
}

void FontsPanel::showEvent(QShowEvent *event)
{
    // §11.3: Preview Text "defaults to the selection", and the default is taken
    // when the panel is looked at rather than on every refresh. "Defaults to"
    // is once: a field that re-read the caret whenever the caret moved would
    // rebuild seven hundred rows on every mouse move of a drag-select, which is
    // the cost the lazy fill below exists to avoid arriving by another door.
    // Before the fill, so the first fill is already drawn with it.
    if (m_specimenIsTheSelection) {
        const QString selected = selectionSpecimen();
        if (selected != m_previewText->text()) {
            m_previewText->setText(selected);
            rebuild();
        }
    }
    if (!m_filled) {
        m_filled = true;
        rebuild();
    }
    TextPanel::showEvent(event);
    refresh();
}

void FontsPanel::rebuild()
{
    if (!m_filled)
        return;
    const QString was = selectedFamily();
    m_list->clear();

    QStringList families;
    switch (m_scope->currentIndex()) {
    case 1:
        families = m_catalogue.recent();
        break;
    case 2:
        families = m_catalogue.favourites();
        break;
    case 3:
        families = publication() ? publication()->fontsUsed() : QStringList();
        break;
    default:
        families = Text::FontCatalogue::installed();
        break;
    }
    const QString filter = m_filter->text().trimmed();
    const QFontMetrics base(m_list->font());
    const int size = previewSize();
    for (const QString &family : families) {
        if (!filter.isEmpty() && !family.contains(filter, Qt::CaseInsensitive))
            continue;
        // The row renders the specimen at the preview size, which is §11.3's
        // Preview Text and Preview Size and is all they are. Neither adds a
        // font-database query to a row: the face is still `QFont(family)` and
        // the hint is still the same two `QFontMetrics` reads, so the reason
        // the tooltip is worked out on hover rather than here is untouched —
        // only the *string* being set in the face has changed.
        const QString label = specimen(family);
        auto *item = new QListWidgetItem(label, m_list);
        item->setData(kFontFamilyRole, family);
        QFont face(family);
        face.setPointSize(size);
        item->setFont(face);
        item->setSizeHint(fontRowHint(base, face, label));
        if (family == was)
            m_list->setCurrentItem(item);
    }
}

void FontsPanel::refresh()
{
    TextEditor *text = editor();
    const bool live = text && text->isActive();
    m_apply->setEnabled(live);
    m_swap->setEnabled(publication() != nullptr);
    // Not gated on the caret, unlike Apply: what this publication names and
    // this machine has not got is a fact about the publication, and is worth
    // reading — and repairing — with nothing selected at all.
    m_substitutions->setEnabled(publication() != nullptr);
    if (m_filled && m_scope->currentIndex() == 3)
        rebuild();
    if (!live || !m_filled)
        return;
    const QString family = text->resolvedCharFormat().family;
    for (int i = 0; i < m_list->count(); ++i) {
        if (familyOf(m_list->item(i)) == family) {
            m_list->setCurrentRow(i);
            break;
        }
    }
}

void FontsPanel::applySelected()
{
    TextEditor *text = editor();
    const QString family = selectedFamily();
    if (!text || !text->isActive() || family.isEmpty())
        return;
    Text::CharFormat format;
    format.family = family;
    text->applyCharFormat(format, QStringLiteral("Font"));
    m_catalogue.noteUsed(family);
}

void FontsPanel::swapAllInstances()
{
    Doc::Publication *doc = publication();
    const QString to = selectedFamily();
    if (!doc || to.isEmpty())
        return;
    const QStringList used = doc->fontsUsed();
    if (used.isEmpty())
        return;
    bool ok = false;
    const QString from =
        QInputDialog::getItem(this, QStringLiteral("Swap All Instances"),
                              QStringLiteral("Replace every use of this font with “%1”:").arg(to),
                              used, 0, false, &ok);
    if (!ok || from.isEmpty() || from == to)
        return;
    const int changed = doc->replaceFont(from, to);
    QMessageBox::information(
        this, QStringLiteral("Swap All Instances"),
        changed == 0 ? QStringLiteral("Nothing used “%1”.").arg(from)
                     : QStringLiteral("Replaced “%1” with “%2” in %3 places.")
                           .arg(from, to)
                           .arg(changed));
    m_catalogue.noteUsed(to);
    rebuild();
}

void FontsPanel::showSubstitutions()
{
    Doc::Publication *doc = publication();
    if (!doc)
        return;
    // The mapping itself, not a reading of it: `substitutions()` is the same
    // call `MainWindow::substituteMissingFonts()` makes when a publication is
    // opened, and the same one the hover tooltip asks a single face about.
    const QHash<QString, QString> missing =
        Text::FontCatalogue::substitutions(doc->fontsUsed());
    if (missing.isEmpty()) {
        QMessageBox::information(
            this, QStringLiteral("Substitutions"),
            QStringLiteral("Every font this publication names is installed on this machine."));
        return;
    }

    QStringList names = missing.keys();
    names.sort(Qt::CaseInsensitive);
    QStringList rows;
    rows.reserve(names.size());
    for (const QString &name : names)
        rows << QStringLiteral("%1 → %2").arg(name, missing.value(name));

    // The face selected in the list wins over the automatic one, because the
    // list *is* the "Available fonts" the guide's own dialogue substitutes from
    // (x5. 131); with nothing selected the suggestion beside the name is taken,
    // which is the substitution that would happen anyway. The prompt names
    // whichever it is rather than leaving the person to guess which they are
    // about to get.
    const QString chosen = selectedFamily();
    // Built rather than `QInputDialog::getItem()`, which makes one anonymously:
    // a dialogue with no object name cannot be found by a test, and what this
    // one *offers* is the part worth asserting.
    QInputDialog dialog(this);
    dialog.setObjectName(QStringLiteral("dialog:font-substitutions"));
    dialog.setWindowTitle(QStringLiteral("Substitutions"));
    dialog.setLabelText(
        chosen.isEmpty()
            ? QStringLiteral("This publication names fonts that are not installed here. Each is "
                             "shown with the face it would be set in. Choose one to replace "
                             "throughout:")
            : QStringLiteral("This publication names fonts that are not installed here. Choose "
                             "one to replace throughout with “%1”:")
                  .arg(chosen));
    dialog.setComboBoxItems(rows);
    dialog.setOption(QInputDialog::UseListViewForComboBoxItems);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const int picked = rows.indexOf(dialog.textValue());
    if (picked < 0)
        return;
    const QString from = names.at(picked);
    const QString to = chosen.isEmpty() ? missing.value(from) : chosen;
    const int changed = doc->replaceFont(from, to);
    QMessageBox::information(this, QStringLiteral("Substitutions"),
                             QStringLiteral("Replaced “%1” with “%2” in %3 places.")
                                 .arg(from, to)
                                 .arg(changed));
    m_catalogue.noteUsed(to);
    rebuild();
}
