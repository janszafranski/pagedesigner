#include "MainWindow.h"

#include "../IconLoader.h"
#include "../Tokens.h"
#include "../doc/PagcFile.h"
#include "../doc/PppImport.h"
#include "../doc/UndoStack.h"
#include "CanvasView.h"
#include "Dialogs.h"
#include "LayersPanel.h"
#include "PagesPanel.h"
#include "Ruler.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPdfDocument>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

using Doc::ObjectType;
using Doc::PageObject;

namespace {

constexpr int kMaxRecent = 10;

QString settingsRecentKey()
{
    return QStringLiteral("recentFiles");
}

/** The phase each parity section belongs to, so an action the window names but
 *  this phase does not implement can say when it arrives. The sections are the
 *  ones in docs/FEATURE-PARITY.md. */
QString phaseOfMenu(const QString &menuId, const QString &id)
{
    if (menuId == QLatin1String("text") || id.contains(QLatin1String("text-style"))
        || id.contains(QLatin1String("spell")) || id.contains(QLatin1String("story")))
        return QStringLiteral("P3");
    if (menuId == QLatin1String("table"))
        return QStringLiteral("P7");
    if (menuId == QLatin1String("arrange"))
        return QStringLiteral("P4");
    if (menuId == QLatin1String("format"))
        return QStringLiteral("P6");
    if (id.startsWith(QLatin1String("file.export")) || id.contains(QLatin1String("print"))
        || id.contains(QLatin1String("preflight")) || id.contains(QLatin1String("collect")))
        return QStringLiteral("P8");
    if (id.contains(QLatin1String("picture")) || id.contains(QLatin1String("qr-code"))
        || id.contains(QLatin1String("cutout")) || id.contains(QLatin1String("photo-filters")))
        return QStringLiteral("P5");
    if (id.contains(QLatin1String("master")) || id.contains(QLatin1String("layer"))
        || id.contains(QLatin1String("guide")) || id.contains(QLatin1String("grid"))
        || id.contains(QLatin1String("snap")))
        return QStringLiteral("P2");
    if (menuId == QLatin1String("help") || id.contains(QLatin1String("asset"))
        || id.contains(QLatin1String("template")) || id.contains(QLatin1String("startup")))
        return QStringLiteral("P9");
    return QStringLiteral("a later phase");
}

/** A real widget for a specified control. The control vocabulary is §1 of
 *  docs/UI-SPEC.md; this is the one place that turns a vocabulary token into a
 *  Qt widget, so every toolbar and every panel in the application is built out
 *  of the same set. */
QWidget *widgetForControl(const UiSpec::Control &c, QWidget *parent)
{
    const int fieldH = Tokens::px(QStringLiteral("field-h"), 22);

    const auto sized = [fieldH](QWidget *w, int width) {
        w->setFixedHeight(fieldH);
        if (width > 0)
            w->setFixedWidth(width);
        return w;
    };

    if (c.type == QLatin1String("sep")) {
        auto *line = new QFrame(parent);
        line->setFrameShape(QFrame::VLine);
        line->setFixedWidth(Tokens::px(QStringLiteral("sep"), 7));
        return line;
    }
    if (c.type == QLatin1String("label")) {
        auto *l = new QLabel(c.label, parent);
        l->setForegroundRole(QPalette::Mid);
        return l;
    }
    if (c.type == QLatin1String("check")) {
        auto *w = new QCheckBox(c.label, parent);
        return w;
    }
    if (c.type == QLatin1String("drop") || c.type == QLatin1String("combo")
        || c.type == QLatin1String("fontbox") || c.type == QLatin1String("stylebox")) {
        auto *w = new QComboBox(parent);
        w->setEditable(c.type != QLatin1String("drop"));
        w->setToolTip(c.label);
        const int width = c.type == QLatin1String("fontbox")
            ? Tokens::px(QStringLiteral("field-w-font"), 160)
            : (c.type == QLatin1String("stylebox")
                   ? Tokens::px(QStringLiteral("field-w-style"), 140)
                   : Tokens::px(QStringLiteral("field-w-wide"), 110));
        return sized(w, width);
    }
    if (c.type == QLatin1String("spin") || c.type == QLatin1String("slide")) {
        auto *w = new QDoubleSpinBox(parent);
        w->setRange(-100000, 100000);
        w->setDecimals(2);
        w->setToolTip(c.label);
        return sized(w, Tokens::px(QStringLiteral("field-w-num"), 72));
    }
    if (c.type == QLatin1String("text")) {
        auto *w = new QLineEdit(parent);
        w->setPlaceholderText(c.label);
        return sized(w, Tokens::px(QStringLiteral("field-w-wide"), 110));
    }
    if (c.type == QLatin1String("swatch")) {
        auto *w = new QToolButton(parent);
        w->setToolTip(c.label);
        const int s = Tokens::px(QStringLiteral("swatch"), 22);
        w->setFixedSize(s, s);
        return w;
    }
    if (c.type == QLatin1String("tree")) {
        auto *w = new QTreeWidget(parent);
        w->setHeaderHidden(true);
        w->setMinimumHeight(80);
        return w;
    }
    if (c.type == QLatin1String("grid") || c.type == QLatin1String("strip")
        || c.type == QLatin1String("gallery") || c.type == QLatin1String("sheet")) {
        auto *w = new QListWidget(parent);
        w->setViewMode(c.type == QLatin1String("strip") ? QListView::IconMode
                                                        : QListView::ListMode);
        w->setFlow(c.type == QLatin1String("strip") ? QListView::LeftToRight
                                                    : QListView::TopToBottom);
        w->setMinimumHeight(c.type == QLatin1String("strip") ? 72 : 80);
        w->setToolTip(c.label);
        return w;
    }

    // btn, tgl, split, radio, seg, anchor, curve, compound — all a button or a
    // run of them. A button is the honest default: it is what the user clicks.
    auto *w = new QToolButton(parent);
    w->setToolTip(c.label);
    w->setCheckable(c.type == QLatin1String("tgl") || c.type == QLatin1String("radio"));
    const int btn = Tokens::px(QStringLiteral("btn"), 26);
    w->setFixedSize(btn, btn);
    if (!c.icon.isEmpty()) {
        const QIcon icon = Icons::icon(c.icon);
        if (!icon.isNull()) {
            w->setIcon(icon);
            w->setIconSize(QSize(Tokens::px(QStringLiteral("icon"), 16),
                                 Tokens::px(QStringLiteral("icon"), 16)));
            return w;
        }
    }
    // No icon in the set: show the label's initial rather than an empty square.
    w->setText(c.label.left(1));
    return w;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setObjectName(QStringLiteral("MainWindow"));
    setMinimumSize(Tokens::px(QStringLiteral("window-min-w"), 960),
                   Tokens::px(QStringLiteral("window-min-h"), 640));

    buildCanvasArea();
    buildMenus();
    buildToolbars();
    buildContextToolbar();
    buildToolsRail();
    buildStudio();
    buildStatusBar();

    connectActions();
    markUnimplemented();

    adopt(Doc::Publication::createDefault(this));
    setTool(QStringLiteral("pointer"));
    refreshTitle();
    rebuildRecentMenu();
}

MainWindow::~MainWindow()
{
    // The publication, the undo stack and the canvas are children, so ~QObject
    // destroys them — and that runs *after* this body and after every member
    // of this class is already gone. QUndoStack emits indexChanged() as it is
    // cleared, which would reach refreshEditActions() and have it read an
    // m_actions that no longer exists. So the connections go first.
    for (QObject *child : findChildren<QObject *>())
        child->disconnect(this);
}

// ------------------------------------------------------------------ actions

QAction *MainWindow::action(const QString &id) const
{
    return m_actions.value(id);
}

QStringList MainWindow::actionIds() const
{
    QStringList out = m_actions.keys();
    out.sort();
    return out;
}

QAction *MainWindow::makeAction(const QString &id, const QString &label,
                                const QString &shortcut, const QString &icon)
{
    auto *a = new QAction(label, this);
    a->setObjectName(id);
    if (!shortcut.isEmpty())
        a->setShortcut(QKeySequence(shortcut));
    if (!icon.isEmpty()) {
        const QIcon loaded = Icons::icon(icon);
        if (!loaded.isNull())
            a->setIcon(loaded);
    }
    m_actions.insert(id, a);
    return a;
}

QString MainWindow::phaseFor(const QString &id) const
{
    return phaseOfMenu(id.section(QLatin1Char('.'), 0, 0), id);
}

QAction *MainWindow::actionForControl(const QString &label) const
{
    // The three toolbars and the menus are two views of one set of commands.
    // The specification names a toolbar control by its label and a menu item
    // by its id, so this table is where the two vocabularies meet — and it is
    // a table rather than a convention because "Publish PDF" is
    // `file.export.pdf` and no rule would guess that.
    static const QHash<QString, QString> byLabel = {
        {QStringLiteral("New"), QStringLiteral("file.new")},
        {QStringLiteral("Open"), QStringLiteral("file.open")},
        {QStringLiteral("Save"), QStringLiteral("file.save")},
        {QStringLiteral("Publication Setup"), QStringLiteral("file.publication-setup")},
        {QStringLiteral("Preflight Check"), QStringLiteral("file.preflight-check")},
        {QStringLiteral("Print/PDF Preview"), QStringLiteral("file.print-pdf-preview")},
        {QStringLiteral("Print"), QStringLiteral("file.print")},
        {QStringLiteral("Publish PDF"), QStringLiteral("file.export.pdf")},
        {QStringLiteral("Cut"), QStringLiteral("edit.cut")},
        {QStringLiteral("Copy"), QStringLiteral("edit.copy")},
        {QStringLiteral("Paste"), QStringLiteral("edit.paste")},
        {QStringLiteral("Undo"), QStringLiteral("edit.undo")},
        {QStringLiteral("Redo"), QStringLiteral("edit.redo")},
        {QStringLiteral("Zoom Out"), QStringLiteral("view.zoom-out")},
        {QStringLiteral("Zoom In"), QStringLiteral("view.zoom-in")},
        {QStringLiteral("Fit Page"), QStringLiteral("view.fit-page")},
        {QStringLiteral("Studio"), QStringLiteral("view.studio")},
        {QStringLiteral("Filter Effects"), QStringLiteral("format.filter-effects")},
        {QStringLiteral("Text Wrap"), QStringLiteral("format.text-wrap")},
        {QStringLiteral("Bring to Front"), QStringLiteral("arrange.bring-to-front")},
        {QStringLiteral("Forward One"), QStringLiteral("arrange.forward-one")},
        {QStringLiteral("Back One"), QStringLiteral("arrange.back-one")},
        {QStringLiteral("Send to Back"), QStringLiteral("arrange.send-to-back")},
        {QStringLiteral("Group"), QStringLiteral("arrange.group")},
        {QStringLiteral("Ungroup"), QStringLiteral("arrange.ungroup")},
        {QStringLiteral("Lock Object"), QStringLiteral("arrange.lock-object")},
    };
    const QString id = byLabel.value(label);
    return id.isEmpty() ? nullptr : m_actions.value(id);
}

// ------------------------------------------------------------------- menus

void MainWindow::buildMenus()
{
    menuBar()->setFixedHeight(Tokens::px(QStringLiteral("region-menubar"), 24));

    // Recursive, because the specification nests submenus to two levels and
    // writing them out would be the hard-coding this whole design avoids.
    std::function<void(QMenu *, const QVector<UiSpec::MenuItem> &, const QString &)> fill;
    fill = [&](QMenu *menu, const QVector<UiSpec::MenuItem> &items, const QString &prefix) {
        for (const UiSpec::MenuItem &item : items) {
            if (item.kind == QLatin1String("sep")) {
                menu->addSeparator();
                continue;
            }
            const QString id = prefix + QLatin1Char('.') + item.id;
            if (item.kind == QLatin1String("submenu")) {
                QMenu *sub = menu->addMenu(item.label);
                sub->setObjectName(id);
                // A submenu is addressable too: `file.open-recent` is filled
                // in at run time, and the test that proves the window covers
                // the specification asks for every id, submenus included.
                m_actions.insert(id, sub->menuAction());
                fill(sub, item.items, id);
                if (item.items.isEmpty()) {
                    // No items and nothing filling them in: an empty menu that
                    // cannot be opened says so more clearly than one that
                    // opens on nothing.
                    sub->setEnabled(false);
                }
                continue;
            }
            menu->addAction(makeAction(id, item.label, item.shortcut, QString()));
        }
    };

    for (const UiSpec::Menu &m : UiSpec::menus()) {
        QMenu *menu = menuBar()->addMenu(m.label);
        menu->setObjectName(m.id);
        fill(menu, m.items, m.id);
    }
}

// ---------------------------------------------------------------- toolbars

void MainWindow::buildToolbars()
{
    const int h = Tokens::px(QStringLiteral("region-toolbar"), 32);
    const int icon = Tokens::px(QStringLiteral("icon"), 16);

    // `phaseKey` is what an unimplemented control's tooltip is dated from:
    // the Attributes bar is colour and effects (section H, P6), the Arrange
    // bar is objects (section I, P4), and the Standard bar is mixed enough
    // that each control is dated from its own label.
    const auto build = [&](const QString &name, const QString &title,
                           const QString &phaseKey,
                           const QVector<UiSpec::Control> &controls) {
        auto *bar = new QToolBar(title, this);
        bar->setObjectName(name);
        bar->setMovable(false);
        bar->setFixedHeight(h);
        bar->setIconSize(QSize(icon, icon));
        for (const UiSpec::Control &c : controls) {
            if (c.separator) {
                bar->addSeparator();
                continue;
            }
            auto *w = widgetForControl(c, bar);
            w->setObjectName(name + QLatin1Char(':') + c.label);
            if (!c.shortcut.isEmpty())
                w->setToolTip(QStringLiteral("%1 (%2)").arg(c.label, c.shortcut));

            // A toolbar button that is the same command as a menu item takes
            // that item's QAction rather than a second connection, so the
            // button follows the menu's enabled state and its tooltip for free
            // — including the "— P7" an unimplemented command carries.
            auto *button = qobject_cast<QToolButton *>(w);
            QAction *a = actionForControl(c.label);
            if (a && button) {
                // The menu's actions carry no icon of their own — a menu shows
                // words. Give it this control's before adopting it, or the
                // button comes out blank.
                if (a->icon().isNull() && !c.icon.isEmpty())
                    a->setIcon(Icons::icon(c.icon));
                button->setDefaultAction(a);
                button->setFixedSize(Tokens::px(QStringLiteral("btn"), 26),
                                     Tokens::px(QStringLiteral("btn"), 26));
            } else {
                // A control this phase has nothing behind is shown and
                // disabled, with the phase that brings it — the same rule the
                // menus follow. A live-looking control that does nothing is
                // worse than one that says it is not ready.
                w->setEnabled(false);
                w->setToolTip(QStringLiteral("%1 — %2")
                                  .arg(c.label,
                                       phaseFor(phaseKey.isEmpty()
                                                    ? c.label.toLower()
                                                    : phaseKey + QLatin1Char('.')
                                                        + c.label.toLower())));
            }
            bar->addWidget(w);
        }
        return bar;
    };

    m_standardBar = build(QStringLiteral("standardToolbar"), QStringLiteral("Standard"),
                          QString(), UiSpec::standardToolbar());
    addToolBar(Qt::TopToolBarArea, m_standardBar);
    addToolBarBreak(Qt::TopToolBarArea);

    // The specification puts Attributes and Arrange on one row, Attributes
    // left and Arrange right (§2's note on the region table).
    m_attributesBar = build(QStringLiteral("attributesToolbar"), QStringLiteral("Attributes"),
                            QStringLiteral("format"), UiSpec::attributesToolbar());
    addToolBar(Qt::TopToolBarArea, m_attributesBar);
    m_arrangeBar = build(QStringLiteral("arrangeToolbar"), QStringLiteral("Arrange"),
                         QStringLiteral("arrange"), UiSpec::arrangeToolbar());
    addToolBar(Qt::TopToolBarArea, m_arrangeBar);
}

void MainWindow::buildContextToolbar()
{
    addToolBarBreak(Qt::TopToolBarArea);
    m_contextBar = new QToolBar(QStringLiteral("Context"), this);
    m_contextBar->setObjectName(QStringLiteral("contextToolbar"));
    m_contextBar->setMovable(false);
    m_contextBar->setFixedHeight(Tokens::px(QStringLiteral("region-context"), 32));
    m_contextBar->setIconSize(QSize(Tokens::px(QStringLiteral("icon"), 16),
                                    Tokens::px(QStringLiteral("icon"), 16)));
    // Never hidden: it is the primary control surface (§2).
    m_contextBar->toggleViewAction()->setEnabled(false);
    addToolBar(Qt::TopToolBarArea, m_contextBar);
}

void MainWindow::refreshContextToolbar()
{
    if (!m_contextBar)
        return;
    m_contextBar->clear();

    QString id = m_tool;
    if (m_tool == QLatin1String("pointer")) {
        // §9's pointer rows are per selection state: nothing selected is the
        // publication's own bar, one object and several have their own. On a
        // master page the nothing-selected bar is §9.35's instead.
        const int selected = m_canvas ? m_canvas->selection().size() : 0;
        if (selected == 0) {
            id = m_publication && m_publication->isEditingMaster()
                ? QStringLiteral("master-page-nothing-selected-editing-a-master")
                : QStringLiteral("pages-nothing-selected");
        } else if (selected == 1) {
            id = QStringLiteral("pointer-one-object-selected");
        } else {
            id = QStringLiteral("pointer-several-objects-selected");
        }
    }

    const UiSpec::ContextToolbar *row = UiSpec::contextToolbarFor(id);
    if (!row)
        row = UiSpec::contextToolbarFor(QStringLiteral("pages-nothing-selected"));
    if (!row)
        return;

    for (const UiSpec::Control &c : row->controls) {
        if (c.separator) {
            m_contextBar->addSeparator();
            continue;
        }
        QWidget *w = widgetForControl(c, m_contextBar);
        w->setObjectName(QStringLiteral("context:%1").arg(c.label));
        // Wired per phase, as each section is built: a control with nothing
        // behind it is shown and disabled rather than present and inert.
        if (!wireContextControl(row->id, c.label, w))
            w->setEnabled(false);
        m_contextBar->addWidget(w);
    }
    m_contextBar->setWindowTitle(row->title);
}

bool MainWindow::wireContextControl(const QString &rowId, const QString &label,
                                    QWidget *widget)
{
    if (!m_publication || !m_undo || !m_canvas)
        return false;

    const auto asButton = [widget] { return qobject_cast<QToolButton *>(widget); };
    const auto asCombo = [widget] { return qobject_cast<QComboBox *>(widget); };
    const auto asSpin = [widget] { return qobject_cast<QDoubleSpinBox *>(widget); };

    // A plain button: one click, one command.
    const auto button = [&](auto &&handler) {
        QToolButton *b = asButton();
        if (!b)
            return false;
        connect(b, &QToolButton::clicked, this, handler);
        return true;
    };
    // A toggle bound to one of the canvas's view options.
    const auto optionToggle = [&](const QString &option) {
        QToolButton *b = asButton();
        if (!b)
            return false;
        b->setCheckable(true);
        b->setChecked(m_canvas->viewOption(option));
        connect(b, &QToolButton::toggled, this, [this, option](bool on) {
            m_canvas->setViewOption(option, on);
            refreshViewActions();
        });
        return true;
    };

    // --- §9.1, the publication's own bar ---
    if (rowId == QLatin1String("pages-nothing-selected")) {
        if (label == QLatin1String("Publication Setup"))
            return button([this] { publicationSetupDialog(); });
        if (label == QLatin1String("Layout Guides")) {
            return button([this] {
                if (Dialogs::layoutGuides(this, m_publication, m_undo))
                    refreshStatusBar();
            });
        }
        if (label == QLatin1String("Dot Grid"))
            return optionToggle(QStringLiteral("dot-grid"));
        if (label == QLatin1String("Baseline Grid"))
            return optionToggle(QStringLiteral("baseline-grid"));
        if (label == QLatin1String("Snapping"))
            return optionToggle(QStringLiteral("snapping"));
        if (label == QLatin1String("Master Pages")) {
            return button([this] { showPanel(m_panels.value(QStringLiteral("pages"))); });
        }
        if (label == QLatin1String("Paper Size")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            c->addItem(QStringLiteral("Custom"), QString());
            for (const Doc::Impose::Stock &s : Doc::Impose::paperSizes())
                c->addItem(s.name, s.id);
            c->setCurrentIndex(qMax(0, c->findData(m_publication->setup().stockId)));
            connect(c, &QComboBox::activated, this, [this, c](int index) {
                const Doc::Impose::Stock *s =
                    Doc::Impose::stock(c->itemData(index).toString());
                if (!s)
                    return;
                Doc::PageSetup setup = m_publication->setup();
                const bool landscape = setup.isLandscape();
                setup.applyStock(*s, landscape);
                m_undo->begin();
                m_publication->setSetup(setup);
                m_undo->commit(QStringLiteral("Paper Size"));
                m_undo->breakMerge();
                m_canvas->zoomToFitPage();
            });
            return true;
        }
        if (label == QLatin1String("Publication Orientation")
            || label == QLatin1String("Page Orientation")) {
            // One button that turns the page, which is what the split control
            // amounts to until the flyout arrives with its phase.
            return button([this] {
                Doc::PageSetup setup = m_publication->setup();
                setup.setLandscape(!setup.isLandscape());
                m_undo->begin();
                m_publication->setSetup(setup);
                m_undo->commit(QStringLiteral("Page Orientation"));
                m_undo->breakMerge();
                m_canvas->zoomToFitPage();
            });
        }
        if (label == QLatin1String("Measurement Unit")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            for (Units::Unit u : Units::all())
                c->addItem(Units::name(u), int(u));
            c->setCurrentIndex(c->findData(int(m_publication->unit())));
            connect(c, &QComboBox::activated, this, [this, c](int index) {
                m_undo->begin();
                m_publication->setUnit(Units::Unit(c->itemData(index).toInt()));
                m_undo->commit(QStringLiteral("Change Measurement Unit"));
                m_undo->breakMerge();
                m_hRuler->update();
                m_vRuler->update();
                refreshStatusBar();
            });
            return true;
        }
        if (label == QLatin1String("Edit Master Page")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            for (const Doc::Master &m : m_publication->masters())
                c->addItem(m.name, m.id);
            const Doc::Master *current =
                m_publication->masterForPage(m_publication->currentPageIndex());
            if (current)
                c->setCurrentIndex(c->findData(current->id));
            connect(c, &QComboBox::activated, this,
                    [this, c](int index) { editMaster(c->itemData(index).toString()); });
            return true;
        }
        if (label == QLatin1String("Assign Master")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            c->addItem(QStringLiteral("None"), QString());
            for (const Doc::Master &m : m_publication->masters())
                c->addItem(m.name, m.id);
            const Doc::Master *current =
                m_publication->masterForPage(m_publication->currentPageIndex());
            c->setCurrentIndex(c->findData(current ? current->id : QString()));
            connect(c, &QComboBox::activated, this, [this, c](int index) {
                // The current spread, so assigning on a facing-pages layout
                // does both pages — which is what §9.1 control 13 specifies.
                QVector<int> pages = m_publication->spreadFor(
                    m_publication->currentPageIndex());
                if (pages.isEmpty())
                    pages.append(m_publication->currentPageIndex());
                m_undo->begin();
                m_publication->assignMaster(pages, c->itemData(index).toString());
                m_undo->commit(QStringLiteral("Assign Master"));
                m_undo->breakMerge();
                refreshStatusBar();
            });
            return true;
        }
        return false;
    }

    // --- §9.8, the Guide tool ---
    if (rowId == QLatin1String("guide")) {
        const QStringList selected = m_canvas->guideSelection();
        const Doc::Guide *one =
            selected.size() == 1 ? m_publication->guide(selected.first()) : nullptr;

        if (label == QLatin1String("Guides")) {
            if (auto *l = qobject_cast<QLabel *>(widget)) {
                l->setText(selected.isEmpty()
                               ? QStringLiteral("No guide selected")
                               : QStringLiteral("%1 guide%2 selected")
                                     .arg(selected.size())
                                     .arg(selected.size() == 1 ? QString()
                                                               : QStringLiteral("s")));
                return true;
            }
            return false;
        }
        if (label == QLatin1String("Position")) {
            QDoubleSpinBox *spin = asSpin();
            if (!spin)
                return false;
            const Units::Unit unit = m_publication->unit();
            spin->setDecimals(Units::decimals(unit) + 1);
            spin->setSuffix(QStringLiteral(" ") + Units::suffix(unit));
            spin->setRange(-100000, 100000);
            if (!one)
                return false;
            spin->setValue(Units::fromPoints(one->position, unit));
            const QString id = one->id;
            connect(spin, &QDoubleSpinBox::editingFinished, this, [this, spin, id, unit] {
                m_undo->begin();
                m_publication->moveGuide(id, Units::pointsFrom(spin->value(), unit));
                m_undo->commit(QStringLiteral("Move Guide"));
                m_undo->breakMerge();
            });
            return true;
        }
        if (label == QLatin1String("New Horizontal Guide"))
            return button([this] { m_canvas->newGuide(Qt::Horizontal); });
        if (label == QLatin1String("New Vertical Guide"))
            return button([this] { m_canvas->newGuide(Qt::Vertical); });
        if (label == QLatin1String("Duplicate Guide")) {
            if (selected.isEmpty())
                return false;
            return button([this] { m_canvas->duplicateSelectedGuides(); });
        }
        if (label == QLatin1String("Delete Guide")) {
            if (selected.isEmpty())
                return false;
            return button([this] { m_canvas->deleteSelectedGuides(); });
        }
        if (label == QLatin1String("Space Evenly")) {
            if (selected.size() < 3)
                return false;
            return button([this, selected] {
                m_undo->begin();
                m_publication->distributeGuides(selected);
                m_undo->commit(QStringLiteral("Space Guides Evenly"));
                m_undo->breakMerge();
            });
        }
        if (label == QLatin1String("Sticky")) {
            if (!one)
                return false;
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(one->sticky);
            const QString id = one->id;
            connect(b, &QToolButton::toggled, this, [this, id](bool on) {
                m_undo->begin();
                m_publication->setGuideSticky(id, on);
                m_undo->commit(QStringLiteral("Sticky Guide"));
                m_undo->breakMerge();
            });
            return true;
        }
        if (label == QLatin1String("Lock Guides")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(m_publication->guidesLocked());
            connect(b, &QToolButton::toggled, this, [this](bool on) {
                m_publication->setGuidesLocked(on);
                refreshViewActions();
            });
            return true;
        }
        if (label == QLatin1String("Copy to Page")) {
            if (selected.isEmpty())
                return false;
            QComboBox *c = asCombo();
            if (!c)
                return false;
            c->addItem(QStringLiteral("Copy to…"), QVariant());
            for (int i = 0; i < m_publication->pageCount(); ++i) {
                c->addItem(QStringLiteral("Page %1").arg(m_publication->pageNumberText(i)),
                           i);
            }
            for (const Doc::Master &m : m_publication->masters())
                c->addItem(m.name, m.id);
            connect(c, &QComboBox::activated, this, [this, c, selected](int index) {
                const QVariant data = c->itemData(index);
                if (!data.isValid())
                    return;
                m_undo->begin();
                if (data.typeId() == QMetaType::Int)
                    m_publication->copyGuidesTo(selected, data.toInt());
                else
                    m_publication->copyGuidesTo(selected, -1, data.toString());
                m_undo->commit(QStringLiteral("Copy Guides to Page"));
                m_undo->breakMerge();
            });
            return true;
        }
        if (label == QLatin1String("Show Ruler Guides"))
            return optionToggle(QStringLiteral("ruler-guides"));
        if (label == QLatin1String("Show Margin Guides"))
            return optionToggle(QStringLiteral("margin-guides"));
        if (label == QLatin1String("Show Row and Column Guides"))
            return optionToggle(QStringLiteral("row-and-column-guides"));
        if (label == QLatin1String("Show Bleed Guides"))
            return optionToggle(QStringLiteral("bleed-guides"));
        if (label == QLatin1String("Layout Guides")) {
            return button([this] {
                if (Dialogs::layoutGuides(this, m_publication, m_undo))
                    refreshStatusBar();
            });
        }
        return false;
    }

    // --- §9.35, a master page being edited ---
    if (rowId == QLatin1String("master-page-nothing-selected-editing-a-master")) {
        const QString editing = m_publication->editingMaster();
        if (label == QLatin1String("Master")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            for (const Doc::Master &m : m_publication->masters())
                c->addItem(m.name, m.id);
            c->setCurrentIndex(c->findData(editing));
            // Editable: this is where a master is renamed (§9.35 control 1).
            connect(c, &QComboBox::activated, this,
                    [this, c](int index) { editMaster(c->itemData(index).toString()); });
            connect(c->lineEdit(), &QLineEdit::editingFinished, this, [this, c, editing] {
                if (c->currentText().isEmpty())
                    return;
                m_undo->begin();
                m_publication->setMasterName(editing, c->currentText());
                m_undo->commit(QStringLiteral("Rename Master Page"));
                m_undo->breakMerge();
            });
            return true;
        }
        if (label == QLatin1String("Dual Master")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            const Doc::Master *m = m_publication->master(editing);
            b->setCheckable(true);
            b->setChecked(m && m->dual);
            connect(b, &QToolButton::toggled, this, [this, editing](bool on) {
                m_undo->begin();
                m_publication->setMasterDual(editing, on);
                m_undo->commit(QStringLiteral("Dual Master Page"));
                m_undo->breakMerge();
            });
            return true;
        }
        if (label == QLatin1String("New Master")) {
            return button([this] {
                m_undo->begin();
                const QString id = m_publication->addMaster();
                m_undo->commit(QStringLiteral("New Master Page"));
                m_undo->breakMerge();
                editMaster(id);
            });
        }
        if (label == QLatin1String("Duplicate Master")) {
            return button([this, editing] {
                m_undo->begin();
                const QString id = m_publication->duplicateMaster(editing);
                m_undo->commit(QStringLiteral("Duplicate Master Page"));
                m_undo->breakMerge();
                editMaster(id);
            });
        }
        if (label == QLatin1String("Delete Master")) {
            if (m_publication->masters().size() <= 1)
                return false;
            return button([this, editing] {
                m_undo->begin();
                m_publication->removeMaster(editing);
                m_undo->commit(QStringLiteral("Delete Master Page"));
                m_undo->breakMerge();
                editMaster(QString());
            });
        }
        if (label == QLatin1String("Assign to Pages")) {
            return button([this, editing] {
                // Every page the Pages panel has selected, in one operation —
                // X9's bulk assignment (`X9` p. 10).
                QVector<int> pages;
                if (m_pagesPanel)
                    pages = m_pagesPanel->selectedPages();
                if (pages.isEmpty())
                    pages.append(m_publication->currentPageIndex());
                m_undo->begin();
                m_publication->assignMaster(pages, editing);
                m_undo->commit(QStringLiteral("Assign Master to Pages"));
                m_undo->breakMerge();
                showHint(QStringLiteral("Assigned to %1 page%2.")
                             .arg(pages.size())
                             .arg(pages.size() == 1 ? QString() : QStringLiteral("s")));
            });
        }
        if (label == QLatin1String("Swap Out Master")) {
            QComboBox *c = asCombo();
            if (c) {
                c->addItem(QStringLiteral("Replace with…"), QString());
                for (const Doc::Master &m : m_publication->masters()) {
                    if (m.id != editing)
                        c->addItem(m.name, m.id);
                }
                connect(c, &QComboBox::activated, this, [this, c, editing](int index) {
                    const QString with = c->itemData(index).toString();
                    if (with.isEmpty())
                        return;
                    m_undo->begin();
                    const int changed = m_publication->swapMaster(editing, with);
                    m_undo->commit(QStringLiteral("Swap Out Master Page"));
                    m_undo->breakMerge();
                    showHint(QStringLiteral("Replaced on %1 page%2.")
                                 .arg(changed)
                                 .arg(changed == 1 ? QString() : QStringLiteral("s")));
                    editMaster(with);
                });
                return true;
            }
            return button([this, editing] {
                // Nowhere to choose from: swap for the next master along,
                // which is the only unambiguous reading of one button.
                const QVector<Doc::Master> &masters = m_publication->masters();
                if (masters.size() < 2)
                    return;
                const int at = m_publication->indexOfMaster(editing);
                const QString with = masters.at((at + 1) % masters.size()).id;
                m_undo->begin();
                m_publication->swapMaster(editing, with);
                m_undo->commit(QStringLiteral("Swap Out Master Page"));
                m_undo->breakMerge();
                editMaster(with);
            });
        }
        if (label == QLatin1String("Add Additional Master")) {
            return button([this, editing] {
                QVector<int> pages;
                if (m_pagesPanel)
                    pages = m_pagesPanel->selectedPages();
                if (pages.isEmpty())
                    pages.append(m_publication->currentPageIndex());
                m_undo->begin();
                m_publication->addMasterToPages(pages, editing);
                m_undo->commit(QStringLiteral("Add Additional Master Page"));
                m_undo->breakMerge();
                showHint(QStringLiteral("Added under the masters %1 page%2 already had.")
                             .arg(pages.size())
                             .arg(pages.size() == 1 ? QString() : QStringLiteral("s")));
            });
        }
        if (label == QLatin1String("Layout Guides")) {
            return button([this] { Dialogs::layoutGuides(this, m_publication, m_undo); });
        }
        if (label == QLatin1String("Pages Panel"))
            return button([this] { showPanel(m_panels.value(QStringLiteral("pages"))); });
        if (label == QLatin1String("Return to Page"))
            return button([this] { editMaster(QString()); });
        return false;
    }

    return false;
}

// ---------------------------------------------------------------- tools rail

void MainWindow::buildToolsRail()
{
    m_toolsRail = new QToolBar(QStringLiteral("Tools"), this);
    m_toolsRail->setObjectName(QStringLiteral("toolsRail"));
    m_toolsRail->setOrientation(Qt::Vertical);
    m_toolsRail->setMovable(false);
    m_toolsRail->setFixedWidth(Tokens::px(QStringLiteral("region-tools"), 34));
    m_toolsRail->setIconSize(QSize(Tokens::px(QStringLiteral("icon"), 16),
                                   Tokens::px(QStringLiteral("icon"), 16)));

    // The tools this phase implements. The rest are on the rail — the rail is
    // the specified rail — but disabled with the phase that brings them.
    static const QSet<QString> implemented = {
        QStringLiteral("pointer"),       QStringLiteral("pan"),
        QStringLiteral("zoom"),          QStringLiteral("guide"),
        QStringLiteral("frame-text"),
        QStringLiteral("artistic-text"), QStringLiteral("smart-shapes"),
        QStringLiteral("rectangle"),     QStringLiteral("ellipse"),
        QStringLiteral("pencil"),        QStringLiteral("straight-line"),
        QStringLiteral("picture-frame"), QStringLiteral("rectangle-frame"),
    };

    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.separator) {
            m_toolsRail->addSeparator();
            continue;
        }
        auto *b = new QToolButton(m_toolsRail);
        b->setObjectName(QStringLiteral("tool:%1").arg(slot.id));
        b->setCheckable(true);
        b->setAutoRaise(true);
        const int btn = Tokens::px(QStringLiteral("btn"), 26);
        b->setFixedSize(btn, btn);
        const QIcon icon = Icons::icon(slot.icon);
        if (icon.isNull())
            b->setText(slot.label.left(1));
        else
            b->setIcon(icon);

