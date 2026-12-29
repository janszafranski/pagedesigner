#include "MainWindow.h"

#include "../Hints.h"
#include "../Tokens.h"
#include "../pic/Texture.h"
#include "CanvasView.h"
#include "AssetPanels.h"
#include "BrandKitDialog.h"
#include "ColourDialogs.h"
#include "ColourPanels.h"
#include "Paint.h"
#include "Render.h"

#include <QAction>
#include <QApplication>
#include <QToolBar>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>

// The window's half of section H: the Format and Tools menu items that colour
// an object, the Attributes toolbar's appearance controls, the four context
// toolbars §9.26, §9.27, §9.28 and §9.34, and the six Studio panels.
//
// A member of MainWindow, defined here for the same reason
// MainWindowObjects.cpp and MainWindowPictures.cpp exist.
//
// One rule runs through the file, and it is the same one the picture half
// follows: **every control reaches the document through a Publication method or
// a dialog, and none of them writes a PageObject itself.** That is what makes
// §9.26's bar, the Colour panel, the Swatches panel, the Fill dialog and the
// Fill tool's drag five views of one fill rather than five chances to disagree
// about it.
using Doc::PageObject;

namespace {

/** Hint one item on a toolbar button's dropdown, under the path that names the
 *  button it hangs off (JAN-770).
 *
 *  These five menus are not on §4's bar, so their items have no specification
 *  id and `Hints::forMenuItem()` is keyed on *Crop ▸ Remove Crop* instead. The
 *  common case still falls through to the item's own `byLabel` row, so an item
 *  that is the same command as a menu-bar one gets the same sentence rather
 *  than a second one to keep in step. Nothing is set when there is no row — a
 *  yellow box repeating the item's own name over the menu is worse than no box
 *  at all — and the gap comes back out of `Hints::unhintedMenuItems()`, which
 *  is what turns it into a failure naming the row to write. */
QAction *hintItem(QAction *a, const QString &button)
{
    const QString hint = Hints::forMenuItem(button, a->text());
    if (!hint.isEmpty())
        a->setToolTip(hint);
    return a;
}

} // namespace

QStringList MainWindow::colourTargets() const
{
    return m_canvas ? m_canvas->selection() : QStringList();
}

// ----------------------------------------------------------- the menu items

void MainWindow::connectColourActions()
{
    const auto wire = [this](const QString &id, auto &&handler) {
        if (QAction *a = m_actions.value(id)) {
            noteWired(id);
            connect(a, &QAction::triggered, this, handler);
            m_implemented.insert(id);
        }
    };

    wire(QStringLiteral("format.fill"), [this] {
        ColourDialogs::fill(this, m_publication, m_undo, colourTargets());
    });
    wire(QStringLiteral("format.transparency"), [this] {
        ColourDialogs::transparency(this, m_publication, m_undo, colourTargets());
    });
    wire(QStringLiteral("format.line-and-border"), [this] {
        ColourDialogs::lineAndBorder(this, m_publication, m_undo, colourTargets());
    });
    wire(QStringLiteral("format.filter-effects"), [this] {
        ColourDialogs::filterEffects(this, m_publication, m_undo, colourTargets());
    });
    wire(QStringLiteral("format.instant-3d"), [this] { toggleInstant3D(); });
    wire(QStringLiteral("format.object-style.apply"), [this] {
        // Apply shows the gallery: there is no "the" style to apply until one
        // has been picked, and the panel is where they are.
        if (QWidget *panel = m_panels.value(QStringLiteral("styles")))
            showPanel(panel);
    });
    wire(QStringLiteral("format.object-style.save-as-style"), [this] {
        const QStringList ids = colourTargets();
        if (ids.isEmpty())
            return;
        ColourDialogs::saveObjectStyle(this, m_publication, m_undo, ids.first());
    });
    wire(QStringLiteral("format.object-style.clear"), [this] {
        const QStringList ids = colourTargets();
        if (ids.isEmpty() || !m_publication || !m_undo)
            return;
        m_undo->begin();
        if (m_publication->clearObjectStyle(ids) > 0) {
            m_undo->commit(QStringLiteral("Clear Object Style"));
            m_undo->breakMerge();
        } else {
            m_undo->abandon();
        }
    });
    wire(QStringLiteral("format.colour-schemes"),
         [this] { ColourDialogs::colourSchemes(this, m_publication, m_undo); });
    wire(QStringLiteral("tools.colour-schemes"),
         [this] { ColourDialogs::colourSchemes(this, m_publication, m_undo); });
    wire(QStringLiteral("format.brand-kit"), [this] {
        QString kitId;
        if (!ColourDialogs::brandKits(this, &kitId))
            return;
        // The kits are the machine's, so every open window shows the change,
        // and this one turns its Swatches to the kit just edited.
        for (QWidget *top : QApplication::topLevelWidgets()) {
            if (auto *window = qobject_cast<MainWindow *>(top))
                window->refreshBrandKits();
        }
        if (m_swatchesPanel && !kitId.isEmpty())
            m_swatchesPanel->showBrandKit(kitId);
        showHint(QStringLiteral("Brand kits saved: the colours are in Swatches, the "
                                "fonts and logos in Assets ▸ Brand Kit."));
    });
    wire(QStringLiteral("format.replace-colour"),
         [this] { ColourDialogs::replaceColour(this, m_publication, m_undo); });
    wire(QStringLiteral("tools.replace-colour"),
         [this] { ColourDialogs::replaceColour(this, m_publication, m_undo); });

    connect(m_canvas, &CanvasView::selectionChanged, this, &MainWindow::refreshColourActions);
    refreshColourActions();
}

void MainWindow::refreshBrandKits()
{
    if (m_swatchesPanel)
        m_swatchesPanel->refresh();
    if (m_assetsPanel)
        m_assetsPanel->refresh();
}

void MainWindow::refreshColourActions()
{
    const QStringList ids = colourTargets();
    const bool any = !ids.isEmpty();
    const PageObject *one = m_publication && any ? m_publication->object(ids.first())
                                                 : nullptr;
    const auto enable = [this](const QString &id, bool on) {
        if (QAction *a = m_actions.value(id))
            if (m_implemented.contains(id))
                a->setEnabled(on);
    };
    enable(QStringLiteral("format.fill"), any);
    enable(QStringLiteral("format.transparency"), any);
    enable(QStringLiteral("format.line-and-border"), any);
    enable(QStringLiteral("format.filter-effects"), any);
    enable(QStringLiteral("format.instant-3d"), any);
    enable(QStringLiteral("format.object-style.apply"), any);
    enable(QStringLiteral("format.object-style.save-as-style"), any);
    enable(QStringLiteral("format.object-style.clear"), one && !one->objectStyle.isEmpty());

    if (QAction *a = m_actions.value(QStringLiteral("format.instant-3d"))) {
        a->setCheckable(true);
        const QSignalBlocker block(a);
        a->setChecked(one && one->effects.threeD.instant);
    }
}

void MainWindow::toggleInstant3D()
{
    const QStringList ids = colourTargets();
    if (ids.isEmpty() || !m_publication || !m_undo)
        return;
    // One toggle for the whole selection: on unless everything in it is
    // already on, which is what makes the Attributes toolbar's button read
    // the selection rather than the last thing clicked.
    bool allOn = true;
    for (const QString &id : ids) {
        const PageObject *o = m_publication->object(id);
        if (o && !o->effects.threeD.instant)
            allOn = false;
    }
    const bool want = !allOn;

    m_undo->begin();
    int changed = 0;
    for (const QString &id : ids) {
        const PageObject *o = m_publication->object(id);
        if (!o || o->locked || o->effects.threeD.instant == want)
            continue;
        PageObject edited = *o;
        edited.effects.threeD.instant = want;
        m_publication->updateObject(edited);
        ++changed;
    }
    if (changed == 0) {
        m_undo->abandon();
    } else {
        m_undo->commit(want ? QStringLiteral("Instant 3D")
                            : QStringLiteral("Remove Instant 3D"));
        m_undo->breakMerge();
    }
    // §9.34 is shown while the toggle is on, replacing the bar that was there.
    refreshContextToolbar();
    refreshColourActions();
}

