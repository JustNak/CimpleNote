qt_add_executable(tst_smoke tst_smoke.cpp)
target_link_libraries(tst_smoke PRIVATE cimplenote_window Qt6::Test)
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

if(EXISTS "${CMAKE_SOURCE_DIR}/src/app/tests.cmake")
    include("${CMAKE_SOURCE_DIR}/src/app/tests.cmake")
endif()

add_test(
    NAME repo_rules
    COMMAND ${CMAKE_COMMAND}
        -D "CIMPLENOTE_REPO_ROOT=${CMAKE_SOURCE_DIR}"
        -P "${CMAKE_SOURCE_DIR}/cmake/CheckRepo.cmake")
