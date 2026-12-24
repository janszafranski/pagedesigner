#include "SocialDialogs.h"

#include "AppDialogs.h"

#include "../app/Collection.h"
#include "../doc/Publication.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTabWidget>
#include <QVBoxLayout>

namespace SocialDialogs {

namespace {

const QString kName = QStringLiteral("SOCIALscheduler");

/** Characters as the platform counts them: Mastodon and X count every link
 *  as 23 whatever its length — the same rule `connectors.count()` applies. */
int countFor(const QString &platform, const QString &text)
{
    if (platform == QLatin1String("mastodon") || platform == QLatin1String("x")) {
        QString t = text;
        t.replace(QRegularExpression(QStringLiteral("https?://\\S+")), QString(23, QLatin1Char('x')));
        return int(t.size());
    }
    return int(text.size());
}

QString jobDirectory()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QString dir = base + QStringLiteral("/social/")
                        + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
    QDir().mkpath(dir);
    return dir;
}

} // namespace

QString schedulerCommand()
{
    const QString env = qEnvironmentVariable("PAGEDESIGNER_SOCIALSCHEDULER");
    if (!env.isEmpty())
        return QFileInfo(env).isExecutable() ? env : QString();
    return App::Collection::commandPath(QStringLiteral("socialscheduler"));
}

bool openScheduler(QWidget *parent, const QStringList &args)
{
    const QString command = schedulerCommand();
    if (command.isEmpty() || !QProcess::startDetached(command, args)) {
        AppDialogs::siblingNotInstalled(parent, kName);
        return false;
    }
    return true;
}

