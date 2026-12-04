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

struct HowToTopic
{
    QString id;
    /** The group in the Topics tree — "Starting out", "Text", "Pictures"… */
    QString group;
    QString title;
    /** The numbered steps, in order. */
    QStringList steps;
    /** The action the Do It button triggers, or empty when the topic is
     *  something to read rather than something to run. */
    QString action;
    QStringList keywords;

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

} // namespace Asset