        QString tip = slot.label;
        if (!slot.key.isEmpty())
            tip += QStringLiteral(" (%1)").arg(slot.key);
        b->setToolTip(tip);
        b->setStatusTip(UiSpec::toolHint(slot.id));

        if (slot.flyout && !slot.members.isEmpty()) {
            auto *menu = new QMenu(b);
            for (const UiSpec::ToolMember &m : slot.members) {
                auto *a = menu->addAction(Icons::icon(m.icon), m.label);
                const QString memberId = m.id;
                a->setEnabled(implemented.contains(memberId));
                connect(a, &QAction::triggered, this, [this, memberId] { setTool(memberId); });
            }
            b->setMenu(menu);
            b->setPopupMode(QToolButton::DelayedPopup);
        }

        const QString id = slot.id;
        b->setEnabled(implemented.contains(id)
                      || std::any_of(slot.members.cbegin(), slot.members.cend(),
                                     [](const UiSpec::ToolMember &m) {
                                         return implemented.contains(m.id);
                                     }));
        if (!b->isEnabled())
            b->setToolTip(QStringLiteral("%1 — %2").arg(tip, phaseFor(id)));

        connect(b, &QToolButton::clicked, this, [this, id] { setTool(id); });
        if (!slot.key.isEmpty()) {
            auto *shortcut = new QAction(this);
            shortcut->setShortcut(QKeySequence(slot.key));
            shortcut->setEnabled(b->isEnabled());
            connect(shortcut, &QAction::triggered, this, [this, id] { setTool(id); });
            addAction(shortcut);
        }

