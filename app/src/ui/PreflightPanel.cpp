#include "PreflightPanel.h"

#include "../IconLoader.h"
#include "../Tokens.h"
#include "../doc/UndoStack.h"
#include "PanelCensus.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QScrollArea>
#include <QToolButton>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

/** §11.3's name for this panel, which is also the key its controls are
 *  censused under (JAN-632). */
const QLatin1String kPanel("preflight");

// No name is set here: the four buttons are named by `PanelCensus::wire` at
// the foot of build(), from §11.3's own label, so a control cannot carry a
// census name without carrying the connection that earned it (JAN-632).
QToolButton *button(QWidget *parent, const QString &text, const QString &icon,
                    const QString &tip)
{
    auto *b = new QToolButton(parent);
    b->setText(text);
    b->setToolTip(tip);
    b->setIcon(Icons::icon(icon));
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setAutoRaise(true);
    return b;
}

} // namespace

QString PreflightPanel::fixDescription(const QString &code)
{
    // The specification's "the kinds with one obvious fix", read strictly.
    // A kind is here only when there is exactly one thing a reasonable
    // person would do; everything else is left to a person who can see the
    // page.
    if (code == QLatin1String("picture.out-of-date"))
        return QStringLiteral("Re-read the pictures that have changed on disk");
    if (code == QLatin1String("text.generated-stale"))
        return QStringLiteral("Build the contents list and the index");
    if (code == QLatin1String("geometry.short-bleed"))
        return QStringLiteral("Extend the object out to the bleed");
    if (code == QLatin1String("geometry.hairline"))
        return QStringLiteral("Make the line a hairline, so it prints as thin as the "
                              "device can manage");
    if (code == QLatin1String("document.booklet-page-count"))
        return QStringLiteral("Add blank pages to make a multiple of four");
    return QString();
}

PreflightPanel::PreflightPanel(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("panel:preflight"));
    for (const Out::Check &check : Out::checks())
        m_enabled.insert(check.code);
    build();
}

void PreflightPanel::build()
{
    auto *layout = new QVBoxLayout(this);
    const int pad = Tokens::px(QStringLiteral("space-4"), 8);   // the panel body inset
    layout->setContentsMargins(pad, pad, pad, pad);
    layout->setSpacing(4);

    auto *top = new QHBoxLayout;
    m_severity = new QComboBox(this);
    m_severity->addItem(QStringLiteral("Errors"), int(Out::Severity::Error));
    m_severity->addItem(QStringLiteral("Warnings"), int(Out::Severity::Warning));
    m_severity->addItem(QStringLiteral("All"), -1);
    m_severity->setCurrentIndex(2);
    m_severity->setToolTip(QStringLiteral("Which severities to list"));
    top->addWidget(m_severity, 1);
    auto *checkNow = button(this, QStringLiteral("Check Now"),
                            QStringLiteral("act-check-now"),
                            QStringLiteral("Run the checks again"));
    top->addWidget(checkNow);
    layout->addLayout(top);

    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({QStringLiteral("Issue"), QStringLiteral("Page")});
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->resizeSection(1, 64);
    layout->addWidget(m_tree, 1);

    m_summary = new QLabel(this);
    m_summary->setObjectName(QStringLiteral("preflightPanelSummary"));
    m_summary->setWordWrap(true);
    // Its secondary colour is app.qss's, by this name, not a sheet of its own:
    // a widget's own sheet outranks every rule, so glass (JAN-1131) could not
    // give it glass text.
    layout->addWidget(m_summary);

    m_goTo = button(this, QStringLiteral("Go to Object"),
                    QStringLiteral("act-go-to-object"),
                    QStringLiteral("Turn to the page and select the object"));
    // "Help" on the face and "Help on This Issue" in the census: the label is
    // §11.3's and names the control, the text is what fits the 256px panel the
    // comment below is about. The two differ only here and only for that.
    m_fix = button(this, QStringLiteral("Fix"), QStringLiteral("act-fix"),
                   QStringLiteral("Only for the kinds with one obvious fix"));
    m_help = button(this, QStringLiteral("Help"), QStringLiteral("act-help"),
                    QStringLiteral("What this check looks for, and what to do"));
    auto *checks = button(this, QStringLiteral("Checks"), QStringLiteral("act-checks"),
                          QStringLiteral("Which checks run, and against which profile"));

    // Two by two rather than four across, which is what the width is for
    // (JAN-463). The four read their icon *and* their label, and a row of four
    // labels is 304px of button in a panel that has 256: "Go to Object" alone
    // is 106px, so the page asked 320px of its viewport, was laid out past it
    // and clipped, and grew the horizontal scroll bar nobody reads as "there
    // is more of this panel to the right". Paired, the floor is the widest
    // label in each column instead of the sum of all four.
    //
    // The other way out was the Studio's own convention for a cluster of panel
    // actions — 26px icon-only squares with the label as the tooltip, as
    // Swatches and Colour do — but these four are the ones a person reaches
    // for while reading a list of faults they do not yet understand, so they
    // keep their words.
    auto *actions = new QGridLayout;
    actions->setSpacing(4);
    actions->addWidget(m_goTo, 0, 0);
    actions->addWidget(m_fix, 0, 1);
    actions->addWidget(m_help, 1, 0);
    actions->addWidget(checks, 1, 1);
    actions->setColumnStretch(2, 1);
    layout->addLayout(actions);

    const auto activate = [this] {
        if (const Out::Issue *issue = currentIssue())
            if (!issue->objectId.isEmpty() && issue->page >= 0)
                Q_EMIT goToObject(issue->objectId, issue->page);
    };
    // The list is two connections and one control — an issue is opened by
    // double-click and picking one re-reads what the four buttons may do — so
    // it is wired twice and censused once, as the Layers tree is.
    PanelCensus::wire(m_tree, kPanel, QStringLiteral("Issues"),
                      &QTreeWidget::itemActivated, this, [activate] { activate(); });
    PanelCensus::wire(m_tree, kPanel, QStringLiteral("Issues"),
                      &QTreeWidget::currentItemChanged, this, [this] { refreshButtons(); });
    PanelCensus::wire(m_goTo, kPanel, QStringLiteral("Go to Object"),
                      &QToolButton::clicked, this, [activate] { activate(); });
    PanelCensus::wire(checkNow, kPanel, QStringLiteral("Check Now"), &QToolButton::clicked,
                      this, &PreflightPanel::refresh);
    PanelCensus::wire(m_severity, kPanel, QStringLiteral("Severity Filter"),
                      &QComboBox::currentIndexChanged, this, [this] { fill(); });
    PanelCensus::wire(m_fix, kPanel, QStringLiteral("Fix"), &QToolButton::clicked, this,
                      &PreflightPanel::applyFix);
    PanelCensus::wire(
        m_help, kPanel, QStringLiteral("Help on This Issue"), &QToolButton::clicked, this,
        [this] {
            const Out::Issue *issue = currentIssue();
            if (!issue)
                return;
            const Out::Check *check = Out::check(issue->code);
            QMessageBox::information(
                this, QStringLiteral("Preflight"),
                QStringLiteral("<b>%1</b><p>%2</p><p>%3</p>")
                    .arg(issue->message,
                         issue->detail.isEmpty() ? QStringLiteral("—") : issue->detail,
                         check ? QStringLiteral("This check looks for: %1.").arg(check->what)
                               : QString()));
        });
    PanelCensus::wire(checks, kPanel, QStringLiteral("Checks"), &QToolButton::clicked, this,
                      &PreflightPanel::chooseChecks);

    refreshButtons();
}

