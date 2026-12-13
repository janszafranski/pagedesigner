#include "WheelGuard.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QSlider>
#include <QWidget>

namespace {

WheelGuard *g_installed = nullptr;

/** The four controls Qt changes the value of on an unfocused wheel notch.
 *  `QAbstractSpinBox` rather than its three subclasses, so a date edit is
 *  covered too, and `QSlider` rather than `QAbstractSlider`, which would take
 *  in every scroll bar in the window. */
bool takesTheWheel(const QWidget *widget)
{
    return qobject_cast<const QAbstractSpinBox *>(widget)
        || qobject_cast<const QComboBox *>(widget) || qobject_cast<const QSlider *>(widget);
}

/** The control @a widget's wheel belongs to.
 *
 *  A spin box and an editable combo box are each two widgets, and the one under
 *  the pointer is the inner `QLineEdit` — which ignores the wheel and lets Qt
 *  carry it up to the outer control. Asking the line edit alone would therefore
 *  guard nothing *and* let the pass-through grant the focus that makes the next
 *  notch count. Qt writes the relation down as the line edit's focus proxy, so
 *  following it is how an event that arrived at the child is attributed to the
 *  control that will act on it. */
QWidget *controlFor(QWidget *widget)
{
    while (QWidget *proxy = widget->focusProxy())
        widget = proxy;
    return widget;
}

} // namespace

void WheelGuard::install()
{
    if (g_installed)
        return;
    g_installed = new WheelGuard;
    g_installed->setParent(qApp);
    qApp->installEventFilter(g_installed);
}

bool WheelGuard::eventFilter(QObject *watched, QEvent *event)
{
    // Every event in the application comes through here, so the type is asked
    // first and is the whole cost this filter has on any other one.
    const QEvent::Type type = event->type();
    if (type != QEvent::Wheel && type != QEvent::Polish)
        return false;

    auto *widget = qobject_cast<QWidget *>(watched);
    if (!widget)
        return false;

    if (type == QEvent::Polish) {
        // Qt's default for these controls, and only that: a widget that asked
        // for a focus policy of its own has a reason to have it.
        if (widget->focusPolicy() == Qt::WheelFocus && takesTheWheel(widget))
            widget->setFocusPolicy(Qt::StrongFocus);
        return false;
    }

    QWidget *control = controlFor(widget);
    if (!takesTheWheel(control) || control->hasFocus())
        return false;

    // Ignored, not accepted. The control does not see it, and Qt's walk up the
    // parent chain carries it on to whatever scroll area the control is sitting
    // in — so the panel still scrolls under the pointer.
    event->ignore();
    return true;
}