PublishDialog::PublishDialog(QWidget *parent, const Doc::Publication *publication)
    : QDialog(parent)
    , m_publication(publication)
{
    setObjectName(QStringLiteral("publishToSocialMediaDialog"));
    setWindowTitle(QStringLiteral("Publish to Social Media"));
    resize(980, 680);

    auto *outer = new QHBoxLayout(this);
    auto *left = new QVBoxLayout;
    outer->addLayout(left, 1);

    // Which pages.
    const int count = publication ? publication->pageCount() : 0;
    const int current = publication ? publication->currentPageIndex() : 0;
    auto *pagesBox = new QGroupBox(QStringLiteral("Pages"));
    auto *pg = new QHBoxLayout(pagesBox);
    m_range = new QButtonGroup(this);
    auto *thisPage = new QRadioButton(QStringLiteral("This page (%1)").arg(current + 1));
    auto *allPages = new QRadioButton(QStringLiteral("All %1 pages").arg(count));
    auto *someRange = new QRadioButton(QStringLiteral("Pages"));
    thisPage->setToolTip(QStringLiteral("One picture, of the page on screen"));
    allPages->setToolTip(QStringLiteral("One picture per page — a carousel where the network has one"));
    someRange->setToolTip(QStringLiteral("One picture per page in the range"));
    m_range->addButton(thisPage, 0);
    m_range->addButton(allPages, 1);
    m_range->addButton(someRange, 2);
    thisPage->setChecked(true);
    allPages->setEnabled(count > 1);
    m_from = new QSpinBox;
    m_to = new QSpinBox;
    for (QSpinBox *s : {m_from, m_to}) {
        s->setRange(1, qMax(1, count));
        s->setToolTip(QStringLiteral("Page numbers, the first and the last"));
    }
    m_from->setValue(current + 1);
    m_to->setValue(qMin(count, current + 4));
    pg->addWidget(thisPage);
    pg->addWidget(allPages);
    pg->addWidget(someRange);
    pg->addWidget(m_from);
    pg->addWidget(new QLabel(QStringLiteral("to")));
    pg->addWidget(m_to);
    pg->addStretch(1);
    left->addWidget(pagesBox);

    // What size.
    auto *form = new QFormLayout;
    m_size = new QComboBox;
    for (const Out::SocialSize &s : Out::socialSizes())
        m_size->addItem(QStringLiteral("%1 (%2 × %3)").arg(s.label).arg(s.pixels.width()).arg(s.pixels.height()),
                        s.pixels);
    m_size->setToolTip(QStringLiteral("The shape the network shows a picture at"));
    m_crop = new QCheckBox(QStringLiteral("Fill the shape, trimming the page's edges"));
    m_crop->setToolTip(QStringLiteral("Off: the whole page, with white either side. "
                                      "On: no white, but the edges of the page are cut off."));
    form->addRow(QStringLiteral("Size"), m_size);
    form->addRow(QString(), m_crop);

    // What it says.
    m_text = new QPlainTextEdit;
    m_text->setObjectName(QStringLiteral("socialCaption"));
    m_text->setPlaceholderText(QStringLiteral("What the post says"));
    m_text->setToolTip(QStringLiteral("The words that go with the pictures"));
    if (publication && !publication->filePath().isEmpty())
        m_text->setPlainText(QFileInfo(publication->filePath()).completeBaseName());
    m_text->setMaximumHeight(110);
    form->addRow(QStringLiteral("Caption"), m_text);
    m_tags = new QLineEdit;
    m_tags->setObjectName(QStringLiteral("socialHashtags"));
    m_tags->setPlaceholderText(QStringLiteral("fair crafts community"));
    m_tags->setToolTip(QStringLiteral("Words to tag the post with; the # is added for you"));
    form->addRow(QStringLiteral("Hashtags"), m_tags);
    m_alt = new QPlainTextEdit;
    m_alt->setObjectName(QStringLiteral("socialAltText"));
    m_alt->setToolTip(QStringLiteral("Read aloud to people who cannot see the picture. "
                                     "Starts as the words on the page."));
    m_alt->setPlainText(Out::socialPageText(publication, current).left(1000));
    m_alt->setMaximumHeight(90);
    form->addRow(QStringLiteral("Alt text"), m_alt);
    left->addLayout(form);

    // Where.
    left->addWidget(new QLabel(QStringLiteral("Post to")));
    m_accounts = new QListWidget;
    m_accounts->setToolTip(QStringLiteral("The accounts connected in SOCIALscheduler"));
    m_accounts->setMaximumHeight(130);
    left->addWidget(m_accounts);
    m_accountsNote = new QLabel;
    m_accountsNote->setWordWrap(true);
    left->addWidget(m_accountsNote);
    auto *connectAccounts = new QPushButton(QStringLiteral("Connect Accounts…"));
    connectAccounts->setObjectName(QStringLiteral("socialConnectAccounts"));
    connectAccounts->setToolTip(QStringLiteral("Open SOCIALscheduler, where you sign in to a "
                                               "network in your own browser"));
    connect(connectAccounts, &QPushButton::clicked, this, [this] { openScheduler(this); });
    left->addWidget(connectAccounts, 0, Qt::AlignLeft);

    // The preview.
    m_preview = new QTabWidget;
    m_preview->setMinimumWidth(380);
    outer->addWidget(m_preview, 1);

    auto *buttons = new QDialogButtonBox;
    m_postNow = buttons->addButton(QStringLiteral("Post Now"), QDialogButtonBox::AcceptRole);
    m_postNow->setToolTip(QStringLiteral("Send it to the chosen accounts straight away"));
    m_toScheduler = buttons->addButton(QStringLiteral("Send to Scheduler…"), QDialogButtonBox::ActionRole);
    m_toScheduler->setToolTip(QStringLiteral("Open it in SOCIALscheduler to pick a time, "
                                             "queue it or keep it as a draft"));
    auto *cancel = buttons->addButton(QDialogButtonBox::Cancel);
    cancel->setToolTip(QStringLiteral("Close without posting anything"));
    left->addWidget(buttons);

    const auto finish = [this](const QString &when) {
        const QString message = send(when);
        if (!message.isEmpty())
            QMessageBox::information(this, windowTitle(), message);
        if (!message.startsWith(QStringLiteral("Could not")))
            accept();
    };
    connect(m_postNow, &QPushButton::clicked, this, [finish] { finish(QStringLiteral("now")); });
    connect(m_toScheduler, &QPushButton::clicked, this,
            [finish] { finish(QStringLiteral("scheduler")); });
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);

    connect(m_text, &QPlainTextEdit::textChanged, this, &PublishDialog::updatePreview);
    connect(m_tags, &QLineEdit::textChanged, this, &PublishDialog::updatePreview);
    connect(m_size, &QComboBox::currentIndexChanged, this, &PublishDialog::updatePreview);
    connect(m_crop, &QCheckBox::toggled, this, &PublishDialog::updatePreview);
    connect(m_range, &QButtonGroup::idClicked, this, &PublishDialog::updatePreview);
    connect(m_accounts, &QListWidget::itemChanged, this, &PublishDialog::updatePreview);

    loadAccounts();
    updatePreview();
}

