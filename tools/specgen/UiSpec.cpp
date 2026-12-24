// docs/UI-SPEC.md -> spec/ui-spec.json, plus the checks that keep the prose
// honest. The markdown is the single source of truth; this never edits it. If
// a check fails, fix the prose.
#include "Spec.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>

using md::codeSpans;
using md::contains;
using md::dashToEmpty;
using md::firstCode;
using md::slug;
using md::splitOn;
using md::stripCode;
using md::stripEmphasis;
using md::trim;

namespace {

const char* const TOOLBAR_TYPES[] = {"btn", "tgl", "radio", "split", "drop", "combo",
                                     "spin", "slide", "swatch", "gallery", "fontbox",
                                     "stylebox", "text", "label", "sep"};
const char* const ICONIC_TYPES[] = {"btn", "tgl", "radio", "split"};

bool isIconic(const std::string& type)
{
    for (const char* t : ICONIC_TYPES)
        if (type == t) return true;
    return false;
}

// Icon ids look like "tool-pointer": at least one hyphen, lower-case, digits
// allowed. A control-type code ("btn") has no hyphen and so cannot be mistaken
// for one, which is what lets both live in the same Notes cell.
bool looksLikeIconId(const std::string& s)
{
    if (s.find('-') == std::string::npos) return false;
    if (s.front() == '-' || s.back() == '-') return false;
    for (char ch : s)
        if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-')) return false;
    return true;
}

std::vector<std::string> iconIdsIn(const std::string& cell)
{
    std::vector<std::string> out;
    for (const auto& c : codeSpans(cell))
        if (looksLikeIconId(c)) out.push_back(c);
    return out;
}

// A menu says "Print…" where a toolbar button says "Print": the ellipsis is
// the menu's promise of a dialog, not part of the command's name. §4.1's check
// that a dropped control is still on a menu compares the names without it.
std::string withoutEllipsis(std::string s)
{
    static const std::string dots = "\xE2\x80\xA6"; // "…"
    if (s.size() >= dots.size() && s.compare(s.size() - dots.size(), dots.size(), dots) == 0)
        s.erase(s.size() - dots.size());
    return trim(s);
}

struct TypeSpec {
    std::string type;
    int count = 1;
};

TypeSpec parseType(const std::string& cell)
{
    TypeSpec t;
    t.type = firstCode(cell);
    static const std::regex mult("\xC3\x97\\s*([0-9]+)"); // "×4"
    std::smatch m;
    if (std::regex_search(cell, m, mult)) t.count = std::stoi(m[1]);
    return t;
}

bool isNumber(const std::string& s)
{
    if (s.empty()) return false;
    for (char ch : s)
        if (ch < '0' || ch > '9') return false;
    return true;
}

// "Open Recent ▸" / "New ▸ (Drawing, Presentation)" / "Save `[Ctrl+S]`" / "—"
json::Value parseMenuItem(const std::string& raw)
{
    std::string s = trim(stripEmphasis(raw));
    std::string shortcut;
    // Greedy, so that a shortcut which *is* a bracket parses: Bring to Front
    // is `[Ctrl+Shift+]]`, and "anything but a bracket" cannot match it. The
    // greedy form backtracks to the last "]`" in the cell, which is the one
    // that closes the shortcut.
    static const std::regex key("`\\[(.+)\\]`\\s*$");
    std::smatch m;
    if (std::regex_search(s, m, key)) {
        shortcut = m[1];
        s = trim(s.substr(0, std::size_t(m.position(0))));
    }
    if (s == "\xE2\x80\x94" || s.empty()) {
        json::Value v = json::Value::object();
        v.set("kind", json::Value::string("sep"));
        return v;
    }
    const auto arrow = s.find("\xE2\x96\xB8"); // ▸
    if (arrow != std::string::npos) {
        std::string label = trim(s.substr(0, arrow));
        std::string rest = trim(s.substr(arrow + 3));
        json::Value v = json::Value::object();
        v.set("kind", json::Value::string("submenu"));
        v.set("label", json::Value::string(label));
        v.set("id", json::Value::string(slug(label)));
        json::Value items = json::Value::array();
        if (rest.size() >= 2 && rest.front() == '(' && rest.back() == ')') {
            for (const auto& member : splitOn(rest.substr(1, rest.size() - 2), ",")) {
                if (member.empty()) continue;
                std::string label2 = member, key2;
                std::smatch m2;
                if (std::regex_search(label2, m2, key)) {
                    key2 = m2[1];
                    label2 = trim(label2.substr(0, std::size_t(m2.position(0))));
                }
                json::Value it = json::Value::object();
                it.set("kind", json::Value::string("item"));
                it.set("label", json::Value::string(label2));
                it.set("id", json::Value::string(slug(label2)));
                it.set("shortcut", json::strOrNull(key2));
                items.push(std::move(it));
            }
        }
        v.set("items", std::move(items));
        v.set("shortcut", json::strOrNull(shortcut));
        return v;
    }
    json::Value v = json::Value::object();
    v.set("kind", json::Value::string("item"));
    v.set("label", json::Value::string(s));
    v.set("id", json::Value::string(slug(s)));
    v.set("shortcut", json::strOrNull(shortcut));
    return v;
}

} // namespace

