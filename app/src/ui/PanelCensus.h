#pragma once

#include <QObject>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <utility>

/** The per-control census for §11's 21 Studio panels — JAN-632, the half of
 *  JAN-617 the context rows left behind.
 *
 *  **Why this is not GRAPHICartist's `Panels::inertLabels()`.** There the
 *  panels are *generated* from the specification and wired by label: the
 *  window asks `panels->control(panel, label)`, the lookup records the claim
 *  on the way past, and the census is a by-product of how the wiring already
 *  works. PAGEdesigner's panels are hand-written `QWidget` subclasses holding
 *  member pointers — `m_hex`, `m_editAll`, `m_relativeTo` — connected
 *  directly. There is no label-keyed lookup to harvest, so the claim has to be
 *  made at the wiring site.
 *
 *  **What stops the claim from lying.** JAN-617's warning about a census of
 *  this shape is that a hand-made claim drifts: a control wired without a
 *  claim beside it reads as inert, and — far worse, because it reads as good
 *  news — a claim left beside a connection that was deleted reads as live. So
 *  `wire()` below does not sit beside the connection: it *is* the connection.
 *  It names the widget from the specification's own label, makes the
 *  connection, and records the claim only if Qt returned a live one. Delete
 *  the handler and the call stops compiling; aim it at a signal the widget
 *  does not have and the claim is not recorded. There is no arrangement of
 *  this call that claims a control it did not connect.
 *
 *  The one thing it cannot prove is that the handler *does* something — that
 *  is what each panel's own test is for. This answers the narrower question
 *  JAN-617 asked: is the control attached to anything at all, or is it present
 *  and inert.
 */
namespace PanelCensus {

/** The object name the control for specification label @a label of panel
 *  @a panel carries — `panel:layers:Edit All Layers`.
 *
 *  The label and not an id of our own. §11.3's labels are the index the
 *  specification offers, and a second naming convention beside them is what
 *  made a census impossible before: `panel:colour:Hex` was a label,
 *  `panel:layers:editAllLayers` a camelCase id and `panel:transform:apply`
 *  kebab, so nothing could be matched against the specification without
 *  guessing. */
QString name(const QString &panel, const QString &label);

/** The label to pass for one widget of a specified control that is made of
 *  several — §11.3's Position and Size is four fields and the aspect lock, its
 *  Reference Point is nine buttons, and Align's Horizontal is a run of three.
 *
 *  `part("Position and Size", "Width")` names the field
 *  `panel:transform:Position and Size:Width`, and the census treats every
 *  widget named under `panel:transform:Position and Size` as that one control.
 *  **All of them must be claimed for the control to be**, which is the only
 *  direction that is safe: an aspect lock nobody connected must not be able to
 *  hide inside a compound that four wired fields have already made read as
 *  live. The parts keep their own tails so a test can still address one.
 *
 *  Widgets may equally all carry the bare label — Images' Show is three
 *  exclusive buttons wired identically, and there is nothing to tell apart. */
QString part(const QString &label, const QString &within);

namespace Detail {
/** `wire()` is a template in a header and this is the one thing it needs that
 *  is not, which keeps the property name in a single place. */
void markWired(QWidget *widget);
} // namespace Detail

/** True if @a widget was named and connected through `wire()` or declared
 *  through `claimRead()`. */
bool isWired(const QWidget *widget);

/** Name @a widget for @a panel's specification control @a label, connect
 *  @a signal to @a handler on @a context, and record the claim — one call, in
 *  that order, because the claim is only honest as a by-product of the
 *  connection. Returns @a widget so it can be used in an expression.
 *
 *  Call it once per control. A control driven by more than one signal — the
 *  Layers tree is edited in place *and* changes the current layer — calls it
 *  once per connection; the name and the claim settle on the same values
 *  again. */
template <typename Widget, typename Signal, typename Context, typename Handler>
Widget *wire(Widget *widget, const QString &panel, const QString &label, Signal signal,
             Context *context, Handler &&handler)
{
    widget->setObjectName(name(panel, label));
    const QMetaObject::Connection made =
        QObject::connect(widget, signal, context, std::forward<Handler>(handler));
    if (made)
        Detail::markWired(widget);
    return widget;
}

/** The claim for a control that is read rather than driven — one whose value
 *  the panel takes when something else asks, so there is no connection to
 *  make. @a reason is why, in the specification's terms, and is kept on the
 *  widget so the census can be read without the source beside it.
 *
 *  Rare on purpose. A control that is merely *populated* is not this: a strip
 *  the person picks from is driven by the picking, and a drop-down whose
 *  contents are refreshed but whose choice goes nowhere is exactly the inert
 *  control this census is looking for. */
void claimRead(QWidget *widget, const QString &panel, const QString &label,
               const QString &reason);

/** Why @a widget is claimed without a connection, or an empty string. */
QString readReason(const QWidget *widget);

/** The claim for a control that *shows* rather than takes — §11.3 types How-To's
 *  Topic as a `label`, and a label is written by the panel instead of signalling
 *  to it, so there is no connection to make and nothing reads its value either.
 *  @a reason names the function that writes it.
 *
 *  This is the weakest of the three claims and is counted apart from the others
 *  for that reason: `wire()` is checked by Qt, `claimRead()` can at least be
 *  read back against a named reader, and this one rests on the reason being
 *  true. It is still the honest answer for a display — a label nothing ever
 *  writes is exactly as inert as a button nothing connects, and calling a
 *  working readout inert would be the false positive this card said is worse
 *  than no census at all.
 *
 *  Not an escape hatch for a control that merely looks hard to wire: if a
 *  person can act on it, it is `wire()`'s. */
void claimShows(QWidget *widget, const QString &panel, const QString &label,
                const QString &reason);

/** Why @a widget is claimed as a display, or an empty string. */
QString showsReason(const QWidget *widget);

/** The specification labels of panel @a panel with no claim under @a window —
 *  no widget carries the name, or one of the widgets that does was never
 *  connected through it. Empty is the answer a finished panel gives.
 *
 *  Reported in §11.3's order rather than sorted, so the list reads as a walk
 *  down the panel. */
QStringList unclaimedLabels(const QWidget *window, const QString &panel);

/** How many of @a panel's controls carry a claim, over how many it specifies.
 *  `{0, n}` for a panel the census has not reached yet, which is not the same
 *  statement as "n inert" and is reported separately for that reason. */
QPair<int, int> claimed(const QWidget *window, const QString &panel);

} // namespace PanelCensus
