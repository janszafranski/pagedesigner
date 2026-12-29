// just a... PAGEdesigner — icon set builder.
//
//   icongen <out-dir>            table -> <out-dir>/*.svg, sprite.svg,
//                                index.json, icons.qrc
//   icongen <out-dir> --check    lint only, write nothing
//
// Run by cmake --build; see tools/CMakeLists.txt. There is no manual step.

#include "Icons.h"

#include <algorithm>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <regex>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace {

const char* const STYLE =
    ".b,.a{fill:none;stroke-linecap:round;stroke-linejoin:round;stroke-width:1}\n"
    ".b{stroke:var(--icon-base,#5a646f)}\n"
    ".a{stroke:var(--icon-accent,#3d7ad6)}\n"
    ".bf{fill:var(--icon-base,#5a646f);stroke:none}\n"
    ".af{fill:var(--icon-accent,#3d7ad6);stroke:none}";

std::string esc(const std::string& s)
{
    std::string o;
    for (char ch : s) {
        switch (ch) {
        case '&': o += "&amp;"; break;
        case '<': o += "&lt;"; break;
        case '>': o += "&gt;"; break;
        case '"': o += "&quot;"; break;
        default: o += ch;
        }
    }
    return o;
}

std::string jsonStr(const std::string& s)
{
    std::string o = "\"";
    for (char ch : s) {
        switch (ch) {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        default:
            o += ch;
        }
    }
    return o + "\"";
}

std::string body(const icons::Icon& i)
{
    std::string s;
    for (const auto& e : i.els) s += e;
    return s;
}

// The class names on one element: the tone first, then its modifiers.
std::vector<std::string> classesOf(const std::string& e)
{
    static const std::regex cls(R"RX(class="([^"]*)")RX");
    std::smatch m;
    if (!std::regex_search(e, m, cls)) return {};
    std::vector<std::string> out;
    std::istringstream words(m[1].str());
    for (std::string w; words >> w;) out.push_back(w);
    return out;
}

std::string toneOf(const std::string& e)
{
    const auto c = classesOf(e);
    return c.empty() ? std::string() : c.front();
}

// The tone rules, then a rule for each modifier class `svg` uses, so a file
// carries only the rules it needs and a modifier always comes after the tone
// it overrides.
std::string styleFor(const std::string& svg)
{
    std::set<std::string> mods;
    static const std::regex cls(R"RX(class="[^" ]+((?: [^" ]+)+)")RX");
    for (auto it = std::sregex_iterator(svg.begin(), svg.end(), cls);
         it != std::sregex_iterator(); ++it) {
        std::istringstream words((*it)[1].str());
        for (std::string w; words >> w;) mods.insert(w);
    }
    std::string s = STYLE;
    for (const auto& m : mods) s += "\n." + m + "{" + icons::modifierRule(m) + "}";
    return s;
}

std::string standalone(const icons::Icon& i)
{
    return std::string(
               "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 16 16\" "
               "width=\"16\" height=\"16\" role=\"img\" aria-label=\"")
         + esc(i.label) + "\" shape-rendering=\"geometricPrecision\"><title>"
         + esc(i.label) + "</title><style>" + styleFor(body(i)) + "</style>" + body(i) + "</svg>\n";
}

// ---------------------------------------------------------------------- lint ---

struct Problem {
    std::string where;
    std::string msg;
};

// A table entry may hold a fragment that expands to several SVG elements
// (frame(), lines(), gridCells()). The lint has to see each of them, or a bad
// class or an open fill hidden behind the first tag in a fragment slips past.
std::vector<std::string> elementsOf(const icons::Icon& i)
{
    std::vector<std::string> out;
    for (const auto& e : i.els) {
        std::size_t at = 0;
        while ((at = e.find('<', at)) != std::string::npos) {
            const std::size_t end = e.find("/>", at);
            if (end == std::string::npos) {
                out.push_back(e.substr(at));
                break;
            }
            out.push_back(e.substr(at, end + 2 - at));
            at = end + 2;
        }
    }
    return out;
}

// Every drawn element must carry exactly one tone class, first, and nothing
// after it but modifiers icons::modifierRule() knows.
void lintTones(const icons::Icon& i, std::vector<Problem>& out)
{
    for (const auto& e : elementsOf(i)) {
        const auto c = classesOf(e);
        if (c.empty()) {
            out.push_back({i.name, "element with no tone class: " + e});
            continue;
        }
        const std::string& k = c.front();
        if (k != "b" && k != "a" && k != "bf" && k != "af")
            out.push_back({i.name, "tone class \"" + k + "\" is not b/a/bf/af"});
        for (std::size_t n = 1; n < c.size(); ++n)
            if (icons::modifierRule(c[n]).empty())
                out.push_back({i.name, "\"" + c[n] + "\" is not a modifier class"});
    }
}

