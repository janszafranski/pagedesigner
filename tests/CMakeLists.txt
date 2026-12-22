# The generators lint themselves, and both lints run as tests so a broken spec
# fails `ctest` as well as the build.
add_test(NAME icons-lint COMMAND icongen ${CMAKE_SOURCE_DIR}/assets/icons --check)
add_test(NAME spec-lint COMMAND specgen ${CMAKE_SOURCE_DIR} --check)

# The documents lint themselves too, for the one command that must survive a
# copy-paste. README.md gave the guarded-build recipe as `GUARD="bash ~/…"; $GUARD
# …` for as long as CLAUDE.md carried the warning against it: the agent shell is
# zsh, which does not word-split an unquoted expansion, and `~` does not expand
# inside quotes either, so the paste dies at exit 127 *naming guarded-build.sh*
# — which reads as "no guard on this box" and invites the bare `cmake --build`
# that JAN-529 exists to stop (JAN-923). A lint and not a behavioural test: the
# guard lives outside this repository and need not be on the machine, and what
# was broken was the sentence, not the wrapper.
add_test(NAME guard-recipe
         COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/guard-recipe-test.sh
                 ${CMAKE_SOURCE_DIR})

# The vendored XDG resolver against the collection's, when the collection is on
# this machine. Its own test and not an assertion inside install-destinations:
# the collection is another repository's working tree, so this compares against
# something that moves for reasons this repository does not control, and a
# failure here has to read as "the collection moved" rather than as "the
# installer is broken" (JAN-423).
add_test(NAME resolver-not-forked
         COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/resolver-drift-test.sh
                 ${CMAKE_SOURCE_DIR})

# Whether this build tree can still see a header change. An object ninja has
# recorded `#deps 0` for is one it will never rebuild again, and it goes on
# being linked: on JAN-878 eight objects from 5 December held a `Doc::TextStyle`
# from before `df8180d` added `verticalAlign`, so `sizeof(Doc::PageObject)` was
# 3248 bytes in their `QList<Doc::PageObject>` and 3256 everywhere else, and
# `tst_model`, `tst_publish` and `tst_window` crashed in the document destructor
# over a reorder path that was correct. Neither the compiler nor the linker can
# say that — the two layouts never meet in one translation unit — and a `git
# stash` back to a pristine commit does not clear it, because what is stale is
# in the build tree and not in git. This test asks the one question that does
# reach it, and it has to run against the tree it is configured in, which is why
# it takes CMAKE_BINARY_DIR rather than the source root.
add_test(NAME no-stale-objects
         COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/stale-objects-test.sh
                 ${CMAKE_BINARY_DIR})

