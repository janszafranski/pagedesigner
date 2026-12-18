#include "ImagesPanel.h"

#include "../Hints.h"
#include "../IconLoader.h"
#include "../Tokens.h"
#include "../doc/UndoStack.h"
#include "../pic/ImageStore.h"
#include "CanvasView.h"
#include "PanelCensus.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QDialog>
#include <QDialogButtonBox>
#include <QToolButton>
#include <QVBoxLayout>

using Use = Doc::Publication::PictureUse;

namespace {

/** §11.3's name for this panel, which is also the key its controls are
 *  censused under (JAN-632). */
const QLatin1String kPanel("images");

QColor token(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

/** The one-line description of a picture's state, which is the thing a person
 *  is reading the panel for. */
QString stateOf(const Use &use)
{
    if (use.empty)
        return QStringLiteral("empty frame");
    if (use.missing)
        return QStringLiteral("MISSING");
    if (use.outOfDate)
        return QStringLiteral("changed on disk");
    return use.embedded ? QStringLiteral("embedded") : QStringLiteral("linked");
}

QString whereOf(const Use &use)
{
    return use.masterId.isEmpty() ? QStringLiteral("page %1").arg(use.page + 1)
                                  : QStringLiteral("a master page");
}

} // namespace

ImagesPanel::ImagesPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("panel:images"));
    build();
}

