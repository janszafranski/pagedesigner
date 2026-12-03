// Generic object run (§9.2, §9.3, §9.33), Curve bar (§9.25), align and
// distribute (§9.3, Align panel), Mesh Warp (§9.29), Connector (§9.30, §9.31),
// Hyperlink (§9.32) and the crop outlines (§9.18, §9.19).
#include "Icons.h"

namespace icons {
namespace {
using E = std::vector<std::string>;
void I(Table& t, const char* name, const char* cat, const char* label, const char* hint, E els)
{
    t.push_back({name, cat, label, hint, std::move(els)});
}
std::string node(const std::string& cls, double x, double y)
{
    return r(cls, x - 1.2, y - 1.2, 2.4, 2.4);
}
// Two base-toned blocks lined up against an accent reference edge.
std::string blocks(double x1, double y1, double w1, double h1,
                   double x2, double y2, double w2, double h2)
{
    return r("bf", x1, y1, w1, h1) + r("bf", x2, y2, w2, h2);
}
} // namespace

void addObject(Table& t)
{
    // --------------------------------------------------------------- obj- ---
    I(t, "obj-lock-aspect", "obj", "Lock Aspect",
      "Keep the width and height in proportion.",
      {r("b", 2.5, 3.5, 7, 5.5, 0.5), p("a", "M11.5 6.2v-1a2 2 0 0 1 4 0v1"),
       r("af", 10.5, 6.2, 4, 3.4, 0.5)});

    I(t, "obj-convert-to", "obj", "Convert To",
      "Turn the object into curves, a picture, a table or a text frame.",
      {r("b", 1.6, 2.5, 5.5, 5, 0.5), p("af", "M9.4 8.5h5v5h-5z"),
       p("a", "M4.4 7.5v3h5M9.4 10.5 8.4 9.5M9.4 10.5 8.4 11.5")});

    I(t, "obj-convert-to-curves", "obj", "Convert to Curves",
      "Replace the shape with an editable curve.",
      {p("b", "M2.5 11.5C2.5 5.5 13.5 5.5 13.5 11.5"), node("af", 2.5, 11.5),
       node("af", 13.5, 11.5), node("af", 8, 7)});

    I(t, "obj-combine-curves", "obj", "Combine Curves",
      "Make one curve of several, with holes where they overlap.",
      {c("b", 6, 8, 4.4), c("b", 10, 8, 4.4), p("af", "M8 4.7a4.4 4.4 0 0 0 0 6.6 4.4 4.4 0 0 0 0-6.6z")});

    I(t, "obj-join-outlines", "obj", "Join Outlines",
      "Add, subtract, intersect or exclude the outlines.",
      {p("bf", "M1.6 4h7v8h-7z"), p("af", "M7.5 4h6.9v8H7.5z"), r("b", 1.6, 4, 12.8, 8)});

    I(t, "obj-crop-to-shape", "obj", "Crop to Shape",
      "Clip the object to the shape on top of it.",
      {r("b", 2.5, 2.5, 11, 11, 0.5, DASH), p("af", "M8 3.6 12.9 8 8 12.4 3.1 8z")});

    I(t, "obj-enter-group", "obj", "Enter Group", "Edit one member of the group.",
      {r("b", 1.6, 1.6, 12.8, 12.8, 0.5, DASH), r("af", 7.5, 7.5, 5, 5),
       r("b", 3.5, 3.5, 5, 5)});

    I(t, "obj-scale-line-widths", "obj", "Scale Line Widths",
      "Scale the strokes when the group is resized.",
      {r("b", 1.6, 4.5, 5, 5, 0.5), r("b", 8.4, 2.5, 6, 9, 0.5),
       r("af", 2.6, 12.5, 3, 1.4), r("af", 8.4, 12.5, 6, 1.4)});

    I(t, "obj-scale-text", "obj", "Scale Text",
      "Scale the text when the group is resized.",
      {p("b", "M1.9 9.5 3.9 4.5l2 5"), l("b", 2.6, 8, 5.2, 8),
       p("af", "M7.6 13.5 10.6 2.5l3 11z"), l("a", 8.6, 10.5, 12.6, 10.5)});

    // -------------------------------------------------------------- node- ---
    I(t, "node-add-node", "node", "Add Node", "Put another node on the curve.",
      {p("b", "M2.5 11.5C2.5 5.5 13.5 5.5 13.5 11.5"), node("b", 2.5, 11.5),
       node("b", 13.5, 11.5), plus("a", 8, 6.9, 2.2)});

    I(t, "node-delete-node", "node", "Delete Node", "Take a node off the curve.",
      {p("b", "M2.5 11.5C2.5 5.5 13.5 5.5 13.5 11.5"), node("b", 2.5, 11.5),
       node("b", 13.5, 11.5), p("a", "M6.2 5.1 9.8 8.7M9.8 5.1 6.2 8.7")});

    I(t, "node-join-nodes", "node", "Join Nodes", "Close the gap between two endpoints.",
      {p("b", "M1.6 12.4C1.6 6.4 5 4.4 6.4 8"), p("b", "M14.4 12.4C14.4 6.4 11 4.4 9.6 8"),
       node("af", 6.4, 8), node("af", 9.6, 8)});

    I(t, "node-break-curve", "node", "Break Curve", "Split the curve at the node.",
      {p("b", "M1.6 11.5C1.6 6 5.4 5 6.6 7.6"), p("b", "M14.4 11.5C14.4 6 10.6 5 9.4 7.6"),
       node("b", 1.6, 11.5), node("b", 14.4, 11.5),
       p("a", "M6.6 9.6 9.4 6.4M6.6 6.4l2.8 3.2")});

    I(t, "node-close-curve", "node", "Close Curve", "Join the two ends into a shape.",
      {p("b", "M4 12.5C1 7 5 2.5 8 2.5s7 4.5 4 10"), node("af", 4, 12.5),
       node("af", 12, 12.5), l("a", 5.4, 12.5, 10.6, 12.5, DASH)});

    I(t, "node-reverse-curve", "node", "Reverse Curve",
      "Swap which end of the curve is the start.",
      {p("b", "M2.5 11.5C2.5 5.5 13.5 5.5 13.5 11.5"), p("af", "M2.5 8.8 4.1 11.5H.9z"),
       node("b", 13.5, 11.5)});

    I(t, "node-smooth-selection", "node", "Smooth",
      "Re-fit the curve so the selected nodes run smoothly.",
      {p("b", "M1.6 12.4 5.4 6l3.2 4 4.2-6.4", DASH),
       p("a", "M1.6 12.4C4.4 7.6 6.4 9 8.6 10c2.2 1 3.4-3.6 4.2-6.4")});

    I(t, "node-select-all-nodes", "node", "Select All Nodes",
      "Pick up every node on the curve.",
      {p("b", "M2.5 11.5C2.5 5.5 13.5 5.5 13.5 11.5"), node("af", 2.5, 11.5),
       node("af", 13.5, 11.5), node("af", 8, 7), node("af", 4.4, 8.3),
       node("af", 11.6, 8.3)});

    // ------------------------------------------------------------- align- ---
    I(t, "align-left", "align", "Align Left Edges", "Line the objects up on the left.",
      {l("a", 2.5, 1.6, 2.5, 14.4), blocks(2.5, 3.5, 9, 3.5, 2.5, 9, 5.5, 3.5)});
    I(t, "align-hcentre", "align", "Align Centres Horizontally",
      "Line the objects up on their horizontal centres.",
      {l("a", 8, 1.6, 8, 14.4), blocks(3.5, 3.5, 9, 3.5, 5.3, 9, 5.5, 3.5)});
    I(t, "align-right", "align", "Align Right Edges", "Line the objects up on the right.",
      {l("a", 13.5, 1.6, 13.5, 14.4), blocks(4.5, 3.5, 9, 3.5, 8, 9, 5.5, 3.5)});
    I(t, "align-top", "align", "Align Top Edges", "Line the objects up along the top.",
      {l("a", 1.6, 2.5, 14.4, 2.5), blocks(3.5, 2.5, 3.5, 9, 9, 2.5, 3.5, 5.5)});
    I(t, "align-vcentre", "align", "Align Middles Vertically",
      "Line the objects up on their vertical middles.",
      {l("a", 1.6, 8, 14.4, 8), blocks(3.5, 3.5, 3.5, 9, 9, 5.3, 3.5, 5.5)});
    I(t, "align-bottom", "align", "Align Bottom Edges",
      "Line the objects up along the bottom.",
      {l("a", 1.6, 13.5, 14.4, 13.5), blocks(3.5, 4.5, 3.5, 9, 9, 8, 3.5, 5.5)});

    I(t, "align-space-h", "align", "Space Evenly Across",
      "Put equal gaps between the objects, left to right.",
      {r("bf", 1.6, 4, 3, 8), r("bf", 6.5, 4, 3, 8), r("bf", 11.4, 4, 3, 8),
       p("af", "M4.6 7.4h1.9v1.2H4.6zM9.5 7.4h1.9v1.2H9.5z")});

    I(t, "align-space-v", "align", "Space Evenly Down",
      "Put equal gaps between the objects, top to bottom.",
      {r("bf", 4, 1.6, 8, 3), r("bf", 4, 6.5, 8, 3), r("bf", 4, 11.4, 8, 3),
       p("af", "M7.4 4.6h1.2v1.9H7.4zM7.4 9.5h1.2v1.9H7.4z")});

    I(t, "align-dist-left", "align", "Distribute Left Edges",
      "Space the objects' left edges equally.",
      {r("b", 1.6, 4, 3.4, 8), r("b", 6.3, 4, 3.4, 8), r("b", 11, 4, 3.4, 8),
       l("a", 1.6, 13.6, 1.6, 14.4), l("a", 6.3, 13.6, 6.3, 14.4),
       l("a", 11, 13.6, 11, 14.4)});

    I(t, "align-dist-centre", "align", "Distribute Centres Horizontally",
      "Space the objects' centres equally.",
      {r("b", 1.6, 4, 3.4, 8), r("b", 6.3, 4, 3.4, 8), r("b", 11, 4, 3.4, 8),
       l("a", 3.3, 13.6, 3.3, 14.4), l("a", 8, 13.6, 8, 14.4),
       l("a", 12.7, 13.6, 12.7, 14.4)});

    I(t, "align-dist-right", "align", "Distribute Right Edges",
      "Space the objects' right edges equally.",
      {r("b", 1.6, 4, 3.4, 8), r("b", 6.3, 4, 3.4, 8), r("b", 11, 4, 3.4, 8),
       l("a", 5, 13.6, 5, 14.4), l("a", 9.7, 13.6, 9.7, 14.4),
       l("a", 14.4, 13.6, 14.4, 14.4)});

    I(t, "align-dist-top", "align", "Distribute Top Edges",
      "Space the objects' top edges equally.",
      {r("b", 4, 1.6, 8, 3.4), r("b", 4, 6.3, 8, 3.4), r("b", 4, 11, 8, 3.4),
       l("a", 13.6, 1.6, 14.4, 1.6), l("a", 13.6, 6.3, 14.4, 6.3),
       l("a", 13.6, 11, 14.4, 11)});

    I(t, "align-dist-middle", "align", "Distribute Middles Vertically",
      "Space the objects' middles equally.",
      {r("b", 4, 1.6, 8, 3.4), r("b", 4, 6.3, 8, 3.4), r("b", 4, 11, 8, 3.4),
       l("a", 13.6, 3.3, 14.4, 3.3), l("a", 13.6, 8, 14.4, 8),
       l("a", 13.6, 12.7, 14.4, 12.7)});

    I(t, "align-dist-bottom", "align", "Distribute Bottom Edges",
      "Space the objects' bottom edges equally.",
      {r("b", 4, 1.6, 8, 3.4), r("b", 4, 6.3, 8, 3.4), r("b", 4, 11, 8, 3.4),
       l("a", 13.6, 5, 14.4, 5), l("a", 13.6, 9.7, 14.4, 9.7),
       l("a", 13.6, 14.4, 14.4, 14.4)});

    // -------------------------------------------------------------- warp- ---
    I(t, "warp-enable-warp", "warp", "Enable Warp", "Switch the warp envelope on.",
      {p("b", "M2.5 4.5C5.5 2.5 10.5 2.5 13.5 4.5v7c-3 2-8 2-11 0z"),
       p("a", "M2.5 8C5.5 6 10.5 6 13.5 8"), node("af", 13.5, 4.5)});

    I(t, "warp-warp-fills", "warp", "Warp Fills",
      "Let the warp bend the gradient or bitmap fill too.",
      {p("b", "M2.5 4.5C5.5 2.5 10.5 2.5 13.5 4.5v7c-3 2-8 2-11 0z"),
       p("af", "M2.5 6.1C5.5 4.1 10.5 4.1 13.5 6.1v3.8c-3 2-8 2-11 0z")});

    I(t, "warp-reset-mesh", "warp", "Reset Mesh", "Put the mesh back to a flat grid.",
      {r("b", 2.5, 2.5, 11, 11, 0.5), l("b", 2.5, 8, 13.5, 8), l("b", 8, 2.5, 8, 13.5),
       node("af", 2.5, 2.5), node("af", 13.5, 13.5)});

    I(t, "warp-reattach-warp", "warp", "Reattach Warp",
      "Switch a disabled warp back on.",
      {p("b", "M2.5 4.5C5.5 2.5 10.5 2.5 13.5 4.5v7c-3 2-8 2-11 0z"),
       p("a", "M11.6 13.4a2.9 2.9 0 1 0-2.6-4.2"), p("af", "M8.7 7.4 11.6 8.6 8.7 9.9z")});

    I(t, "warp-remove-warp", "warp", "Remove Warp",
      "Take the warp off and leave the object as it was.",
      {r("b", 2.5, 2.5, 8, 8, 0.5), p("a", "M9.4 9.4 14.4 14.4M14.4 9.4 9.4 14.4")});

    // -------------------------------------------------------------- conn- ---
    I(t, "conn-reroute", "conn", "Reroute", "Work the connector's route out again.",
      {r("b", 1.6, 1.6, 4, 4), r("b", 10.4, 10.4, 4, 4),
       p("a", "M3.6 5.6v4.8h6.8"), p("af", "M12.4 8.4 10.4 10.4 12.4 12.4z")});

    I(t, "conn-detach", "conn", "Detach", "Unhook the connector from the shape.",
      {r("b", 1.6, 1.6, 4, 4), r("b", 10.4, 10.4, 4, 4),
       p("b", "M3.6 5.6v2.4"), p("a", "M5.6 10.4h4.8"),
       p("a", "M2.4 10.4 4.8 12.8M4.8 10.4 2.4 12.8")});

    I(t, "conn-show-connection-points", "conn", "Show Connection Points",
      "Mark where a connector may attach.",
      {frame("b"), c("af", 8, 2.5, 1.3), c("af", 8, 13.5, 1.3),
       c("af", 2.5, 8, 1.3), c("af", 13.5, 8, 1.3)});

    I(t, "conn-add-point", "conn", "Add Connection Point",
      "Put another attachment point on the shape.",
      {r("b", 2.5, 2.5, 7, 7, 0.5), c("af", 2.5, 6, 1.3), plus("a", 12, 11.5, 2.2)});

    I(t, "conn-delete-point", "conn", "Delete Connection Point",
      "Remove an attachment point.",
      {r("b", 2.5, 2.5, 7, 7, 0.5), c("af", 2.5, 6, 1.3),
       p("a", "M10 10 13.6 13.6M13.6 10 10 13.6")});

    I(t, "conn-reset-points", "conn", "Reset Connection Points",
      "Go back to the shape's four default points.",
      {r("b", 3.5, 3.5, 9, 9, 0.5), c("af", 8, 3.5, 1.2), c("af", 8, 12.5, 1.2),
       c("af", 3.5, 8, 1.2), c("af", 12.5, 8, 1.2)});

    // -------------------------------------------------------------- link- ---
    I(t, "link-edit-hyperlink", "link", "Edit Hyperlink", "Change where the link goes.",
      {p("b", "M6.4 8.6a2.4 2.4 0 0 1 0-3.4l1.8-1.8a2.4 2.4 0 0 1 3.4 3.4l-.8.8"),
       p("b", "M8.6 6.4a2.4 2.4 0 0 1 0 3.4l-1.8 1.8a2.4 2.4 0 0 1-3.4-3.4"),
       p("af", "M8.4 14.4 9 11.9l2.6-2.6 1.5 1.5-2.6 2.6z")});

    I(t, "link-remove-hyperlink", "link", "Remove Hyperlink", "Take the link off.",
      {p("b", "M6.4 8.6a2.4 2.4 0 0 1 0-3.4l1.8-1.8a2.4 2.4 0 0 1 3.4 3.4l-.8.8"),
       p("b", "M8.6 6.4a2.4 2.4 0 0 1 0 3.4l-1.8 1.8a2.4 2.4 0 0 1-3.4-3.4"),
       p("a", "M10 11 14 15M14 11l-4 4")});

    I(t, "link-hyperlink-manager", "link", "Hyperlink Manager",
      "Every hyperlink in the publication, in one list.",
      {p("b", "M4.9 6.6a2 2 0 0 1 0-2.8l1.2-1.2a2 2 0 0 1 2.8 2.8"),
       l("b", 4.4, 9.5, 13.5, 9.5), l("b", 4.4, 12.5, 13.5, 12.5),
       c("af", 2.4, 9.5, 1), c("af", 2.4, 12.5, 1)});

    // -------------------------------------------------------------- crop- ---
    I(t, "crop-reset-outline", "crop", "Reset Outline",
      "Put the crop outline back to the picture's edges.",
      {r("b", 2.5, 2.5, 11, 11, 0.5, DASH), node("af", 2.5, 2.5), node("af", 13.5, 2.5),
       node("af", 2.5, 13.5), node("af", 13.5, 13.5)});

    I(t, "crop-edit-wrap-outline", "crop", "Edit Wrap Outline",
      "Reshape the curve the text flows around.",
      {p("b", "M4.5 4.5 11.5 4.5 13 9.5 8 13 3 9.5z"),
       node("a", 4.5, 4.5), node("a", 11.5, 4.5), node("a", 8, 13)});

    I(t, "crop-copy-to-wrap-outline", "crop", "Copy to Wrap Outline",
      "Use the crop outline as the text-wrap outline.",
      {p("b", "M1.6 4.5 6.4 4.5 7.4 9 4 11.6 .6 9z"),
       p("af", "M9.6 4.5h4.8l1 4.5-3.4 2.6L8.6 9z"),
       p("a", "M7.9 7.8h1.8M9.7 7.8 8.7 6.8M9.7 7.8 8.7 8.8")});
}

} // namespace icons