        m_toolButtons.insert(slot.id, b);
        m_toolsRail->addWidget(b);
    }

    addToolBar(Qt::LeftToolBarArea, m_toolsRail);
}

void MainWindow::setTool(const QString &id)
{
    // The rail's id and the canvas's tool are not the same vocabulary: the rail
    // names a slot or one of its flyout members ("ellipse"), the canvas names
    // a behaviour ("smart-shapes" drawing an ellipse). This is the one place
    // the two are mapped.
    m_tool = id;
    QString canvasTool = id;
    ObjectType shape = ObjectType::Rectangle;

    if (id == QLatin1String("smart-shapes") || id == QLatin1String("rectangle")) {
        canvasTool = QStringLiteral("smart-shapes");
    } else if (id == QLatin1String("ellipse")) {
        canvasTool = QStringLiteral("smart-shapes");
        shape = ObjectType::Ellipse;
    } else if (id == QLatin1String("pencil") || id == QLatin1String("straight-line")) {
        canvasTool = QStringLiteral("straight-line");
    } else if (id == QLatin1String("picture-frame")
               || id == QLatin1String("rectangle-frame")) {
        canvasTool = QStringLiteral("picture-frame");
    }

    if (m_canvas) {
        m_canvas->setShapeKind(shape);
        m_canvas->setTool(canvasTool);
    }

    const UiSpec::ToolSlot *slot = UiSpec::slotForTool(id);
    for (auto it = m_toolButtons.cbegin(); it != m_toolButtons.cend(); ++it)
        it.value()->setChecked(slot && slot->id == it.key());

    refreshContextToolbar();
    refreshStatusBar();
    const QString hint = UiSpec::toolHint(id);
    showHint(hint.isEmpty() && slot ? UiSpec::toolHint(slot->id) : hint);
}

