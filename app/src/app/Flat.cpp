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

/** @a desk, walked toward @a paperColour until a black seam drawn on it is
 *  visible. JAN-461; `Flat::SeamMinDL` carries the argument.
 *
 *  Toward the paper rather than toward the text, which is the same direction on
 *  a dark scheme and the *opposite* one on a light scheme — and the paper is
 *  the right of the two, because what the desk is being moved away from is
 *  black. A step toward white always raises L*, so this terminates for every
 *  palette; the bound is the mix reaching white, not a step budget. */
QColor liftOffSeam(const QColor &desk, const QColor &paperColour)
{
    QColor lifted = desk;
    for (int n = 1; dl(lifted, seam()) < SeamMinDL && n <= 64; ++n)
        lifted = step(desk, n, paperColour);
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

QColor tone(const QPalette &pal, int n)
{
    return step(pal.color(QPalette::Window), n, pal.color(QPalette::WindowText));
}

double lstar(const QColor &col)
{
    const double y = 0.2126 * linearise(col.red()) + 0.7152 * linearise(col.green())
                   + 0.0722 * linearise(col.blue());
    return y > 0.008856 ? 116.0 * std::cbrt(y) - 16.0 : 903.3 * y;
}

double dl(const QColor &a, const QColor &b)
{
    return std::fabs(lstar(a) - lstar(b));
}

QColor deskColour(const QPalette &pal, const QColor &paperColour)
{
    const QColor window = pal.color(QPalette::Window);
    const QColor text = pal.color(QPalette::WindowText);

    // Which way is away from the page? A step toward the text goes the wrong
    // way exactly when the text and the page are the same side of the window.
    const bool sameSide =
        (lstar(text) - lstar(window)) * (lstar(paperColour) - lstar(window)) > 0;
    const int away = sameSide ? -1 : 1;

    for (const int sign : {away, -away}) {
        for (int n = 1; n <= DeskMaxSteps; ++n) {
            const QColor desk = step(window, sign * n, text);
            if (dl(desk, window) >= ToneMinDL && dl(desk, paperColour) >= DeskMinDL)
                return liftOffSeam(desk, paperColour);
        }
    }

    // Neither way clears both floors, so there is no desk to be had off this
    // palette. Hand back the one step away from the paper — the best of a bad
    // scheme — and let the flat guard's ladder name the palette.
    return liftOffSeam(step(window, away, text), paperColour);
}

} // namespace Flat
