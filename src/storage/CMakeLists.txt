add_library(cimplenote_storage STATIC
    FileLoader.cpp
    FileLoader.h
    SafeWrite.cpp
    SafeWrite.h)
target_include_directories(cimplenote_storage PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(cimplenote_storage PRIVATE Qt6::Core)
cimplenote_apply_warnings(cimplenote_storage)