// -------------------------------------------------------------- studio dock

void MainWindow::buildStudio()
{
    // One dock per specified group, each a tab bar of its panels, in the order
    // §11 lists them (§12's docking rules).
    for (const UiSpec::DockGroup &group : UiSpec::dockGroups()) {
        auto *dock = new QDockWidget(group.group, this);
        dock->setObjectName(QStringLiteral("studio:%1").arg(group.group));
        dock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
        dock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable
                          | QDockWidget::DockWidgetClosable);

        auto *tabs = new QTabWidget(dock);
        tabs->setTabPosition(QTabWidget::North);
        tabs->setDocumentMode(true);

        for (const QString &name : group.tabs) {
            const UiSpec::Panel *panel = UiSpec::panel(name);

            // The panels this phase owns are real widgets rather than the
            // specification's controls built and disabled. Everything else in
            // the Studio is still the specified panel, inert until its phase.
            QWidget *built = nullptr;
            if (name == QLatin1String("Pages")) {
                m_pagesPanel = new PagesPanel(tabs);
                connect(m_pagesPanel, &PagesPanel::publicationSetupRequested, this,
                        [this] { publicationSetupDialog(); });
                connect(m_pagesPanel, &PagesPanel::pageManagerRequested, this, [this] {
                    Dialogs::pageManager(this, m_publication, m_undo);
                });
                connect(m_pagesPanel, &PagesPanel::masterEditRequested, this,
                        [this](const QString &id) { editMaster(id); });
                built = m_pagesPanel;
            } else if (name == QLatin1String("Layers")) {
                m_layersPanel = new LayersPanel(tabs);
                built = m_layersPanel;
            }
            if (built) {
                const int index = tabs->addTab(built, name);
                if (panel && !panel->tabIcon.isEmpty()) {
                    const QIcon icon = Icons::icon(panel->tabIcon);
                    if (!icon.isNull())
                        tabs->setTabIcon(index, icon);
                }
                m_panels.insert(panel ? panel->id : name.toLower(), built);
                continue;
            }

            auto *page = new QWidget(tabs);
            auto *layout = new QVBoxLayout(page);
            const int pad = Tokens::px(QStringLiteral("space-4"), 8);
            layout->setContentsMargins(pad, pad, pad, pad);
            layout->setSpacing(Tokens::px(QStringLiteral("space-3"), 6));

            if (panel) {
                for (const UiSpec::Control &c : panel->controls) {
                    QWidget *w = widgetForControl(c, page);
                    w->setObjectName(QStringLiteral("panel:%1:%2").arg(panel->id, c.label));
                    if (c.type != QLatin1String("sep") && c.type != QLatin1String("label")) {
                        auto *row = new QWidget(page);
                        auto *rowLayout = new QHBoxLayout(row);
                        rowLayout->setContentsMargins(0, 0, 0, 0);
                        rowLayout->setSpacing(Tokens::px(QStringLiteral("space-2"), 4));
                        auto *label = new QLabel(c.label, row);
                        label->setMinimumWidth(80);
                        rowLayout->addWidget(label);
                        rowLayout->addWidget(w, 1);
                        layout->addWidget(row);
                    } else {
                        layout->addWidget(w);
                    }
                    w->setEnabled(false);
                }
            }
            layout->addStretch(1);

            auto *scroll = new QScrollArea(tabs);
            scroll->setWidget(page);
            scroll->setWidgetResizable(true);
            scroll->setFrameShape(QFrame::NoFrame);
            const int index = tabs->addTab(scroll, name);
            if (panel && !panel->tabIcon.isEmpty()) {
                const QIcon icon = Icons::icon(panel->tabIcon);
                if (!icon.isNull())
                    tabs->setTabIcon(index, icon);
            }
            m_panels.insert(panel ? panel->id : name.toLower(), page);
        }

        dock->setWidget(tabs);
        addDockWidget(Qt::RightDockWidgetArea, dock);
        if (group.defaultHeight > 0)
            dock->resize(Tokens::px(QStringLiteral("region-studio"), 272), group.defaultHeight);
    }
}

// ------------------------------------------------------------ canvas + rulers

void MainWindow::buildCanvasArea()
{
    m_canvas = new CanvasView(this);
    m_hRuler = new Ruler(Qt::Horizontal, m_canvas, this);
    m_vRuler = new Ruler(Qt::Vertical, m_canvas, this);

    // The corner between the two rulers: dragging it sets a new zero point and
    // clicking it puts the zero back (§13.1).
    auto *corner = new RulerCorner(m_canvas, this);
    corner->setObjectName(QStringLiteral("rulerCorner"));
    corner->setToolTip(QStringLiteral("Drag to set a new zero point; click to put it back "
                                      "on the page corner"));
    corner->setFixedSize(m_vRuler->width(), m_hRuler->height());
    connect(corner, &QToolButton::clicked, this,
            [this] { m_canvas->setRulerOrigin(QPointF()); });
    connect(corner, &RulerCorner::originDragged, this,
            [this](const QPointF &at) { m_canvas->setRulerOrigin(at); });

    m_canvasArea = new QWidget(this);
    auto *grid = new QGridLayout(m_canvasArea);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(0);
    grid->addWidget(corner, 0, 0);
    grid->addWidget(m_hRuler, 0, 1);
    grid->addWidget(m_vRuler, 1, 0);
    grid->addWidget(m_canvas, 1, 1);
    grid->setRowStretch(1, 1);
    grid->setColumnStretch(1, 1);
    setCentralWidget(m_canvasArea);

    connect(m_canvas, &CanvasView::pointerMoved, this, [this](const QPointF &page) {
        m_hRuler->setPointerPosition(page.x());
        m_vRuler->setPointerPosition(page.y());
        refreshStatusBar();
    });
    connect(m_canvas, &CanvasView::pointerLeft, this, [this] {
        m_hRuler->clearPointerPosition();
        m_vRuler->clearPointerPosition();
    });
    connect(m_canvas, &CanvasView::selectionChanged, this, [this] {
        refreshContextToolbar();
        refreshStatusBar();
        refreshEditActions();
    });
    connect(m_canvas, &CanvasView::viewChanged, this, [this] { refreshStatusBar(); });
    connect(m_canvas, &CanvasView::hint, this, &MainWindow::showHint);
    connect(m_canvas, &CanvasView::toolFinished, this,
            [this] { setTool(QStringLiteral("pointer")); });

    connect(m_canvas, &CanvasView::guideSelectionChanged, this, [this] {
        refreshContextToolbar();
        refreshStatusBar();
    });

    connect(m_hRuler, &Ruler::originMoved, this, [this](Qt::Orientation, double at) {
        m_canvas->setRulerOrigin(QPointF(at, m_canvas->rulerOrigin().y()));
    });
    connect(m_vRuler, &Ruler::originMoved, this, [this](Qt::Orientation, double at) {
        m_canvas->setRulerOrigin(QPointF(m_canvas->rulerOrigin().x(), at));
    });
    connect(m_hRuler, &Ruler::originReset, this, [this] { m_canvas->setRulerOrigin(QPointF()); });
    connect(m_vRuler, &Ruler::originReset, this, [this] { m_canvas->setRulerOrigin(QPointF()); });

    // Dragging off a ruler makes a ruler guide (§13.1). The ruler knows where
    // the pointer is; the canvas owns the guide.
    for (Ruler *ruler : {m_hRuler, m_vRuler}) {
        connect(ruler, &Ruler::guideStarted, this,
                [this](Qt::Orientation orientation, double at) {
                    m_canvas->beginRulerGuide(orientation, at);
                });
        connect(ruler, &Ruler::guideDragged, this,
                [this](double at) { m_canvas->updateRulerGuide(at); });
        connect(ruler, &Ruler::guideDropped, this,
                [this](bool onRuler) { m_canvas->finishRulerGuide(onRuler); });
    }
}

// ------------------------------------------------------------- status + hint

