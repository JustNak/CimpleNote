add_library(cimplenote_window STATIC
    MainWindow.cpp
    MainWindow.h)
target_include_directories(cimplenote_window PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cimplenote_window PUBLIC Qt6::Widgets)
cimplenote_configure_target(cimplenote_window)

qt_add_executable(CimpleNote main.cpp)
target_link_libraries(CimpleNote PRIVATE cimplenote_window)
cimplenote_configure_target(CimpleNote)
set_target_properties(CimpleNote PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE FALSE)
