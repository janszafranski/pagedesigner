# The generators lint themselves, and both lints run as tests so a broken spec
# fails `ctest` as well as the build.
add_test(NAME icons-lint COMMAND icongen ${CMAKE_SOURCE_DIR}/assets/icons --check)
add_test(NAME spec-lint COMMAND specgen ${CMAKE_SOURCE_DIR} --check)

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
