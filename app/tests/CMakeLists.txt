# The application's tests.
#
# docs/FEATURE-PARITY.md's rule: a box is ticked when the behaviour works in
# the running application, driven by a test — not when the code exists. So
# tst_window builds the real window and drives it with real mouse and keyboard
# events, and the model tests drive the real model rather than a copy of it.

qt_standard_project_setup()

set(APP_TESTS
    tst_units      # the unit system
    tst_model      # pages, spreads, objects, undo with coalescing
    tst_imposition # auto-imposition: booklets, cards, labels, posters, folds
    tst_objects    # curves, Smart Shapes, the mesh warp, and arranging objects
    tst_colour     # the colour pipeline: CMYK, spot, schemes, separation, ICC
    tst_pictures   # the picture model: frames, crops, filters, cutout, QR codes
    tst_content    # tables, the spreadsheet, charts, calendars, events, merge
    tst_pagc       # our format, and the Python app's files
    tst_publish    # preflight, the print job, separations, marks, PDF and export
    tst_text       # the story, the styles, hyphenation and the flow
    tst_assets     # assets, the gallery, templates, theme layouts, How To
    tst_app        # preferences, fonts, autosave, layouts, updates, siblings
    tst_window     # the running window: shell, canvas, draw-type-save-reopen
    tst_ppp        # Serif .ppp, read-only
    tst_jai)       # a GRAPHICartist drawing, placed as a picture

foreach(test ${APP_TESTS})
    qt_add_executable(${test} ${test}.cpp)
    target_link_libraries(${test} PRIVATE pagedesigner-core Qt6::Test)
    target_compile_definitions(${test} PRIVATE
        PAGEDESIGNER_BINARY_DIR="${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME ${test} COMMAND ${test})
    # Offscreen, so the suite runs over ssh and in CI with no display, and so a
    # test cannot be affected by whatever window manager is running.
    set_tests_properties(${test} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false"
        TIMEOUT 180)
endforeach()

# The window is built out of spec/ui-spec.json, so its test is only meaningful
# once the generator has produced a current one.
set_tests_properties(tst_window PROPERTIES DEPENDS spec-lint)

# ----------------------------------------------------------------- the look
# The theme guard and the flat guard (JAN-245), which are this repository's
# `tools/check-theme.py` and `tools/check-flat.py`. Registered apart from the
# loop above because the environment is the point rather than an inconvenience:
#
#  * QT_QPA_PLATFORMTHEME=kde *and* QT_STYLE_OVERRIDE=darkly, so the window
#    comes up under Jan's own style — the only condition under which JAN-218's
#    menu bar fault exists. Every offscreen render the suite ever shot was under
#    Fusion, where the bar follows the application palette correctly, which is
#    exactly why that fault survived eighteen screenshots.
#
#    The override is explicit rather than left to the platform theme, and that
#    is the whole difference between a guard and a coincidence. With the theme
#    alone the style is read from `kdeglobals`, which means it is read from
#    whichever `$XDG_CONFIG_HOME` the run happens to have: Jan's session points
#    that at `~/.config-ii`, where `widgetStyle=Darkly`, but an agent run points
#    it at a `/tmp` sandbox and the plugin falls back to `breeze`. Measured —
#    this test reported a clean pass under breeze before the override was added.
#    `tst_theme` skips with a reason rather than passing if `darkly6.so` is not
#    on the machine at all, so a host without it cannot claim a success it did
#    not earn.
#  * Offscreen still, so it runs with no display like everything else: the
#    window is real and its pixels are read back with QWidget::grab, which is
#    what "build a real window" needs and all it needs.
#  * No HOME override. The scheme is read from a committed fixture through
#    JUSTA_SCHEME_FILE and the Appearance choice is written under a temporary
#    XDG_DATA_HOME that the test sets itself — so the run neither depends on
#    Jan's current wallpaper nor rewrites his suite-wide Appearance preference.
qt_add_executable(tst_theme tst_theme.cpp)
target_link_libraries(tst_theme PRIVATE pagedesigner-core Qt6::Test)
target_compile_definitions(tst_theme PRIVATE
    PAGEDESIGNER_BINARY_DIR="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME tst_theme COMMAND tst_theme)
set_tests_properties(tst_theme PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=kde;QT_STYLE_OVERRIDE=darkly;QT_LOGGING_RULES=qt.qpa.*=false"
    DEPENDS spec-lint
    TIMEOUT 300)

# The guides are generated from the specification, so a stale one is a guide
# that describes a window this build no longer has.
add_test(NAME guides-lint COMMAND guidegen ${CMAKE_SOURCE_DIR} --check)
set_tests_properties(guides-lint PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false"
    DEPENDS spec-lint)

# The same lint again, under a different $HOME and different XDG directories:
# the guide has to be a function of the repository and not of the session that
# generated it (JAN-211). The committed guide once named the build machine's
# own throwaway directories, which made it wrong for every reader and made
# `guides-lint` pass only in the session that wrote the file. If anything in a
# guide were resolved from the environment again, this is the run that would
# disagree with the committed one — on the machine that generated it, where
# `guides-lint` itself cannot notice.
add_test(NAME guides-portable COMMAND guidegen ${CMAKE_SOURCE_DIR} --check)
set_tests_properties(guides-portable PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;HOME=/nonexistent/jan-211;XDG_CONFIG_HOME=/nonexistent/jan-211/config;XDG_DATA_HOME=/nonexistent/jan-211/data;XDG_CACHE_HOME=/nonexistent/jan-211/cache"
    DEPENDS spec-lint)

# And once more under a $HOME that is not *empty*, which is the half the two
# runs above both miss: they resolve the user's own folders to nothing, so a
# guide that recorded how many pictures are in them recorded a zero and agreed
# with itself. The committed guide did exactly that, and `ctest` then failed on
# the one machine with photographs in its library and passed everywhere else
# (JAN-261). One file with a picture's suffix in the shared library is enough:
# if a count out of a user folder reaches a guide again, this is the run that
# disagrees.
set(guides_populated_home "${CMAKE_CURRENT_BINARY_DIR}/guides-home")
file(MAKE_DIRECTORY "${guides_populated_home}/data/justapps/images/Samples")
# The picture is put there by a fixture rather than at configure time, because
# a guard that quietly stops guarding is worse than no guard: with the library
# empty this run is `guides-portable` again and passes whatever the guide says.
# As a fixture, a missing library is a failure of its own.
add_test(NAME guides-populated-library
         COMMAND ${CMAKE_COMMAND} -E touch
                 "${guides_populated_home}/data/justapps/images/Samples/one.png")
set_tests_properties(guides-populated-library PROPERTIES
    FIXTURES_SETUP guides_populated_library)
add_test(NAME guides-populated COMMAND guidegen ${CMAKE_SOURCE_DIR} --check)
set_tests_properties(guides-populated PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;HOME=${guides_populated_home};XDG_CONFIG_HOME=${guides_populated_home}/config;XDG_DATA_HOME=${guides_populated_home}/data;XDG_CACHE_HOME=${guides_populated_home}/cache"
    FIXTURES_REQUIRED guides_populated_library
    DEPENDS spec-lint)
