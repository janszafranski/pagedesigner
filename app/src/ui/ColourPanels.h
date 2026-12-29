#pragma once

#include "../colour/Pipeline.h"
#include "../doc/Publication.h"

#include <QPointer>
#include <QWidget>

#include <functional>

namespace Asset {
struct BrandKit;
}

class CanvasView;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QSlider;
class QToolButton;

namespace Doc {
class UndoStack;
}

// The six Studio panels of group 3 — UI spec §11.3: Colour, Swatches, Line,
// Transparency, Styles and Schemes.
//
// Each is a view over the selection: it reads what the selected objects look
// like and writes changes back through Publication's own operations, so the
// panel, the context toolbar, the Format menu and the dialogs are four faces of
// one set of operations rather than four implementations of them.
//
// They all share one decision about **what a colour is applied to**: the
// line/fill target. X9 puts a Fill/Line/Text pair at the top of the Colour and
// Swatches panels and every colour applied anywhere goes to whichever is armed
// (`X9` p. 94), so the target lives in the base class and the two panels share
// it.

/** The base: the publication, the canvas, the selection, and the line/fill
 *  target that says where a colour lands. */
class ColourPanelBase : public QWidget
{
    Q_OBJECT

public:
    explicit ColourPanelBase(QWidget *parent = nullptr);
    ~ColourPanelBase() override;

    void setPublication(Doc::Publication *publication, Doc::UndoStack *undo);
    void setCanvas(CanvasView *canvas);

    /** Where a colour applied from a panel goes. */
    enum class Target {
        /** The inside of a shape, or the box behind a text object. */
        Fill,
        Line,
        /** The letters: the selection at the caret, or with no caret the
         *  whole story of every selected text object (JAN-1027). */
        Text,
    };
    Target target() const { return s_target; }
    void setTarget(Target target);

    /** Apply @a colour to @a canvas's selection as the shared target says,
     *  as one undo entry — what applyColour() does, for a caller that has
     *  no panel: the Eyedropper (JAN-1067), whose Colour panel may not have
     *  been built yet. With @a pixels false, marching ants are not filled and
     *  the picture they are on is left as it is. With nothing selected the
     *  fill or line target sets what the next shape is drawn with instead,
     *  and returns true without an undo entry (JAN-1107). */
    static bool applyToTarget(Doc::Publication *publication, Doc::UndoStack *undo,
                              CanvasView *canvas, const Ink::Colour &colour, bool pixels);

public Q_SLOTS:
    virtual void refresh() = 0;
    /** Refresh after the current event has been delivered.
     *
     *  Every one of these panels rebuilds a grid of items, and clicking one of
     *  those items applies a colour, which changes the publication, which
     *  refreshes the panel — so a direct connection would delete the item that
     *  is still delivering its own signal. The refresh is queued instead; the
     *  panels are views and a view may be rebuilt a moment later, but never
     *  underneath itself. */
    void scheduleRefresh();

Q_SIGNALS:
    /** The target changed — the other panels follow it, because it is one
     *  state shared by all of them rather than one each. */
    void targetChanged();

protected:
    /** True when the panel is worth refreshing: the Studio is a tab bar, only
     *  one panel of a group is visible at a time, and rebuilding a gallery of
     *  44px samples for the five that are not is work nobody asked for. A
     *  panel that skips a refresh marks itself stale and catches up when it is
     *  next shown — the same decision the Fonts panel made about its
     *  seven-hundred-row list. */
    bool shouldRefresh();
    void showEvent(QShowEvent *event) override;

    Doc::Publication *publication() const { return m_publication; }
    Doc::UndoStack *undo() const { return m_undo; }
    CanvasView *canvas() const { return m_canvas; }
    QStringList selection() const;
    Ink::Context inkContext() const;
    bool updating() const { return m_updating; }
    void setUpdating(bool updating) { m_updating = updating; }