IconIndex readIconIndex(const std::string& path)
{
    IconIndex idx;
    std::ifstream f(path);
    if (!f) return idx;
    std::ostringstream buf;
    buf << f.rdbuf();
    const std::string s = buf.str();
    idx.loaded = true;
    // index.json is ours and one object per line, so a line scan is honest here
    // and saves a JSON parser this tool would use exactly once.
    static const std::regex row("\"name\": \"([^\"]+)\".*\"hint\": \"([^\"]*)\"");
    for (auto it = std::sregex_iterator(s.begin(), s.end(), row);
         it != std::sregex_iterator(); ++it) {
        idx.names.insert((*it)[1]);
        if (!(*it)[2].str().empty()) idx.withHint.insert((*it)[1]);
    }
    return idx;
}

json::Value buildUiSpec(const md::Doc& ui, const md::Doc& tokensDoc,
                        const std::string& parityPath, const IconIndex& icons, Lint& lint)
{
    json::Value spec = json::Value::object();
    spec.set("$generatedBy", json::Value::string("tools/specgen"));
    spec.set("$source", json::Value::string("docs/UI-SPEC.md"));
    spec.set("$note",
             json::Value::string("Generated. Edit docs/UI-SPEC.md and rebuild; never "
                                 "hand-edit this file."));
    spec.set("scale", json::Value::string("100%"));

    // ----------------------------------------------------------- vocabulary ---
    std::set<std::string> toolbarVocab, panelVocab;
    {
        json::Value vocab = json::Value::object();
        for (std::size_t idx = 0; idx < 2; ++idx) {
            const md::Table& t = ui.table("1.1", idx);
            for (const auto& row : t.rows) {
                const std::string code = firstCode(t.cell(row, 0));
                if (code.empty()) continue;
                json::Value v = json::Value::object();
                v.set("control", json::Value::string(stripEmphasis(t.cell(row, 1))));
                v.set("metrics", json::strOrNull(dashToEmpty(t.cell(row, 2))));
                v.set("surface", json::Value::string(idx == 0 ? "toolbar" : "panel"));
                vocab.set(code, std::move(v));
                (idx == 0 ? toolbarVocab : panelVocab).insert(code);
            }
        }
        spec.set("controlVocabulary", std::move(vocab));
    }
    for (const char* t : TOOLBAR_TYPES)
        if (!toolbarVocab.count(t))
            lint.fail("§1.1", std::string("toolbar vocabulary is missing `") + t + "`");

    // -------------------------------------------------------------- regions ---
    {
        json::Value regions = json::Value::array();
        const md::Table& t = ui.table("2.2");
        for (const auto& row : t.rows) {
            if (stripEmphasis(t.cell(row, 0)).empty()) continue;
            json::Value v = json::Value::object();
            v.set("region", json::Value::string(stripEmphasis(t.cell(row, 0))));
            v.set("size", json::Value::string(stripCode(t.cell(row, 1))));
            v.set("resizable", json::Value::string(dashToEmpty(t.cell(row, 2))));
            v.set("collapsible", json::Value::string(dashToEmpty(t.cell(row, 3))));
            v.set("notes", json::strOrNull(dashToEmpty(t.cell(row, 4))));
            regions.push(std::move(v));
        }
        spec.set("regions", std::move(regions));
    }

    // ------------------------------------------------------------- menu bar ---
    long long menuItemCount = 0;
    std::map<std::string, std::string> shortcutOwner;
    {
        json::Value menus = json::Value::array();
        const md::Table& t = ui.table("3");
        for (const auto& row : t.rows) {
            const std::string label = stripEmphasis(t.cell(row, 0));
            if (label.empty()) continue;
            json::Value m = json::Value::object();
            m.set("label", json::Value::string(label));
            m.set("id", json::Value::string(slug(label)));
            json::Value items = json::Value::array();
            for (const auto& piece : splitOn(t.cell(row, 1), "\xC2\xB7")) { // "·"
                if (piece.empty()) continue;
                json::Value item = parseMenuItem(piece);
                items.push(item);
            }
            m.set("items", items);
            menus.push(std::move(m));
        }
        spec.set("menus", std::move(menus));
    }
    // Re-walk the emitted menus for counts and duplicate shortcuts. Doing it
    // from the JSON rather than from the markdown means the check sees exactly
    // what the app will see.
    std::set<std::string> menuCommands; // every menu label, "…" trimmed
    {
        const std::string dumped = spec.dump();
        // §4.1's promise — a control dropped from the default row is still a
        // command on a menu — is checked against this. Only the menus have
        // been emitted so far, so every `label` in the dump is one of theirs.
        static const std::regex lab("\"label\": \"([^\"]+)\"");
        for (auto it = std::sregex_iterator(dumped.begin(), dumped.end(), lab);
             it != std::sregex_iterator(); ++it)
            menuCommands.insert(withoutEllipsis((*it)[1]));
        static const std::regex sc("\"shortcut\": \"([^\"]+)\"");
        for (auto it = std::sregex_iterator(dumped.begin(), dumped.end(), sc);
             it != std::sregex_iterator(); ++it) {
            const std::string key = (*it)[1];
            if (shortcutOwner.count(key))
                lint.fail("§3", "shortcut " + key + " is used twice");
            else
                shortcutOwner[key] = "menu";
        }
        static const std::regex item("\"kind\": \"item\"");
        menuItemCount = std::distance(
            std::sregex_iterator(dumped.begin(), dumped.end(), item), std::sregex_iterator());
    }

    // ------------------------------------------------------- fixed toolbars ---
    std::set<std::string> namedIcons;
    auto readToolbar = [&](const char* section, const char* key) {
        json::Value out = json::Value::array();
        const md::Table& t = ui.table(section);
        const int cN = t.col({"#"});
        const int cLabel = t.col({"Control"});
        const int cType = t.col({"Type"});
        const int cIcon = t.col({"Icon"});
        const int cKey = t.col({"Shortcut"});
        const int cNotes = t.col({"Notes"});
        // §4.1's column. Only §4 has one; a toolbar without it is all default,
        // which is what `hasDefaultColumn` being false says downstream.
        const int cDefault = t.col({"Default"});
        const bool hasDefaultColumn = cDefault >= 0;
        int defaults = 0;
        int expect = 1;
        for (const auto& row : t.rows) {
            if (firstCode(t.cell(row, cLabel)) == "sep") {
                json::Value v = json::Value::object();
                v.set("kind", json::Value::string("sep"));
                out.push(std::move(v));
                continue;
            }
            const std::string n = stripEmphasis(t.cell(row, cN));
            if (!isNumber(n)) continue;
            if (std::stoi(n) != expect)
                lint.fail(std::string("§") + section,
                          "control numbering jumps at #" + n + " (expected "
                              + std::to_string(expect) + ")");
            ++expect;
            const TypeSpec ts = parseType(t.cell(row, cType));
            json::Value v = json::Value::object();
            v.set("kind", json::Value::string("control"));
            v.set("n", json::Value::integer(std::stoll(n)));
            v.set("label", json::Value::string(stripEmphasis(t.cell(row, cLabel))));
            v.set("type", json::strOrNull(ts.type));
            if (ts.count > 1) v.set("count", json::Value::integer(ts.count));
            const std::string icon = firstCode(dashToEmpty(t.cell(row, cIcon)));
            v.set("icon", json::strOrNull(icon));
            if (!icon.empty()) namedIcons.insert(icon);
            v.set("shortcut", json::strOrNull(dashToEmpty(stripCode(t.cell(row, cKey)))));
            v.set("notes", json::strOrNull(dashToEmpty(t.cell(row, cNotes))));
            // §4.1: the row a window opens with, and the promise that goes
            // with leaving a control off it. A toolbar with no Default column
            // is carried whole, so every control on it is in its default set.
            const std::string label = stripEmphasis(t.cell(row, cLabel));
            const bool inDefaultSet =
                !hasDefaultColumn || !trim(dashToEmpty(t.cell(row, cDefault))).empty();
            v.set("default", json::Value::boolean(inDefaultSet));
            if (inDefaultSet) {
                ++defaults;
            } else if (!menuCommands.count(withoutEllipsis(label))) {
                lint.fail(std::string("§") + section + " " + label,
                          "is not in the default set and is not a command on any §3 menu, "
                          "so leaving it off the row would put it out of reach");
            }
            if (!ts.type.empty() && !toolbarVocab.count(ts.type))
                lint.fail(std::string("§") + section + " " + stripEmphasis(t.cell(row, cLabel)),
                          "control type `" + ts.type + "` is not in the §1.1 toolbar vocabulary");
            if (isIconic(ts.type) && icon.empty())
                lint.fail(std::string("§") + section + " " + stripEmphasis(t.cell(row, cLabel)),
                          "a `" + ts.type + "` needs an icon");
            out.push(std::move(v));
        }
        if (hasDefaultColumn && defaults == 0)
            lint.fail(std::string("§") + section,
                      "has a Default column and nothing marked in it, which would open "
                      "the window with an empty row");
        spec.set(key, std::move(out));
    };
    readToolbar("4", "standardToolbar");
    readToolbar("5", "attributesToolbar");
    readToolbar("6", "arrangeToolbar");
    // §6.1's fourth toolbar. It is nested under §6 rather than given a
    // section of its own because the numbering has nowhere between §6 and §7
    // to put one, and every cross-reference to §6 means the Arrange table --
    // which is still that section's first table, so the line above is
    // unaffected.
    readToolbar("6.1", "publicationsToolbar");

    // ------------------------------------------------------------ tools rail ---
    std::map<std::string, std::string> railTools; // id -> label
    std::set<std::string> flyoutGroups;
    int railButtons = 0, railSeps = 0;
    {
        json::Value rail = json::Value::array();
        const md::Table& t = ui.table("7.1");
        std::map<std::string, std::string> keyOwner;
        for (const auto& row : t.rows) {
            const std::string n = stripEmphasis(t.cell(row, 0));
            const std::string rawLabel = t.cell(row, 1);
            if (firstCode(rawLabel) == "sep") {
                json::Value v = json::Value::object();
                v.set("kind", json::Value::string("sep"));
                rail.push(std::move(v));
                ++railSeps;
                continue;
            }
            if (!isNumber(n)) continue;
            std::string label = stripEmphasis(rawLabel);
            const auto arrow = label.find("\xE2\x96\xB8");
            if (arrow != std::string::npos) label = trim(label.substr(0, arrow));
            const std::string id = slug(label);
            ++railButtons;
            railTools[id] = label;

            json::Value v = json::Value::object();
            v.set("kind", json::Value::string("tool"));
            v.set("n", json::Value::integer(std::stoll(n)));
            v.set("label", json::Value::string(label));
            v.set("id", json::Value::string(id));
            v.set("icon", json::Value::string("tool-" + id));
            namedIcons.insert("tool-" + id);

            json::Value members = json::Value::array();
            const std::string memberCell = dashToEmpty(t.cell(row, 2));
            if (!memberCell.empty()) {
                flyoutGroups.insert(id);
                for (const auto& raw : splitOn(memberCell, "\xC2\xB7")) {
                    if (raw.empty()) continue;
                    const std::string mLabel = stripEmphasis(raw);
                    std::string mIcon;
                    if (id == "smart-shapes") {
                        mIcon = "shape-" + slug(mLabel);
                    } else if (id == "picture-frame") {
                        std::string base = mLabel;
                        const std::string suffix = " Frame";
                        if (base.size() > suffix.size()
                            && base.compare(base.size() - suffix.size(), suffix.size(), suffix) == 0)
                            base = base.substr(0, base.size() - suffix.size());
                        mIcon = "shape-" + slug(base);
                    } else {
                        mIcon = "tool-" + slug(mLabel);
                        railTools[slug(mLabel)] = mLabel;
                    }
                    namedIcons.insert(mIcon);
                    json::Value m = json::Value::object();
                    m.set("label", json::Value::string(mLabel));
                    m.set("id", json::Value::string(slug(mLabel)));
                    m.set("icon", json::Value::string(mIcon));
                    members.push(std::move(m));
                }
            }
            v.set("flyout", json::Value::boolean(!memberCell.empty()));
            v.set("members", std::move(members));
            const std::string key = firstCode(t.cell(row, 3));
            v.set("key", json::strOrNull(key));
            if (!key.empty()) {
                if (keyOwner.count(key))
                    lint.fail("§7.1", "key " + key + " is used by both " + keyOwner[key]
                                          + " and " + label);
                else
                    keyOwner[key] = label;
                if (shortcutOwner.count(key))
                    lint.warn("§7.1", "tool key " + key + " is also a menu shortcut");
            }
            rail.push(std::move(v));
        }
        spec.set("toolsRail", std::move(rail));
    }
    // The stated rail height has to be the sum of its parts.
    {
        const int computed = railButtons * 26 + railSeps * 7 + 2 * 4;
        const std::string prose = ui.prose("7.1");
        static const std::regex stated(
            R"((\d+) buttons \+ (\d+) separators = \*\*(\d+)px\*\* tall)");
        std::smatch m;
        const std::string raw = ui.text();
        if (std::regex_search(raw, m, stated)) {
            if (std::stoi(m[1]) != railButtons || std::stoi(m[2]) != railSeps)
                lint.fail("§7.1", "prose says " + m[1].str() + " buttons + " + m[2].str()
                                      + " separators; the table has "
                                      + std::to_string(railButtons) + " + "
                                      + std::to_string(railSeps));
            if (std::stoi(m[3]) != computed)
                lint.fail("§7.1", "stated rail height " + m[3].str() + "px != "
                                      + std::to_string(railButtons) + "x26 + "
                                      + std::to_string(railSeps) + "x7 + 8 = "
                                      + std::to_string(computed) + "px");
        } else {
            lint.fail("§7.1", "the rail-height sentence is missing or has changed shape");
        }
        (void)prose;
    }

    // ------------------------------------------------------- context toolbars ---
    long long contextControls = 0;
    std::set<std::string> contextTools;
    {
        json::Value bars = json::Value::array();
        int previousLast = 0;
        for (const md::Heading* h : ui.sectionsMatching("9.", 3)) {
            const std::string num = h->number;
            std::string title = trim(h->title.substr(num.size()));
            const std::string id = slug(title);
            const std::string prefixLine = ui.lineMatching(num, "`Icons:");
            std::string prefix;
            {
                const std::string code = firstCode(prefixLine);
                if (code.rfind("Icons: ", 0) == 0) prefix = code.substr(7);
            }
            if (prefix.empty()) {
                lint.fail("§" + num, "no `Icons: <prefix>` line");
                continue;
            }
            std::vector<md::Table> tables = ui.tablesIn(h->from, h->to);
            if (tables.empty()) {
                lint.fail("§" + num, "\"" + title + "\" has no control table");
                continue;
            }
            const md::Table& t = tables.front();
            const int cN = t.col({"#"});
            const int cLabel = t.col({"Control"});
            const int cType = t.col({"Type"});
            const int cZone = t.col({"Zone"});
            const int cValues = t.col({"Values"});
            const int cDefault = t.col({"Default"});
            const int cNotes = t.col({"Notes"});

            json::Value controls = json::Value::array();
            int first = 0, last = 0, expect = 0;
            for (const auto& row : t.rows) {
                if (firstCode(t.cell(row, cLabel)) == "sep") {
                    json::Value v = json::Value::object();
                    v.set("kind", json::Value::string("sep"));
                    controls.push(std::move(v));
                    continue;
                }
                const std::string n = stripEmphasis(t.cell(row, cN));
                if (!isNumber(n)) continue;
                const int ni = std::stoi(n);
                if (!first) {
                    first = ni;
                    expect = ni;
                }
                if (ni != expect)
                    lint.fail("§" + num + " " + title,
                              "control numbering jumps at #" + n + " (expected "
                                  + std::to_string(expect) + ")");
                expect = ni + 1;
                last = ni;

                const std::string label = stripEmphasis(t.cell(row, cLabel));
                const TypeSpec ts = parseType(t.cell(row, cType));
                const std::string zone = dashToEmpty(t.cell(row, cZone));
                const std::string notes = dashToEmpty(t.cell(row, cNotes));
                const std::string values = dashToEmpty(t.cell(row, cValues));

                if (ts.type.empty())
                    lint.fail("§" + num + " " + label, "no control type");
                else if (!toolbarVocab.count(ts.type))
                    lint.fail("§" + num + " " + label,
                              "control type `" + ts.type
                                  + "` is not in the §1.1 toolbar vocabulary");
                if (zone != "A" && zone != "B" && zone != "B2" && zone != "C" && zone != "D")
                    lint.fail("§" + num + " " + label, "zone \"" + zone + "\" is not A/B/B2/C/D");
                if (!ts.type.empty() && ts.type != "btn" && ts.type != "label"
                    && ts.type != "sep" && dashToEmpty(t.cell(row, cDefault)).empty()
                    && trim(t.cell(row, cDefault)).empty())
                    lint.warn("§" + num + " " + label,
                              "a `" + ts.type + "` with an empty Default cell");

                // Icon resolution: explicit ids in Notes win; a radio run needs
                // one id per value; otherwise prefix + slug(label).
                json::Value iconList = json::Value::array();
                const std::vector<std::string> explicitIds = iconIdsIn(notes);
                if (ts.type == "radio") {
                    std::vector<std::string> vals;
                    for (const auto& v : splitOn(values, ",")) {
                        const std::string clean = trim(stripCode(v));
                        if (!clean.empty()) vals.push_back(clean);
                    }
                    if (int(explicitIds.size()) == ts.count) {
                        for (const auto& i : explicitIds) iconList.push(json::Value::string(i));
                    } else if (int(vals.size()) == ts.count) {
                        for (const auto& v : vals)
                            iconList.push(json::Value::string(prefix + "-" + slug(v)));
                    } else {
                        lint.fail("§" + num + " " + label,
                                  "a `radio` x" + std::to_string(ts.count) + " needs "
                                      + std::to_string(ts.count)
                                      + " values or that many explicit icon ids");
                    }
                } else if (isIconic(ts.type)) {
                    if (!explicitIds.empty())
                        iconList.push(json::Value::string(explicitIds.front()));
                    else
                        iconList.push(json::Value::string(prefix + "-" + slug(label)));
                }
                {
                    const std::string dumped = iconList.dump();
                    static const std::regex q("\"([^\"]+)\"");
                    for (auto it = std::sregex_iterator(dumped.begin(), dumped.end(), q);
                         it != std::sregex_iterator(); ++it)
                        namedIcons.insert((*it)[1]);
                }

                json::Value v = json::Value::object();
                v.set("kind", json::Value::string("control"));
                v.set("n", json::Value::integer(ni));
                v.set("label", json::Value::string(label));
                v.set("type", json::strOrNull(ts.type));
                v.set("count", json::Value::integer(ts.count));
                v.set("zone", json::strOrNull(zone));
                v.set("values", json::strOrNull(values));
                v.set("default", json::strOrNull(dashToEmpty(t.cell(row, cDefault))));
                v.set("notes", json::strOrNull(notes));
                v.set("selectionOnly", json::Value::boolean(contains(notes, "sel")));
                v.set("subSelectionOnly", json::Value::boolean(contains(notes, "sub")));
                v.set("icons", std::move(iconList));
                controls.push(std::move(v));
                ++contextControls;
            }

            json::Value bar = json::Value::object();
            bar.set("section", json::Value::string(num));
            bar.set("title", json::Value::string(title));
            bar.set("id", json::Value::string(id));
            bar.set("iconPrefix", json::Value::string(prefix));
            bar.set("extendsPrevious", json::Value::boolean(first > 1));
            bar.set("intro", json::strOrNull(ui.prose(num)));
            bar.set("controls", std::move(controls));
            bars.push(std::move(bar));
            contextTools.insert(id);

            if (first > 1 && first != previousLast + 1)
                lint.fail("§" + num + " " + title,
                          "this table continues the one before it but starts at #"
                              + std::to_string(first) + ", not #"
                              + std::to_string(previousLast + 1));
            previousLast = last;
        }
        spec.set("contextToolbars", std::move(bars));
    }

    // -------------------------------------------------- selection overlays ---
    {
        json::Value overlays = json::Value::array();
        const md::Table& t = ui.table("10");
        for (const auto& row : t.rows) {
            const std::string selection = stripEmphasis(t.cell(row, 0));
            if (selection.empty()) continue;
            json::Value v = json::Value::object();
            v.set("selection", json::Value::string(selection));
            v.set("id", json::Value::string(slug(selection)));
            v.set("appends", json::Value::string(t.cell(row, 1)));
            json::Value ids = json::Value::array();
            for (const auto& i : iconIdsIn(t.cell(row, 1))) {
                ids.push(json::Value::string(i));
                namedIcons.insert(i);
            }
            v.set("icons", std::move(ids));
            overlays.push(std::move(v));
        }
        spec.set("selectionOverlays", std::move(overlays));
    }

    // ------------------------------------------------------------ the dock ---
    std::set<std::string> tabbedPanels;
    {
        json::Value dock = json::Value::object();
        json::Value groups = json::Value::array();
        // Group table: | Group | Default height | Tabs | Side | Title |
        //
        // The fourth column is JAN-509's, and it carries which dock area the
        // group comes up in. Three groups sharing the right-hand column was
        // implicit in the window's code until then, which is exactly how the
        // left area ended up with nothing in it and no row of this table
        // saying so. An empty cell reads as "right", so the column is a
        // statement about group 4 and not a migration of the other three.
        for (const auto& row : ui.table("11.1", 0).rows) {
            const md::Table& t = ui.table("11.1", 0);
            const std::string name = stripEmphasis(t.cell(row, 0));
            if (name.empty() || name == "Group") continue;
            json::Value g = json::Value::object();
            g.set("group", json::Value::string(name));
            g.set("defaultHeight", json::Value::string(t.cell(row, 1)));
            json::Value tabs = json::Value::array();
            for (const auto& tab : splitOn(t.cell(row, 2), "\xC2\xB7")) {
                if (tab.empty()) continue;
                tabs.push(json::Value::string(tab));
                tabbedPanels.insert(tab);
            }
            g.set("tabs", std::move(tabs));
            const std::string side = stripEmphasis(t.cell(row, 3));
            g.set("side", json::Value::string(side.empty() ? "right" : side));
            // The fifth is JAN-1010's: the one word the group's header reads.
            g.set("title", json::Value::string(stripEmphasis(t.cell(row, 4))));
            groups.push(std::move(g));
        }
        dock.set("groups", std::move(groups));

        // Bottom dock: | Mode | Tabs | Default |
        json::Value bottom = json::Value::array();
        {
            const md::Table& t = ui.table("11.1", 1);
            for (const auto& row : t.rows) {
                const std::string mode = stripEmphasis(t.cell(row, 0));
                if (mode.empty()) continue;
                json::Value b = json::Value::object();
                b.set("mode", json::Value::string(mode));
                json::Value tabs = json::Value::array();
                for (const auto& tab : splitOn(dashToEmpty(t.cell(row, 1)), "\xC2\xB7")) {
                    if (tab.empty()) continue;
                    tabs.push(json::Value::string(tab));
                    tabbedPanels.insert(tab);
                }
                b.set("tabs", std::move(tabs));
                b.set("default", json::Value::string(t.cell(row, 2)));
                bottom.push(std::move(b));
            }
        }
        dock.set("bottom", std::move(bottom));

        // Rail overlays: | Panel | Opens as | Default width |
        json::Value railPanels = json::Value::array();
        {
            const md::Table& t = ui.table("11.1", 2);
            for (const auto& row : t.rows) {
                const std::string name = stripEmphasis(t.cell(row, 0));
                if (name.empty()) continue;
                json::Value v = json::Value::object();
                v.set("panel", json::Value::string(name));
                v.set("opensAs", json::Value::string(t.cell(row, 1)));
                v.set("defaultWidth", json::Value::string(t.cell(row, 2)));
                railPanels.push(std::move(v));
                tabbedPanels.insert(name);
            }
        }
        dock.set("railPanels", std::move(railPanels));

        // Panel aliases (§11.4)
        std::map<std::pair<std::string, std::string>, std::string> alias;
        for (const auto& row : ui.table("11.4").rows) {
            const md::Table& t = ui.table("11.4");
            const std::string panel = stripEmphasis(t.cell(row, 0));
            if (panel.empty() || panel == "Panel") continue;
            const std::string icon = firstCode(t.cell(row, 2));
            if (icon.empty()) continue;
            alias[{panel, stripEmphasis(t.cell(row, 1))}] = icon;
        }

        // Panels (§11.3), one #### heading each
        json::Value panels = json::Value::array();
        long long panelControls = 0;
        const md::Heading& h113 = ui.section("11.3");
        for (const auto& h : ui.headings()) {
            if (h.level != 4 || h.from <= h113.from || h.from >= h113.to) continue;
            const auto dashAt = h.title.find("\xE2\x80\x94"); // em dash
            const std::string name =
                trim(dashAt == std::string::npos ? h.title : h.title.substr(0, dashAt));
            const std::string placement =
                dashAt == std::string::npos ? std::string() : trim(h.title.substr(dashAt + 3));
            const auto tables = ui.tablesIn(h.from, h.to);
            if (tables.empty()) {
                lint.fail("§11.3", "panel \"" + name + "\" has no control table");
                continue;
            }
            const md::Table& t = tables.front();
            json::Value controls = json::Value::array();
            for (const auto& row : t.rows) {
                const std::string label = stripEmphasis(t.cell(row, 0));
                if (label.empty() || label == "Control") continue;
                const TypeSpec ts = parseType(t.cell(row, 1));
                const std::string values = dashToEmpty(t.cell(row, 2));
                if (ts.type.empty())
                    lint.fail("§11.3 " + name + "/" + label, "no control type");
                else if (!toolbarVocab.count(ts.type) && !panelVocab.count(ts.type))
                    lint.fail("§11.3 " + name + "/" + label,
                              "control type `" + ts.type + "` is not in the §1.1 vocabulary");
                else if (ts.type == "check" || ts.type == "seg" || ts.type == "grid"
                         || ts.type == "tree" || ts.type == "strip" || ts.type == "sheet"
                         || ts.type == "curve" || ts.type == "anchor"
                         || ts.type == "compound") {
                    // panel-only, correct here
                }

                json::Value iconList = json::Value::array();
                if (ts.type == "btn" || ts.type == "tgl") {
                    const auto it = alias.find({name, label});
                    const std::string icon =
                        it != alias.end() ? it->second : "act-" + slug(label);
                    iconList.push(json::Value::string(icon));
                    namedIcons.insert(icon);
                } else if (ts.type == "radio") {
                    const auto ids = iconIdsIn(values);
                    if (int(ids.size()) != ts.count)
                        lint.fail("§11.3 " + name + "/" + label,
                                  "a panel `radio` x" + std::to_string(ts.count)
                                      + " must name that many icon ids in its Values cell");
                    for (const auto& i : ids) {
                        iconList.push(json::Value::string(i));
                        namedIcons.insert(i);
                    }
                }

                json::Value v = json::Value::object();
                v.set("label", json::Value::string(label));
                v.set("type", json::strOrNull(ts.type));
                v.set("count", json::Value::integer(ts.count));
                v.set("values", json::strOrNull(values));
                v.set("icons", std::move(iconList));
                controls.push(std::move(v));
                ++panelControls;
            }
            json::Value p = json::Value::object();
            p.set("name", json::Value::string(name));
            p.set("id", json::Value::string(slug(name)));
            p.set("placement", json::strOrNull(placement));
            p.set("tabIcon", json::Value::string("panel-" + slug(name)));
            namedIcons.insert("panel-" + slug(name));
            p.set("controls", std::move(controls));
            panels.push(std::move(p));
        }
        dock.set("panels", panels);
        spec.set("dock", std::move(dock));

        // Every tabbed panel needs a control table, and every table a home.
        std::set<std::string> documented;
        {
            const std::string dumped = panels.dump();
            static const std::regex nameRe("\"name\": \"([^\"]+)\"");
            for (auto it = std::sregex_iterator(dumped.begin(), dumped.end(), nameRe);
                 it != std::sregex_iterator(); ++it)
                documented.insert((*it)[1]);
        }
        for (const auto& tab : tabbedPanels)
            if (!documented.count(tab))
                lint.fail("§11.3", "panel \"" + tab + "\" has a tab but no control table");
        for (const auto& p : documented)
            if (!tabbedPanels.count(p))
                lint.fail("§11.1", "panel \"" + p + "\" is documented but has no tab");

        json::Value counts = json::Value::object();
        counts.set("panels", json::Value::integer((long long)documented.size()));
        counts.set("panelControls", json::Value::integer(panelControls));
        spec.set("panelCounts", std::move(counts));

        // The §11.1 prose states the panel count; keep it true.
        static const std::regex stated(R"((\d+) panels in all)");
        std::smatch m;
        const std::string raw = ui.text();
        if (std::regex_search(raw, m, stated)) {
            if (std::size_t(std::stoi(m[1])) != documented.size())
                lint.fail("§11.1", "prose says " + m[1].str() + " panels; §11.3 documents "
                                       + std::to_string(documented.size()));
        } else {
            lint.fail("§11.1", "the panel-count sentence is missing");
        }
    }

    // ---------------------------------------------------- status and hints ---
    {
        json::Value segments = json::Value::array();
        const md::Table& t = ui.table("13.5");
        for (const auto& row : t.rows) {
            if (!isNumber(stripEmphasis(t.cell(row, 0)))) continue;
            json::Value v = json::Value::object();
            v.set("n", json::Value::integer(std::stoll(stripEmphasis(t.cell(row, 0)))));
            v.set("segment", json::Value::string(stripEmphasis(t.cell(row, 1))));
            v.set("width", json::Value::string(t.cell(row, 2)));
            v.set("contents", json::Value::string(t.cell(row, 3)));
            segments.push(std::move(v));
        }
        spec.set("statusBar", std::move(segments));

        json::Value hints = json::Value::array();
        const md::Table& ht = ui.table("13.6");
        std::set<std::string> hinted;
        for (const auto& row : ht.rows) {
            const std::string tool = stripEmphasis(ht.cell(row, 0));
            if (tool.empty() || tool == "Tool") continue;
            json::Value v = json::Value::object();
            v.set("tool", json::Value::string(tool));
            v.set("id", json::Value::string(slug(tool)));
            v.set("hint", json::Value::string(ht.cell(row, 1)));
            hints.push(std::move(v));
            hinted.insert(slug(tool));
        }
        spec.set("toolHints", std::move(hints));
        for (const auto& [id, label] : railTools)
            if (!hinted.count(id)) lint.warn("\xC2\xA7" "13.6", "no idle hint for " + label);
    }

    // ---------------------------------------------- modal studios and dialogs ---
    // §14's entries are rows in one table rather than 26 headings, so their
    // numbers are collected here and fed to the cross-reference check below.
    std::set<std::string> virtualSections;
    {
        json::Value dialogs = json::Value::array();
        const md::Table& t = ui.table("14");
        for (const auto& row : t.rows) {
            const std::string n = stripEmphasis(t.cell(row, 0));
            if (n.empty() || n == "#") continue;
            json::Value v = json::Value::object();
            v.set("section", json::Value::string(n));
            v.set("window", json::Value::string(stripEmphasis(t.cell(row, 1))));
            v.set("openedFrom", json::Value::string(t.cell(row, 2)));
            v.set("phase", json::Value::string(stripEmphasis(t.cell(row, 3))));
            v.set("shape", json::Value::string(t.cell(row, 4)));
            virtualSections.insert(n);
            dialogs.push(std::move(v));
        }
        spec.set("dialogs", std::move(dialogs));
    }

    // ------------------------------------------------------------- icon lint ---
    if (icons.loaded) {
        for (const auto& name : namedIcons) {
            if (!icons.names.count(name))
                lint.fail("assets/icons", "the spec names `" + name + "` but " + name
                                              + ".svg does not exist");
            else if (!icons.withHint.count(name))
                lint.warn("assets/icons", name + " has no hint-bar string");
        }
    } else {
        lint.warn("assets/icons", "index.json not found; icon existence not checked");
    }

    // -------------------------------------------- parity section B coverage ---
    {
        std::ifstream f(parityPath);
        if (!f) {
            lint.warn("FEATURE-PARITY.md", "not found; tool coverage not checked");
        } else {
            std::ostringstream buf;
            buf << f.rdbuf();
            const std::string parity = buf.str();
            const auto from = parity.find("## B.");
            const auto to = parity.find("## C.");
            if (from == std::string::npos || to == std::string::npos) {
                lint.warn("FEATURE-PARITY.md", "section B not found");
            } else {
                std::istringstream sec(parity.substr(from, to - from));
                std::string line;
                while (std::getline(sec, line)) {
                    if (line.empty() || line.front() != '|') continue;
                    if (contains(line, "| ---")) continue;
                    std::string first = splitOn(line.substr(1), "|").front();
                    first = stripEmphasis(first);
                    if (first.empty() || first == "Tool") continue;
                    // A row may name several tools ("Picture Frame / Picture") or
                    // carry a parenthetical, and one row is satisfied by a context
                    // toolbar rather than a rail slot (Node / Curve edit, §7.1).
                    std::string cleaned;
                    bool skip = false;
                    for (char ch : first) {
                        if (ch == '(') skip = true;
                        if (!skip) cleaned += ch;
                        if (ch == ')') skip = false;
                    }
                    // "QuickShapes flyout -> Smart Shapes" names our term after
                    // the arrow; take that side.
                    const auto arrowAt = cleaned.find("\xE2\x86\x92");
                    if (arrowAt != std::string::npos) cleaned = cleaned.substr(arrowAt + 3);
                    bool hit = false;
                    for (const auto& piece : splitOn(cleaned, "/")) {
                        std::string name = trim(piece);
                        const std::string suffix = " flyout";
                        if (name.size() > suffix.size()
                            && name.compare(name.size() - suffix.size(), suffix.size(), suffix)
                                   == 0)
                            name = trim(name.substr(0, name.size() - suffix.size()));
                        if (name == "QuickShapes") name = "Smart Shapes";
                        if (name == "Node" || name == "Curve edit") name = "Curve";
                        if (name == "Text on a Path") name = "Path Text";
                        const std::string id = slug(name);
                        if (railTools.count(id) || contextTools.count(id)) hit = true;
                        // "Pointer" also covers "Pointer - one object selected".
                        for (const auto& ct : contextTools)
                            if (ct.rfind(id + "-", 0) == 0) hit = true;
                    }
                    if (!hit)
                        lint.fail("§7.1", "FEATURE-PARITY §B row \"" + first
                                              + "\" has no Tools-rail slot and no context toolbar");
                }
            }
        }
    }

    // ----------------------------------------------- cross-reference check ---
    {
        static const std::regex ref("(\\w+ )?\xC2\xA7(\\d+(?:\\.\\d+)?)");
        const std::string raw = ui.text();
        for (auto it = std::sregex_iterator(raw.begin(), raw.end(), ref);
             it != std::sregex_iterator(); ++it) {
            const std::string prefix = trim((*it)[1]);
            const std::string number = (*it)[2];
            if (prefix == "tokens") {
                if (!tokensDoc.hasSection(number))
                    lint.fail("cross-reference",
                              "tokens \xC2\xA7" + number + " does not exist in DESIGN-TOKENS.md");
            } else if (!ui.hasSection(number) && !virtualSections.count(number)) {
                lint.fail("cross-reference", "\xC2\xA7" + number + " does not exist in UI-SPEC.md");
            }
        }
    }

    // ------------------------------------------------------------- counts ---
    {
        json::Value counts = json::Value::object();
        counts.set("menuItems", json::Value::integer(menuItemCount));
        counts.set("contextToolbars", json::Value::integer((long long)contextTools.size()));
        counts.set("contextControls", json::Value::integer(contextControls));
        counts.set("toolsRailSlots", json::Value::integer(railButtons));
        counts.set("iconsNamed", json::Value::integer((long long)namedIcons.size()));
        spec.set("counts", std::move(counts));
    }
    return spec;
}