void PublishDialog::loadAccounts()
{
    m_accounts->clear();
    const QString command = schedulerCommand();
    if (command.isEmpty()) {
        m_accountsNote->setText(QStringLiteral(
            "“just a… SOCIALscheduler” is not installed, and it is what holds your accounts "
            "and sends the posts. Install it from the CREATORsuite launcher or run "
            "apps/socialscheduler/install.sh from the collection."));
        m_postNow->setEnabled(false);
        m_toScheduler->setEnabled(false);
        return;
    }
    QProcess p;
    p.start(command, {QStringLiteral("--accounts-json")});
    if (!p.waitForFinished(20000) || p.exitCode() != 0) {
        m_accountsNote->setText(QStringLiteral("SOCIALscheduler did not answer: %1")
                                    .arg(QString::fromUtf8(p.readAllStandardError()).trimmed()));
        m_postNow->setEnabled(false);
        return;
    }
    m_state = QJsonDocument::fromJson(p.readAllStandardOutput()).object();
    const QJsonObject platforms = m_state.value(QStringLiteral("platforms")).toObject();
    QStringList have;
    for (const QJsonValue &v : m_state.value(QStringLiteral("accounts")).toArray()) {
        const QJsonObject a = v.toObject();
        const QString platform = a.value(QStringLiteral("platform")).toString();
        auto *item = new QListWidgetItem(
            QStringLiteral("%1 — %2")
                .arg(platforms.value(platform).toObject().value(QStringLiteral("label")).toString(platform),
                     a.value(QStringLiteral("name")).toString()));
        item->setData(Qt::UserRole, a.value(QStringLiteral("id")).toString());
        item->setData(Qt::UserRole + 1, platform);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
        m_accounts->addItem(item);
        have << platform;
    }
    m_connected = m_accounts->count();
    // And every network SOCIALscheduler can post to that has no account yet,
    // greyed and not tickable, so the dialog shows all of what it can do and
    // not only what is set up (JAN-1003 a: "I don't see the Publish options").
    for (auto it = platforms.constBegin(); it != platforms.constEnd(); ++it) {
        if (have.contains(it.key()))
            continue;
        auto *item = new QListWidgetItem(
            QStringLiteral("%1 — not connected")
                .arg(it.value().toObject().value(QStringLiteral("label")).toString(it.key())));
        item->setData(Qt::UserRole + 1, it.key());
        item->setFlags(Qt::ItemIsEnabled);
        item->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
        item->setToolTip(QStringLiteral("Connect Accounts… opens SOCIALscheduler to sign in"));
        m_accounts->addItem(item);
    }
    if (m_connected == 0) {
        m_accountsNote->setText(QStringLiteral(
            "No accounts are connected yet, so the preview shows every network. Connect "
            "Accounts… opens SOCIALscheduler — you sign in there, in your own browser, and "
            "the login stays in your keyring."));
        m_postNow->setEnabled(false);
    } else {
        m_accountsNote->setText(QStringLiteral("Background posting: %1.")
                                    .arg(m_state.value(QStringLiteral("background")).toString()));
    }
}

QList<int> PublishDialog::pages() const
{
    const int count = m_publication ? m_publication->pageCount() : 0;
    QList<int> out;
    switch (m_range->checkedId()) {
    case 1:
        for (int i = 0; i < count; ++i)
            out << i;
        break;
    case 2:
        for (int i = qMin(m_from->value(), m_to->value()); i <= qMax(m_from->value(), m_to->value()); ++i)
            out << i - 1;
        break;
    default:
        out << (m_publication ? m_publication->currentPageIndex() : 0);
    }
    return out;
}

QStringList PublishDialog::chosenAccounts() const
{
    QStringList out;
    for (int i = 0; i < m_accounts->count(); ++i)
        if (m_accounts->item(i)->checkState() == Qt::Checked)
            out << m_accounts->item(i)->data(Qt::UserRole).toString();
    return out;
}