    /** Run @a body as one undo entry named @a name, and say whether anything
     *  changed. */
    bool run(const QString &name, const std::function<bool()> &body);
    /** Apply @a colour to the target — the fill, the line or the text — as one
     *  undo entry. The one place a panel's colour choice turns into a
     *  document change. */
    bool applyColour(const Ink::Colour &colour);

    /** The Fill / Line / Text switch, as three labelled buttons, named for
     *  @a panel's census under Target. Colour and Swatches both carry it —
     *  X9 puts the pair at the top of both — and both drive the one shared
     *  target. The caller adds the returned row to its layout. */
    QHBoxLayout *buildTargetSwitch(const QString &panel);
    /** Put the switch's buttons in step with the shared target. */
    void syncTargetSwitch();

    /** A 20px swatch of @a colour, for a button or a grid cell. A `None`
     *  colour is drawn as the diagonal stroke that means no colour, so
     *  "nothing" and "white" are not the same picture. */
    QIcon swatch(const Ink::Colour &colour, int size = 20) const;
    /** A swatch of a whole fill — a gradient reads as a gradient and a bitmap
     *  as its bitmap, which is what makes a gallery of them pickable. */
    QIcon fillSwatch(const Ink::Fill &fill, int size = 20) const;

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;
    QPointer<CanvasView> m_canvas;

private:
    /** The target follows the selection (JAN-1027). Select only text objects
     *  and it arms Text, because a colour picked for a word is meant for its
     *  letters, not the box behind them — Jan clicked red on an outline "6"
     *  and the whole page went red. Select anything that is not text and a
     *  Text target goes back to Fill, since it cannot apply there. Fill stays
     *  one click away for the box. */
    void followSelection();

    QToolButton *m_targetButton[3] = {nullptr};
    bool m_updating = false;
    bool m_stale = false;
    bool m_refreshQueued = false;
    /** The target is shared across the panels, so it is static: arming Line in
     *  the Colour panel arms it in Swatches too, which is what X9 does. */
    static Target s_target;
    /** Every live panel, so a target armed in one shows in every switch at
     *  once — including a panel on a tab nobody is looking at, which skips its
     *  refresh. */
    static QList<ColourPanelBase *> s_panels;
};

/** The rainbow block: a two-dimensional spectrum — hue across, white along the
 *  top edge and black along the foot — that the Python application and
 *  WEBcreator both carry at the foot of their Colour tab, and this one did
 *  not. Jan asked for it by that name (JAN-745): with it a colour is reached
 *  by eye, and without it the only way to a colour that is not already in the
 *  palette is to type three numbers.
 *
 *  Dragging keeps the panel's readout under the pointer; the document is
 *  changed once, when the gesture ends, so a drag across the block is one
 *  undo entry and not one per pixel. */
class SpectrumBlock : public QWidget
{
    Q_OBJECT

public:
    explicit SpectrumBlock(QWidget *parent = nullptr);

    /** The colour at @a point, by the same mapping the paint uses: hue runs
     *  left to right and wraps, saturation comes in over the top half and
     *  value goes out over the bottom. Public because it is the widget's whole
     *  contract, and a mapping that can be asserted is one that cannot drift
     *  from the gradients beside it. */
    QColor colourAt(const QPoint &point) const;

Q_SIGNALS:
    /** The colour under the pointer, while the gesture is still running. */
    void moved(const QColor &colour);
    /** The gesture ended on this colour: the one that reaches the document. */
    void chosen(const QColor &colour);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QColor m_last;
};

/** Colour — group 3 (§11.3). The line/fill pair, a model-dependent body, the
 *  tint, the spot box, the out-of-gamut mark, the rainbow block and the last
 *  twenty colours. */
class InkColourPanel : public ColourPanelBase
{
    Q_OBJECT

public:
    explicit InkColourPanel(QWidget *parent = nullptr);
    void refresh() override;