void MainWindow::buildStatusBar()
{
    auto *bar = statusBar();
    bar->setObjectName(QStringLiteral("statusBar"));
    bar->setFixedHeight(Tokens::px(QStringLiteral("region-status"), 24));
    bar->setSizeGripEnabled(false);

    const auto label = [&](const QString &name, int width) {
        auto *l = new QLabel(bar);
        l->setObjectName(QStringLiteral("status:%1").arg(name));
        l->setMinimumWidth(width);
        m_statusSegments.insert(name, l);
        return l;
    };

    // Built in the order §13 gives, with the specified widths.
    for (const UiSpec::StatusSegment &s : UiSpec::statusBar()) {
        if (s.segment == QLatin1String("Active tool")) {
            m_statusTool = label(s.segment, s.width);
            bar->addWidget(m_statusTool);
        } else if (s.segment == QLatin1String("Pointer position")) {
            m_statusPointer = label(s.segment, s.width);
            bar->addWidget(m_statusPointer);
        } else if (s.segment == QLatin1String("Selection size")) {
            m_statusSelection = label(s.segment, s.width);
            bar->addWidget(m_statusSelection);
        } else if (s.segment == QLatin1String("Current layer")
                   || s.segment == QLatin1String("Current master")) {
            // §13.5: both of these are clicked through to — the layer to the
            // Layers panel, the master to editing it.
            auto *b = new QToolButton(bar);
            b->setObjectName(QStringLiteral("status:%1").arg(s.segment));
            b->setAutoRaise(true);
            b->setMinimumWidth(s.width);
            b->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
            m_statusSegments.insert(s.segment, b);
            if (s.segment == QLatin1String("Current layer")) {
                m_statusLayer = b;
                b->setToolTip(QStringLiteral("The layer new objects go onto — click for the "
                                             "Layers panel"));
                connect(b, &QToolButton::clicked, this, [this] {
                    if (QWidget *panel = m_panels.value(QStringLiteral("layers")))
                        showPanel(panel);
                });
            } else {
                m_statusMaster = b;
                b->setToolTip(QStringLiteral("The master page under this page — click to "
                                             "edit it"));
                connect(b, &QToolButton::clicked, this, [this] {
                    if (!m_publication)
                        return;
                    if (m_publication->isEditingMaster()) {
                        editMaster(QString());
                        return;
                    }
                    const Doc::Master *m =
                        m_publication->masterForPage(m_publication->currentPageIndex());
                    if (m)
                        editMaster(m->id);
                });
            }
            bar->addWidget(b);
        } else if (s.segment == QLatin1String("View mode")) {
            // Page / Spread / Booklet, as a radio run (§13.5).
            auto *host = new QWidget(bar);
            host->setObjectName(QStringLiteral("status:%1").arg(s.segment));
            auto *layout = new QHBoxLayout(host);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(1);
            struct ModeRow
            {
                const char *name;
                CanvasView::ViewMode mode;
                const char *icon;
            };
            static const ModeRow modes[] = {
                {"Page", CanvasView::ViewMode::Page, "page-return-to-page"},
                {"Spread", CanvasView::ViewMode::Spread, "view-multi-page-view"},
                {"Booklet", CanvasView::ViewMode::Booklet, "std-preview"},
            };
            for (const ModeRow &row : modes) {
                auto *b = new QToolButton(host);
                const QString name = QLatin1String(row.name);
                b->setObjectName(QStringLiteral("statusViewMode:%1").arg(name));
                b->setCheckable(true);
                b->setAutoRaise(true);
                b->setToolTip(name);
                const QIcon icon = Icons::icon(QLatin1String(row.icon));
                if (icon.isNull())
                    b->setText(name.left(1));
                else
                    b->setIcon(icon);
                b->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
                const CanvasView::ViewMode mode = row.mode;
                connect(b, &QToolButton::clicked, this, [this, mode] {
                    m_canvas->setViewMode(mode);
                    refreshViewActions();
                    refreshStatusBar();
                });
                m_statusViewMode.insert(name, b);
                layout->addWidget(b);
            }
            m_statusSegments.insert(s.segment, host);
            bar->addWidget(host);
        } else if (s.segment == QLatin1String("Snapping")) {
            auto *host = new QWidget(bar);
            host->setObjectName(QStringLiteral("status:%1").arg(s.segment));
            auto *layout = new QHBoxLayout(host);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(1);
            struct ToggleRow
            {
                const char *name;
                const char *label;
                const char *icon;
            };
            static const ToggleRow toggles[] = {
                {"snap", "Snapping", "page-snapping"},
                {"dynamic", "Dynamic guides", "guide-horizontal"},
                {"lock", "Lock guides", "guide-lock-guides"},
            };
            for (const ToggleRow &row : toggles) {
                auto *b = new QToolButton(host);
                const QString name = QLatin1String(row.name);
                b->setObjectName(QStringLiteral("statusSnap:%1").arg(name));
                b->setCheckable(true);
                b->setAutoRaise(true);
                b->setToolTip(QLatin1String(row.label));
                const QIcon icon = Icons::icon(QLatin1String(row.icon));
                if (icon.isNull())
                    b->setText(QString(QLatin1String(row.label)).left(1));
                else
                    b->setIcon(icon);
                b->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
                connect(b, &QToolButton::toggled, this, [this, name](bool on) {
                    if (name == QLatin1String("snap"))
                        m_canvas->setViewOption(QStringLiteral("snapping"), on);
                    else if (name == QLatin1String("dynamic"))
                        m_canvas->setViewOption(QStringLiteral("snap-dynamic-guides"), on);
                    else if (m_publication)
                        m_publication->setGuidesLocked(on);
                    refreshViewActions();
                });
                m_statusSnap.insert(name, b);
                layout->addWidget(b);
            }
            m_statusSegments.insert(s.segment, host);
            bar->addWidget(host);
        } else if (s.segment == QLatin1String("Page navigation")) {
            auto *host = new QWidget(bar);
            host->setObjectName(QStringLiteral("status:%1").arg(s.segment));
            auto *layout = new QHBoxLayout(host);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(2);

            const auto navButton = [&](const QString &text, const QString &tip,
                                       auto &&handler) {
                auto *b = new QToolButton(host);
                b->setText(text);
                b->setToolTip(tip);
                b->setAutoRaise(true);
                b->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
                connect(b, &QToolButton::clicked, this, handler);
                layout->addWidget(b);
                return b;
            };

            navButton(QStringLiteral("|<"), QStringLiteral("First page"),
                      [this] { if (m_publication) m_publication->setCurrentPageIndex(0); });
            navButton(QStringLiteral("<"), QStringLiteral("Previous page"), [this] {
                if (m_publication)
                    m_publication->setCurrentPageIndex(m_publication->currentPageIndex() - 1);
            });

            m_statusPage = new QSpinBox(host);
            m_statusPage->setObjectName(QStringLiteral("statusPageNumber"));
            m_statusPage->setMinimum(1);
            m_statusPage->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
            m_statusPage->setFixedWidth(Tokens::px(QStringLiteral("field-w-num-sm"), 52));
            connect(m_statusPage, &QSpinBox::valueChanged, this, [this](int value) {
                if (m_publication)
                    m_publication->setCurrentPageIndex(value - 1);
            });
            layout->addWidget(m_statusPage);

            m_statusPageOf = new QLabel(host);
            layout->addWidget(m_statusPageOf);

            navButton(QStringLiteral(">"), QStringLiteral("Next page"), [this] {
                if (m_publication)
                    m_publication->setCurrentPageIndex(m_publication->currentPageIndex() + 1);
            });
            navButton(QStringLiteral(">|"), QStringLiteral("Last page"), [this] {
                if (m_publication)
                    m_publication->setCurrentPageIndex(m_publication->pageCount() - 1);
            });
            navButton(QStringLiteral("+"), QStringLiteral("Add a page after this one"), [this] {
                if (!m_publication || !m_undo)
                    return;
                m_undo->begin();
                const int at = m_publication->addPage(m_publication->currentPageIndex());
                m_undo->commit(QStringLiteral("Insert Page"));
                m_undo->breakMerge();
                m_publication->setCurrentPageIndex(at);
            });

            m_statusSegments.insert(s.segment, host);
            bar->addWidget(host);
        } else if (s.segment == QLatin1String("Units")) {
            m_statusUnits = new QComboBox(bar);
            m_statusUnits->setObjectName(QStringLiteral("statusUnits"));
            m_statusUnits->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
            for (Units::Unit u : Units::all())
                m_statusUnits->addItem(Units::suffix(u), int(u));
            connect(m_statusUnits, &QComboBox::activated, this, [this](int index) {
                if (!m_publication || !m_undo)
                    return;
                m_undo->begin();
                m_publication->setUnit(Units::Unit(m_statusUnits->itemData(index).toInt()));
                m_undo->commit(QStringLiteral("Change Measurement Unit"));
                m_undo->breakMerge();
                m_hRuler->update();
                m_vRuler->update();
                refreshStatusBar();
            });
            m_statusSegments.insert(s.segment, m_statusUnits);
            bar->addWidget(m_statusUnits);
        } else if (s.segment == QLatin1String("Zoom")) {
            auto *host = new QWidget(bar);
            host->setObjectName(QStringLiteral("status:%1").arg(s.segment));
            auto *layout = new QHBoxLayout(host);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(2);

            auto *out = new QToolButton(host);
            out->setText(QStringLiteral("−"));
            out->setToolTip(QStringLiteral("Zoom out"));
            out->setAutoRaise(true);
            connect(out, &QToolButton::clicked, this, [this] { m_canvas->zoomOut(); });
            layout->addWidget(out);

            m_statusZoom = new QComboBox(host);
            m_statusZoom->setObjectName(QStringLiteral("statusZoom"));
            m_statusZoom->setEditable(true);
            m_statusZoom->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
            m_statusZoom->setFixedWidth(Tokens::px(QStringLiteral("field-w-num"), 72));
            for (int percent : {25, 50, 75, 100, 150, 200, 400, 800})
                m_statusZoom->addItem(QStringLiteral("%1%").arg(percent));
            connect(m_statusZoom, &QComboBox::activated, this, [this](int index) {
                const QString text = m_statusZoom->itemText(index);
                bool ok = false;
                const double percent = QStringView(text).left(text.size() - 1).toDouble(&ok);
                if (ok)
                    m_canvas->setZoom(percent / 100.0);
            });
            layout->addWidget(m_statusZoom);

            auto *in = new QToolButton(host);
            in->setText(QStringLiteral("+"));
            in->setToolTip(QStringLiteral("Zoom in"));
            in->setAutoRaise(true);
            connect(in, &QToolButton::clicked, this, [this] { m_canvas->zoomIn(); });
            layout->addWidget(in);

            auto *fit = new QToolButton(host);
            fit->setText(QStringLiteral("Fit"));
            fit->setToolTip(QStringLiteral("Fit the page in the window (Ctrl+0)"));
            fit->setAutoRaise(true);
            connect(fit, &QToolButton::clicked, this, [this] { m_canvas->zoomToFitPage(); });
            layout->addWidget(fit);

            m_statusSegments.insert(s.segment, host);
            bar->addPermanentWidget(host);
        } else {
            // View mode, Snapping and Preflight are specified and present, and
            // the phases that own them wire them up.
            auto *l = label(s.segment, s.width);
            l->setText(s.segment);
            l->setEnabled(false);
            l->setToolTip(QStringLiteral("%1 — %2").arg(s.segment, phaseFor(s.segment)));
            bar->addWidget(l);
        }
    }

    m_hintBar = new QLabel(this);
    m_hintBar->setObjectName(QStringLiteral("hintBar"));
    m_hintBar->setFixedHeight(Tokens::px(QStringLiteral("region-hint"), 22));
    m_hintBar->setContentsMargins(Tokens::px(QStringLiteral("space-3"), 6), 0, 0, 0);
    // The hint bar sits under the status bar, which is where §2 puts it.
    auto *hintDock = new QDockWidget(QStringLiteral("Hint Bar"), this);
    hintDock->setObjectName(QStringLiteral("hintBarDock"));
    hintDock->setTitleBarWidget(new QWidget(hintDock));
    hintDock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    hintDock->setAllowedAreas(Qt::BottomDockWidgetArea);
    hintDock->setWidget(m_hintBar);
    addDockWidget(Qt::BottomDockWidgetArea, hintDock);
}

QString MainWindow::hintText() const
{
    return m_hintBar ? m_hintBar->text() : QString();
}

