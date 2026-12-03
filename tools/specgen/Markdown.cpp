#include "Markdown.h"

#include <cctype>
#include <fstream>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace md {

std::string trim(const std::string& s)
{
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string stripEmphasis(const std::string& s)
{
    std::string o = s;
    for (const char* m : {"**", "*", "_"}) {
        std::string needle = m;
        std::size_t at;
        while ((at = o.find(needle)) != std::string::npos) o.erase(at, needle.size());
        if (needle == "*") break; // leave single underscores inside identifiers alone
    }
    return trim(o);
}

std::string slug(const std::string& s)
{
    std::string in = stripEmphasis(s);
    std::string o;
    bool lastDash = true; // suppress a leading dash
    for (std::size_t i = 0; i < in.size();) {
        unsigned char ch = (unsigned char)in[i];
        // Collapse any multi-byte sequence (en dash, em dash, accents) to a dash.
        if (ch >= 0x80) {
            std::size_t n = 1;
            while (i + n < in.size() && ((unsigned char)in[i + n] & 0xC0) == 0x80) ++n;
            i += n;
            if (!lastDash) { o += '-'; lastDash = true; }
            continue;
        }
        ++i;
        if (ch >= 'A' && ch <= 'Z') ch = (unsigned char)(ch - 'A' + 'a');
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) {
            o += char(ch);
            lastDash = false;
        } else if (!lastDash) {
            o += '-';
            lastDash = true;
        }
    }
    while (!o.empty() && o.back() == '-') o.pop_back();
    return o;
}

std::vector<std::string> codeSpans(const std::string& s)
{
    std::vector<std::string> out;
    std::size_t at = 0;
    while ((at = s.find('`', at)) != std::string::npos) {
        const auto end = s.find('`', at + 1);
        if (end == std::string::npos) break;
        out.push_back(s.substr(at + 1, end - at - 1));
        at = end + 1;
    }
    return out;
}

std::string firstCode(const std::string& s)
{
    const auto c = codeSpans(s);
    return c.empty() ? std::string() : c.front();
}

std::string stripCode(const std::string& s)
{
    std::string o;
    for (char ch : s)
        if (ch != '`') o += ch;
    return trim(o);
}

std::string dashToEmpty(const std::string& s)
{
    const std::string t = trim(s);
    return (t == "\xE2\x80\x94" || t == "-" || t == "\xE2\x80\x93") ? std::string() : t;
}

std::vector<std::string> splitOn(const std::string& s, const std::string& sep)
{
    std::vector<std::string> out;
    std::size_t at = 0;
    while (true) {
        const auto next = s.find(sep, at);
        if (next == std::string::npos) {
            out.push_back(trim(s.substr(at)));
            break;
        }
        out.push_back(trim(s.substr(at, next - at)));
        at = next + sep.size();
    }
    return out;
}

bool contains(const std::string& s, const std::string& needle)
{
    return s.find(needle) != std::string::npos;
}

// ------------------------------------------------------------------- Table ---

int Table::col(std::initializer_list<const char*> names) const
{
    for (const char* n : names) {
        for (std::size_t i = 0; i < header.size(); ++i) {
            std::string a = header[i], b = n;
            for (auto& ch : a) ch = char(std::tolower((unsigned char)ch));
            for (auto& ch : b) ch = char(std::tolower((unsigned char)ch));
            if (stripEmphasis(a) == b) return int(i);
        }
    }
    return -1;
}

std::string Table::cell(const std::vector<std::string>& row, int i) const
{
    if (i < 0 || std::size_t(i) >= row.size()) return {};
    return row[std::size_t(i)];
}

// --------------------------------------------------------------------- Doc ---

static std::vector<std::string> splitRow(const std::string& line)
{
    std::string s = trim(line);
    if (!s.empty() && s.front() == '|') s.erase(0, 1);
    if (!s.empty() && s.back() == '|') s.pop_back();
    std::vector<std::string> out;
    std::string cur;
    for (char ch : s) {
        if (ch == '|') {
            out.push_back(trim(cur));
            cur.clear();
        } else {
            cur += ch;
        }
    }
    out.push_back(trim(cur));
    return out;
}

static bool isDelimiterRow(const std::string& line)
{
    const std::string s = trim(line);
    if (s.size() < 3 || s.front() != '|') return false;
    for (char ch : s)
        if (ch != '|' && ch != '-' && ch != ':' && ch != ' ') return false;
    return true;
}