bool MainWindow::isInstant3DOn() const
{
    const QStringList ids = colourTargets();
    if (ids.isEmpty() || !m_publication)
        return false;
    const PageObject *o = m_publication->object(ids.first());
    return o && o->effects.threeD.instant;
}

// --------------------------------------------- the Attributes toolbar (§5)

void MainWindow::connectAttributeControls()
{
    if (!m_attributesBar)
        return;

    // §5's controls are built by buildToolbars() out of the specification and
    // disabled unless a menu action answers to their label. The appearance
    // ones have no menu item of their own, so they are wired here, by the
    // object name the builder gave them.
    const auto find = [this](const char *label) {
        return m_attributesBar->findChild<QWidget *>(
            QStringLiteral("attributesToolbar:%1").arg(QLatin1String(label)));
    };

    if (auto *fill = qobject_cast<QToolButton *>(find("Fill"))) {
        fill->setEnabled(true);
        // The whole button opens the menu (JAN-976). What its face did — arm
        // the Fill tool — is the first item.
        fill->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(fill);
        Hints::showOnHover(menu);
        // The colour first (JAN-1107): it is what "Fill" means to somebody
        // with a black box in front of them. The selection's fill, in one undo
        // entry — or, with nothing selected, the next shape's.
        hintItem(menu->addAction(QStringLiteral("Fill Colour…"), this, [this] {
            const QStringList ids = colourTargets();
            const PageObject *o = m_publication && !ids.isEmpty()
                ? m_publication->object(ids.first())
                : nullptr;
            const Ink::Fill was = o ? o->fill : m_canvas->toolFill();
            bool ok = false;
            const Ink::Colour chosen = ColourDialogs::selectColour(
                this, was.colour(), m_publication, QStringLiteral("Fill Colour"), &ok);
            if (!ok)
                return;
            const auto change = [chosen](Ink::Fill &fill) {
                if (fill.type == Ink::FillType::Solid || Ink::isGradient(fill.type))
                    fill.setColour(chosen);
                else
                    fill = Ink::Fill::solid(chosen);
            };
            if (o) {
                applyFillChange(QStringLiteral("Fill Colour"), change);
            } else {
                Ink::Fill pending = m_canvas->toolFill();
                change(pending);
                m_canvas->setToolFill(pending);
            }
        }), QStringLiteral("Fill"));
        hintItem(menu->addAction(QStringLiteral("Fill Tool"), this,
                                 [this] { setTool(QStringLiteral("fill")); }),
                 QStringLiteral("Fill"));
        hintItem(menu->addAction(QStringLiteral("Fill…"), this, [this] {
            ColourDialogs::fill(this, m_publication, m_undo, colourTargets());
        }), QStringLiteral("Fill"));
        hintItem(menu->addAction(QStringLiteral("Swatches Panel"), this, [this] {
            if (QWidget *panel = m_panels.value(QStringLiteral("swatches")))
                showPanel(panel);
        }), QStringLiteral("Fill"));
        menu->addSeparator();
        hintItem(menu->addAction(QStringLiteral("No Fill"), this, [this] {
            const QStringList ids = colourTargets();
            if (ids.isEmpty() && m_canvas) {
                m_canvas->setToolFill(Ink::Fill::none()); // the next shape's (JAN-1107)
                return;
            }
            if (ids.isEmpty() || !m_publication || !m_undo)
                return;
            m_undo->begin();
            if (m_publication->setObjectFill(ids, Ink::Fill::none()) > 0) {
                m_undo->commit(QStringLiteral("No Fill"));
                m_undo->breakMerge();
            } else {
                m_undo->abandon();
            }
        }), QStringLiteral("Fill"));
        fill->setMenu(menu);
        m_implemented.insert(QStringLiteral("attributes.fill"));
    }

    if (auto *line = qobject_cast<QToolButton *>(find("Line Colour"))) {
        line->setEnabled(true);
        connect(line, &QToolButton::clicked, this, [this] {
            const QStringList ids = colourTargets();
            if (ids.isEmpty() || !m_publication || !m_undo)
                return;
            const PageObject *o = m_publication->object(ids.first());
            bool ok = false;
            const Ink::Colour chosen =
                ColourDialogs::selectColour(this, o ? o->line.colour() : Ink::Colour::none(),
                                            m_publication, QStringLiteral("Line Colour"), &ok);
            if (!ok)
                return;
            m_undo->begin();
            if (m_publication->setObjectLineColour(ids, chosen) > 0) {
                m_undo->commit(QStringLiteral("Line Colour"));
                m_undo->breakMerge();
            } else {
                m_undo->abandon();
            }
        });
    }

    if (auto *width = qobject_cast<QComboBox *>(find("Line Width"))) {
        width->setEnabled(true);
        width->setEditable(true);
        width->addItem(QStringLiteral("Hairline"));
        for (double w : {0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0, 8.0, 12.0})
            width->addItem(QStringLiteral("%1 pt").arg(w));
        connect(width, &QComboBox::currentTextChanged, this, [this, width](const QString &) {
            const QStringList ids = colourTargets();
            if (ids.isEmpty() || !m_publication || !m_undo)
                return;
            const QString text = width->currentText().trimmed();
            const bool hairline = text.compare(QLatin1String("Hairline"), Qt::CaseInsensitive)
                == 0;
            bool ok = hairline;
            const double points = hairline
                ? 0.0
                : text.split(QLatin1Char(' ')).first().toDouble(&ok);
            if (!ok)
                return;
            m_undo->begin();
            int changed = 0;
            for (const QString &id : ids) {
                const PageObject *o = m_publication->object(id);
                if (!o || o->locked)
                    continue;
                PageObject edited = *o;
                edited.line.hairline = hairline;
                if (!hairline)
                    edited.line.width = points;
                if (edited.line.fill.isNone())
                    edited.line.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(0, 0, 0, 100));
                if (edited.line == o->line)
                    continue;
                m_publication->updateObject(edited);
                ++changed;
            }
            if (changed == 0) {
                m_undo->abandon();
            } else {
                m_undo->commit(QStringLiteral("Line Width"));
                m_undo->breakMerge();
            }
        });
    }

    if (auto *style = qobject_cast<QComboBox *>(find("Line Style"))) {
        style->setEnabled(true);
        for (Ink::LineStyle s : {Ink::LineStyle::None, Ink::LineStyle::Single,
                                 Ink::LineStyle::Calligraphic, Ink::LineStyle::Dash,
                                 Ink::LineStyle::DashLong, Ink::LineStyle::DashDot,
                                 Ink::LineStyle::DashDotDot, Ink::LineStyle::DashFine,
                                 Ink::LineStyle::Double, Ink::LineStyle::DoubleThickThin,
                                 Ink::LineStyle::DoubleThinThick})
            style->addItem(Ink::lineStyleName(s), int(s));
        style->setCurrentIndex(1);
        connect(style, &QComboBox::currentIndexChanged, this, [this, style] {
            applyLineChange(QStringLiteral("Line Style"), [style](Ink::Stroke &stroke) {
                stroke.style = Ink::LineStyle(style->currentData().toInt());
                if (stroke.style != Ink::LineStyle::None && stroke.fill.isNone())
                    stroke.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(0, 0, 0, 100));
            });
        });
    }

    if (auto *ends = qobject_cast<QComboBox *>(find("Line Ends"))) {
        ends->setEnabled(true);
        for (Ink::Ending ending : Ink::allEndings())
            ends->addItem(Ink::endingName(ending), int(ending));
        connect(ends, &QComboBox::currentIndexChanged, this, [this, ends] {
            applyLineChange(QStringLiteral("Line Ends"), [ends](Ink::Stroke &stroke) {
                // The bar's one control sets the *end* ending, which is the
                // one an arrow usually goes on; both are in the Line panel and
                // in §14.36.
                stroke.endEnding = Ink::Ending(ends->currentData().toInt());
            });
        });
    }

    if (auto *transparency = qobject_cast<QToolButton *>(find("Transparency"))) {
        transparency->setEnabled(true);
        transparency->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(transparency);
        Hints::showOnHover(menu);
        hintItem(menu->addAction(QStringLiteral("Transparency Tool"), this,
                                 [this] { setTool(QStringLiteral("transparency")); }),
                 QStringLiteral("Transparency"));
        hintItem(menu->addAction(QStringLiteral("Transparency…"), this, [this] {
            ColourDialogs::transparency(this, m_publication, m_undo, colourTargets());
        }), QStringLiteral("Transparency"));
        hintItem(menu->addAction(QStringLiteral("Transparency Panel"), this, [this] {
            if (QWidget *panel = m_panels.value(QStringLiteral("transparency")))
                showPanel(panel);
        }), QStringLiteral("Transparency"));
        transparency->setMenu(menu);
    }

    if (auto *shadow = qobject_cast<QToolButton *>(find("Shadow"))) {
        shadow->setEnabled(true);
        connect(shadow, &QToolButton::clicked, this,
                [this] { setTool(QStringLiteral("shadow")); });
    }

    if (auto *instant = qobject_cast<QToolButton *>(find("Instant 3D"))) {
        instant->setEnabled(true);
        instant->setCheckable(true);
        connect(instant, &QToolButton::clicked, this, [this] { toggleInstant3D(); });
    }

    if (auto *style = qobject_cast<QToolButton *>(find("Object Style"))) {
        style->setEnabled(true);
        style->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(style);
        Hints::showOnHover(menu);
        hintItem(menu->addAction(QStringLiteral("Styles Panel"), this, [this] {
            if (QWidget *panel = m_panels.value(QStringLiteral("styles")))
                showPanel(panel);
        }), QStringLiteral("Object Style"));
        hintItem(menu->addAction(QStringLiteral("Save as Style…"), this, [this] {
            const QStringList ids = colourTargets();
            if (!ids.isEmpty())
                ColourDialogs::saveObjectStyle(this, m_publication, m_undo, ids.first());
        }), QStringLiteral("Object Style"));
        hintItem(menu->addAction(QStringLiteral("Clear Style"), this, [this] {
            if (QAction *a = m_actions.value(QStringLiteral("format.object-style.clear")))
                a->trigger();
        }), QStringLiteral("Object Style"));
        style->setMenu(menu);
    }

    // §5's Crop and Warp buttons. §16.3's rule is that a control which *arms a
    // tool* takes the tool's icon and chooses the tool — so the first item of
    // Crop's menu is Square Crop, and the whole button opens the menu
    // (JAN-976: the split button's arrow was too small to hit). Both had been disabled since `P1` with their
    // tooltips dating them to `P6`, which landed long ago: found by section
    // M's audit of parity A.
    if (auto *crop = qobject_cast<QToolButton *>(find("Crop"))) {
        crop->setEnabled(true);
        crop->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(crop);
        Hints::showOnHover(menu);
        hintItem(menu->addAction(QStringLiteral("Square Crop"), this,
                                 [this] { setTool(QStringLiteral("square-crop")); }),
                 QStringLiteral("Crop"));
        hintItem(menu->addAction(QStringLiteral("Irregular Crop"), this,
                                 [this] { setTool(QStringLiteral("irregular-crop")); }),
                 QStringLiteral("Crop"));
        menu->addSeparator();
        // Crop to Shape is §4's own action, lifted off the Arrange menu rather
        // than copied — so it arrives carrying the sentence buildMenus() put on
        // it, and hinting it again here would be a second copy to keep in step.
        if (QAction *a = m_actions.value(QStringLiteral("arrange.crop-to-shape")))
            menu->addAction(a);
        // So is Crop to Selection (JAN-1076): the crop to the marching ants
        // belongs on the button Jan reaches for to crop.
        if (QAction *a = m_actions.value(QStringLiteral("arrange.crop-to-selection")))
            menu->addAction(a);
        // Remove Crop has no menu item of its own — it is §9.17's control —
        // so it is an action of this menu's own.
        hintItem(menu->addAction(QStringLiteral("Remove Crop"), this,
                                 [this] { removeCropCommand(); }),
                 QStringLiteral("Crop"));
        crop->setMenu(menu);
    }

    if (auto *warp = qobject_cast<QToolButton *>(find("Warp"))) {
        warp->setEnabled(true);
        warp->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(warp);
        Hints::showOnHover(menu);
        hintItem(menu->addAction(QStringLiteral("Mesh Warp Tool"), this,
                                 [this] { setTool(QStringLiteral("mesh-warp")); }),
                 QStringLiteral("Warp"));
        menu->addSeparator();
        // The preset envelopes are the Mesh Warp tool's own (§9.29), read
        // from the warp model rather than written out again here.
        for (const QString &preset : Doc::Mesh::presets()) {
            QAction *a = menu->addAction(Doc::Mesh::presetName(preset), this, [this, preset] {
                setTool(QStringLiteral("mesh-warp"));
                if (!m_canvas->applyWarpPreset(preset))
                    showHint(QStringLiteral("Select an object to warp first."));
            });
            // Composed, not authored: these labels are the warp model's preset
            // list, so a row each would be a second copy of a list that lives
            // in Mesh.cpp. The sentence says what picking one *does*, which is
            // the part the envelope's name does not.
            a->setToolTip(QStringLiteral("Bend the selection into the %1 envelope, which you can "
                                         "then pull about by its mesh")
                                  .arg(Doc::Mesh::presetName(preset)));
        }
        menu->addSeparator();
        hintItem(menu->addAction(QStringLiteral("Reset Mesh"), this, [this] {
            if (!m_canvas->resetWarpMesh())
                showHint(QStringLiteral("Select a warped object first."));
        }), QStringLiteral("Warp"));
        hintItem(menu->addAction(QStringLiteral("Remove Warp"), this, [this] {
            if (!m_canvas->removeWarp())
                showHint(QStringLiteral("Select a warped object first."));
        }), QStringLiteral("Warp"));
        warp->setMenu(menu);
    }
}

