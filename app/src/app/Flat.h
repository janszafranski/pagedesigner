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
// flat black seam** — `--border-hard`, drawn at `--seam` between two chrome
// bars and at `--region-seam` round the Studio groups and the canvas. UI-SPEC
// §12.6 is where it is argued and `app/app.qss` is where it is drawn.
//
// It used to be a 1px `--border-subtle` hairline, which kept the exception
// inside the ladder — the edge tokens stayed within a tone step of their
// surface, and that was the point. JAN-461 is Jan rejecting it for the fourth
// time, with the screenshot marked up: *flat black borders and not outlines*. A
// tone step is two or three L*, and 1px of it across a whole dock panel
// against a near-black desk is not an edge. So the seam is now black in
// both themes and a step off nothing at all.
//
// What bounds it is that a seam is **structural**. It separates two regions of
// the window and nothing smaller: the bars, the Studio groups, the canvas
// surround, and the things that float over them. No control has gained a
// border — `--border`, `--border-subtle` and `--border-strong` are untouched
// and still inside the ladder `tst_theme.cpp`'s `chromeHasNoGradient`
// measures — and nothing has gained a gradient, a shadow or a bevel.
//
// It only works because of the other half of JAN-461: `SeamMinDL` below keeps
// the desk a dark grey, so the black reads as joinery rather than as more of
// the same hole. GRAPHICartist took the hairline version of this exception
// first (JAN-270) and will want the seam too, so the two applications do not
// disagree about what a panel looks like.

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

/** Minimum CIE L* between the desk and the black seam drawn across it.
 *
 *  Three times DeskMinDL, and for the reason DeskMinDL is four times ToneMinDL
 *  rather than being picked: a *line* needs far more separation than an edge
 *  between two large fields. Two fields meeting give the eye a whole shared
 *  boundary to compare across; a 4px band gives it 4px, with the same colour on
 *  both sides of it.
 *
 *  This is the half of JAN-461 the token table cannot state. `deskColour`'s own
 *  rule is relative to the live scheme, and on Jan's — a #0d0d0d window — it
 *  landed on #000000 and was right to by JAN-217's reasoning: the desk is as
 *  far from the paper as the palette allows. But a black seam on a black desk
 *  is nothing at all, and the chrome round the desk was black too, so the
 *  window had no visible joinery anywhere. The desk is the largest flat field
 *  in the window and the one everything else is read against, so it is the one
 *  that gives way: it is lifted off the seam until the seam reads. */
constexpr double SeamMinDL = 24.0;

/** The document surface the desk is derived against. A page is white because
 *  paper is — the one colour here that is deliberately not a palette role.
 *
 *  It is named because the desk cannot be worked out without it: the desk's
 *  whole job is to be told apart from the page it holds. */
inline QColor paper()
{
    return QColor(0xff, 0xff, 0xff);
}

/** The flat black seam between two regions — `--border-hard` in the token
 *  table, named here because `deskColour` has to measure against it.
 *
 *  Black in both themes and not a tone step off anything, which is the one
 *  colour in the look that is deliberately absolute: a seam is joinery, and
 *  joinery that followed the palette would disappear into it. */
inline QColor seam()
{
    return QColor(0x00, 0x00, 0x00);
}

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
 *     above settle on, a desk within SeamMinDL of `seam()` is walked toward the
 *     paper until it clears — not in rungs and not capped at DeskMaxSteps,
 *     because this is a floor the desk has to reach rather than a distance it
 *     is allowed to travel. On a light scheme nothing is ever lifted: a desk
 *     the far side of dL* 24 from black is every desk a light palette makes.
 *
 *  @a paperColour overrides `paper()` for a document that is not a white page. */
QColor deskColour(const QPalette &pal, const QColor &paperColour = paper());

} // namespace Flat