QStringList PublishDialog::chosenPlatforms() const
{
    QStringList out;
    for (int i = 0; i < m_accounts->count(); ++i) {
        const QString p = m_accounts->item(i)->data(Qt::UserRole + 1).toString();
        if (m_accounts->item(i)->checkState() == Qt::Checked && !out.contains(p))
            out << p;
    }
    // Nothing ticked: every network, so the preview is of all the choices.
    if (out.isEmpty())
        out = m_state.value(QStringLiteral("platforms")).toObject().keys();
    if (out.isEmpty())
        out << QStringLiteral("mastodon") << QStringLiteral("bluesky");
    return out;
}

QString PublishDialog::caption() const
{
    // The same join `scheduler_core.submit_job()` does, so the count here is
    // the count the platform sees.
    QStringList tags;
    for (QString t : m_tags->text().split(QRegularExpression(QStringLiteral("[\\s,]+")),
                                         Qt::SkipEmptyParts)) {
        while (t.startsWith(QLatin1Char('#')))
            t.remove(0, 1);
        if (!t.isEmpty())
            tags << QLatin1Char('#') + t;
    }
    const QString text = m_text->toPlainText().trimmed();
    if (tags.isEmpty())
        return text;
    return (text + QStringLiteral("\n\n") + tags.join(QLatin1Char(' '))).trimmed();
}

QSize PublishDialog::chosenSize() const
{
    return m_size->currentData().toSize();
}

void PublishDialog::updatePreview()
{
    const int keep = m_preview->currentIndex();
    while (m_preview->count()) {
        QWidget *w = m_preview->widget(0);
        m_preview->removeTab(0);
        w->deleteLater();
    }
    const QList<int> pageList = pages();
    const QSize size = chosenSize();
    const QImage first = Out::renderForSocial(m_publication, pageList.value(0), size,
                                              m_crop->isChecked() ? Out::SocialFit::Crop
                                                                  : Out::SocialFit::Pad);
    const QPixmap thumb = QPixmap::fromImage(first.scaled(360, 360, Qt::KeepAspectRatio,
                                                          Qt::SmoothTransformation));
    const QJsonObject platforms = m_state.value(QStringLiteral("platforms")).toObject();
    const QString text = caption();
    bool anyOver = false;
    for (const QString &platform : chosenPlatforms()) {
        const QJsonObject info = platforms.value(platform).toObject();
        const QString label = info.value(QStringLiteral("label")).toString(platform);
        const int limit = info.value(QStringLiteral("limit")).toInt(platform == QLatin1String("bluesky") ? 300 : 500);
        const int maxImages = info.value(QStringLiteral("maxImages")).toInt(4);
        const int n = countFor(platform, text);
        anyOver = anyOver || n > limit;

        auto *page = new QWidget;
        auto *v = new QVBoxLayout(page);
        auto *picture = new QLabel;
        picture->setPixmap(thumb);
        picture->setAlignment(Qt::AlignCenter);
        v->addWidget(picture);
        QStringList notes;
        notes << QStringLiteral("%1 × %2 pixels").arg(size.width()).arg(size.height());
        if (pageList.size() > 1)
            notes << (maxImages == 0 ? QStringLiteral("%1 takes no pictures from here").arg(label)
                      : pageList.size() > maxImages
                          ? QStringLiteral("%1 pages — %2 takes the first %3")
                                .arg(pageList.size()).arg(label).arg(maxImages)
                          : QStringLiteral("%1 pictures").arg(pageList.size()));
        v->addWidget(new QLabel(notes.join(QStringLiteral(" · "))));
        auto *words = new QLabel(text.isEmpty() ? QStringLiteral("(no caption)") : text);
        words->setWordWrap(true);
        words->setTextInteractionFlags(Qt::TextSelectableByMouse);
        v->addWidget(words);
        auto *counter = new QLabel(QStringLiteral("%1 of %2 characters%3")
                                       .arg(n)
                                       .arg(limit)
                                       .arg(n > limit ? QStringLiteral(" — too long for %1").arg(label)
                                                      : QString()));
        counter->setObjectName(QStringLiteral("socialCount-%1").arg(platform));
        counter->setProperty("over", n > limit);
        v->addWidget(counter);
        v->addStretch(1);
        m_preview->addTab(page, n > limit ? QStringLiteral("%1 ⚠").arg(label) : label);
    }
    if (keep >= 0 && keep < m_preview->count())
        m_preview->setCurrentIndex(keep);
    if (m_connected > 0)
        m_postNow->setEnabled(!anyOver && !chosenAccounts().isEmpty());
}

