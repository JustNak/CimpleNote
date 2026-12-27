cimplenote_add_qt_test(tst_core
    "${CMAKE_SOURCE_DIR}/tests/tst_core.cpp"
    LIBRARIES cimplenote_core cimplenote_window cimplenote_markdown)
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/src/core/Document.h"
    PROPERTIES SKIP_AUTOMOC ON)