// Paint goes through classes only. Qt 6.9 draws no stroke at all for a
// class-styled element with a stroke attribute or an inline style on it, so
// one of those is an outline that vanishes on Windows and nowhere else
// (JAN-1074). Use a modifier class.
void lintNoInlinePaint(const icons::Icon& i, std::vector<Problem>& out)
{
    static const std::regex paint(R"RX(\s(style|stroke[-a-z]*|fill[-a-z]*)=)RX");
    for (const auto& e : elementsOf(i)) {
        std::smatch m;
        if (std::regex_search(e, m, paint))
            out.push_back({i.name, "a " + m[1].str() + " attribute, not a class: " + e});
    }
}

// A fill class on an unclosed <path> renders nothing: silent, and the most
// common mistake while drawing a set this size.
void lintOpenFills(const icons::Icon& i, std::vector<Problem>& out)
{
    for (const auto& e : elementsOf(i)) {
        const std::string tone = toneOf(e);
        const bool isFill = tone == "bf" || tone == "af";
        if (!isFill) continue;
        if (e.rfind("<path", 0) != 0) continue; // rect, circle and polygon close themselves
        const auto d = e.find(" d=\"");
        if (d == std::string::npos) continue;
        const auto end = e.find('"', d + 4);
        const std::string path = e.substr(d + 4, end - d - 4);
        if (path.find('z') == std::string::npos && path.find('Z') == std::string::npos)
            out.push_back({i.name, "fill class on an open subpath: " + path});
    }
}

// High-contrast safety: dropping the accent must leave something drawn.
void lintHighContrast(const icons::Icon& i, std::vector<Problem>& out)
{
    bool hasBase = false;
    for (const auto& e : elementsOf(i))
        if (toneOf(e) == "b" || toneOf(e) == "bf") hasBase = true;
    if (!hasBase)
        out.push_back({i.name, "no base-toned element: blank in high-contrast mode"});
}

void lintNumbers(const icons::Icon& i, std::vector<Problem>& out)
{
    for (const auto& e : elementsOf(i)) {
        if (e.find("nan") != std::string::npos || e.find("inf") != std::string::npos)
            out.push_back({i.name, "non-finite coordinate: " + e});
    }
}

