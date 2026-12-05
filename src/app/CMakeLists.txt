find_package(Git REQUIRED)
execute_process(
    COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    OUTPUT_VARIABLE CIMPLENOTE_GIT_SHA
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
string(LENGTH "${CIMPLENOTE_GIT_SHA}" CIMPLENOTE_GIT_SHA_LENGTH)
if(NOT CIMPLENOTE_GIT_SHA_LENGTH EQUAL 40 OR NOT CIMPLENOTE_GIT_SHA MATCHES "^[0-9a-fA-F]+$")
    message(FATAL_ERROR
        "git rev-parse HEAD returned '${CIMPLENOTE_GIT_SHA}', expected 40 hex digits")
endif()
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cimplenote_build_id.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/cimplenote_build_id.h"
    @ONLY)

add_library(cimplenote_window STATIC
    MainWindow.cpp
    MainWindow.h
    Extra.cpp)
target_include_directories(cimplenote_window PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cimplenote_window PUBLIC Qt6::Widgets)
cimplenote_configure_target(cimplenote_window)

qt_add_executable(CimpleNote main.cpp)
target_include_directories(CimpleNote PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(CimpleNote PRIVATE cimplenote_window)
cimplenote_configure_target(CimpleNote)
set_target_properties(CimpleNote PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE FALSE)
