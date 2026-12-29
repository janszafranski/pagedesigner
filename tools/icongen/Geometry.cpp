#include "Icons.h"

#include <cmath>
#include <regex>
#include <set>
#include <sstream>

namespace icons {

const char* const DASH = "dash";

// "w2-6" for 2.6: a class name may not hold a dot, and the hyphen keeps 2.6
// and 26 apart. modifierRule() reads it back.
std::string STROKE(double w)
{
    std::string n = num(w);
    for (char& ch : n)
        if (ch == '.') ch = '-';
    return "w" + n;
}

std::string modifierRule(const std::string& m)
{
    static const std::set<std::string> caps = {"butt", "round", "square"};
    static const std::set<std::string> joins = {"miter", "round", "bevel"};
    if (m == DASH) return "stroke-dasharray:2 1.6";
    if (m.rfind("cap-", 0) == 0 && caps.count(m.substr(4)))
        return "stroke-linecap:" + m.substr(4);
    if (m.rfind("join-", 0) == 0 && joins.count(m.substr(5)))
        return "stroke-linejoin:" + m.substr(5);
    static const std::regex width(R"RX(w([0-9]+)(?:-([0-9]+))?)RX");
    std::smatch k;
    if (std::regex_match(m, k, width))
        return "stroke-width:" + k[1].str() + (k[2].matched ? "." + k[2].str() : "");
    return {};
}

// Shortest representation that round-trips: no trailing zeros, no "-0".
std::string num(double v)
{
    if (std::fabs(v) < 1e-9) return "0";
    std::ostringstream o;
    o.setf(std::ios::fixed);
    o.precision(3);
    o << v;
    std::string s = o.str();
    const auto dot = s.find('.');
    if (dot != std::string::npos) {
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
    }
    return s;
}

static std::string cl(const std::string& cls, const std::string& mods)
{
    return "class=\"" + cls + (mods.empty() ? "" : " " + mods) + "\"";
}

std::string p(const std::string& cls, const std::string& d, const std::string& mods)
{
    return "<path " + cl(cls, mods) + " d=\"" + d + "\"/>";
}

std::string r(const std::string& cls, double x, double y, double w, double h,
              double rx, const std::string& mods)
{
    std::string s = "<rect " + cl(cls, mods) + " x=\"" + num(x) + "\" y=\"" + num(y)
                  + "\" width=\"" + num(w) + "\" height=\"" + num(h) + "\"";
    if (rx != 0) s += " rx=\"" + num(rx) + "\"";
    return s + "/>";
}

std::string c(const std::string& cls, double cx, double cy, double rad,
              const std::string& mods)
{
    return "<circle " + cl(cls, mods) + " cx=\"" + num(cx) + "\" cy=\"" + num(cy)
         + "\" r=\"" + num(rad) + "\"/>";
}

std::string l(const std::string& cls, double x1, double y1, double x2, double y2,
              const std::string& mods)
{
    return p(cls, "M" + num(x1) + " " + num(y1) + "L" + num(x2) + " " + num(y2), mods);
}

std::string pg(const std::string& cls, const std::vector<double>& pts,
               const std::string& mods)
{
    std::string s;
    for (std::size_t i = 0; i + 1 < pts.size(); i += 2) {
        if (i) s += " ";
        s += num(pts[i]) + "," + num(pts[i + 1]);
    }
    return "<polygon " + cl(cls, mods) + " points=\"" + s + "\"/>";
}

// ----------------------------------------------------------------- fragments ---

std::string frame(const std::string& cls) { return r(cls, 2.5, 2.5, 11, 11, 1); }

std::string page(const std::string& cls) { return r(cls, 3.5, 1.5, 9, 13, 0.5); }

std::string pageFolded(const std::string& cls)
{
    return p(cls, "M3.5 1.5h6l3 3v10h-9z") + p(cls, "M9.5 1.5v3h3");
}

std::string lines(const std::string& cls, double x, double y,
                  const std::vector<double>& widths, double gap)
{
    std::string s;
    for (std::size_t i = 0; i < widths.size(); ++i)
        s += l(cls, x, y + double(i) * gap, x + widths[i], y + double(i) * gap);
    return s;
}

std::string arrowUp(const std::string& cls, double x, double y)
{
    return p(cls, "M" + num(x) + " " + num(y) + "l2.2 3h-4.4z");
}
std::string arrowDown(const std::string& cls, double x, double y)
{
    return p(cls, "M" + num(x) + " " + num(y) + "l2.2 -3h-4.4z");
}
std::string arrowRight(const std::string& cls, double x, double y)
{
    return p(cls, "M" + num(x) + " " + num(y) + "l-3 2.2v-4.4z");
}
std::string arrowLeft(const std::string& cls, double x, double y)
{
    return p(cls, "M" + num(x) + " " + num(y) + "l3 2.2v-4.4z");
}

std::string tick(const std::string& cls) { return p(cls, "M4.2 8.4 6.8 11l5-5.4"); }
std::string cross(const std::string& cls) { return p(cls, "M5 5l6 6M11 5l-6 6"); }

std::string plus(const std::string& cls, double cx, double cy, double rad)
{
    return p(cls, "M" + num(cx) + " " + num(cy - rad) + "v" + num(rad * 2)
                + "M" + num(cx - rad) + " " + num(cy) + "h" + num(rad * 2));
}

std::string minus(const std::string& cls, double cx, double cy, double rad)
{
    return l(cls, cx - rad, cy, cx + rad, cy);
}

std::string polyN(const std::string& cls, double cx, double cy, double rx, double ry,
                  int n, double rotate)
{
    const double off = rotate * M_PI / 180.0;
    std::vector<double> pts;
    for (int i = 0; i < n; ++i) {
        const double a = off + double(i) * 2.0 * M_PI / double(n);
        pts.push_back(cx + rx * std::cos(a));
        pts.push_back(cy + ry * std::sin(a));
    }
    return pg(cls, pts);
}

std::string star(const std::string& cls, double cx, double cy, double rOuter,
                 double rInner, int points, double rotate)
{
    const double off = rotate * M_PI / 180.0;
    std::vector<double> pts;
    for (int i = 0; i < points * 2; ++i) {
        const double k = (i % 2 == 0) ? rOuter : rInner;
        const double a = off + double(i) * M_PI / double(points);
        pts.push_back(cx + k * std::cos(a));
        pts.push_back(cy + k * std::sin(a));
    }
    return pg(cls, pts);
}

std::string gridCells(const std::string& cls, int cols, int rows)
{
    // A cols x rows grid of filled cells inside the 11x11 object box.
    const double span = 11.0;
    const double gap = 1.0;
    const double cw = (span - gap * double(cols - 1)) / double(cols);
    const double ch = (span - gap * double(rows - 1)) / double(rows);
    std::string s;
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < cols; ++x)
            s += r(cls, 2.5 + double(x) * (cw + gap), 2.5 + double(y) * (ch + gap), cw, ch);
    return s;
}

} // namespace icons
