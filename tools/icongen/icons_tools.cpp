// Tools rail (§7.1) and the Smart Shapes / picture-frame shapes gallery.
#include "Icons.h"

namespace icons {
namespace {
using E = std::vector<std::string>;
void I(Table& t, const char* name, const char* cat, const char* label, const char* hint, E els)
{
    t.push_back({name, cat, label, hint, std::move(els)});
}
// A Smart Shape's parametric slider handle: the accent for every shape icon.
std::string handle(double x, double y) { return r("af", x - 1, y - 1, 2, 2); }
} // namespace

void addTools(Table& t)
{
    I(t, "tool-pointer", "tool", "Pointer",
      "Click to select. Drag a handle to resize; Shift keeps proportions. Drag the knob above it to turn it; Ctrl-drag the centre block to move the pivot.",
      {p("bf", "M4 1.4 4 12.2 6.9 9.4 8.9 13.7 10.9 12.8 8.9 8.6 12.8 8.3z"),
       r("af", 11, 11, 3.5, 3.5)});

    I(t, "tool-lasso", "tool", "Lasso",
      "Drag a loop over a picture to select part of it, or round objects to select them.",
      {p("b", "M4.6 11.4C1.8 9.1 2.6 4.2 7.2 3.3c4.1-0.8 7.6 1.9 6.6 5.1-0.8 2.6-4.7 4-7.8 3.3"),
       p("b", "M4.6 11.4c-1.1 1.3-1.1 2.5 0 3.1"),
       c("af", 4.6, 11.4, 1.5)});

    // JAN-1060: straight sides from corner to corner, the last side still
    // open, and the first corner the one a click closes on.
    I(t, "tool-polygonal-lasso", "tool", "Polygonal Lasso",
      "Click corner to corner over a picture to select a straight-sided part of it.",
      {p("b", "M4.5 12.5 2.5 4.5 9.5 2.5 13.5 8.5 9 13.5"),
       c("af", 4.5, 12.5, 1.5)});

    // JAN-1047: the marching-ants box, with the corner the drag is pulling.
    I(t, "tool-rectangle-select", "tool", "Rectangle Select",
      "Drag a box over a picture to select part of it, or across objects to select them.",
      {r("b", 2.5, 2.5, 9, 9, 0, DASH), r("af", 10, 10, 4, 4)});

    // JAN-1059: the marching-ants ellipse, with the point the drag is
    // pulling. A dot, not Rectangle Select's square: Qt 6.9's SVG renderer
    // (the Windows build's) drops dashed strokes, and with the same accent
    // the two would draw as one icon and one cursor there.
    I(t, "tool-ellipse-select", "tool", "Ellipse Select",
      "Drag an ellipse over a picture to select part of it, or across objects to select them.",
      {c("b", 7, 7, 5, DASH), c("af", 12, 12, 2)});

    // JAN-1061: the wand, and the sparkle where it touches the colour.
    I(t, "tool-magic-wand", "tool", "Magic Wand",
      "Click a colour in a picture to select it. Shift adds, Alt takes away.",
      {l("b", 2.5, 13.5, 9.5, 6.5),
       p("af", "M11.5 1.2l.95 2.35 2.35.95-2.35.95-.95 2.35-.95-2.35-2.35-.95 2.35-.95z"),
       c("af", 5.2, 3.6, 0.9), c("af", 13.6, 10.2, 0.9)});

    I(t, "tool-rotate", "tool", "Rotate",
      "Drag to rotate. Drag the centre crosshair to move the pivot.",
      // JAN-1035, Jan's own description: the top half of a circle, its left
      // end pointing to 7 o'clock and its right end to 4 o'clock, round the
      // pivot.
      {p("b", "M3.2 9.5A4.8 4.8 0 0 1 12.8 9.5"),
       p("bf", "M2.3 11.06 2.07 8.85 4.33 10.15z"),
       p("bf", "M14.36 10.4 12.15 10.63 13.45 8.37z"),
       p("af", "M8 8 9.5 9.5 8 11 6.5 9.5z")});

    I(t, "tool-pan", "tool", "Pan", "Drag to scroll the page.",
      {p("b", "M5.6 9.6V4.9a1.15 1.15 0 0 1 2.3 0V3.7a1.15 1.15 0 0 1 2.3 0v1.2a1.15 1.15 0 0 1 2.3 0v5.3a4.2 4.2 0 0 1-4.2 4.2H8.5a4.2 4.2 0 0 1-3.6-2.1L3.3 9.6a1.15 1.15 0 0 1 2-1.15z"),
       p("a", "M7.9 5.5v3.6M10.2 5.5v3.6M12.5 6.6v2.5")});

    I(t, "tool-zoom", "tool", "Zoom", "Click to zoom in, Shift-click out, or drag a region.",
      {c("b", 6.5, 6.5, 4.5), l("b", 9.9, 9.9, 14, 14),
       r("a", 4, 4, 5, 5, 0, DASH)});

    I(t, "tool-guide", "tool", "Guide",
      "Click a guide to select it. Drag from a ruler to make a new one.",
      {frame("b"), l("a", 6.5, 1.6, 6.5, 14.4, DASH), r("af", 5.5, 7, 2, 2)});

    I(t, "tool-artistic-text", "tool", "Artistic Text",
      "Drag a box and the capitals fill its height, or click to type. Artistic text scales as artwork.",
      {p("b", "M3.4 13.4 7.6 2.6 11.8 13.4"), l("b", 5.1, 9.6, 10.1, 9.6),
       p("a", "M11.6 14.4h2.8v-2.8M12.8 13.2l1.6 1.2")});

    I(t, "tool-frame-text", "tool", "Frame Text",
      "Drag to draw a text frame, then type. Text wraps and flows.",
      // A solid edge (JAN-1055): drawn dashed it was the one tool on the rail
      // that looked disabled, and Jan took it for greyed out.
      {r("b", 2.5, 2.5, 11, 11, 0.5),
       lines("a", 4.5, 5.5, {7, 7, 7, 4}, 2.2)});

    I(t, "tool-straight-path-text", "tool", "Straight Path Text",
      "Click a line to run text along it.",
      {lines("b", 4, 5.5, {8, 8}, 2.2), l("a", 2.5, 11.5, 13.5, 11.5),
       c("af", 2.5, 11.5, 1.2)});

    I(t, "tool-curved-path-text", "tool", "Curved Path Text",
      "Click a curve to run text along it.",
      {p("b", "M4.1 6.6a6 6 0 0 1 7.8 0"), p("b", "M5.6 4.4a9 9 0 0 1 4.8 0"),
       p("a", "M2.5 11.5C5.5 7.5 10.5 7.5 13.5 11.5"), c("af", 2.5, 11.5, 1.2)});

    I(t, "tool-freehand-path-text", "tool", "Freehand Path Text",
      "Drag a freehand path and type along it.",
      {lines("b", 4, 5, {8, 8}, 2.2),
       p("a", "M2.5 12.4c2-3 3.5 1.5 5.5-0.5s3.5 2.5 5.5-0.9"), c("af", 2.5, 12.4, 1.2)});

    I(t, "tool-table", "tool", "Table", "Drag to place a table, then pick a format.",
      {frame("b"), r("af", 2.5, 2.5, 11, 3), l("b", 2.5, 9, 13.5, 9),
       l("b", 6.2, 5.5, 6.2, 13.5), l("b", 9.9, 5.5, 9.9, 13.5)});

    I(t, "tool-chart", "tool", "Chart",
      "Drag to place a chart; edit its numbers in the Chart Data panel.",
      {p("b", "M2.5 2.5v11h11"), r("bf", 4, 9, 2, 3.5), r("bf", 7, 7, 2, 5.5),
       r("af", 10, 4, 2, 8.5)});

    I(t, "tool-calendar", "tool", "Calendar",
      "Drag to place a calendar, then choose its month and year.",
      {r("b", 2.5, 3.5, 11, 10, 0.5), r("af", 2.5, 3.5, 11, 2.5),
       l("b", 5.5, 1.6, 5.5, 3.5), l("b", 10.5, 1.6, 10.5, 3.5),
       r("af", 6.5, 8.5, 3, 3)});

    I(t, "tool-picture-frame", "tool", "Picture Frame",
      "Drag to draw an empty frame; drop a picture into it later.",
      {frame("b"), p("a", "M3.8 12.2 12.2 3.8M3.8 3.8l8.4 8.4")});

    I(t, "tool-picture", "tool", "Picture",
      "Drag to place a picture at a size, or click for its full size.",
      {frame("b"), p("bf", "M3.5 12.5 6.8 8l2.4 3 1.8-2.2 2.4 3.7z"), c("af", 10.8, 5.8, 1.6)});

    I(t, "tool-square-crop", "tool", "Square Crop",
      "Drag a handle to crop. The picture is hidden, not deleted.",
      {p("b", "M4.5 1.6v9.9h9.9"), p("b", "M1.6 4.5h9.9v9.9"),
       r("af", 5.5, 5.5, 5, 5)});

    I(t, "tool-irregular-crop", "tool", "Irregular Crop",
      "Drag the outline's nodes to crop to any shape.",
      {p("b", "M3.5 5.5 8 2.5l4.5 3-1.5 7-6 0z"), r("af", 7, 1.5, 2, 2),
       r("af", 2.5, 4.5, 2, 2), r("af", 11.5, 4.5, 2, 2)});

    I(t, "tool-qr-code", "tool", "QR Code",
      "Click to place a QR code, then choose what it encodes.",
      {r("b", 2.5, 2.5, 4, 4), r("b", 9.5, 2.5, 4, 4), r("b", 2.5, 9.5, 4, 4),
       r("af", 8.5, 8.5, 2, 2), r("af", 12, 12, 2, 2), r("af", 8.5, 12, 2, 2)});

    I(t, "tool-pencil", "tool", "Pencil",
      "Drag to draw freehand. Smoothness controls the curve fit.",
      {p("b", "M2.6 13.4 4 9.6 11.1 2.5l2.4 2.4L6.4 12z"),
       p("af", "M2.6 13.4 4 9.6 6.4 12z")});

    I(t, "tool-pen", "tool", "Pen",
      "Click for corners, drag for curves. Press 1, 2 or 3 to change segment type.",
      {p("b", "M8 1.6 12.4 9.4 8 14.4 3.6 9.4z"), p("af", "M8 9.4 9.6 11 8 14.4 6.4 11z"),
       l("a", 8, 1.6, 8, 9.4)});

    I(t, "tool-straight-line", "tool", "Straight Line",
      "Drag to draw a line. Shift constrains the angle.",
      {l("b", 3.5, 12.5, 12.5, 3.5), r("af", 2, 11, 3, 3), r("af", 11, 2, 3, 3)});

    // JAN-1064: a round brush, its handle and ferrule, and the paint at its tip.
    I(t, "tool-brush", "tool", "Brush",
      "Drag on a picture to paint its pixels. [ and ] change the size.",
      {l("b", 13.5, 2.5, 9.2, 6.8), p("b", "M9.9 5.4l.7.7-2.4 2.4-.7-.7z"),
       p("af", "M6.9 8.2c-1.5-.2-2.9.8-3.1 2.4-.2 1.3-.8 2-1.8 2.3 1.8.9 4.4.6 5.5-.8.8-1 .7-2.5-.6-3.9z")});

    // JAN-1065: an eraser tipped over on its rubbing end, the rubbed end in
    // the accent, on the line it has rubbed along.
    I(t, "tool-eraser", "tool", "Eraser",
      "Drag on a picture to rub its pixels out. [ and ] change the size.",
      {p("b", "M9.5 2.5l4 4L7 13 3 9z"), p("af", "M3 9l2.5-2.5 4 4L7 13z"),
       l("b", 7, 13.5, 13.5, 13.5)});

    I(t, "tool-smart-shapes", "tool", "Smart Shapes",
      "Drag to draw. Drag the diamond handles to change the shape.",
      {r("b", 2.5, 2.5, 11, 11, 2.5), handle(5, 2.5), handle(13.5, 11)});

    I(t, "tool-fill", "tool", "Fill",
      "Click to fill what is under the pointer, right-click for the background colour. Drag for a gradient.",
      {p("b", "M3.1 8.6 8.2 3.5l4.3 4.3-5.1 5.1z"), l("b", 6.1 , 5.6, 4.6, 4.1),
       p("af", "M13.4 9.4c1 1.2 1.4 2 1.4 2.6a1.4 1.4 0 0 1-2.8 0c0-0.6.4-1.4 1.4-2.6z")});

    // JAN-1067: a pipette leaning down to the left, its bulb at the top and
    // the colour it has drawn up in the accent.
    I(t, "tool-eyedropper", "tool", "Eyedropper",
      "Click to pick a colour from the page. Alt-click picks the background colour.",
      {p("b", "M10.4 2.7a1.9 1.9 0 0 1 2.9 2.9l-1.5 1.5-2.9-2.9z"), l("b", 8.4, 4.6, 11.4, 7.6),
       p("b", "M9.4 5.6 4 11l-.9 2.4 2.4-.9 5.4-5.4"),
       p("af", "M6.4 8.6 4.6 10.4l-.6 1.6 1.6-.6 1.8-1.8z")});

    I(t, "tool-transparency", "tool", "Transparency",
      "Drag across the object to fade it.",
      {frame("b"), r("bf", 2.5, 2.5, 5.5, 5.5), r("bf", 8, 8, 5.5, 5.5),
       p("af", "M8 2.5h5.5V8H8z")});

    I(t, "tool-shadow", "tool", "Shadow",
      "Drag the nodes to set blur, opacity and offset.",
      {p("af", "M6 6h8.4v8.4H6z"), r("bf", 1.6, 1.6, 8.4, 8.4)});

    I(t, "tool-mesh-warp", "tool", "Mesh Warp", "Drag a mesh node to warp the object.",
      {p("b", "M2.5 4.5C5.5 2.5 10.5 2.5 13.5 4.5v7c-3 2-8 2-11 0z"),
       p("b", "M2.5 8C5.5 6 10.5 6 13.5 8"), l("b", 8, 3.1, 8, 12.9),
       handle(2.5, 4.5), handle(13.5, 11.5)});

    I(t, "tool-connector", "tool", "Connector",
      "Drag from one shape to another. The link survives moving them.",
      {r("b", 1.6, 1.6, 5, 4), r("b", 9.4, 10.4, 5, 4),
       p("a", "M4.1 5.6v6.8h5.3"), c("af", 4.1, 5.6, 1.2)});

    I(t, "tool-elbow-connector", "tool", "Elbow Connector",
      "Drag from one shape to another with a right-angled route.",
      {r("b", 1.6, 1.6, 4, 4), r("b", 10.4, 10.4, 4, 4),
       p("a", "M3.6 5.6v4.8h6.8"), r("af", 2.6, 9.4, 2, 2)});

    I(t, "tool-connection-point", "tool", "Connection Point",
      "Click a shape to add a point a connector can attach to.",
      {frame("b"), c("af", 2.5, 8, 1.5), c("af", 13.5, 8, 1.5)});

    I(t, "tool-hyperlink", "tool", "Hyperlink", "Click an object to give it a link.",
      {p("b", "M6.4 9.6a2.6 2.6 0 0 1 0-3.7l2-2a2.6 2.6 0 0 1 3.7 3.7l-.9.9"),
       p("b", "M9.6 6.4a2.6 2.6 0 0 1 0 3.7l-2 2a2.6 2.6 0 0 1-3.7-3.7l.9-.9"),
       l("a", 6.6, 9.4, 9.4, 6.6)});
}

void addShapes(Table& t)
{
    const char* h = "Draw this shape. Drag its diamond handle to change it.";

    I(t, "shape-rectangle", "shape", "Rectangle", h,
      {r("b", 2.5, 3.5, 11, 9), handle(4.5, 3.5)});
    I(t, "shape-rounded", "shape", "Rounded Rectangle", h,
      {r("b", 2.5, 3.5, 11, 9, 2.5), handle(5, 3.5)});
    I(t, "shape-ellipse", "shape", "Ellipse", h,
      {c("b", 8, 8, 5.5), handle(4.1, 4.1)});
    I(t, "shape-triangle", "shape", "Triangle", h,
      {pg("b", {8, 2.5, 13.5, 13.5, 2.5, 13.5}), handle(8, 2.5)});
    I(t, "shape-right-triangle", "shape", "Right Triangle", h,
      {pg("b", {2.5, 2.5, 2.5, 13.5, 13.5, 13.5}), handle(2.5, 2.5)});
    I(t, "shape-diamond", "shape", "Diamond", h,
      {pg("b", {8, 2.5, 13.5, 8, 8, 13.5, 2.5, 8}), handle(8, 2.5)});
    I(t, "shape-pentagon", "shape", "Pentagon", h,
      {polyN("b", 8, 8, 5.5, 5.5, 5), handle(8, 2.5)});
    I(t, "shape-hexagon", "shape", "Hexagon", h,
      {polyN("b", 8, 8, 5.5, 5.5, 6, 0), handle(13.5, 8)});
    I(t, "shape-octagon", "shape", "Octagon", h,
      {polyN("b", 8, 8, 5.5, 5.5, 8, -67.5), handle(5.9, 2.9)});
    I(t, "shape-star-5", "shape", "Star (5-point)", h,
      {star("b", 8, 8, 5.8, 2.5, 5), handle(8, 2.2)});
    I(t, "shape-star-6", "shape", "Star (6-point)", h,
      {star("b", 8, 8, 5.8, 3.1, 6), handle(8, 2.2)});
    I(t, "shape-arrow", "shape", "Arrow", h,
      {pg("b", {2.5, 6, 9, 6, 9, 3, 13.5, 8, 9, 13, 9, 10, 2.5, 10}), handle(9, 3)});
    I(t, "shape-double-arrow", "shape", "Double Arrow", h,
      {pg("b", {2.5, 8, 6, 4, 6, 6.5, 10, 6.5, 10, 4, 13.5, 8, 10, 12, 10, 9.5, 6, 9.5, 6, 12}),
       handle(6, 4)});
    I(t, "shape-chevron", "shape", "Chevron", h,
      {pg("b", {2.5, 3, 7, 3, 11.5, 8, 7, 13, 2.5, 13, 7, 8}), handle(7, 3)});
    I(t, "shape-cross", "shape", "Cross", h,
      {pg("b", {6, 2.5, 10, 2.5, 10, 6, 13.5, 6, 13.5, 10, 10, 10, 10, 13.5, 6, 13.5, 6, 10,
                2.5, 10, 2.5, 6, 6, 6}),
       handle(6, 2.5)});
    I(t, "shape-parallelogram", "shape", "Parallelogram", h,
      {pg("b", {5, 3.5, 13.5, 3.5, 11, 12.5, 2.5, 12.5}), handle(5, 3.5)});
    I(t, "shape-trapezoid", "shape", "Trapezoid", h,
      {pg("b", {5, 3.5, 11, 3.5, 13.5, 12.5, 2.5, 12.5}), handle(5, 3.5)});
    I(t, "shape-heart", "shape", "Heart", h,
      {p("b", "M8 13.6 3.2 8.4a3.1 3.1 0 0 1 4.8-3.9 3.1 3.1 0 0 1 4.8 3.9z"),
       handle(5.3, 5.1)});
    I(t, "shape-lightning", "shape", "Lightning Bolt", h,
      {pg("b", {9.4, 1.6, 4, 8.6, 7.6, 8.6, 6.6, 14.4, 12, 7, 8.4, 7}), handle(9.4, 1.6)});
    I(t, "shape-speech-bubble", "shape", "Speech Bubble", h,
      {p("b", "M2.5 3.5h11v7h-5l-3.5 3.5V10.5h-2.5z"), handle(5, 10.5)});
    I(t, "shape-cloud", "shape", "Cloud", h,
      {p("b", "M4.6 12.4a2.5 2.5 0 0 1 .3-4.9 3.4 3.4 0 0 1 6.5-1 2.9 2.9 0 0 1 .5 5.9z"),
       handle(4.9, 7.5)});
    I(t, "shape-starburst", "shape", "Starburst", h,
      {star("b", 8, 8, 6, 3.4, 8), handle(8, 2)});
    I(t, "shape-seal", "shape", "Badge Seal", h,
      {star("b", 8, 8, 6, 4.8, 12), handle(8, 2)});
    I(t, "shape-ribbon", "shape", "Ribbon Banner", h,
      {p("b", "M2.5 4.5h11v6h-11zM2.5 10.5l2.5 2.5v-2.5zM13.5 10.5 11 13v-2.5z"),
       handle(5, 10.5)});
    I(t, "shape-pennant", "shape", "Pennant", h,
      {pg("b", {3.5, 2.5, 13.5, 5.5, 3.5, 8.5}), l("b", 3.5, 2.5, 3.5, 14),
       handle(13.5, 5.5)});
    I(t, "shape-arch", "shape", "Arch", h,
      {p("b", "M2.5 13.5V8a5.5 5.5 0 0 1 11 0v5.5z"), handle(2.5, 8)});
    I(t, "shape-bevel", "shape", "Bevel", h,
      {pg("b", {5, 2.5, 11, 2.5, 13.5, 5, 13.5, 11, 11, 13.5, 5, 13.5, 2.5, 11, 2.5, 5}),
       handle(5, 2.5)});
}

} // namespace icons
