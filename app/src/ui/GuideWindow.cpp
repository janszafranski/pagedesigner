#include "GuideWindow.h"

#include "../app/Build.h"

#include <QDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QPointer>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QShortcut>
#include <QTextBrowser>
#include <QUrl>
#include <QVBoxLayout>

#include <array>
#include <memory>

namespace GuideWindow {
namespace {

using App::Collection::Guide;

/** What the zoom walks through — the Python suite's eight steps (JAN-740), so
 *  a guide gets bigger by the same amount in every app in the collection. */
constexpr std::array<double, 8> kZooms{0.5, 0.67, 0.8, 1.0, 1.25, 1.5, 2.0, 3.0};
constexpr int kActualSize = 3;

class Window : public QDialog
{
public:
    Window(Guide guide, const QString &html, QWidget *parent,
           std::function<bool(const QString &)> openExternal)
        : QDialog(parent), m_openExternal(std::move(openExternal))
    {
        // A window and not a dialog-shaped box: a frame, a maximise button, a
        // place on the task bar and a size the user can drag.
        setWindowFlag(Qt::Window, true);
        setWindowFlag(Qt::WindowMaximizeButtonHint, true);
        setSizeGripEnabled(true);
        setObjectName(QStringLiteral("guideWindow"));
        setWindowTitle(title(guide));
        resize(900, 760);

        auto *outer = new QVBoxLayout(this);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->setSpacing(0);

        m_view = new QTextBrowser(this);
        m_view->setObjectName(QStringLiteral("guideView"));
        m_view->setFrameShape(QFrame::NoFrame);
        // setSource() rather than setHtml(): the guide links to its own
        // headings, and an anchor resolves against a document that knows
        // where it came from.
        m_view->setSource(QUrl::fromLocalFile(html));
        // Links are followed here when they are the guide's own and handed to
        // the desktop when they are not — through openExternal, never through
        // QTextBrowser's own external-link handling, which is QDesktopServices.
        m_view->setOpenLinks(false);
        connect(m_view, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
            if (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https")
                || url.scheme() == QLatin1String("mailto"))
                m_openExternal(url.toString());
            else
                m_view->setSource(url);
        });
        outer->addWidget(m_view, 1);
        m_baseFont = m_view->document()->defaultFont();

        auto *footer = new QHBoxLayout;
        footer->setContentsMargins(12, 8, 12, 8);

        auto *back = button(QStringLiteral("guideBack"), QStringLiteral("Back"), {});
        back->setEnabled(false);
        connect(back, &QPushButton::clicked, m_view, &QTextBrowser::backward);
        connect(m_view, &QTextBrowser::backwardAvailable, back, &QPushButton::setEnabled);
        footer->addWidget(back);

        auto *top = button(QStringLiteral("guideContents"), QStringLiteral("Contents"), {});
        connect(top, &QPushButton::clicked, m_view, &QTextBrowser::home);
        footer->addWidget(top);

        footer->addSpacing(12);
        auto *smaller = button(QStringLiteral("guideZoomOut"), QStringLiteral("−"),
                               QStringLiteral("Smaller (Ctrl+-)"));
        connect(smaller, &QPushButton::clicked, this, [this] { stepZoom(-1); });
        footer->addWidget(smaller);
        m_readout = new QLabel(this);
        m_readout->setObjectName(QStringLiteral("guideZoom"));
        m_readout->setAlignment(Qt::AlignCenter);
        m_readout->setMinimumWidth(
            m_readout->fontMetrics().horizontalAdvance(QStringLiteral("000%")) + 8);
        footer->addWidget(m_readout);
        auto *bigger = button(QStringLiteral("guideZoomIn"), QStringLiteral("+"),
                              QStringLiteral("Bigger (Ctrl++)"));
        connect(bigger, &QPushButton::clicked, this, [this] { stepZoom(1); });
        footer->addWidget(bigger);

        footer->addStretch(1);

        // The typeset copy, for whoever wants the PDF itself. Only offered
        // when there is one.
        const QString pdf = App::Collection::guidePath(guide);
        if (pdf.endsWith(QLatin1String(".pdf"))) {
            auto *asPdf = button(QStringLiteral("guideOpenPdf"), QStringLiteral("Open as PDF"),
                                 QStringLiteral("Open %1 in the desktop's own viewer").arg(pdf));
            connect(asPdf, &QPushButton::clicked, this, [this, pdf] { m_openExternal(pdf); });
            footer->addWidget(asPdf);
        }

        auto *print = button(QStringLiteral("guidePrint"), QStringLiteral("Print…"),
                             QStringLiteral("Print this guide (Ctrl+P)"));
        connect(print, &QPushButton::clicked, this, [this] { this->print(); });
        footer->addWidget(print);