void PreflightPanel::setPublication(Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (m_publication)
        disconnect(m_publication, nullptr, this, nullptr);
    m_publication = publication;
    m_undo = undo;
    if (m_publication) {
        // Through the timer and not straight to refresh(): a full preflight on
        // every change means one per keystroke, and a hundred pages of it.
        if (!m_recheck) {
            m_recheck = new QTimer(this);
            m_recheck->setSingleShot(true);
            m_recheck->setInterval(250);
            connect(m_recheck, &QTimer::timeout, this, &PreflightPanel::refresh);
        }
        connect(m_publication, &Doc::Publication::changed, this,
                [this] { m_recheck->start(); });
    }
    refresh();
}

void PreflightPanel::refresh()
{
    if (!m_publication) {
        m_report = Out::Report();
        fill();
        Q_EMIT reportChanged();
        return;
    }
    if (m_recheck)
        m_recheck->stop();
    m_report = Out::run(m_publication, Out::Profile::byId(m_profileId), m_enabled);
    fill();
    Q_EMIT reportChanged();
}

void PreflightPanel::fill()
{
    m_tree->clear();
    m_issues.clear();
    const int wanted = m_severity->currentData().toInt();

    QTreeWidgetItem *group = nullptr;
    Out::Severity groupSeverity = Out::Severity::Error;
    for (const Out::Issue &issue : m_report.issues) {
        if (wanted >= 0 && int(issue.severity) != wanted)
            continue;
        // Grouped by severity, then by kind, which is what the specification
        // asks for and is also the order a person fixes them in.
        if (!group || groupSeverity != issue.severity) {
            group = new QTreeWidgetItem(m_tree);
            groupSeverity = issue.severity;
            group->setFirstColumnSpanned(true);
            group->setExpanded(true);
        }
        auto *item = new QTreeWidgetItem(group);
        item->setText(0, issue.message);
        item->setText(1, issue.page >= 0 ? m_publication->pageNumberText(issue.page)
                                         : QStringLiteral("—"));
        item->setToolTip(0, issue.detail.isEmpty() ? issue.message : issue.detail);
        item->setData(0, Qt::UserRole, m_issues.size());
        m_issues.append(issue);
    }
    // The headings are written after the loop, so each knows how many it has.
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *heading = m_tree->topLevelItem(i);
        if (heading->childCount() == 0)
            continue;
        const Out::Issue &first = m_issues.at(heading->child(0)->data(0, Qt::UserRole).toInt());
        heading->setText(0, QStringLiteral("%1 (%2)")
                                .arg(Out::severityName(first.severity))
                                .arg(heading->childCount()));
    }

    m_summary->setText(m_report.summary());
    refreshButtons();
}