void MainWindow::showPanel(QWidget *panel)
{
    if (!panel)
        return;
    for (QWidget *w = panel->parentWidget(); w; w = w->parentWidget()) {
        if (auto *tabs = qobject_cast<QTabWidget *>(w)) {
            tabs->setCurrentWidget(panel->parentWidget() == tabs
                                       ? panel
                                       : panel->parentWidget());
            // The widget may be inside the scroll area a specified panel is
            // wrapped in, so the tab to raise is whichever ancestor the tab
            // widget actually holds.
            for (int i = 0; i < tabs->count(); ++i) {
                if (tabs->widget(i)->isAncestorOf(panel) || tabs->widget(i) == panel) {
                    tabs->setCurrentIndex(i);
                    break;
                }
            }
        }
        if (auto *dock = qobject_cast<QDockWidget *>(w)) {
            dock->show();
            dock->raise();
            break;
        }
    }
    if (QAction *studio = m_actions.value(QStringLiteral("view.studio"))) {
        if (!studio->isChecked())
            studio->setChecked(true);
    }
}

QString MainWindow::statusText(const QString &segment) const
{
    QWidget *w = m_statusSegments.value(segment);
    if (auto *l = qobject_cast<QLabel *>(w))
        return l->text();
    if (auto *b = qobject_cast<QToolButton *>(w))
        return b->text();
    if (auto *c = qobject_cast<QComboBox *>(w))
        return c->currentText();
    if (segment == QLatin1String("View mode")) {
        for (auto it = m_statusViewMode.cbegin(); it != m_statusViewMode.cend(); ++it) {
            if (it.value()->isChecked())
                return it.key();
        }
        return {};
    }
    if (segment == QLatin1String("Page navigation") && m_statusPage)
        return QStringLiteral("%1%2").arg(m_statusPage->value()).arg(m_statusPageOf->text());
    if (segment == QLatin1String("Zoom") && m_statusZoom)
        return m_statusZoom->currentText();
    return {};
}

void MainWindow::showHint(const QString &text)
{
    if (m_hintBar)
        m_hintBar->setText(text);
}

void MainWindow::refreshStatusBar()
{
    if (!m_publication)
        return;
    const Units::Unit unit = m_publication->unit();

    if (m_statusTool) {
        const UiSpec::ToolSlot *slot = UiSpec::slotForTool(m_tool);
        QString name = slot ? slot->label : m_tool;
        for (const UiSpec::ToolMember &m : (slot ? slot->members : QVector<UiSpec::ToolMember>{})) {
            if (m.id == m_tool)
                name = m.label;
        }
        m_statusTool->setText(name);
    }

    if (m_statusSelection) {
        const QStringList selection = m_canvas->selection();
        if (selection.isEmpty()) {
            m_statusSelection->setText(QString());
        } else if (selection.size() == 1) {
            const QRectF b = m_canvas->selectionBounds();
            m_statusSelection->setText(QStringLiteral("⤢ %1 × %2")
                                           .arg(Units::format(b.width(), unit, false),
                                                Units::format(b.height(), unit)));
        } else {
            m_statusSelection->setText(QStringLiteral("%1 objects").arg(selection.size()));
        }
    }

    if (m_statusLayer) {
        const Doc::Layer *l = m_publication->layer(m_publication->currentLayer());
        m_statusLayer->setText(l ? l->name : QStringLiteral("—"));
        m_statusLayer->setEnabled(!m_publication->isEditingMaster());
    }
    if (m_statusMaster) {
        if (m_publication->isEditingMaster()) {
            const Doc::Master *m = m_publication->master(m_publication->editingMaster());
            // Editing the master: the segment says so, and clicking it goes
            // back to the page.
            m_statusMaster->setText(m ? QStringLiteral("◂ %1").arg(m->name) : QString());
        } else {
            const Doc::Master *m =
                m_publication->masterForPage(m_publication->currentPageIndex());
            m_statusMaster->setText(m ? m->name : QString());
        }
    }

    if (m_statusPage) {
        const QSignalBlocker block(m_statusPage);
        m_statusPage->setMaximum(qMax(1, m_publication->pageCount()));
        m_statusPage->setValue(m_publication->currentPageIndex() + 1);
    }
    if (m_statusPageOf)
        m_statusPageOf->setText(QStringLiteral("/ %1").arg(m_publication->pageCount()));

    if (m_statusUnits) {
        const QSignalBlocker block(m_statusUnits);
        m_statusUnits->setCurrentIndex(m_statusUnits->findData(int(unit)));
    }
    if (m_statusZoom) {
        const QSignalBlocker block(m_statusZoom);
        m_statusZoom->setCurrentText(QStringLiteral("%1%")
                                         .arg(qRound(m_canvas->zoom() * 100.0)));
    }

    const QString mode = CanvasView::viewModeName(m_canvas->viewMode());
    for (auto it = m_statusViewMode.cbegin(); it != m_statusViewMode.cend(); ++it) {
        const QSignalBlocker block(it.value());
        it.value()->setChecked(it.key() == mode);
        // Spread view needs facing pages to be worth having; it still works
        // without them, showing one page, so it is allowed rather than hidden.
        it.value()->setEnabled(!m_publication->isEditingMaster()
                               || it.key() == QLatin1String("Page"));
    }
}

void MainWindow::refreshViewActions()
{
    if (!m_canvas)
        return;
    // The View menu, the status bar and the context toolbar are three views of
    // the same switches; this is where they are put back in step.
    for (const QString &name : CanvasView::viewOptionNames()) {
        QAction *a = m_actions.value(QStringLiteral("view.%1").arg(name));
        if (!a && name.startsWith(QLatin1String("snap-"))) {
            a = m_actions.value(
                QStringLiteral("view.snap-to.%1").arg(name.mid(5)));
        }
        if (!a)
            continue;
        const QSignalBlocker block(a);
        a->setChecked(m_canvas->viewOption(name));
    }
    if (QAction *booklet = m_actions.value(QStringLiteral("view.booklet-view"))) {
        const QSignalBlocker block(booklet);
        booklet->setChecked(m_canvas->viewMode() == CanvasView::ViewMode::Booklet);
    }
    if (QToolButton *b = m_statusSnap.value(QStringLiteral("snap"))) {
        const QSignalBlocker block(b);
        b->setChecked(m_canvas->viewOption(QStringLiteral("snapping")));
    }
    if (QToolButton *b = m_statusSnap.value(QStringLiteral("dynamic"))) {
        const QSignalBlocker block(b);
        b->setChecked(m_canvas->viewOption(QStringLiteral("snap-dynamic-guides")));
    }
    if (QToolButton *b = m_statusSnap.value(QStringLiteral("lock"))) {
        const QSignalBlocker block(b);
        b->setChecked(m_publication && m_publication->guidesLocked());
    }
}

void MainWindow::connectViewOptions()
{
    // Every canvas option is a View menu item of the same name, which is why
    // CanvasView::viewOptionNames() uses the menu's own ids: the wiring is a
    // loop rather than fifteen connections written out.
    for (const QString &name : CanvasView::viewOptionNames()) {
        QString id = QStringLiteral("view.%1").arg(name);
        if (!m_actions.contains(id) && name.startsWith(QLatin1String("snap-")))
            id = QStringLiteral("view.snap-to.%1").arg(name.mid(5));
        QAction *a = m_actions.value(id);
        if (!a) {
            qWarning("no View menu item for the canvas option \"%s\"", qPrintable(name));
            continue;
        }
        a->setCheckable(true);
        a->setChecked(m_canvas->viewOption(name));
        connect(a, &QAction::toggled, this, [this, name](bool on) {
            m_canvas->setViewOption(name, on);
            refreshViewActions();
            refreshContextToolbar();
        });
        m_implemented.insert(id);
    }
}

// ------------------------------------------------------------------ wiring

