#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

// spec/ui-spec.json, compiled into the binary.
//
// docs/UI-SPEC.md is the source of truth and tools/specgen generates the JSON
// from it. The window is **built from this**: there is no hard-coded menu, no
// hard-coded tool order and no hard-coded toolbar anywhere in the application.
// Change the specification, rebuild, and the window changes.
namespace UiSpec {

struct Control
{
    bool separator = false;
    int n = 0;
    QString label;
    QString type;     // the control vocabulary: btn, tgl, drop, spin, ...
    QString icon;
    QString shortcut;
    QString notes;
};

struct ToolMember
{
    QString id;
    QString label;
    QString icon;
};

struct ToolSlot
{
    bool separator = false;
    int n = 0;
    QString id;
    QString label;
    QString icon;
    QString key;
    bool flyout = false;
    QVector<ToolMember> members;
};

struct MenuItem
{
    QString kind; // "item" | "submenu" | "sep"
    QString label;
    QString id;
    QString shortcut;
    QVector<MenuItem> items;
};

struct Menu
{
    QString label;
    QString id;
    QVector<MenuItem> items;
};

struct ContextToolbar
{
    QString id;
    QString title;
    QString section;
    QString iconPrefix;
    QString intro;
    QVector<Control> controls;
};

struct Panel
{
    QString name;
    QString id;
    QString placement;
    QString tabIcon;
    QVector<Control> controls;
};

struct DockGroup
{
    QString group;
    int defaultHeight = 0;
    QStringList tabs;
};

/** A panel that does not live in a dock at all — §16.7's three browsers.
 *  Assets, the Gallery and How To each want 400px and up, and three of those
 *  in the Studio dock would make it too wide for the canvas, so they open over
 *  the canvas and can be pinned. */
struct RailPanel
{
    QString panel;
    QString opensAs;
    int defaultWidth = 0;
};

struct Region
{
    QString name;
    QString size;
    QString notes;
    /** The leading number in `size` — "32 h" is 32 — or 0 for "flex". */
    int extent() const;
};

struct StatusSegment
{
    int n = 0;
    QString segment;
    int width = 0;
    QString contents;
};

struct ToolHint
{
    QString tool;
    QString id;
    QString hint;
};

bool load(QString *error);

const QVector<Region> &regions();
const Region *region(const QString &name);
const QVector<Menu> &menus();
const QVector<Control> &standardToolbar();
const QVector<Control> &attributesToolbar();
const QVector<Control> &arrangeToolbar();
/** §6.1's Publications toolbar — the fourth of §3's five, hidden by default
 *  and about which publications are open rather than about what is on a
 *  page. */
const QVector<Control> &publicationsToolbar();
const QVector<ToolSlot> &toolsRail();
const ToolSlot *toolSlot(const QString &id);
/** The rail slot that owns tool @a id, whether as the slot itself or as one of
 *  its flyout members. */
const ToolSlot *slotForTool(const QString &id);
const QVector<ContextToolbar> &contextToolbars();
const ContextToolbar *contextToolbarFor(const QString &toolId);
const QVector<Panel> &panels();
const Panel *panel(const QString &id);
const QVector<DockGroup> &dockGroups();
/** The bottom dock's groups — §12's "bottom dock", one per publication mode.
 *  Separate from `dockGroups()` because they dock along the bottom and start
 *  collapsed, not beside the canvas. */
const QVector<DockGroup> &bottomDockGroups();
/** §16.7's rail overlays — Assets, Gallery and How To. */
const QVector<RailPanel> &railPanels();
const RailPanel *railPanel(const QString &name);
const QVector<StatusSegment> &statusBar();
const QVector<ToolHint> &toolHints();
/** The hint bar's line for tool @a id, or an empty string. */
QString toolHint(const QString &id);

} // namespace UiSpec
