// Just enough markdown for the two spec documents: numbered headings, pipe
// tables, inline `code` spans and the prose between them. The markdown is the
// source of truth; this never writes it back.
#ifndef PAGEDESIGNER_MARKDOWN_H
#define PAGEDESIGNER_MARKDOWN_H

#include <initializer_list>
#include <string>
#include <vector>

namespace md {

struct Table {
    std::vector<std::string> header;
    std::vector<std::vector<std::string>> rows;
    std::size_t line = 0; // 1-based, for error messages

    // Index of the first column whose header matches any of `names`, else -1.
    int col(std::initializer_list<const char*> names) const;
    std::string cell(const std::vector<std::string>& row, int i) const;
};

struct Heading {
    int level = 0;
    std::string title;  // "9.11 Frame Text"
    std::string number; // "9.11"
    std::size_t from = 0, to = 0; // line range of the body, [from, to)
};

class Doc {
public:
    explicit Doc(const std::string& path);

    const std::string& text() const { return text_; }
    const std::vector<std::string>& lines() const { return lines_; }
    const std::vector<Heading>& headings() const { return headings_; }

    const Heading& section(const std::string& number) const; // throws if absent
    bool hasSection(const std::string& number) const;
    std::vector<const Heading*> sectionsMatching(const std::string& prefix, int level) const;

    std::vector<Table> tablesIn(std::size_t from, std::size_t to) const;
    const Table& table(const std::string& number, std::size_t index = 0) const;
    std::string prose(const std::string& number) const;
    std::string lineMatching(const std::string& number, const std::string& prefix) const;

private:
    std::string path_, text_;
    std::vector<std::string> lines_;
    std::vector<Heading> headings_;
    mutable std::vector<std::vector<Table>> tableCache_;
};

// ---------------------------------------------------------------- utilities ---

std::string trim(const std::string& s);
std::string slug(const std::string& s);
std::string stripEmphasis(const std::string& s);
std::vector<std::string> codeSpans(const std::string& s);
std::string firstCode(const std::string& s);
std::string stripCode(const std::string& s);
/// "—" and "" both mean "nothing stated".
std::string dashToEmpty(const std::string& s);
std::vector<std::string> splitOn(const std::string& s, const std::string& sep);
bool contains(const std::string& s, const std::string& needle);

} // namespace md

#endif
