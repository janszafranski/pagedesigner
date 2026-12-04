#pragma once

#include <QProxyStyle>

// The application's widget style.
//
// app/app.qss owns every surface, border, radius and colour in the window, and
// it is substituted from the same tokens the rest of the application draws
// from. What a stylesheet cannot own is the *glyphs*: a tick, a radio dot, a
// combo box's chevron, a spin box's arrows and a tree's branch marker are
// drawn by the style, and a stylesheet can only replace them with a bitmap at
// one fixed size.
//
// Left to the platform style those glyphs are the one part of the window still
// painted the way 2009 painted it — a 3D-bevelled tick box and a filled
// triangle sitting next to a flat rounded field. This draws them instead, from
// `spec/tokens.json`, antialiased, in whichever theme is current.
//
// Install it with install() rather than QApplication::setStyle: the proxy has
// to sit under the stylesheet, so the order the two are applied in is not a
// detail the caller should have to remember.
class ModernStyle : public QProxyStyle
{
    Q_OBJECT

public:
    ModernStyle();

    /** The style onto the running QApplication, before its stylesheet. Safe to
     *  call more than once — the GUI tests call it in their own init. */
    static void install();

    /** The instance install() handed to QApplication, which owns it. Null
     *  before install().
     *
     *  The tests ask, because QApplication::style() cannot answer: once a
     *  stylesheet is set Qt wraps the style in a QStyleSheetStyle of its own,
     *  and there is no public way back down to this one. */
    static const ModernStyle *installed();

    void drawPrimitive(PrimitiveElement element, const QStyleOption *opt, QPainter *p,
                       const QWidget *w) const override;
    int pixelMetric(PixelMetric metric, const QStyleOption *opt,
                    const QWidget *w) const override;
};