        m_full = button(QStringLiteral("guideFullScreen"), QStringLiteral("Full Screen"),
                        QStringLiteral("Fill the screen with this guide (F11)"));
        m_full->setCheckable(true);
        connect(m_full, &QPushButton::clicked, this, [this] { toggleFullScreen(); });
        footer->addWidget(m_full);

        auto *closeButton = button(QStringLiteral("guideClose"), QStringLiteral("Close"),
                             QStringLiteral("Close this guide (Esc)"));
        closeButton->setDefault(true);
        connect(closeButton, &QPushButton::clicked, this, &QDialog::close);
        footer->addWidget(closeButton);

        outer->addLayout(footer);

        // Esc is QDialog's own, through reject() below. Spelt out rather than
        // QKeySequence::Close and ::Print, whose bindings differ by platform:
        // two shortcuts on one sequence is Qt's ambiguous shortcut, where
        // neither fires. Window-scoped, so Ctrl+W here closes the guide and
        // not the publication behind it.
        key(QKeySequence(Qt::CTRL | Qt::Key_W), [this] { close(); });
        key(QKeySequence(Qt::CTRL | Qt::Key_P), [this] { this->print(); });
        key(QKeySequence(Qt::Key_F11), [this] { toggleFullScreen(); });
        key(QKeySequence(Qt::CTRL | Qt::Key_Minus), [this] { stepZoom(-1); });
        key(QKeySequence(Qt::CTRL | Qt::Key_Plus), [this] { stepZoom(1); });
        key(QKeySequence(Qt::CTRL | Qt::Key_Equal), [this] { stepZoom(1); });
        key(QKeySequence(Qt::CTRL | Qt::Key_0), [this] { setZoom(kActualSize); });

        setZoom(kActualSize);
    }

    /** Esc: out of full screen first, out of the window second — a guide you
     *  cannot get out of is the defect this window exists to fix. */
    void reject() override
    {
        if (isFullScreen()) {
            toggleFullScreen();
            return;
        }
        QDialog::reject();
    }

private:
    QPushButton *button(const QString &name, const QString &text, const QString &tip)
    {
        auto *b = new QPushButton(text, this);
        b->setObjectName(name);
        b->setToolTip(tip);
        b->setAutoDefault(false);
        return b;
    }

    void key(const QKeySequence &sequence, const std::function<void()> &run)
    {
        auto *shortcut = new QShortcut(sequence, this);
        connect(shortcut, &QShortcut::activated, this, run);
    }

    void toggleFullScreen()
    {
        if (isFullScreen())
            showNormal();
        else
            showFullScreen();
        m_full->setChecked(isFullScreen());
    }

    void stepZoom(int by) { setZoom(qBound(0, m_zoom + by, int(kZooms.size()) - 1)); }

    /** The guide's style sheet sizes everything in `em`, so the document's
     *  default font is the one lever that scales the whole page. */
    void setZoom(int step)
    {
        m_zoom = step;
        QFont font = m_baseFont;
        font.setPointSizeF(m_baseFont.pointSizeF() * kZooms[step]);
        m_view->document()->setDefaultFont(font);
        m_readout->setText(QStringLiteral("%1%").arg(qRound(kZooms[step] * 100)));
    }

    /** Ctrl+P. Opened, not run, so nothing waits on it — the publication
     *  behind is not frozen while somebody picks a printer. */
    void print()
    {
        auto printer = std::make_shared<QPrinter>(QPrinter::HighResolution);
        printer->setDocName(windowTitle());
        auto *dialog = new QPrintDialog(printer.get(), this);
        dialog->setObjectName(QStringLiteral("guidePrintDialog"));
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        connect(dialog, &QDialog::accepted, this,
                [this, printer] { m_view->document()->print(printer.get()); });
        dialog->open();
    }

    std::function<bool(const QString &)> m_openExternal;
    QTextBrowser *m_view = nullptr;
    QLabel *m_readout = nullptr;
    QPushButton *m_full = nullptr;
    QFont m_baseFont;
    int m_zoom = kActualSize;
};

} // namespace

QString title(Guide guide)
{
    return QStringLiteral("%1 — %2").arg(App::Build::displayName(),
                                         App::Collection::guideTitle(guide));
}

bool open(Guide guide, QWidget *parent, const std::function<bool(const QString &)> &openExternal)
{
    // One per guide and per window, found by asking the parent rather than
    // kept in a static: a test builds and destroys many main windows, and a
    // static would outlive every one of them.
    for (QDialog *already : parent->findChildren<QDialog *>(QStringLiteral("guideWindow"),
                                                            Qt::FindDirectChildrenOnly)) {
        if (already->windowTitle() == title(guide)) {
            already->show();
            already->raise();
            already->activateWindow();
            return true;
        }
    }

    const QString html = App::Collection::guideHtmlPath(guide);
    if (html.isEmpty())
        return false;
    auto *window = new Window(guide, html, parent, openExternal);
    window->show();
    return true;
}

} // namespace GuideWindow
