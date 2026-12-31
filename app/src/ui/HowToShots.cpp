// The How To panel's pictures, taken (JAN-998).
//
// Every picture in the panel is a crop of this window with the thing to click
// ringed, and every one is made here rather than by hand, so that when a menu
// moves or a panel is redesigned `tools/howto-shots.sh` takes them all again
// and the panel cannot go on showing an application that no longer exists.
// Asset::HowToShot lists the four kinds of target; each has a function below.
#include "MainWindow.h"

#include "CanvasView.h"
#include "Ruler.h"
#include "StudioDock.h"
#include "TextEditor.h"
#include "TextFloatBar.h"
#include "ToolFlyout.h"
#include "../asset/HowTo.h"
#include "../doc/Publication.h"
#include "UiSpec.h"

#include <QScopeGuard>
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QLinearGradient>
#include <QDialog>
#include <QDockWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QRegion>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

#include <climits>
#include <functional>

namespace {

void settle()
{
    for (int i = 0; i < 3; ++i) {
        QApplication::processEvents();
        QApplication::sendPostedEvents();
    }
}

/** A widget's own pixels, at the screen's device pixel ratio — two for
 *  `tools/howto-shots.sh` since JAN-1121, so that a picture printed at the
 *  size the book gives it is 300 PPI and not 150. Everything below measures
 *  in the window's logical pixels and paints through a QPainter, which scales
 *  by the image's ratio; only a *source* rectangle — what part of a grab to
 *  take — is in device pixels, and `device()` converts one. */
QImage pixelsOf(QWidget *widget)
{
    return widget->grab().toImage();
}

QRect device(const QRect &logical, qreal ratio)
{
    return QRect((QPointF(logical.topLeft()) * ratio).toPoint(),
                 (QSizeF(logical.size()) * ratio).toSize());
}

/** A transparent picture @a logical pixels big, at @a ratio. */
QImage blank(const QSize &logical, qreal ratio)
{
    QImage image((QSizeF(logical) * ratio).toSize(), QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::transparent);
    return image;
}

/** The @a logical part of @a from — a grab at its own ratio — painted at @a at. */
void blit(QPainter &p, const QPoint &at, const QImage &from, const QRect &logical)
{
    p.drawImage(QRectF(at, logical.size()), from,
                QRectF(device(logical, from.devicePixelRatio())));
}

/** The ring that says "this one": the theme's own highlight colour, thick
 *  enough to see at the panel's reduced size, rounded so it reads as a mark
 *  laid over the application and not as part of it. */
void ring(QPainter &p, const QRect &around, const QColor &colour)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(colour, 3));
    p.drawRoundedRect(QRectF(around).adjusted(-3.5, -3.5, 3.5, 3.5), 6, 6);
    p.restore();
}

/** A name written beside a ring, on the highlight colour: a tool on the rail
 *  is an icon, and an icon in a picture of the rail does not say which tool
 *  the step means. */
void label(QPainter &p, const QPoint &leftCentre, const QString &text, const QPalette &pal)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QFont font = QApplication::font();
    font.setBold(true);
    p.setFont(font);
    const QFontMetrics fm(font);
    const QRect box(leftCentre.x(), leftCentre.y() - fm.height() / 2 - 4,
                    fm.horizontalAdvance(text) + 16, fm.height() + 8);
    p.setPen(Qt::NoPen);
    p.setBrush(pal.color(QPalette::Highlight));
    p.drawRoundedRect(box, 6, 6);
    p.setPen(pal.color(QPalette::HighlightedText));
    p.drawText(box, Qt::AlignCenter, text);
    p.restore();
}

QRect inWindow(QWidget *widget, QWidget *window)
{
    return QRect(widget->mapTo(window, QPoint(0, 0)), widget->size());
}

/** A bar's buttons rather than the whole row it stands in: two toolbars that
 *  share a row (Attributes and Arrange do) are each only as wide as what is
 *  on them, and a picture of one should not be mostly empty bar. */
QRect contentsInWindow(QWidget *bar, QWidget *window)
{
    const QRect inner = bar->childrenRect();
    if (inner.isEmpty())
        return inWindow(bar, window);
    return QRect(bar->mapTo(window, QPoint(inner.left(), 0)), QSize(inner.width(), bar->height()))
        .adjusted(-4, 0, 4, 0)
        .intersected(inWindow(bar, window));
}

