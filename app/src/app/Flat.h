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
// at `--region-seam` round the Studio groups and the canvas. UI-SPEC §12.6 is
// where it is argued and `app/app.qss` is where it is drawn.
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

/** Three radii and no others. Flush for anything full-bleed — panels, docks,
 *  list rows, bars; card for what sits on top of something — cards, fields,
 *  menus, buttons; pill for pills and avatars. */
constexpr int RadiusFlush = 0;
constexpr int RadiusCard = 6;
constexpr int RadiusPill = 999;

/** One tone-step, as a fraction of the way from a surface to its text colour.
 *  6% is what the screenshot measured between its panel body and its header. */
constexpr double ToneStep = 0.06;

/** Minimum CIE L* between two chrome surfaces that meet along an edge — about
 *  where a step across a large flat field stops being visible. */
constexpr double ToneMinDL = 2.0;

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

/** `step` off @a pal's Window, toward its WindowText — the ladder's own rungs,
 *  which are 0, 1 and 2. */
QColor tone(const QPalette &pal, int n);

/** The menu row's own fill: one tone-step **lighter** than the window, in the
 *  plain sense of lighter, on both polarities (JAN-450, 11 December).
 *
 *  Jan asked for "the menu row background being the lighter shade" while
 *  looking at a light window, and "lighter" there is away from the ink — the
 *  opposite direction to the one the ladder's rungs take on a light scheme. So
 *  this is not a rung: it picks its direction off the measured lightness
 *  rather than off the ink, which makes it the same instruction in both
 *  schemes instead of two opposite ones.
 *
 *  It walks until the step clears ToneMinDL, because away-from-the-ink is the
 *  direction with no headroom (`step`'s own warning) and on a near-white
 *  window the first step clamps. If no step inside DeskMaxSteps can be seen —
 *  a window that is already #ffffff — the window itself comes back, because a
 *  menu row that cannot be lighter should be the same shade rather than a
 *  darker one Jan did not ask for. */
QColor menuBarSurface(const QPalette &pal);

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