# Which remote the merge audit asks, and about what. `merge-audit.py` is board
# tooling rather than application code, but the question it answers is only as
# good as the repository it asks it of, and on 2026-12-14 it asked the wrong
# one: a card filed in this project whose branch lived in GRAPHICartist was
# audited against pagedesigner, because nothing read the work product's own
# `metadata.repository` (JAN-609, JAN-618). The ref had the same hole one field
# over (JAN-625), including the case that must not be "fixed": a `commit`
# resolved against `metadata.branch` would report the tip of that branch as
# landed work. The kind of question it asks had it too: the ref came off the
# work product's `url` while the kind came off its `type`, so a product typed
# `branch` whose url is `.../pull/68` asked about a branch named `68` and came
# back `unresolved` — a card reported as unanswerable over work the next
# question would have found merged (JAN-567, JAN-602). And none of it matters on
# a card the sweep never fetched: the
# issue list route pages at 500 without saying so, the board passed 500, and
# 97 git work products went unaudited and produced no rows at all, which reads
# as a clean report (JAN-664). Resolution and paging cases only — no network,
# no credentials, under a second — because all of it is decided before, or in
# place of, any request going out.
find_package(Python3 3.9 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME merge-audit-repo
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/merge-audit-repo-test.py
                     ${CMAKE_SOURCE_DIR})
    # Whether the audit can answer at all without a GitHub identity. It could
    # not: every `gh` call failed and every row came back `undetermined`, which
    # reads as stranded work and cost a wrong question to Jan about JAN-609 —
    # a card whose branch had been merged two weeks earlier (JAN-635). Both
    # transports are stubbed here, so this exercises the anonymous git-protocol
    # fallback without a network or a credential, which is the state it exists
    # for.
    add_test(NAME merge-audit-transport
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/merge-audit-transport-test.py
                     ${CMAKE_SOURCE_DIR})
    # The transport between those two. The git protocol needs no token, but it
    # cannot see a pull request — and a branch merged and then deleted leaves
    # nothing else to read, so JAN-552 came back `undetermined` for work that
    # had merged two days earlier as PR #20. Anonymous `api.github.com` can see
    # it, so it goes between `gh` and git (JAN-590). What is pinned here is the
    # seam a failed read has to not cross: a 404 is an answer and stays a
    # verdict, an exhausted quota is not one and hands over to the git protocol.
    add_test(NAME merge-audit-anon
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/merge-audit-anon-test.py
                     ${CMAKE_SOURCE_DIR})
    # The three of them as one ladder, which is the state the cards were
    # actually filed about and the one neither suite above reproduces: each of
    # those stubs the rung above it out, so neither has all three transports
    # present with the top two dead. Measured 2026-12-14 — no managed identity
    # and the anonymous quota at 0/60 — the gate exited 2 on every card while
    # `git ls-remote` was answering throughout (JAN-604). Pinned here: real
    # verdicts off the bottom rung, the REST rung still tried first because it
    # is the only credential-less one that can see a pull request, any REST
    # failure handing over instead of ending the row, the spent quota learned
    # once a run, and provenance that credits only the transport that answered.
    add_test(NAME merge-audit-ladder
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/merge-audit-ladder-test.py
                     ${CMAKE_SOURCE_DIR})
    # What retires a row, and — the half that matters — what must never retire
    # one. The audit does not read a work product's own `status`, so archiving
    # a superseded branch left JAN-590 red on its own gate with nothing in the
    # report saying which half of the chain was missing (JAN-673). Making the
    # audit skip archived rows would fix that and ruin the tool: archive,
    # re-run, close is exactly how the 22 unlanded `done` cards of JAN-559
    # would be tidied away instead of landed. So most of these cases assert
    # that a set-aside row *keeps* counting, and that only a replacement the
    # audit measured as landed retires anything. Hand-built rows, no network.
    add_test(NAME merge-audit-retire
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/merge-audit-retire-test.py
                     ${CMAKE_SOURCE_DIR})
    # The clearance that cannot be checked, and the fence around it. Retirement
    # needs a replacement the audit measures; JAN-675 ended with three rows that
    # have none — `jan65-rust-spike` on a feature that has never worked and
    # `jan-51/audiveris-step-timeout`, both live, both correctly red, both in
    # repositories Jan parked on 2026-12-03. The gate sat at exit 1 on work
    # nobody intends to do, with the three dishonest exits all available: retire
    # against something that never replaced it, re-type the record so the audit
    # stops seeing it, or archive and re-run. So the board's decision got a
    # verdict of its own — and since it rests on nobody's measurement, almost
    # every case here is what it must refuse: an archived record, a bare
    # `withdrawn: true`, a reason with no decider, a decider with no reason, and
    # a lone withdrawal buying a pass. A measurement always wins over it, and
    # the measurement it displaces is kept in the row. Hand-built rows, no
    # network.
    add_test(NAME merge-audit-withdraw
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/merge-audit-withdraw-test.py
                     ${CMAKE_SOURCE_DIR})
    # The other end of the same contract. Every case above makes the audit
    # better at reading a record; none of them helps a record that was written
    # without the one field that makes it readable. A sweep of the 449 git work
    # products on `done` cards found 48 rows across 39 cards that recorded a sha
    # or a branch and no repository anywhere — `url` null on 45,
    # `metadata.repository` absent on 47 — so all five of `parse_ref`'s routes
    # came back empty and the cards could never pass their own gate (JAN-682).
    # `tools/record-git-work-product.py` writes the record off the checkout the
    # work is in, where the repository is a fact rather than something to
    # remember, and refuses to write at all when that checkout has no GitHub
    # remote. These are round trips: what the writer writes goes straight into
    # the audit's `parse_ref`, so the two cannot come apart silently. Real git in
    # a temporary directory, no network, no credentials.
    add_test(NAME record-git-work-product
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/record-git-work-product-test.py
                     ${CMAKE_SOURCE_DIR})

    # What a closed card is still holding on disk, and whether the reaper can
    # be made to pass over it. JAN-953: 256 directories and 111 GB in one
    # agent's workspace root, 255 of them on a closed card, `/home` at 83%.
    #
    # Registered here rather than left in tools/tests/ because that is where
    # the other three tool tests sit, unregistered, and .github/workflows/hints.yml
    # records what that costs in its own header: "the guardrails were written,
    # registered with `add_test`, and merged -- and then nothing ran them"
    # (JAN-866). A reaper whose test nobody runs is the thing it was written to
    # replace. The other three are JAN-956.
    #
    # Real git in a temporary directory, with `--root`, `--board-json` and
    # `--canonical` pointed at throwaway repositories: no network, no
    # credentials, and it never reads a real workspace root, so it is safe to
    # run while work is in flight. The destructive half cannot be exercised any
    # other way — against the real board it would delete real work to prove it
    # can.
    add_test(NAME workspace-reap
             COMMAND bash ${CMAKE_SOURCE_DIR}/tools/tests/workspace-reap.test.sh
                     ${CMAKE_SOURCE_DIR}/tools/workspace-reap.py)
    # Forty cases, most of them building or removing a small repository, and
    # several `du` a directory tree. Seconds on an idle machine; the budget is
    # for one that is also compiling. The thirteen JAN-961 added resolve the
    # default roots against a fake `$HOME` rather than the real one, so they
    # still read no real root and reach no API.
    set_tests_properties(workspace-reap PROPERTIES TIMEOUT 600)
