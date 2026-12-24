#pragma once

#include "../out/SocialExport.h"

#include <QDialog>
#include <QJsonObject>
#include <QString>
#include <QStringList>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;

namespace Doc {
class Publication;
}

// The Publish menu (JAN-995): Publish to Social Media… and Open Social
// Scheduler. Both lean on the collection's SOCIALscheduler (`socialscheduler`),
// which holds the accounts, the logins in the keyring and the queue; this side
// renders the pages and writes the job.
namespace SocialDialogs {

/** Where `socialscheduler` is, or empty. `PAGEDESIGNER_SOCIALSCHEDULER` wins,
 *  which is how the tests stand a fake one up without ever reaching the real
 *  scheduler — and the real accounts behind it — on the machine they run on. */
QString schedulerCommand();

/** Start SOCIALscheduler detached with @a args. False when it is not
 *  installed, having said how to install it. */
bool openScheduler(QWidget *parent, const QStringList &args = {});

/** Publish ▸ Publish to Social Media… */
class PublishDialog : public QDialog
{
    Q_OBJECT

public:
    PublishDialog(QWidget *parent, const Doc::Publication *publication);

    /** The pages the dialog will render, zero-based. */
    QList<int> pages() const;
    /** The job as it stands, with the pictures rendered into @a dir. */
    Out::SocialJob buildJob(const QString &dir, const QString &when) const;
    /** What `socialscheduler --accounts-json` answered, for the tests. */
    QJsonObject schedulerState() const { return m_state; }

    /** Render, write the job and hand it over. @a when is "now" (post at once,
     *  `--submit`) or "scheduler" (open it in SOCIALscheduler, `--compose`).
     *  Returns what to tell the user; empty on success with nothing to say. */
    QString send(const QString &when);

private:
    void loadAccounts();
    void updatePreview();
    QStringList chosenAccounts() const;
    QStringList chosenPlatforms() const;
    QString caption() const;
    QSize chosenSize() const;

    const Doc::Publication *m_publication;
    QJsonObject m_state;
    QButtonGroup *m_range = nullptr;
    QSpinBox *m_from = nullptr;
    QSpinBox *m_to = nullptr;
    QComboBox *m_size = nullptr;
    QCheckBox *m_crop = nullptr;
    QPlainTextEdit *m_text = nullptr;
    QLineEdit *m_tags = nullptr;
    QPlainTextEdit *m_alt = nullptr;
    QListWidget *m_accounts = nullptr;
    QLabel *m_accountsNote = nullptr;
    /** Rows of `m_accounts` that are real accounts; the rest are networks
     *  with none connected, listed so every option is in sight (JAN-1003 a). */
    int m_connected = 0;
    QTabWidget *m_preview = nullptr;
    QPushButton *m_postNow = nullptr;
    QPushButton *m_toScheduler = nullptr;
};

} // namespace SocialDialogs
