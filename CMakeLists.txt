# just a... PAGEdesigner
#
# The application is app/ (C++17 + Qt 6 Widgets, see docs/STACK.md). Beside it
# sit the two host tools that generate the icon set and the specification JSON
# the application is built out of; `cmake --build` regenerates both, so there
# is no manual step and a stale artefact cannot be committed.
#
#   cmake -S . -B build
#   cmake --build build          # the app, assets/icons/ and spec/*.json
#   ctest --test-dir build       # lints, the model, and the running window
#   cmake --install build --prefix ~/.local
#
# Qt is not required to build the generators: configure with
# -DPAGEDESIGNER_BUILD_APP=OFF for that.
cmake_minimum_required(VERSION 3.21)

# decade.year month - increment, the whole collection's scheme. The file at the
# repository root is the only place it is written down; CMake's own
# project(VERSION) takes digits and dots only, so the increment becomes a third
# component there and PAGEDESIGNER_VERSION is the string a person ever sees.
file(STRINGS VERSION PAGEDESIGNER_VERSION LIMIT_COUNT 1)
string(STRIP "${PAGEDESIGNER_VERSION}" PAGEDESIGNER_VERSION)
if(NOT PAGEDESIGNER_VERSION MATCHES "^([0-9])\\.([0-9])([0-9][0-9])-([0-9][0-9])$")
    message(FATAL_ERROR "VERSION is \"${PAGEDESIGNER_VERSION}\", which is not D.YMM-NN "
                        "(for example 2.612-01).")
endif()
project(pagedesigner
        VERSION ${CMAKE_MATCH_1}.${CMAKE_MATCH_2}${CMAKE_MATCH_3}.${CMAKE_MATCH_4}
        LANGUAGES CXX)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             ${CMAKE_CURRENT_SOURCE_DIR}/VERSION)
message(STATUS "version ${PAGEDESIGNER_VERSION}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()
# MSVC, for the Windows build (JAN-977): the sources are UTF-8 with no BOM and
# use M_PI, which <cmath> only defines on request there; NOMINMAX keeps
# <windows.h> from turning std::min/std::max into macros; /bigobj because
# MainWindow.cpp is past the default section limit.
if(MSVC)
    add_compile_definitions(_USE_MATH_DEFINES NOMINMAX)
    add_compile_options(/utf-8 /bigobj /Zc:__cplusplus)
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

# ---------------------------------------------------------------- the app ---
option(PAGEDESIGNER_BUILD_APP "Build the Qt application (needs Qt 6)" ON)

if(PAGEDESIGNER_BUILD_APP)
    # 6.9 and not 6.5: `QImage::flipped(Qt::Orientations)` arrived in 6.9, and
    # app/src/ui/Paint.cpp and app/src/ui/Filters.cpp call it in four places --
    # so 6.5 was a floor this tree had not been able to meet for some time, and
    # nothing said so because it is only ever built against the 6.12 on Jan's
    # box. Measured on 2026-12-20 by the Hints workflow's first run, which
    # pinned 6.8.3 and got four `'class QImage' has no member named 'flipped'`
    # (JAN-866). Stating the real floor is the difference between a clone on
    # 6.8 configuring and then failing to compile, and being told at configure
    # time what it needs.
    find_package(Qt6 6.9 QUIET COMPONENTS Core Gui Widgets Network Svg PrintSupport Pdf Test)
    if(NOT Qt6_FOUND)
        message(FATAL_ERROR
            "Qt 6.9 or newer with the Widgets, Network, Svg, PrintSupport, Pdf and Test "
            "modules "
            "is needed to build the application.\n"
            "  Arch/CachyOS:       sudo pacman -S --needed qt6-base qt6-svg\n"
            "  Debian/Ubuntu:      sudo apt install qt6-base-dev libqt6svg6-dev\n"
            "Configure with -DPAGEDESIGNER_BUILD_APP=OFF to build only the generators.")
    endif()
    # The application reads spec/ and assets/icons/ at configure time, so the
    # generators have to have run. They are custom targets in this same build,
    # which CMake does not order across directories on its own -- the app's
    # build depends on them explicitly below.
    add_subdirectory(app)
    add_dependencies(pagedesigner-core icons spec)
endif()

# -------------------------------------------------------------------- tests ---
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
