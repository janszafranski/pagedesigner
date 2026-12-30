#include "TranslateDialog.h"

#include "../pic/Inpaint.h"
#include "../text/TextStyles.h"
#include "../text/Translate.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

#include <atomic>

namespace TranslateDialog {

namespace {

namespace Tr = Text::Translate;

const QString kTitle = QStringLiteral("Translate Publication");

/** Run @a work on a worker thread, keeping this one's events going. */
void runAside(const std::function<void()> &work)
{
    QEventLoop loop;
    QThread *thread = QThread::create(work);
    QObject::connect(thread, &QThread::finished, &loop, &QEventLoop::quit);
    thread->start();
    loop.exec();
    thread->wait();
    delete thread;
}

QString megabytes(qint64 bytes)
{
    return QString::number(qRound(bytes / 1e6));
}

/** Each model of @a route on disk, fetching the missing ones after saying
 *  how big they are and what their licence is. */
bool haveModels(QWidget *parent, const QVector<const Tr::Pair *> &route)
{
    QString why;
    if (!Pic::Inpaint::isSupported(&why)) {
        QMessageBox::information(parent, kTitle, why);
        return false;
    }
    QVector<const Tr::Pair *> missing;
    qint64 bytes = 0;
    for (const Tr::Pair *p : route)
        if (!Tr::isInstalled(*p)) {
            missing << p;
            bytes += p->bytes();
        }
    if (missing.isEmpty())
        return true;

    QStringList names, licences;
    for (const Tr::Pair *p : std::as_const(missing)) {
        names << QStringLiteral("%1 → %2").arg(Tr::languageName(p->from), Tr::languageName(p->to));
        licences << p->licence;
    }
    licences.removeDuplicates();
    if (QMessageBox::question(
            parent, kTitle,
            QStringLiteral("Translating is done on this computer by Opus-MT, translation models "
                           "from the University of Helsinki. They are free (%1 licence) and each "
                           "language pair is downloaded once: <b>%2 MB</b> from Hugging Face "
                           "for %3.<br><br>They are kept in %4 with their licence beside them, "
                           "and after that translating works without the internet. No text "
                           "leaves this computer.<br><br>Download now?")
                .arg(licences.join(QStringLiteral(", ")), megabytes(bytes),
                     names.join(QStringLiteral(" and ")),
                     QDir::toNativeSeparators(Tr::modelRoot())))
        != QMessageBox::Yes)
        return false;

    QProgressDialog fetching(QStringLiteral("Downloading…"), QStringLiteral("Cancel"), 0, 1000,
                             parent);
    fetching.setWindowTitle(kTitle);
    fetching.setWindowModality(Qt::WindowModal);
    fetching.setMinimumDuration(0);
    fetching.setValue(0);
    qint64 before = 0;
    for (const Tr::Pair *p : std::as_const(missing)) {
        QString error;
        const bool ok = Tr::download(
            *p,
            [&](qint64 got, qint64) {
                fetching.setValue(int(1000 * (before + got) / qMax<qint64>(1, bytes)));
                fetching.setLabelText(QStringLiteral("Downloading %1 → %2… %3 of %4 MB")
                                          .arg(Tr::languageName(p->from), Tr::languageName(p->to))
                                          .arg((before + got) / 1e6, 0, 'f', 1)
                                          .arg(bytes / 1e6, 0, 'f', 1));
                return !fetching.wasCanceled();
            },
            &error);
        if (!ok) {
            const bool cancelled = fetching.wasCanceled();
            fetching.close();
            if (!cancelled)
                QMessageBox::warning(parent, kTitle, error);
            return false;
        }
        before += p->bytes();
    }
    return true;
}

/** Every one of @a sentences through @a route's models in turn, under a
 *  progress bar with Cancel. */
bool translateAll(QWidget *parent, const QVector<const Tr::Pair *> &route,
                  const QStringList &sentences, QHash<QString, QString> *done)
{
    QProgressDialog busy(QStringLiteral("Loading the translation model…"),
                         QStringLiteral("Cancel"), 0, 0, parent);
    busy.setWindowTitle(kTitle);
    busy.setWindowModality(Qt::WindowModal);
    busy.setMinimumDuration(0);
    busy.show();
    QApplication::processEvents();

    QStringList text = sentences;
    const int steps = int(route.size()) * int(sentences.size());
    std::atomic<int> at{0};
    std::atomic<bool> stop{false};
    QString error;
    for (int r = 0; r < route.size(); ++r) {
        const Tr::Pair *p = route.at(r);
        Tr::Engine engine;
        bool ok = false;
        runAside([&] { ok = engine.load(*p, &error); });
        if (!ok) {
            busy.close();
            QMessageBox::warning(parent, kTitle, error);
            return false;
        }
        if (busy.wasCanceled())
            return false;
        busy.setMaximum(steps);
        const QString doing =
            route.size() == 1
                ? QStringLiteral("Translating into %1").arg(Tr::languageName(p->to))
                : QStringLiteral("Translating into %1 (step %2 of %3)")
                      .arg(Tr::languageName(p->to))
                      .arg(r + 1)
                      .arg(route.size());
        const QMetaObject::Connection cancel =
            QObject::connect(&busy, &QProgressDialog::canceled, parent, [&] {
                stop = true;
                engine.cancel();
            });
        QTimer tick;
        QObject::connect(&tick, &QTimer::timeout, &busy, [&] {
            busy.setValue(at);
            busy.setLabelText(QStringLiteral("%1, sentence %2 of %3…")
                                  .arg(doing)
                                  .arg(qMin(at.load() - r * int(sentences.size()) + 1,
                                            int(sentences.size())))
                                  .arg(sentences.size()));
        });
        tick.start(100);
        bool failed = false;
        runAside([&] {
            for (int i = 0; i < text.size() && !stop; ++i) {
                const QString out = engine.translate(text.at(i), &error);
                if (out.isNull()) {
                    failed = !stop;
                    return;
                }
                text[i] = out;
                ++at;
            }
        });
        tick.stop();
        QObject::disconnect(cancel);
        if (stop)
            return false;
        if (failed) {
            busy.close();
            QMessageBox::warning(parent, kTitle, error);
            return false;
        }
    }
    busy.close();
    for (int i = 0; i < sentences.size(); ++i)
        done->insert(sentences.at(i), text.at(i));
    return true;
}

} // namespace

QString languageOf(const Doc::Publication &publication)
{
    QHash<QString, int> counts;
    const Text::StyleSheet &styles = publication.textStyles();
    for (const QString &id : publication.storyIds()) {
        const Text::Story *story = publication.story(id);
        if (!story)
            continue;
        for (const Text::Paragraph &p : story->paragraphs)
            for (const Text::Run &run : p.runs)
                counts[Tr::codeOf(styles.resolve(*story, p, run.format).language)] += run.length;
    }
    QString best = QStringLiteral("en");
    int most = 0;
    for (auto it = counts.cbegin(); it != counts.cend(); ++it)
        if (it.value() > most && Tr::pair(it.key(), QStringLiteral("en"))) {
            most = it.value();
            best = it.key();
        }
    return best;
}

Outcome run(QWidget *parent, const Doc::Publication &publication)
{
    Outcome outcome;
    const QStringList sentences = publication.sentencesToTranslate();
    if (sentences.isEmpty()) {
        QMessageBox::information(parent, kTitle,
                                 QStringLiteral("There are no words in this publication to "
                                                "translate."));
        return outcome;
    }

    QDialog dialog(parent);
    dialog.setWindowTitle(kTitle);
    dialog.setObjectName(QStringLiteral("dialog:translate-publication"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *from = new QComboBox(&dialog);
    from->setObjectName(QStringLiteral("translate.from"));
    auto *to = new QComboBox(&dialog);
    to->setObjectName(QStringLiteral("translate.to"));
    form->addRow(QStringLiteral("&From:"), from);
    form->addRow(QStringLiteral("&Into:"), to);
    layout->addLayout(form);
    auto *about = new QLabel(&dialog);
    about->setObjectName(QStringLiteral("translate.about"));
    about->setWordWrap(true);
    about->setMinimumWidth(380);
    layout->addWidget(about);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    box->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Translate"));
    QObject::connect(box, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(box);

    const QVector<Tr::Language> languages = Tr::languages();
    for (const Tr::Language &l : languages)
        if (!Tr::targets(l.code).isEmpty())
            from->addItem(l.name, l.code);
    from->setCurrentIndex(qMax(0, from->findData(languageOf(publication))));

    QSettings settings;
    const QString remembered =
        settings.value(QStringLiteral("translate/into"), QStringLiteral("de")).toString();
    const auto fillTargets = [&] {
        const QString was = to->currentData().toString();
        to->clear();
        for (const QString &code : Tr::targets(from->currentData().toString()))
            to->addItem(Tr::languageName(code), code);
        int i = to->findData(was.isEmpty() ? remembered : was);
        to->setCurrentIndex(qMax(0, i));
    };
    const auto describe = [&] {
        const auto route =
            Tr::route(from->currentData().toString(), to->currentData().toString());
        qint64 download = 0;
        for (const Tr::Pair *p : route)
            if (!Tr::isInstalled(*p))
                download += p->bytes();
        QString text = QStringLiteral("%1 sentence%2 will be translated on this computer, and the "
                                      "translation opens as a copy in a new window: this "
                                      "publication is not changed. Styles are kept; check the "
                                      "frames listed afterwards, whose text no longer fits.")
                           .arg(sentences.size())
                           .arg(sentences.size() == 1 ? QString() : QStringLiteral("s"));
        if (route.size() == 2)
            text += QStringLiteral("<br><br>There is no direct model for this pair, so it goes "
                                   "through English.");
        text += download > 0
            ? QStringLiteral("<br><br>The first time: a free model of <b>%1 MB</b> to download.")
                  .arg(megabytes(download))
            : QStringLiteral("<br><br>The model is on this computer.");
        about->setText(text);
        box->button(QDialogButtonBox::Ok)->setEnabled(!route.isEmpty());
    };
    QObject::connect(from, &QComboBox::currentIndexChanged, &dialog, [&] {
        fillTargets();
        describe();
    });
    QObject::connect(to, &QComboBox::currentIndexChanged, &dialog, [&] { describe(); });
    fillTargets();
    describe();

    if (dialog.exec() != QDialog::Accepted)
        return outcome;
    outcome.from = from->currentData().toString();
    outcome.to = to->currentData().toString();
    settings.setValue(QStringLiteral("translate/into"), outcome.to);

    const auto route = Tr::route(outcome.from, outcome.to);
    if (route.isEmpty() || !haveModels(parent, route))
        return outcome;
    QElapsedTimer clock;
    clock.start();
    if (!translateAll(parent, route, sentences, &outcome.done))
        return outcome;
    outcome.seconds = clock.elapsed() / 1000.0;
    outcome.ok = true;
    return outcome;
}

} // namespace TranslateDialog
