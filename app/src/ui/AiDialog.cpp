#include "AiDialog.h"

#include "../app/AiKeys.h"
#include "../app/AiProvider.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {

struct Size
{
    const char *label;
    double width; // points
    double height;
};

// The sizes a person most often wants that may not be the one open now.
const Size kSizes[] = {
    {"A4 portrait", 595.28, 841.89},   {"A4 landscape", 841.89, 595.28},
    {"A5 portrait", 419.53, 595.28},   {"A3 portrait", 841.89, 1190.55},
    {"US Letter portrait", 612, 792},  {"US Letter landscape", 792, 612},
};

QString mm(double points)
{
    return QString::number(qRound(points / 72.0 * 25.4));
}

} // namespace

AiDialog::AiDialog(const Doc::Publication *current, std::function<void()> openSettings,
                   QWidget *parent)
    : QDialog(parent), m_openSettings(std::move(openSettings))
{
    setObjectName(QStringLiteral("aiDialog"));
    setWindowTitle(QStringLiteral("Create with AI"));
    m_currentSetup = current ? current->setup() : Doc::PageSetup::a4Portrait();

    auto *layout = new QVBoxLayout(this);

    auto *intro = new QLabel(
        QStringLiteral("Describe the page you want. The AI lays it out as ordinary "
                       "PAGEdesigner frames — every word and shape can be edited "
                       "afterwards, and Edit ▸ Undo takes the whole thing away."),
        this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    m_prompt = new QPlainTextEdit(this);
    m_prompt->setObjectName(QStringLiteral("aiPrompt"));
    m_prompt->setPlaceholderText(QStringLiteral(
        "e.g. A one-page poster for a village summer fête on Saturday 12 July, 2–5pm, "
        "with a dog show, cake stall and live music. Cheerful colours."));
    m_prompt->setMinimumSize(460, 120);
    layout->addWidget(m_prompt, 1);

    auto *form = new QFormLayout;
    m_size = new QComboBox(this);
    m_size->setObjectName(QStringLiteral("aiPageSize"));
    m_size->addItem(QStringLiteral("Same as this publication (%1 × %2 mm)")
                        .arg(mm(m_currentSetup.width), mm(m_currentSetup.height)),
                    QSizeF(m_currentSetup.width, m_currentSetup.height));
    for (const Size &s : kSizes)
        m_size->addItem(QString::fromLatin1(s.label), QSizeF(s.width, s.height));
    form->addRow(QStringLiteral("Page size"), m_size);

    m_pages = new QSpinBox(this);
    m_pages->setObjectName(QStringLiteral("aiPages"));
    m_pages->setRange(1, 12);
    m_pages->setValue(qBound(1, current ? current->pageCount() : 1, 12));
    form->addRow(QStringLiteral("Pages"), m_pages);

    m_newPublication = new QRadioButton(QStringLiteral("Make a new publication"), this);
    m_newPublication->setObjectName(QStringLiteral("aiIntoNew"));
    m_newPublication->setChecked(true);
    m_addPages = new QRadioButton(QStringLiteral("Add the pages to this publication"), this);
    m_addPages->setObjectName(QStringLiteral("aiIntoCurrent"));
    auto *where = new QVBoxLayout;
    where->addWidget(m_newPublication);
    where->addWidget(m_addPages);
    form->addRow(QStringLiteral("Put it in"), where);
    // Pages added to this publication are this publication's size: a
    // publication has one page size.
    connect(m_addPages, &QRadioButton::toggled, this, [this](bool on) {
        if (on)
            m_size->setCurrentIndex(0);
        m_size->setEnabled(!on);
    });
    layout->addLayout(form);

    auto *providerRow = new QHBoxLayout;
    m_provider = new QLabel(this);
    m_provider->setObjectName(QStringLiteral("aiProviderLabel"));
    providerRow->addWidget(m_provider, 1);
    m_settingsButton = new QPushButton(QStringLiteral("AI Settings…"), this);
    m_settingsButton->setObjectName(QStringLiteral("aiSettings"));
    m_settingsButton->setToolTip(QStringLiteral("Tools ▸ Options ▸ AI: which AI, which model, "
                                                "and your key."));
    connect(m_settingsButton, &QPushButton::clicked, this, [this] {
        if (m_openSettings)
            m_openSettings();
        refreshProvider();
    });
    providerRow->addWidget(m_settingsButton);
    layout->addLayout(providerRow);

    m_progress = new QProgressBar(this);
    m_progress->setObjectName(QStringLiteral("aiProgress"));
    m_progress->setRange(0, 0); // a request has no percentage to show
    m_progress->setTextVisible(false);
    m_progress->hide();
    layout->addWidget(m_progress);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("aiStatus"));
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_status);

    auto *buttons = new QDialogButtonBox(this);
    m_generate = buttons->addButton(QStringLiteral("Generate"), QDialogButtonBox::AcceptRole);
    m_generate->setObjectName(QStringLiteral("aiGenerate"));
    m_generate->setDefault(true);
    m_cancel = buttons->addButton(QDialogButtonBox::Cancel);
    m_cancel->setObjectName(QStringLiteral("aiCancel"));
    // Generate is not QDialog::accept: the dialog closes when there is a
    // layout to hand over, not when the button is pressed.
    disconnect(buttons, &QDialogButtonBox::accepted, this, nullptr);
    connect(m_generate, &QPushButton::clicked, this, &AiDialog::generate);
    connect(m_cancel, &QPushButton::clicked, this, &AiDialog::reject);
    layout->addWidget(buttons);

    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, &AiDialog::tick);

    refreshProvider();
    m_prompt->setFocus();
}

