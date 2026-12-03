# Build-time generators. Both are plain C++17 host tools with no Qt dependency,
# so a clean checkout needs nothing but CMake and a compiler to regenerate
# every generated artefact. See docs/ICONS.md §1 and docs/UI-SPEC.md §1.
add_executable(icongen
    icongen/main.cpp
    icongen/Build.cpp
    icongen/Geometry.cpp
    icongen/icons_tools.cpp
    icongen/icons_standard.cpp
    icongen/icons_page.cpp
    icongen/icons_text.cpp
    icongen/icons_object.cpp
    icongen/icons_colour.cpp
    icongen/icons_content.cpp
    icongen/icons_panels.cpp
    icongen/icons_actions.cpp
)
target_include_directories(icongen PRIVATE icongen)

add_executable(specgen
    specgen/main.cpp
    specgen/Markdown.cpp
    specgen/UiSpec.cpp
    specgen/Tokens.cpp
    specgen/Json.cpp
)
target_include_directories(specgen PRIVATE specgen)
