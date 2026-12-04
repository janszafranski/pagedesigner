#pragma once

#include <QString>
#include <QStringList>

// `.jai` — a **just a… GRAPHICartist** drawing, placed as a picture.
//
// Parity section G's last line asks for DrawPlus X8's trick: place a drawing
// application's *project file* in a publication, embedded or linked, and have
// it update when the drawing changes rather than being imported again. Our
// equivalent of a `.dpp` is GRAPHICartist's `.jai`, and a `.jai` is a ZIP
// holding that application's own document model — its node types, its colour
// model, its effect stack (`~/src/graphicartist/docs/FORMATS.md` §4).
//
// **So this is a helper process, not a second renderer.** It is the decision
// docs/FORMATS.md §4.1 makes for `.ppp` and the one docs/STACK.md makes for
// Hunspell, for the same reason: one parser, one renderer. Drawing a `.jai`
// here would mean a copy of GRAPHICartist's renderer in this codebase, to be
// kept correct against a format that application goes on changing. Calling
// GRAPHICartist leaves one copy of it, in the project that owns it.
//
//     graphicartist --export page.svg drawing.jai
//
// That command is GRAPHICartist's `--export` (its FORMATS §23.8), which exists
// for this caller: it renders the *document* with no window, it is headless,
// and it names the file in every message it fails with.
//
// **SVG rather than PNG**, because a vector design placed in a page layout
// should stay vector where it can. What comes back is rendered at the size the
// frame is drawn at, exactly as a placed `.svg` is, so zooming in on a placed
// drawing sharpens it instead of magnifying pixels.
//
// Everything after the render was already written and is not written again. A
// `.jai` is a linked file like any other, so `doc/Pictures.cpp` places,
// embeds, relinks and updates it against the file's size and modification
// time, and `Pic::Store` caches the decoded result against both — which is
// what "updating without re-import" is.
namespace Pic {
namespace JaiRender {

/** True for the one suffix, whatever its case. */
bool isJai(const QString &path);

/** Where the `graphicartist` command is, or empty when it is not installed.
 *
 *  `$PAGEDESIGNER_GRAPHICARTIST` overrides it, which is how the tests point at
 *  a build of GRAPHICartist that is not the installed one — the same door
 *  `$PAGEDESIGNER_PPP_HELPER` opens for `.ppp`.
 *
 *  Deliberately only `graphicartist` and never `draw`: `draw` is the *Python*
 *  GRAPHICartist this collection is replacing (App::Collection's sibling
 *  table lists both), and it has no `--export`. */
QString helperPath();

/** True when the command can be found, so the Place Picture dialog can leave
 *  `.jai` out and say why instead of failing after someone has chosen one. */
bool available(QString *whyNot = nullptr);

/** A GRAPHICartist document pixel, in points.
 *
 *  Its documents are 96 dpi — "96 is the document's own resolution, so 1
 *  document pixel is 1 image pixel", its FORMATS §23.3 — and a point is a
 *  seventy-second of an inch. So an A4 page of 793.7 document pixels is 595.3
 *  points wide, which is A4.
 *
 *  What this multiplies is the exported SVG's **`viewBox`**, which is in
 *  document pixels. Its `width` and `height` attributes are not usable for
 *  this: they are in millimetres, and `QSvgRenderer::defaultSize()` resolves
 *  millimetres at 90 dpi, so a drawing measured that way is placed a quarter
 *  too big. */
constexpr double kPointsPerDocumentPixel = 72.0 / 96.0;

struct Render
{
    bool ok = false;
    /** Empty on success, and names the file when it is not: the caller chose
     *  this file rather than being sat in front of it, so "No such file or
     *  directory" on its own would be no help to anybody. */
    QString error;
    /** What the export could not carry — an effect SVG cannot express, say.
     *  A placed drawing that has quietly lost its soft shadow is worse than
     *  one that says it did. */
    QStringList warnings;
};

/** Render @a jai to an SVG at @a svgPath by running GRAPHICartist. */
Render toSvg(const QString &jai, const QString &svgPath);

} // namespace JaiRender
} // namespace Pic
