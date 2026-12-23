#include "Flat.h"

#include <cmath>

namespace Flat {

namespace {

/** One channel of `step`'s mix, clamped to the byte range the way the Python
 *  kit's `mix` is — the clamp is load-bearing rather than defensive, because it
 *  is what "there is no headroom this way" looks like from inside. */
int mix(int from, int to, double t)
{
    return qBound(0, int(qRound(from + t * (to - from))), 255);
}

/** sRGB companding, undone. */
double linearise(int channel)
{
    const double v = channel / 255.0;
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

/** CIE relative luminance Y, which is both halves of this file's arithmetic:
 *  `lstar` is its perceptual curve and `contrast` is its ratio. */
double luminance(const QColor &col)
{
    return 0.2126 * linearise(col.red()) + 0.7152 * linearise(col.green())
         + 0.0722 * linearise(col.blue());
}

/** Which way is away from @a paperColour, as a sign for `step`'s @a n.
 *
 *  A step toward the text goes the wrong way exactly when the text and the page
 *  are the same side of the window — which is a dark scheme, where both are
 *  above it. Shared by the desk and the seam because they travel together: the
 *  seam is the far end of the road the desk is walking down. */
int awayFromPaper(const QColor &window, const QColor &text, const QColor &paperColour)
{
    const bool sameSide =
        (lstar(text) - lstar(window)) * (lstar(paperColour) - lstar(window)) > 0;
    return sameSide ? -1 : 1;
}

/** The desk before the seam has had its say — the three rules in `deskColour`'s
 *  documentation, without the lift. Separated out because `seamColour` is
 *  derived against the chrome and `deskColour` against the seam, and a lift
 *  that fed back into the band it was measured from would have no fixed point. */
QColor deskUnlifted(const QPalette &pal, const QColor &paperColour)
{
    const QColor window = pal.color(QPalette::Window);
    const QColor text = pal.color(QPalette::WindowText);
    const int away = awayFromPaper(window, text, paperColour);

    for (const int sign : {away, -away}) {
        for (int n = 1; n <= DeskMaxSteps; ++n) {
            const QColor desk = step(window, sign * n, text);
            if (dl(desk, window) >= ToneMinDL && dl(desk, paperColour) >= DeskMinDL)
                return desk;
        }
    }

    // Neither way clears both floors, so there is no desk to be had off this
    // palette. Hand back the one step away from the paper — the best of a bad
    // scheme — and let the flat guard's ladder name the palette.
    return step(window, away, text);
}

/** @a desk, walked toward @a paperColour until the @a seam drawn on it is
 *  visible. JAN-461; `Flat::SeamMinDL` carries the argument.
 *
 *  Toward the paper rather than toward the text, which is the same direction on
 *  a dark scheme and the *opposite* one on a light scheme — and the paper is
 *  the right of the two, because what the desk is being moved away from is the
 *  deepest colour the scheme has. A step toward white always raises L*, so this
 *  terminates for every palette; the bound is the mix reaching white, not a
 *  step budget.
 *
 *  The page edge is what stops it rather than a budget, too. A desk walked
 *  toward the paper is a desk walked toward *being* the paper, and JAN-217 is
 *  what that costs; the last step that still clears DeskMinDL is kept, which on
 *  a light scheme is usually no step at all. */
QColor liftOffSeam(const QColor &desk, const QColor &paperColour, const QColor &seam)
{
    QColor lifted = desk;
    for (int n = 1; dl(lifted, seam) < SeamMinDL && n <= 64; ++n) {
        const QColor next = step(desk, n, paperColour);
        if (dl(next, paperColour) < DeskMinDL)
            break;
        lifted = next;
    }
    return lifted;
}

} // namespace

int pill(int px)
{
    return qMin(RadiusPill, qMax(0, px / 2));
}

QColor step(const QColor &base, int n, const QColor &toward)
{
    if (n == 0)
        return base;
    const double t = n * ToneStep;
    return QColor(mix(base.red(), toward.red(), t), mix(base.green(), toward.green(), t),
                  mix(base.blue(), toward.blue(), t), base.alpha());
}

QColor ladderBase(const QPalette &pal)
{
    const QColor window = pal.color(QPalette::Window);
    if (lstar(window) >= LadderMinLStar)
        return window;                      // which is every light scheme, exactly
    const QColor text = pal.color(QPalette::WindowText);
    QColor lifted = window;
    for (int n = 1; n <= LadderMaxLift; ++n) {
        lifted = step(window, n, text);
        if (lstar(lifted) >= LadderMinLStar)
            break;
    }
    // Either it cleared the floor, or four steps is as far as the ladder goes
    // and this is the best of a scheme whose text is nearly its window; the flat
    // guard names the palette in that case rather than this guessing further.
    return lifted;
}

QColor tone(const QPalette &pal, int n)
{
    return step(ladderBase(pal), n, pal.color(QPalette::WindowText));
}

int barRung(const QPalette &pal)
{
    return lstar(ladderBase(pal)) > lstar(pal.color(QPalette::WindowText)) ? BarRungLight : 0;
}

double lstar(const QColor &col)
{
    const double y = luminance(col);
    return y > 0.008856 ? 116.0 * std::cbrt(y) - 16.0 : 903.3 * y;
}

double dl(const QColor &a, const QColor &b)
{
    return std::fabs(lstar(a) - lstar(b));
}

double contrast(const QColor &a, const QColor &b)
{
    const double la = luminance(a);
    const double lb = luminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}

QColor inkOn(const QColor &fill, const QColor &first, const QColor &second)
{
    return contrast(fill, second) > contrast(fill, first) ? second : first;
}

QColor seamColour(const QPalette &pal, const QColor &paperColour)
{
    const QColor window = pal.color(QPalette::Window);
    const QColor text = pal.color(QPalette::WindowText);
    const int away = awayFromPaper(window, text, paperColour);

    // Off the chrome rather than off the desk, because the chrome is what the
    // band is cut into: every seam in `app.qss` is drawn on the edge of a bar,
    // a Studio group or a float, and only the ones round the canvas touch the
    // desk at all. Not in rungs and not capped at DeskMaxSteps — the ladder is
    // for telling two surfaces apart, and this is the one thing in the look
    // that is deliberately off the end of it.
    QColor band = step(window, away, text);
    for (int n = 1; n <= 64; ++n) {
        band = step(window, away * n, text);
        if (dl(band, window) >= SeamMinDL)
            break;
    }
    return band;
}

QColor deskColour(const QPalette &pal, const QColor &paperColour)
{
    return liftOffSeam(deskUnlifted(pal, paperColour), paperColour,
                       seamColour(pal, paperColour));
}

} // namespace Flat