// Absolute coordinates must stay inside the 16px box. Path data is exempt:
// relative commands legitimately carry negative deltas.
void lintBounds(const icons::Icon& i, std::vector<Problem>& out)
{
    static const std::regex attr(R"RX((?:x|y|cx|cy|width|height)="(-?[0-9.]+)")RX");
    for (const auto& e : elementsOf(i)) {
        for (auto it = std::sregex_iterator(e.begin(), e.end(), attr);
             it != std::sregex_iterator(); ++it) {
            const double v = std::stod((*it)[1]);
            if (v < 0.0 || v > 16.0)
                out.push_back({i.name, "coordinate " + (*it)[1].str() + " outside 0..16"});
        }
    }
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::cerr << "usage: icongen <out-dir> [--check]\n";
        return 2;
    }
    const fs::path out = argv[1];
    bool checkOnly = false;
    for (int i = 2; i < argc; ++i)
        if (std::string(argv[i]) == "--check") checkOnly = true;

    const icons::Table table = icons::build();

    std::vector<Problem> problems;
    std::set<std::string> seen;
    for (const auto& i : table) {
        if (!seen.insert(i.name).second) problems.push_back({i.name, "duplicate icon name"});
        if (i.label.empty()) problems.push_back({i.name, "no label"});
        if (i.hint.empty()) problems.push_back({i.name, "no hint-bar string"});
        if (i.els.empty()) problems.push_back({i.name, "no geometry"});
        if (elementsOf(i).size() > 12)
            problems.push_back({i.name, "more than twelve elements: simplify the idea"});
        if (i.name.rfind(i.category + "-", 0) != 0)
            problems.push_back({i.name, "name does not start with its category"});
        lintTones(i, problems);
        lintNoInlinePaint(i, problems);
        lintOpenFills(i, problems);
        lintHighContrast(i, problems);
        lintNumbers(i, problems);
        lintBounds(i, problems);
    }

    // Two icons with the same geometry are the same icon under two names, which
    // is worse than two that merely look alike -- and it is the one thing a
    // human reviewing a contact sheet reliably misses in a set this size.
    {
        std::map<std::string, std::string> byBody;
        for (const auto& i : table) {
            const auto it = byBody.find(body(i));
            if (it != byBody.end())
                problems.push_back({i.name, "identical geometry to " + it->second});
            else
                byBody.emplace(body(i), i.name);
        }
    }

    for (const auto& p : problems) std::cerr << "FAIL  " << p.where << ": " << p.msg << "\n";

    std::map<std::string, int> byCat;
    for (const auto& i : table) ++byCat[i.category];
    std::cout << table.size() << " icons";
    for (const auto& [k, v] : byCat) std::cout << "  " << k << ":" << v;
    std::cout << "\n";

    if (!problems.empty()) {
        std::cerr << "icongen: " << problems.size() << " problem(s)\n";
        return 1;
    }
    if (checkOnly) {
        std::cout << "icongen: lint OK\n";
        return 0;
    }

    fs::create_directories(out);
    for (const auto& e : fs::directory_iterator(out)) {
        const auto n = e.path().filename().string();
        if (e.path().extension() == ".svg" || n == "index.json" || n == "icons.qrc"
            || n == "contact-sheet.html")
            fs::remove(e.path());
    }

    std::string symbols;
    std::string index = "[\n";
    std::string qrc = "<!DOCTYPE RCC><RCC version=\"1.0\">\n<qresource prefix=\"/icons\">\n";
    for (std::size_t k = 0; k < table.size(); ++k) {
        const auto& i = table[k];
        std::ofstream f(out / (i.name + ".svg"));
        f << standalone(i);
        symbols += "<symbol id=\"ic-" + i.name + "\" viewBox=\"0 0 16 16\"><title>"
                 + esc(i.label) + "</title>" + body(i) + "</symbol>\n";
        index += "  {\"name\": " + jsonStr(i.name) + ", \"category\": " + jsonStr(i.category)
               + ", \"label\": " + jsonStr(i.label) + ", \"hint\": " + jsonStr(i.hint) + "}"
               + (k + 1 < table.size() ? "," : "") + "\n";
        qrc += "  <file>" + i.name + ".svg</file>\n";
    }
    index += "]\n";
    qrc += "  <file>sprite.svg</file>\n  <file>index.json</file>\n</qresource>\n</RCC>\n";

    {
        std::ofstream f(out / "sprite.svg");
        f << "<svg xmlns=\"http://www.w3.org/2000/svg\" style=\"display:none\"><style>"
          << styleFor(symbols) << "</style>\n" << symbols << "</svg>\n";
    }
    { std::ofstream f(out / "index.json"); f << index; }
    { std::ofstream f(out / "icons.qrc"); f << qrc; }

    // The contact sheet is what a human reviews before adding to the set: the
    // question is "could I confuse this with anything already here", and only
    // seeing them side by side at 16px answers it. The duplicate-geometry lint
    // above catches the exact collisions; this catches the near ones.
    {
        std::string html =
            "<!doctype html><meta charset=\"utf-8\"><title>icon contact sheet</title>\n"
            "<style>\n"
            ":root{--icon-base:#5a646f;--icon-accent:#3d7ad6;--bg:#f2f4f6;--fg:#1b2026}\n"
            "@media (prefers-color-scheme:dark){:root{--icon-base:#ced4da;"
            "--icon-accent:#79aef8;--bg:#272d33;--fg:#e6eaee}}\n"
            "body{background:var(--bg);color:var(--fg);font:11px/1.4 system-ui,sans-serif;"
            "margin:24px}\n"
            "h2{font-size:13px;margin:28px 0 8px;border-bottom:1px solid currentColor;"
            "padding-bottom:4px;opacity:.7}\n"
            ".grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(104px,1fr));"
            "gap:4px}\n"
            ".cell{display:flex;align-items:center;gap:6px;padding:4px;border-radius:3px}\n"
            ".cell:hover{background:#0001}\n"
            ".big{width:32px;height:32px;flex:none}\n"
            ".small{width:16px;height:16px;flex:none}\n"
            ".n{overflow:hidden;text-overflow:ellipsis;white-space:nowrap;opacity:.8}\n"
            "</style>\n";
        html += "<svg style=\"display:none\"><style>";
        html += styleFor(symbols);
        html += "</style>\n" + symbols + "</svg>\n";
        html += "<p>" + std::to_string(table.size())
              + " icons, 16px grid, two tones. Generated by tools/icongen; follow your "
                "desktop\u2019s light/dark setting.</p>\n";
        std::string cat;
        for (const auto& i : table) {
            if (i.category != cat) {
                if (!cat.empty()) html += "</div>\n";
                cat = i.category;
                int n = 0;
                for (const auto& j : table)
                    if (j.category == cat) ++n;
                html += "<h2>" + cat + "- (" + std::to_string(n) + ")</h2>\n<div class=\"grid\">\n";
            }
            html += "<div class=\"cell\" title=\"" + esc(i.hint) + "\">"
                  + "<svg class=\"big\"><use href=\"#ic-" + i.name + "\"/></svg>"
                  + "<svg class=\"small\"><use href=\"#ic-" + i.name + "\"/></svg>"
                  + "<span class=\"n\">" + esc(i.name.substr(i.category.size() + 1))
                  + "</span></div>\n";
        }
        if (!cat.empty()) html += "</div>\n";
        std::ofstream f(out / "contact-sheet.html");
        f << html;
    }

    std::cout << "icongen: wrote " << table.size() << " icons, sprite.svg, index.json, "
                 "icons.qrc and contact-sheet.html to " << out.string() << "\n";
    return 0;
}
