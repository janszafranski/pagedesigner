#include "PanelCensus.h"

#include "../UiSpec.h"

#include <QRegularExpression>

#include <algorithm>

namespace {

/** The claim, kept on the widget rather than in a registry of our own. A
 *  registry would have to be keyed on something and emptied at some point, and
 *  both of those are bugs waiting: a window is built more than once in one
 *  test run, and two windows are open at once in several. The claim belongs to
 *  the widget and dies with it. */
const char *const kWired = "specWired";
const char *const kReadReason = "specReadClaim";
const char *const kShowsReason = "specShowsClaim";

/** Every widget standing for @a panel's control @a label: the one named for it,
 *  or the several named for its parts. The specification's labels carry no
 *  colon of their own (asserted by the census test), so requiring one after the
 *  label cannot mistake one control for another. */
QList<QWidget *> controlWidgets(const QWidget *window, const QString &panel,
                                const QString &label)
{
    const QString base = PanelCensus::name(panel, label);
    const QRegularExpression named(QRegularExpression::anchoredPattern(
        QRegularExpression::escape(base) + QStringLiteral("(?::.*)?")));
    return window->findChildren<QWidget *>(named);
}

} // namespace

QString PanelCensus::name(const QString &panel, const QString &label)
{
    return QStringLiteral("panel:%1:%2").arg(panel, label);
}

QString PanelCensus::part(const QString &label, const QString &within)
{
    return label + QLatin1Char(':') + within;
}

void PanelCensus::Detail::markWired(QWidget *widget)
{
    widget->setProperty(kWired, true);
}

bool PanelCensus::isWired(const QWidget *widget)
{
    return widget && widget->property(kWired).toBool();
}

void PanelCensus::claimRead(QWidget *widget, const QString &panel, const QString &label,
                            const QString &reason)
{
    widget->setObjectName(name(panel, label));
    widget->setProperty(kReadReason, reason);
    Detail::markWired(widget);
}

QString PanelCensus::readReason(const QWidget *widget)
{
    return widget ? widget->property(kReadReason).toString() : QString();
}

void PanelCensus::claimShows(QWidget *widget, const QString &panel, const QString &label,
                             const QString &reason)
{
    widget->setObjectName(name(panel, label));
    widget->setProperty(kShowsReason, reason);
    Detail::markWired(widget);
}

QString PanelCensus::showsReason(const QWidget *widget)
{
    return widget ? widget->property(kShowsReason).toString() : QString();
}

QStringList PanelCensus::unclaimedLabels(const QWidget *window, const QString &panel)
{
    QStringList out;
    const UiSpec::Panel *spec = UiSpec::panel(panel);
    if (!spec)
        return out;
    for (const UiSpec::Control &c : spec->controls) {
        if (c.separator)
            continue;
        // A walk from the *window* and not from the panel: §12.1 lets a panel
        // be torn off its group, and a torn-off panel is reparented onto
        // StudioDock's float host. It is still inside the window, which is the
        // only thing this needs to be true.
        const QList<QWidget *> widgets = controlWidgets(window, panel, c.label);
        // Unclaimed if nothing carries the name, or if any one of the widgets
        // that does was never connected. Every part has to answer, so an inert
        // part cannot shelter behind its wired siblings.
        const bool claimed = !widgets.isEmpty()
            && std::all_of(widgets.cbegin(), widgets.cend(),
                           [](const QWidget *w) { return isWired(w); });
        if (!claimed)
            out.append(c.label);
    }
    return out;
}

QPair<int, int> PanelCensus::claimed(const QWidget *window, const QString &panel)
{
    const UiSpec::Panel *spec = UiSpec::panel(panel);
    if (!spec)
        return {0, 0};
    int total = 0;
    for (const UiSpec::Control &c : spec->controls) {
        if (!c.separator)
            ++total;
    }
    return {total - int(unclaimedLabels(window, panel).size()), total};
}