void MainWindow::connectActions()
{
    const auto wire = [this](const QString &id, auto &&handler) {
        QAction *a = m_actions.value(id);
        if (!a) {
            qWarning("the specification names no action \"%s\"", qPrintable(id));
            return;
        }
        connect(a, &QAction::triggered, this, handler);
        m_implemented.insert(id);
    };

    // --- File ---
    wire(QStringLiteral("file.new"), [this] { newPublication(); });
    wire(QStringLiteral("file.open"), [this] { openDialog(); });
    wire(QStringLiteral("file.save"), [this] { save(); });
    wire(QStringLiteral("file.save-as"), [this] { saveAs(); });
    wire(QStringLiteral("file.close"), [this] {
        if (maybeSave())
            newPublication();
    });
    wire(QStringLiteral("file.import.pageplus-publication"), [this] { importPagePlus(); });
    wire(QStringLiteral("file.import.picture"), [this] { insertPicture(); });
    wire(QStringLiteral("file.import.pdf"), [this] { placePdf(); });
    wire(QStringLiteral("file.publication-setup"), [this] { publicationSetupDialog(); });
    wire(QStringLiteral("file.layout-guides"), [this] {
        if (Dialogs::layoutGuides(this, m_publication, m_undo))
            refreshStatusBar();
    });
    wire(QStringLiteral("file.exit"), [this] { close(); });

    // --- Edit ---
    wire(QStringLiteral("edit.undo"), [this] {
        if (m_undo)
            m_undo->undo();
    });
    wire(QStringLiteral("edit.redo"), [this] {
        if (m_undo)
            m_undo->redo();
    });
    wire(QStringLiteral("edit.delete"), [this] { m_canvas->deleteSelection(); });
    wire(QStringLiteral("edit.select-all"), [this] { m_canvas->selectAll(); });
    wire(QStringLiteral("edit.deselect-all"), [this] { m_canvas->clearSelection(); });
    wire(QStringLiteral("edit.duplicate"), [this] {
        if (!m_publication || !m_undo)
            return;
        const QStringList selection = m_canvas->selection();
        if (selection.isEmpty())
            return;
        // Offset by 10pt, which is far enough to see and near enough to drag
        // into place — the same offset PagePlus uses.
        m_undo->begin();
        QStringList made;
        for (const QString &id : selection) {
            const PageObject *o = m_publication->object(id);
            if (!o)
                continue;
            PageObject copy = *o;
            copy.id.clear();
            copy.box.translate(10, 10);
            made.append(m_publication->addObject(copy));
        }
        m_undo->commit(QStringLiteral("Duplicate"));
        m_undo->breakMerge();
        m_canvas->setSelection(made);
    });

    // --- View ---
    wire(QStringLiteral("view.zoom-in"), [this] { m_canvas->zoomIn(); });
    wire(QStringLiteral("view.zoom-out"), [this] { m_canvas->zoomOut(); });
    wire(QStringLiteral("view.actual-size"), [this] { m_canvas->zoomActualSize(); });
    wire(QStringLiteral("view.fit-page"), [this] { m_canvas->zoomToFitPage(); });
    wire(QStringLiteral("view.fit-page-width"), [this] { m_canvas->zoomToFitWidth(); });
    wire(QStringLiteral("view.zoom-selection"), [this] {
        const QRectF b = m_canvas->selectionBounds();
        if (!b.isNull())
            m_canvas->zoomToRect(b.adjusted(-8, -8, 8, 8));
    });
    wire(QStringLiteral("view.fit-spread"), [this] { m_canvas->zoomToFitSpread(); });

    connectViewOptions();

    QAction *bookletView = m_actions.value(QStringLiteral("view.booklet-view"));
    if (bookletView) {
        bookletView->setCheckable(true);
        connect(bookletView, &QAction::toggled, this, [this](bool on) {
            m_canvas->setViewMode(on ? CanvasView::ViewMode::Booklet
                                     : CanvasView::ViewMode::Page);
            refreshStatusBar();
            if (on) {
                const Doc::Impose::Result r = m_publication->imposition();
                showHint(r.ok()
                             ? QStringLiteral("Booklet view: %1 sheet%2 of paper, in the "
                                              "order they print.")
                                   .arg(r.paperCount())
                                   .arg(r.paperCount() == 1 ? QString()
                                                            : QStringLiteral("s"))
                             : r.error);
            }
        });
        m_implemented.insert(QStringLiteral("view.booklet-view"));
    }

    QAction *rulers = m_actions.value(QStringLiteral("view.rulers"));
    if (rulers) {
        rulers->setCheckable(true);
        rulers->setChecked(true);
        connect(rulers, &QAction::toggled, this, [this](bool on) {
            m_hRuler->setVisible(on);
            m_vRuler->setVisible(on);
        });
        m_implemented.insert(QStringLiteral("view.rulers"));
    }
    QAction *facing = m_actions.value(QStringLiteral("view.facing-pages"));
    if (facing) {
        facing->setCheckable(true);
        connect(facing, &QAction::toggled, this, [this](bool on) {
            if (!m_publication || !m_undo)
                return;
            Doc::PageSetup s = m_publication->setup();
            if (s.facingPages == on)
                return;
            m_undo->begin();
            s.facingPages = on;
            m_publication->setSetup(s);
            m_undo->commit(QStringLiteral("Facing Pages"));
            m_undo->breakMerge();
        });
        m_implemented.insert(QStringLiteral("view.facing-pages"));
    }

    const auto wireToggle = [this](const QString &id, QWidget *widget, bool initial) {
        QAction *a = m_actions.value(id);
        if (!a || !widget)
            return;
        a->setCheckable(true);
        a->setChecked(initial);
        connect(a, &QAction::toggled, widget, &QWidget::setVisible);
        m_implemented.insert(id);
    };
    wireToggle(QStringLiteral("view.toolbars.standard"), m_standardBar, true);
    wireToggle(QStringLiteral("view.toolbars.attributes"), m_attributesBar, true);
    wireToggle(QStringLiteral("view.toolbars.arrange"), m_arrangeBar, true);
    wireToggle(QStringLiteral("view.toolbars.tools"), m_toolsRail, true);
    wireToggle(QStringLiteral("view.hint-bar"), m_hintBar, true);
    wireToggle(QStringLiteral("view.status-bar"), statusBar(), true);

    QAction *studio = m_actions.value(QStringLiteral("view.studio"));
    if (studio) {
        studio->setCheckable(true);
        studio->setChecked(true);
        connect(studio, &QAction::toggled, this, [this](bool on) {
            for (QDockWidget *d : findChildren<QDockWidget *>()) {
                if (d->objectName().startsWith(QLatin1String("studio:")))
                    d->setVisible(on);
            }
        });
        m_implemented.insert(QStringLiteral("view.studio"));
    }

    QAction *fullScreen = m_actions.value(QStringLiteral("view.full-screen"));
    if (fullScreen) {
        fullScreen->setCheckable(true);
        connect(fullScreen, &QAction::toggled, this, [this](bool on) {
            if (on)
                showFullScreen();
            else
                showNormal();
        });
        m_implemented.insert(QStringLiteral("view.full-screen"));
    }

    // --- Insert ---
    wire(QStringLiteral("insert.page"), [this] {
        if (!m_publication || !m_undo)
            return;
        m_undo->begin();
        const int at = m_publication->addPage(m_publication->currentPageIndex());
        m_undo->commit(QStringLiteral("Insert Page"));
        m_undo->breakMerge();
        m_publication->setCurrentPageIndex(at);
    });
    wire(QStringLiteral("insert.master-page"), [this] {
        if (!m_publication || !m_undo)
            return;
        m_undo->begin();
        const QString id = m_publication->addMaster();
        m_undo->commit(QStringLiteral("New Master Page"));
        m_undo->breakMerge();
        editMaster(id);
    });
    wire(QStringLiteral("insert.headers-and-footers"), [this] {
        if (!Dialogs::headersAndFooters(this, m_publication, m_undo))
            return;
        showHint(QStringLiteral("Added to the master page. Every page that uses it shows "
                                "them."));
    });
    wire(QStringLiteral("insert.page-number"), [this] { insertField(Doc::Field::PageNumber); });
    wire(QStringLiteral("insert.page-count"), [this] { insertField(Doc::Field::PageCount); });
    wire(QStringLiteral("insert.place-pdf"), [this] { placePdf(); });
    wire(QStringLiteral("insert.picture.from-file"), [this] { insertPicture(); });
    wire(QStringLiteral("insert.picture.empty-picture-frame"), [this] {
        setTool(QStringLiteral("picture-frame"));
    });

    // --- Format, and the one Arrange item this phase owns ---
    wire(QStringLiteral("format.page-number-format"), [this] {
        if (Dialogs::pageNumberFormat(this, m_publication, m_undo))
            refreshStatusBar();
    });
    wire(QStringLiteral("arrange.move-repeated-objects-to-master-page"), [this] {
        if (Dialogs::moveRepeatedObjectsToMaster(this, m_publication, m_undo))
            showHint(QStringLiteral("Moved onto the master page. There is one of each now, "
                                    "not one per page."));
    });

    // --- Window ---
    wire(QStringLiteral("window.new-window"), [this] {
        // Parity C: "Multiple publications open at once, Window menu."
        auto *w = new MainWindow();
        w->setAttribute(Qt::WA_DeleteOnClose);
        w->resize(size());
        w->show();
    });

    // --- Help ---
    wire(QStringLiteral("help.about-just-a-pagedesigner"), [this] {
        QMessageBox::about(
            this, QStringLiteral("just a... PAGEdesigner"),
            QStringLiteral(
                "<h3>just a... PAGEdesigner %1</h3>"
                "<p>Desktop publishing, rebuilt from the ground up — C++17 and Qt %2.</p>"
                "<p>Built against the published PagePlus guides, with its own icon set and "
                "its own file format. Opens <code>.pagc</code>, and reads Serif "
                "<code>.ppp</code> publications read-only.</p>")
                .arg(QApplication::applicationVersion(), QLatin1String(qVersion())));
    });

    refreshEditActions();
    if (m_undo) {
        connect(m_undo, &Doc::UndoStack::stateChanged, this, &MainWindow::refreshEditActions);
    }
}

void MainWindow::refreshEditActions()
{
    const bool hasSelection = m_canvas && !m_canvas->selection().isEmpty();
    for (const QString &id : {QStringLiteral("edit.delete"), QStringLiteral("edit.duplicate"),
                              QStringLiteral("view.zoom-selection")}) {
        if (QAction *a = m_actions.value(id))
            a->setEnabled(hasSelection);
    }
    if (QAction *a = m_actions.value(QStringLiteral("edit.deselect-all")))
        a->setEnabled(hasSelection);

    if (QAction *a = m_actions.value(QStringLiteral("edit.undo"))) {
        a->setEnabled(m_undo && m_undo->canUndo());
        a->setText(m_undo && m_undo->canUndo()
                       ? QStringLiteral("Undo %1").arg(m_undo->undoText())
                       : QStringLiteral("Undo"));
    }
    if (QAction *a = m_actions.value(QStringLiteral("edit.redo"))) {
        a->setEnabled(m_undo && m_undo->canRedo());
        a->setText(m_undo && m_undo->canRedo()
                       ? QStringLiteral("Redo %1").arg(m_undo->redoText())
                       : QStringLiteral("Redo"));
    }
    if (QAction *a = m_actions.value(QStringLiteral("file.save")))
        a->setEnabled(m_publication && m_publication->isModified());
}

void MainWindow::markUnimplemented()
{
    for (auto it = m_actions.cbegin(); it != m_actions.cend(); ++it) {
        if (m_implemented.contains(it.key()))
            continue;
        QAction *a = it.value();
        if (a->menu())
            continue; // a submenu, which its own items speak for
        a->setEnabled(false);
        a->setToolTip(QStringLiteral("%1 — %2").arg(a->text(), phaseFor(it.key())));
        a->setStatusTip(a->toolTip());
    }
}

// ------------------------------------------------------------------- files

void MainWindow::adopt(Doc::Publication *publication)
{
    Doc::Publication *old = m_publication;
    Doc::UndoStack *oldUndo = m_undo;

    m_publication = publication;
    m_undo = new Doc::UndoStack(publication, this);

    connect(m_publication, &Doc::Publication::modifiedChanged, this, [this] {
        refreshTitle();
        refreshEditActions();
    });
    connect(m_publication, &Doc::Publication::currentPageChanged, this, [this] {
        refreshStatusBar();
        refreshContextToolbar();
    });
    connect(m_publication, &Doc::Publication::structureChanged, this,
            [this] { refreshStatusBar(); });
    connect(m_publication, &Doc::Publication::layersChanged, this,
            [this] { refreshStatusBar(); });
    connect(m_publication, &Doc::Publication::guidesChanged, this,
            [this] { refreshViewActions(); });
    connect(m_publication, &Doc::Publication::editingMasterChanged, this, [this] {
        refreshContextToolbar();
        refreshStatusBar();
    });
    connect(m_undo, &Doc::UndoStack::stateChanged, this, &MainWindow::refreshEditActions);

    m_canvas->setPublication(m_publication, m_undo);
    m_canvas->zoomToFitPage();
    if (m_pagesPanel)
        m_pagesPanel->setPublication(m_publication, m_undo);
    if (m_layersPanel) {
        m_layersPanel->setCanvas(m_canvas);
        m_layersPanel->setPublication(m_publication, m_undo);
    }

    if (QAction *facing = m_actions.value(QStringLiteral("view.facing-pages"))) {
        const QSignalBlocker block(facing);
        facing->setChecked(m_publication->setup().facingPages);
    }

    refreshTitle();
    refreshStatusBar();
    refreshEditActions();
    refreshViewActions();
    refreshContextToolbar();
    m_hRuler->update();
    m_vRuler->update();

    // Disconnect before deleting rather than relying on ~QObject to do it:
    // between deleteLater() and the event loop these are still live, and a
    // signal from the publication being replaced would reach a window that has
    // already moved on to a different one.
    if (oldUndo) {
        oldUndo->disconnect(this);
        oldUndo->deleteLater();
    }
    if (old) {
        old->disconnect(this);
        old->deleteLater();
    }
}

void MainWindow::newPublication()
{
    if (!maybeSave())
        return;
    adopt(Doc::Publication::createDefault(this));
    setTool(QStringLiteral("pointer"));
    showHint(QStringLiteral("A new publication. Draw a text frame and start typing."));
}

void MainWindow::refreshTitle()
{
    const QString file = m_publication && !m_publication->filePath().isEmpty()
        ? QFileInfo(m_publication->filePath()).fileName()
        : (m_publication ? m_publication->name() : QString());
    const QString dirty = m_publication && m_publication->isModified()
        ? QStringLiteral("*")
        : QString();
    setWindowTitle(QStringLiteral("%1%2 — just a... PAGEdesigner").arg(file, dirty));
}

void MainWindow::openDialog()
{
    QSettings settings;
    const QString last = settings.value(QStringLiteral("lastDirectory"),
                                        QStandardPaths::writableLocation(
                                            QStandardPaths::DocumentsLocation))
                             .toString();

    QStringList filters{Doc::PagcFile::nameFilter()};
    if (Doc::PppImport::available())
        filters.append(Doc::PppImport::nameFilter());
    filters.append(QStringLiteral("All files (*)"));

    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Open Publication"),
                                                      last, filters.join(QStringLiteral(";;")));
    if (path.isEmpty())
        return;
    openFile(path);
}