bool MainWindow::applyLineChange(const QString &name,
                                 const std::function<void(Ink::Stroke &)> &change)
{
    const QStringList ids = colourTargets();
    if (ids.isEmpty() || !m_publication || !m_undo)
        return false;
    m_undo->begin();
    int changed = 0;
    for (const QString &id : ids) {
        const PageObject *o = m_publication->object(id);
        if (!o || o->locked)
            continue;
        PageObject edited = *o;
        change(edited.line);
        if (edited.line == o->line)
            continue;
        m_publication->updateObject(edited);
        ++changed;
    }
    if (changed == 0) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(name);
    m_undo->breakMerge();
    return true;
}

bool MainWindow::applyEffectChange(const QString &name,
                                   const std::function<void(Doc::Effects &)> &change)
{
    const QStringList ids = colourTargets();
    if (ids.isEmpty() || !m_publication || !m_undo)
        return false;
    m_undo->begin();
    int changed = 0;
    for (const QString &id : ids) {
        const PageObject *o = m_publication->object(id);
        if (!o || o->locked)
            continue;
        PageObject edited = *o;
        change(edited.effects);
        if (edited.effects == o->effects)
            continue;
        m_publication->updateObject(edited);
        ++changed;
    }
    if (changed == 0) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(name);
    m_undo->breakMerge();
    return true;
}

