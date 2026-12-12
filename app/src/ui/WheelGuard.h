#pragma once

#include <QObject>

class QWidget;

/** A wheel notch does not change a field the pointer is only passing over.
 *
 *  Qt's default for an unfocused `QComboBox`, `QSpinBox`, `QDoubleSpinBox` and
 *  `QSlider` is to take a wheel notch and change the value with it, silently
 *  and with nothing clicked. That is how Jan's interface scale came to be 2×.
 *  Measured on his live preferences, from a launch at 07:25 on 12 December,
 *  against the backup of the 5th in which neither key existed:
 *
 *      uiScale=2     the default is 1.0, the maximum is 2.0
 *      iconSize=24   the default is 20 px, the maximum is 24 px
 *
 *  Both are what the wheel produces and nothing else is: four notches up the
 *  scale's 0.25 step reaches 2.0 and clamps there, which is why a number that
 *  was nobody's decision reads like a deliberate one, and one notch down the
 *  icon sizes {16, 20, 24} reaches 24. He was asked and answered "probably
 *  me... but I didnt change the scale", and he was right both times (JAN-501).
 *
 *  Reproduced in this repository before the fix: a spontaneous wheel over an
 *  unfocused `QDoubleSpinBox(1.0, 2.0, step 0.25)` four times gives 2.0, one
 *  notch over an unfocused combo of {16, 20, 24} starting at 20 gives 24, and
 *  the combo takes the keyboard focus on the way past.
 *
 *  It matters more here than it would in most applications. Wheel-to-zoom is a
 *  gesture this canvas is driven with constantly (JAN-336, JAN-360), so the
 *  hand is already on the wheel; the Studio's panels are columns of these four
 *  controls; and both of the preferences above are ones the window cannot show
 *  you the result of until the next launch (JAN-456). So the fault arrives as a
 *  window that is wrong for no reason anybody can account for.
 *
 *  **One filter on the application, not a line per widget.** There are some six
 *  hundred of these controls across twenty-three files of dialogs and panels,
 *  and a guard written out per widget is a guard the next one will not have.
 *  The filter is installed on the application once, before any window is built,
 *  and it does two things:
 *
 *  - On `QEvent::Polish` — which every widget gets, once, before it is first
 *    shown — it drops `Qt::WheelFocus` to `Qt::StrongFocus`. A combo box with
 *    the default policy is *focused* by the first notch and changes value on
 *    the second, so a guard that only asked `hasFocus()` would stop one notch
 *    of a flick and let the rest through. Only that one value is rewritten: a
 *    widget that was given a policy of its own keeps it.
 *  - On `QEvent::Wheel` it swallows the event when the control under the
 *    pointer has not been clicked into. `ignore()` and then `true`, which is
 *    the whole difference between a guard and a dead patch: the event is not
 *    delivered to the control, is still unaccepted, and Qt's own walk up the
 *    parent chain carries it to the enclosing scroll area — so the wheel still
 *    scrolls a Studio panel whose rows are spin boxes, which is what the
 *    gesture was for.
 *
 *  A control that has been clicked into is left alone and still takes the
 *  wheel, because then the wheel is addressed to it.
 *
 *  **Every region, not only §14's dialogs and §12's panels.** JAN-501 asked for
 *  those two, and scoping it to them would mean walking up the parent chain on
 *  every notch to find out which region a control is in — to leave the standard
 *  toolbar's Zoom and the status bar's Measurement units, which are the same
 *  fault in a place the card did not happen to name. There is no control in
 *  this window whose value a passing wheel notch should set.
 *
 *  The canvas is not touched by any of this: `CanvasView` is a
 *  `QAbstractScrollArea` with its own `wheelEvent`, not one of the four. */
class WheelGuard : public QObject
{
    Q_OBJECT

public:
    /** The guard onto the running QApplication. Before any widget exists, so
     *  that every widget's Polish is seen. Safe to call more than once — the
     *  GUI tests call it in their own init. */
    static void install();

private:
    WheelGuard() = default;

    bool eventFilter(QObject *watched, QEvent *event) override;
};
