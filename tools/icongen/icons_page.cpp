// Pages bar (§9.1, §9.35), Guide bar (§9.8), the view runs (§9.6, §9.7) and
// the Lasso and Rotate bars (§9.4, §9.5).
#include "Icons.h"

namespace icons {
namespace {
using E = std::vector<std::string>;
void I(Table& t, const char* name, const char* cat, const char* label, const char* hint, E els)
{
    t.push_back({name, cat, label, hint, std::move(els)});
}
std::string smallPage(const std::string& cls, double x, double y)
{
    return r(cls, x, y, 5, 7, 0.5);
}
} // namespace

void addPage(Table& t)
{
    // ------------------------------------------------------------- page- ---
    I(t, "page-master-pages", "page", "Master Pages",
      "The pages whose contents repeat behind other pages.",
      {smallPage("b", 1.6, 1.6), smallPage("b", 5.5, 4.2), smallPage("af", 9.4, 6.8)});

    I(t, "page-edit-master", "page", "Edit Master Page",
      "Edit the master this page is built on.",
      {smallPage("b", 2.5, 2.5), p("af", "M8.4 14.4 9 11.9l5-5 1.5 1.5-5 5z")});

    I(t, "page-new-master", "page", "New Master Page", "Add a master page.",
      {smallPage("b", 2.5, 4.5), plus("a", 11, 8, 2.2)});

    I(t, "page-duplicate-master", "page", "Duplicate Master Page",
      "Copy this master page.",
      {smallPage("b", 1.6, 4.5), smallPage("af", 9.4, 4.5),
       p("a", "M7.4 8h1.2M8.6 8 7.6 7M8.6 8 7.6 9")});

    I(t, "page-delete-master", "page", "Delete Master Page", "Remove this master page.",
      {smallPage("b", 2.5, 4.5), p("a", "M9.4 6.4 14.4 11.4M14.4 6.4 9.4 11.4")});

    I(t, "page-assign-to-pages", "page", "Assign Master to Pages",
      "Give several pages this master in one operation.",
      {smallPage("b", 1.6, 4.5), smallPage("b", 10.4, 4.5),
       p("af", "M7 7.4h2V6l2.4 2-2.4 2V8.6H7z")});

    I(t, "page-swap-out-master", "page", "Swap Out Master",
      "Replace this master across several pages at once.",
      {smallPage("b", 1.6, 2.5), smallPage("af", 9.4, 6.5),
       p("a", "M6.9 5.4h3.6M10.5 5.4 9.4 4.3M10.5 5.4 9.4 6.5")});

    I(t, "page-add-additional-master", "page", "Add Additional Master",
      "Add this master to pages without removing theirs.",
      {smallPage("b", 1.6, 4.5), smallPage("b", 6.3, 4.5), plus("a", 13, 8, 2)});

    I(t, "page-dual-master", "page", "Dual Master",
      "Left and right components for facing pages.",
      {smallPage("b", 1.9, 4.5), smallPage("af", 9.1, 4.5), l("b", 8, 2.5, 8, 13.5, DASH)});

    I(t, "page-return-to-page", "page", "Return to Page",
      "Stop editing the master and go back to the page.",
      {smallPage("b", 8.5, 4.5), p("af", "M1.6 8 5.4 4.9v6.2z"), l("b", 5.4, 8, 8.5, 8)});

    I(t, "page-publication-orientation", "page", "Publication Orientation",
      "Turn every page in the publication portrait or landscape.",
      {r("b", 2.5, 1.9, 5, 7, 0.5), r("af", 8.5, 8.1, 5.5, 4.5, 0.5),
       p("a", "M7.9 11.4h-1.4M7.9 11.4 6.9 10.4M7.9 11.4 6.9 12.4")});

    I(t, "page-page-orientation", "page", "Page Orientation",
      "Turn this page portrait or landscape.",
      {r("b", 5.5, 1.9, 5, 7, 0.5), r("af", 3.5, 10.1, 9, 4, 0.5)});

    I(t, "page-layout-guides", "page", "Layout Guides",
      "Margin, row, column and bleed guides for the page.",
      {page("b"), l("a", 5.5, 1.5, 5.5, 14.5), l("a", 10.5, 1.5, 10.5, 14.5),
       l("a", 3.5, 4.5, 12.5, 4.5), l("a", 3.5, 11.5, 12.5, 11.5)});

    I(t, "page-dot-grid", "page", "Dot Grid", "Show a grid of dots to work against.",
      {c("bf", 3.5, 3.5, 1), c("bf", 8, 3.5, 1), c("bf", 12.5, 3.5, 1),
       c("bf", 3.5, 8, 1), c("af", 8, 8, 1.2), c("bf", 12.5, 8, 1),
       c("bf", 3.5, 12.5, 1), c("bf", 8, 12.5, 1), c("bf", 12.5, 12.5, 1)});

    I(t, "page-baseline-grid", "page", "Baseline Grid",
      "Rule the page so body text sits on a shared grid.",
      {l("b", 1.6, 3.5, 14.4, 3.5), l("b", 1.6, 6.5, 14.4, 6.5),
       l("b", 1.6, 9.5, 14.4, 9.5), l("b", 1.6, 12.5, 14.4, 12.5),
       lines("a", 4, 5.5, {6, 6}, 3)});

    I(t, "page-snapping", "page", "Snapping",
      "Pull objects onto the grid, the guides, the margins and each other.",
      {l("b", 8, 1.6, 8, 14.4, DASH), r("af", 8, 5, 5.5, 6, 0.5),
       p("a", "M5.6 8h1.8M7.4 8 6.4 7M7.4 8 6.4 9")});

    I(t, "page-set-user-details", "page", "Set User Details",
      "The name, address and variables the publication fills in for you.",
      {c("b", 8, 5.4, 2.6), p("b", "M3.4 13.6a4.6 4.6 0 0 1 9.2 0"),
       r("af", 10.5, 10.5, 4, 4, 0.5)});

    // ------------------------------------------------------------ guide- ---
    I(t, "guide-horizontal", "guide", "Horizontal Guide", "A guide across the page.",
      {frame("b"), l("a", 1.6, 8, 14.4, 8)});

    I(t, "guide-vertical", "guide", "Vertical Guide", "A guide down the page.",
      {frame("b"), l("a", 8, 1.6, 8, 14.4)});

    I(t, "guide-new-horizontal-guide", "guide", "New Horizontal Guide",
      "Add a guide across the page.",
      {frame("b"), l("a", 1.6, 9.5, 14.4, 9.5), plus("a", 8, 5.5, 2)});

    I(t, "guide-new-vertical-guide", "guide", "New Vertical Guide",
      "Add a guide down the page.",
      {frame("b"), l("a", 9.5, 1.6, 9.5, 14.4), plus("a", 5.5, 8, 2)});

    I(t, "guide-duplicate-guide", "guide", "Duplicate Guide",
      "Copy the selected guide.",
      {frame("b"), l("a", 5.5, 1.6, 5.5, 14.4), l("a", 10.5, 1.6, 10.5, 14.4)});

    I(t, "guide-delete-guide", "guide", "Delete Guide", "Remove the selected guide.",
      {frame("b"), l("b", 5, 1.6, 5, 14.4), p("a", "M8.4 5.4 13.4 10.4M13.4 5.4 8.4 10.4")});

    I(t, "guide-space-evenly", "guide", "Space Guides Evenly",
      "Divide the space between the selected guides equally.",
      {l("b", 2.5, 1.6, 2.5, 14.4), l("a", 8, 1.6, 8, 14.4), l("b", 13.5, 1.6, 13.5, 14.4),
       p("af", "M4.4 7.2h2.2v1.6H4.4zM9.4 7.2h2.2v1.6H9.4z")});

    I(t, "guide-sticky", "guide", "Sticky Guide",
      "Objects snapped to this guide move with it.",
      {l("b", 2.5, 1.6, 2.5, 14.4), r("af", 4.5, 5, 7, 6, 0.5),
       p("a", "M4.5 8H2.9")});

    I(t, "guide-lock-guides", "guide", "Lock Guides", "Stop the guides being dragged.",
      {l("b", 3, 1.6, 3, 14.4), r("af", 6.5, 7.5, 7, 6, 1),
       p("b", "M8 7.5V6.1a2 2 0 0 1 4 0V7.5")});

    I(t, "guide-show-ruler-guides", "guide", "Show Ruler Guides",
      "Show the guides you dragged from the rulers.",
      {frame("b"), l("a", 5.5, 1.6, 5.5, 14.4), l("a", 1.6, 10.5, 14.4, 10.5)});

    I(t, "guide-show-margin-guides", "guide", "Show Margin Guides",
      "Show the page margins.",
      {frame("b"), r("a", 4.5, 4.5, 7, 7, 0, DASH)});

    I(t, "guide-show-row-and-column-guides", "guide", "Show Row and Column Guides",
      "Show the row and column layout guides.",
      {frame("b"), l("a", 6.2, 2.5, 6.2, 13.5, DASH), l("a", 9.8, 2.5, 9.8, 13.5, DASH),
       l("a", 2.5, 8, 13.5, 8, DASH)});

    I(t, "guide-show-bleed-guides", "guide", "Show Bleed Guides",
      "Show how far artwork must run past the page edge.",
      {r("b", 4.5, 4.5, 7, 7), r("a", 2.5, 2.5, 11, 11, 0, DASH)});

    // ------------------------------------------------------------- view- ---
    I(t, "view-actual-size", "view", "Actual Size", "Show the page at 100%.",
      {frame("b"), l("a", 6.4, 5.5, 6.4, 10.5), l("a", 9.6, 5.5, 9.6, 10.5),
       l("a", 6.4, 5.5, 9.6, 5.5)});

    I(t, "view-fit-page-width", "view", "Fit Page Width",
      "Zoom so the page fills the window sideways.",
      {r("b", 4.5, 2.5, 7, 11, 0.5),
       p("af", "M1.6 8 4 6.2v3.6zM14.4 8 12 6.2v3.6z"), l("a", 2.9, 8, 13.1, 8)});

    I(t, "view-fit-spread", "view", "Fit Spread",
      "Zoom so both pages of the spread are visible.",
      {r("b", 2.5, 3.5, 5.5, 9, 0.5), r("b", 8, 3.5, 5.5, 9, 0.5),
       l("a", 8, 3.5, 8, 12.5)});

    I(t, "view-zoom-selection", "view", "Zoom Selection",
      "Zoom so the selection fills the window.",
      {r("b", 2.5, 2.5, 11, 11, 0.5, DASH), r("af", 5.5, 5.5, 5, 5),
       p("a", "M2.5 5.5v-3h3M13.5 10.5v3h-3")});

    I(t, "view-previous-zoom", "view", "Previous Zoom", "Go back to the last zoom level.",
      {c("b", 7, 7, 4.5), l("b", 10.4, 10.4, 14, 14), p("af", "M4.6 7 7.4 5.3v3.4z"),
       l("a", 7.4, 7, 9.6, 7)});

    I(t, "view-multi-page-view", "view", "Multi-page View",
      "Show several pages at once.",
      {r("b", 1.6, 2.5, 5.5, 5, 0.5), r("b", 8.9, 2.5, 5.5, 5, 0.5),
       r("af", 1.6, 8.5, 5.5, 5, 0.5), r("b", 8.9, 8.5, 5.5, 5, 0.5)});

    // The ruler corner's two faces (JAN-992): which cursor the canvas wears.
    // A mouse — the device, not an arrow — and a crosshair.
    I(t, "view-cursor-mouse", "view", "Mouse Pointer",
      "The canvas uses the mouse pointer. Click for the crosshair.",
      {r("b", 4.5, 1.5, 8, 13, 4), l("b", 4.5, 6.5, 12.5, 6.5), l("b", 8.5, 1.5, 8.5, 6.5),
       p("af", "M5 6V5a3 3 0 0 1 3-3v4z")});

    I(t, "view-cursor-crosshair", "view", "Crosshair Cursor",
      "The canvas uses the crosshair. Click for the mouse pointer.",
      {l("b", 8.5, 1.5, 8.5, 6), l("b", 8.5, 11, 8.5, 14.5), l("b", 1.5, 8.5, 6, 8.5),
       l("b", 11, 8.5, 14.5, 8.5), r("af", 8, 8, 1, 1)});

    // -------------------------------------------------------------- sel- ---
    I(t, "sel-enclose-entirely", "sel", "Enclose Entirely",
      "Select only objects the loop encloses completely.",
      {p("b", "M2.5 8a5.5 5.5 0 1 1 11 0 5.5 5.5 0 0 1-11 0z", DASH),
       r("af", 5.5, 5.5, 5, 5)});

    I(t, "sel-cross-layers", "sel", "Cross Layers",
      "Let the selection include objects on other layers.",
      {r("b", 2.5, 2.5, 11, 3, 0.5), r("af", 2.5, 6.5, 11, 3, 0.5),
       r("b", 2.5, 10.5, 11, 3, 0.5)});

    I(t, "sel-include-locked", "sel", "Include Locked",
      "Let the selection include locked objects.",
      {r("b", 1.6, 7.5, 7, 6, 1), p("b", "M3.1 7.5V6.1a2 2 0 0 1 4 0V7.5"),
       r("af", 8.5, 2.5, 5, 5, 0.5)});

    // -------------------------------------------------------------- rot- ---
    I(t, "rot-reset-rotation", "rot", "Reset Rotation",
      "Put the object back to no rotation.",
      {r("b", 4.5, 4.5, 9, 9, 0.5), p("af", "M1.6 6.4 6 5.6l-1 4.6z"),
       p("a", "M3.4 7.4A5 5 0 0 1 8 4.5")});
}

} // namespace icons
