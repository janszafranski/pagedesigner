#include "UiSpec.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace UiSpec {

namespace {

QVector<Region> g_regions;
QVector<Menu> g_menus;
QVector<Control> g_standard;
QVector<Control> g_standardDefault;
QVector<Control> g_attributes;
QVector<Control> g_arrange;
QVector<Control> g_publications;
QVector<ToolSlot> g_rail;
QVector<ContextToolbar> g_context;
QVector<Panel> g_panels;
QVector<DockGroup> g_dockGroups;
QVector<DockGroup> g_bottomDockGroups;
QVector<RailPanel> g_railPanels;
QVector<StatusSegment> g_status;
QVector<ToolHint> g_hints;

/** A control's icon. The toolbars name one in `icon`; the context toolbars and
 *  the panels list theirs in `icons`, because a `radio` run has one per member
 *  and the first is the one a single button shows. */
QString iconOf(const QJsonObject &o)
{
    const QString single = o.value(QStringLiteral("icon")).toString();
    if (!single.isEmpty())
        return single;
    const QJsonArray many = o.value(QStringLiteral("icons")).toArray();
    return many.isEmpty() ? QString() : many.first().toString();
}

Control readControl(const QJsonObject &o)
{
    Control c;
    c.separator = o.value(QStringLiteral("kind")).toString() == QLatin1String("sep");
    if (c.separator)
        return c;
    c.n = o.value(QStringLiteral("n")).toInt();
    c.label = o.value(QStringLiteral("label")).toString();
    c.type = o.value(QStringLiteral("type")).toString();
    c.icon = iconOf(o);
    c.shortcut = o.value(QStringLiteral("shortcut")).toString();
    c.notes = o.value(QStringLiteral("notes")).toString();
    c.inDefaultSet = o.value(QStringLiteral("default")).toBool(true);
    return c;
}

/** The default set of @a controls, with the separators it strands taken out: a
 *  run of controls left off between two separators would otherwise leave the
 *  two touching, which is a rule about dividers rather than about §4.1. */
QVector<Control> defaultSetOf(const QVector<Control> &controls)
{
    QVector<Control> out;
    for (const Control &c : controls) {
        if (c.separator) {
            if (!out.isEmpty() && !out.last().separator)
                out.append(c);
            continue;
        }
        if (c.inDefaultSet)
            out.append(c);
    }
    while (!out.isEmpty() && out.last().separator)
        out.removeLast();
    return out;
}

QVector<Control> readControls(const QJsonArray &a)
{
    QVector<Control> out;
    out.reserve(a.size());
    for (const QJsonValue &v : a)
        out.append(readControl(v.toObject()));
    return out;
}

MenuItem readMenuItem(const QJsonObject &o)
{
    MenuItem m;
    m.kind = o.value(QStringLiteral("kind")).toString();
    m.label = o.value(QStringLiteral("label")).toString();
    m.id = o.value(QStringLiteral("id")).toString();
    m.shortcut = o.value(QStringLiteral("shortcut")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("items")).toArray())
        m.items.append(readMenuItem(v.toObject()));
    return m;
}

} // namespace

int Region::extent() const
{
    static const QRegularExpression leadingNumber(QStringLiteral("^(\\d+)"));
    const auto m = leadingNumber.match(size);
    return m.hasMatch() ? m.captured(1).toInt() : 0;
}