bool MainWindow::applyFillChange(const QString &name,
                                 const std::function<void(Ink::Fill &)> &change)
{
    const QStringList ids = colourTargets();
    if (ids.isEmpty() || !m_publication || !m_undo)
        return false;
    // Changed or not: a frame already that colour is the case that most
    // needs telling why nothing shows (JAN-1102).
    if (m_canvas)
        m_canvas->explainHiddenFill(ids);
    m_undo->begin();
    int changed = 0;
    for (const QString &id : ids) {
        const PageObject *o = m_publication->object(id);
        if (!o || o->locked)
            continue;
        PageObject edited = *o;
        change(edited.fill);
        if (edited.fill == o->fill)
            continue;
        m_publication->updateObject(edited);
        ++changed;
    }
    if (changed == 0) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(name);
    m_undo->breakMerge();
    return true;
}

// ------------------------- the stroke and fill group on the drawing bars (JAN-629)

bool MainWindow::wireStrokeAndFillControl(const QString &rowId, const QString &label,
                                          QWidget *widget)
{
    if (!m_publication || !m_undo || !m_canvas)
        return false;
    // The five rows that draw. Listed here rather than at the call sites so
    // that the group is one thing with one membership: §9.21 Pencil, §9.22
    // Pen, §9.23 Straight Line, §9.24 Smart Shapes, §9.30 Connector.
    if (rowId != QLatin1String("pencil") && rowId != QLatin1String("pen")
        && rowId != QLatin1String("straight-line")
        && rowId != QLatin1String("smart-shapes")
        && rowId != QLatin1String("connector"))
        return false;

    auto *button = qobject_cast<QToolButton *>(widget);
    auto *combo = qobject_cast<QComboBox *>(widget);
    auto *spin = qobject_cast<QDoubleSpinBox *>(widget);

    /** What the control shows: the selection's, when there is one, and
     *  otherwise what the tool would draw with — which is the same thing the
     *  moment after a gesture, because drawing selects what it drew. */
    const auto shownLine = [this]() -> Ink::Stroke {
        const QStringList ids = colourTargets();
        const PageObject *one = ids.isEmpty() ? nullptr : m_publication->object(ids.first());
        return one ? one->line : m_canvas->toolLine();
    };
    const auto shownFill = [this]() -> Ink::Fill {
        const QStringList ids = colourTargets();
        const PageObject *one = ids.isEmpty() ? nullptr : m_publication->object(ids.first());
        return one ? one->fill : m_canvas->toolFill();
    };

    /** Both halves of what these controls are for: the selection changes, if
     *  there is one, *and* the tool is left drawing the same way. Without the
     *  second half the bar would only be able to recolour what had just been
     *  drawn; without the first it could not touch the thing in front of the
     *  person. §9.21–§9.24 and §9.30 all want both. */
    const auto editLine = [this](const QString &name, CanvasView::LineField field,
                                 const std::function<void(Ink::Stroke &)> &change) {
        Ink::Stroke pending = m_canvas->toolLine();
        change(pending);
        // The field as well as the value: the pending line is kept field by
        // field, so a control has to say which one it is (JAN-654).
        m_canvas->setToolLine(pending, field);
        applyLineChange(name, change);
    };
    const auto editFill = [this](const QString &name,
                                 const std::function<void(Ink::Fill &)> &change) {
        Ink::Fill pending = m_canvas->toolFill();
        change(pending);
        m_canvas->setToolFill(pending);
        applyFillChange(name, change);
    };

    /** The arrowhead set, shared by Line Ends, Start End and End End. */
    const auto endingBox = [&](Ink::Ending current, bool start) {
        if (!combo)
            return false;
        for (Ink::Ending ending : Ink::allEndings())
            combo->addItem(Ink::endingName(ending), int(ending));
        combo->setCurrentIndex(combo->findData(int(current)));
        connect(combo, &QComboBox::activated, this, [this, combo, start, editLine] {
            const auto chosen = Ink::Ending(combo->currentData().toInt());
            editLine(start ? QStringLiteral("Start End") : QStringLiteral("Line Ends"),
                     start ? CanvasView::LineField::StartEnding
                           : CanvasView::LineField::EndEnding,
                     [chosen, start](Ink::Stroke &stroke) {
                         if (start)
                             stroke.startEnding = chosen;
                         else
                             stroke.endEnding = chosen;
                     });
        });
        return true;
    };

    /** A swatch control's face is the colour it holds — the selection's, or
     *  the next shape's — not a blank square (JAN-1107). */
    const auto showFace = [this](QToolButton *b, const Ink::Colour &colour) {
        const int s = Tokens::px(QStringLiteral("icon"), 16);
        b->setIconSize(QSize(s, s));
        b->setIcon(ColourDialogs::swatchIcon(colour, m_publication->inkContext(), s));
    };

    if (label == QLatin1String("Line Colour")) {
        if (!button)
            return false;
        showFace(button, shownLine().isNone() ? Ink::Colour::none() : shownLine().colour());
        connect(button, &QToolButton::clicked, this, [this, button, shownLine, editLine,
                                                      showFace] {
            bool ok = false;
            const Ink::Colour chosen =
                ColourDialogs::selectColour(this, shownLine().colour(), m_publication,
                                            QStringLiteral("Line Colour"), &ok);
            if (!ok)
                return;
            editLine(QStringLiteral("Line Colour"), CanvasView::LineField::Colour,
                     [chosen](Ink::Stroke &stroke) {
                         stroke.setColour(chosen);
                         // A colour on a line that is switched off would draw
                         // nothing, so picking one turns it back on — the same
                         // courtesy the Attributes toolbar's Line Width and Line
                         // Style do each other.
                         if (stroke.style == Ink::LineStyle::None)
                             stroke.style = Ink::LineStyle::Single;
                     });
            showFace(button, shownLine().colour());
        });
        return true;
    }

    if (label == QLatin1String("Line Width")) {
        if (!combo)
            return false;
        combo->setEditable(true);
        combo->addItem(QStringLiteral("Hairline"));
        for (double w : {0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0, 8.0, 12.0})
            combo->addItem(QStringLiteral("%1 pt").arg(w));
        const Ink::Stroke line = shownLine();
        combo->setCurrentText(line.hairline ? QStringLiteral("Hairline")
                                            : QStringLiteral("%1 pt").arg(line.width));
        // A picked item and a finished edit, not every keystroke: "3" on the
        // way to "3.5" must not commit, for the same reason the spin boxes on
        // these bars commit on `editingFinished`.
        const auto commit = [this, combo, editLine] {
            const QString text = combo->currentText().trimmed();
            const bool hairline =
                text.compare(QLatin1String("Hairline"), Qt::CaseInsensitive) == 0;
            bool ok = hairline;
            const double points =
                hairline ? 0.0 : text.split(QLatin1Char(' ')).first().toDouble(&ok);
            if (!ok || (!hairline && points <= 0))
                return;
            editLine(QStringLiteral("Line Width"), CanvasView::LineField::Width,
                     [hairline, points](Ink::Stroke &stroke) {
                         stroke.hairline = hairline;
                         if (!hairline)
                             stroke.width = points;
                         if (stroke.fill.isNone())
                             stroke.fill =
                                 Ink::Fill::solid(Ink::Colour::cmykPercent(0, 0, 0, 100));
                     });
        };
        connect(combo, &QComboBox::activated, this, commit);
        connect(combo->lineEdit(), &QLineEdit::editingFinished, this, commit);
        return true;
    }

    if (label == QLatin1String("Line Style")) {
        if (!combo)
            return false;
        for (Ink::LineStyle s : {Ink::LineStyle::None, Ink::LineStyle::Single,
                                 Ink::LineStyle::Calligraphic, Ink::LineStyle::Dash,
                                 Ink::LineStyle::DashLong, Ink::LineStyle::DashDot,
                                 Ink::LineStyle::DashDotDot, Ink::LineStyle::DashFine,
                                 Ink::LineStyle::Double, Ink::LineStyle::DoubleThickThin,
                                 Ink::LineStyle::DoubleThinThick})
            combo->addItem(Ink::lineStyleName(s), int(s));
        combo->setCurrentIndex(combo->findData(int(shownLine().style)));
        connect(combo, &QComboBox::activated, this, [this, combo, editLine] {
            const auto chosen = Ink::LineStyle(combo->currentData().toInt());
            editLine(QStringLiteral("Line Style"), CanvasView::LineField::Style,
                     [chosen](Ink::Stroke &stroke) {
                         stroke.style = chosen;
                         if (chosen != Ink::LineStyle::None && stroke.fill.isNone())
                             stroke.fill =
                                 Ink::Fill::solid(Ink::Colour::cmykPercent(0, 0, 0, 100));
                     });
        });
        return true;
    }

    // §9.21–§9.24 have one ending control and call it Line Ends; §9.30 has one
    // for each end. Both are the same two fields.
    if (label == QLatin1String("Line Ends") || label == QLatin1String("End End"))
        return endingBox(shownLine().endEnding, false);
    if (label == QLatin1String("Start End"))
        return endingBox(shownLine().startEnding, true);

    if (label == QLatin1String("Line End Scale")) {
        if (!spin)
            return false;
        spin->setRange(10, 400); // §9.23's own range
        spin->setDecimals(0);
        spin->setSuffix(QStringLiteral("%"));
        spin->setValue(shownLine().endingScale);
        connect(spin, &QDoubleSpinBox::editingFinished, this, [spin, editLine] {
            const double scale = spin->value();
            editLine(QStringLiteral("Line End Scale"), CanvasView::LineField::EndingScale,
                     [scale](Ink::Stroke &stroke) { stroke.endingScale = scale; });
        });
        return true;
    }

    if (label == QLatin1String("Fill")) {
        if (!button)
            return false;
        showFace(button, shownFill().isNone() ? Ink::Colour::none() : shownFill().colour());
        connect(button, &QToolButton::clicked, this, [this, button, shownFill, editFill,
                                                      showFace] {
            bool ok = false;
            const Ink::Colour chosen =
                ColourDialogs::selectColour(this, shownFill().colour(), m_publication,
                                            QStringLiteral("Fill"), &ok);
            if (!ok)
                return;
            editFill(QStringLiteral("Fill"), [chosen](Ink::Fill &fill) {
                if (fill.isNone())
                    fill = Ink::Fill::solid(chosen);
                else
                    fill.setColour(chosen);
            });
            showFace(button, shownFill().colour());
        });
        return true;
    }

    return false;
}

