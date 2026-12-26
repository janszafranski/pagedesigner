#pragma once

#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE
class QMenu;
class QWidget;
QT_END_NAMESPACE

// data/control-hints.json, compiled into the binary: one authored sentence per
// control label saying what the control *does*.
//
// **Why this file exists.** Jan, 16 December: "there are no (or very little)
// hints on hover in the apps. Please add them to all apps as a matter of
// urgency, and remember to add them whenever something new is added to any of
// the apps." Measured rather than assumed, this window was not short of
// tooltips — `widgetForControl()` has always set one on every control it
// builds, and the seven hand-written panels set one on every button of theirs.
// What it set was `c.label`. The hover hint for *Paper Size* was the words
// "Paper Size", on the control already labelled Paper Size, which is the
// complaint in its purest form: 838 control instances over 593 distinct
// labels, and the hint told a reader nothing the label had not.
//
// So the hint is authored, not composed. The specification's own cells — the
// `values` list, the default, the note — are run on after it where there are
// any, because the range is worth having once you know what the number is
// *for*.
//
// **Keyed on the label.** PAGEdesigner keys its controls by specification
// label everywhere already: `panel:layers:Edit All Layers`,
// `context:Paper Size`, and `PanelCensus::name()`'s note on why a second
// naming convention beside the labels is what made a census impossible before.
// This map follows that, with one normalisation — a trailing ellipsis is
// punctuation on a label and not a different command, so "Publication Setup…"
// and "Publication Setup" are one row. (GRAPHICartist's equivalent shares the
// normalisation with its *icon* map, which is keyed by label; this tree's icon
// map is keyed by icon id, so there is nothing here to share it with.)
namespace Hints {

/** Read the map. False, with @a error set, when it is missing or empty —
 *  fatal in the same way a missing `spec/ui-spec.json` is, because a window
 *  built without it would silently fall back to naming every control after
 *  itself, which is the state this card exists to end. */
bool load(QString *error);

/** The key @a label is looked up under: lower-cased, trailing ellipsis and
 *  full stops dropped. Applied to both sides of the map so the two can never
 *  disagree. */
QString labelKey(const QString &label);

/** The authored hint for @a label, or empty when nobody wrote one. */
QString forLabel(const QString &label);

/** The hint to put on a widget for @a label: the authored sentence, or @a
 *  label itself when there is none.
 *
 *  **This is the call that makes the test work.** Asking for a hint records
 *  the gap when there is not one, at the one moment a control is actually
 *  built — so `unhinted()` below reports the controls a person can hover
 *  rather than every row the specification happens to contain, and a control
 *  added to docs/UI-SPEC.md with no row in data/control-hints.json fails the
 *  suite instead of quietly shipping a hint that repeats its own name. */
QString tipFor(const QString &label);

/** @a extra run on after the authored sentence — the specification's `values`
 *  and default cells, or a shortcut, or the phase an unimplemented control is
 *  waiting for. Empty parts are dropped, so a control with nothing to add
 *  reads as the sentence alone. */
QString tipFor(const QString &label, const QStringList &extra);

/** The hover hint for the menu item whose specification id is @a id and whose
 *  label is @a label.
 *
 *  Two keys, in this order. `byMenuPath` wins where it has a row; everything
 *  else falls back to the control's own row in `byLabel`, which is both the
 *  common case and the point — Edit ▸ Copy and §5's Copy button are one
 *  command and want one sentence, and 128 of the 326 menu labels already had
 *  one written for the control of the same name.
 *
 *  **Keyed by id and not by a label path.** This tree addresses a menu item by
 *  id everywhere else — `m_actions`, `m_implemented`, `phaseFor()` — and an id
 *  is unique where a label is not: *Picture…* is File ▸ Import and File ▸
 *  Export, *Table* is three commands in the Table menu and *Delete* is two.
 *  The id is also what a failure prints and what an author types into the file.
 *
 *  **The override matters as much as the fill.** Of the 128 that resolved
 *  against `byLabel` before this card, 22 resolved to a sentence about an
 *  unrelated control that happened to share the name: View ▸ Snap To ▸ Guides
 *  read "How many guides are selected" — §12.5's status-bar readout — and View
 *  ▸ Workspace ▸ Layout read "Whether the calendar shows a month, a week or a
 *  year". A wrong sentence is worse than a tautology, and nothing but a row
 *  keyed on the item itself can correct one.
 *
 *  Empty when nobody authored one, with the id recorded for
 *  `unhintedMenuItems()`. Empty rather than the label, for the reason
 *  `tipFor()` returns the label and this does not: a control with a bad
 *  tooltip is still a control the eye skips, but a *menu item* with its own
 *  name in a yellow box over the menu is a box the reader has to dismiss to
 *  read the item it is covering. */
QString forMenu(const QString &id, const QString &label);

/** The hint for an item on a menu that is **not** on the menu bar: §5's and
 *  §9's toolbar dropdowns, and the Pages panel's right-click (JAN-770).
 *
 *  Keyed "<owner> ▸ <item>" and not by a specification id, because these items
 *  have no id to key by — they are not in §4's menu tree, so `makeAction()`
 *  never saw them and `m_actions` does not hold them. The owner is the
 *  specification label of the control the menu hangs off, which is the one name
 *  these do have and the one a reader would name them by: *Crop ▸ Remove Crop*.
 *
 *  Falls back to `byLabel` exactly as `forMenu()` does, and for the same
 *  reason: Crop ▸ Crop to Shape and the Arrange menu's are one command and want
 *  one sentence. Items whose label is the control's *value* rather than a
 *  command — a legend position, a border pattern, an event type — compose their
 *  hint at the build site instead, because an authored row per value would be a
 *  second copy of the specification's Values cell. */
QString forMenuItem(const QString &owner, const QString &label);

/** The hint for one member of a run of buttons — §11.4's Align is Left,
 *  Centre, Right and Justify side by side, and §9.12's Align is the same four.
 *
 *  Keyed "<run> \u25b8 <member>", because a member label on its own is not
 *  unique in this window: *Centre* is one of these four and is also §9.26's
 *  pivot drop-down, and the two want different sentences. Falls back to the
 *  bare member label, which is right for the members that are unambiguous.
 *  The gap is recorded under the qualified name, so a run added without hints
 *  names its run in the failure. */
QString tipForMember(const QString &run, const QString &member);

/** The hint for a Tools rail entry: @a id's own sentence from
 *  `spec/ui-spec.json`'s `toolHints` where there is one, and this map by
 *  @a label where there is not.
 *
 *  **Why the rail is keyed by id and nothing else is.** Those 31 sentences
 *  were written for §12.2's Hintline (JAN-375) and are the reviewed wording
 *  for what each tool does with a drag — "Click for corners, drag for curves"
 *  — and until now they reached the status bar only, while the hover tooltip
 *  said "Pen (N)". Reading them here is reuse rather than a second copy. It
 *  also settles the four labels a rail tool shares with a toolbar control:
 *  *Fill* the tool fills or drags a gradient across an object and *Fill* on §5's bar
 *  paints its inside, and a map keyed by label cannot hold both. Only one of
 *  the two has an id. */
QString forTool(const QString &id, const QString &label);

/** Seat @a hint on @a widget and record both @a label and @a hint on it, so
 *  the suite can check the authored sentence actually *arrived*.
 *
 *  **Why the sentence and not just the label.** "No hint that restates its
 *  label" is not the same assertion as "the hint reached the widget", and the
 *  difference is not academic: §4's Publish PDF button adopts the
 *  `file.export.pdf` action, `connectOutputActions()` stamped that action's own
 *  text over its tooltip afterwards, and the button showed "PDF…". That is not
 *  a restatement of *Publish PDF* and it is not blank, so neither of the other
 *  two rules could see it — only holding the tooltip against the sentence it
 *  was given can. A caller that runs a shortcut, a phase or the current value
 *  on after the sentence may overwrite the tooltip afterwards; the check is
 *  containment, so composing is allowed and dropping is not. A control that
 *  means to say something else entirely declares it with `reseat()`.
 *
 *  Takes a `QWidget *` as `void *` would not: this is the one place the two
 *  properties are named, so a site that seats one and forgets the other cannot
 *  exist. */
void seat(QWidget *widget, const QString &label, const QString &hint);

/** Let @a menu show its items' hover hints at all.
 *
 *  `QMenu::toolTipsVisible` is **false** by default, and with it false
 *  `QMenu::event()` throws the ToolTip event away without so much as reading
 *  the action under the pointer. An item can carry a perfectly good sentence
 *  and a person hovering it still reads nothing.
 *
 *  JAN-724 set the flag in `buildMenus()`, which is §4's menu bar and nothing
 *  else, and the flag is a property of each `QMenu` object — so eleven menus
 *  on the bar carrying it says nothing whatever about the thirteen that are
 *  not on it: §5's and §9's toolbar dropdowns, and the Pages panel's
 *  right-click. One function rather than a bare `setToolTipsVisible()` per
 *  site, because four files build menus here and the next one will be a fifth.
 *  `WindowMenuHintRow::everyMenuOffTheMenuBarSaysWhatItDoesAndQtWillShowIt`
 *  holds every menu it can reach to this. */
void showOnHover(QMenu *menu);

/** Replace the sentence @a widget was seated with, keeping its label.
 *
 *  For the control that deliberately says something *other* than its authored
 *  hint because of the state it is in: Pick from Screen on a session with no
 *  colour picker, How To's Do It on a topic this build has not wired, AI image…
 *  which carries a longer sentence than its row. Each of those replaces the
 *  hint with a real sentence that says why, and a bare `setToolTip()` there
 *  reads to the suite exactly like the Publish PDF defect — hint given, other
 *  text shown.
 *
 *  So the difference is declared rather than guessed at. Containment stays the
 *  default and this is the documented way out of it, which is the same bargain
 *  `noHint` strikes in the data file. It is not a way to show a *name*: the
 *  tooltip still has to say something the label did not, and rule 2 is what
 *  checks that. */
void reseat(QWidget *widget, const QString &hint);

/** The property names `seat()` writes, for the suite to read back. */
const char *labelProperty();
const char *hintProperty();

/** True when @a hint does nothing the label did not already do.
 *
 *  Two shapes count. The one that shipped here is a hint that *is* the label.
 *  The other is a hint that opens with the label and then only runs something
 *  on after it — "Paper Size — A4, A3, A5, Letter…" — which reads as
 *  informative and is not.
 *
 *  So the test is the label followed by a *separator*, not the label followed
 *  by anything: rejecting every hint that merely begins with the label's
 *  letters would throw out the good ones too. "Open a publication already
 *  saved on this computer" opens with the word *Open* because that is the
 *  verb, and under a plain prefix rule the one-letter label *H* would condemn
 *  "How tall the selection is" on its first character. */
bool restatesLabel(const QString &label, const QString &hint);

/** Labels exempted by the file's `noHint` object, with the reason each gives. */
QStringList exempt();

/** True when @a label is exempt. */
bool isExempt(const QString &label);

/** Labels that were built with no authored hint and no exemption, in the order
 *  a sorted list wants. Populated by `tipFor()` as the window is built. */
QStringList unhinted();

/** Menu item ids that were built with no authored hint, in sorted order.
 *  Populated by `forMenu()` as the menu bar is built.
 *
 *  Separate from `unhinted()` so a failure names the surface it is about, and
 *  because the two are fixed in different places in the data file. */
QStringList unhintedMenuItems();

/** Labels whose authored hint only restates the label, with the hint, for the
 *  suite to print. A hint like that passes a non-empty check and still fails
 *  the reader, so it is counted separately rather than not at all. */
QStringList tautological();

/** Every label the map has a hint for. The census reads this to hold the file
 *  against the specification in the other direction — a row for a control
 *  nothing builds any more is dead weight, not coverage. */
QStringList mappedLabels();

/** Forget what has been recorded. The suite builds several windows and each
 *  case wants its own reading. */
void resetGaps();

} // namespace Hints
