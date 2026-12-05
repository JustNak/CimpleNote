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
        # porcelain=v1 -z. OUTPUT_VARIABLE strips NUL, so the bytes go to a
        # file and come back as hex. A quoted path under verify-out/ is not
        # dirty; only a path outside that directory is.
        set(CIMPLENOTE_GIT_STATUS_FILE "${CMAKE_BINARY_DIR}/cimplenote-git-status.z")
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" status --porcelain=v1 -z
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            OUTPUT_FILE "${CIMPLENOTE_GIT_STATUS_FILE}"
            ERROR_QUIET
            RESULT_VARIABLE CIMPLENOTE_GIT_PORCELAIN_STATUS)
        set(CIMPLENOTE_GIT_DIRTY TRUE)
        if(CIMPLENOTE_GIT_PORCELAIN_STATUS EQUAL 0)
            file(READ "${CIMPLENOTE_GIT_STATUS_FILE}" CIMPLENOTE_GIT_PORCELAIN_HEX HEX)
            include("${CMAKE_SOURCE_DIR}/cmake/GitStatus.cmake")
            cimplenote_porcelain_z_is_dirty(
                "${CIMPLENOTE_GIT_PORCELAIN_HEX}" CIMPLENOTE_GIT_DIRTY_NUM)
            if(CIMPLENOTE_GIT_DIRTY_NUM EQUAL 0)
                set(CIMPLENOTE_GIT_DIRTY FALSE)
            endif()
        endif()
        if(CIMPLENOTE_GIT_DIRTY)
            set(CIMPLENOTE_GIT_SHA "${CIMPLENOTE_GIT_SHA_RAW}-dirty")
        endif()
    else()
        set(CIMPLENOTE_GIT_SHA "unknown")
    endif()
endif()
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