bool load(QString *error)
{
    QFile f(QStringLiteral(":/spec/ui-spec.json"));
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("spec/ui-spec.json is not compiled into the binary.");
        return false;
    }

    QJsonParseError parse{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parse);
    if (parse.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("spec/ui-spec.json is malformed: %1").arg(parse.errorString());
        return false;
    }
    const QJsonObject root = doc.object();

    g_regions.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("regions")).toArray()) {
        const QJsonObject o = v.toObject();
        Region r;
        r.name = o.value(QStringLiteral("region")).toString();
        r.size = o.value(QStringLiteral("size")).toString();
        r.notes = o.value(QStringLiteral("notes")).toString();
        g_regions.append(r);
    }

    g_menus.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("menus")).toArray()) {
        const QJsonObject o = v.toObject();
        Menu m;
        m.label = o.value(QStringLiteral("label")).toString();
        m.id = o.value(QStringLiteral("id")).toString();
        for (const QJsonValue &i : o.value(QStringLiteral("items")).toArray())
            m.items.append(readMenuItem(i.toObject()));
        g_menus.append(m);
    }

    g_standard = readControls(root.value(QStringLiteral("standardToolbar")).toArray());
    g_standardDefault = defaultSetOf(g_standard);
    g_attributes = readControls(root.value(QStringLiteral("attributesToolbar")).toArray());
    g_arrange = readControls(root.value(QStringLiteral("arrangeToolbar")).toArray());
    g_publications =
        readControls(root.value(QStringLiteral("publicationsToolbar")).toArray());

    g_rail.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("toolsRail")).toArray()) {
        const QJsonObject o = v.toObject();
        ToolSlot s;
        s.separator = o.value(QStringLiteral("kind")).toString() == QLatin1String("sep")
            || o.value(QStringLiteral("id")).isNull();
        if (!s.separator) {
            s.n = o.value(QStringLiteral("n")).toInt();
            s.id = o.value(QStringLiteral("id")).toString();
            s.label = o.value(QStringLiteral("label")).toString();
            s.icon = o.value(QStringLiteral("icon")).toString();
            s.key = o.value(QStringLiteral("key")).toString();
            s.flyout = o.value(QStringLiteral("flyout")).toBool(false);
            for (const QJsonValue &mv : o.value(QStringLiteral("members")).toArray()) {
                const QJsonObject mo = mv.toObject();
                ToolMember m;
                m.id = mo.value(QStringLiteral("id")).toString();
                m.label = mo.value(QStringLiteral("label")).toString();
                m.icon = mo.value(QStringLiteral("icon")).toString();
                s.members.append(m);
            }
        }
        g_rail.append(s);
    }

    g_context.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("contextToolbars")).toArray()) {
        const QJsonObject o = v.toObject();
        ContextToolbar t;
        t.id = o.value(QStringLiteral("id")).toString();
        t.title = o.value(QStringLiteral("title")).toString();
        t.section = o.value(QStringLiteral("section")).toString();
        t.iconPrefix = o.value(QStringLiteral("iconPrefix")).toString();
        t.intro = o.value(QStringLiteral("intro")).toString();
        t.controls = readControls(o.value(QStringLiteral("controls")).toArray());
        g_context.append(t);
    }

    const QJsonObject dock = root.value(QStringLiteral("dock")).toObject();
    g_panels.clear();
    for (const QJsonValue &v : dock.value(QStringLiteral("panels")).toArray()) {
        const QJsonObject o = v.toObject();
        Panel p;
        p.name = o.value(QStringLiteral("name")).toString();
        p.id = o.value(QStringLiteral("id")).toString();
        p.placement = o.value(QStringLiteral("placement")).toString();
        p.tabIcon = o.value(QStringLiteral("tabIcon")).toString();
        p.controls = readControls(o.value(QStringLiteral("controls")).toArray());
        g_panels.append(p);
    }

    g_dockGroups.clear();
    for (const QJsonValue &v : dock.value(QStringLiteral("groups")).toArray()) {
        const QJsonObject o = v.toObject();
        DockGroup g;
        g.group = o.value(QStringLiteral("group")).toString();
        static const QRegularExpression firstNumber(QStringLiteral("(\\d+)"));
        const auto m = firstNumber.match(o.value(QStringLiteral("defaultHeight")).toString());
        g.defaultHeight = m.hasMatch() ? m.captured(1).toInt() : 0;
        for (const QJsonValue &t : o.value(QStringLiteral("tabs")).toArray())
            g.tabs.append(t.toString());
        // Anything but "left" is the right-hand column, which is what the three
        // groups predating JAN-509's left one had always silently been.
        g.side = o.value(QStringLiteral("side")).toString() == QLatin1String("left")
                     ? Qt::LeftDockWidgetArea
                     : Qt::RightDockWidgetArea;
        g.title = o.value(QStringLiteral("title")).toString();
        g_dockGroups.append(g);
    }

    g_bottomDockGroups.clear();
    for (const QJsonValue &v : dock.value(QStringLiteral("bottom")).toArray()) {
        const QJsonObject o = v.toObject();
        DockGroup g;
        // The bottom dock's groups are named by the publication mode they
        // belong to rather than "Group 1", which is the only difference.
        g.group = o.value(QStringLiteral("mode")).toString();
        for (const QJsonValue &t : o.value(QStringLiteral("tabs")).toArray())
            g.tabs.append(t.toString());
        g_bottomDockGroups.append(g);
    }

    g_railPanels.clear();
    for (const QJsonValue &v : dock.value(QStringLiteral("railPanels")).toArray()) {
        const QJsonObject o = v.toObject();
        RailPanel p;
        p.panel = o.value(QStringLiteral("panel")).toString();
        p.opensAs = o.value(QStringLiteral("opensAs")).toString();
        static const QRegularExpression firstNumber(QStringLiteral("(\\d+)"));
        const auto m = firstNumber.match(o.value(QStringLiteral("defaultWidth")).toString());
        p.defaultWidth = m.hasMatch() ? m.captured(1).toInt() : 0;
        g_railPanels.append(p);
    }

    g_status.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("statusBar")).toArray()) {
        const QJsonObject o = v.toObject();
        StatusSegment s;
        s.n = o.value(QStringLiteral("n")).toInt();
        s.segment = o.value(QStringLiteral("segment")).toString();
        s.width = o.value(QStringLiteral("width")).toString().toInt();
        s.contents = o.value(QStringLiteral("contents")).toString();
        g_status.append(s);
    }

    g_hints.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("toolHints")).toArray()) {
        const QJsonObject o = v.toObject();
        ToolHint h;
        h.tool = o.value(QStringLiteral("tool")).toString();
        h.id = o.value(QStringLiteral("id")).toString();
        h.hint = o.value(QStringLiteral("hint")).toString();
        g_hints.append(h);
    }

    if (g_menus.isEmpty() || g_rail.isEmpty() || g_panels.isEmpty() || g_status.isEmpty()) {
        if (error)
            *error = QStringLiteral("spec/ui-spec.json is missing the menus, the Tools rail, "
                                    "the panels or the status bar.");
        return false;
    }
    return true;
}

