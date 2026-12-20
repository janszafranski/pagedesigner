// Standard (§4), Attributes (§5) and Arrange (§6) toolbars.
//
// Five Attributes-toolbar buttons arm a tool rather than owning a glyph of
// their own, so they reuse the tool's icon -- see UI-SPEC §16.3. That is why
// there are five attr- icons here and thirteen controls in §5.
#include "Icons.h"

namespace icons {
namespace {
using E = std::vector<std::string>;
void I(Table& t, const char* name, const char* cat, const char* label, const char* hint, E els)
{
    t.push_back({name, cat, label, hint, std::move(els)});
}
// The three stacked slabs that mean "stacking order".
std::string slab(const std::string& cls, double y) { return r(cls, 3.5, y, 9, 3, 0.5); }
} // namespace

static void addAttributes(Table& t);
static void addArrange(Table& t);
static void addPublications(Table& t);

void addStandard(Table& t)
{
    I(t, "std-new", "std", "New Publication",
      "Start a new publication from a page setup.",
      {pageFolded("b"), plus("a", 8, 10, 2.2)});

    I(t, "std-open", "std", "Open",
      "Open a publication, a PDF or a PagePlus file.",
      {p("b", "M1.6 4.5h5l1.4 2h6.4v7.4H1.6z"), p("af", "M1.6 13.9 4 8.5h12.4l-2.4 5.4z")});

    I(t, "std-save", "std", "Save", "Save this publication.",
      {p("b", "M2.5 2.5h8.5l2.5 2.5v9h-11z"), r("af", 5, 2.5, 5, 4),
       r("b", 4.5, 9.5, 7, 4.5)});

    I(t, "std-publication-setup", "std", "Publication Setup",
      "Paper size, orientation, bleed, margins and layout guides.",
      {page("b"), l("a", 5.5, 1.5, 5.5, 14.5, DASH), l("a", 10.5, 1.5, 10.5, 14.5, DASH),
       c("af", 11.6, 11.6, 1.8)});

    I(t, "std-preflight", "std", "Preflight Check",
      "Find the problems that would spoil the print or the PDF.",
      {pageFolded("b"), tick("a")});

    I(t, "std-preview", "std", "Print/PDF Preview",
      "See the printer sheet as it will be produced, and impose it.",
      {r("b", 1.6, 3.5, 12.8, 9, 0.5), r("af", 3.5, 5.5, 4, 5),
       l("b", 9, 6, 12.5, 6), l("b", 9, 8, 12.5, 8), l("b", 9, 10, 11, 10)});

    I(t, "std-print", "std", "Print", "Print to a desktop printer.",
      {p("b", "M4.5 6.5v-4h7v4"), r("b", 1.6, 6.5, 12.8, 5, 0.5),
       r("af", 4.5, 9.5, 7, 4)});

    I(t, "std-pdf", "std", "Publish PDF",
      "Write a PDF, including the press-ready PDF/X profiles.",
      {pageFolded("b"), r("af", 4.5, 8.5, 7, 4.5, 0.5)});

    I(t, "std-cut", "std", "Cut", "Cut the selection to the clipboard.",
      {l("b", 4.6, 2.5, 10.4, 10.2), l("b", 11.4, 2.5, 5.6, 10.2),
       c("af", 4.4, 12.2, 1.9), c("af", 11.6, 12.2, 1.9)});

    I(t, "std-copy", "std", "Copy", "Copy the selection to the clipboard.",
      {r("b", 1.6, 1.6, 8, 9.5, 0.5), r("af", 6.4, 4.9, 8, 9.5, 0.5)});

    I(t, "std-paste", "std", "Paste", "Paste from the clipboard.",
      {p("b", "M3.5 3.5h9v11h-9z"), r("b", 5.5, 1.6, 5, 3, 0.5),
       lines("a", 5.5, 8, {5, 5, 3}, 2.2)});

    I(t, "std-format-painter", "std", "Format Painter",
      "Copy formatting from one object or run of text to another.",
      {p("b", "M5.5 7.5V3.5h5v4z"), r("b", 6.5, 1.6, 3, 2), p("af", "M6.5 7.5h3v7h-3z")});

    I(t, "std-undo", "std", "Undo", "Undo the last change.",
      {p("b", "M3.6 8.4A5.4 5.4 0 1 1 8.6 13.6"), p("af", "M1.4 6.4 6 5.6l-1 4.6z")});

    I(t, "std-redo", "std", "Redo", "Redo the change that was undone.",
      {p("b", "M12.4 8.4A5.4 5.4 0 1 0 7.4 13.6"), p("af", "M14.6 6.4 10 5.6l1 4.6z")});

    I(t, "std-zoom-out", "std", "Zoom Out", "Show more of the page, smaller.",
      {c("b", 6.5, 6.5, 4.5), l("b", 9.9, 9.9, 14, 14), minus("a", 6.5, 6.5, 2)});

    I(t, "std-zoom-in", "std", "Zoom In", "Show less of the page, larger.",
      {c("b", 6.5, 6.5, 4.5), l("b", 9.9, 9.9, 14, 14), plus("a", 6.5, 6.5, 2)});

    I(t, "std-fit-page", "std", "Fit Page", "Zoom so the whole page is visible.",
      {frame("b"), r("af", 5.5, 4.5, 5, 7),
       p("a", "M2.5 6V2.5H6M10 13.5h3.5V10")});

    // The guides are the *base* tone here and the cross is the accent, which is
    // the opposite way round from the `guide-show-*` family: those say "show
    // this one kind of guide" and their guide is the accent. This one's subject
    // is the whole set going away at once, so the set is what the silhouette
    // has to carry.
    I(t, "std-clean-design", "std", "Clean Design",
      "Hide the page margins and the guides together, and bring them back.",
      {r("b", 1.6, 1.5, 8, 11, 0.5), l("b", 5.5, 1.5, 5.5, 12.5, DASH),
       l("b", 1.6, 7.5, 9.6, 7.5, DASH),
       p("a", "M9.4 9.4 14.4 14.4M14.4 9.4 9.4 14.4")});

    I(t, "std-studio", "std", "Studio", "Show or hide the Studio panels.",
      {r("b", 1.6, 2.5, 12.8, 11, 0.5), l("b", 9.5, 2.5, 9.5, 13.5),
       r("af", 9.5, 2.5, 4.9, 3.5)});

    I(t, "std-find", "std", "Find and Replace", "Find text, and replace it.",
      {c("b", 7, 7, 4.5), l("b", 10.4, 10.4, 14, 14), l("a", 5, 6, 9, 6),
       l("a", 5, 8.4, 7.4, 8.4)});

    addAttributes(t);
    addArrange(t);
    addPublications(t);
}

static void addAttributes(Table& t)
{

    I(t, "attr-line-colour", "attr", "Line Colour", "Set the line or border colour.",
      {p("b", "M2.5 10.5 10.5 2.5l3 3-8 8z"), r("af", 1.6, 12.4, 12.8, 2)});



    I(t, "attr-filter-effects", "attr", "Filter Effects",
      "Shadow, glow, bevel, emboss, blur, reflection, outline and feather.",
      {r("b", 2.5, 2.5, 8, 8, 0.5), p("af", "M8 8h6.4v6.4H8z", DASH)});

    I(t, "attr-instant-3d", "attr", "Instant 3D",
      "Bevel and lathe the object, and light it.",
      {p("b", "M8 1.6 14.4 5.2v5.6L8 14.4 1.6 10.8V5.2z"),
       p("a", "M1.6 5.2 8 8.8l6.4-3.6M8 8.8v5.6")});



    I(t, "attr-object-style", "attr", "Object Style",
      "Apply a saved cluster of appearance properties.",
      {r("b", 2.5, 2.5, 8, 8, 0.5), star("af", 11.4, 11.4, 3, 1.3, 5)});

    I(t, "attr-text-wrap", "attr", "Text Wrap",
      "Flow text around the object, and edit the wrap outline.",
      {r("bf", 5.5, 5.5, 5, 5), lines("b", 2.5, 2.5, {11, 11}, 11),
       l("b", 2.5, 5.5, 4.5, 5.5), l("b", 11.5, 5.5, 13.5, 5.5),
       l("b", 2.5, 8, 4.5, 8), l("b", 11.5, 8, 13.5, 8),
       l("b", 2.5, 10.5, 4.5, 10.5), l("b", 11.5, 10.5, 13.5, 10.5)});
}

static void addArrange(Table& t)
{
    I(t, "arr-front", "arr", "Bring to Front", "Put the object above everything else.",
      {slab("b", 8.5), slab("b", 11), p("af", "M3.5 2h9v4h-9z")});

    I(t, "arr-forward", "arr", "Forward One", "Move the object up one place.",
      {slab("b", 11), p("af", "M3.5 5h9v4h-9z"), slab("b", 2)});

    I(t, "arr-backward", "arr", "Back One", "Move the object down one place.",
      {slab("b", 2), p("af", "M3.5 5h9v4h-9z"), slab("b", 11)});

    I(t, "arr-back", "arr", "Send to Back", "Put the object below everything else.",
      {slab("b", 2), slab("b", 4.5), p("af", "M3.5 10h9v4h-9z")});

    I(t, "arr-align", "arr", "Align Objects", "Line objects up with each other or the page.",
      {l("b", 2.5, 1.6, 2.5, 14.4), r("af", 4.5, 3, 7, 4), r("af", 4.5, 9, 4.5, 4)});

    I(t, "arr-join", "arr", "Join Outlines",
      "Add, subtract, intersect or exclude the selected outlines.",
      {c("b", 6, 8, 4.4), c("b", 10, 8, 4.4), p("af", "M8 4.1a4.4 4.4 0 0 1 0 7.8 4.4 4.4 0 0 1 0-7.8z")});

    I(t, "arr-group", "arr", "Group", "Treat the selection as one object.",
      {r("b", 2.5, 2.5, 11, 11, 0.5, DASH), r("af", 4, 4, 4, 4), r("af", 8, 8, 4, 4)});

    I(t, "arr-ungroup", "arr", "Ungroup", "Split a group back into its objects.",
      {r("b", 1.6, 1.6, 6, 6, 0.5), r("af", 8.4, 8.4, 6, 6, 0.5)});

    I(t, "arr-lock", "arr", "Lock Object", "Stop the object being moved or changed.",
      {r("b", 3.5, 7.5, 9, 6.5, 1), p("b", "M5.5 7.5V5.6a2.5 2.5 0 0 1 5 0V7.5"),
       c("af", 8, 10.8, 1.5)});

    I(t, "arr-rotate-left", "arr", "Rotate Left", "Turn the object 90° anticlockwise.",
      {p("b", "M12.4 10.4A5.4 5.4 0 1 0 7.4 4.4"), p("af", "M9.6 2.2 5 3l1 4.6z"),
       r("af", 6.5, 9.5, 3, 3)});

    I(t, "arr-rotate-right", "arr", "Rotate Right", "Turn the object 90° clockwise.",
      {p("b", "M3.6 10.4A5.4 5.4 0 1 1 8.6 4.4"), p("af", "M6.4 2.2 11 3l-1 4.6z"),
       r("af", 6.5, 9.5, 3, 3)});

    I(t, "arr-flip-h", "arr", "Flip Horizontal", "Mirror the object left to right.",
      {l("b", 8, 1.6, 8, 14.4, DASH), p("bf", "M1.6 4h5v8h-5z"),
       p("af", "M14.4 4v8h-5z")});

    I(t, "arr-flip-v", "arr", "Flip Vertical", "Mirror the object top to bottom.",
      {l("b", 1.6, 8, 14.4, 8, DASH), p("bf", "M4 1.6h8v5H4z"),
       p("af", "M4 14.4h8v-5z")});
}

// The Publications toolbar (UI-SPEC §6.1). Four icons, and the family is a
// page with something done to it -- which is the right silhouette, because
// every command on that bar is about a whole publication rather than about
// anything on a page. Properties reuses `act-properties`: the bar supplies
// the noun, which is the `act-` convention (docs/ICONS.md).
static void addPublications(Table& t)
{
    I(t, "pub-previous", "pub", "Previous Publication",
      "Bring the publication before this one to the front.",
      {page("b"), arrowLeft("a", 5, 8)});

    I(t, "pub-next", "pub", "Next Publication",
      "Bring the publication after this one to the front.",
      {page("b"), arrowRight("a", 11, 8)});

    I(t, "pub-close", "pub", "Close Publication",
      "Close this publication, asking what to do with unsaved work.",
      {page("b"), cross("a")});

    I(t, "pub-book", "pub", "BookPlus",
      "Several publications as the chapters of one book.",
      {r("b", 2.5, 2.5, 7, 11, 0.5), l("b", 6, 2.5, 6, 13.5),
       p("af", "M11 3.5h3v11h-3z")});
}

} // namespace icons
