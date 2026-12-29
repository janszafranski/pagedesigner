// Text bar (§9.12), Artistic Text and Path Text (§9.9, §9.10) and the Frame
// bar (§9.11).
//
// text-bold, text-italic, text-underline and text-strikethrough are the only
// icons in the set that depict letterforms, and they are drawn as geometry
// rather than set in a font -- docs/ICONS.md §2 rule 8.
#include "Icons.h"

namespace icons {
namespace {
using E = std::vector<std::string>;
void I(Table& t, const char* name, const char* cat, const char* label, const char* hint, E els)
{
    t.push_back({name, cat, label, hint, std::move(els)});
}
// Paragraph rules at the four alignments, as the base tone.
std::string para(const std::string& cls, const std::vector<double>& widths, bool rightEdge,
                 bool centre)
{
    std::string s;
    for (std::size_t i = 0; i < widths.size(); ++i) {
        const double w = widths[i];
        double x = 2.5;
        if (rightEdge) x = 13.5 - w;
        else if (centre) x = 8 - w / 2;
        s += l(cls, x, 3.5 + double(i) * 2.5, x + w, 3.5 + double(i) * 2.5);
    }
    return s;
}
} // namespace

void addText(Table& t)
{
    I(t, "text-bold", "text", "Bold", "Make the selected text bold.",
      {p("bf", "M4.5 2.5h4.2a2.7 2.7 0 0 1 0 5.4h-4.2zM6.4 4.4v1.6h2.3a.8.8 0 0 0 0-1.6z"),
       p("af", "M4.5 7.9h4.9a2.8 2.8 0 0 1 0 5.6h-4.9zM6.4 9.8v1.8h3a.9.9 0 0 0 0-1.8z")});

    I(t, "text-italic", "text", "Italic", "Slant the selected text.",
      {p("bf", "M6 2.5h6.5v1.9H6zM3.5 11.6H10v1.9H3.5z"), p("af", "M9.6 4.4h1.9l-3.1 7.2H6.5z")});

    I(t, "text-underline", "text", "Underline", "Underline the selected text.",
      {p("b", "M5 2.5v5.2a3 3 0 0 0 6 0V2.5"), r("af", 4, 12, 8, 1.8)});

    I(t, "text-strikethrough", "text", "Strikethrough", "Rule a line through the text.",
      {p("b", "M5 3.5h6M8 3.5v9"), r("af", 2.5, 7.2, 11, 1.6)});

    I(t, "text-normal", "text", "Normal Position",
      "Put the text back on its own baseline.",
      {p("b", "M5 3.5h6M8 3.5v9"), l("a", 3.5, 13.5, 12.5, 13.5)});

    I(t, "text-superscript", "text", "Superscript", "Raise the text above the line.",
      {p("b", "M2.5 4.5h6M5.5 4.5v9"), r("af", 10.5, 2.5, 3.5, 3.5)});

    I(t, "text-subscript", "text", "Subscript", "Drop the text below the line.",
      {p("b", "M2.5 2.5h6M5.5 2.5v9"), r("af", 10.5, 10, 3.5, 3.5)});

    I(t, "text-left", "text", "Align Left", "Line the text up on its left edge.",
      {para("b", {11, 7, 11, 5}, false, false), l("a", 2.5, 1.6, 2.5, 14.4)});

    I(t, "text-centre", "text", "Align Centre", "Centre the text.",
      {para("b", {11, 7, 11, 5}, false, true), l("a", 8, 1.6, 8, 14.4)});

    I(t, "text-right", "text", "Align Right", "Line the text up on its right edge.",
      {para("b", {11, 7, 11, 5}, true, false), l("a", 13.5, 1.6, 13.5, 14.4)});

    I(t, "text-justify", "text", "Justify", "Stretch every line to both edges.",
      {para("b", {11, 11, 11, 11}, false, false), l("a", 2.5, 1.6, 2.5, 14.4),
       l("a", 13.5, 1.6, 13.5, 14.4)});

    I(t, "text-bullets", "text", "Bulleted List", "Turn the paragraphs into a bulleted list.",
      {l("b", 6, 4, 13.5, 4), l("b", 6, 8, 13.5, 8), l("b", 6, 12, 13.5, 12),
       c("af", 3.2, 4, 1.3), c("af", 3.2, 8, 1.3), c("af", 3.2, 12, 1.3)});

    I(t, "text-numbering", "text", "Numbered List", "Number the paragraphs.",
      {l("b", 6, 4, 13.5, 4), l("b", 6, 8, 13.5, 8), l("b", 6, 12, 13.5, 12),
       p("a", "M2.2 2.8 3.6 2.2v3.2M2.2 7h2.2L2.2 9.6h2.2M2.2 10.6h2.2l-1.2 1.4h.4a.9.9 0 0 1 0 1.8h-1.4")});

    I(t, "text-level-up", "text", "Increase Level", "Move the item one level deeper.",
      {l("b", 7.5, 4, 13.5, 4), l("b", 7.5, 8, 13.5, 8), l("b", 7.5, 12, 13.5, 12),
       p("af", "M2.5 5.4 5.4 8l-2.9 2.6z")});

    I(t, "text-level-down", "text", "Decrease Level", "Move the item one level out.",
      {l("b", 7.5, 4, 13.5, 4), l("b", 7.5, 8, 13.5, 8), l("b", 7.5, 12, 13.5, 12),
       p("af", "M5.4 5.4 2.5 8l2.9 2.6z")});

    I(t, "text-increase-indent", "text", "Increase Indent",
      "Push the paragraph in from the left.",
      {l("b", 2.5, 3, 13.5, 3), l("b", 6.5, 6.5, 13.5, 6.5), l("b", 6.5, 9.5, 13.5, 9.5),
       l("b", 2.5, 13, 13.5, 13), p("af", "M2.5 6.2 5 8l-2.5 1.8z")});

    I(t, "text-decrease-indent", "text", "Decrease Indent",
      "Pull the paragraph back to the left.",
      {l("b", 2.5, 3, 13.5, 3), l("b", 6.5, 6.5, 13.5, 6.5), l("b", 6.5, 9.5, 13.5, 9.5),
       l("b", 2.5, 13, 13.5, 13), p("af", "M5 6.2 2.5 8 5 9.8z")});

    I(t, "text-case", "text", "Case", "Change the text to sentence, upper, lower or title case.",
      {p("b", "M2.4 11.5 5.4 3.5l3 8"), l("b", 3.4, 9, 7.4, 9),
       p("af", "M10 11.5 12 6.5l2 5z"), l("a", 10.8, 10, 13.2, 10)});

    I(t, "text-opentype", "text", "OpenType Features",
      "The extra glyphs and substitutions this font offers.",
      {p("b", "M3.4 12.5 6.4 3.5l3 9"), l("b", 4.4, 10, 8.4, 10),
       c("af", 12, 6, 2.4), l("a", 12, 8.4, 12, 13)});

    I(t, "text-effects", "text", "Text Effects",
      "One-click looks for the text: Echo, Hollow, Splice, Neon, Glitch, Background Box.",
      {p("a", "M6.4 13.5 9.4 4.5l3 9"), l("a", 7.4, 11, 11.4, 11),
       p("b", "M2.6 11.5 5.6 2.5l3 9"), l("b", 3.6, 9, 7.6, 9)});

    I(t, "text-lock-to-baseline", "text", "Lock to Baseline",
      "Pin the text to the baseline grid.",
      {l("b", 1.6, 5.5, 14.4, 5.5), l("b", 1.6, 11.5, 14.4, 11.5),
       lines("a", 4, 4, {7}, 2.5), lines("a", 4, 10, {7}, 2.5),
       c("af", 2.6, 5.5, 1), c("af", 2.6, 11.5, 1)});

    I(t, "text-clear-formatting", "text", "Clear Formatting",
      "Strip local formatting back to Normal.",
      {p("b", "M3.4 12.5 6.4 3.5l3 9"), l("b", 4.4, 10, 8.4, 10),
       p("a", "M10.4 10.4 14.4 14.4M14.4 10.4 10.4 14.4")});

    I(t, "text-reapply-style", "text", "Reapply Style",
      "Clear local overrides back to the named style, not to Normal.",
      {p("b", "M3.4 11.5 6.4 2.5l3 9"), l("b", 4.4, 9, 8.4, 9),
       p("a", "M11 14.4a2.9 2.9 0 1 0-2.6-4.2"), p("af", "M8.1 8.4 11 9.6l-2.9 1.3z")});

    I(t, "text-spell-check", "text", "Spell Check", "Check the spelling.",
      {p("b", "M3.4 10.5 6.4 2.5l3 8"), l("b", 4.4, 8.4, 8.4, 8.4),
       p("a", "M2.5 13.2c1-1.4 2-1.4 3 0s2 1.4 3 0 2-1.4 3 0")});

    I(t, "text-insert-field", "text", "Insert Field",
      "Insert a page number, a date, a user detail or a variable.",
      {r("b", 2.5, 4.5, 11, 7, 0.5, DASH), p("af", "M6 6.5h4v1.4H8.7v3.1H7.3V7.9H6z")});

    // A footnote, drawn as what one is: body lines with a raised mark at the
    // end of one, a rule across part of the measure, and the note's own two
    // shorter lines under it (docs/ICONS.md §2 -- geometry, never letterforms).
    I(t, "text-insert-note", "text", "Insert Note",
      "Insert a footnote or an endnote at the caret.",
      {lines("b", 2.5, 4, {8}, 2), p("af", "M11.4 2.9h1.3v1.3h-1.3z"),
       lines("b", 2.5, 6.3, {11, 9}, 2.1), l("a", 2.5, 11.2, 7.5, 11.2),
       lines("b", 2.5, 12.9, {10, 6}, 1.8)});

    I(t, "text-path-text", "text", "Path Text", "Run the text along a path.",
      {p("a", "M2.5 12C5 6 11 6 13.5 12"), lines("b", 5, 5.4, {6}, 2.5),
       c("af", 2.5, 12, 1.2), c("af", 13.5, 12, 1.2)});

    I(t, "text-path-none", "text", "Path - None",
      "Remove the path and leave the text straight.",
      {l("b", 2.5, 11.5, 13.5, 11.5), lines("b", 5, 5.5, {6}, 2.5),
       p("a", "M10.4 2.6 14 6.2M14 2.6l-3.6 3.6")});

    I(t, "text-flip-path", "text", "Flip Path", "Move the text to the other side of the path.",
      {p("b", "M2.5 8C5 2.6 11 2.6 13.5 8"), lines("a", 5.5, 11, {5}, 2),
       p("af", "M8 9.4 9.4 11H6.6z")});

    I(t, "text-show-path", "text", "Show Path", "Draw the path the text runs along.",
      {p("a", "M2.5 11C5 5.6 11 5.6 13.5 11", DASH), lines("b", 5, 4, {6}, 2.5),
       c("b", 8, 8.5, 1.4)});

    // ------------------------------------------------------------- frame- ---
    I(t, "frame-text-frame-properties", "frame", "Text Frame Properties",
      "Padding, columns, wrapping and autofit for this frame.",
      {r("b", 2.5, 2.5, 11, 11, 0.5, DASH), lines("b", 4.5, 5, {4, 4, 4}, 2.2),
       c("af", 11.4, 11.4, 2.4)});

    I(t, "frame-balance-columns", "frame", "Balance Columns",
      "Even the text out across the frame's columns.",
      {r("b", 2.5, 2.5, 11, 11, 0.5), l("b", 8, 2.5, 8, 13.5),
       r("af", 3.5, 5, 3.5, 6), r("af", 9, 5, 3.5, 6)});

    I(t, "frame-text-sizing", "frame", "Text Sizing",
      "Scale the story once so it fits the frame exactly.",
      {r("b", 2.5, 2.5, 11, 11, 0.5), lines("b", 4.5, 5, {7, 7}, 2.5),
       p("af", "M4.5 11.5h2.2L5.6 13.4zM11.5 11.5H9.3l1.1 1.9z"),
       l("a", 4.5, 10.4, 11.5, 10.4)});

    I(t, "frame-autofit-options", "frame", "Autofit Options",
      "Keep the text fitting as it is edited, or create frames as it grows.",
      {r("b", 2.5, 2.5, 11, 11, 0.5), lines("b", 4.5, 5, {7, 7, 7}, 2.5),
       p("a", "M11.6 12.4h2.8v-2.8"), l("a", 9.6, 14.4, 14.4, 9.6)});

    I(t, "frame-link-frames", "frame", "Link Frames",
      "Flow the story from this frame into the next.",
      {r("b", 1.6, 2.5, 5.5, 7, 0.5), r("b", 8.9, 6.5, 5.5, 7, 0.5),
       p("af", "M7.1 5.2 8.9 6.2 7.1 7.2z"), l("a", 4.4, 5.2, 7.1, 6.2)});

    I(t, "frame-unlink-frame", "frame", "Unlink Frame",
      "Break the flow between this frame and the next.",
      {r("b", 1.6, 2.5, 5.5, 7, 0.5), r("b", 8.9, 6.5, 5.5, 7, 0.5),
       p("a", "M6.4 4.6 9.6 7.8M9.6 4.6 6.4 7.8")});

    I(t, "frame-autoflow", "frame", "AutoFlow",
      "Fill the whole chain of frames in one operation.",
      {r("b", 1.6, 1.6, 5, 5.5, 0.5), r("b", 1.6, 8.9, 5, 5.5, 0.5),
       r("b", 9.4, 1.6, 5, 5.5, 0.5), p("af", "M7.2 10.2h2.8l-1.4 2.4z"),
       p("af", "M4.1 8.9 2.7 7 5.5 7z"), p("af", "M6.6 4.4h2.8L8 6.8z")});

    I(t, "frame-shrink-text-on-overflow", "frame", "Shrink Text on Overflow",
      "Reduce the text size rather than let the frame overflow.",
      {r("b", 2.5, 2.5, 11, 11, 0.5), lines("b", 4.5, 5, {7, 7}, 2.5),
       p("af", "M6 11.4h4L8 13.8z")});

    I(t, "frame-convert-to-table", "frame", "Convert to Table",
      "Split the text into table cells at its delimiter.",
      {r("b", 1.6, 3.5, 5.5, 9, 0.5), lines("b", 2.6, 6, {3.5, 3.5}, 2.5),
       r("af", 8.9, 3.5, 5.5, 9), l("b", 8.9, 8, 14.4, 8), l("b", 11.6, 3.5, 11.6, 12.5)});

    I(t, "frame-edit-story", "frame", "Edit Story",
      "Edit the whole story as flowing text, outside its frames.",
      {r("b", 2.5, 1.6, 11, 9, 0.5), lines("b", 4.5, 4, {7, 7}, 2.5),
       p("af", "M3.4 14.4 4 11.9l2.6-2.6 1.5 1.5-2.6 2.6z")});
}

} // namespace icons