const Out::Issue *PreflightPanel::currentIssue() const
{
    QTreeWidgetItem *item = m_tree->currentItem();
    if (!item || item->parent() == nullptr)
        return nullptr;
    const int index = item->data(0, Qt::UserRole).toInt();
    return index >= 0 && index < m_issues.size() ? &m_issues.at(index) : nullptr;
}

void PreflightPanel::refreshButtons()
{
    const Out::Issue *issue = currentIssue();
    m_goTo->setEnabled(issue && !issue->objectId.isEmpty() && issue->page >= 0);
    m_help->setEnabled(issue != nullptr);
    const QString fix = issue ? fixDescription(issue->code) : QString();
    m_fix->setEnabled(!fix.isEmpty() && m_undo);
    m_fix->setToolTip(fix.isEmpty()
                          ? QStringLiteral("This one has no single obvious fix — it needs "
                                           "a decision that only you can make.")
                          : fix);
}

void PreflightPanel::applyFix()
{
    const Out::Issue *issue = currentIssue();
    if (!issue || !m_publication || !m_undo)
        return;
    const QString code = issue->code;
    const QString objectId = issue->objectId;
    const QString fix = fixDescription(code);
    if (fix.isEmpty())
        return;

    m_undo->begin();
    bool changed = false;
    if (code == QLatin1String("picture.out-of-date")) {
        changed = m_publication->updateChangedPictures() > 0;
    } else if (code == QLatin1String("text.generated-stale")) {
        changed = m_publication->updateGeneratedText() > 0;
    } else if (code == QLatin1String("document.booklet-page-count")) {
        const int padded = Doc::Impose::paddedBookletPages(m_publication->pageCount());
        changed = m_publication->addPages(padded - m_publication->pageCount()) >= 0;
    } else if (const Doc::PageObject *object = m_publication->object(objectId)) {
        Doc::PageObject edited = *object;
        if (code == QLatin1String("geometry.hairline")) {
            edited.line.hairline = true;
            changed = true;
        } else if (code == QLatin1String("geometry.short-bleed")) {
            // Out to the bleed on whichever sides it already crosses, and no
            // further: an object that bleeds off the top should not be made
            // to bleed off the foot as well.
            const Doc::PageSetup setup = m_publication->setup();
            const double bleed = setup.bleed > 0 ? setup.bleed : 3.0;
            QRectF box = edited.box;
            if (box.left() < 0)
                box.setLeft(-bleed);
            if (box.top() < 0)
                box.setTop(-bleed);
            if (box.right() > setup.width)
                box.setRight(setup.width + bleed);
            if (box.bottom() > setup.height)
                box.setBottom(setup.height + bleed);
            edited.box = box;
            changed = box != object->box;
        }
        if (changed)
            m_publication->updateObject(edited);
    }

    if (changed)
        m_undo->commit(fix);
    else
        m_undo->abandon();
    refresh();
}

void PreflightPanel::chooseChecks()
{
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("preflightChecksDialog"));
    dialog.setWindowTitle(QStringLiteral("Preflight Checks"));
    dialog.resize(520, 560);
    auto *layout = new QVBoxLayout(&dialog);

    auto *profile = new QComboBox(&dialog);
    profile->setObjectName(QStringLiteral("preflightPanelProfile"));
    for (const Out::Profile &entry : Out::Profile::builtIn()) {
        profile->addItem(entry.name, entry.id);
        profile->setItemData(profile->count() - 1, entry.what, Qt::ToolTipRole);
        if (entry.id == m_profileId)
            profile->setCurrentIndex(profile->count() - 1);
    }
    layout->addWidget(new QLabel(QStringLiteral("Check against:"), &dialog));
    layout->addWidget(profile);

    auto *scroll = new QScrollArea(&dialog);
    scroll->setWidgetResizable(true);
    auto *inner = new QWidget(scroll);
    auto *list = new QVBoxLayout(inner);
    QHash<QString, QCheckBox *> boxes;
    QString category;
    for (const Out::Check &check : Out::checks()) {
        if (check.category != category) {
            category = check.category;
            auto *heading = new QLabel(QStringLiteral("<b>%1</b>").arg(category), inner);
            list->addWidget(heading);
        }
        auto *box = new QCheckBox(check.what, inner);
        box->setObjectName(QStringLiteral("check:") + check.code);
        box->setChecked(m_enabled.contains(check.code));
        box->setToolTip(QStringLiteral("%1 — %2")
                            .arg(check.code, Out::severityName(check.severity)));
        boxes.insert(check.code, box);
        list->addWidget(box);
    }
    list->addStretch();
    scroll->setWidget(inner);
    layout->addWidget(scroll, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    if (dialog.exec() != QDialog::Accepted)
        return;
    m_profileId = profile->currentData().toString();
    m_enabled.clear();
    for (auto it = boxes.constBegin(); it != boxes.constEnd(); ++it)
        if (it.value()->isChecked())
            m_enabled.insert(it.key());
    refresh();
}
