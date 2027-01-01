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
    tst_readout    # the sizing readout, driven as press-move-move-release
    tst_hintline   # the drag readout on the Hintline, driven as a drag
    tst_ppp        # Serif .ppp, read-only
    tst_ppack      # Serif .ppack/.wpack asset packs, read into designs
    tst_jai        # a GRAPHICartist drawing, placed as a picture
    tst_glass      # glass: when the window may be see-through, and asking the desktop
    tst_ai)        # Create with AI: the prompt box, the providers, the build

# tst_window is the one test here built out of more than one translation unit.
# Every §9 row card used to append its case to a single registration list in
# `tst_window.cpp`, which made a 14,000-line file with no logic in it the
# collection's merge choke point (JAN-714): PR #70 was unmergeable for two days
# on that file alone, PR #75 went from clean to conflicting the moment an
# unrelated PR landed, and JAN-628's patch failed to apply on it outright. So
# each group of rows now has a registration unit of its own and the cases
# attach themselves at static init — see app/tests/window/WindowSuite.h.
#
# Named rather than globbed, so that deleting a file is a build failure and not
# a quieter suite. Adding a *case* touches neither this list nor any other
# shared file, which is the whole point.
set(tst_window_SOURCES
    window/main.cpp
    window/WindowSuite.cpp
    window/WindowTest.cpp
    window/shell-chrome.cpp
    window/shell-studio.cpp
    window/shell-context.cpp
    window/canvas.cpp
    window/selection.cpp
    window/pages.cpp
    window/text.cpp
    window/objects-draw.cpp
    window/objects-transform.cpp
    window/objects-undo.cpp
    window/objects-links.cpp
    window/objects-import.cpp
    window/pictures.cpp
    window/colour.cpp
    window/content.cpp
    window/assets-assistant.cpp
    window/assets-browser.cpp
    window/app-preferences.cpp
    window/output.cpp
    window/stories.cpp
    window/fonts.cpp)

foreach(test ${APP_TESTS})
    if(DEFINED ${test}_SOURCES)
        qt_add_executable(${test} ${${test}_SOURCES})
    else()
        qt_add_executable(${test} ${test}.cpp)
    endif()
    target_link_libraries(${test} PRIVATE pagedesigner-core Qt6::Test)
    # PAGEDESIGNER_TEST_NAME so that a test can default its own JUSTA_THEME_FILE
    # to the very path the ENVIRONMENT property below gives it —
    # app/tests/TestEnvironment.h, and JAN-544 for why a bare run needs to.
    target_compile_definitions(${test} PRIVATE
        PAGEDESIGNER_BINARY_DIR="${CMAKE_CURRENT_BINARY_DIR}"
        PAGEDESIGNER_TEST_NAME="${test}")
    add_test(NAME ${test} COMMAND ${test})
    # Offscreen, so the suite runs over ssh and in CI with no display, and so a
    # test cannot be affected by whatever window manager is running.
    #
    # And JUSTA_THEME_FILE, because the colour-scheme mode is kept in a file
    # this application *shares* with the rest of the collection (JAN-309,
    # app/src/app/SuiteTheme.h) and resolves from `$HOME` rather than from any
    # XDG root: without the override, every test that builds a window would
    # read — and a test that picked a scheme would set — the Appearance choice
    # of every "just a..." window on the machine the suite is running on.
    #
    # The budget is the shared one, for every test nobody has had to time. It
    # is deliberately far larger than any of them needs: 180 was set in 870b1f0,
    # the first commit of this repository, and it is the number tst_window and
    # tst_theme both outgrew without anyone noticing until the suite started
    # failing on a busy machine (JAN-308, JAN-388, JAN-396). The rest of this
    # group is nowhere near it -- measured on an idle box, `ctest -j1` over the
    # thirteen of them runs in 23.92s in total, the slowest being tst_publish at
    # 11.10s and ten of them under 3s -- but that is exactly the position
    # tst_window was in when 180 was chosen for it.
    #
    # So the same reasoning as tst_window below: a hung Qt test hangs for good,
    # so the only thing this number has to beat is "forever". 600s leaves any
    # test here room to grow by a factor of fifty before the number is a lie
    # again, and still reports a wedged one inside ten minutes.
    set_tests_properties(${test} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;JUSTA_THEME_FILE=${CMAKE_CURRENT_BINARY_DIR}/suite-theme/${test}.json"
        TIMEOUT 600)
endforeach()

