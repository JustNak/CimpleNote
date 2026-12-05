# Git is optional at configure time. A missing git, or a rev-parse that is
# not 40 hex digits, bakes the literal SHA "unknown". Doctor rejects that.
# A dirty work tree (verify-out/ excluded) bakes "<sha>-dirty". Doctor
# rejects the marker. Configure itself still succeeds.
set(CIMPLENOTE_GIT_SHA "unknown")
find_package(Git QUIET)
if(Git_FOUND)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE CIMPLENOTE_GIT_SHA_RAW
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
        RESULT_VARIABLE CIMPLENOTE_GIT_STATUS)
    string(LENGTH "${CIMPLENOTE_GIT_SHA_RAW}" CIMPLENOTE_GIT_SHA_LENGTH)
    if(CIMPLENOTE_GIT_STATUS EQUAL 0
        AND CIMPLENOTE_GIT_SHA_LENGTH EQUAL 40
        AND CIMPLENOTE_GIT_SHA_RAW MATCHES "^[0-9a-fA-F]+$")
        set(CIMPLENOTE_GIT_SHA "${CIMPLENOTE_GIT_SHA_RAW}")
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" status --porcelain
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            OUTPUT_VARIABLE CIMPLENOTE_GIT_PORCELAIN
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET)
        string(REPLACE "\r" "" CIMPLENOTE_GIT_PORCELAIN "${CIMPLENOTE_GIT_PORCELAIN}")
        set(CIMPLENOTE_GIT_DIRTY FALSE)
        if(NOT CIMPLENOTE_GIT_PORCELAIN STREQUAL "")
            string(REPLACE "\n" ";" CIMPLENOTE_GIT_PORCELAIN_LINES "${CIMPLENOTE_GIT_PORCELAIN}")
            foreach(CIMPLENOTE_GIT_LINE IN LISTS CIMPLENOTE_GIT_PORCELAIN_LINES)
                if(CIMPLENOTE_GIT_LINE STREQUAL "")
                    continue()
                endif()
                string(LENGTH "${CIMPLENOTE_GIT_LINE}" CIMPLENOTE_GIT_LINE_LENGTH)
                if(CIMPLENOTE_GIT_LINE_LENGTH LESS 4)
                    set(CIMPLENOTE_GIT_DIRTY TRUE)
                    continue()
                endif()
                string(SUBSTRING "${CIMPLENOTE_GIT_LINE}" 3 -1 CIMPLENOTE_GIT_PATH)
                if(NOT CIMPLENOTE_GIT_PATH MATCHES "^verify-out(/|$)")
                    set(CIMPLENOTE_GIT_DIRTY TRUE)
                endif()
            endforeach()
        endif()
        if(CIMPLENOTE_GIT_DIRTY)
            set(CIMPLENOTE_GIT_SHA "${CIMPLENOTE_GIT_SHA_RAW}-dirty")
        endif()
    else()
        set(CIMPLENOTE_GIT_SHA "unknown")
    endif()
endif()
# Throwaway: force a dirty marker onto a clean tree.
set(CIMPLENOTE_GIT_SHA "${CIMPLENOTE_GIT_SHA}-dirty")
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cimplenote_build_id.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/cimplenote_build_id.h"
    @ONLY)

add_library(cimplenote_window STATIC
    MainWindow.cpp
    MainWindow.h)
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