    /** The colour the panel is showing — what Add to Palette adds and what the
     *  Shadow tool picks up while it is armed (`X5` p. 207). */
    Ink::Colour colour() const { return m_colour; }
    void setColour(const Ink::Colour &colour);

Q_SIGNALS:
    void colourPicked(const Ink::Colour &colour);

private:
    void build();
    /** Show the channels the model needs, and hide the rest: three for RGB,
     *  four for CMYK, three for HSL, one for greyscale, none for
     *  registration. */
    void showModel(Ink::Space space);
    /** Build a colour out of the fields as they stand. */
    Ink::Colour fromFields() const;
    void fieldsChanged();

    Ink::Colour m_colour = Ink::Colour::cmykPercent(0, 0, 0, 100);
    QToolButton *m_swap = nullptr;
    QComboBox *m_model = nullptr;
    QLabel *m_channelLabel[4] = {nullptr};
    QDoubleSpinBox *m_channel[4] = {nullptr};
    QSlider *m_channelSlider[4] = {nullptr};
    QLineEdit *m_hex = nullptr;
    QDoubleSpinBox *m_tint = nullptr;
    QCheckBox *m_spot = nullptr;
    QLabel *m_gamut = nullptr;
    QToolButton *m_addToPalette = nullptr;
    QToolButton *m_none = nullptr;
    /** The eyedropper (G6). Always enabled — the page can always be sampled —
     *  and saying so where other windows cannot be: see `ScreenColour.h`. */
    QToolButton *m_fromScreen = nullptr;
    SpectrumBlock *m_spectrum = nullptr;
    QListWidget *m_picked = nullptr;
    /** The last twenty colours used, newest first — the panel's own history
     *  rather than the publication's, so it survives closing a file. */
    static QVector<Ink::Colour> s_picked;
};

/** Swatches — group 3 (§11.3). The palettes, the swatch grid, and the
 *  publication-wide operations that belong with them. */
class SwatchesPanel : public ColourPanelBase
{
    Q_OBJECT

public:
    explicit SwatchesPanel(QWidget *parent = nullptr);
    void refresh() override;
    /** Put the drop-down on brand kit @a kitId — what saving the Brand Kit
     *  dialog does, so the kit just made is the palette in front of you. */
    void showBrandKit(const QString &kitId);

Q_SIGNALS:
    /** The panel's Replace Colour button, which opens §14.38. */
    void replaceColourRequested(const Ink::Colour &from);
    void editSwatchRequested(const QString &name);

private:
    void build();
    void fillGrid();
    /** The palette the drop-down is on: the publication's own, a standard one,
     *  the trade inks, or the scheme colours. */
    Ink::Palette currentPalette() const;
    Ink::Colour selectedColour() const;
    /** Put one entry per brand kit at the foot of the drop-down, keeping the
     *  choice where it can. Returns the kits. */
    QVector<Asset::BrandKit> fillBrandKits();

    QComboBox *m_palette = nullptr;
    QListWidget *m_swatches = nullptr;
    QToolButton *m_category[4] = {nullptr};
    QToolButton *m_applyFill = nullptr;
    QToolButton *m_applyLine = nullptr;
    QToolButton *m_newSwatch = nullptr;
    QToolButton *m_editSwatch = nullptr;
    QToolButton *m_deleteSwatch = nullptr;
    QToolButton *m_replaceColour = nullptr;
    QToolButton *m_addUsed = nullptr;
    /** Which of Solid, Gradient, Bitmap and Scheme the grid is showing. */
    int m_shown = 0;
    /** The publication the drop-down last chose a palette for. Each document
     *  gets that choice once, when the panel first shows it (JAN-1030). */
    QPointer<Doc::Publication> m_paletteFor;
};

/** Line — group 3 (§11.3). Every line property, and the photo border, which
 *  is on this panel because `X5`'s dialog puts them together. */