/** A number on a disc, which is what the picture of the whole window labels
 *  each part with: words in the picture would be a few points high once the
 *  window is printed the width of a page, so the words are the guide's, in
 *  the list under the picture, and the picture carries the numbers. */
void badge(QPainter &p, const QPoint &centre, int number, const QPalette &pal)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal radius = 17;
    p.setPen(QPen(QColor(255, 255, 255), 2.5));
    p.setBrush(pal.color(QPalette::Highlight));
    p.drawEllipse(QPointF(centre), radius, radius);
    QFont font = QApplication::font();
    font.setBold(true);
    font.setPixelSize(20);
    p.setFont(font);
    p.setPen(pal.color(QPalette::HighlightedText));
    p.drawText(QRectF(centre.x() - radius, centre.y() - radius, 2 * radius, 2 * radius),
               Qt::AlignCenter, QString::number(number));
    p.restore();
}

/** An empty picture frame given something to show, so that the picture
 *  commands are enabled for the photograph: a soft sky-to-field gradient,
 *  drawn here rather than shipped, because every picture in these shots is of
 *  this application and nothing else. */
void fillPictureFrame(Doc::Publication *publication, const QString &id)
{
    const QString path = QDir::temp().filePath(QStringLiteral("pagedesigner-howto-picture.png"));
    if (!QFileInfo::exists(path)) {
        QImage picture(640, 420, QImage::Format_RGB32);
        QPainter p(&picture);
        QLinearGradient sky(0, 0, 0, 420);
        sky.setColorAt(0, QColor(0x7f, 0xb3, 0xe0));
        sky.setColorAt(0.62, QColor(0xf3, 0xe3, 0xc0));
        sky.setColorAt(0.63, QColor(0x6f, 0x9a, 0x52));
        sky.setColorAt(1, QColor(0x3e, 0x6b, 0x33));
        p.fillRect(picture.rect(), sky);
        p.end();
        picture.save(path, "PNG");
    }
    publication->setPictureSource(id, path, true);
}

/** A close-up of @a r, a row of @a row's widgets. A row wider than a printed
 *  page is cut in two at the gap between two of its widgets nearest its middle
 *  and the halves stacked, and a column taller than half a page — the Tools
 *  rail — is cut the same way and its halves stood side by side, so the guide
 *  can show each at its own size rather than shrink it to a couple of points. */
QImage closeUp(const QImage &window, const QRect &r, QWidget *row, QWidget *in, qreal ratio)
{
    constexpr int kPageWidth = 640; // what tools/guidegen shows a picture at, at most
    constexpr int kHalfPage = 400;
    const bool across = r.width() > kPageWidth;
    const bool down = !across && r.height() > kHalfPage;
    int split = -1;
    if (row && (across || down)) {
        const int middle = across ? r.center().x() : r.center().y();
        int best = INT_MAX;
        for (QWidget *c : row->findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) {
            if (!c->isVisible())
                continue;
            const QPoint end = c->mapTo(in, QPoint(c->width(), c->height()));
            const int at = across ? end.x() : end.y();
            const int from = across ? r.left() : r.top();
            const int to = across ? r.right() : r.bottom();
            if (at <= from + 40 || at >= to - 40)
                continue;
            if (std::abs(at - middle) < best) {
                best = std::abs(at - middle);
                split = at;
            }
        }
    }
    if (split < 0) {
        QImage out = window.copy(device(r, ratio));
        out.setDevicePixelRatio(ratio);
        return out;
    }
    constexpr int kGap = 8;
    QImage out;
    if (across) {
        const QRect first(r.left(), r.top(), split - r.left(), r.height());
        const QRect second(split, r.top(), r.right() + 1 - split, r.height());
        out = blank(QSize(qMax(first.width(), second.width()), 2 * r.height() + kGap), ratio);
        QPainter p(&out);
        blit(p, QPoint(0, 0), window, first);
        blit(p, QPoint(0, r.height() + kGap), window, second);
    } else {
        const QRect first(r.left(), r.top(), r.width(), split - r.top());
        const QRect second(r.left(), split, r.width(), r.bottom() + 1 - split);
        out = blank(QSize(2 * r.width() + 2 * kGap, qMax(first.height(), second.height())), ratio);
        QPainter p(&out);
        blit(p, QPoint(0, 0), window, first);
        blit(p, QPoint(r.width() + 2 * kGap, 0), window, second);
    }
    return out;
}

} // namespace

