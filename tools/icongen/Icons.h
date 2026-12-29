// just a... PAGEdesigner — icon geometry table, shared declarations.
//
// Every icon in assets/icons/ is generated from the tables in icons_*.cpp.
// Those tables ARE the source of truth: edit them, rebuild, commit the table
// and the emitted SVGs together.
//
// Authoring rules (docs/ICONS.md §2):
//   - 16x16 viewBox, live area 1.5 .. 14.5
//   - strokes on half-integer coordinates, stroke-width 1
//   - fills on integer coordinates
//   - exactly two tones: base (structure) and accent (what this does)
//   - class "b" base stroke, "a" accent stroke, "bf" base fill, "af" accent fill
//   - silhouette alone must identify the icon (high contrast drops the accent)
//
// Clean-room: all geometry here is written by us. Nothing is traced, sampled or
// copied from any Serif asset. See docs/CLEAN-ROOM.md.

#ifndef PAGEDESIGNER_ICONS_H
#define PAGEDESIGNER_ICONS_H

#include <map>
#include <string>
#include <vector>

namespace icons {

struct Icon {
    std::string name;     // "tool-pointer"
    std::string category; // "tool"
    std::string label;    // "Pointer" — the accessible name and the tooltip
    std::string hint;     // the one-line hint-bar string
    std::vector<std::string> els; // SVG elements, in paint order
};

using Table = std::vector<Icon>;

// ---------------------------------------------------------------- geometry ---
// Each helper takes the tone class first, which keeps the two-tone contract
// visible at the call site.

std::string num(double v);

std::string p(const std::string& cls, const std::string& d, const std::string& mods = {});
std::string r(const std::string& cls, double x, double y, double w, double h,
              double rx = 0, const std::string& mods = {});
std::string c(const std::string& cls, double cx, double cy, double rad,
              const std::string& mods = {});
std::string l(const std::string& cls, double x1, double y1, double x2, double y2,
              const std::string& mods = {});
std::string pg(const std::string& cls, const std::vector<double>& pts,
               const std::string& mods = {});

// `mods` is a space-separated list of modifier classes after the tone class:
// DASH, STROKE(w), "cap-butt|round|square", "join-miter|round|bevel". Each one
// becomes a rule in the icon's <style>, after the tone rules so it wins.
//
// Never a stroke attribute or an inline style on the element. Qt 6.9's SVG
// renderer drops the *whole* stroke of a class-styled element that carries
// one -- `stroke-dasharray="…"` or `style="stroke-width:…"` alike -- and Qt
// 6.12 does not, so it only shows on Windows and in CI (JAN-1074).
extern const char* const DASH; // a guide or a hidden edge
std::string STROKE(double w);  // a thicker stroke for one element: "w2-6"

// The CSS declaration a modifier class stands for, or "" if it is not one.
std::string modifierRule(const std::string& mod);

// Reusable fragments, so families stay identical where they should be.
std::string frame(const std::string& cls = "b");          // the 11x11 object box
std::string page(const std::string& cls = "b");           // a portrait page
std::string pageFolded(const std::string& cls = "b");     // a page with a corner
std::string lines(const std::string& cls, double x, double y,
                  const std::vector<double>& widths, double gap = 2.5);
std::string arrowUp(const std::string& cls, double x, double y);
std::string arrowDown(const std::string& cls, double x, double y);
std::string arrowRight(const std::string& cls, double x, double y);
std::string arrowLeft(const std::string& cls, double x, double y);
std::string tick(const std::string& cls);                 // the confirm tick
std::string cross(const std::string& cls);                // the dismiss cross
std::string plus(const std::string& cls, double cx, double cy, double rad);
std::string minus(const std::string& cls, double cx, double cy, double rad);
std::string star(const std::string& cls, double cx, double cy, double rOuter,
                 double rInner, int points, double rotate = -90);
std::string polyN(const std::string& cls, double cx, double cy, double rx,
                  double ry, int n, double rotate = -90);
std::string gridCells(const std::string& cls, int cols, int rows);

// ------------------------------------------------------------------ tables ---
// One per category group. Each appends to `t`.

void addTools(Table& t);
void addShapes(Table& t);
void addStandard(Table& t);   // std-, attr-, arr-
void addPage(Table& t);       // page-, guide-, view-, sel-, rot-
void addText(Table& t);       // text-, frame-
void addObject(Table& t);     // obj-, node-, align-, warp-, conn-, link-, crop-
void addColour(Table& t);     // fill-, trans-, shadow-, fx-, fx3d-
void addContent(Table& t);    // tbl-, cht-, cal-, pic-, qr-
void addPanels(Table& t);     // panel-
void addActions(Table& t);    // act-, mode-

Table build();

} // namespace icons

#endif
