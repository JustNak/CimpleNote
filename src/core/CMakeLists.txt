add_library(cimplenote_core STATIC
    Document.cpp
    Document.h)
target_include_directories(cimplenote_core PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(cimplenote_core PRIVATE Qt6::Core)
cimplenote_apply_warnings(cimplenote_core)
set_source_files_properties(Document.cpp Document.h PROPERTIES SKIP_AUTOMOC ON)
