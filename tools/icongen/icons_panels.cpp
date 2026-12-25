// Studio tab strip: one icon per panel (§11.1, §11.4). 23 of them.
//
// A tab icon has to read at 16px beside its label and also alone, because the
// strip drops to icon-only below 240px (§11.2). Each one depicts the panel's
// content, not an abstract idea of it.
#include "Icons.h"

namespace icons {
namespace {
using E = std::vector<std::string>;
void I(Table& t, const char* name, const char* label, const char* hint, E els)
{
    t.push_back({name, "panel", label, hint, std::move(els)});
}
} // namespace

void addPanels(Table& t)
{
    I(t, "panel-pages", "Pages", "Page thumbnails: add, remove, reorder, assign a master.",
      {r("b", 4.5, 1.6, 7, 5.5, 0.5), r("af", 4.5, 8.9, 7, 5.5, 0.5),
       c("bf", 2.2, 4.4, 0.9), c("bf", 2.2, 11.6, 0.9)});

    I(t, "panel-layers", "Layers", "This page's layers: order, lock, hide.",
      {p("b", "M8 1.6 14.4 5 8 8.4 1.6 5z"), p("a", "M1.6 8 8 11.4 14.4 8"),
       p("a", "M1.6 11 8 14.4 14.4 11")});

    I(t, "panel-preflight", "Preflight", "The problems that would spoil the output.",
      {p("b", "M8 1.9 14.6 13.6H1.4z"), l("a", 8, 6, 8, 9.6), c("af", 8, 11.8, 0.9)});

    // A page with a layout already on it — a picture block and two lines of
    // text — which is what a template is (JAN-1018).
    I(t, "panel-templates", "Templates", "Every template, to start a new publication from.",
      {r("b", 3, 1.6, 10, 12.8, 0.5), r("af", 4.8, 3.4, 6.4, 4), l("b", 4.8, 9.6, 11.2, 9.6),
       l("a", 4.8, 12, 9, 12)});

    I(t, "panel-character", "Character", "Font, size, tracking, kerning, baseline shift.",
      {p("b", "M2.4 13.4 6.9 2.6l4.5 10.8"), l("b", 3.9, 10.4, 9.9, 10.4),
       r("af", 12.5, 2.6, 2, 10.8)});

    I(t, "panel-paragraph", "Paragraph", "Alignment, indents, spacing, keeps, hyphenation.",
      {p("b", "M7.5 2.5h5v11M9.5 2.5v11"),
       p("b", "M7.5 2.5a2.6 2.6 0 0 0 0 5.2"), lines("a", 1.6, 4, {4, 4}, 2.6)});

    I(t, "panel-text-styles", "Text Styles", "Paragraph and character styles.",
      {p("b", "M2.4 11.5 5.4 3.5l3 8"), l("b", 3.4, 9, 7.4, 9),
       r("af", 9.5, 4, 5, 1.8), r("af", 9.5, 7.5, 5, 1.8), r("af", 9.5, 11, 5, 1.8)});

    I(t, "panel-fonts", "Fonts", "Installed, recent and favourite faces, previewed in situ.",
      {p("b", "M3.4 12.5 6.4 3.5l3 9"), l("b", 4.4, 10, 8.4, 10),
       star("af", 12, 5, 2.8, 1.2, 5)});

    I(t, "panel-transform", "Transform", "Numeric position, size, rotation and shear.",
      {r("b", 4.5, 4.5, 9, 9, 0.5), p("a", "M1.6 4.5h2M1.6 1.6v2M1.6 1.6 4.4 4.4"),
       r("af", 1.6, 1.6, 2.4, 2.4)});

    I(t, "panel-align", "Align", "Align and distribute, to each other or to the page.",
      {l("a", 2.5, 1.6, 2.5, 14.4), l("a", 1.6, 2.5, 14.4, 2.5),
       r("bf", 4.5, 4.5, 6, 3.5), r("bf", 4.5, 9.5, 9, 3.5)});

    I(t, "panel-colour", "Colour", "Mix a colour in RGB, CMYK, HSL or greyscale.",
      {c("b", 6.2, 6.2, 4.6), c("af", 9.8, 9.8, 4.6)});

    I(t, "panel-swatches", "Swatches", "Palettes, the publication palette, gradients and fills.",
      {r("b", 1.6, 1.6, 5.5, 5.5), r("af", 8.9, 1.6, 5.5, 5.5),
       r("af", 1.6, 8.9, 5.5, 5.5), r("b", 8.9, 8.9, 5.5, 5.5)});

    I(t, "panel-line", "Line", "Width, dash, cap, join, alignment and line ends.",
      {l("b", 1.6, 4, 14.4, 4), l("b", 1.6, 7.4, 14.4, 7.4, DASH),
       l("a", 1.6, 11.4, 14.4, 11.4, STROKE(2.4))});

    I(t, "panel-transparency", "Transparency", "Solid, gradient and bitmap transparency.",
      {r("b", 1.6, 6, 12.8, 4, 2), p("af", "M3.6 6h5.4v4H3.6a2 2 0 0 1 0-4z"),
       c("bf", 9, 8, 2.6)});

    I(t, "panel-styles", "Styles", "Object styles: effects, glows, shadows and materials.",
      {r("b", 2.5, 2.5, 8, 8, 0.5), star("af", 11.6, 11.6, 2.8, 1.2, 5)});

    I(t, "panel-schemes", "Schemes", "Colour schemes: apply, customise, create.",
      {r("bf", 1.6, 5, 2.4, 6), r("bf", 4.8, 5, 2.4, 6), r("af", 8, 5, 2.4, 6),
       r("af", 11.2, 5, 2.4, 6)});

    I(t, "panel-chart-data", "Chart Data", "The numbers behind the chart.",
      {frame("b"), l("b", 2.5, 6.2, 13.5, 6.2), l("b", 2.5, 9.8, 13.5, 9.8),
       l("b", 6.2, 2.5, 6.2, 13.5), l("b", 9.8, 2.5, 9.8, 13.5),
       r("af", 2.5, 2.5, 3.7, 3.7)});

    I(t, "panel-charts", "Charts", "Chart, axes and series settings.",
      {c("b", 8, 8, 5.5), p("af", "M8 2.5A5.5 5.5 0 0 1 13.5 8H8z"),
       l("b", 8, 2.5, 8, 8)});

    I(t, "panel-images", "Images", "Every picture in the publication, linked or embedded.",
      {r("b", 1.6, 3.5, 9.5, 8, 0.5), p("bf", "M2.6 10.5 5 7.4l1.8 2.2 1.3-1.5 1.6 2.4z"),
       r("af", 11.1, 6, 3.3, 7, 0.5)});

    I(t, "panel-story", "Story", "The whole story as flowing text, whatever frames show it.",
      {r("b", 2.5, 1.6, 11, 12.8, 0.5), l("b", 4.6, 4.6, 11.4, 4.6),
       l("b", 4.6, 7, 11.4, 7), l("b", 4.6, 9.4, 11.4, 9.4),
       l("a", 4.6, 11.8, 8.6, 11.8, STROKE(1.6))});

    I(t, "panel-assets", "Assets", "Pictures, graphics, backgrounds, frames and styles by pack.",
      {r("b", 1.6, 4.5, 12.8, 9.5, 0.5), p("b", "M1.6 4.5V2.5h5l1.2 2"),
       r("af", 3.5, 7, 3.5, 3.5), r("af", 8.5, 7, 3.5, 3.5)});

    I(t, "panel-gallery", "Gallery", "Ready-made logos, flashes and picture frames.",
      {r("b", 2.5, 2.5, 11, 8, 0.5), star("af", 8, 6.5, 2.8, 1.2, 5),
       l("b", 4.5, 13, 11.5, 13)});

    I(t, "panel-how-to", "How To", "Task-oriented help for whatever you are doing.",
      {p("b", "M5.6 9.8a3.3 3.3 0 1 1 4.8 0l-.7 1.5H6.3z"),
       r("bf", 6.3, 12, 3.4, 1.8, 0.5),
       p("a", "M8 1.8v1.6M3.9 3.9 5 5M12.1 3.9 11 5")});
}

} // namespace icons
