// Fill (§9.26), Transparency (§9.27), Shadow (§9.28), the filter-effects
// overlay (§10) and Instant 3D (§9.34).
#include "Icons.h"

namespace icons {
namespace {
using E = std::vector<std::string>;
void I(Table& t, const char* name, const char* cat, const char* label, const char* hint, E els)
{
    t.push_back({name, cat, label, hint, std::move(els)});
}
// The on-canvas gradient fill path: a square start node and a round end node.
std::string fillPath(const std::string& cls)
{
    return l(cls, 3.5, 12.5, 12.5, 3.5);
}
} // namespace

void addColour(Table& t)
{
    I(t, "fill-add-stop", "fill", "Add Stop", "Put another key colour on the gradient.",
      {r("b", 1.6, 5.5, 12.8, 5, 0.5), l("b", 5.9, 5.5, 5.9, 10.5),
       plus("a", 10.2, 8, 2)});

    I(t, "fill-delete-stop", "fill", "Delete Stop", "Take a key colour off the gradient.",
      {r("b", 1.6, 5.5, 12.8, 5, 0.5), l("b", 5.9, 5.5, 5.9, 10.5),
       p("a", "M8.5 6.5 11.9 9.9M11.9 6.5 8.5 9.9")});

    I(t, "fill-reverse-gradient", "fill", "Reverse Gradient",
      "Swap the gradient's start and end.",
      {r("b", 1.6, 4.5, 12.8, 4, 0.5), r("af", 1.6, 4.5, 6.4, 4),
       p("a", "M4 11.4h8M12 11.4 10.6 10.2M12 11.4 10.6 12.6")});

    I(t, "fill-reset-fill-path", "fill", "Reset Fill Path",
      "Put the gradient's on-page handles back.",
      {frame("b"), fillPath("a"), r("af", 2.4, 11.4, 2.2, 2.2), c("af", 12.5, 3.5, 1.3)});

    I(t, "fill-edit-fill", "fill", "Edit Fill",
      "Open the gradient editor: stops, type and angle.",
      {r("b", 1.6, 3.5, 12.8, 6, 0.5), l("b", 5.9, 3.5, 5.9, 9.5),
       l("b", 10.1, 3.5, 10.1, 9.5), p("af", "M4.4 14.4 5 12.3l2.2-2.2 1.5 1.5-2.2 2.2z")});

    I(t, "trans-remove-transparency", "trans", "Remove Transparency",
      "Make the object fully opaque again.",
      {r("b", 2.5, 2.5, 8, 8, 0.5), r("bf", 2.5, 2.5, 4, 4),
       p("a", "M9.4 9.4 14.4 14.4M14.4 9.4 9.4 14.4")});

    I(t, "shadow-basic", "shadow", "Basic Shadow",
      "The shadow's origin sits at the centre of the object.",
      {p("af", "M5 5h9.4v9.4H5z"), r("bf", 1.6, 1.6, 9.4, 9.4), c("b", 6.3, 6.3, 1.2)});

    I(t, "shadow-skewed", "shadow", "Skewed Shadow",
      "The shadow's origin sits at the object's edge, so it leans away.",
      {p("af", "M2.6 11 7.4 4.2h7L9.6 11z"), r("bf", 1.6, 2.5, 8, 8.5),
       l("b", 1.6, 11, 9.6, 11)});

    I(t, "shadow-remove-shadow", "shadow", "Remove Shadow", "Take the shadow off.",
      {r("bf", 1.6, 1.6, 8, 8), p("a", "M9.4 9.4 14.4 14.4M14.4 9.4 9.4 14.4")});

    I(t, "fx-effects-on", "fx", "Effects On",
      "Switch the object's filter effects on or off.",
      {r("b", 2.5, 2.5, 8, 8, 0.5), p("af", "M8 8h6.4v6.4H8z", DASH),
       c("af", 11.6, 4.4, 1.4)});

    I(t, "fx-edit-effects", "fx", "Edit Effects",
      "Open the effect stack and change it.",
      {r("b", 1.6, 1.6, 9, 9, 0.5), p("af", "M5.4 14.4 6 11.9l5-5 1.5 1.5-5 5z")});

    I(t, "fx3d-add-light", "fx3d", "Add Light",
      "Add another coloured light to the 3D effect.",
      {c("b", 7, 7, 3.4), p("b", "M7 1.6v1.6M7 10.8v1.6M1.6 7h1.6M10.8 7h1.6"),
       plus("a", 12.6, 12.6, 1.8)});

    I(t, "fx3d-reset-defaults", "fx3d", "Reset Defaults",
      "Put the 3D transformation back to how it started.",
      {p("b", "M8 2.5 13.5 5.6v4.8L8 13.5 2.5 10.4V5.6z"),
       p("a", "M4.4 5.6 8 7.6l3.6-2M8 7.6v4.6"), r("af", 6.8, 1.3, 2.4, 2.4)});

    I(t, "fx3d-remove-3d", "fx3d", "Remove 3D",
      "Flatten the object back to two dimensions.",
      {p("b", "M2.5 4.4 7.6 2.5l5.1 1.9v5.4L7.6 11.6 2.5 9.8z"),
       p("a", "M9.4 9.4 14.4 14.4M14.4 9.4 9.4 14.4")});
}

} // namespace icons
