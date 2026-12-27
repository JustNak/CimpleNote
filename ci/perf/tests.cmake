# Perf tests. Included from tests/CMakeLists.txt when this file exists.
# Links cimplenote_window + Qt6::Test + Qt6::Widgets through cimplenote_add_qt_test.

if(NOT TARGET CimpleNote)
    message(FATAL_ERROR "CimpleNote target is required to register perf tests")
endif()

cimplenote_add_qt_test(tst_perf_startup
    "${CMAKE_SOURCE_DIR}/tests/tst_perf_startup.cpp"
    LIBRARIES cimplenote_window cimplenote_markdown Qt6::Widgets)
cimplenote_add_qt_test(tst_perf_editor
    "${CMAKE_SOURCE_DIR}/tests/tst_perf_editor.cpp"
    LIBRARIES cimplenote_window cimplenote_markdown Qt6::Widgets)

add_dependencies(tst_perf_startup CimpleNote)
add_dependencies(tst_perf_editor CimpleNote)

# Multi-config generators (Visual Studio) cannot write one OUTPUT path whose
# CONTENT is $<TARGET_FILE:...>: each config would emit a different path.
if(CMAKE_CONFIGURATION_TYPES)
    file(GENERATE
        OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/cimplenote_app_path.txt"
        CONTENT "$<TARGET_FILE:CimpleNote>\n")
else()
    file(GENERATE
        OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cimplenote_app_path.txt"
        CONTENT "$<TARGET_FILE:CimpleNote>\n")
endif()

set_tests_properties(tst_perf_startup PROPERTIES TIMEOUT 180)
set_tests_properties(tst_perf_editor PROPERTIES TIMEOUT 600)