Doc::Doc(const std::string& path) : path_(path)
{
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot read " + path);
    std::ostringstream buf;
    buf << f.rdbuf();
    text_ = buf.str();

    std::istringstream in(text_);
    std::string line;
    while (std::getline(in, line)) lines_.push_back(line);

    static const std::regex head(R"(^(#{2,4})\s+(.+?)\s*$)");
    for (std::size_t i = 0; i < lines_.size(); ++i) {
        std::smatch m;
        if (!std::regex_match(lines_[i], m, head)) continue;
        Heading h;
        h.level = int(m[1].str().size());
        h.title = m[2];
        h.from = i + 1;
        const std::string first = splitOn(stripEmphasis(h.title), " ").front();
        std::string num;
        for (char ch : first)
            if ((ch >= '0' && ch <= '9') || ch == '.') num += ch;
        while (!num.empty() && num.back() == '.') num.pop_back();
        h.number = num;
        headings_.push_back(h);
    }
    for (std::size_t i = 0; i < headings_.size(); ++i) {
        headings_[i].to = lines_.size();
        for (std::size_t j = i + 1; j < headings_.size(); ++j) {
            if (headings_[j].level <= headings_[i].level) {
                headings_[i].to = headings_[j].from - 1;
                break;
            }
        }
    }
    tableCache_.resize(headings_.size());
}

bool Doc::hasSection(const std::string& number) const
{
    for (const auto& h : headings_)
        if (h.number == number) return true;
    return false;
}

const Heading& Doc::section(const std::string& number) const
{
    for (const auto& h : headings_)
        if (h.number == number) return h;
    throw std::runtime_error(path_ + ": no section " + number);
}

std::vector<const Heading*> Doc::sectionsMatching(const std::string& prefix, int level) const
{
    std::vector<const Heading*> out;
    for (const auto& h : headings_) {
        if (level && h.level != level) continue;
        if (h.number.rfind(prefix, 0) == 0 && h.number != prefix) out.push_back(&h);
    }
    return out;
}

std::vector<Table> Doc::tablesIn(std::size_t from, std::size_t to) const
{
    std::vector<Table> out;
    for (std::size_t i = from; i < to && i < lines_.size(); ++i) {
        if (trim(lines_[i]).empty() || trim(lines_[i]).front() != '|') continue;
        if (i + 1 >= lines_.size() || !isDelimiterRow(lines_[i + 1])) continue;
        Table t;
        t.line = i + 1;
        t.header = splitRow(lines_[i]);
        std::size_t j = i + 2;
        for (; j < to && j < lines_.size(); ++j) {
            const std::string s = trim(lines_[j]);
            if (s.empty() || s.front() != '|') break;
            t.rows.push_back(splitRow(lines_[j]));
        }
        out.push_back(std::move(t));
        i = j - 1;
    }
    return out;
}

const Table& Doc::table(const std::string& number, std::size_t index) const
{
    for (std::size_t k = 0; k < headings_.size(); ++k) {
        if (headings_[k].number != number) continue;
        if (tableCache_[k].empty())
            tableCache_[k] = tablesIn(headings_[k].from, headings_[k].to);
        if (index >= tableCache_[k].size())
            throw std::runtime_error(path_ + ": section " + number + " has no table #"
                                     + std::to_string(index));
        return tableCache_[k][index];
    }
    throw std::runtime_error(path_ + ": no section " + number);
}

std::string Doc::prose(const std::string& number) const
{
    const Heading& h = section(number);
    std::string out;
    for (std::size_t i = h.from; i < h.to && i < lines_.size(); ++i) {
        const std::string s = trim(lines_[i]);
        if (s.empty() || s.front() == '|' || s.front() == '>' || s.front() == '#') continue;
        if (!out.empty()) out += ' ';
        out += s;
    }
    return out;
}

std::string Doc::lineMatching(const std::string& number, const std::string& prefix) const
{
    const Heading& h = section(number);
    for (std::size_t i = h.from; i < h.to && i < lines_.size(); ++i) {
        const std::string s = trim(lines_[i]);
        if (s.rfind(prefix, 0) == 0) return s;
    }
    return {};
}

} // namespace md