AiDialog::~AiDialog() = default;

void AiDialog::refreshProvider()
{
    const App::Ai::Settings s = App::Ai::Settings::fromPreferences();
    const App::Ai::Provider p = App::Ai::provider(s.provider);
    m_provider->setText(QStringLiteral("Using %1%2")
                            .arg(p.label, s.model.isEmpty() ? QString()
                                                            : QStringLiteral(" · ") + s.model));
    QString readError;
    m_key = App::Ai::needsKey(s) ? App::AiKeys::read(s.provider, &readError) : QString();
    QString why = App::Ai::notReady(s, m_key);
    if (!readError.isEmpty())
        why = QStringLiteral("Could not read the key from %1: %2")
                  .arg(App::AiKeys::storeName(), readError);
    m_ready = why.isEmpty();
    m_generate->setEnabled(m_ready);
    if (m_ready)
        m_status->clear();
    else
        showProblem(why);
}

void AiDialog::tick()
{
    m_status->setText(QStringLiteral("Asking %1… %2 s. A full page usually takes under a minute.")
                          .arg(App::Ai::provider(App::Ai::Settings::fromPreferences().provider).label)
                          .arg(m_clock.elapsed() / 1000));
}

void AiDialog::showProblem(const QString &message)
{
    m_status->setText(message);
    m_status->setProperty("problem", true);
}

bool AiDialog::intoNewPublication() const
{
    return m_newPublication->isChecked();
}

QSizeF AiDialog::pageSize() const
{
    return m_size->currentData().toSizeF();
}

Doc::PageSetup AiDialog::pageSetup() const
{
    Doc::PageSetup setup = m_currentSetup;
    const QSizeF size = pageSize();
    if (!qFuzzyCompare(size.width(), setup.width) || !qFuzzyCompare(size.height(), setup.height)) {
        setup.width = size.width();
        setup.height = size.height();
    }
    return setup;
}

void AiDialog::setBusy(bool busy)
{
    m_prompt->setReadOnly(busy);
    m_size->setEnabled(!busy && !m_addPages->isChecked());
    m_pages->setEnabled(!busy);
    m_newPublication->setEnabled(!busy);
    m_addPages->setEnabled(!busy);
    m_settingsButton->setEnabled(!busy);
    m_generate->setEnabled(!busy && m_ready);
    m_progress->setVisible(busy);
    m_cancel->setText(busy ? QStringLiteral("Stop") : QStringLiteral("Cancel"));
    if (busy) {
        m_clock.start();
        m_tick.start();
        tick();
    } else {
        m_tick.stop();
    }
}

void AiDialog::generate()
{
    if (m_generation && m_generation->isRunning())
        return;
    // The settings may have changed in another window since this opened.
    refreshProvider();
    if (!m_ready)
        return; // refreshProvider has said why; nothing is sent
    const QString request = m_prompt->toPlainText().trimmed();
    if (request.isEmpty()) {
        showProblem(QStringLiteral("Say what the page is for first."));
        m_prompt->setFocus();
        return;
    }
    delete m_generation;
    m_generation = new App::Ai::Generation(App::Ai::Settings::fromPreferences(), m_key, this);
    connect(m_generation, &App::Ai::Generation::finished, this, &AiDialog::finishedWith);
    connect(m_generation, &App::Ai::Generation::failed, this, &AiDialog::failedWith);
    m_status->setProperty("problem", false);
    setBusy(true);
    m_generation->start(Doc::AiLayout::systemPrompt(),
                        Doc::AiLayout::userPrompt(request, pageSize(), m_pages->value()));
}

void AiDialog::finishedWith(const QString &answer)
{
    setBusy(false);
    QString error;
    Doc::AiLayout::Layout layout;
    if (!Doc::AiLayout::parse(answer, pageSize(), m_pages->value(), &layout, &error)) {
        showProblem(error);
        return;
    }
    m_layout = layout;
    accept();
}

void AiDialog::failedWith(const QString &message)
{
    setBusy(false);
    showProblem(message);
}

void AiDialog::reject()
{
    // Stop rather than close while a request is out: the first press is
    // "never mind this one", not "and throw away what I typed".
    if (m_generation && m_generation->isRunning()) {
        m_generation->cancel();
        setBusy(false);
        m_status->setText(QStringLiteral("Stopped. Nothing was made."));
        return;
    }
    QDialog::reject();
}