void ImagesPanel::build()
{
    auto *layout = new QVBoxLayout(this);
    const int pad = Tokens::px(QStringLiteral("space-4"), 8);   // the panel body inset
    layout->setContentsMargins(pad, pad, pad, pad);
    layout->setSpacing(4);

    auto *top = new QHBoxLayout;
    m_filter = new QLineEdit(this);
    // Deliberately *not* wired, and deliberately not named for the census
    // either. §11.3 specifies a Filter for this panel and this is it, but
    // nothing drives it: `refresh()` reads `m_filter->text()` and refresh is
    // only ever reached from the publication changing, so typing in the box
    // does nothing at all until something else happens to the document. The
    // census reports `images` as 7 of 8 with "Filter" outstanding for exactly
    // that reason — this is the first inert panel control JAN-632 has found,
    // and it is JAN-658's to fix, not this card's to quietly paper over. The
    // existing panel test gets its filtering by calling refresh() by hand
    // afterwards, which is how this survived.
    m_filter->setObjectName(QStringLiteral("imagesFilter"));
    m_filter->setPlaceholderText(QStringLiteral("Filter"));
    top->addWidget(m_filter, 1);

    // One specified control made of three exclusive buttons, so all three
    // carry the one name §11.3 gives it and all three are wired here, in the
    // shared helper, rather than beside each call. A person picks a segment by
    // its face, which is how the test reaches them too.
    const auto segment = [this, top](const QString &label, bool checked) {
        auto *button = new QToolButton(this);
        button->setText(label);
        button->setCheckable(true);
        button->setChecked(checked);
        button->setAutoExclusive(true);
        top->addWidget(button);
        PanelCensus::wire(button, kPanel, QStringLiteral("Show"), &QToolButton::toggled, this,
                          [this](bool on) {
                              if (on)
                                  refresh();
                          });
        return button;
    };
    m_showAll = segment(QStringLiteral("All"), true);
    m_showLinked = segment(QStringLiteral("Linked"), false);
    m_showEmbedded = segment(QStringLiteral("Embedded"), false);
    layout->addLayout(top);

    m_grid = new QListWidget(this);
    m_grid->setViewMode(QListView::IconMode);
    // 72px cells, as §11.3 specifies.
    m_grid->setIconSize(QSize(72, 72));
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setSpacing(4);
    m_grid->setMinimumHeight(96);
    // The read claim, and the one place in the census so far that has needed
    // one. Picking a picture is not meant to do anything by itself — §11.3
    // gives this panel a separate "Go to Picture" precisely so that it does
    // not — but the current cell is what all four action buttons act on, so
    // the panel takes the value when one of them is pressed. There is no
    // connection to make and the control is not inert.
    PanelCensus::claimRead(m_grid, kPanel, QStringLiteral("Pictures"),
                           QStringLiteral("its current cell is what Go to Picture, Relink, "
                                          "Embed and Extract act on"));
    layout->addWidget(m_grid, 1);

    auto *bottom = new QHBoxLayout;
    const auto action = [this, bottom](const QString &label, const QString &icon,
                                       auto &&handler) {
        auto *button = new QToolButton(this);
        button->setToolTip(Hints::tipFor(label));
        button->setProperty("specLabel", label);
        const QIcon loaded = Icons::icon(icon);
        if (loaded.isNull())
            button->setText(label);
        else
            button->setIcon(loaded);
        bottom->addWidget(button);
        PanelCensus::wire(button, kPanel, label, &QToolButton::clicked, this,
                          std::forward<decltype(handler)>(handler));
        return button;
    };

    action(QStringLiteral("Go to Picture"), QStringLiteral("act-go-to-object"), [this] {
        const Use use = currentUse();
        if (!use.objectId.isEmpty())
            Q_EMIT goToObject(use.objectId, use.page);
    });
    action(QStringLiteral("Relink"), QStringLiteral("pic-relink"), &ImagesPanel::relinkCurrent);
    action(QStringLiteral("Embed"), QStringLiteral("act-embed"), &ImagesPanel::embedCurrent);
    action(QStringLiteral("Extract"), QStringLiteral("act-extract"),
           &ImagesPanel::extractCurrent);

    action(QStringLiteral("Report"), QStringLiteral("act-report"), [this] {
        // Parity G's "embedded/linked report". A dialog rather than a panel
        // section because it is something a person reads once before sending
        // a job to the printer, not something they keep open.
        QDialog dialog(this);
        dialog.setObjectName(QStringLiteral("imagesReportDialog"));
        dialog.setWindowTitle(QStringLiteral("Pictures in this publication"));
        dialog.resize(640, 420);
        auto *layout = new QVBoxLayout(&dialog);
        auto *text = new QPlainTextEdit(report(), &dialog);
        text->setObjectName(QStringLiteral("imagesReportText"));
        text->setReadOnly(true);
        text->setLineWrapMode(QPlainTextEdit::NoWrap);
        layout->addWidget(text);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
        // Update is offered here and not as a toolbar button because this is
        // where a person finds out a picture has changed — a command is most
        // use next to the sentence that explains why to run it.
        auto *update = buttons->addButton(QStringLiteral("Update the changed pictures"),
                                          QDialogButtonBox::ActionRole);
        update->setObjectName(QStringLiteral("imagesReportUpdate"));
        int stale = 0;
        for (const Use &use : m_publication ? m_publication->pictureReport() : QVector<Use>())
            if (use.outOfDate)
                ++stale;
        update->setEnabled(stale > 0);
        connect(update, &QPushButton::clicked, &dialog, [this, text, &dialog] {
            Q_EMIT updateRequested();
            text->setPlainText(report());
            dialog.accept();
        });
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addWidget(buttons);
        dialog.exec();
    });

    bottom->addStretch();
    m_summary = new QLabel(this);
    m_summary->setObjectName(QStringLiteral("imagesSummary"));
    bottom->addWidget(m_summary);
    layout->addLayout(bottom);
}

void ImagesPanel::setPublication(Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (m_publication)
        m_publication->disconnect(this);
    m_publication = publication;
    m_undo = undo;
    if (m_publication) {
        connect(m_publication, &Doc::Publication::changed, this, &ImagesPanel::refresh);
        connect(m_publication, &Doc::Publication::structureChanged, this, &ImagesPanel::refresh);
    }
    refresh();
}

