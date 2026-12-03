#ifndef PAGEDESIGNER_SPEC_H
#define PAGEDESIGNER_SPEC_H

#include "Json.h"
#include "Markdown.h"

#include <set>
#include <string>
#include <vector>

struct Problem {
    bool error = true;
    std::string where;
    std::string msg;
};

struct Lint {
    std::vector<Problem> problems;
    void fail(const std::string& where, const std::string& msg)
    {
        problems.push_back({true, where, msg});
    }
    void warn(const std::string& where, const std::string& msg)
    {
        problems.push_back({false, where, msg});
    }
    std::size_t errors() const
    {
        std::size_t n = 0;
        for (const auto& p : problems)
            if (p.error) ++n;
        return n;
    }
};

// Everything the icon set knows about itself, read back from the generated
// assets/icons/index.json so the spec is checked against what was actually
// emitted rather than against the geometry table's intent.
struct IconIndex {
    std::set<std::string> names;
    std::set<std::string> withHint;
    bool loaded = false;
};

IconIndex readIconIndex(const std::string& path);

json::Value buildUiSpec(const md::Doc& ui, const md::Doc& tokens, const std::string& parityPath,
                        const IconIndex& icons, Lint& lint);
json::Value buildTokens(const md::Doc& tokens, Lint& lint);

#endif
