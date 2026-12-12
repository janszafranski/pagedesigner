// surfacedump — this window's user-facing surface, as JSON.
//
// Every menu item, every toolbar button, every Studio panel and every tool on
// the rail, read off a window that has actually been built. Its opposite
// number is tools/surfacedump/python-surface.py, which does the same to the
// Python PAGEdesigner, and tools/surfacedump/surface-diff.py compares the two
// — which is how docs/PYTHON-GAP-AUDIT.md is measured rather than guessed at.
//
// It walks the window rather than reading spec/ui-spec.json, because the two
// are not the same list: View ▸ Appearance is appended in code and is not in
// the specification, a submenu can be filled in at run time, and an item can
// be present but disabled. What a person can click is the question the audit
// asks, so a built window is what it has to measure.
//
// Like guidegen, it links `pagedesigner-core`: the surface it reports is this
// build's, and not a transcription of it.
#include "Tokens.h"
#include "UiSpec.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QDockWidget>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMenuBar>
#include <QTabWidget>
#include <QTextStream>
#include <QToolBar>
#include <QToolButton>

/** A label as the eye reads it: no mnemonic ampersand, and nothing after the
 *  tab a shortcut hint is sometimes parked behind. */
static QString clean(const QString &t)
{
    QString s = t;
    s.remove(QLatin1Char('&'));
    return s.split(QLatin1Char('\t')).first().trimmed();
}

static QJsonArray walk(QMenu *menu, int depth = 0)
{
    QJsonArray out;
    const auto actions = menu->actions();
    for (QAction *a : actions) {
        if (a->isSeparator())
            continue;
        QJsonObject o;
        o["label"] = clean(a->text());
        o["shortcut"] = a->shortcut().isEmpty() ? QJsonValue()
                                                : QJsonValue(a->shortcut().toString());
        o["checkable"] = a->isCheckable();
        // Disabled is reported, not skipped. Most of this window's items are
        // disabled with nothing selected, and "there is no selection" is not
        // the same answer as "this build cannot do that".
        o["enabled"] = a->isEnabled();
        o["visible"] = a->isVisible();
        if (a->menu() && depth < 4)
            o["items"] = walk(a->menu(), depth + 1);
        out.append(o);
    }
    return out;
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    // The window is built out of the specification and the tokens, so a dump
    // that could not load them would describe an empty window — and did, the
    // first time round: six toolbars with nothing on them and no menu bar at
    // all. main.cpp and the test suites both load these before building
    // anything, and so must this.
    QString error;
    if (!Tokens::load(&error) || !UiSpec::load(&error)) {
        QTextStream(stderr) << error << '\n';
        return 2;
    }

    MainWindow w;

    QJsonObject result;
    result["app"] = QStringLiteral("just a... PAGEdesigner (Qt)");

    QJsonArray menus;
    const auto bar = w.menuBar()->actions();
    for (QAction *a : bar) {
        if (!a->menu())
            continue;
        QJsonObject m;
        m["menu"] = clean(a->text());
        m["items"] = walk(a->menu());
        menus.append(m);
    }
    result["menus"] = menus;

    QJsonArray bars;
    const auto toolbars = w.findChildren<QToolBar *>();
    for (QToolBar *tb : toolbars) {
        QJsonObject o;
        o["name"] = tb->windowTitle().isEmpty() ? tb->objectName() : tb->windowTitle();
        QJsonArray acts;
        const auto tba = tb->actions();
        for (QAction *a : tba)
            if (!a->isSeparator())
                acts.append(clean(a->text().isEmpty() ? a->toolTip() : a->text()));
        // The bars built from the specification hold QToolButtons added as
        // widget actions, so QAction::text() is empty for every one of them
        // and the label a person actually sees is the button's tooltip. The
        // Tools rail is entirely this: nineteen buttons and no action text.
        QJsonArray buttons;
        // `dead` is the same list filtered to what cannot be pressed in the
        // state this window opened in. A permanent strip is only worth its
        // row if most of it is live at rest, and that is the question JAN-476
        // put to Jan — so the number is measured off a built window here
        // rather than counted off the specification, which cannot know.
        QJsonArray dead;
        const auto btns = tb->findChildren<QToolButton *>();
        for (QToolButton *b : btns) {
            if (b->toolTip().isEmpty())
                continue;
            buttons.append(clean(b->toolTip()));
            if (!b->isEnabled())
                dead.append(clean(b->toolTip()));
        }
        o["actions"] = acts;
        o["buttons"] = buttons;
        o["dead"] = dead;
        o["visible"] = tb->isVisibleTo(&w);
        bars.append(o);
    }
    result["toolbars"] = bars;

    QJsonArray docks;
    const auto dws = w.findChildren<QDockWidget *>();
    for (QDockWidget *d : dws) {
        QJsonObject o;
        o["title"] = d->windowTitle();
        o["object"] = d->objectName();
        QJsonArray panels;
        const auto tabs = d->findChildren<QTabWidget *>();
        for (QTabWidget *t : tabs)
            for (int i = 0; i < t->count(); ++i)
                panels.append(clean(t->tabText(i).isEmpty() ? t->tabToolTip(i)
                                                            : t->tabText(i)));
        o["panels"] = panels;
        docks.append(o);
    }
    result["docks"] = docks;

    QTextStream(stdout) << QJsonDocument(result).toJson(QJsonDocument::Indented);
    return 0;
}
