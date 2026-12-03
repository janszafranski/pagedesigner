# just a... PAGEdesigner
#
# At P0 this project holds the specification, the design tokens and the icon
# set, plus the two host tools that generate them. `cmake --build` regenerates
# every generated artefact; there is no manual step.
#
#   cmake -S . -B build
#   cmake --build build          # regenerates assets/icons/ and spec/*.json
#   ctest --test-dir build       # lints both, and reads the JSON back with Qt
#
# The application itself arrives in P1 as app/ (C++17 + Qt 6 Widgets) -- see
# docs/STACK.md. Qt is not required to build the generators.
cmake_minimum_required(VERSION 3.21)

file(STRINGS VERSION PAGEDESIGNER_VERSION LIMIT_COUNT 1)
project(pagedesigner VERSION 0.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

include(CTest)

add_subdirectory(tools)

# ---------------------------------------------------------------- generated ---
# The geometry table in tools/icongen is the source of truth for the icon set,
# and docs/UI-SPEC.md plus docs/DESIGN-TOKENS.md are the source of truth for the
# spec. Both run at build time so a stale artefact cannot be committed.

set(ICON_DIR ${CMAKE_SOURCE_DIR}/assets/icons)
set(SPEC_DIR ${CMAKE_SOURCE_DIR}/spec)

file(GLOB ICON_TABLE_SOURCES ${CMAKE_SOURCE_DIR}/tools/icongen/icons_*.cpp)

add_custom_command(
    OUTPUT ${ICON_DIR}/sprite.svg ${ICON_DIR}/index.json ${ICON_DIR}/icons.qrc
    COMMAND icongen ${ICON_DIR}
    DEPENDS icongen ${ICON_TABLE_SOURCES}
    COMMENT "icongen: generating the icon set from the geometry table"
    VERBATIM
)
add_custom_target(icons ALL DEPENDS ${ICON_DIR}/sprite.svg)

add_custom_command(
    OUTPUT ${SPEC_DIR}/ui-spec.json ${SPEC_DIR}/tokens.json
    COMMAND specgen ${CMAKE_SOURCE_DIR}
    DEPENDS specgen
            ${CMAKE_SOURCE_DIR}/docs/UI-SPEC.md
            ${CMAKE_SOURCE_DIR}/docs/DESIGN-TOKENS.md
            ${CMAKE_SOURCE_DIR}/docs/FEATURE-PARITY.md
            ${ICON_DIR}/index.json
    COMMENT "specgen: generating spec/ui-spec.json and spec/tokens.json"
    VERBATIM
)
add_custom_target(spec ALL DEPENDS ${SPEC_DIR}/ui-spec.json)

# -------------------------------------------------------------------- tests ---
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
