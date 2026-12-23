#pragma once

#include <QColor>
#include <QPalette>

// The flat look's arithmetic, ported from the suite's `flat chrome kit`
// (`apps/pagecreator/pagecreator.py` lines 631–1353 in
// `just-a-collection-of-apps` at `aa94d58`; the measured spec is JAN-204's
// `flat-design-spec`, and JAN-205/208/216/217 are where each number was
// argued).
//
// Surfaces in this look are told apart by **tone alone** — four solid fills, no
// gradient, no border, no shadow anywhere in the ladder. Every tone is a
// *relative* step off the live palette, taken in the direction of the text
// colour: lighter on a dark scheme, darker on Jan's light one. Never a literal.
//
// Flat is not the same thing as dark. The screenshot Jan liked is dark because
// his Zoom is dark; the look itself is theme-agnostic, which is why nothing
// here asks the palette what polarity it is and then branches on the answer.
//
// This half is deliberately free of widgets: it takes colours and palettes and
// returns colours. That is what lets `tests/check-flat` measure the ladder
// without building a window, and `DesktopTheme` is the half that does.
// ------------------------------------------------- the one recorded exception
//
// "no border" above has exactly one: **a region is separated from the next by a
// flat seam** — `--border-hard`, drawn at `--seam` between two chrome bars and
// at `--region-seam` round the canvas and a floating panel. UI-SPEC §12.6 is
// where it is argued and `app/app.qss` is where it is drawn.
//
// The band round a *docked* Studio group is the same joinery in a different
// colour since JAN-361: `--surface-toolbar`, because Jan asked for the dock's
// borders and the icon bars to be the one grey. It is still off the ladder's
// job of telling two surfaces apart and still a band rather than a line; what
// changed is which field it has to be seen against, and a group in the dock
// has chrome either side of it where a float has the desk.
//
// It used to be a 1px `--border-subtle` hairline, which kept the exception
// inside the ladder — the edge tokens stayed within a tone step of their
// surface, and that was the point. JAN-461 is Jan rejecting it for the fourth
// time, with the screenshot marked up: *flat black borders and not outlines*. A
// tone step is two or three L*, and 1px of it across a whole dock panel
// against a near-black desk is not an edge. So the seam is a band, drawn far
// enough off the chrome to be seen rather than a rung off it.
//
// **It is a tone and not a literal, and that is the second half of JAN-461.**
// The band was written as `#000000` in both themes, which is right on Jan's
// near-black scheme and is the old-fashioned look on a light one: black
// joinery on near-white chrome is an outlined window, which is exactly what the
// flat look is not, and it is where the "black bits carried over from dark
// mode" come from. `seamColour` takes the band off the live scheme instead —
// `SeamMinDL` away from the chrome, in the direction away from the paper. On a
// dark scheme there is no headroom that way and it clamps to `#000000`, which
// is byte-for-byte the band Jan accepted; on a light one it lands on a mid
// grey carrying the scheme's own hue.
//
// What bounds it is that a seam is **structural**. It separates two regions of
// the window and nothing smaller: the bars, the Studio groups, the canvas
// surround, and the things that float over them. No control has a border —
// `--border`, `--border-subtle` and `--border-strong` are still inside the
// ladder `tst_theme.cpp`'s `chromeHasNoGradient` measures, and since JAN-461's
// third pass nothing in `app.qss` draws them as a line at rest — and nothing
// has gained a gradient, a shadow or a bevel.
//
// It only works because of the other half of JAN-461: `SeamMinDL` below also
// keeps the desk clear of the seam, so the band reads as joinery rather than as
// more of the same hole. GRAPHICartist took the hairline version of this
// exception first (JAN-270) and will want the seam too, so the two applications
// do not disagree about what a panel looks like.