void ImagesPanel::refresh()
{
    if (m_refreshing || !m_grid)
        return;
    m_refreshing = true;
    const QString keep = currentObjectId();

    m_uses = m_publication ? m_publication->pictureReport() : QVector<Use>();
    const QString filter = m_filter ? m_filter->text().trimmed() : QString();
    const bool onlyLinked = m_showLinked && m_showLinked->isChecked();
    const bool onlyEmbedded = m_showEmbedded && m_showEmbedded->isChecked();

    m_grid->clear();
    int missing = 0;
    int stale = 0;
    for (const Use &use : m_uses) {
        if (use.missing)
            ++missing;
        if (use.outOfDate)
            ++stale;
        if (onlyLinked && (use.embedded || use.empty))
            continue;
        if (onlyEmbedded && !use.embedded)
            continue;
        if (!filter.isEmpty() && !use.name.contains(filter, Qt::CaseInsensitive))
            continue;

        auto *item = new QListWidgetItem(m_grid);
        item->setData(Qt::UserRole, use.objectId);
        item->setText(use.name);
        if (!use.empty && !use.missing && m_publication) {
            if (const Doc::PageObject *object = m_publication->object(use.objectId)) {
                const QImage image = Doc::pictureImage(m_publication, *object, QSize(72, 72));
                if (!image.isNull())
                    item->setIcon(QIcon(QPixmap::fromImage(image)));
            } else {
                // The picture is on another page, so object() cannot see it.
                // The thumbnail is worth the read: this panel is a view over
                // the whole publication, not over the current page.
                const Pic::Bits bits = Pic::Store::instance().raw(use.source, QString(), 1,
                                                                  QSize(72, 72));
                if (!bits.isNull())
                    item->setIcon(QIcon(QPixmap::fromImage(bits.image)));
            }
        }
        if (use.missing)
            item->setForeground(token("danger", QColor("#c0392b")));
        else if (use.outOfDate)
            item->setForeground(token("warn", QColor("#b7791f")));
        item->setToolTip(QStringLiteral("%1 — %2, on %3%4")
                             .arg(use.name, stateOf(use), whereOf(use))
                             .arg(use.dpi > 0 ? QStringLiteral(", %1 dpi").arg(qRound(use.dpi))
                                              : QString()));
        if (use.objectId == keep)
            m_grid->setCurrentItem(item);
    }

    if (m_summary) {
        QStringList parts;
        parts << QStringLiteral("%1 picture%2").arg(m_uses.size())
                     .arg(m_uses.size() == 1 ? QString() : QStringLiteral("s"));
        if (missing)
            parts << QStringLiteral("%1 missing").arg(missing);
        if (stale)
            parts << QStringLiteral("%1 changed").arg(stale);
        m_summary->setText(parts.join(QStringLiteral(" · ")));
    }
    m_refreshing = false;
}

int ImagesPanel::shownCount() const
{
    return m_grid ? m_grid->count() : 0;
}

QString ImagesPanel::currentObjectId() const
{
    if (!m_grid || !m_grid->currentItem())
        return QString();
    return m_grid->currentItem()->data(Qt::UserRole).toString();
}

Use ImagesPanel::currentUse() const
{
    const QString id = currentObjectId();
    for (const Use &use : m_uses)
        if (use.objectId == id)
            return use;
    return Use();
}

