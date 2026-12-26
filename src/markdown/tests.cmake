add_executable(tst_markdown tst_markdown.cpp)
target_link_libraries(tst_markdown PRIVATE cimplenote_markdown)
cimplenote_apply_warnings(tst_markdown)
if(NOT MSVC)
    target_compile_options(tst_markdown PRIVATE -fPIC)
endif()
target_include_directories(tst_markdown PRIVATE "${CMAKE_SOURCE_DIR}/src/markdown")
set_target_properties(tst_markdown PROPERTIES
    AUTOMOC OFF
    AUTOUIC OFF
    AUTORCC OFF
    WIN32_EXECUTABLE FALSE
    MACOSX_BUNDLE FALSE)
add_test(NAME tst_markdown COMMAND tst_markdown)