QImage MainWindow::howToShot(const QString &target, QString *error)
{
    // A photograph has no desktop behind it: always solid (JAN-1129).
    holdSolid(true);
    const auto solidUntilDone = qScopeGuard([this] { holdSolid(false); });
    const auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return QImage();
    };
    // `@text` or `@picture` on the end: select one first, so the menu shows
    // the command enabled the way it is when a person reaches for it.
    const QString subject = target.section(QLatin1Char('@'), 1);
    const QString staged = target.section(QLatin1Char('@'), 0, 0);
    const QString kind = staged.section(QLatin1Char(':'), 0, 0);
    const QString what = staged.section(QLatin1Char(':'), 1);
    if (what.isEmpty())
        return fail(QStringLiteral("“%1” is not <kind>:<target>").arg(target));

    settle();
    if (m_canvas && m_publication) {
        QStringList chosen;
        if (!subject.isEmpty()) {
            const Doc::ObjectType type = subject == QLatin1String("picture")
                                             ? Doc::ObjectType::Picture
                                             : Doc::ObjectType::TextFrame;
            // `@texts` is two of them, for Link Frames, which wants a pair.
            const int wanted = subject == QLatin1String("texts") ? 2 : 1;
            for (const Doc::PageObject &o : m_publication->objectsInPaintOrder(0)) {
                if (o.type == type && chosen.size() < wanted)
                    chosen.append(o.id);
            }
            if (!chosen.isEmpty() && type == Doc::ObjectType::Picture)
                fillPictureFrame(m_publication, chosen.first());
        }
        m_canvas->setSelection(chosen);
        settle();
    }
    const QPalette pal = palette();
    const QColor accent = pal.color(QPalette::Highlight);
    const qreal ratio = devicePixelRatioF();

    // ------------------------------------------------------------- a menu
    if (kind == QLatin1String("menu")) {
        QAction *wanted = action(what);
        if (!wanted)
            return fail(QStringLiteral("no action %1").arg(what));

        // The chain of menus from the bar down to the item, each with the
        // item in it that leads to the next.
        QList<QPair<QMenu *, QAction *>> chain;
        std::function<bool(QMenu *)> find = [&](QMenu *menu) {
            for (QAction *a : menu->actions()) {
                if (a == wanted || (a->menu() && find(a->menu()))) {
                    chain.prepend({menu, a});
                    return true;
                }
            }
            return false;
        };
        QAction *title = nullptr;
        for (QAction *a : menuBar()->actions()) {
            if (a->menu() && find(a->menu())) {
                title = a;
                break;
            }
        }
        if (!title)
            return fail(QStringLiteral("%1 is on no menu").arg(what));

        const QImage bar = pixelsOf(menuBar());
        const int barH = menuBar()->height();
        const QRect titleRect = menuBar()->actionGeometry(title);

        // Each menu shown, with its item active so it paints as hovered, and
        // photographed on its own: an offscreen platform composites no
        // popups, so the cascade is laid out here the way the screen would
        // lay it out — each submenu beside its parent, level with its item.
        struct Placed
        {
            QImage image;
            QPoint at;
            QRect item;
        };
        QList<Placed> placed;
        QPoint at(titleRect.left(), barH);
        for (const auto &[menu, item] : chain) {
            menu->popup(mapToGlobal(at));
            settle();
            menu->setActiveAction(item);
            settle();
            const QRect itemRect = menu->actionGeometry(item);
            placed.append({pixelsOf(menu), at, itemRect});
            at = QPoint(at.x() + menu->width() - 2, at.y() + itemRect.top() - 4);
        }
        for (auto it = chain.crbegin(); it != chain.crend(); ++it)
            it->first->hide();
        settle();

        const int left = qMax(0, titleRect.left() - 16);
        int right = titleRect.right() + 16;
        int bottom = barH;
        for (const Placed &one : placed) {
            const QSize size = one.image.deviceIndependentSize().toSize();
            right = qMax(right, one.at.x() + size.width() + 8);
            bottom = qMax(bottom, one.at.y() + size.height() + 8);
        }
        QImage whole = blank(QSize(right - left, bottom), ratio);
        {
            QPainter p(&whole);
            blit(p, QPoint(0, 0), bar, QRect(left, 0, right - left, barH));
            // The menu's title as the bar shows it while the menu is open.
            QColor open = accent;
            open.setAlpha(60);
            p.fillRect(titleRect.translated(-left, 0), open);
            for (const Placed &one : placed) {
                const QPoint origin = one.at - QPoint(left, 0);
                p.drawImage(origin, one.image);
                p.setPen(pal.color(QPalette::Mid));
                p.drawRect(QRect(origin, one.image.deviceIndependentSize().toSize())
                               .adjusted(0, 0, -1, -1));
            }
        }

        // A long menu is cut down to the rows around the item, under the
        // bar that says which menu it is: the whole of the Text menu is 800
        // pixels, and in a 270-pixel panel the item would be too small to
        // read. A broken line marks where rows were left out.
        const int row = placed.last().item.height();
        int top = INT_MAX;
        int end = 0;
        for (const Placed &one : placed) {
            const QRect item = one.item.translated(one.at - QPoint(left, 0));
            top = qMin(top, item.top() - 3 * row);
            end = qMax(end, item.bottom() + 3 * row);
        }
        const bool cutTop = top > barH + row;
        const bool cutEnd = end < bottom - row;
        if (!cutTop)
            top = barH;
        if (!cutEnd)
            end = bottom;
        const int gap = cutTop ? 10 : 0;
        const int width = right - left;
        const int height = barH + gap + (end - top);
        QImage out = blank(QSize(width, height), ratio);
        QPainter p(&out);
        blit(p, QPoint(0, 0), whole, QRect(0, 0, width, barH));
        blit(p, QPoint(0, barH + gap), whole, QRect(0, top, width, end - top));
        QPen torn(pal.color(QPalette::Mid), 1, Qt::DashLine);
        p.setPen(torn);
        if (cutTop)
            p.drawLine(0, barH + gap - 1, width, barH + gap - 1);
        if (cutEnd)
            p.drawLine(0, height - 1, width, height - 1);
        const Placed &last = placed.last();
        const QRect item = last.item.translated(last.at - QPoint(left, 0));
        ring(p, item.translated(0, barH + gap - top).adjusted(2, 0, -2, 0), accent);
        return out;
    }

    // ------------------------------------------------------------- a tool
    if (kind == QLatin1String("tool")) {
        const QString slot = what.section(QLatin1Char('/'), 0, 0);
        const QString member = what.section(QLatin1Char('/'), 1);
        QToolButton *button = m_toolButtons.value(slot);
        if (!button)
            return fail(QStringLiteral("no tool %1 on the rail").arg(slot));

        ToolFlyout *flyout = nullptr;
        QWidget *ringed = button;
        QString name;
        if (const UiSpec::ToolSlot *spec = UiSpec::slotForTool(slot))
            name = spec->label;
        if (!member.isEmpty()) {
            for (ToolFlyout *row : std::as_const(m_toolFlyouts)) {
                if (row->slotButton() == button)
                    flyout = row;
            }
            if (!flyout || !flyout->itemButton(member))
                return fail(QStringLiteral("%1 has no flyout member %2").arg(slot, member));
            flyout->open(false);
            settle();
            ringed = flyout->itemButton(member);
            name.clear();
            if (const UiSpec::ToolSlot *spec = UiSpec::slotForTool(slot)) {
                for (const UiSpec::ToolMember &m : spec->members) {
                    if (m.id == member)
                        name = m.label;
                }
            }
        }
        const QImage window = pixelsOf(this);
        const QRect slotRect = inWindow(button, this);
        const QRect target = inWindow(ringed, this);
        QRect area = slotRect.united(target);
        if (flyout)
            area = area.united(inWindow(flyout, this));
        area.setLeft(inWindow(m_toolsRail, this).left());
        // The rail alone, a few tools above and below for bearings — not
        // the panel beside it, which would only be something else to read —
        // with the tool's name written to its right, because on the rail a
        // tool is an icon.
        const int h = slotRect.height();
        const QRect crop =
            QRect(area.left(), area.top() - 3 * h, area.width() + 6, area.height() + 6 * h)
                .intersected(rect());
        if (flyout)
            flyout->dismiss();
        settle();

        QFont bold = QApplication::font();
        bold.setBold(true);
        const int nameWidth = name.isEmpty() ? 0 : QFontMetrics(bold).horizontalAdvance(name) + 16;
        const QSize size(crop.width() + (nameWidth ? nameWidth + 28 : 8), crop.height());
        QImage out = blank(size, ratio);
        QPainter p(&out);
        blit(p, QPoint(0, 0), window, crop);
        // Only the rail and the flyout row: whatever the window has beside
        // the rail is cleared rather than left as half-words, and the empty
        // parts of every picture are transparent so they take the panel's
        // own background, whichever grey that is.
        const int railRight = inWindow(m_toolsRail, this).right() + 1 - crop.left();
        QRegion beside(QRect(railRight, 0, size.width() - railRight, size.height()));
        if (flyout)
            beside -= inWindow(flyout, this).translated(-crop.topLeft());
        p.save();
        p.setClipRegion(beside);
        p.setCompositionMode(QPainter::CompositionMode_Clear);
        p.fillRect(QRect(QPoint(0, 0), size), Qt::transparent);
        p.restore();
        const QRect local = target.translated(-crop.topLeft());
        ring(p, local, accent);
        if (!name.isEmpty()) {
            const QPoint from(local.right() + 4, local.center().y());
            const QPoint to(crop.width() + 20, local.center().y());
            p.setPen(QPen(accent, 2));
            p.drawLine(from, to);
            label(p, to, name, pal);
        }
        return out;
    }

    // ------------------------------------------------------------ a panel
    if (kind == QLatin1String("panel")) {
        QWidget *panel = m_panels.value(what);
        if (!panel)
            return fail(QStringLiteral("no panel %1").arg(what));
        showPanel(panel);
        settle();

        QDockWidget *dock = nullptr;
        QTabWidget *tabs = nullptr;
        for (QWidget *w = panel->parentWidget(); w; w = w->parentWidget()) {
            if (!tabs)
                tabs = qobject_cast<QTabWidget *>(w);
            if ((dock = qobject_cast<QDockWidget *>(w)))
                break;
        }
        if (!dock || !dock->isVisible())
            return fail(QStringLiteral("panel %1 is not in a visible dock").arg(what));

        const QImage window = pixelsOf(this);
        const QRect crop = inWindow(dock, this).intersected(rect());
        QImage out = window.copy(device(crop, ratio));
        out.setDevicePixelRatio(ratio);
        if (tabs) {
            for (int i = 0; i < tabs->count(); ++i) {
                if (tabs->widget(i) == panel || tabs->widget(i)->isAncestorOf(panel)) {
                    QTabBar *strip = tabs->tabBar();
                    const QRect tab(strip->mapTo(this, strip->tabRect(i).topLeft()),
                                    strip->tabRect(i).size());
                    QPainter p(&out);
                    ring(p, tab.translated(-crop.topLeft()).adjusted(3, 3, -3, -3), accent);
                    break;
                }
            }
        }
        return out;
    }

    // ----------------------------------------------------------- a dialog
    if (kind == QLatin1String("dialog")) {
        QAction *opens = action(what);
        if (!opens)
            return fail(QStringLiteral("no action %1").arg(what));
        if (!opens->isEnabled())
            return fail(QStringLiteral("%1 is disabled").arg(what));

        // The dialog is photographed from inside its own loop — a modal one
        // never returns from trigger() until it is closed — and then closed.
        // Three shapes come back: a modal window, a modeless one that was not
        // there before, and a dialog hosted *inside* this window (the Startup
        // Assistant, which JAN-452 put in a FloatingPanel so a Wayland
        // compositor could not centre it over the page).
        QList<QDialog *> before = findChildren<QDialog *>();
        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (auto *d = qobject_cast<QDialog *>(w))
                before.append(d);
        }
        const auto opened = [this, &before]() -> QDialog * {
            if (auto *modal = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
                return modal;
            QList<QDialog *> now = findChildren<QDialog *>();
            for (QWidget *w : QApplication::topLevelWidgets()) {
                if (auto *d = qobject_cast<QDialog *>(w))
                    now.append(d);
            }
            for (QDialog *d : std::as_const(now)) {
                if (d->isVisible() && !before.contains(d))
                    return d;
            }
            return nullptr;
        };
        QImage shot;
        const auto take = [this, &shot](QDialog *dialog) {
            settle();
            // A hosted dialog is photographed with the panel's title bar
            // round it, which is what a person sees.
            QWidget *frame = dialog;
            if (!dialog->isWindow() && dialog->parentWidget()
                && dialog->parentWidget()->inherits("FloatingPanel"))
                frame = dialog->parentWidget();
            shot = pixelsOf(frame);
            dialog->reject();
        };
        QTimer poll;
        poll.setInterval(50);
        int tries = 0;
        connect(&poll, &QTimer::timeout, this, [&] {
            if (QDialog *dialog = opened()) {
                poll.stop();
                take(dialog);
            } else if (++tries > 100) {
                poll.stop();
            }
        });
        poll.start();
        opens->trigger();
        poll.stop();
        if (shot.isNull()) {
            settle();
            if (QDialog *dialog = opened())
                take(dialog);
        }
        settle();
        if (shot.isNull())
            return fail(QStringLiteral("%1 opened no dialog").arg(what));
        return shot;
    }

    // --------------------------------------------- the bar over highlighted text
    // JAN-1143. `textbar:bar` is the bar over a highlighted word; `style`,
    // `colour`, `align` and `more` add that pulldown open under its button;
    // `menu` is the right-click menu on the highlighted word instead.
    if (kind == QLatin1String("textbar")) {
        if (!m_canvas || !m_publication)
            return fail(QStringLiteral("no publication"));
        QString frame;
        for (const Doc::PageObject &o : m_publication->objectsInPaintOrder(0)) {
            const Text::Story *story = o.type == Doc::ObjectType::TextFrame
                    ? m_publication->story(o.storyId)
                    : nullptr;
            if (story && !story->isEmpty()) {
                frame = o.id;
                break;
            }
        }
        // A blank publication has none, so one is put down for the picture and
        // taken away again afterwards.
        QString made;
        if (frame.isEmpty()) {
            const QRectF margins = m_publication->setup().marginRect();
            made = frame = m_publication->addTextFrame(
                    QRectF(margins.topLeft() + QPointF(0, 80), QSizeF(260, 120)));
        }
        m_canvas->beginTextEdit(frame);
        TextEditor *text = m_canvas->textEditor();
        if (!made.isEmpty())
            text->insertText(QStringLiteral("Summer Festival on the green"));
        const auto endEdit = qScopeGuard([this, made] {
            m_canvas->endTextEdit();
            if (!made.isEmpty())
                m_publication->removeObject(made);
        });
        const Text::Story *story = m_publication->story(text->storyId());
        // The first word or two of the first paragraph, as a person would drag.
        const QString first = story->paragraphs.at(0).text;
        int to = first.indexOf(QLatin1Char(' '), qMin(6, int(first.size())));
        if (to < 0)
            to = first.size();
        text->setSelection(Text::Range(Text::Caret{0, 0}, Text::Caret{0, to}));
        settle();
        TextFloatBar *bar = m_canvas->textBar();
        bar->refresh();
        settle();
        if (!bar->isVisible())
            return fail(QStringLiteral("the text bar did not show over the highlight"));

        QWidget *vp = m_canvas->viewport();
        QRectF letters;
        for (const QRectF &r : m_canvas->textSelectionOnScreen())
            letters = letters.isNull() ? r : letters.united(r);
        QRect area = bar->geometry().united(letters.toAlignedRect()).adjusted(-24, -16, 24, 24);

        QImage popupImage;
        QPoint popupAt;
        QRect ringed;
        if (what == QLatin1String("menu")) {
            showCanvasMenu(frame, vp->mapToGlobal(letters.center().toPoint()));
            settle();
            if (!m_canvasMenu || !m_canvasMenu->isVisible())
                return fail(QStringLiteral("no right-click menu on the highlight"));
            popupImage = pixelsOf(m_canvasMenu);
            popupAt = letters.center().toPoint();
            m_canvasMenu->hide();
        } else if (what != QLatin1String("bar")) {
            QMenu *menu = bar->menu(what);
            QToolButton *button = bar->button(what);
            if (!menu || !button)
                return fail(QStringLiteral("the text bar has no %1 pulldown").arg(what));
            const QPoint below = button->mapTo(vp, QPoint(0, button->height()));
            menu->popup(vp->mapToGlobal(below));
            settle();
            popupImage = pixelsOf(menu);
            popupAt = below;
            menu->hide();
            ringed = QRect(button->mapTo(vp, QPoint(0, 0)), button->size());
        }
        if (!popupImage.isNull())
            area = area.united(QRect(popupAt, popupImage.deviceIndependentSize().toSize())
                                       .adjusted(-8, -8, 8, 8));
        area = area.intersected(vp->rect().adjusted(0, 0, 0, 400));
        settle();

        const QImage canvas = pixelsOf(vp);
        QImage out = blank(area.size(), ratio);
        QPainter p(&out);
        p.fillRect(QRect(QPoint(0, 0), area.size()), pal.color(QPalette::Window));
        blit(p, QPoint(0, 0), canvas, area.intersected(vp->rect()));
        if (!popupImage.isNull()) {
            const QPoint origin = popupAt - area.topLeft();
            p.drawImage(origin, popupImage);
            p.setPen(pal.color(QPalette::Mid));
            p.drawRect(QRect(origin, popupImage.deviceIndependentSize().toSize())
                               .adjusted(0, 0, -1, -1));
        }
        if (!ringed.isNull())
            ring(p, ringed.translated(-area.topLeft()), accent);
        else if (what == QLatin1String("bar"))
            ring(p, bar->geometry().translated(-area.topLeft()), accent);
        return out;
    }

    return fail(QStringLiteral("“%1” is not menu:, tool:, panel:, dialog: or textbar:").arg(kind));
}

