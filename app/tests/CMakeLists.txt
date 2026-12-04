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