namespace Flat {

/** The three radii this header states. Flush for anything full-bleed — panels,
 *  docks, bars; card for what sits on top of something — cards, fields, menus,
 *  buttons, and floating surfaces, which take the same 6 on purpose; pill for
 *  pills and avatars, through `pill()` below and never written out.
 *
 *  Not "three and no others", which this said until JAN-871 and which was never
 *  quite true of the window: a box too small for 6 takes `--radius-sm` (3) — a
 *  tick box, a spin button, a list row — because Qt drops a radius above half
 *  the box rather than clamping it, so 6 on a 10px indicator is a *square*
 *  corner and not a rounder one. That one lives in the token spec rather than
 *  here because it is also GRAPHICartist's, and the four of them together are
 *  `spec/shared-metrics.json`, which all three builds carry byte-identical. */
constexpr int RadiusFlush = 0;
constexpr int RadiusCard = 6;
constexpr int RadiusPill = 999;

/** `barRung` on a light palette: the rung `--surface-raised` is on. */
constexpr int BarRungLight = 3;

/** One tone-step, as a fraction of the way from a surface to its text colour.
 *  6% is what the screenshot measured between its panel body and its header. */
constexpr double ToneStep = 0.06;

/** Minimum CIE L* between two chrome surfaces that meet along an edge — about
 *  where a step across a large flat field stops being visible. */
constexpr double ToneMinDL = 2.0;

/** The lowest CIE L* the ladder's base is allowed to sit at, and the one
 *  absolute lightness in a look that is otherwise entirely relative (JAN-471,
 *  ported here by JAN-511).
 *
 *  A relative ladder has nothing to be relative *to* at L* 0. The step is 6% of
 *  the way from the surface to the text, so the room a step has is proportional
 *  to the distance left, and sRGB is at its least linear right at black: off a
 *  pure #000000 window — which a scheme carrying only `background` still
 *  resolves to, and which Jan runs — the first rung is +4.32 dL*, the thinnest
 *  first rung any reference palette gets. It clears ToneMinDL, so nothing here
 *  is broken by the look's own floor; it is simply the whole of the chrome
 *  crowded into the bottom L* 12 of the range, which is what Jan photographed
 *  on the launcher and called a black band.
 *
 *  6.0 is the smaller of the two figures measured on JAN-471, and the smaller
 *  was taken deliberately: it is under the L* 7.07 of the Zoom dark screenshot
 *  the whole look was measured off, so the reference image's own tone does not
 *  move and every earlier judgement against it stays comparable. What it moves
 *  is only the schemes darker than that screenshot — this repository's mocha
 *  fixture 3.64 -> 9.26, and pure black 0.00 -> 11.76. Every light scheme comes
 *  out byte-identical, because none of them can enter the clamp. */
constexpr double LadderMinLStar = 6.0;

/** How many tone-steps the ladder's base may take to clear LadderMinLStar.
 *
 *  One is enough on every dark reference palette; pure black takes two, and a
 *  low-contrast near-black scheme (grey text on black) takes three. Four is the
 *  whole ladder and one more, as for the desk — and a scheme that cannot clear
 *  L* 6 inside four steps is a scheme whose text is nearly the colour of its
 *  window, where no amount of stepping buys a visible surface. */
constexpr int LadderMaxLift = 4;

/** Minimum CIE L* between the desk and the paper on it: the page edge.
 *
 *  Four times ToneMinDL, and argued rather than picked (JAN-217). The page edge
 *  is not two chrome surfaces sharing an edge — it is the boundary of the work,
 *  on the largest flat field in the window, usually read at a glance at the far
 *  edge of the viewport, and it is the only separation the document gets. */
constexpr double DeskMinDL = 8.0;

/** A pure-white window takes two steps to clear DeskMinDL; four is the whole
 *  ladder and one more. A scheme that cannot clear the floor inside four steps
 *  is a scheme whose text is nearly the colour of its paper. */
constexpr int DeskMaxSteps = 4;

/** How far a seam is drawn from a field it has to be seen against.
 *
 *  Three times DeskMinDL, and for the reason DeskMinDL is four times ToneMinDL
 *  rather than being picked: a *line* needs far more separation than an edge
 *  between two large fields. Two fields meeting give the eye a whole shared
 *  boundary to compare across; a 4px band gives it 4px, with the same colour on
 *  both sides of it.
 *
 *  This is the half of JAN-461 the token table cannot state, and it is spent
 *  twice, because a seam has two fields to be seen against:
 *
 *   * **off the chrome.** `seamColour` walks this far off the window, away from
 *     the paper. That is what makes the band a tone rather than a literal, and
 *     it is why a light scheme no longer gets black joinery.
 *   * **off the desk.** `deskColour`'s own rule is relative to the live scheme,
 *     and on Jan's — a #0d0d0d window — it landed on #000000 and was right to
 *     by JAN-217's reasoning: the desk is as far from the paper as the palette
 *     allows. But a black seam on a black desk is nothing at all, so the desk
 *     is lifted off the seam until the seam reads.
 *
 *  Only one of the two can be paid on any one scheme, and which one is decided
 *  by where the headroom is. A dark scheme has none below its chrome, so the
 *  band clamps to black and the desk gives way (Jan's lands on #3d3d3d). A
 *  light scheme has the room below its chrome, so the band moves and its desk —
 *  which is pinned near the paper by DeskMinDL — does not have to. */
constexpr double SeamMinDL = 24.0;

/** How far *below* the bar it is cut into a checked plate may sit (JAN-886).
 *
 *  `SeamMinDL`, and the argument is the seam's own: that is how far the window
 *  goes from its chrome to draw the darkest mark it draws at all. A plate
 *  darker than the window's own joinery has left the chrome's vocabulary — it is
 *  no longer a *lift* of the bar it sits in but a hole cut through it, and at a
 *  16px glyph a hole reads as a solid block whatever is knocked out of it. Jan's
 *  own light window had the plate **67 L\* below** the bar and the warm light
 *  fixture has it 45 below; a plate tinted to clear `DeskMinDL` off that bar
 *  lands at 10–12, so this sits with roughly a factor of two either side of it
 *  rather than being fitted to the fix.
 *
 *  Note the two figures are in the same direction and must not be confused: a
 *  plate has to be **at least** `DeskMinDL` off the bar to read as checked at
 *  all, and **at most** this far off it to read as a lift. The band between them
 *  is where a checked control lives.
 *
 *  One-sided, and that is the whole of it. The same scheme's dark mode puts its
 *  plate 59 L\* **above** its bar and reads correctly — JAN-883 measured it and
 *  Jan accepted it. A light chip in a dark field is lit; a dark block in a light
 *  field is a hole. There is no symmetric ceiling here because there is no
 *  symmetric fault, and inventing one would undo the half that works. */
constexpr double PlateMaxDrop = SeamMinDL;

/** How many tone-steps a tinted plate may take out from the ladder's base.
 *
 *  Twice the ladder, which is as far as a *tint* can go and still be one: at
 *  48% of the way to the accent what is on the control is the accent, and the
 *  plate is the block again. Both reference schemes clear `DeskMinDL` off the
 *  two surfaces a checked control actually sits on well inside it — the
 *  mirrored mocha light window at five steps, the warm light fixture at six. */
constexpr int PlateMaxSteps = 8;

/** The floor that holds on *every* scheme: how far apart the desk and the seam
 *  drawn across it end up, once SeamMinDL has been spent wherever the headroom
 *  was. Half of it, and it is a floor rather than a target — the number that
 *  says the band is still a band on a scheme that could not afford the full
 *  step. Asserted by `tst_theme`'s `theDeskIsMeasuredAgainstThePage` on both
 *  polarities, which is the check that would have caught the black-on-black
 *  window JAN-461 opened on. */
constexpr double SeamReadDL = 12.0;

/** The document surface the desk is derived against. A page is white because
 *  paper is — the one colour here that is deliberately not a palette role.
 *
 *  It is named because the desk cannot be worked out without it: the desk's
 *  whole job is to be told apart from the page it holds. */
inline QColor paper()
{
    return QColor(0xff, 0xff, 0xff);
}

/** The flat seam between two regions — `--border-hard` in the token table.
 *
 *  Joinery: the band is as far below the chrome as the palette will let it go,
 *  up to SeamMinDL, in the direction *away from the paper* — the same direction
 *  the desk takes, and for the same reason. It is the deepest thing in the
 *  window, so it reads as a cut through the chrome rather than as a line drawn
 *  on it.
 *
 *  That direction is what makes one rule serve both polarities. On a dark
 *  scheme away-from-paper is down off a near-black window, there is no headroom
 *  at all, and every step clamps: the band is `#000000`, which is the one Jan
 *  accepted. On a light scheme away-from-paper is *toward* the ink, there is
 *  most of the range to play with, and the band lands on a mid tone that
 *  carries the scheme's own hue — which is JAN-461's second pass, where black
 *  joinery on near-white chrome was "basically the old fashioned look".
 *
 *  @a paperColour overrides `paper()` for a document that is not a white page. */
QColor seamColour(const QPalette &pal, const QColor &paperColour = paper());

/** `RadiusPill` as Qt will actually draw it on a box @a px across.
 *
 *  The token is 999 because that is the CSS idiom — a browser clamps an
 *  over-large radius to half the box and gives you a pill. **Qt does not
 *  clamp: it drops the rounding entirely.** Measured on a 24px button, a radius
 *  of 12 rounds and 13 is already a square corner, so every `999px` pill
 *  written out longhand draws as a rectangle (JAN-216).
 *
 *  The generated site CSS that PAGEdesigner *publishes* keeps its `999px` and
 *  is right to: that is read by a browser, which does clamp. Flatten the
 *  window, never the work (spec R10). */
int pill(int px);

/** @a n tone-steps from @a base toward @a toward (the text colour).
 *
 *  On a dark theme that lightens; on a light one it darkens. A negative @a n
 *  steps away from the text instead — and that direction has no headroom of its
 *  own near either end of the range, which is the whole of JAN-208 and JAN-217.
 *  So a bare -1 step is **not** the desk: `deskColour` picks the direction off
 *  the document and the distance off DeskMinDL, and this is the ruler it
 *  measures with. */
QColor step(const QColor &base, int n, const QColor &toward);

/** The tone the ladder's rungs are counted off: @a pal's Window, floored at the
 *  dark end of the range (JAN-471, ported by JAN-511).
 *
 *  Every ladder surface in this look resolves its fill through `tone` or through
 *  `DesktopTheme::overridesFor`'s rungs, which both count their steps from here.
 *  So this is the one place the dark end of the range can be answered, and
 *  answering it here is what makes the fix a *ladder* fix: the base moves and
 *  the rungs move with it, keeping the 6% spacing they were designed with.
 *  Lifting one surface instead — a header taken from `tone(level - 1)` to
 *  `tone(level + 1)`, which is the shape JAN-471 started as — trebles that one
 *  gap and makes that surface the odd one out, on the light schemes as much as
 *  the dark.
 *
 *  A window already clear of LadderMinLStar is handed straight back, byte for
 *  byte, which is every light scheme exactly.
 *
 *  The desk is **not** counted off this, and that is not an oversight: it is
 *  derived from the document it holds rather than from the ladder
 *  (`deskColour`), and the seam is derived off the chrome the band is cut into
 *  (`seamColour`). Flooring the ladder widens the gap between the desk and the
 *  panel beside it and closes none, and it leaves both of those byte-for-byte
 *  where JAN-208, JAN-217 and JAN-461 settled them. */
QColor ladderBase(const QPalette &pal);

/** `step` off `ladderBase(pal)`, toward @a pal's WindowText — the ladder's own
 *  rungs, which are 0, 1 and 2.
 *
 *  Off the floored base and not off the raw window since JAN-511, so that a
 *  near-black scheme's chrome is a ladder rather than a black band. */
QColor tone(const QPalette &pal, int n);

/** The rung the menu bar wears in `tone`: 0 on a dark palette, `BarRungLight`
 *  on a light one.
 *
 *  JAN-982, PAGE-2. On a light palette the bar at rung 0 was the lightest
 *  thing in the window, three rungs off its own pulldowns (`--surface-raised`)
 *  and off the ruler's page extent (also `--surface-raised`): three greys where
 *  Jan asked for one, *"menu bar should be same colour as its pulldowns: same
 *  grey as the highlighted ruler"*. So on light it is that rung. On dark it
 *  stays the window's own field, which is what JAN-218 settled. Python's
 *  `FLAT_BAR_LEVEL` (JAN-743) is the twin. */
int barRung(const QPalette &pal);

/** CIE L* of a colour: 0 for black, 100 for white.
 *
 *  Every separation in this look is stated in L* rather than in sRGB, because
 *  sRGB is not linear in lightness and the ends of the range are where that
 *  stops being a detail: 13/255 off black is dL* 3.6 and the same 13/255 off
 *  white is dL* 0.5. A desk that is "one step darker" is therefore a desk you
 *  can see at one end of the range and cannot at the other — JAN-208 and
 *  JAN-217 in one sentence. */
double lstar(const QColor &col);

/** How far apart two colours are in CIE L*. See `lstar`. */
double dl(const QColor &a, const QColor &b);

/** The WCAG 2.1 contrast floor a label or an icon has to clear against the fill
 *  it is drawn on.
 *
 *  4.5 is the AA figure for text, and an icon in this window is held to it
 *  rather than to the 3.0 WCAG allows a graphical object: a Studio panel's
 *  buttons carry no text at all, so the icon *is* the label. */
constexpr double InkMinContrast = 4.5;

/** The same floor for the *detail* tone of a two-tone icon: WCAG 1.4.11's 3.0
 *  for a non-text indicator, which this one genuinely is — `docs/ICONS.md` §2
 *  rule 6 forbids two icons differing only by where the accent sits, so the
 *  detail tone never carries meaning on its own. The outline it sits in is held
 *  to `InkMinContrast`. */
constexpr double DetailMinContrast = 3.0;

/** The WCAG 2.1 contrast ratio between two colours — 1.0 against itself, 21.0
 *  for black against white.
 *
 *  This is the twin of `ratio()` in `tools/specgen/Tokens.cpp`, which recomputes
 *  the token table's own audit; the two have to agree, because §8 of
 *  `docs/DESIGN-TOKENS.md` is the static claim and this is the one the live
 *  desktop scheme is measured against.
 *
 *  **Not `dl`.** Every *separation* in this look is L\*, because a tone step is
 *  about two large flat fields meeting. Legibility is not that question: a
 *  glyph on a fill is a small mark on a large field, which is what the ratio's
 *  +0.05 flare term is for. `dl` and `contrast` disagree most exactly where
 *  this fault lives — a saturated mid accent and a near-black ink are dL\* 29
 *  apart, which reads as plenty of separation, and 2.6:1, which is a block. */
double contrast(const QColor &a, const QColor &b);

/** Whichever of @a first and @a second is read more easily on @a fill.
 *
 *  The *selected* fill is the one surface in this window that is not a rung of
 *  the ladder: `--surface-active` is the live scheme's own `Highlight`, which a
 *  wallpaper is free to hand back saturated and dark on a light scheme and pale
 *  on a dark one. So the ink on it cannot be the window's ink and cannot be
 *  picked by which side of the range the scheme is on either — JAN-775 is a
 *  light scheme (window L* 94) whose highlight is L* 40, below every one of its
 *  own four chrome rungs, where "light theme, therefore dark ink" put a
 *  near-black icon on a near-black band and Jan read the result as a block
 *  rather than as an icon.
 *
 *  Ties go to @a first, which is the window's own ink: a scheme where both
 *  candidates read equally is a scheme that has said nothing, and the rest of
 *  the window already agrees with its ink. */
QColor inkOn(const QColor &fill, const QColor &first, const QColor &second);

/** The desk a document floats on.
 *
 *  The document is the constraint, not the window:
 *
 *   * **Direction.** Away from the paper. On a dark scheme paper and text are
 *     both above the window, so away from the paper is away from the text and
 *     this is byte-for-byte what JAN-208 settled — mocha still gets `#000000`,
 *     the scheme's own `background`. On a light scheme the paper is above the
 *     window and the text below it, so away from the paper is *toward* the
 *     text: a light scheme gets a desk darker than its panel. One rule, both
 *     polarities, and the rule is about the page rather than the palette.
 *   * **Distance.** As many tone-steps as it takes to clear DeskMinDL off the
 *     paper, and never fewer than one — the desk is still a rung off the window
 *     it sits in, ToneMinDL at least.
 *   * **No room either way.** If away from the paper leaves no visible step off
 *     the window at all — a window of pure `#000000` — the other direction is
 *     taken instead. A desk slightly lighter than a pure-black panel is not the
 *     relationship the screenshot has, but it is an edge, and the alternative
 *     is the one unbroken field JAN-208 was about.
 *   * **And then lifted off the seam** (JAN-461). Whatever the three rules
 *     above settle on, a desk within SeamMinDL of `seamColour` is walked toward
 *     the paper until it clears — not in rungs and not capped at DeskMaxSteps,
 *     because this is a floor the desk has to reach rather than a distance it
 *     is allowed to travel. **Except at the page edge**: the lift stops before
 *     it costs DeskMinDL, because a desk that cannot be told from the page it
 *     holds is a worse window than one whose joinery is a little quiet. On a
 *     light scheme that cap is what bites, and it costs nothing — the band has
 *     already moved down off the chrome to meet it (SeamMinDL), which is the
 *     half of the step a light scheme can afford.
 *
 *  @a paperColour overrides `paper()` for a document that is not a white page. */
QColor deskColour(const QPalette &pal, const QColor &paperColour = paper());

} // namespace Flat