QImage MainWindow::guideShot(const QString &part, QString *error)
{
    // A photograph has no desktop behind it: always solid (JAN-1129).
    holdSolid(true);
    const auto solidUntilDone = qScopeGuard([this] { holdSolid(false); });
    const auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return QImage();
    };

    // Staged the way the window is when there is work in it: a page open at
    // Fit Page, a text frame selected so the context toolbar is the text
    // one, and Attributes and Arrange on — they are off by default, but the
    // guide names them, so the picture has to show where they go. Smaller
    // than the How To window, so the parts are bigger on the printed page.
    const QSize was = size();
    resize(1280, 880);
    QStringList switchedOn;
    for (const QString &toggle : {QStringLiteral("view.toolbars.attributes"),
                                  QStringLiteral("view.toolbars.arrange")}) {
        QAction *a = action(toggle);
        if (a && !a->isChecked()) {
            a->setChecked(true);
            switchedOn.append(toggle);
        }
    }
    if (m_canvas && m_publication) {
        for (const Doc::PageObject &o : m_publication->objectsInPaintOrder(0)) {
            if (o.type == Doc::ObjectType::TextFrame) {
                m_canvas->setSelection({o.id});
                break;
            }
        }
    }
    settle();
    if (QAction *fit = action(QStringLiteral("view.fit-page")))
        fit->trigger();
    settle();

    // The first group down the right, which is the one a close-up of "a
    // Studio group" shows and whose tab strip the picture numbers.
    StudioDock *firstRight = nullptr;
    int firstTop = INT_MAX;
    const auto column = [this, &firstRight, &firstTop](Qt::DockWidgetArea side) {
        QRect r;
        for (StudioDock *group : std::as_const(m_studioDocks)) {
            QDockWidget *d = group->dockWidget();
            if (!d->isVisible() || d->isFloating() || dockWidgetArea(d) != side)
                continue;
            const QRect at = inWindow(d, this);
            r = r.united(at);
            if (side == Qt::RightDockWidgetArea && at.top() < firstTop && group->tabs()) {
                firstTop = at.top();
                firstRight = group;
            }
        }
        return r;
    };
    const QRect left = column(Qt::LeftDockWidgetArea);
    const QRect right = column(Qt::RightDockWidgetArea);

    const auto shown = [this](QWidget *w) {
        return w && w->isVisible() ? inWindow(w, this) : QRect();
    };
    const auto bar = [this](QWidget *w) {
        return w && w->isVisible() ? contentsInWindow(w, this) : QRect();
    };
    const auto rectOf = [&](const QString &id) -> QRect {
        if (id == QLatin1String("menu-bar"))
            return shown(menuBar());
        if (id == QLatin1String("standard-toolbar"))
            return bar(m_standardBar);
        if (id == QLatin1String("attributes-toolbar"))
            return bar(m_attributesBar);
        if (id == QLatin1String("arrange-toolbar"))
            return bar(m_arrangeBar);
        if (id == QLatin1String("context-toolbar"))
            return bar(m_contextBar);
        if (id == QLatin1String("tools-rail"))
            return shown(m_toolsRail);
        if (id == QLatin1String("horizontal-ruler"))
            return shown(m_hRuler);
        if (id == QLatin1String("vertical-ruler"))
            return shown(m_vRuler);
        if (id == QLatin1String("canvas"))
            return shown(m_canvas);
        if (id == QLatin1String("library"))
            return left;
        if (id == QLatin1String("studio"))
            return part.isEmpty() ? right
                                  : (firstRight ? shown(firstRight->dockWidget()) : QRect());
        if (id == QLatin1String("studio-tabs"))
            return firstRight ? shown(firstRight->tabs()->tabBar()) : QRect();
        if (id == QLatin1String("page-navigation"))
            return shown(m_statusSegments.value(QStringLiteral("Page navigation")));
        if (id == QLatin1String("status-bar"))
            return shown(statusBar());
        if (id == QLatin1String("hint-bar"))
            return shown(m_hintBarRow);
        return {};
    };

    const qreal ratio = devicePixelRatioF();
    const QPalette pal = palette();
    const QColor accent = pal.color(QPalette::Highlight);
    const QImage window = pixelsOf(this);
    QImage out;
    QString why;
    if (part.isEmpty()) {
        out = window.copy();
        out.setDevicePixelRatio(ratio);
        QPainter p(&out);
        p.setRenderHint(QPainter::Antialiasing);
        // Every outline first and every number after, so no outline is
        // drawn across a number.
        QList<QPair<QPoint, int>> numbers;
        int n = 0;
        for (const Asset::WindowPart &one : Asset::windowParts()) {
            ++n;
            const QRect r = rectOf(one.id);
            if (r.isEmpty()) {
                why = QStringLiteral("the window is not showing %1").arg(one.id);
                break;
            }
            p.setPen(QPen(accent, 2));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(r).adjusted(1.5, 1.5, -1.5, -1.5), 4, 4);
            // Where on the part its number goes: over a stretch of it that
            // has nothing much to read, and clear of its neighbours' numbers.
            const QPoint c = r.center();
            QPoint at(r.right() - 24, c.y());
            if (one.id == QLatin1String("menu-bar") && !menuBar()->actions().isEmpty())
                // Past the last title, not over the buttons at the bar's end.
                at = QPoint(menuBar()->actionGeometry(menuBar()->actions().last()).right() + 40,
                            c.y());
            else if (one.id == QLatin1String("standard-toolbar"))
                at = QPoint(r.right() + 26, c.y());
            else if (one.id == QLatin1String("studio-tabs"))
                at = QPoint(r.left() - 20, c.y());
            else if (one.id == QLatin1String("page-navigation"))
                at = QPoint(r.left() - 22, c.y());
            else if (one.id == QLatin1String("tools-rail"))
                at = QPoint(c.x(), r.top() + r.height() * 3 / 5);
            else if (one.id == QLatin1String("horizontal-ruler"))
                at = QPoint(r.left() + r.width() * 3 / 4, c.y());
            else if (one.id == QLatin1String("vertical-ruler"))
                at = QPoint(c.x(), r.top() + r.height() * 4 / 5);
            else if (one.id == QLatin1String("canvas"))
                at = r.topLeft() + QPoint(40, 40);
            else if (one.id == QLatin1String("library") || one.id == QLatin1String("studio"))
                at = QPoint(c.x(), r.bottom() - 40);
            else if (one.id == QLatin1String("status-bar"))
                at = QPoint(r.left() + 120, c.y());
            numbers.append({at, n});
        }
        for (const auto &[at, number] : std::as_const(numbers))
            badge(p, at, number, pal);
    } else {
        const QRect r = rectOf(part);
        if (r.isEmpty())
            why = QStringLiteral("the window is not showing %1").arg(part);
        else {
            QWidget *row = nullptr;
            if (part == QLatin1String("status-bar"))
                row = statusBar();
            else if (part == QLatin1String("context-toolbar"))
                row = m_contextBar;
            else if (part == QLatin1String("tools-rail"))
                row = m_toolsRail;
            out = closeUp(window, r, row, this, ratio);
        }
    }

    if (m_canvas)
        m_canvas->setSelection({});
    for (const QString &toggle : std::as_const(switchedOn))
        action(toggle)->setChecked(false);
    resize(was);
    settle();
    return why.isEmpty() ? out : fail(why);
}
