// Table (§9.13), Chart (§9.14), Calendar (§9.15), Picture and Picture Frame
// (§9.16, §9.17) and QR Code (§9.20).
#include "Icons.h"

namespace icons {
namespace {
using E = std::vector<std::string>;
void I(Table& t, const char* name, const char* cat, const char* label, const char* hint, E els)
{
    t.push_back({name, cat, label, hint, std::move(els)});
}
// A 3x3 table outline: the base tone for every tbl- icon.
std::string tableGrid(const std::string& cls = "b")
{
    return frame(cls) + l(cls, 2.5, 6.2, 13.5, 6.2) + l(cls, 2.5, 9.8, 13.5, 9.8)
         + l(cls, 6.2, 2.5, 6.2, 13.5) + l(cls, 9.8, 2.5, 9.8, 13.5);
}
std::string band(const std::string& cls, double y, double h) { return r(cls, 2.5, y, 11, h); }
std::string col(const std::string& cls, double x, double w) { return r(cls, x, 2.5, w, 11); }
} // namespace

void addContent(Table& t)
{
    // --------------------------------------------------------------- tbl- ---
    I(t, "tbl-row-above", "tbl", "Insert Rows Above", "Put new rows above the selection.",
      {tableGrid(), band("af", 2.5, 3.7)});

    I(t, "tbl-row-below", "tbl", "Insert Rows Below", "Put new rows below the selection.",
      {tableGrid(), band("af", 9.8, 3.7)});

    I(t, "tbl-col-left", "tbl", "Insert Columns Left",
      "Put new columns left of the selection.",
      {tableGrid(), col("af", 2.5, 3.7)});

    I(t, "tbl-col-right", "tbl", "Insert Columns Right",
      "Put new columns right of the selection.",
      {tableGrid(), col("af", 9.8, 3.7)});

    I(t, "tbl-delete-rows", "tbl", "Delete Rows", "Remove the selected rows.",
      {frame(), l("b", 2.5, 6.2, 13.5, 6.2), l("b", 2.5, 9.8, 13.5, 9.8),
       p("a", "M5 6.9 10.9 9.1M10.9 6.9 5 9.1")});

    I(t, "tbl-delete-columns", "tbl", "Delete Columns", "Remove the selected columns.",
      {frame(), l("b", 6.2, 2.5, 6.2, 13.5), l("b", 9.8, 2.5, 9.8, 13.5),
       p("a", "M6.9 5 9.1 10.9M9.1 5 6.9 10.9")});

    I(t, "tbl-merge-cells", "tbl", "Merge Cells", "Make one cell of the selection.",
      {frame(), l("b", 2.5, 9.8, 13.5, 9.8), l("b", 9.8, 2.5, 9.8, 13.5),
       p("af", "M2.5 2.5h7.3v7.3H2.5z")});

    I(t, "tbl-split-cells", "tbl", "Split Cells", "Divide the cell into several.",
      {frame(), p("a", "M8 2.5v11M2.5 8h11"), r("b", 2.5, 2.5, 5.5, 5.5)});

    I(t, "tbl-distribute-rows-evenly", "tbl", "Distribute Rows Evenly",
      "Give every selected row the same height.",
      {frame(), l("b", 2.5, 6.2, 13.5, 6.2), l("b", 2.5, 9.8, 13.5, 9.8),
       p("af", "M12 3.6h1.1v1.6H12zM12 7.3h1.1v1.6H12zM12 10.9h1.1v1.6H12z")});

    I(t, "tbl-distribute-columns-evenly", "tbl", "Distribute Columns Evenly",
      "Give every selected column the same width.",
      {frame(), l("b", 6.2, 2.5, 6.2, 13.5), l("b", 9.8, 2.5, 9.8, 13.5),
       p("af", "M3.6 12h1.6v1.1H3.6zM7.3 12h1.6v1.1H7.3zM10.9 12h1.6v1.1h-1.6z")});

    I(t, "tbl-autofit-to-contents", "tbl", "AutoFit to Contents",
      "Size the rows and columns to what is in them.",
      {frame(), l("b", 7, 2.5, 7, 13.5), p("a", "M4 8h2M2.8 8 3.8 7M2.8 8 3.8 9"),
       p("a", "M9.5 8h3.7M14.2 8 13.2 7M14.2 8 13.2 9")});

    I(t, "tbl-cell-border", "tbl", "Cell Border", "Rule the cell's edges.",
      {r("a", 2.5, 2.5, 11, 11, 0, STROKE(2.4)), l("b", 2.5, 8, 13.5, 8, DASH),
       l("b", 8, 2.5, 8, 13.5, DASH)});

    I(t, "tbl-insert-function", "tbl", "Insert Function",
      "Sum, average, count — the spreadsheet functions.",
      {p("b", "M4.5 3.5h7l-4 4.5 4 4.5h-7"), p("af", "M11.2 8.9h3v1.2h-3z"),
       p("af", "M12.1 7.4h1.2v4h-1.2z")});

    I(t, "tbl-recalculate", "tbl", "Recalculate", "Work the formulas out again.",
      {p("b", "M12.4 8.4A5.4 5.4 0 1 1 7.4 2.9"), p("af", "M9.6 1 5 1.8l1 4.6z"),
       p("a", "M5.8 9.2h4.4")});

    I(t, "tbl-sort", "tbl", "Sort", "Sort the table's rows on up to three keys.",
      {l("b", 7, 3.5, 13.5, 3.5), l("b", 7, 8, 12, 8), l("b", 7, 12.5, 10.5, 12.5),
       p("af", "M4 2.5 5.8 5.5H2.2z"), l("a", 4, 5.5, 4, 13.5)});

    I(t, "tbl-save-format", "tbl", "Save Format",
      "Keep this table's look as a named AutoFormat.",
      {frame(), band("af", 2.5, 3.7), l("b", 2.5, 9.8, 13.5, 9.8),
       p("a", "M10.6 12.4 12 13.8l2.4-2.8")});

    I(t, "tbl-table-formats", "tbl", "Table Formats",
      "The preset AutoFormats, and the ones you have saved.",
      {r("b", 1.6, 2.5, 6, 11, 0.5), r("b", 8.4, 2.5, 6, 11, 0.5),
       r("af", 1.6, 2.5, 6, 3), r("af", 8.4, 2.5, 6, 3)});

    I(t, "tbl-convert-table-to-text", "tbl", "Convert Table to Text",
      "Turn the cells back into delimited text.",
      {r("af", 1.6, 3.5, 5.5, 9), l("b", 1.6, 8, 7.1, 8), l("b", 4.4, 3.5, 4.4, 12.5),
       r("b", 8.9, 3.5, 5.5, 9, 0.5), lines("b", 9.9, 6, {3.5, 3.5}, 2.5)});

    // --------------------------------------------------------------- cht- ---
    I(t, "cht-rows", "cht", "Series in Rows",
      "Read each row of the data as one series.",
      {frame(), band("af", 2.5, 3.7), l("b", 2.5, 9.8, 13.5, 9.8)});

    I(t, "cht-columns", "cht", "Series in Columns",
      "Read each column of the data as one series.",
      {frame(), col("af", 2.5, 3.7), l("b", 9.8, 2.5, 9.8, 13.5)});

    I(t, "cht-first-row-is-header", "cht", "First Row is Header",
      "Treat the top row as the series names.",
      {frame(), band("af", 2.5, 3.7), lines("b", 4, 8.4, {8, 8}, 2.8)});

    I(t, "cht-first-column-is-header", "cht", "First Column is Header",
      "Treat the left column as the category names.",
      {frame(), col("af", 2.5, 3.7), l("b", 8.4, 2.5, 8.4, 13.5),
       l("b", 11.2, 2.5, 11.2, 13.5)});

    I(t, "cht-legend", "cht", "Legend", "Show the key naming each series.",
      {p("b", "M1.6 2.5v9h9"), r("bf", 3, 7, 2, 4), r("bf", 6, 5, 2, 6),
       r("af", 10.4, 3.5, 4, 1.6), r("af", 10.4, 6.5, 4, 1.6)});

    I(t, "cht-data-labels", "cht", "Data Labels", "Print each value on the chart.",
      {p("b", "M2.5 2.5v11h11"), r("bf", 4.5, 8.5, 2.4, 4), r("bf", 8.5, 6.5, 2.4, 6),
       r("af", 4.2, 5.5, 3, 2), r("af", 8.2, 3.5, 3, 2)});

    I(t, "cht-gridlines", "cht", "Gridlines", "Rule the plot area.",
      {p("b", "M2.5 2.5v11h11"), l("a", 4.5, 3.5, 13.5, 3.5, DASH),
       l("a", 4.5, 7, 13.5, 7, DASH), l("a", 4.5, 10.5, 13.5, 10.5, DASH),
       r("bf", 6, 5, 2.4, 7.5)});

    I(t, "cht-axis-titles", "cht", "Axis Titles", "Name each axis.",
      {p("b", "M4.5 1.6v11h11"), r("af", 1.6, 4, 1.6, 5), r("af", 7, 13.4, 5, 1.6),
       r("bf", 6.5, 7, 2.4, 5.5)});

    // --------------------------------------------------------------- cal- ---
    I(t, "cal-month-to-view", "cal", "Month to View",
      "One month across the whole calendar.",
      {r("b", 2.5, 3.5, 11, 10, 0.5), r("af", 2.5, 3.5, 11, 2.5),
       l("b", 2.5, 9, 13.5, 9), l("b", 6.2, 6, 6.2, 13.5), l("b", 9.8, 6, 9.8, 13.5)});

    I(t, "cal-week-to-view", "cal", "Week to View", "One week at a time.",
      {r("b", 2.5, 3.5, 11, 10, 0.5), r("af", 2.5, 3.5, 11, 2.5),
       l("b", 2.5, 9.5, 13.5, 9.5)});

    I(t, "cal-year-to-view", "cal", "Year to View",
      "Twelve monthly calendars on one page.",
      {r("b", 1.6, 2.5, 12.8, 11, 0.5), l("b", 1.6, 5.5, 14.4, 5.5),
       c("af", 4, 8, 1), c("af", 7, 8, 1), c("af", 10, 8, 1), c("af", 13, 8, 1),
       c("af", 4, 11.2, 1), c("af", 7, 11.2, 1), c("af", 10, 11.2, 1),
       c("af", 13, 11.2, 1)});

    I(t, "cal-show-week-numbers", "cal", "Show Week Numbers",
      "Number the weeks down the side.",
      {r("b", 2.5, 3.5, 11, 10, 0.5), col("af", 2.5, 2.6),
       l("b", 2.5, 6, 13.5, 6), l("b", 2.5, 9.8, 13.5, 9.8)});

    I(t, "cal-show-adjacent-months", "cal", "Show Adjacent Months",
      "Fill the first and last rows from the months either side.",
      {r("b", 2.5, 3.5, 11, 10, 0.5), l("b", 2.5, 6.8, 13.5, 6.8),
       l("b", 2.5, 10.2, 13.5, 10.2), p("af", "M2.5 3.5h4.4v3.3H2.5zM9.1 10.2h4.4v3.3H9.1z")});

    I(t, "cal-show-public-holidays", "cal", "Show Public Holidays",
      "Mark the public holidays for a region.",
      {r("b", 2.5, 3.5, 11, 10, 0.5), l("b", 2.5, 6.5, 13.5, 6.5),
       star("af", 10.5, 10, 2.6, 1.1, 5)});

    I(t, "cal-show-personal-events", "cal", "Show Personal Events",
      "Show birthdays, anniversaries and the rest.",
      {r("b", 2.5, 3.5, 11, 10, 0.5), l("b", 2.5, 6.5, 13.5, 6.5),
       c("af", 6, 10, 1.4), c("af", 10, 10, 1.4)});

    I(t, "cal-calendar-events", "cal", "Calendar Events",
      "Add, edit and import the events the calendar shows.",
      {r("b", 2.5, 3.5, 11, 10, 0.5), r("af", 2.5, 3.5, 11, 2.5),
       lines("b", 4.5, 8.5, {7, 7}, 2.5), c("af", 3.4, 8.5, 0.9),
       c("af", 3.4, 11, 0.9)});

    I(t, "cal-edit-calendar", "cal", "Edit Calendar",
      "Month, year, layout and events for this calendar.",
      {r("b", 1.6, 2.5, 9.5, 9.5, 0.5), r("af", 1.6, 2.5, 9.5, 2.4),
       p("af", "M7.4 14.4 8 11.9l4-4 1.5 1.5-4 4z")});

    I(t, "cal-event-types", "cal", "Event Types",
      "Business, personal and world events, each with its own colour.",
      {c("bf", 4, 5, 2), c("af", 9.5, 5, 2), c("bf", 4, 10.5, 2),
       c("af", 9.5, 10.5, 2)});

    // --------------------------------------------------------------- pic- ---
    I(t, "pic-frame-properties", "pic", "Frame Properties",
      "How the picture scales and sits inside its frame.",
      {r("b", 1.6, 2.5, 9.5, 9.5, 0.5), p("bf", "M2.6 11 5.4 7.4l2 2.4 1.5-1.8 2.1 3z"),
       c("af", 11.9, 11.9, 2.5)});

    I(t, "pic-picture-from-library", "pic", "Picture from Library",
      "Choose from the shared just a… image library.",
      {r("b", 1.6, 4.5, 9.5, 8.5, 0.5), p("bf", "M2.6 12.1 5 9l2 2.4 1.4-1.6 1.7 2.3z"),
       p("b", "M4.5 4.5V2.5h9.9v9.9h-2")});

    I(t, "pic-replace-picture", "pic", "Replace Picture",
      "Swap in a different picture, keeping the frame.",
      {r("b", 1.6, 3.5, 12.8, 9, 0.5), p("bf", "M2.6 11.5 5 8.4l1.8 2.2 1.3-1.5 1.6 2.4z"),
       p("a", "M9.6 5.6h3.4M13 5.6 11.8 4.4M13 5.6 11.8 6.8")});

    I(t, "pic-relink", "pic", "Relink", "Point the link at the picture's new place.",
      {r("b", 1.6, 2.5, 9.5, 9.5, 0.5), p("bf", "M2.6 11.5 5 8.4l1.8 2.2 1.3-1.5 1.6 2.4z"),
       p("a", "M11.4 13.6a2.6 2.6 0 1 0-2.3-3.8"), p("af", "M8.8 8.4 11.4 9.5 8.8 10.7z")});

    I(t, "pic-pan-within-frame", "pic", "Pan Within Frame",
      "Slide the picture about inside its frame.",
      {r("b", 2.5, 3.5, 11, 9, 0.5), p("bf", "M3.5 11.5 6 8l2 2.4 1.4-1.7 2.1 2.8z"),
       p("a", "M5.4 8H2.9M2.9 8 3.9 7M2.9 8 3.9 9M10.6 8h2.5M13.1 8 12.1 7M13.1 8 12.1 9")});

    I(t, "pic-remove-crop", "pic", "Remove Crop", "Show the whole picture again.",
      {r("b", 1.6, 2.5, 8, 8, 0.5), p("a", "M9.4 9.4 14.4 14.4M14.4 9.4 9.4 14.4")});

    I(t, "pic-greyscale", "pic", "Greyscale", "Drop the picture's colour.",
      {frame(), p("af", "M2.5 2.5h5.5v11H2.5z"), p("bf", "M8 2.5h5.5v11H8z")});

    // The pair of one-click adjustments, drawn as the histogram each of them
    // reads. They are a pair and they must not be a pair that differs only in
    // its accent, so the *bars* say which is which: Auto Levels shows a full
    // spread with the three handles the Levels filter has under it, Auto
    // Contrast shows a range too narrow and the arrows that open it out.
    I(t, "pic-auto-levels", "pic", "Auto Levels",
      "Set the black point, the white point and the midtone from the picture itself.",
      {l("b", 1.6, 11.5, 14.4, 11.5), r("bf", 2.6, 8.5, 1.4, 3), r("bf", 4.8, 5.5, 1.4, 6),
       r("bf", 7, 3.5, 1.4, 8), r("bf", 9.2, 6.5, 1.4, 5), r("bf", 11.4, 9.5, 1.4, 2),
       p("af", "M1.8 12.4h2.2l-1.1 1.9z"), p("af", "M6.9 12.4h2.2l-1.1 1.9z"),
       p("af", "M12 12.4h2.2l-1.1 1.9z")});

    I(t, "pic-auto-contrast", "pic", "Auto Contrast",
      "Stretch the picture's tones so the darkest goes black and the lightest white.",
      {l("b", 1.6, 11.5, 14.4, 11.5), r("bf", 6.3, 8, 1.4, 3.5), r("bf", 8.3, 5.5, 1.4, 6),
       p("a", "M5.2 8.5H2.2M2.2 8.5 3.2 7.5M2.2 8.5 3.2 9.5"),
       p("a", "M10.8 8.5h3M13.8 8.5 12.8 7.5M13.8 8.5 12.8 9.5")});

    I(t, "pic-red-eye", "pic", "Red-eye", "Take the red out of the eyes.",
      {p("b", "M1.6 8c2.1-3 4.3-4.5 6.4-4.5S12.3 5 14.4 8c-2.1 3-4.3 4.5-6.4 4.5S3.7 11 1.6 8z"),
       c("af", 8, 8, 2.2)});

    I(t, "pic-spot-repair", "pic", "Spot Repair", "Paint out a blemish.",
      {r("b", 1.6, 2.5, 9.5, 9.5, 0.5), c("bf", 5, 6, 1.2),
       p("af", "M12.4 6.4c1.3 1.6 2 2.7 2 3.5a2 2 0 0 1-4 0c0-.8.7-1.9 2-3.5z")});

    // An eraser whose stroke leaves a sparkle: the thing brushed over is gone
    // and something was made in its place.
    I(t, "pic-magic-eraser", "pic", "Magic Eraser",
      "Brush over something in the photo and have it filled in.",
      {p("b", "M2.2 10.4 7.6 5l3.4 3.4-5.4 5.4H3.9z"), l("b", 5.2, 7.4, 8.6, 10.8),
       l("b", 6.4, 13.8, 13.8, 13.8),
       p("af", "M12.4 1.6l.5 1.4 1.4.5-1.4.5-.5 1.4-.5-1.4-1.4-.5 1.4-.5z")});

    // A picture with arrows pushing its sides outward: the photograph grows
    // past its edges.
    I(t, "pic-magic-expand", "pic", "Magic Expand",
      "Make the photo bigger past its edges, the new strip filled in.",
      {r("b", 4.6, 3.6, 6.8, 8.8, 0.5), p("b", "M5.4 10.6l1.9-2.2 1.4 1.4 1-1 1 1.6"),
       p("a", "M3.4 8H1.2M2.4 6.8 1.2 8l1.2 1.2"),
       p("a", "M12.6 8h2.2M13.6 6.8 14.8 8l-1.2 1.2")});

    // A small picture and a big one behind it, with a diagonal arrow from
    // the corner of one to the corner of the other: the same photo, bigger.
    I(t, "pic-upscale", "pic", "Upscale",
      "Make the photo two or four times bigger and sharper.",
      {r("b", 1.6, 8.4, 5.6, 5.6, 0.5), r("b", 1.6, 1.6, 12.8, 12.8, 0.5),
       p("a", "M6.4 9.6 12 4M8.6 4H12v3.4")});

    // A photograph's outline, dashed, with a figure lifted up and out of it:
    // the thing in the picture, now a thing of its own.
    I(t, "pic-magic-grab", "pic", "Magic Grab",
      "Click on something in the photo to lift it out as a picture of its own.",
      {r("b", 1.6, 5.6, 8.8, 8.8, 0.5, DASH), c("af", 10.6, 3.6, 1.8),
       p("af", "M7.4 10.6c0-2.4 1.4-3.8 3.2-3.8s3.2 1.4 3.2 3.8z")});

    I(t, "pic-autoflow-pictures", "pic", "AutoFlow Pictures",
      "Fill a run of empty frames with pictures in order.",
      {r("b", 1.6, 1.6, 5.5, 5.5, 0.5), r("b", 8.9, 1.6, 5.5, 5.5, 0.5),
       r("b", 1.6, 8.9, 5.5, 5.5, 0.5), p("af", "M7.1 3.3h1.8l-.9 1.6z"),
       p("af", "M3.4 8.9 2.1 7.1h2.6z")});

    I(t, "pic-save-as-frame-shape", "pic", "Save as Frame Shape",
      "Keep this outline as a reusable picture-frame shape.",
      {p("b", "M2.5 5.5 8 2.5l5.5 3v5L8 13.5l-5.5-3z"),
       p("a", "M10 11.6 11.4 13l2.6-3")});

    I(t, "pic-export-as-picture", "pic", "Export as Picture",
      "Write the selection out as a PNG, JPEG or SVG.",
      {r("b", 1.6, 2.5, 9.5, 8, 0.5), p("bf", "M2.6 9.5 5 6.4l1.8 2.2 1.3-1.5 1.6 2.4z"),
       p("af", "M11.4 9.4h2.9l-1.45 2.4z"), l("a", 12.85, 12.4, 12.85, 14.4)});

    I(t, "pic-cutout", "pic", "Cutout",
      "Brush away the background and keep the subject.",
      {p("b", "M2.5 13.5V9.4A4.4 4.4 0 0 1 11.3 9.4v4.1z"),
       p("a", "M11.6 3.4 14 5.8M14 3.4l-2.4 2.4"), r("b", 2.5, 2.5, 6.4, 4.4, 0.5, DASH)});

    I(t, "pic-photo-filters", "pic", "Photo Filters",
      "Non-destructive adjustments and effects, with masking.",
      {r("b", 1.6, 2.5, 9.5, 9.5, 0.5), p("bf", "M2.6 11.5 5 8.4l1.8 2.2 1.3-1.5 1.6 2.4z"),
       l("a", 13, 3.5, 13, 13.5), c("af", 13, 6.5, 1.5), c("af", 13, 11, 1.5)});

    I(t, "pic-edit-in-paintcanvas", "pic", "Edit in PAINTcanvas",
      "Open the picture in PAINTcanvas and take the saved result back.",
      {r("b", 1.6, 2.5, 9.5, 9.5, 0.5), p("bf", "M2.6 11.5 5 8.4l1.8 2.2 1.3-1.5 1.6 2.4z"),
       p("af", "M13.9 2.1a1.5 1.5 0 0 1 0 2.1l-4 4-2.1-2.1 4-4a1.5 1.5 0 0 1 2.1 0z"),
       p("a", "M7.4 6.5 6.7 9.3l2.8-.7")});

    // ---------------------------------------------------------------- qr- ---
    I(t, "qr-edit-content", "qr", "Edit Content",
      "Choose what the QR code encodes.",
      {r("b", 1.6, 1.6, 4, 4), r("b", 8.4, 1.6, 4, 4), r("b", 1.6, 8.4, 4, 4),
       p("af", "M7.4 14.4 8 11.9l4-4 1.5 1.5-4 4z")});

    I(t, "qr-lock-square", "qr", "Lock Square",
      "Keep the code square, which is what scanners expect.",
      {r("b", 1.6, 4.5, 7, 7, 0.5), p("a", "M11.5 7.2v-1a2 2 0 0 1 4 0v1"),
       r("af", 10.5, 7.2, 4, 3.4, 0.5)});
}

} // namespace icons