else()
    message(STATUS
            "Python3 not found: skipping merge-audit-repo, merge-audit-transport, "
            "merge-audit-anon, merge-audit-ladder, merge-audit-retire, "
            "merge-audit-withdraw, record-git-work-product, workspace-reap")
endif()

# P0's own behavioural test: the generated JSON has to be loadable and complete
# as the application will load it, with Qt's own parser rather than ours. The
# running window arrives in P1; until then this is what "it works" means.
find_package(Qt6 6.5 COMPONENTS Core Test QUIET)
if(Qt6_FOUND)
    enable_testing()
    qt_standard_project_setup()
    qt_add_executable(tst_spec tst_spec.cpp)
    target_link_libraries(tst_spec PRIVATE Qt6::Core Qt6::Test)
    target_compile_definitions(tst_spec PRIVATE REPO_ROOT="${CMAKE_SOURCE_DIR}")
    add_test(NAME spec-json COMMAND tst_spec)
    set_tests_properties(spec-json PROPERTIES DEPENDS spec-lint)
else()
    message(STATUS "Qt6 Test not found: skipping tst_spec (the lint tests still run)")
endif()

# The options that answer a question, asked with no display at all. Its own
# shell test rather than a case in app/tests, because the Qt suite runs with
# QT_QPA_PLATFORM=offscreen in the environment and that variable's *absence* is
# the whole subject (JAN-474).
if(PAGEDESIGNER_BUILD_APP)
    add_test(NAME windowless-options
             COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/windowless-options-test.sh
                     ${CMAKE_BINARY_DIR})
    # Four options that each answer in under a second, and four real
    # screenshots at about two seconds each, so the budget is not about how
    # long the work takes. It is the second bound under the script's own
    # `timeout 120`: several of these cases fail by *not returning*, and an
    # unbounded hang in a test is how one stuck child stops a whole suite —
    # and, when the suite is run under the machine-wide build lock, every
    # build on the box with it (JAN-474).
    set_tests_properties(windowless-options PROPERTIES TIMEOUT 300)

    # The same fault one layer down: the *test* binaries, run by hand with one
    # case named rather than by `ctest` with its ENVIRONMENT property, aborted
    # on SIGABRT and printed nothing (JAN-544). Here for the reason above —
    # app/tests runs with QT_QPA_PLATFORM=offscreen in the environment, and
    # this is about its absence.
    #
    # It depends on the test binaries existing rather than on the application,
    # so it is the one test here that needs the whole of app/tests built; a
    # build of this directory alone has nothing for it to sweep and it says so
    # rather than passing over nothing.
    add_test(NAME bare-test-invocation
             COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/bare-test-invocation-test.sh
                     ${CMAKE_BINARY_DIR})
    # Nineteen processes that each list their cases and exit, so this is the
    # same kind of budget as the one above rather than a measurement: the
    # script bounds each child at 60s itself, and this is the bound on the
    # sweep in case a child is stopped rather than slow.
    set_tests_properties(bare-test-invocation PROPERTIES TIMEOUT 600)
endif()

# What the install stamp's `state:` is asked about: the files this installer
# copies, and not the whole repository. Its own test and not a case inside
# install-destinations, because it needs neither a build nor an install — it
# asks the guard about throwaway repositories of its own, which is seconds
# against that test's forty minutes, and the failure it catches is one that was
# live for every install off a repository with any work in flight in it
# (JAN-488).
#
# Gated on PAGEDESIGNER_BUILD_APP for its last assertion only: the scope the
# `cmake --install` path will run with is baked into app/cmake_install.cmake at
# configure time, and that file is what it compares install.sh against.
if(PAGEDESIGNER_BUILD_APP)
    add_test(NAME install-scope
             COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/install-scope-test.sh
                     ${CMAKE_SOURCE_DIR} ${CMAKE_BINARY_DIR})
endif()

# The installer, driven end to end into a throwaway tree: --where, install,
# --check (passing and failing), and uninstall. The thing under test is
# *where* it puts things — an installer that trusts $HOME installs an
# application that comes up factory-fresh on a session like Jan's and reports
# success while doing it (JAN-78).
if(PAGEDESIGNER_BUILD_APP)
    add_test(NAME install-destinations
             COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/install-test.sh
                     ${CMAKE_SOURCE_DIR} ${CMAKE_BINARY_DIR})
    # The build tree is handed to the installer rather than assumed, so this
    # passes from any binary directory and not only from <source>/build
    # (JAN-298). Eighteen real installs, each updating the desktop, MIME, icon
    # and font caches: a minute on an idle machine, and several on one that is
    # also compiling — which is exactly when out-of-tree builds happen. Nine of
    # the eighteen are the both-modes --check cases (JAN-314) and two more are
    # the stale-build cases (JAN-900); every --check builds a whole reference
    # install of its own, so the budget here is per install and not per
    # assertion.
    set_tests_properties(install-destinations PROPERTIES TIMEOUT 2400)
endif()
