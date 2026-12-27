add_library(cimplenote_markdown STATIC
    BlockState.cpp
    BlockState.h
    HtmlRenderer.cpp
    HtmlRenderer.h
    InlineScanner.cpp
    InlineScanner.h
    MarkdownEngine.cpp
    MarkdownEngine.h
    Span.cpp
    Span.h)

cimplenote_apply_warnings(cimplenote_markdown)
if(NOT MSVC)
    target_compile_options(cimplenote_markdown PRIVATE -fPIC)
endif()
target_include_directories(cimplenote_markdown PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(cimplenote_markdown PROPERTIES
    AUTOMOC OFF
    AUTOUIC OFF
    AUTORCC OFF)