QString ImagesPanel::report() const
{
    if (!m_publication)
        return QString();
    const QVector<Use> uses = m_publication->pictureReport();
    if (uses.isEmpty())
        return QStringLiteral("This publication has no pictures.");

    QStringList lines;
    int embedded = 0;
    int linked = 0;
    int missing = 0;
    int stale = 0;
    int empty = 0;
    int coarse = 0;
    for (const Use &use : uses) {
        if (use.empty)
            ++empty;
        else if (use.embedded)
            ++embedded;
        else
            ++linked;
        if (use.missing)
            ++missing;
        if (use.outOfDate)
            ++stale;
        if (use.dpi > 0 && use.dpi < 150)
            ++coarse;

        QStringList parts;
        parts << use.name;
        parts << stateOf(use);
        parts << whereOf(use);
        if (!use.pixels.isEmpty())
            parts << QStringLiteral("%1 × %2 px").arg(use.pixels.width()).arg(use.pixels.height());
        if (use.dpi > 0)
            parts << QStringLiteral("%1 dpi placed").arg(qRound(use.dpi));
        if (!use.embedded && !use.empty)
            parts << use.source;
        lines << QStringLiteral("  ") + parts.join(QStringLiteral(" · "));
    }

    QStringList head;
    head << QStringLiteral("%1 picture%2: %3 embedded, %4 linked, %5 empty frame%6")
                .arg(uses.size())
                .arg(uses.size() == 1 ? QString() : QStringLiteral("s"))
                .arg(embedded)
                .arg(linked)
                .arg(empty)
                .arg(empty == 1 ? QString() : QStringLiteral("s"));
    if (missing)
        head << QStringLiteral("%1 linked picture%2 missing — relink or the job will print "
                               "blank there")
                    .arg(missing)
                    .arg(missing == 1 ? QString() : QStringLiteral("s"));
    if (stale)
        head << QStringLiteral("%1 changed on disk since it was placed — Update to re-read")
                    .arg(stale);
    if (coarse)
        head << QStringLiteral("%1 below 150 dpi at the size placed").arg(coarse);
    if (!missing && !stale && !coarse)
        head << QStringLiteral("Nothing to worry about.");

    return head.join(QLatin1Char('\n')) + QStringLiteral("\n\n")
        + lines.join(QLatin1Char('\n'));
}

void ImagesPanel::relinkCurrent()
{
    const Use use = currentUse();
    if (use.objectId.isEmpty() || !m_publication || !m_undo)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Relink %1").arg(use.name),
        use.source.isEmpty() ? QString() : QFileInfo(use.source).absolutePath(),
        Pic::openFilter());
    if (path.isEmpty())
        return;
    // The object may be on another page, so the panel turns to it first — the
    // publication's editing operations act on the current page by design.
    if (m_publication->currentPageIndex() != use.page && use.masterId.isEmpty())
        m_publication->setCurrentPageIndex(use.page);
    QString error;
    m_undo->begin();
    const bool ok = m_publication->relinkPicture(use.objectId, path, &error);
    if (ok)
        m_undo->commit(QStringLiteral("Relink Picture"));
    else
        m_undo->abandon();
    if (!ok)
        QMessageBox::warning(this, QStringLiteral("Relink"), error);
    refresh();
}

void ImagesPanel::embedCurrent()
{
    const Use use = currentUse();
    if (use.objectId.isEmpty() || use.embedded || use.empty || !m_publication || !m_undo)
        return;
    if (m_publication->currentPageIndex() != use.page && use.masterId.isEmpty())
        m_publication->setCurrentPageIndex(use.page);
    m_undo->begin();
    if (m_publication->embedPicture(use.objectId))
        m_undo->commit(QStringLiteral("Embed Picture"));
    else
        m_undo->abandon();
    refresh();
}

void ImagesPanel::extractCurrent()
{
    const Use use = currentUse();
    if (use.objectId.isEmpty() || !use.embedded || !m_publication || !m_undo)
        return;
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Extract picture"),
                                                      QString(), Pic::saveFilter());
    if (path.isEmpty())
        return;
    if (m_publication->currentPageIndex() != use.page && use.masterId.isEmpty())
        m_publication->setCurrentPageIndex(use.page);
    QString error;
    m_undo->begin();
    const bool ok = m_publication->extractPicture(use.objectId, path, &error);
    if (ok)
        m_undo->commit(QStringLiteral("Extract Picture"));
    else
        m_undo->abandon();
    if (!ok)
        QMessageBox::warning(this, QStringLiteral("Extract"), error);
    refresh();
}