bool MainWindow::openFile(const QString &path)
{
    if (!maybeSave())
        return false;

    const QString suffix = QFileInfo(path).suffix().toLower();
    auto *fresh = new Doc::Publication(this);

    if (suffix == QLatin1String("ppp")) {
        const Doc::PppImport::Result r = Doc::PppImport::read(path, fresh);
        if (!r.ok) {
            fresh->deleteLater();
            QMessageBox::warning(this, QStringLiteral("just a... PAGEdesigner"), r.error);
            return false;
        }
        adopt(fresh);
        setTool(QStringLiteral("pointer"));
        QString message = QStringLiteral("Imported %1 from %2 — this is a new, unsaved "
                                         "publication and the original is untouched.")
                              .arg(QFileInfo(path).fileName(),
                                   r.sourceApp.isEmpty() ? QStringLiteral("PagePlus")
                                                         : r.sourceApp);
        if (!r.skipped.isEmpty())
            message += QStringLiteral(" Not placed: %1.")
                           .arg(r.skipped.join(QStringLiteral(", ")));
        showHint(message);
        // Deliberately not added to the recent list: the recent list is a list
        // of this application's own publications, and an entry pointing at a
        // `.ppp` would reopen as a fresh import every time.
        return true;
    }

    const Doc::PagcFile::ReadResult r = Doc::PagcFile::read(path, fresh);
    if (!r.ok) {
        fresh->deleteLater();
        QMessageBox::warning(this, QStringLiteral("just a... PAGEdesigner"), r.error);
        return false;
    }

    fresh->setFilePath(r.converted ? QString() : path);
    fresh->setModified(r.converted);
    adopt(fresh);
    setTool(QStringLiteral("pointer"));
    addRecent(path);
    QSettings().setValue(QStringLiteral("lastDirectory"), QFileInfo(path).absolutePath());

    if (r.converted) {
        QString message = QStringLiteral("Opened %1, saved by the previous PAGEdesigner. "
                                         "Saving it will write the current format.")
                              .arg(QFileInfo(path).fileName());
        if (!r.skipped.isEmpty())
            message += QStringLiteral(" Objects this publication has no place for: %1.")
                           .arg(r.skipped.join(QStringLiteral(", ")));
        showHint(message);
    } else {
        showHint(QStringLiteral("Opened %1.").arg(QFileInfo(path).fileName()));
    }
    return true;
}

bool MainWindow::save()
{
    if (!m_publication)
        return false;
    m_canvas->endTextEdit();
    if (m_publication->filePath().isEmpty())
        return saveAs();

    QString error;
    if (!Doc::PagcFile::write(m_publication->filePath(), m_publication, &error)) {
        QMessageBox::warning(this, QStringLiteral("just a... PAGEdesigner"), error);
        return false;
    }
    m_publication->setModified(false);
    if (m_undo)
        m_undo->stack()->setClean();
    addRecent(m_publication->filePath());
    showHint(QStringLiteral("Saved to %1.").arg(m_publication->filePath()));
    refreshTitle();
    return true;
}

bool MainWindow::saveAs()
{
    if (!m_publication)
        return false;
    m_canvas->endTextEdit();

    QString start = m_publication->filePath();
    if (start.isEmpty()) {
        // The shared `just a...` folder in Documents, which the whole
        // collection uses (docs/CARRY-OVER.md §1).
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
            + QStringLiteral("/just a...");
        QDir().mkpath(dir);
        QString name = m_publication->name();
        name.remove(QRegularExpression(QStringLiteral("[^\\w .-]")));
        start = dir + QLatin1Char('/') + name.trimmed() + Doc::PagcFile::extension();
    }

    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save Publication As"),
                                                start, Doc::PagcFile::nameFilter());
    if (path.isEmpty())
        return false;
    if (!path.endsWith(Doc::PagcFile::extension(), Qt::CaseInsensitive))
        path += Doc::PagcFile::extension();

    QString error;
    if (!Doc::PagcFile::write(path, m_publication, &error)) {
        QMessageBox::warning(this, QStringLiteral("just a... PAGEdesigner"), error);
        return false;
    }
    m_publication->setFilePath(path);
    m_publication->setModified(false);
    if (m_undo)
        m_undo->stack()->setClean();
    addRecent(path);
    QSettings().setValue(QStringLiteral("lastDirectory"), QFileInfo(path).absolutePath());
    showHint(QStringLiteral("Saved to %1.").arg(path));
    refreshTitle();
    return true;
}

bool MainWindow::maybeSave()
{
    if (!m_publication || !m_publication->isModified())
        return true;
    const auto answer = QMessageBox::warning(
        this, QStringLiteral("just a... PAGEdesigner"),
        QStringLiteral("%1 has changes that are not saved.")
            .arg(m_publication->filePath().isEmpty()
                     ? m_publication->name()
                     : QFileInfo(m_publication->filePath()).fileName()),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Save)
        return save();
    return answer == QMessageBox::Discard;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (maybeSave())
        event->accept();
    else
        event->ignore();
}

void MainWindow::importPagePlus()
{
    QString whyNot;
    if (!Doc::PppImport::available(&whyNot)) {
        QMessageBox::information(this, QStringLiteral("just a... PAGEdesigner"), whyNot);
        return;
    }
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Open a PagePlus Publication"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
        Doc::PppImport::nameFilter());
    if (path.isEmpty())
        return;
    openFile(path);
}

void MainWindow::placePdf()
{
    if (!m_publication || !m_undo)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Place a PDF"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
        QStringLiteral("PDF documents (*.pdf)"));
    if (path.isEmpty())
        return;

    QPdfDocument pdf;
    if (pdf.load(path) != QPdfDocument::Error::None) {
        QMessageBox::warning(this, QStringLiteral("just a... PAGEdesigner"),
                             QStringLiteral("%1 could not be read as a PDF.")
                                 .arg(QFileInfo(path).fileName()));
        return;
    }

    PageObject o;
    o.type = ObjectType::Pdf;
    o.source = path;
    o.sourcePage = 1;
    o.name = QFileInfo(path).fileName();
    // A PDF page is already in points, which is the unit this application
    // counts in, so a placed PDF arrives at its true size.
    const QSizeF size = pdf.pagePointSize(0);
    const QRectF margins = m_publication->setup().marginRect();
    QSizeF box = size.isValid() ? size : QSizeF(200, 280);
    if (box.width() > margins.width() || box.height() > margins.height()) {
        const double fit = qMin(margins.width() / box.width(), margins.height() / box.height());
        box *= fit;
    }
    o.box = QRectF(margins.topLeft(), box);

    m_undo->begin();
    const QString id = m_publication->addObject(o);
    m_undo->commit(QStringLiteral("Place PDF"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
    showHint(QStringLiteral("Placed page 1 of %1, %2 × %3.")
                 .arg(QFileInfo(path).fileName(),
                      Units::format(o.box.width(), m_publication->unit(), false),
                      Units::format(o.box.height(), m_publication->unit())));
}

void MainWindow::insertPicture()
{
    if (!m_publication || !m_undo)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Insert a Picture"),
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
        QStringLiteral("Pictures (*.png *.jpg *.jpeg *.tif *.tiff *.webp *.bmp)"));
    if (path.isEmpty())
        return;

    QImage img(path);
    if (img.isNull()) {
        QMessageBox::warning(this, QStringLiteral("just a... PAGEdesigner"),
                             QStringLiteral("%1 could not be read as a picture.")
                                 .arg(QFileInfo(path).fileName()));
        return;
    }

    PageObject o;
    o.type = ObjectType::Picture;
    o.source = path;
    o.name = QFileInfo(path).fileName();
    // Placed at 300 dpi, the resolution a press wants, and shrunk to the
    // margins if that makes it bigger than the page.
    QSizeF box(img.width() * 72.0 / 300.0, img.height() * 72.0 / 300.0);
    const QRectF margins = m_publication->setup().marginRect();
    if (box.width() > margins.width() || box.height() > margins.height()) {
        const double fit = qMin(margins.width() / box.width(), margins.height() / box.height());
        box *= fit;
    }
    o.box = QRectF(margins.topLeft(), box);

    m_undo->begin();
    const QString id = m_publication->addObject(o);
    m_undo->commit(QStringLiteral("Insert Picture"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
}

void MainWindow::publicationSetupDialog()
{
    if (!Dialogs::publicationSetup(this, m_publication, m_undo))
        return;
    m_canvas->zoomToFitPage();
    refreshTitle();
    refreshStatusBar();
    if (QAction *facing = m_actions.value(QStringLiteral("view.facing-pages"))) {
        const QSignalBlocker block(facing);
        facing->setChecked(m_publication->setup().facingPages);
    }
    const Doc::Impose::Result imposed = m_publication->imposition();
    if (!imposed.ok())
        showHint(imposed.error);
    else if (m_publication->setup().imposition != Doc::Impose::Mode::None)
        showHint(QStringLiteral("%1 — %2 sheet%3 of paper. View \u25B8 Booklet View shows "
                                "the printed order.")
                     .arg(Doc::Impose::modeName(m_publication->setup().imposition))
                     .arg(imposed.paperCount())
                     .arg(imposed.paperCount() == 1 ? QString() : QStringLiteral("s")));
}

// ------------------------------------------------------- masters and fields

void MainWindow::editMaster(const QString &masterId)
{
    if (!m_publication)
        return;
    m_publication->setEditingMaster(masterId);
    // Moving between a page and a master is not an edit, so it is not an undo
    // entry — but every readout and the whole context toolbar change.
    setTool(QStringLiteral("pointer"));
    refreshContextToolbar();
    refreshStatusBar();
    refreshViewActions();
    if (masterId.isEmpty()) {
        showHint(QStringLiteral("Back on page %1.")
                     .arg(m_publication->pageNumberText(m_publication->currentPageIndex())));
        return;
    }
    const Doc::Master *m = m_publication->master(masterId);
    showHint(QStringLiteral("Editing %1. What you put here shows on every page that uses "
                            "it.")
                 .arg(m ? m->name : QStringLiteral("a master page")));
}

QString MainWindow::insertField(Doc::Field field)
{
    if (!m_publication || !m_undo)
        return {};

    Doc::PageObject o;
    o.type = ObjectType::ArtisticText;
    o.field = field;
    o.name = field == Doc::Field::PageNumber ? QStringLiteral("Page number")
                                             : QStringLiteral("Page count");
    o.style.size = 10.0;
    o.style.inset = 0.0;
    // Just inside the bottom margin, where a folio goes — and the middle of
    // the page if the margins leave no room for one.
    const QRectF margins = m_publication->setup().marginRect();
    const QSizeF box(60, 16);
    QPointF at(margins.center().x() - box.width() / 2.0, margins.bottom() + 4);
    if (at.y() + box.height() > m_publication->setup().height)
        at.setY(margins.bottom() - box.height());
    o.box = QRectF(at, box);
    o.style.align = Qt::AlignHCenter;

    m_undo->begin();
    const QString id = m_publication->addObject(o);
    m_undo->commit(field == Doc::Field::PageNumber ? QStringLiteral("Insert Page Number")
                                                   : QStringLiteral("Insert Page Count"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
    showHint(m_publication->isEditingMaster()
                 ? QStringLiteral("A page-number field on a master shows # here and the "
                                  "real number on every page that uses it.")
                 : QStringLiteral("A page-number field. Put one on a master page and it "
                                  "appears on every page."));
    return id;
}

// ------------------------------------------------------------------ recents

void MainWindow::addRecent(const QString &path)
{
    QSettings settings;
    QStringList recent = settings.value(settingsRecentKey()).toStringList();
    recent.removeAll(path);
    recent.prepend(path);
    while (recent.size() > kMaxRecent)
        recent.removeLast();
    settings.setValue(settingsRecentKey(), recent);
    rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu()
{
    QAction *holder = m_actions.value(QStringLiteral("file.open-recent"));
    if (!holder)
        return;
    QMenu *menu = holder->menu();
    if (!menu) {
        menu = new QMenu(this);
        holder->setMenu(menu);
    }
    menu->clear();

    const QStringList recent = QSettings().value(settingsRecentKey()).toStringList();
    for (const QString &path : recent) {
        QAction *a = menu->addAction(QFileInfo(path).fileName());
        a->setToolTip(path);
        a->setEnabled(QFileInfo::exists(path));
        connect(a, &QAction::triggered, this, [this, path] { openFile(path); });
    }
    if (!recent.isEmpty()) {
        menu->addSeparator();
        QAction *clear = menu->addAction(QStringLiteral("Clear the list"));
        connect(clear, &QAction::triggered, this, [this] {
            QSettings().remove(settingsRecentKey());
            rebuildRecentMenu();
        });
    }
    holder->setEnabled(!recent.isEmpty());
    menu->setEnabled(!recent.isEmpty());
}