# tst_ppack runs `guidegen --check` itself, with a pack of its own making in
# reach and then with none, and the two have to agree: the Asset Browser's
# counts go up where Jan's archive is attached, so a committed guide that
# recorded them was a guide only a machine without the discs could pass
# (JAN-540). It needs to know where the generator and the repository are —
# and to be rebuilt when the generator is.
target_compile_definitions(tst_ppack PRIVATE
    PAGEDESIGNER_GUIDEGEN="$<TARGET_FILE:guidegen>"
    PAGEDESIGNER_REPO_ROOT="${CMAKE_SOURCE_DIR}")
add_dependencies(tst_ppack guidegen)

# JAN-1045: a copy of the cover Jan saved, which tst_pagc opens as he did.
target_compile_definitions(tst_pagc PRIVATE
    PAGEDESIGNER_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# The window is built out of spec/ui-spec.json, so its test is only meaningful
# once the generator has produced a current one.
#
# It also gets its own budget. The 180s above suits the model tests, which are
# seconds each; tst_window builds and drives the real window 149 times over.
# That is the one it was timing out on (JAN-308), and the reason is the spread
# between an idle machine and a busy one rather than any one number: the same
# test measures 137s with nothing else running and 325s against its 180s while
# another build's suite had the other cores. tst_theme below is worse -- 159s
# idle, 455s loaded against its 300s.
#
# So the budget cannot be a tight multiple of the idle time, because then
# machine load decides the result and the suite fails where nothing is wrong.
# A test budget is there to stop a hang, and a hung Qt test hangs for good --
# which means the only thing it has to beat is "forever". 900s is a shade over
# twice the slowest loaded measurement above and still a quarter of an hour, so
# it is clear of a loaded machine without letting a wedged test sit all day.
# JAN-1151 measured it at 849s against that 900 with the machine at load 4-6
# (677s at load 1.5 on JAN-1150), so by the same rule it is 1800 now: twice
# the slowest loaded measurement, and still half an hour rather than all day.
set_tests_properties(tst_window PROPERTIES DEPENDS spec-lint TIMEOUT 1800)

# HelpMenuRow reads app/src for any QDesktopServices::openUrl left outside
# App::Collection::openExternal (JAN-984).
target_compile_definitions(tst_window PRIVATE
    PAGEDESIGNER_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

# The readout test builds the same window, and it says in its own output which
# platform plugin it drove. Offscreen here like everything else, and *not* only
# offscreen: `tools/shoot-readout.py` runs the same gesture on Jan's live
# Hyprland and photographs it, because this suite has already shipped a fault
# that passed offscreen for weeks (JAN-218's menu bar).
set_tests_properties(tst_readout PROPERTIES DEPENDS spec-lint)

# And so is the Hintline the drag readout is read off, and the tool hints it
# borrows the line from — both come out of the specification.
set_tests_properties(tst_hintline PROPERTIES DEPENDS spec-lint)

# `assets/theme-assets` — Serif's install-tree pictures, which a `.ppp` can only
# name. They are committed, so the theme-asset test must not skip in a build
# tree; this is how it finds them without being run from the source directory.
target_compile_definitions(tst_ppp PRIVATE
    PAGEDESIGNER_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

# ------------------------------------------------- the Serif corpus (JAN-838)
# Where `serif-linux` was on the machine this build tree was configured on.
#
# `tst_ppp` and `tst_ppack` read a corpus that is not in this repository and
# find it at `$PAGEDESIGNER_SERIF_LINUX`, then under `$HOME`. An agent harness
# rewrites `$HOME`, so neither resolved, every case that needed the corpus
# skipped one at a time, and `ctest` reported `Passed` over **18 untested cases
# of 26** — app/tests/SerifCorpus.h carries the measurement, and that is now a
# failure of `initTestCase()` rather than a pass.
#
# This is what keeps it from being a failure on every agent run: the path
# `cmake` found, which is the real `$HOME` because a person configures the
# tree. It is a *candidate* and not an answer — the tests still check that the
# files they need are under it — so a path that goes stale fails the guard
# exactly as an absent one does, and re-running `cmake -S . -B build` is the fix.
#
# And the *account's* home as well as `$HOME`, because an agent configures this
# tree as often as a person does and its `$HOME` is a sandbox. `getent passwd`
# is the same move `tools/session-paths.sh` makes, for the same reason and with
# the same comment on it.
#
# `-DPAGEDESIGNER_SERIF_LINUX_DIR=<path>` pins it and `-DPAGEDESIGNER_SERIF_LINUX_DIR=`
# builds a tree that has to be told where the corpus is at run time — which is
# what a machine without a checkout gets anyway, and the only way to *see* the
# guard fire on a machine that has one.
if(NOT DEFINED PAGEDESIGNER_SERIF_LINUX_DIR)
    execute_process(
        COMMAND sh -c "getent passwd \"$(id -un)\" | cut -d: -f6"
        OUTPUT_VARIABLE pagedesigner_account_home
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
    set(PAGEDESIGNER_SERIF_LINUX_DIR "")
    foreach(candidate "$ENV{PAGEDESIGNER_SERIF_LINUX}"
                      "$ENV{HOME}/Documents/Development/serif-linux"
                      "${pagedesigner_account_home}/Documents/Development/serif-linux"
                      "/usr/share/pagedesigner/serif-linux")
        if(IS_DIRECTORY "${candidate}")
            set(PAGEDESIGNER_SERIF_LINUX_DIR "${candidate}")
            break()
        endif()
    endforeach()
endif()
if(PAGEDESIGNER_SERIF_LINUX_DIR)
    message(STATUS "Serif reader for tst_ppp/tst_ppack: ${PAGEDESIGNER_SERIF_LINUX_DIR}")
else()
    message(STATUS "Serif reader for tst_ppp/tst_ppack: none found — they will fail "
                   "unless PAGEDESIGNER_SERIF_LINUX or PAGEDESIGNER_ALLOW_SKIPPED_CORPUS "
                   "is set (docs/FORMATS.md §4.5)")
endif()
foreach(test tst_ppp tst_ppack)
    target_compile_definitions(${test} PRIVATE
        PAGEDESIGNER_SERIF_LINUX_DIR="${PAGEDESIGNER_SERIF_LINUX_DIR}")
endforeach()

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
#  * No HOME override, and deliberately no XDG_CONFIG_HOME override either:
#    that is where the platform theme reads `kdeglobals` and fontconfig reads
#    its user configuration, so moving it would change what this window is
#    painted and typeset with — which is the one thing this test must not do.
#    The scheme is read from a committed fixture through JUSTA_SCHEME_FILE, the
#    Appearance choice is written to a temporary JUSTA_THEME_FILE, and the
#    preference that shadows it is redirected with QSettings::setPath — all
#    three by the test itself, so the run neither depends on Jan's current
#    wallpaper nor rewrites his collection-wide Appearance choice.
qt_add_executable(tst_theme tst_theme.cpp)
target_link_libraries(tst_theme PRIVATE pagedesigner-core Qt6::Test)
target_compile_definitions(tst_theme PRIVATE
    PAGEDESIGNER_BINARY_DIR="${CMAKE_CURRENT_BINARY_DIR}"
    PAGEDESIGNER_TEST_NAME="tst_theme")
add_test(NAME tst_theme COMMAND tst_theme)
set_tests_properties(tst_theme PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=kde;QT_STYLE_OVERRIDE=darkly;QT_LOGGING_RULES=qt.qpa.*=false"
    DEPENDS spec-lint
    TIMEOUT 900) # see tst_window above: 159s idle but 455s loaded, past its 300

# The guides are generated from the specification, so a stale one is a guide
# that describes a window this build no longer has. All four files, HTML and
# PDF: the PDFs were outside this lint until JAN-213 made them repeatable, and
# they are the two the installer installs.
add_test(NAME guides-lint COMMAND guidegen ${CMAKE_SOURCE_DIR} --check)
set_tests_properties(guides-lint PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false"
    DEPENDS spec-lint)

# The same lint with the two PDF comparisons left out, which is the half a
# machine other than this one can answer -- and so the one the CI gate runs
# (.github/workflows/hints.yml, JAN-888).
#
# `writePdf()` is a pure function of the HTML, the title and *the fonts*, and the
# comparison is byte for byte: the committed PDFs embed subsets of Arch's
# `noto-fonts 1:2026.10.01-1`, which Ubuntu's build of the same families does not
# reproduce. Measured on a GitHub runner at this tip -- `guides-lint`,
# `guides-portable` and `guides-populated` red over `manual.pdf` *alone*, both
# HTML files and `quickstart.pdf` matching, and all four green here on the same
# commit. Installing `fonts-noto-core fonts-noto-mono` on the runner moved nine
# other cases to green and did not move that one.
#
# Redundant on Jan's box, where `guides-lint` above says everything this says and
# more, and it costs 0.3s. Registered as a test rather than written into the
# workflow so that what CI runs is a test of this repository, run the same way
# here -- and so that `--check-html`'s narrower promise is visible to anyone
# reading `ctest -N` rather than only to a reader of the YAML.
add_test(NAME guides-html COMMAND guidegen ${CMAKE_SOURCE_DIR} --check-html)
set_tests_properties(guides-html PROPERTIES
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
