// The How To panel's pictures, taken (JAN-998).
//
// Every picture in the panel is a crop of this window with the thing to click
// ringed, and every one is made here rather than by hand, so that when a menu
// moves or a panel is redesigned `tools/howto-shots.sh` takes them all again
// and the panel cannot go on showing an application that no longer exists.
// Asset::HowToShot lists the four kinds of target; each has a function below.
#include "MainWindow.h"

#include "CanvasView.h"
#include "ToolFlyout.h"
#include "../doc/Publication.h"
#include "UiSpec.h"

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

/** A widget's own pixels at one device pixel per logical one, so the
 *  rectangles below can be used on it without scaling. */
QImage pixelsOf(QWidget *widget)
{
    QImage image = widget->grab().toImage();
    if (image.devicePixelRatio() != 1.0) {
        image = image.scaled(widget->size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        image.setDevicePixelRatio(1.0);
    }
    return image;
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

} // namespace

QImage MainWindow::howToShot(const QString &target, QString *error)
{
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
        QPoint at(titleRect.left(), bar.height());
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
        int bottom = bar.height();
        for (const Placed &one : placed) {
            right = qMax(right, one.at.x() + one.image.width() + 8);
            bottom = qMax(bottom, one.at.y() + one.image.height() + 8);
        }
        QImage whole(right - left, bottom, QImage::Format_ARGB32_Premultiplied);
        whole.fill(Qt::transparent);
        {
            QPainter p(&whole);
            p.drawImage(QPoint(0, 0), bar, QRect(left, 0, right - left, bar.height()));
            // The menu's title as the bar shows it while the menu is open.
            QColor open = accent;
            open.setAlpha(60);
            p.fillRect(titleRect.translated(-left, 0), open);
            for (const Placed &one : placed) {
                const QPoint origin = one.at - QPoint(left, 0);
                p.drawImage(origin, one.image);
                p.setPen(pal.color(QPalette::Mid));
                p.drawRect(QRect(origin, one.image.size()).adjusted(0, 0, -1, -1));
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
        const int barH = bar.height();
        const bool cutTop = top > barH + row;
        const bool cutEnd = end < bottom - row;
        if (!cutTop)
            top = barH;
        if (!cutEnd)
            end = bottom;
        const int gap = cutTop ? 10 : 0;
        QImage out(whole.width(), barH + gap + (end - top), QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        QPainter p(&out);
        p.drawImage(QPoint(0, 0), whole, QRect(0, 0, whole.width(), barH));
        p.drawImage(QPoint(0, barH + gap), whole, QRect(0, top, whole.width(), end - top));
        QPen torn(pal.color(QPalette::Mid), 1, Qt::DashLine);
        p.setPen(torn);
        if (cutTop)
            p.drawLine(0, barH + gap - 1, out.width(), barH + gap - 1);
        if (cutEnd)
            p.drawLine(0, out.height() - 1, out.width(), out.height() - 1);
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
        QImage out(crop.width() + (nameWidth ? nameWidth + 28 : 8), crop.height(),
                   QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        QPainter p(&out);
        p.drawImage(QPoint(0, 0), window, crop);
        // Only the rail and the flyout row: whatever the window has beside
        // the rail is cleared rather than left as half-words, and the empty
        // parts of every picture are transparent so they take the panel's
        // own background, whichever grey that is.
        const int railRight = inWindow(m_toolsRail, this).right() + 1 - crop.left();
        QRegion beside(QRect(railRight, 0, out.width() - railRight, out.height()));
        if (flyout)
            beside -= inWindow(flyout, this).translated(-crop.topLeft());
        p.save();
        p.setClipRegion(beside);
        p.setCompositionMode(QPainter::CompositionMode_Clear);
        p.fillRect(out.rect(), Qt::transparent);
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
        QImage out = window.copy(crop);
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

    return fail(QStringLiteral("“%1” is not menu:, tool:, panel: or dialog:").arg(kind));
}