const QVector<Region> &regions()
{
    return g_regions;
}

const Region *region(const QString &name)
{
    for (const Region &r : g_regions) {
        if (r.name.compare(name, Qt::CaseInsensitive) == 0)
            return &r;
    }
    return nullptr;
}

const QVector<Menu> &menus()
{
    return g_menus;
}

const QVector<Control> &standardToolbar()
{
    return g_standard;
}

const QVector<Control> &standardToolbarDefault()
{
    return g_standardDefault;
}

const QVector<Control> &attributesToolbar()
{
    return g_attributes;
}

const QVector<Control> &arrangeToolbar()
{
    return g_arrange;
}

const QVector<Control> &publicationsToolbar()
{
    return g_publications;
}

const QVector<ToolSlot> &toolsRail()
{
    return g_rail;
}

const ToolSlot *toolSlot(const QString &id)
{
    for (const ToolSlot &s : g_rail) {
        if (!s.separator && s.id == id)
            return &s;
    }
    return nullptr;
}

const ToolSlot *slotForTool(const QString &id)
{
    if (const ToolSlot *direct = toolSlot(id))
        return direct;
    for (const ToolSlot &s : g_rail) {
        for (const ToolMember &m : s.members) {
            if (m.id == id)
                return &s;
        }
    }
    return nullptr;
}

const QVector<ContextToolbar> &contextToolbars()
{
    return g_context;
}

const ContextToolbar *contextToolbarFor(const QString &toolId)
{
    for (const ContextToolbar &t : g_context) {
        if (t.id == toolId)
            return &t;
    }
    // A tool with per-selection rows — "pointer" has two — is named by a
    // prefix. The first is the one with nothing selected.
    const QString prefix = toolId + QLatin1Char('-');
    for (const ContextToolbar &t : g_context) {
        if (t.id.startsWith(prefix))
            return &t;
    }
    return nullptr;
}

const QVector<Panel> &panels()
{
    return g_panels;
}

const Panel *panel(const QString &id)
{
    for (const Panel &p : g_panels) {
        if (p.id == id || p.name.compare(id, Qt::CaseInsensitive) == 0)
            return &p;
    }
    return nullptr;
}

const QVector<DockGroup> &bottomDockGroups()
{
    return g_bottomDockGroups;
}

const QVector<DockGroup> &dockGroups()
{
    return g_dockGroups;
}

const QVector<RailPanel> &railPanels()
{
    return g_railPanels;
}

const RailPanel *railPanel(const QString &name)
{
    for (const RailPanel &one : g_railPanels) {
        if (one.panel == name)
            return &one;
    }
    return nullptr;
}

const QVector<StatusSegment> &statusBar()
{
    return g_status;
}

const QVector<ToolHint> &toolHints()
{
    return g_hints;
}

QString toolHint(const QString &id)
{
    for (const ToolHint &h : g_hints) {
        if (h.id == id)
            return h.hint;
    }
    return {};
}

} // namespace UiSpec
