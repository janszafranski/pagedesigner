#pragma once

#include "../doc/AiLayout.h"
#include "../doc/Publication.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QTimer>

#include <functional>

class QButtonGroup;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QSpinBox;

namespace App::Ai {
class Generation;
}

/** The menu bar's Create with AI prompt box (JAN-994).
 *
 *  It asks, it waits, and it checks: on success it holds a validated layout
 *  and closes Accepted, and the window builds it. It never touches the
 *  publication itself, so a cancelled or failed request leaves nothing
 *  behind. */
class AiDialog : public QDialog
{
    Q_OBJECT
public:
    /** @a current is the publication open now, for its page size and count.
     *  @a openSettings opens Tools ▸ Options on its AI page. */
    AiDialog(const Doc::Publication *current, std::function<void()> openSettings,
             QWidget *parent = nullptr);
    ~AiDialog() override;

    /** After Accepted: what to build, onto what. */
    const Doc::AiLayout::Layout &generatedLayout() const { return m_layout; }
    bool intoNewPublication() const;
    /** The page setup a new publication gets — the current one with the
     *  size chosen here. */
    Doc::PageSetup pageSetup() const;

    /** Re-read the provider and key, after Options has been shown. */
    void refreshProvider();

    void reject() override;

private:
    void generate();
    void finishedWith(const QString &answer);
    void failedWith(const QString &message);
    void setBusy(bool busy);
    void tick();
    void showProblem(const QString &message);
    QSizeF pageSize() const;

    Doc::PageSetup m_currentSetup;
    std::function<void()> m_openSettings;

    QLabel *m_provider = nullptr;
    QPlainTextEdit *m_prompt = nullptr;
    QComboBox *m_size = nullptr;
    QSpinBox *m_pages = nullptr;
    QRadioButton *m_newPublication = nullptr;
    QRadioButton *m_addPages = nullptr;
    QLabel *m_status = nullptr;
    QProgressBar *m_progress = nullptr;
    QPushButton *m_settingsButton = nullptr;
    QPushButton *m_generate = nullptr;
    QPushButton *m_cancel = nullptr;

    App::Ai::Generation *m_generation = nullptr;
    QTimer m_tick;
    QElapsedTimer m_clock;
    QString m_key;
    bool m_ready = false;
    Doc::AiLayout::Layout m_layout;
};
