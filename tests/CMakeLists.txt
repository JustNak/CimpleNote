qt_add_executable(tst_smoke tst_smoke.cpp)
target_link_libraries(tst_smoke PRIVATE cimplenote_window cimplenote_markdown Qt6::Test)
cimplenote_configure_target(tst_smoke)
set_target_properties(tst_smoke PROPERTIES
    WIN32_EXECUTABLE FALSE
    MACOSX_BUNDLE FALSE)
if(MSVC)
    # A WINDOWS subsystem drops Qt Test stdout when ctest redirects the
    # handles. CONSOLE keeps that output on the pipe the Windows log reads.
    target_link_options(tst_smoke PRIVATE "/SUBSYSTEM:CONSOLE" "/ENTRY:mainCRTStartup")
endif()

add_test(NAME tst_smoke COMMAND tst_smoke)

add_test(
    NAME repo_rules
    COMMAND ${CMAKE_COMMAND}
        -D "CIMPLENOTE_REPO_ROOT=${CMAKE_SOURCE_DIR}"
        -P "${CMAKE_SOURCE_DIR}/cmake/CheckRepo.cmake")

# cimplenote_add_qt_test(<name> <src> [src...] [LIBRARIES lib...])
#
# Per-area registration files call this helper so later units do not edit
# this file. It uses the same Qt Test, warning, sanitizer, and Windows
# console flags as tst_smoke. tst_smoke and repo_rules stay registered
# above and do not go through this function.
function(cimplenote_add_qt_test name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "" "LIBRARIES")
    qt_add_executable(${name} ${ARG_UNPARSED_ARGUMENTS})
    target_link_libraries(${name} PRIVATE Qt6::Test ${ARG_LIBRARIES})
    cimplenote_configure_target(${name})
    set_target_properties(${name} PROPERTIES
        WIN32_EXECUTABLE FALSE
        MACOSX_BUNDLE FALSE)
    if(MSVC)
        target_link_options(${name} PRIVATE "/SUBSYSTEM:CONSOLE" "/ENTRY:mainCRTStartup")
    endif()
    add_test(NAME ${name} COMMAND ${name})
endfunction()

foreach(_cimplenote_area_tests IN ITEMS
        "${CMAKE_SOURCE_DIR}/src/core/tests.cmake"
        "${CMAKE_SOURCE_DIR}/src/storage/tests.cmake"
        "${CMAKE_SOURCE_DIR}/src/markdown/tests.cmake"
        "${CMAKE_SOURCE_DIR}/src/search/tests.cmake"
        "${CMAKE_SOURCE_DIR}/src/app/theme_tests.cmake"
        "${CMAKE_SOURCE_DIR}/src/app/shell_tests.cmake"
        "${CMAKE_SOURCE_DIR}/src/app/markdown_ui_tests.cmake"
        "${CMAKE_SOURCE_DIR}/ci/perf/tests.cmake")
    if(EXISTS "${_cimplenote_area_tests}")
        include("${_cimplenote_area_tests}")
    endif()
endforeach()