// ------------------------------------- the context toolbars §9.26 to §9.34

bool MainWindow::wireColourControl(const QString &rowId, const QString &label,
                                   QWidget *widget)
{
    if (!m_publication || !m_undo || !m_canvas)
        return false;
    const bool fillBar = rowId == QLatin1String("fill");
    const bool transparencyBar = rowId == QLatin1String("transparency");
    const bool shadowBar = rowId == QLatin1String("shadow");
    const bool instantBar = rowId == QLatin1String("instant-3d");
    // §9.37: the Brush paints in the Fill tool's foreground colour, and its
    // bar shows the same swatch (JAN-1064). Its other controls are its own.
    const bool brushBar = (rowId == QLatin1String("brush")
                           && label == QLatin1String("Foreground Colour"))
        // §9.39: the Eyedropper picks into the same two colours and shows
        // them (JAN-1067). Its Sample Size is its own.
        || (rowId == QLatin1String("eyedropper") && label != QLatin1String("Sample Size"));
    if (!fillBar && !transparencyBar && !shadowBar && !instantBar && !brushBar)
        return false;

    auto *button = qobject_cast<QToolButton *>(widget);
    auto *combo = qobject_cast<QComboBox *>(widget);
    auto *spin = qobject_cast<QDoubleSpinBox *>(widget);
    auto *list = qobject_cast<QListWidget *>(widget);

    const QStringList ids = colourTargets();
    const PageObject *one = ids.isEmpty() ? nullptr : m_publication->object(ids.first());

    /** A button: one click, one command. */
    const auto onClick = [&](auto &&handler) {
        if (!button)
            return false;
        connect(button, &QToolButton::clicked, this, handler);
        return true;
    };
    /** The object's fill or its transparency, whichever bar this is. */
    const auto fillOf = [one]() { return one ? one->fill : Ink::Fill(); };
    const auto transparencyOf = [one]() {
        return one ? one->transparency : Ink::Transparency();
    };

    /** Change the selection's fill as one undo entry. */
    const auto editFill = [this](const QString &name,
                                 const std::function<void(Ink::Fill &)> &change) {
        applyFillChange(name, change);
    };
    const auto editTransparency =
        [this](const QString &name, const std::function<void(Ink::Transparency &)> &change) {
            const QStringList targets = colourTargets();
            if (targets.isEmpty())
                return;
            m_undo->begin();
            int changed = 0;
            for (const QString &id : targets) {
                const PageObject *o = m_publication->object(id);
                if (!o || o->locked)
                    continue;
                PageObject edited = *o;
                change(edited.transparency);
                if (edited.transparency == o->transparency)
                    continue;
                m_publication->updateObject(edited);
                ++changed;
            }
            if (changed == 0)
                m_undo->abandon();
            else {
                m_undo->commit(name);
                m_undo->breakMerge();
            }
        };
    /** Change the drop shadow, which is what §9.28's bar is about. */
    const auto editShadow = [this](const QString &name,
                                   const std::function<void(Doc::Effect &)> &change) {
        applyEffectChange(name, [&change](Doc::Effects &effects) {
            Doc::Effect e = effects.effect(Doc::EffectKind::DropShadow)
                ? *effects.effect(Doc::EffectKind::DropShadow)
                : Doc::Effect::defaults(Doc::EffectKind::DropShadow);
            change(e);
            effects.set(e);
        });
    };

    // --- §9.26 Fill ---
    if (fillBar || brushBar) {
        // The Fill tool's two colours (JAN-1029): what a click and a
        // right-click fill with. They need no selection — they are the tool's,
        // and are chosen before the click that uses them.
        const bool foreground = label == QLatin1String("Foreground Colour");
        if (foreground || label == QLatin1String("Background Colour")) {
            if (!button)
                return false;
            const Ink::Colour held =
                foreground ? m_canvas->fillForeground() : m_canvas->fillBackground();
            const int side = Tokens::px(QStringLiteral("icon"), 16);
            QPixmap sample(side, side);
            sample.fill(Ink::display(held, m_publication->inkContext()));
            button->setIcon(QIcon(sample));
            button->setIconSize(QSize(side, side));
            return onClick([this, foreground, label] {
                bool ok = false;
                const Ink::Colour chosen = ColourDialogs::selectColour(
                    this,
                    foreground ? m_canvas->fillForeground() : m_canvas->fillBackground(),
                    m_publication, label, &ok);
                if (!ok)
                    return;
                if (foreground)
                    m_canvas->setFillForeground(chosen);
                else
                    m_canvas->setFillBackground(chosen);
                // Queued: the bar is rebuilt to repaint the swatch, and this
                // button is part of the bar.
                QMetaObject::invokeMethod(this, &MainWindow::refreshContextToolbar,
                                          Qt::QueuedConnection);
            });
        }
        if (label == QLatin1String("Swap Colours")) {
            return onClick([this] {
                m_canvas->swapFillColours();
                // Queued: the bar is rebuilt to repaint the swatch, and this
                // button is part of the bar.
                QMetaObject::invokeMethod(this, &MainWindow::refreshContextToolbar,
                                          Qt::QueuedConnection);
            });
        }
        // How a click spreads (JAN-1046). The tool's own settings, like the
        // two colours: no selection needed and no undo entry.
        if (label == QLatin1String("Tolerance")) {
            if (!spin)
                return false;
            spin->setRange(0, 100);
            spin->setDecimals(0);
            spin->setSuffix(QStringLiteral("%"));
            spin->setValue(m_canvas->fillTolerance());
            connect(spin, &QDoubleSpinBox::valueChanged, this,
                    [this](double v) { m_canvas->setFillTolerance(v); });
            return true;
        }
        if (label == QLatin1String("Contiguous")) {
            if (!button)
                return false;
            button->setCheckable(true);
            button->setChecked(m_canvas->fillContiguous());
            connect(button, &QToolButton::toggled, this,
                    [this](bool on) { m_canvas->setFillContiguous(on); });
            return true;
        }
        if (label == QLatin1String("Anti-alias")) {
            if (!button)
                return false;
            button->setCheckable(true);
            button->setChecked(m_canvas->fillAntiAlias());
            connect(button, &QToolButton::toggled, this,
                    [this](bool on) { m_canvas->setFillAntiAlias(on); });
            return true;
        }
        if (label == QLatin1String("Fill Type")) {
            if (!combo)
                return false;
            for (Ink::FillType t : {Ink::FillType::None, Ink::FillType::Solid,
                                    Ink::FillType::Linear, Ink::FillType::Radial,
                                    Ink::FillType::Conical, Ink::FillType::Ellipse,
                                    Ink::FillType::Square, Ink::FillType::ThreeColour,
                                    Ink::FillType::FourColour, Ink::FillType::Plasma,
                                    Ink::FillType::Bitmap})
                combo->addItem(Ink::fillTypeName(t), int(t));
            combo->setCurrentIndex(combo->findData(int(fillOf().type)));
            connect(combo, &QComboBox::currentIndexChanged, this, [this, combo, editFill] {
                const Ink::FillType want = Ink::FillType(combo->currentData().toInt());
                editFill(QStringLiteral("Fill Type"), [want](Ink::Fill &fill) {
                    const Ink::Colour was = fill.colour();
                    fill.type = want;
                    if (want == Ink::FillType::Bitmap && fill.bitmap.isEmpty())
                        fill.bitmap = QStringLiteral("paper-laid");
                    if (want != Ink::FillType::None && !was.isSet())
                        fill.setColour(Ink::Colour::cmykPercent(0, 0, 0, 100));
                    fill.normalise();
                });
            });
            return true;
        }
        if (label == QLatin1String("Start Colour") || label == QLatin1String("End Colour")
            || label == QLatin1String("Key Colour")) {
            if (!button)
                return false;
            const bool end = label == QLatin1String("End Colour");
            // Key Colour is the stop the Fill tool has in hand — §9.26 marks
            // it `sub`, "the selected gradient stop" — and -1 when none is,
            // which falls back to the start colour.
            const bool key = label == QLatin1String("Key Colour");
            button->setIcon(QIcon());
            return onClick([this, end, key, editFill, label] {
                const QStringList targets = colourTargets();
                if (targets.isEmpty())
                    return;
                const PageObject *o = m_publication->object(targets.first());
                const int stop = key && m_canvas ? m_canvas->selectedFillStop() : -1;
                Ink::Colour was = Ink::Colour::none();
                if (o) {
                    if (stop >= 0 && stop < o->fill.stops.size())
                        was = o->fill.stops.at(stop).colour;
                    else
                        was = end ? o->fill.endColour() : o->fill.colour();
                }
                bool ok = false;
                const Ink::Colour chosen =
                    ColourDialogs::selectColour(this, was, m_publication, label, &ok);
                if (!ok)
                    return;
                editFill(label, [end, stop, chosen](Ink::Fill &fill) {
                    if (fill.isNone())
                        fill = Ink::Fill::solid(chosen);
                    else if (stop >= 0 && stop < fill.stops.size())
                        fill.stops[stop].colour = chosen;
                    else if (end)
                        fill.setEndColour(chosen);
                    else
                        fill.setColour(chosen);
                });
            });
        }
        if (label == QLatin1String("Tint")) {
            if (!spin)
                return false;
            spin->setRange(-100, 100);
            spin->setSuffix(QStringLiteral("%"));
            spin->setValue(fillOf().colour().tint);
            connect(spin, &QDoubleSpinBox::valueChanged, this, [editFill](double v) {
                editFill(QStringLiteral("Tint"), [v](Ink::Fill &fill) {
                    for (Ink::Stop &stop : fill.stops)
                        stop.colour = stop.colour.withTint(v);
                });
            });
            return true;
        }
        if (label == QLatin1String("Bitmap")) {
            if (!list)
                return false;
            list->setViewMode(QListView::IconMode);
            list->setIconSize(QSize(20, 20));
            for (const Pic::Texture &t : Pic::fillTextures()) {
                auto *item = new QListWidgetItem(QString(), list);
                const QImage image = Pic::fillTexture(t.key, QSize(20, 20));
                item->setIcon(QIcon(QPixmap::fromImage(image)));
                item->setToolTip(t.name);
                item->setData(Qt::UserRole, t.key);
            }
            connect(list, &QListWidget::itemClicked, this,
                    [editFill](QListWidgetItem *item) {
                        const QString key = item->data(Qt::UserRole).toString();
                        editFill(QStringLiteral("Bitmap Fill"), [key](Ink::Fill &fill) {
                            fill.type = Ink::FillType::Bitmap;
                            fill.bitmap = key;
                        });
                    });
            return true;
        }
        if (label == QLatin1String("Scale")) {
            if (!spin)
                return false;
            spin->setRange(10, 1000);
            spin->setSuffix(QStringLiteral("%"));
            spin->setValue(fillOf().scale);
            connect(spin, &QDoubleSpinBox::valueChanged, this, [editFill](double v) {
                editFill(QStringLiteral("Fill Scale"), [v](Ink::Fill &fill) { fill.scale = v; });
            });
            return true;
        }
        if (label == QLatin1String("Rotation")) {
            if (!spin)
                return false;
            spin->setRange(-360, 360);
            spin->setValue(fillOf().rotation);
            connect(spin, &QDoubleSpinBox::valueChanged, this, [editFill](double v) {
                editFill(QStringLiteral("Fill Rotation"),
                         [v](Ink::Fill &fill) { fill.rotation = v; });
            });
            return true;
        }
        if (label == QLatin1String("Repeat")) {
            if (!combo)
                return false;
            combo->addItem(QStringLiteral("None"), int(Ink::Repeat::None));
            combo->addItem(QStringLiteral("Tile"), int(Ink::Repeat::Tile));
            combo->addItem(QStringLiteral("Mirror"), int(Ink::Repeat::Mirror));
            combo->addItem(QStringLiteral("Pad"), int(Ink::Repeat::Pad));
            combo->setCurrentIndex(combo->findData(int(fillOf().repeat)));
            connect(combo, &QComboBox::currentIndexChanged, this, [combo, editFill] {
                const Ink::Repeat want = Ink::Repeat(combo->currentData().toInt());
                editFill(QStringLiteral("Fill Repeat"),
                         [want](Ink::Fill &fill) { fill.repeat = want; });
            });
            return true;
        }
        if (label == QLatin1String("Add Stop")) {
            return onClick([editFill] {
                editFill(QStringLiteral("Add Stop"),
                         [](Ink::Fill &fill) { fill.addStop(0.5); });
            });
        }
        if (label == QLatin1String("Delete Stop")) {
            return onClick([editFill] {
                editFill(QStringLiteral("Delete Stop"), [](Ink::Fill &fill) {
                    // The middle stop: the two ends cannot be removed, and the
                    // bar has no stop list to say which other one it meant.
                    if (fill.stops.size() > 2)
                        fill.removeStop(fill.stops.size() / 2);
                });
            });
        }
        if (label == QLatin1String("Reverse Gradient")) {
            return onClick([editFill] {
                editFill(QStringLiteral("Reverse Gradient"),
                         [](Ink::Fill &fill) { fill.reverse(); });
            });
        }
        if (label == QLatin1String("Reset Fill Path")) {
            return onClick([editFill] {
                editFill(QStringLiteral("Reset Fill Path"),
                         [](Ink::Fill &fill) { fill.path.clear(); });
            });
        }
        if (label == QLatin1String("Edit Fill")) {
            return onClick([this] {
                ColourDialogs::fill(this, m_publication, m_undo, colourTargets());
            });
        }
        if (label == QLatin1String("Swatches")) {
            return onClick([this] {
                if (QWidget *panel = m_panels.value(QStringLiteral("swatches")))
                    showPanel(panel);
            });
        }
        return false;
    }

    // --- §9.27 Transparency ---
    if (transparencyBar) {
        if (label == QLatin1String("Transparency Type")) {
            if (!combo)
                return false;
            for (Ink::FillType t : {Ink::FillType::None, Ink::FillType::Solid,
                                    Ink::FillType::Linear, Ink::FillType::Radial,
                                    Ink::FillType::Conical, Ink::FillType::Ellipse,
                                    Ink::FillType::Square, Ink::FillType::ThreeColour,
                                    Ink::FillType::FourColour, Ink::FillType::Plasma,
                                    Ink::FillType::Bitmap})
                combo->addItem(Ink::fillTypeName(t), int(t));
            combo->setCurrentIndex(combo->findData(int(transparencyOf().type)));
            connect(combo, &QComboBox::currentIndexChanged, this,
                    [combo, editTransparency] {
                        const Ink::FillType want = Ink::FillType(combo->currentData().toInt());
                        editTransparency(QStringLiteral("Transparency Type"),
                                         [want](Ink::Transparency &t) {
                                             const double from = t.opacity();
                                             const double to = t.endOpacity();
                                             const Ink::BlendMode blend = t.blend;
                                             if (want == Ink::FillType::None)
                                                 t = Ink::Transparency();
                                             else if (want == Ink::FillType::Solid)
                                                 t = Ink::Transparency::solid(from);
                                             else if (want == Ink::FillType::Bitmap)
                                                 t = Ink::Transparency::bitmapTransparency(
                                                     QStringLiteral("fade-down"));
                                             else
                                                 t = Ink::Transparency::gradient(want, from,
                                                                                 to);
                                             t.blend = blend;
                                         });
                    });
            return true;
        }
        if (label == QLatin1String("Opacity") || label == QLatin1String("Start Opacity")
            || label == QLatin1String("End Opacity")
            || label == QLatin1String("Key Opacity")) {
            if (!spin)
                return false;
            spin->setRange(0, 100);
            spin->setSuffix(QStringLiteral("%"));
            const bool end = label == QLatin1String("End Opacity");
            spin->setValue((end ? transparencyOf().endOpacity() : transparencyOf().opacity())
                           * 100);
            connect(spin, &QDoubleSpinBox::valueChanged, this,
                    [editTransparency, end, label](double v) {
                        editTransparency(label, [v, end](Ink::Transparency &t) {
                            if (t.type == Ink::FillType::None)
                                t = Ink::Transparency::solid(1.0);
                            if (end)
                                t.setEndOpacity(v / 100.0);
                            else
                                t.setOpacity(v / 100.0);
                        });
                    });
            return true;
        }
        if (label == QLatin1String("Bitmap")) {
            if (!list)
                return false;
            list->setViewMode(QListView::IconMode);
            list->setIconSize(QSize(20, 20));
            for (const Pic::Texture &t : Pic::transparencyTextures()) {
                auto *item = new QListWidgetItem(QString(), list);
                item->setIcon(QIcon(QPixmap::fromImage(
                    Pic::transparencyMask(t.key, QSize(20, 20)))));
                item->setToolTip(t.name);
                item->setData(Qt::UserRole, t.key);
            }
            connect(list, &QListWidget::itemClicked, this,
                    [editTransparency](QListWidgetItem *item) {
                        const QString key = item->data(Qt::UserRole).toString();
                        editTransparency(QStringLiteral("Transparency Bitmap"),
                                         [key](Ink::Transparency &t) {
                                             t.type = Ink::FillType::Bitmap;
                                             t.bitmap = key;
                                         });
                    });
            return true;
        }
        if (label == QLatin1String("Scale")) {
            if (!spin)
                return false;
            spin->setRange(10, 1000);
            spin->setSuffix(QStringLiteral("%"));
            spin->setValue(transparencyOf().scale);
            connect(spin, &QDoubleSpinBox::valueChanged, this,
                    [editTransparency](double v) {
                        editTransparency(QStringLiteral("Transparency Scale"),
                                         [v](Ink::Transparency &t) { t.scale = v; });
                    });
            return true;
        }
        if (label == QLatin1String("Rotation")) {
            if (!spin)
                return false;
            spin->setRange(-360, 360);
            spin->setValue(transparencyOf().rotation);
            connect(spin, &QDoubleSpinBox::valueChanged, this,
                    [editTransparency](double v) {
                        editTransparency(QStringLiteral("Transparency Rotation"),
                                         [v](Ink::Transparency &t) { t.rotation = v; });
                    });
            return true;
        }
        if (label == QLatin1String("Add Stop")) {
            return onClick([editTransparency] {
                editTransparency(QStringLiteral("Add Stop"),
                                 [](Ink::Transparency &t) { t.addStop(0.5); });
            });
        }
        if (label == QLatin1String("Delete Stop")) {
            return onClick([editTransparency] {
                editTransparency(QStringLiteral("Delete Stop"), [](Ink::Transparency &t) {
                    if (t.stops.size() > 2)
                        t.removeStop(t.stops.size() / 2);
                });
            });
        }
        if (label == QLatin1String("Reverse Transparency")) {
            return onClick([editTransparency] {
                editTransparency(QStringLiteral("Reverse Transparency"),
                                 [](Ink::Transparency &t) { t.reverse(); });
            });
        }
        if (label == QLatin1String("Remove Transparency")) {
            return onClick([editTransparency] {
                editTransparency(QStringLiteral("Remove Transparency"),
                                 [](Ink::Transparency &t) { t = Ink::Transparency(); });
            });
        }
        if (label == QLatin1String("Transparency Panel")) {
            return onClick([this] {
                if (QWidget *panel = m_panels.value(QStringLiteral("transparency")))
                    showPanel(panel);
            });
        }
        return false;
    }

    // --- §9.28 Shadow ---
    if (shadowBar) {
        const Doc::Effect current = one && one->effects.effect(Doc::EffectKind::DropShadow)
            ? *one->effects.effect(Doc::EffectKind::DropShadow)
            : Doc::Effect::defaults(Doc::EffectKind::DropShadow);
        if (label == QLatin1String("Shadow Kind")) {
            // A `radio` ×2 is one control with two values, and the control
            // vocabulary builds it as one checkable button (§1.1) — so the
            // two values are its two states: unchecked is Basic, checked is
            // Skewed, which is the order §9.28 lists them in.
            if (!button)
                return false;
            button->setCheckable(true);
            button->setChecked(current.skewed);
            button->setToolTip(Hints::tipFor(label));
            connect(button, &QToolButton::toggled, this, [editShadow](bool skewed) {
                editShadow(skewed ? QStringLiteral("Skewed Shadow")
                                  : QStringLiteral("Basic Shadow"),
                           [skewed](Doc::Effect &e) { e.skewed = skewed; });
            });
            return true;
        }
        if (label == QLatin1String("Colour")) {
            return onClick([this, editShadow, current] {
                bool ok = false;
                const Ink::Colour chosen =
                    ColourDialogs::selectColour(this, current.colour, m_publication,
                                                QStringLiteral("Shadow Colour"), &ok);
                if (!ok)
                    return;
                editShadow(QStringLiteral("Shadow Colour"),
                           [chosen](Doc::Effect &e) { e.colour = chosen; });
            });
        }
        if (label == QLatin1String("Opacity") || label == QLatin1String("Blur")
            || label == QLatin1String("Offset X") || label == QLatin1String("Offset Y")
            || label == QLatin1String("Scale X") || label == QLatin1String("Scale Y")
            || label == QLatin1String("Shear")) {
            if (!spin)
                return false;
            if (label == QLatin1String("Opacity")) {
                spin->setRange(0, 100);
                spin->setSuffix(QStringLiteral("%"));
                spin->setValue(current.opacity * 100);
            } else if (label == QLatin1String("Blur")) {
                spin->setRange(0, 200);
                spin->setSuffix(QStringLiteral(" pt"));
                spin->setValue(current.blur);
            } else if (label.startsWith(QLatin1String("Offset"))) {
                spin->setRange(-400, 400);
                spin->setValue(label.endsWith(QLatin1Char('X')) ? current.offsetX
                                                                : current.offsetY);
            } else if (label.startsWith(QLatin1String("Scale"))) {
                spin->setRange(10, 400);
                spin->setSuffix(QStringLiteral("%"));
                spin->setValue(label.endsWith(QLatin1Char('X')) ? current.scaleX
                                                                : current.scaleY);
            } else {
                spin->setRange(-89, 89);
                spin->setValue(current.shear);
            }
            connect(spin, &QDoubleSpinBox::valueChanged, this,
                    [editShadow, label](double v) {
                        editShadow(label, [label, v](Doc::Effect &e) {
                            if (label == QLatin1String("Opacity"))
                                e.opacity = v / 100.0;
                            else if (label == QLatin1String("Blur"))
                                e.blur = v;
                            else if (label == QLatin1String("Offset X"))
                                e.offsetX = v;
                            else if (label == QLatin1String("Offset Y"))
                                e.offsetY = v;
                            else if (label == QLatin1String("Scale X"))
                                e.scaleX = v;
                            else if (label == QLatin1String("Scale Y"))
                                e.scaleY = v;
                            else
                                e.shear = v;
                        });
                    });
            return true;
        }
        if (label == QLatin1String("Remove Shadow")) {
            return onClick([this] {
                applyEffectChange(QStringLiteral("Remove Shadow"), [](Doc::Effects &effects) {
                    effects.remove(Doc::EffectKind::DropShadow);
                });
            });
        }
        if (label == QLatin1String("Filter Effects")) {
            return onClick([this] {
                ColourDialogs::filterEffects(this, m_publication, m_undo, colourTargets());
            });
        }
        return false;
    }

    // --- §9.34 Instant 3D ---
    const Doc::Effects3D current = one ? one->effects.threeD : Doc::Effects3D();
    const auto edit3D = [this](const QString &name,
                               const std::function<void(Doc::Effects3D &)> &change) {
        applyEffectChange(name, [&change](Doc::Effects &effects) {
            change(effects.threeD);
            effects.threeD.instant = true;
        });
    };

    if (label == QLatin1String("Category")) {
        if (!combo)
            return false;
        for (const char *name : {"Bevel", "Lathe", "Lighting", "Material"})
            combo->addItem(QString::fromLatin1(name));
        // The bar's later zones follow the category, and the bar is rebuilt
        // when it changes — which is what §9.34 specifies.
        connect(combo, &QComboBox::currentIndexChanged, this,
                [this] { refreshContextToolbar(); });
        return true;
    }
    if (label == QLatin1String("Profile")) {
        if (!list)
            return false;
        list->setViewMode(QListView::IconMode);
        for (Doc::Bevel bevel : Doc::allBevels()) {
            auto *item = new QListWidgetItem(Doc::bevelName(bevel), list);
            item->setData(Qt::UserRole, int(bevel));
        }
        connect(list, &QListWidget::itemClicked, this, [edit3D](QListWidgetItem *item) {
            const Doc::Bevel bevel = Doc::Bevel(item->data(Qt::UserRole).toInt());
            edit3D(QStringLiteral("Bevel Profile"),
                   [bevel](Doc::Effects3D &e) { e.bevel = bevel; });
        });
        return true;
    }
    if (label == QLatin1String("Depth") || label == QLatin1String("Blur")
        || label == QLatin1String("Light 1 Angle")
        || label == QLatin1String("Light 1 Elevation") || label == QLatin1String("Ambient")
        || label == QLatin1String("Diffuse") || label == QLatin1String("Specular")
        || label == QLatin1String("Gloss")) {
        if (!spin)
            return false;
        if (label == QLatin1String("Depth")) {
            spin->setRange(0, 100);
            spin->setSuffix(QStringLiteral(" pt"));
            spin->setValue(current.depth);
        } else if (label == QLatin1String("Light 1 Angle")) {
            spin->setRange(0, 360);
            spin->setValue(current.effectiveLights().first().angle);
        } else if (label == QLatin1String("Light 1 Elevation")) {
            spin->setRange(0, 90);
            spin->setValue(current.effectiveLights().first().elevation);
        } else {
            spin->setRange(0, 100);
            spin->setSuffix(QStringLiteral("%"));
            if (label == QLatin1String("Blur"))
                spin->setValue(current.blur);
            else if (label == QLatin1String("Ambient"))
                spin->setValue(current.ambient * 100);
            else if (label == QLatin1String("Diffuse"))
                spin->setValue(current.diffuse * 100);
            else if (label == QLatin1String("Specular"))
                spin->setValue(current.specular * 100);
            else
                spin->setValue(current.gloss * 100);
        }
        connect(spin, &QDoubleSpinBox::valueChanged, this, [edit3D, label](double v) {
            edit3D(label, [label, v](Doc::Effects3D &e) {
                if (label == QLatin1String("Depth"))
                    e.depth = v;
                else if (label == QLatin1String("Blur"))
                    e.blur = v;
                else if (label == QLatin1String("Ambient"))
                    e.ambient = v / 100.0;
                else if (label == QLatin1String("Diffuse"))
                    e.diffuse = v / 100.0;
                else if (label == QLatin1String("Specular"))
                    e.specular = v / 100.0;
                else if (label == QLatin1String("Gloss"))
                    e.gloss = v / 100.0;
                else {
                    Doc::Light light = e.lights.isEmpty() ? Doc::Light() : e.lights.first();
                    if (label == QLatin1String("Light 1 Angle"))
                        light.angle = v;
                    else
                        light.elevation = v;
                    if (e.lights.isEmpty())
                        e.lights.append(light);
                    else
                        e.lights[0] = light;
                }
            });
        });
        return true;
    }
    if (label == QLatin1String("Light 1 Colour")) {
        return onClick([this, edit3D, current] {
            bool ok = false;
            const Ink::Colour chosen = ColourDialogs::selectColour(
                this, current.effectiveLights().first().colour, m_publication,
                QStringLiteral("Light Colour"), &ok);
            if (!ok)
                return;
            edit3D(QStringLiteral("Light Colour"), [chosen](Doc::Effects3D &e) {
                Doc::Light light = e.lights.isEmpty() ? Doc::Light() : e.lights.first();
                light.colour = chosen;
                if (e.lights.isEmpty())
                    e.lights.append(light);
                else
                    e.lights[0] = light;
            });
        });
    }
    if (label == QLatin1String("Add Light")) {
        return onClick([edit3D] {
            edit3D(QStringLiteral("Add Light"), [](Doc::Effects3D &e) {
                // Up to three, as §9.34 says. Each new one comes in opposite
                // the last, which is where a second light is useful.
                if (e.lights.size() >= 3)
                    return;
                Doc::Light light;
                const Doc::Light last = e.lights.isEmpty() ? Doc::Light() : e.lights.last();
                light.angle = std::fmod(last.angle + 180.0, 360.0);
                light.elevation = last.elevation;
                e.lights.append(light);
            });
        });
    }
    if (label == QLatin1String("Reset Defaults")) {
        return onClick([this] {
            applyEffectChange(QStringLiteral("Reset 3D"), [](Doc::Effects &effects) {
                const bool was = effects.threeD.instant;
                effects.threeD = Doc::Effects3D();
                effects.threeD.instant = was;
            });
        });
    }
    if (label == QLatin1String("Remove 3D")) {
        return onClick([this] {
            applyEffectChange(QStringLiteral("Remove 3D"), [](Doc::Effects &effects) {
                effects.threeD = Doc::Effects3D();
            });
            refreshContextToolbar();
        });
    }
    return false;
}