class LinePanel : public ColourPanelBase
{
    Q_OBJECT

public:
    explicit LinePanel(QWidget *parent = nullptr);
    void refresh() override;

private:
    void build();
    void apply();
    /** The stroke the fields describe, over the selection's own. */
    Ink::Stroke strokeFromFields(const Ink::Stroke &base) const;
    Ink::Border borderFromFields(const Ink::Border &base) const;

    QComboBox *m_width = nullptr;
    QComboBox *m_style = nullptr;
    QListWidget *m_dash = nullptr;
    QToolButton *m_cap[3] = {nullptr};
    QToolButton *m_join[3] = {nullptr};
    QDoubleSpinBox *m_mitre = nullptr;
    QToolButton *m_alignment[3] = {nullptr};
    QComboBox *m_startEnding = nullptr;
    QComboBox *m_endEnding = nullptr;
    QDoubleSpinBox *m_endScale = nullptr;
    QDoubleSpinBox *m_calligraphic = nullptr;
    QComboBox *m_border = nullptr;
    QDoubleSpinBox *m_borderWidth = nullptr;
};

/** Transparency — group 3 (§11.3). The four kinds, the gradient gallery, the
 *  bitmaps, the opacity, the stops and the blend mode. */
class InkTransparencyPanel : public ColourPanelBase
{
    Q_OBJECT

public:
    explicit InkTransparencyPanel(QWidget *parent = nullptr);
    void refresh() override;

private:
    void build();
    void apply();
    Ink::Transparency fromFields() const;

    QToolButton *m_kind[4] = {nullptr};
    QListWidget *m_gradient = nullptr;
    QListWidget *m_bitmap = nullptr;
    QSlider *m_opacity = nullptr;
    QLabel *m_opacityValue = nullptr;
    QSlider *m_endOpacity = nullptr;
    QComboBox *m_blend = nullptr;
    QToolButton *m_apply = nullptr;
    QToolButton *m_remove = nullptr;
    /** 0 None, 1 Solid, 2 Gradient, 3 Bitmap. */
    int m_shown = 0;
};

/** Styles — group 3 (§11.3). Object styles: the presets, the publication's
 *  own, and the five operations on them. */
class StylesPanel : public ColourPanelBase
{
    Q_OBJECT

public:
    explicit StylesPanel(QWidget *parent = nullptr);
    void refresh() override;

Q_SIGNALS:
    /** Save Current as Style, which opens §14.39 for the name. */
    void saveStyleRequested();

private:
    void build();
    void fillGrid();
    QString selectedStyle() const;
    /** A 44px sample of @a style, drawn on a shape — the gallery's cell. */
    QIcon sample(const Doc::ObjectStyle &style) const;

    QComboBox *m_category = nullptr;
    QListWidget *m_styles = nullptr;
    QLineEdit *m_filter = nullptr;
    QToolButton *m_apply = nullptr;
    QToolButton *m_save = nullptr;
    QToolButton *m_update = nullptr;
    QToolButton *m_delete = nullptr;
    QToolButton *m_clear = nullptr;
};

/** Schemes — group 3 (§11.3). The installed schemes, the five slots of the
 *  current one, and `X9` p. 100's one-click apply. */
class SchemesPanel : public ColourPanelBase
{
    Q_OBJECT

public:
    explicit SchemesPanel(QWidget *parent = nullptr);
    void refresh() override;

Q_SIGNALS:
    void editSchemeRequested();

private:
    void build();
    void fillGrid();
    Ink::Scheme selectedScheme() const;

    QListWidget *m_schemes = nullptr;
    QLabel *m_current = nullptr;
    QToolButton *m_slot[Ink::Scheme::Slots] = {nullptr};
    QToolButton *m_apply = nullptr;
    QToolButton *m_new = nullptr;
    QToolButton *m_edit = nullptr;
    QToolButton *m_delete = nullptr;
    QToolButton *m_applyFromScratch = nullptr;
};
