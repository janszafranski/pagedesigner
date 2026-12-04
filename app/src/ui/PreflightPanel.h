#pragma once

#include "../doc/Publication.h"
#include "../out/Preflight.h"

#include <QPointer>
#include <QSet>
#include <QWidget>

class QComboBox;
class QLabel;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace Doc {
class UndoStack;
}

/** The Preflight panel — UI spec §11, "Preflight — group 1, 212px".
 *
 *  Beside Pages and Layers, because that is where the specification puts it
 *  and because that is where it belongs: preflight is not a thing you do
 *  once at the end, it is a thing you glance at while you work. §14.21's
 *  dialog is the same report with more room; this is the one that is always
 *  there.
 *
 *  Its seven controls are the specified ones: the issue tree, a severity
 *  filter of Errors / Warnings / All, Check Now, Go to Object, Fix, Help on
 *  This Issue, and Checks.
 *
 *  **Fix is the one that needs explaining.** The specification says it is
 *  "enabled for the kinds with one obvious fix", and that is read strictly:
 *  a fix is offered only where there is exactly one thing a reasonable person
 *  would do, and the button says which before it does it. Five kinds qualify;
 *  every other row leaves the button disabled rather than guessing.
 */
class PreflightPanel : public QWidget
{
    Q_OBJECT

public:
    explicit PreflightPanel(QWidget *parent = nullptr);

    void setPublication(Doc::Publication *publication, Doc::UndoStack *undo);
    /** Run the checks and refill the tree. */
    void refresh();
    const Out::Report &report() const { return m_report; }
    QTreeWidget *tree() const { return m_tree; }

    /** What Fix would do to @a code, or an empty string when there is no one
     *  obvious thing. Public because the test asserts on the list rather than
     *  on the button's enabled state. */
    static QString fixDescription(const QString &code);

Q_SIGNALS:
    /** Go to Object, and a double-click on a row. */
    void goToObject(const QString &objectId, int page);
    /** Open §14.21, which is this report with room to read it. */
    void fullReportRequested();

private:
    void build();
    void fill();
    void refreshButtons();
    const Out::Issue *currentIssue() const;
    void applyFix();
    void chooseChecks();

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;

    QTreeWidget *m_tree = nullptr;
    QComboBox *m_severity = nullptr;
    QLabel *m_summary = nullptr;
    QToolButton *m_goTo = nullptr;
    QToolButton *m_fix = nullptr;
    QToolButton *m_help = nullptr;

    Out::Report m_report;
    QVector<Out::Issue> m_issues;
    /** Which checks run. Everything, until someone switches one off. */
    QSet<QString> m_enabled;
    QString m_profileId = QStringLiteral("press");
};
