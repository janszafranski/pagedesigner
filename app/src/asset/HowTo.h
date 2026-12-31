#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

// The How To panel — UI spec §11.3's "task-oriented help feed", parity A's
// How To row.
//
// Not a copy of the user guide and not a tutorial: each topic is one job a
// person came to the application to do, in the fewest steps that do it, and —
// where there is one — the action id that does it. The panel's "Do It" button
// triggers that action, so a topic is a thing you can read *and* a thing you
// can run, which is what makes it worth having over a page of the manual.
//
// The steps are written here rather than generated: a step that said "click
// the button whose id is file.save" would be a worse sentence than "press
// Ctrl+S".
namespace Asset {

/** One picture in a topic (JAN-998): the part of the application a step points
 *  at, cropped out of the real window with the thing to click ringed.
 *
 *  The pictures are *captured*, not drawn — `pagedesigner --howto-shots`
 *  stages @a target in a live window and photographs it, once per theme — so
 *  when the application changes, running `tools/howto-shots.sh` again is the
 *  whole of keeping them true. @a target is what that capture stages:
 *
 *    menu:<action id>          the menu open on that item, submenus cascaded
 *    tool:<slot>[/<member>]    the tool on the left-hand rail, its flyout
 *                              open on @a member when one is named
 *    panel:<panel id>          the Studio panel, brought to the front
 *    dialog:<action id>        the dialog that action opens
 *    textbar:<part>            the bar over highlighted text (JAN-1143):
 *                              `bar`, or it with the `style`, `colour`,
 *                              `align` or `more` pulldown open, or `menu`
 *                              for the right-click menu on the highlight
 *
 *  and any of them may end `@text`, `@texts` or `@picture`, to select a text
 *  frame, two of them, or a picture first — so a command that wants one is shown enabled, which is how
 *  a person following the step will find it. */
struct HowToShot
{
    /** `<topic>-<n>`, counting from 1 — the file's name without the theme. */
    QString key;
    /** The step it sits under, counting from 0. */
    int step = 0;
    QString target;
};

struct HowToTopic
{
    QString id;
    /** The group in the Topics tree — "Starting out", "Text", "Pictures"… */
    QString group;
    QString title;
    /** The numbered steps, in order. */
    QStringList steps;
    /** The action the Do It button triggers, or empty when the topic is
     *  something to read rather than something to run. `panel:<id>:<label>`
     *  opens a Studio panel at one of its controls instead (JAN-1032). */
    QString action;
    /** What the hint bar says when Do It cannot run yet — what to select
     *  first — or, for a panel, what to do in it. Empty for most topics. */
    QString prompt;
    QStringList keywords;
    /** At least one per topic, in step order. */
    QVector<HowToShot> shots;

    bool isNull() const { return id.isEmpty(); }
};

/** Every topic, in the tree's order. */
const QVector<HowToTopic> &howToTopics();
/** The groups, in order. */
QStringList howToGroups();
/** The topics in @a group. */
QVector<HowToTopic> howToTopicsIn(const QString &group);
HowToTopic howToTopic(const QString &id);
/** The topics whose title, group, steps or keywords match every word of
 *  @a query. */
QVector<HowToTopic> searchHowTo(const QString &query);
/** Where in How To a part of the window is explained (JAN-1003 e): a topic,
 *  and the step in it, counted from 0, or -1 for the topic as a whole. */
struct HowToPlace
{
    QString topic;
    int step = -1;

    bool isNull() const { return topic.isEmpty(); }
};

/** The topic for a Tools rail tool. @a slot is the rail slot a flyout member
 *  belongs to, whose topic it takes if it has none of its own. Empty if none. */
QString howToTopicForTool(const QString &tool, const QString &slot = QString());
/** The topic for a Studio panel, by its specification id (`character`). */
QString howToTopicForPanel(const QString &panelId);
/** The topic for a menu-bar title, by its id (`arrange`). */
QString howToTopicForMenu(const QString &menuId);
/** The topic and step for a menu command (`file.print`): the topic whose
 *  picture shows it, else the one whose Do It runs it, else its menu's. */
HowToPlace howToPlaceForAction(const QString &actionId);

/** The resource a shot is compiled in as — `:/assets/howto/<key>-dark.png` or
 *  `-light.png`. */
QString howToShotPath(const QString &key, bool dark);

/** Device pixels per logical pixel in every How To picture: `howto-shots.sh`
 *  takes them on a screen at this ratio, and whatever shows one divides by it,
 *  so the panel shows it the size it always did and the printed book gets
 *  300 PPI instead of 150 (JAN-1121). A PNG carries no ratio of its own. */
inline constexpr qreal kHowToShotRatio = 2.0;

/** A part of the window, as the User Guide's chapter "The window" names it —
 *  for the guide's labelled picture of the whole window and its close-ups
 *  (JAN-1121). `id` is what `MainWindow::guideShot()` stages; `name` is the
 *  guide's own word for it, which the picture's numbers are a key to. */
struct WindowPart
{
    QString id;
    QString name;
    QString what;
};
/** Every part the labelled picture numbers, in the order it numbers them. */
const QVector<WindowPart> &windowParts();
/** The parts the guide also shows on their own, where it explains each one. */
QStringList windowCloseUps();
/** The file a guide picture is kept in under `assets/guide/`: `window.png`
 *  for the whole window, `window-<id>.png` for a close-up. */
QString windowShotFile(const QString &id = QString());

} // namespace Asset
