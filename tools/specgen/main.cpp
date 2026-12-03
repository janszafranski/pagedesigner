// just a... PAGEdesigner — spec builder.
//
//   specgen <repo-root>            docs/*.md -> spec/*.json, then lint
//   specgen <repo-root> --check    lint only, write nothing
//
// Run by cmake --build; see tools/CMakeLists.txt. The markdown in docs/ is the
// single source of truth. This tool never edits it: when a check fails, the
// prose is what is wrong.

#include "Spec.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::cerr << "usage: specgen <repo-root> [--check]\n";
        return 2;
    }
    const fs::path root = argv[1];
    bool checkOnly = false;
    for (int i = 2; i < argc; ++i)
        if (std::string(argv[i]) == "--check") checkOnly = true;

    Lint lint;
    json::Value uiSpec, tokens;
    try {
        const md::Doc ui((root / "docs/UI-SPEC.md").string());
        const md::Doc tok((root / "docs/DESIGN-TOKENS.md").string());
        const IconIndex icons = readIconIndex((root / "assets/icons/index.json").string());
        uiSpec = buildUiSpec(ui, tok, (root / "docs/FEATURE-PARITY.md").string(), icons, lint);
        tokens = buildTokens(tok, lint);
    } catch (const std::exception& e) {
        std::cerr << "specgen: " << e.what() << "\n";
        return 1;
    }

    for (const auto& p : lint.problems)
        std::cerr << (p.error ? "FAIL  " : "warn  ") << p.where << ": " << p.msg << "\n";

    const std::string dumped = uiSpec.dump();
    // The counts live in two objects near the end; search from there so a key
    // that is also a top-level array ("contextToolbars") reads as a number.
    const auto countsAt = std::min(dumped.find("\"panelCounts\""), dumped.find("\"counts\""));
    auto count = [&](const char* key) {
        const auto at = dumped.find(std::string("\"") + key + "\": ", countsAt);
        if (at == std::string::npos) return std::string("?");
        const auto from = at + std::strlen(key) + 4;
        const auto to = dumped.find_first_of(",\n", from);
        return dumped.substr(from, to - from);
    };
    std::cout << count("menuItems") << " menu items \xC2\xB7 " << count("contextToolbars")
              << " context toolbars \xC2\xB7 " << count("contextControls") << " controls \xC2\xB7 "
              << count("toolsRailSlots") << " rail slots \xC2\xB7 " << count("panels")
              << " panels \xC2\xB7 " << count("panelControls") << " panel controls \xC2\xB7 "
              << count("iconsNamed") << " icons named\n";

    const std::size_t errors = lint.errors();
    if (!checkOnly && errors == 0) {
        fs::create_directories(root / "spec");
        {
            std::ofstream f(root / "spec/ui-spec.json");
            f << uiSpec.dump() << "\n";
        }
        {
            std::ofstream f(root / "spec/tokens.json");
            f << tokens.dump() << "\n";
        }
        std::cout << "specgen: wrote spec/ui-spec.json and spec/tokens.json\n";
    }
    std::cout << (errors == 0
                      ? "specgen: lint OK"
                            + (lint.problems.empty()
                                   ? std::string()
                                   : " (" + std::to_string(lint.problems.size()) + " warnings)")
                      : "specgen: " + std::to_string(errors) + " error(s)")
              << "\n";
    return errors == 0 ? 0 : 1;
}