Out::SocialJob PublishDialog::buildJob(const QString &dir, const QString &when) const
{
    Out::SocialJob job;
    job.when = when;
    job.accounts = chosenAccounts();
    job.text = m_text->toPlainText().trimmed();
    for (QString t : m_tags->text().split(QRegularExpression(QStringLiteral("[\\s,]+")),
                                         Qt::SkipEmptyParts)) {
        while (t.startsWith(QLatin1Char('#')))
            t.remove(0, 1);
        if (!t.isEmpty())
            job.hashtags << t;
    }
    if (m_publication && !m_publication->filePath().isEmpty())
        job.title = QFileInfo(m_publication->filePath()).completeBaseName();
    const QList<int> pageList = pages();
    const QString alt = m_alt->toPlainText().trimmed();
    for (int i = 0; i < pageList.size(); ++i) {
        const int page = pageList.at(i);
        const QImage image = Out::renderForSocial(m_publication, page, chosenSize(),
                                                  m_crop->isChecked() ? Out::SocialFit::Crop
                                                                      : Out::SocialFit::Pad);
        const QString path = QStringLiteral("%1/page-%2.png").arg(dir).arg(page + 1, 3, 10, QLatin1Char('0'));
        image.save(path, "PNG");
        // The page's own words for any page after the first: the alt text the
        // user edited describes the page they were looking at.
        QString text = i == 0 ? alt : Out::socialPageText(m_publication, page).left(1000);
        if (text.isEmpty())
            text = QStringLiteral("Page %1").arg(page + 1);
        job.media.append({path, text});
    }
    return job;
}

QString PublishDialog::send(const QString &when)
{
    const QString command = schedulerCommand();
    if (command.isEmpty())
        return QStringLiteral("Could not find SOCIALscheduler.");
    const QString dir = jobDirectory();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const Out::SocialJob job = buildJob(dir, when == QLatin1String("now") ? QStringLiteral("now")
                                                                           : QStringLiteral("queue"));
    const QString jobPath = dir + QStringLiteral("/job.json");
    QFile f(jobPath);
    if (!f.open(QIODevice::WriteOnly)) {
        QApplication::restoreOverrideCursor();
        return QStringLiteral("Could not write %1.").arg(jobPath);
    }
    f.write(QJsonDocument(job.toJson()).toJson());
    f.close();

    if (when != QLatin1String("now")) {
        QApplication::restoreOverrideCursor();
        if (!QProcess::startDetached(command, {QStringLiteral("--compose"), jobPath}))
            return QStringLiteral("Could not start SOCIALscheduler.");
        return QString();
    }

    QProcess p;
    p.start(command, {QStringLiteral("--submit"), jobPath});
    const bool finished = p.waitForFinished(180000);
    QApplication::restoreOverrideCursor();
    if (!finished || p.exitCode() != 0)
        return QStringLiteral("Could not post: %1")
            .arg(QString::fromUtf8(p.readAllStandardError()).trimmed());
    const QJsonObject result = QJsonDocument::fromJson(p.readAllStandardOutput()).object();
    const QJsonObject results = result.value(QStringLiteral("results")).toObject();
    QStringList lines;
    for (int i = 0; i < m_accounts->count(); ++i) {
        const QString id = m_accounts->item(i)->data(Qt::UserRole).toString();
        if (!results.contains(id))
            continue;
        const QJsonObject r = results.value(id).toObject();
        lines << QStringLiteral("%1: %2").arg(m_accounts->item(i)->text(),
                                              r.value(QStringLiteral("ok")).toBool()
                                                  ? QStringLiteral("posted — %1").arg(r.value(QStringLiteral("url")).toString())
                                                  : QStringLiteral("FAILED — %1").arg(r.value(QStringLiteral("error")).toString()));
    }
    const bool ok = result.value(QStringLiteral("status")).toString() == QLatin1String("sent");
    return (ok ? QStringLiteral("Posted.\n\n") : QStringLiteral("Not every account took it. "
                                                                "SOCIALscheduler's History can retry it.\n\n"))
           + lines.join(QLatin1Char('\n'));
}

} // namespace SocialDialogs
