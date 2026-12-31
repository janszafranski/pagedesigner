// docs/DESIGN-TOKENS.md -> spec/tokens.json, and the contrast audit §8 claims
// to be recomputed. It is recomputed here, from the colour tables in §3, so the
// audit cannot quietly go stale when a grey moves.
#include "Spec.h"

#include <cmath>
#include <map>
#include <regex>
#include <set>

using md::codeSpans;
using md::dashToEmpty;
using md::firstCode;
using md::splitOn;
using md::stripCode;
using md::stripEmphasis;
using md::trim;

namespace {

struct Rgb {
    double r = 0, g = 0, b = 0;
    bool ok = false;
};

Rgb parseHex(const std::string& s)
{
    Rgb c;
    if (s.size() != 7 || s.front() != '#') return c;
    auto hex = [&](std::size_t at) {
        return double(std::stoi(s.substr(at, 2), nullptr, 16)) / 255.0;
    };
    c.r = hex(1);
    c.g = hex(3);
    c.b = hex(5);
    c.ok = true;
    return c;
}

double channel(double v)
{
    return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

double luminance(const Rgb& c)
{
    return 0.2126 * channel(c.r) + 0.7152 * channel(c.g) + 0.0722 * channel(c.b);
}

double ratio(const Rgb& a, const Rgb& b)
{
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// A token's value may be a hex literal, a reference to another token, or an
// rgba() -- which has no contrast against anything on its own, so rows that
// involve one are reported as "n/a" rather than guessed at.
std::string resolve(const std::map<std::string, std::string>& theme, std::string value,
                    int depth = 0)
{
    if (depth > 8) return {};
    value = trim(stripCode(value));
    if (value.rfind("--", 0) == 0) {
        const auto it = theme.find(value);
        if (it == theme.end()) return {};
        return resolve(theme, it->second, depth + 1);
    }
    return value;
}

// "| `--token` | light | dark | use |" -> two themes
void readPair(const md::Table& t, std::map<std::string, std::string>& light,
              std::map<std::string, std::string>& dark)
{
    for (const auto& row : t.rows) {
        const std::string token = firstCode(t.cell(row, 0));
        if (token.rfind("--", 0) != 0) continue;
        const std::string l = firstCode(t.cell(row, 1));
        const std::string d = firstCode(t.cell(row, 2));
        if (!l.empty()) light[token] = l;
        if (!d.empty()) dark[token] = d;
    }
}

// "| `--token` | value | use |" -> both themes
void readShared(const md::Table& t, std::map<std::string, std::string>& light,
                std::map<std::string, std::string>& dark)
{
    for (const auto& row : t.rows) {
        const std::string token = firstCode(t.cell(row, 0));
        if (token.rfind("--", 0) != 0) continue;
        const std::string v = firstCode(t.cell(row, 1));
        if (v.empty()) continue;
        light[token] = v;
        dark[token] = v;
    }
}

json::Value tableAsRows(const md::Table& t)
{
    json::Value out = json::Value::array();
    for (const auto& row : t.rows) {
        json::Value v = json::Value::object();
        for (std::size_t i = 0; i < t.header.size(); ++i) {
            const std::string key = md::slug(t.header[i]);
            if (key.empty()) continue;
            v.set(key, json::strOrNull(dashToEmpty(stripCode(t.cell(row, int(i))))));
        }
        out.push(std::move(v));
    }
    return out;
}

} // namespace

json::Value buildTokens(const md::Doc& doc, Lint& lint)
{
    json::Value out = json::Value::object();
    out.set("$generatedBy", json::Value::string("tools/specgen"));
    out.set("$source", json::Value::string("docs/DESIGN-TOKENS.md"));
    out.set("$note", json::Value::string("Generated. Edit docs/DESIGN-TOKENS.md and rebuild."));

    std::map<std::string, std::string> light, dark;

    // §3.1 grey ramp: shared between the themes.
    readShared(doc.table("3.1"), light, dark);
    // §3.2, §3.5, §3.6, §3.7, §3.8: light and dark columns.
    for (const char* s : {"3.2", "3.5", "3.6", "3.7", "3.8"})
        readPair(doc.table(s), light, dark);
    // §3.3 and §3.4: one theme each.
    for (const auto& row : doc.table("3.3").rows) {
        const md::Table& t = doc.table("3.3");
        const std::string token = firstCode(t.cell(row, 0));
        if (token.rfind("--", 0) != 0) continue;
        light[token] = firstCode(t.cell(row, 1));
    }
    for (const auto& row : doc.table("3.4").rows) {
        const md::Table& t = doc.table("3.4");
        const std::string token = firstCode(t.cell(row, 0));
        if (token.rfind("--", 0) != 0) continue;
        dark[token] = firstCode(t.cell(row, 1));
    }
    // §3.9 and §3.10: one value for both themes.
    readShared(doc.table("3.9"), light, dark);
    readShared(doc.table("3.10"), light, dark);

    {
        json::Value colours = json::Value::object();
        for (const char* theme : {"light", "dark"}) {
            const auto& src = std::string(theme) == "light" ? light : dark;
            json::Value obj = json::Value::object();
            for (const auto& [token, value] : src) {
                json::Value v = json::Value::object();
                v.set("value", json::Value::string(value));
                const std::string resolved = resolve(src, value);
                v.set("resolved", json::strOrNull(resolved));
                obj.set(token, std::move(v));
            }
            colours.set(theme, std::move(obj));
        }
        out.set("colour", std::move(colours));
    }

    // §3.11 glass: a tint and a solidity per region and theme. Kept out of
    // `colour` on purpose -- the app reads every entry there into its colour
    // table and the palette, and glass is a layer only the see-through main
    // window wears (`Tokens::glassColour`). Columns: token, light tint, light
    // solidity, dark tint, dark solidity, region. A tint is a colour token or a
    // `#rrggbb` literal: Jan chose the glass by eye from photographs (JAN-1134),
    // and its sheet is the wallpaper's purple, which is on no ramp here.
    {
        const char* where = "tokens \xC2\xA7" "3.11";
        const md::Table& t = doc.table("3.11");
        json::Value glass = json::Value::object();
        json::Value byTheme[2] = {json::Value::object(), json::Value::object()};
        std::set<std::string> seen;
        for (const auto& row : t.rows) {
            const std::string token = firstCode(t.cell(row, 0));
            if (token.rfind("--", 0) != 0) continue;
            if (token.rfind("--glass-", 0) != 0)
                lint.fail(where, token + ": a glass token is named --glass-<region>");
            if (!seen.insert(token).second) lint.fail(where, token + " is listed twice");
            for (int theme = 0; theme < 2; ++theme) {
                const auto& src = theme == 0 ? light : dark;
                const char* key = theme == 0 ? "light" : "dark";
                const std::string tint = firstCode(t.cell(row, theme == 0 ? 1 : 3));
                if (tint == "--page")
                    lint.fail(where, token + ": the page is paper in both modes and is never a "
                                             "glass tint (\xC2\xA7" "1 rule 2)");
                const std::string resolved = resolve(src, tint);
                if (!parseHex(resolved).ok)
                    lint.fail(where, token + ": the tint " + tint + " does not resolve to a "
                                                                    "colour in the " + key
                                         + " theme");
                const std::string stated = stripCode(t.cell(row, theme == 0 ? 2 : 4));
                double solidity = -1;
                try {
                    std::size_t used = 0;
                    solidity = std::stod(stated, &used);
                    if (used != stated.size()) solidity = -1;
                } catch (...) {
                }
                if (!(solidity > 0 && solidity <= 1))
                    lint.fail(where, token + " (" + key + "): solidity " + stated
                                         + " is not a fraction above 0 and at most 1");
                json::Value v = json::Value::object();
                v.set("tint", json::Value::string(tint));
                v.set("resolved", json::strOrNull(resolved));
                v.set("solidity", json::Value::number(solidity));
                v.set("region", json::strOrNull(dashToEmpty(stripCode(t.cell(row, 5)))));
                byTheme[theme].set(token, std::move(v));
            }
        }
        if (seen.empty()) lint.fail(where, "the glass table has no tokens in it");
        glass.set("light", std::move(byTheme[0]));
        glass.set("dark", std::move(byTheme[1]));
        out.set("glass", std::move(glass));
    }

    // Everything else goes across verbatim as rows, keyed by section.
    {
        json::Value sections = json::Value::object();
        const char* plain[] = {"2",   "4",   "5.1", "5.2", "5.3",
                               "5.4", "5.5", "6",   "7"};
        for (const char* s : plain) {
            json::Value tables = json::Value::array();
            const md::Heading& h = doc.section(s);
            for (const auto& t : doc.tablesIn(h.from, h.to)) tables.push(tableAsRows(t));
            sections.set(s, std::move(tables));
        }
        // §4 has a family table and a scale table; both are in there already.
        out.set("sections", std::move(sections));
    }

    // Metric tokens, flattened, because this is what the app actually wants.
    {
        json::Value metrics = json::Value::object();
        for (const char* s : {"5.1", "5.2", "5.3"}) {
            const md::Table& t = doc.table(s);
            for (const auto& row : t.rows) {
                const std::string token = firstCode(t.cell(row, 0));
                if (token.rfind("--", 0) != 0) continue;
                const std::string px = stripCode(t.cell(row, 1));
                json::Value v = json::Value::object();
                try {
                    v.set("px", json::Value::integer(std::stoll(px)));
                } catch (...) {
                    v.set("px", json::Value::string(px));
                }
                v.set("notes", json::strOrNull(dashToEmpty(stripCode(t.cell(row, 2)))));
                metrics.set(token, std::move(v));
            }
        }
        out.set("metrics", std::move(metrics));
    }

    // ------------------------------------------------------ §8 contrast audit ---
    {
        json::Value audit = json::Value::array();
        const md::Table& t = doc.table("8");
        static const std::regex pairRe("`(--[a-z0-9-]+)` on `(--[a-z0-9-]+)`");
        for (const auto& row : t.rows) {
            std::smatch m;
            const std::string cell = t.cell(row, 0);
            if (!std::regex_search(cell, m, pairRe)) continue;
            const std::string fg = m[1], bg = m[2];
            json::Value v = json::Value::object();
            v.set("foreground", json::Value::string(fg));
            v.set("background", json::Value::string(bg));
            v.set("floor", json::Value::string(stripCode(t.cell(row, 3))));
            v.set("verdict", json::Value::string(stripEmphasis(stripCode(t.cell(row, 4)))));

            for (int theme = 0; theme < 2; ++theme) {
                const auto& src = theme == 0 ? light : dark;
                const char* key = theme == 0 ? "light" : "dark";
                const Rgb a = parseHex(resolve(src, fg));
                const Rgb b = parseHex(resolve(src, bg));
                if (!a.ok || !b.ok) {
                    v.set(key, json::Value::null());
                    continue;
                }
                const double r = ratio(a, b);
                v.set(key, json::Value::number(std::round(r * 10.0) / 10.0));
                const std::string stated = stripCode(t.cell(row, theme == 0 ? 1 : 2));
                double statedValue = 0;
                try {
                    statedValue = std::stod(stated);
                } catch (...) {
                    lint.fail("tokens \xC2\xA7" "8",
                              fg + " on " + bg + ": the " + key + " column does not hold a ratio");
                    continue;
                }
                if (std::fabs(statedValue - r) > 0.05)
                    lint.fail("tokens \xC2\xA7" "8", fg + " on " + bg + " (" + key + "): stated "
                                                      + stated + ", computes to "
                                                      + std::to_string(std::round(r * 100) / 100));
            }
            audit.push(std::move(v));
        }
        out.set("contrastAudit", std::move(audit));
    }

    return out;
}
