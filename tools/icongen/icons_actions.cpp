// Panel actions (§11.3, §11.4) and the members of every `radio` run.
//
// act- icons are shared across panels on purpose: the panel supplies the noun,
// so a 20px New button does not need a layer, a style, a swatch and a scheme
// drawn four different ways. See UI-SPEC §11.4.
//
// mode- icons are the members of a `radio` run, and a run is a choice between
// siblings: each member has to be distinguishable from the others beside it at
// 16px, which is why they are drawn as a family rather than borrowed.
#include "Icons.h"

namespace icons {
namespace {
using E = std::vector<std::string>;
void A(Table& t, const char* name, const char* label, const char* hint, E els)
{
    t.push_back({name, "act", label, hint, std::move(els)});
}
void M(Table& t, const char* name, const char* label, const char* hint, E els)
{
    t.push_back({name, "mode", label, hint, std::move(els)});
}
// A short stroked stroke-sample for the cap, join and alignment families.
std::string stub(const std::string& cls, const std::string& mod)
{
    return p(cls, "M3.5 11 8 4.5l4.5 6.5", STROKE(2.8) + " " + mod);
}
std::string rowItem(const std::string& cls, double y) { return r(cls, 4.5, y, 9, 2.2); }
} // namespace

void addActions(Table& t)
{
    // ------------------------------------------------- Create with AI ---
    // The menu bar's right-hand button (JAN-994). Sparkles, because that is
    // the mark people already read as "AI" in every other application, and
    // a mark that has to be explained is not doing an icon's job.
    A(t, "act-create-with-ai", "Create with AI",
      "Describe a page and have an AI lay it out as editable frames.",
      {star("af", 6.6, 9.4, 6.0, 2.0, 4), star("bf", 12.5, 3.6, 2.9, 1.0, 4),
       star("af", 13, 13, 1.9, 0.7, 4)});

    // --------------------------------------------------- generic CRUD run ---
    A(t, "act-new", "New", "Add a new item to this panel.",
      {rowItem("b", 2.5), rowItem("b", 6.4), plus("a", 8, 11.9, 2.2)});

    A(t, "act-new-master", "New Master Page", "Add a master page.",
      {r("b", 2.5, 2.5, 7, 9, 0.5), l("b", 2.5, 5.5, 9.5, 5.5), plus("a", 12, 11.5, 2.2)});

    A(t, "act-duplicate", "Duplicate", "Make a copy of the selected item.",
      {r("b", 1.6, 1.6, 8, 9, 0.5), r("af", 6.4, 5.4, 8, 9, 0.5)});

    A(t, "act-delete", "Delete", "Remove the selected item.",
      {rowItem("b", 3), rowItem("b", 6.9),
       p("a", "M4.8 10.8 9.2 14.4M9.2 10.8 4.8 14.4")});

    A(t, "act-edit", "Edit", "Change the selected item.",
      {rowItem("b", 2.5), rowItem("b", 6.4),
       p("af", "M3.4 14.4 4 11.9l5-5 1.5 1.5-5 5z")});

    A(t, "act-properties", "Properties", "The selected item's full settings.",
      {rowItem("b", 2.5), rowItem("b", 6.4), c("af", 10.4, 11.6, 2.6)});

    A(t, "act-move-up", "Move Up", "Move the item one place up the list.",
      {rowItem("b", 10.5), rowItem("b", 6.6), p("af", "M8 2 11 6H5z")});

    A(t, "act-move-down", "Move Down", "Move the item one place down the list.",
      {rowItem("b", 3.3), rowItem("b", 7.2), p("af", "M8 14 11 10H5z")});

    A(t, "act-merge-down", "Merge Down", "Fold the item into the one below it.",
      {rowItem("b", 2.5), r("af", 4.5, 9.5, 9, 4), p("a", "M8 5.5v3M8 8.5 6.6 7.1M8 8.5l1.4-1.4")});

    A(t, "act-flatten-layers", "Flatten Layers", "Merge the selected layers into one.",
      {rowItem("b", 2.5), rowItem("b", 5.6), r("af", 4.5, 10.8, 9, 3),
       p("a", "M8 8.4v2M6.8 9.3 8 10.5l1.2-1.2")});

    A(t, "act-flatten-all", "Flatten All", "Merge every layer into one.",
      {r("b", 2.5, 1.8, 11, 1.8, 0.4), r("b", 2.5, 4.4, 11, 1.8, 0.4),
       r("b", 2.5, 7.0, 11, 1.8, 0.4), r("af", 2.5, 11.2, 11, 3, 0.5),
       p("a", "M8 9.2v1.6")});

    A(t, "act-apply", "Apply", "Apply the values in this panel.",
      {c("b", 8, 8, 6), tick("a")});

    A(t, "act-reset", "Reset", "Put the values back to what they were.",
      {p("b", "M12.4 8.4A5.4 5.4 0 1 1 7.4 2.9"), p("af", "M9.6 1 5 1.8l1 4.6z")});

    A(t, "act-remove", "Remove", "Take the setting off the selection.",
      {c("b", 8, 8, 6), minus("a", 8, 8, 3)});

    A(t, "act-none", "None", "No colour at all, not white.",
      {r("b", 2.5, 2.5, 11, 11, 0.5), l("a", 3.4, 12.6, 12.6, 3.4)});

    A(t, "act-insert", "Insert", "Put the selected asset on the page.",
      {r("b", 7.5, 2.5, 6.9, 11, 0.5), p("af", "M5.6 8 2.6 6v4z"), l("a", 2.6, 8, 7.5, 8)});

    // ------------------------------------------------------- panel-specific ---
    A(t, "act-page-manager", "Page Manager", "Insert and delete pages in bulk.",
      {r("b", 1.6, 3.5, 5, 9, 0.5), r("b", 6.6, 3.5, 5, 9, 0.5),
       plus("a", 13.2, 5.8, 1.6), minus("a", 13.2, 10.6, 1.8)});

    A(t, "act-edit-all-layers", "Edit All Layers", "Let a selection cross layers.",
      {r("b", 2.5, 2.5, 11, 2.6, 0.5), r("b", 2.5, 6.7, 11, 2.6, 0.5),
       r("b", 2.5, 10.9, 11, 2.6, 0.5), l("a", 8, 1.6, 8, 14.4)});

    A(t, "act-move-to-layer", "Move to Layer",
      "Put the selected objects on another layer.",
      {r("b", 1.6, 2.5, 5.5, 4, 0.5), r("af", 8.9, 9.5, 5.5, 4, 0.5),
       p("a", "M4.4 7.5v3.5h4.5M8.9 11 7.6 9.8M8.9 11 7.6 12.2")});

    A(t, "act-check-now", "Check Now", "Run the preflight checks again.",
      {p("b", "M12.4 8.4A5.4 5.4 0 1 1 7.4 2.9"), p("af", "M9.6 1 5 1.8l1 4.6z"),
       p("a", "M6 8.6 7.6 10.2 10.6 6.8")});

    A(t, "act-checks", "Checks", "Which preflight checks run.",
      {l("b", 6.5, 4, 13.5, 4), l("b", 6.5, 8, 13.5, 8), l("b", 6.5, 12, 13.5, 12),
       p("a", "M2.2 3.8 3.3 5 5 2.8M2.2 7.8 3.3 9 5 6.8"), r("b", 1.6, 10.6, 3, 3)});

    A(t, "act-fix", "Fix", "Apply the obvious fix for this issue.",
      {p("b", "M3.4 13.4 2.6 10.6l6-6 2.4 2.4-6 6z"),
       p("af", "M10.4 2.6 14.4 6.6l-1.6 1.6-4-4z")});

    A(t, "act-go-to-object", "Go to Object",
      "Select the object this row is about and scroll it into view.",
      {frame("b"), r("af", 6, 6, 4, 4), p("a", "M2.5 6V2.5H6M13.5 10v3.5H10")});

    A(t, "act-help", "Help on This Issue", "Explain this issue and how to resolve it.",
      {c("b", 8, 8, 6), p("a", "M6.2 6.1a1.9 1.9 0 1 1 2.1 2.6v.9"),
       c("af", 8.3, 11.4, 0.9)});

    A(t, "act-tabs", "Tabs", "Set the paragraph's tab stops.",
      {l("b", 1.6, 11.5, 14.4, 11.5), p("af", "M3.5 7.5h2.6l-1.3 2.4z"),
       p("af", "M8.5 7.5h2.6l-1.3 2.4z"), lines("b", 1.6, 4, {5, 9}, 2.6)});

    A(t, "act-text-style-palette", "Text Style Palette",
      "Every text style, with its based-on chain and list format.",
      {r("b", 1.6, 2.5, 12.8, 11, 0.5), l("b", 6, 2.5, 6, 13.5),
       r("af", 7.5, 4.5, 5, 1.8), r("af", 7.5, 7.5, 5, 1.8), r("af", 7.5, 10.5, 5, 1.8)});

    A(t, "act-update-from-selection", "Update from Selection",
      "Redefine the style from the text that is selected.",
      {r("b", 1.6, 9.5, 12.8, 4, 0.5), p("af", "M8 1.6 11 5.6H5z"),
       l("a", 8, 5.6, 8, 9.5)});

    A(t, "act-update-style", "Update Style",
      "Redefine the object style from this object.",
      {r("b", 2.5, 8.5, 11, 5, 0.5), star("af", 8, 4.4, 2.8, 1.2, 5),
       l("a", 8, 7.2, 8, 8.5)});

    A(t, "act-save-style", "Save Current as Style",
      "Keep this object's appearance as a named style.",
      {p("b", "M2.5 2.5h8.5l2.5 2.5v9h-11z"), star("af", 8, 9.5, 2.8, 1.2, 5)});

    A(t, "act-save-shape", "Save as Shape",
      "Keep this outline as a reusable Smart Shape.",
      {p("b", "M2.5 2.5h8.5l2.5 2.5v9h-11z"), p("af", "M8 6.4 11.4 9 8 11.6 4.6 9z")});

    A(t, "act-clear-style", "Clear Style",
      "Drop the named style and keep the object's own appearance.",
      {r("b", 1.6, 1.6, 9, 9, 0.5), star("b", 6.1, 6.1, 2.6, 1.1, 5),
       p("a", "M9.4 9.4 14.4 14.4M14.4 9.4 9.4 14.4")});

    A(t, "act-apply-scheme", "Apply to From-Scratch Publication",
      "Give a publication built by hand the scheme's colour slots.",
      {r("bf", 1.6, 2.5, 2.4, 5), r("bf", 4.8, 2.5, 2.4, 5), r("af", 8, 2.5, 2.4, 5),
       r("b", 1.6, 9.5, 12.8, 4, 0.5), p("a", "M6 11.5h4")});

    A(t, "act-apply-to-fill", "Apply to Fill", "Put this swatch on the object's fill.",
      {r("af", 3.5, 3.5, 9, 9), r("b", 3.5, 3.5, 9, 9)});

    A(t, "act-apply-to-line", "Apply to Line", "Put this swatch on the object's line.",
      {r("a", 3.5, 3.5, 9, 9, 0, STROKE(2.6)),
       r("b", 2.2, 2.2, 11.6, 11.6, 0, DASH)});

    A(t, "act-add-to-palette", "Add to Palette",
      "Keep this colour in the publication palette.",
      {r("bf", 1.6, 4, 5, 8), r("b", 1.6, 4, 5, 8), plus("a", 11, 8, 2.4)});

    A(t, "act-add-used-colours", "Add Used Colours",
      "Collect every colour in the publication into the palette.",
      {r("bf", 1.6, 2.5, 3.4, 3.4), r("bf", 1.6, 6.3, 3.4, 3.4),
       r("bf", 1.6, 10.1, 3.4, 3.4), p("a", "M6 8h3.4M9.4 8 8.2 6.8M9.4 8l-1.2 1.2"),
       r("af", 10.6, 6.3, 3.8, 3.4)});

    A(t, "act-replace-colour", "Replace Colour",
      "Swap one colour for another throughout the publication.",
      {r("bf", 1.6, 4, 4.4, 8), r("af", 10, 4, 4.4, 8),
       p("a", "M7.2 6.6h1.6M8.8 6.6 7.8 5.6M8.8 6.6 7.8 7.6"),
       p("a", "M8.8 9.4H7.2M7.2 9.4 8.2 8.4M7.2 9.4 8.2 10.4")});

    // The eyedropper. A screen with a drop on it rather than a pipette: at
    // 16px a pipette is a diagonal sliver, and *where* the colour comes from is
    // the whole point of this one.
    A(t, "act-pick-from-screen", "Pick from Screen",
      "Sample a colour from anywhere on the screen.",
      {r("b", 1.5, 2.5, 13, 9, 0.5), r("b", 7.5, 11.5, 1, 1.5),
       l("b", 5.5, 13.5, 10.5, 13.5),
       p("af", "M8 4.6c1.6 2 2.4 3.3 2.4 4.1a2.4 2.4 0 0 1-4.8 0c0-.8.8-2.1 2.4-4.1z")});

    A(t, "act-substitutions", "Substitutions",
      "The fonts this publication names that are not installed.",
      {p("b", "M2.4 11.5 5.4 3.5l3 8"), l("b", 3.4, 9, 7.4, 9),
       p("a", "M11.5 3.5v5.4"), c("af", 11.5, 11.6, 1)});

    A(t, "act-swap-all", "Swap All Instances",
      "Replace one typeface with another everywhere it is used.",
      {p("b", "M1.9 9.5 3.9 4.5l2 5"), l("b", 2.6, 8, 5.2, 8),
       p("b", "M9.4 13.4 11.4 8.4l2 5"), l("b", 10.1, 11.9, 12.7, 11.9),
       p("a", "M6.6 6.4h3.4M10 6.4 8.8 5.2M10 6.4 8.8 7.6")});

    A(t, "act-contiguous", "Contiguous",
      "Fill only the region the click is in, not every matching colour.",
      {frame("b"), r("af", 3.5, 3.5, 4, 9), l("b", 9.5, 2.5, 9.5, 13.5)});

    A(t, "act-anti-alias", "Anti-alias",
      "Soften the edge of a fill, so it does not leave a stair-stepped ring.",
      {frame("b"), p("af", "M3.5 12.5 12.5 3.5v9z"), l("a", 3.5, 12.5, 12.5, 3.5)});

    A(t, "act-include-page", "Include Page",
      "Align and distribute against the page edges, not the end objects.",
      {frame("b"), r("af", 3.5, 6.5, 3, 3), r("af", 9.5, 6.5, 3, 3)});

    A(t, "act-embed", "Embed", "Store the picture inside the publication.",
      {p("b", "M2.5 2.5h8.5l2.5 2.5v9h-11z"),
       p("bf", "M4 11.5 6 8.9l1.5 1.8 1.1-1.3 1.4 2.1z")});

    A(t, "act-extract", "Extract", "Write the embedded picture back out to a file.",
      {r("b", 1.6, 2.5, 9.5, 7, 0.5), p("bf", "M2.6 8.5 4.6 6l1.6 1.9 1-1.2 1.6 2.3z"),
       p("af", "M6.4 11h3.2L8 13.4z"), l("a", 8, 13.4, 8, 14.4)});

    A(t, "act-report", "Report",
      "The embedded and linked picture report for this publication.",
      {pageFolded("b"), lines("a", 5, 7.5, {5, 5, 3}, 2.2)});

    A(t, "act-browse", "Browse", "Add a pack or a folder to the browser.",
      {p("b", "M1.6 4.5h5l1.4 2h6.4v7.4H1.6z"), c("af", 10.4, 10, 2.4),
       l("a", 12.2, 11.8, 14.2, 13.8)});

    A(t, "act-add-to-my-designs", "Add to My Designs",
      "Keep this design for use in every publication.",
      {r("b", 2.5, 2.5, 8, 8, 0.5), star("af", 11.6, 11.6, 2.8, 1.2, 5),
       l("a", 2.5, 13.5, 8, 13.5)});

    A(t, "act-add-to-publication", "Add to This Publication",
      "Keep this design for this publication only.",
      {page("b"), plus("a", 8, 8, 2.6)});

    A(t, "act-add-your-own", "Add Your Own",
      "Put one of your own designs into the gallery.",
      {r("b", 1.6, 3.5, 9.5, 9.5, 0.5), p("bf", "M2.6 11.5 5 8.4l1.8 2.2 1.3-1.5 1.6 2.4z"),
       plus("a", 12.6, 4.4, 1.8)});

    A(t, "act-do-it", "Do It", "Run the command this topic describes.",
      {c("b", 8, 8, 6), p("af", "M6.4 5.2 11.2 8l-4.8 2.8z")});

    // The Templates panel's two (JAN-1018): five chips over a bar is the
    // company's own scheme, and a page with a corner star is a new one made
    // from a template.
    A(t, "act-theme-colours", "Theme Colours", "Set the company colours new publications start in.",
      {r("af", 1.6, 2.5, 2.4, 5), r("bf", 4.3, 2.5, 2.4, 5), r("af", 7, 2.5, 2.4, 5),
       r("bf", 9.7, 2.5, 2.4, 5), r("af", 12.4, 2.5, 2, 5), r("b", 1.6, 9.5, 12.8, 4, 0.5)});

    A(t, "act-start-from-this-template", "Start from This Template",
      "Make a new, unsaved publication from the template.",
      {r("b", 2.5, 1.6, 9, 12.8, 0.5), r("bf", 4.2, 3.4, 5.6, 3.2), l("b", 4.2, 9, 9.8, 9),
       star("af", 12.6, 12.6, 2.4, 1.1, 5)});

    // ---------------------------------------------- the rail overlays' chrome ---
    // §16.7's three browsers open over the canvas rather than in the Studio
    // dock, so each has a title bar of its own with these two on it. They are
    // not panel controls — the spec derives those from a label — which is why
    // they are here rather than falling out of §11.4's rule.
    A(t, "act-pin", "Pin", "Keep this browser open after inserting.",
      {c("b", 8, 4.6, 3.2), l("a", 8, 7.8, 8, 14.2)});

    A(t, "act-close", "Close", "Close this browser.", {cross("b")});

    // ------------------------------------------------- a dock group's chrome ---
    // §12.1's Floating and §12.3's collapse, as buttons on a Studio group's
    // own title bar. Same reasoning as the two above: not panel controls, so
    // the spec's label-derived run does not produce them.
    //
    // The chevron reads the state it would take you to — `^` to shrink while
    // the section is open, `v` to expand while it is shrunk — so the pair is
    // one button in one place rather than a control that vanishes along with
    // what it hid (JAN-270).
    A(t, "act-float", "Float", "Float this panel over the page.",
      {r("b", 1.5, 4.5, 9, 9), l("b", 1.5, 7, 10.5, 7),
       p("a", "M9 7.5 14.5 2M10.5 1.5h4v4")});

    A(t, "act-dock", "Dock", "Put this panel back in the Studio.",
      {r("b", 1.5, 1.5, 13, 13, 1), r("af", 9.5, 1.5, 5, 13)});

    A(t, "act-collapse", "Collapse", "Shrink this section to its tab strip.",
      {p("b", "M3.5 10 8 5.5 12.5 10")});

    A(t, "act-expand", "Expand", "Open this section again.",
      {p("b", "M3.5 6 8 10.5 12.5 6")});

    // JAN-504's pair: send this whole group to the other side of the window.
    // Jan asked for them as `<` and `>` and that is what the accent is, but a
    // bare chevron is not enough on its own — it would be the collapse chevron
    // above turned on its side, sitting two buttons along from it on the same
    // bar, which is the identical-silhouette trap docs/ICONS.md §6 says lint
    // cannot catch. So the base tone is the **wall the block is going to**: a
    // filled bar down the destination edge, which is also what makes the icon
    // read in high contrast once the accent is dropped.
    A(t, "act-send-left", "Move to the Left",
      "Move this section to the left of the window.",
      {r("bf", 2, 2, 2, 12), p("a", "M12.5 3.5 7.5 8 12.5 12.5")});

    A(t, "act-send-right", "Move to the Right",
      "Move this section to the right of the window.",
      {r("bf", 12, 2, 2, 12), p("a", "M3.5 3.5 8.5 8 3.5 12.5")});

    A(t, "act-open-user-guide", "Open User Guide", "Open the full user guide.",
      {p("b", "M8 4.4C6.4 2.6 3.9 2.4 1.6 3v9.4c2.3-.6 4.8-.4 6.4 1.4"),
       p("b", "M8 4.4c1.6-1.8 4.1-2 6.4-1.4V12.4c-2.3-.6-4.8-.4-6.4 1.4"),
       l("a", 8, 4.4, 8, 13.8)});

    A(t, "act-open-in-story-editor", "Open in Story Editor",
      "The whole story as flowing text, in §14.5's own window.",
      {r("b", 1.6, 2.5, 8.5, 11, 0.5), l("b", 3.6, 5.4, 8.1, 5.4),
       l("b", 3.6, 8, 8.1, 8), l("b", 3.6, 10.6, 6.4, 10.6),
       p("a", "M10.6 8h3.8M12.4 6.2 14.4 8l-2 1.8")});

    A(t, "act-resource-manager", "Resource Manager",
      "The pictures and fonts this publication uses.",
      {r("b", 1.6, 2.5, 12.8, 11, 0.5), l("b", 1.6, 5.5, 14.4, 5.5),
       r("af", 3.5, 7.5, 3.4, 3.4), lines("b", 8.5, 8.5, {4, 4}, 2.2)});

    A(t, "act-anchor-properties", "Anchor Properties",
      "How the anchored object sits relative to its anchor.",
      {p("b", "M8 5.5v8M4 10.5a4 4 0 0 0 8 0"), c("b", 8, 3.5, 1.8),
       r("af", 10.5, 1.6, 3.9, 3.9, 0.5)});

    A(t, "act-merge-fields", "Merge Fields",
      "The data-source fields this repeating area uses.",
      {r("b", 1.6, 3.5, 12.8, 9, 0.5), l("b", 1.6, 6.5, 14.4, 6.5),
       l("b", 8, 6.5, 8, 12.5), r("af", 2.6, 8, 4.4, 1.8),
       r("af", 9, 8, 4.4, 1.8)});

    A(t, "act-flow-prev", "Previous Frame", "Go to the frame the story flows from.",
      {r("b", 6.5, 2.5, 7.9, 11, 0.5), p("af", "M4.4 8 1.6 6v4z"),
       l("a", 1.6, 8, 6.5, 8)});

    A(t, "act-flow-next", "Next Frame", "Go to the frame the story flows into.",
      {r("b", 1.6, 2.5, 7.9, 11, 0.5), p("af", "M11.6 8 14.4 6v4z"),
       l("a", 9.5, 8, 14.4, 8)});

    // ----------------------------------------------------- selection modes ---
    M(t, "mode-select-replace", "Replace Selection",
      "Start a new selection.",
      {r("b", 2.5, 2.5, 7, 7, 0.5, DASH), r("af", 6.5, 6.5, 7, 7, 0.5)});
    M(t, "mode-select-add", "Add to Selection", "Add what you pick to the selection.",
      {r("bf", 2.5, 2.5, 7, 7), r("b", 2.5, 2.5, 7, 7), plus("a", 11.5, 11.5, 2.2)});
    M(t, "mode-select-subtract", "Subtract from Selection",
      "Take what you pick out of the selection.",
      {r("bf", 2.5, 2.5, 7, 7), r("b", 2.5, 2.5, 7, 7), minus("a", 11.5, 11.5, 2.4)});
    M(t, "mode-select-intersect", "Intersect with Selection",
      "Keep only what you pick that is already selected.",
      {r("b", 2.5, 2.5, 7.5, 7.5), r("b", 6, 6, 7.5, 7.5), r("af", 6, 6, 4, 4)});

    // --------------------------------------------------------- link states ---
    M(t, "mode-embedded", "Embedded", "The picture is stored in the publication.",
      {r("b", 2.5, 2.5, 11, 11, 0.5), p("af", "M4.5 11.5 6.9 8.4l1.8 2.2 1.3-1.5 1.6 2.4z"),
       r("af", 4.5, 4.5, 2.4, 2.4)});
    M(t, "mode-linked", "Linked", "The picture stays in its own file.",
      {r("b", 1.6, 2.5, 9.5, 9.5, 0.5), p("af", "M2.6 11.5 5 8.4l1.8 2.2 1.3-1.5 1.6 2.4z"),
       p("a", "M11.4 6.6a2 2 0 0 1 2.8 2.8l-.8.8")});

    // --------------------------------------------------------- crop modes ---
    M(t, "mode-crop-frame", "Crop Frame", "Resize the frame and clip the picture.",
      {r("a", 3.5, 3.5, 9, 9), p("bf", "M4.5 11.5 6.9 8.4l1.8 2.2 1.3-1.5 1.6 2.4z"),
       r("af", 2.2, 2.2, 2.6, 2.6)});
    M(t, "mode-crop-content", "Crop Content", "Move the picture inside a fixed frame.",
      {r("b", 3.5, 3.5, 9, 9), p("af", "M4.5 11.5 6.9 8.4l1.8 2.2 1.3-1.5 1.6 2.4z"),
       p("a", "M6.4 6.4 9.6 6.4M9.6 6.4 8.6 5.4M9.6 6.4 8.6 7.4")});

    // ------------------------------------------------------ segment types ---
    M(t, "mode-seg-straight", "Straight Segment", "A straight line between two nodes.",
      {l("b", 2.5, 11.5, 13.5, 4.5), r("af", 1.3, 10.3, 2.4, 2.4),
       r("af", 12.3, 3.3, 2.4, 2.4)});
    M(t, "mode-seg-bezier", "Bézier Segment", "A curve with two control handles.",
      {p("b", "M2.5 11.5C2.5 4.5 13.5 11.5 13.5 4.5"), l("a", 2.5, 11.5, 2.5, 7),
       l("a", 13.5, 4.5, 13.5, 9), r("af", 1.3, 10.3, 2.4, 2.4),
       r("af", 12.3, 3.3, 2.4, 2.4)});
    M(t, "mode-seg-smooth", "Smooth Segment", "A curve that follows its neighbours.",
      {p("b", "M1.6 11.5C4 6 7 6 9 9s3.6 2 5.4-1"), r("af", 7.8, 7.8, 2.4, 2.4)});
    M(t, "mode-seg-curved", "Curved Segment", "A curved segment rather than a straight one.",
      {p("b", "M2.5 11.5C2.5 5.5 13.5 5.5 13.5 11.5"), r("af", 1.3, 10.3, 2.4, 2.4),
       r("af", 12.3, 10.3, 2.4, 2.4)});

    // --------------------------------------------------------- node types ---
    M(t, "mode-node-sharp", "Sharp Node", "The curve turns a corner at this node.",
      {p("b", "M2.5 12.5 8 4.5l5.5 8"), r("af", 6.8, 3.3, 2.4, 2.4)});
    M(t, "mode-node-smooth", "Smooth Node",
      "The curve runs smoothly through, with handles of different lengths.",
      {p("b", "M1.6 12C4 6 6 5 8 5s3 2.4 6.4 7"), l("a", 4.4, 6.2, 12.4, 4.6),
       r("af", 6.8, 3.8, 2.4, 2.4)});
    M(t, "mode-node-symmetric", "Symmetric Node",
      "The curve runs smoothly through, with handles of equal length.",
      {p("b", "M1.6 12C4 6 6 5 8 5s3 2.4 6.4 7"), l("a", 3.6, 5.6, 12.4, 5.6),
       c("af", 3.6, 5.6, 1.1), c("af", 12.4, 5.6, 1.1), r("af", 6.8, 3.8, 2.4, 2.4)});

    // ---------------------------------------------------- connector types ---
    M(t, "mode-conn-straight", "Straight Connector", "A straight link between shapes.",
      {r("b", 1.6, 1.6, 4, 4), r("b", 10.4, 10.4, 4, 4), l("a", 5.6, 5.6, 10.4, 10.4)});
    M(t, "mode-conn-elbow", "Elbow Connector", "A right-angled link between shapes.",
      {r("b", 1.6, 1.6, 4, 4), r("b", 10.4, 10.4, 4, 4), p("a", "M3.6 5.6v6.8h6.8")});
    M(t, "mode-conn-curved", "Curved Connector", "A curved link between shapes.",
      {r("b", 1.6, 1.6, 4, 4), r("b", 10.4, 10.4, 4, 4),
       p("a", "M3.6 5.6C3.6 10.4 7.6 12.4 10.4 12.4")});

    // ----------------------------------------------------------- path side ---
    M(t, "mode-path-above", "Above the Path", "Set the text on top of the path.",
      {p("b", "M2.5 11C5 5.6 11 5.6 13.5 11", DASH), lines("a", 5, 4, {6}, 2.5)});
    M(t, "mode-path-below", "Below the Path", "Set the text under the path.",
      {p("b", "M2.5 5C5 10.4 11 10.4 13.5 5", DASH), lines("a", 5, 12, {6}, 2.5)});

    // --------------------------------------------- horizontal alignment run ---
    M(t, "mode-halign-left", "Left", "Sit the picture against the frame's left edge.",
      {frame("b"), r("af", 2.5, 5, 5, 6)});
    M(t, "mode-halign-centre", "Centre", "Centre the picture in the frame.",
      {frame("b"), r("af", 5.5, 5, 5, 6)});
    M(t, "mode-halign-right", "Right", "Sit the picture against the frame's right edge.",
      {frame("b"), r("af", 8.5, 5, 5, 6)});

    // ----------------------------------------------- vertical alignment run ---
    M(t, "mode-valign-top", "Top", "Start the content at the top.",
      {frame("b"), r("af", 5, 2.5, 6, 5)});
    M(t, "mode-valign-centre", "Centre", "Centre the content vertically.",
      {frame("b"), r("af", 5, 5.5, 6, 5)});
    M(t, "mode-valign-middle", "Middle", "Sit the picture in the middle of the frame.",
      {frame("b"), r("af", 5, 5.5, 6, 5), l("a", 2.5, 8, 13.5, 8)});
    M(t, "mode-valign-bottom", "Bottom", "Push the content to the bottom.",
      {frame("b"), r("af", 5, 8.5, 6, 5)});
    M(t, "mode-valign-justify", "Justify",
      "Spread the lines to fill the frame from top to bottom.",
      {frame("b"), r("af", 4.5, 3.4, 7, 1.6), r("af", 4.5, 7.2, 7, 1.6),
       r("af", 4.5, 11, 7, 1.6)});

    // ---------------------------------------------------------- line caps ---
    M(t, "mode-cap-butt", "Butt Cap", "The line stops square at its end point.",
      {stub("b", "cap-butt"), c("af", 3.5, 11, 1.1), c("af", 12.5, 11, 1.1)});
    M(t, "mode-cap-round", "Round Cap", "The line ends in a half circle.",
      {stub("b", "cap-round"), c("af", 3.5, 11, 1.1), c("af", 12.5, 11, 1.1)});
    M(t, "mode-cap-square", "Square Cap", "The line ends in a square past its end point.",
      {stub("b", "cap-square"), c("af", 3.5, 11, 1.1),
       c("af", 12.5, 11, 1.1)});

    // --------------------------------------------------------- line joins ---
    M(t, "mode-join-mitre", "Mitre Join", "The corner comes to a point.",
      {stub("b", "join-miter"), c("af", 8, 4.5, 1.2)});
    M(t, "mode-join-round", "Round Join", "The corner is rounded off.",
      {stub("b", "join-round"), c("af", 8, 4.5, 1.2)});
    M(t, "mode-join-bevel", "Bevel Join", "The corner is flattened.",
      {stub("b", "join-bevel"), c("af", 8, 4.5, 1.2)});

    // ---------------------------------------------------- stroke alignment ---
    M(t, "mode-stroke-inside", "Inside", "Draw the line inside the shape's edge.",
      {r("b", 2.5, 4.5, 11, 7, 0.5, DASH), r("a", 3.4, 5.4, 9.2, 5.2, 0, STROKE(1.8))});
    M(t, "mode-stroke-centre", "Centre", "Centre the line on the shape's edge.",
      {r("b", 2.5, 4.5, 11, 7, 0.5, DASH), r("a", 2.5, 4.5, 11, 7, 0, STROKE(1.8))});
    M(t, "mode-stroke-outside", "Outside", "Draw the line outside the shape's edge.",
      {r("b", 2.5, 4.5, 11, 7, 0.5, DASH), r("a", 1.6, 3.6, 12.8, 8.8, 0, STROKE(1.8))});
}

} // namespace icons
