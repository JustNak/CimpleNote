# Git is optional at configure time. A missing git, a rev-parse that is not
# 40 hex digits, any stderr from git, or a non-zero git status / git ls-files
# bakes the literal SHA "unknown". Doctor rejects that. A failed status does
# not bake "<sha>-dirty". A dirty work tree bakes "<sha>-dirty".
# Ignored files, skip-worktree files, and assume-unchanged files count.
# verify-out/, build/, artifacts/, .qt/, and aqtinstall.log are exempt only
# when the record is untracked (??) or ignored (!!). A tracked change, rename,
# skip-worktree bit, or assume-unchanged bit under those prefixes is dirty.
# Ignored editor files (.vscode/, .idea/, *.user) are not exempt.
# submodule.*.ignore is overridden so a dirty submodule counts.
# Doctor rejects the marker. Configure itself still succeeds.
set(CIMPLENOTE_GIT_SHA "unknown")
find_package(Git QUIET)
if(Git_FOUND)
    set(CIMPLENOTE_GIT_REV_ERR_FILE "${CMAKE_BINARY_DIR}/cimplenote-git-rev.err")
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE CIMPLENOTE_GIT_SHA_RAW
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_FILE "${CIMPLENOTE_GIT_REV_ERR_FILE}"
        RESULT_VARIABLE CIMPLENOTE_GIT_REV_STATUS)
    set(CIMPLENOTE_GIT_REV_ERR "")
    if(EXISTS "${CIMPLENOTE_GIT_REV_ERR_FILE}")
        file(READ "${CIMPLENOTE_GIT_REV_ERR_FILE}" CIMPLENOTE_GIT_REV_ERR)
    endif()
    string(LENGTH "${CIMPLENOTE_GIT_SHA_RAW}" CIMPLENOTE_GIT_SHA_LENGTH)
    set(CIMPLENOTE_GIT_REV_OK 0)
    if(CIMPLENOTE_GIT_REV_STATUS EQUAL 0
        AND CIMPLENOTE_GIT_REV_ERR STREQUAL ""
        AND CIMPLENOTE_GIT_SHA_LENGTH EQUAL 40
        AND CIMPLENOTE_GIT_SHA_RAW MATCHES "^[0-9a-fA-F]+$")
        set(CIMPLENOTE_GIT_REV_OK 1)
    endif()
    # porcelain=v1 -z and ls-files -v -z. OUTPUT_VARIABLE strips NUL, so the
    # bytes go to a file and come back as hex. stderr is kept. A non-empty
    # stderr or a non-zero exit bakes unknown.
    include("${CMAKE_SOURCE_DIR}/cmake/GitStatus.cmake")
    set(CIMPLENOTE_GIT_SUBMODULE_IGNORE "")
    set(CIMPLENOTE_GIT_CONFIG_ERR "")
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" config --get-regexp "^submodule\\..*\\.ignore$"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE CIMPLENOTE_GIT_SUBMODULE_IGNORE
        ERROR_VARIABLE CIMPLENOTE_GIT_CONFIG_ERR
        RESULT_VARIABLE CIMPLENOTE_GIT_CONFIG_RC)
    if(NOT CIMPLENOTE_GIT_CONFIG_RC EQUAL 0)
        set(CIMPLENOTE_GIT_SUBMODULE_IGNORE "")
    endif()
    cimplenote_git_config_arguments("${CIMPLENOTE_GIT_SUBMODULE_IGNORE}" CIMPLENOTE_GIT_CONFIG_ARGS)
    cimplenote_git_status_arguments(CIMPLENOTE_GIT_STATUS_ARGS)
    set(CIMPLENOTE_GIT_STATUS_FILE "${CMAKE_BINARY_DIR}/cimplenote-git-status.z")
    set(CIMPLENOTE_GIT_LS_FILES_FILE "${CMAKE_BINARY_DIR}/cimplenote-git-ls-files.z")
    set(CIMPLENOTE_GIT_STATUS_ERR_FILE "${CMAKE_BINARY_DIR}/cimplenote-git-status.err")
    set(CIMPLENOTE_GIT_LS_FILES_ERR_FILE "${CMAKE_BINARY_DIR}/cimplenote-git-ls-files.err")
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" ${CIMPLENOTE_GIT_CONFIG_ARGS} ${CIMPLENOTE_GIT_STATUS_ARGS}
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_FILE "${CIMPLENOTE_GIT_STATUS_FILE}"
        ERROR_FILE "${CIMPLENOTE_GIT_STATUS_ERR_FILE}"
        RESULT_VARIABLE CIMPLENOTE_GIT_PORCELAIN_STATUS)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" ${CIMPLENOTE_GIT_CONFIG_ARGS} ls-files -v -z
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_FILE "${CIMPLENOTE_GIT_LS_FILES_FILE}"
        ERROR_FILE "${CIMPLENOTE_GIT_LS_FILES_ERR_FILE}"
        RESULT_VARIABLE CIMPLENOTE_GIT_LS_FILES_STATUS)
    set(CIMPLENOTE_GIT_PORCELAIN_HEX "")
    set(CIMPLENOTE_GIT_LS_FILES_HEX "")
    set(CIMPLENOTE_GIT_STATUS_ERR "")
    set(CIMPLENOTE_GIT_LS_FILES_ERR "")
    if(EXISTS "${CIMPLENOTE_GIT_STATUS_FILE}")
        file(READ "${CIMPLENOTE_GIT_STATUS_FILE}" CIMPLENOTE_GIT_PORCELAIN_HEX HEX)
    endif()
    if(EXISTS "${CIMPLENOTE_GIT_LS_FILES_FILE}")
        file(READ "${CIMPLENOTE_GIT_LS_FILES_FILE}" CIMPLENOTE_GIT_LS_FILES_HEX HEX)
    endif()
    if(EXISTS "${CIMPLENOTE_GIT_STATUS_ERR_FILE}")
        file(READ "${CIMPLENOTE_GIT_STATUS_ERR_FILE}" CIMPLENOTE_GIT_STATUS_ERR)
    endif()
    if(EXISTS "${CIMPLENOTE_GIT_LS_FILES_ERR_FILE}")
        file(READ "${CIMPLENOTE_GIT_LS_FILES_ERR_FILE}" CIMPLENOTE_GIT_LS_FILES_ERR)
    endif()
    if(NOT CIMPLENOTE_GIT_CONFIG_ERR STREQUAL "")
        string(APPEND CIMPLENOTE_GIT_STATUS_ERR "${CIMPLENOTE_GIT_CONFIG_ERR}")
    endif()
    cimplenote_git_sha_from_inspection(
        "${CIMPLENOTE_GIT_REV_OK}"
        "${CIMPLENOTE_GIT_SHA_RAW}"
        "${CIMPLENOTE_GIT_PORCELAIN_STATUS}"
        "${CIMPLENOTE_GIT_LS_FILES_STATUS}"
        "${CIMPLENOTE_GIT_STATUS_ERR}"
        "${CIMPLENOTE_GIT_LS_FILES_ERR}"
        "${CIMPLENOTE_GIT_PORCELAIN_HEX}"
        "${CIMPLENOTE_GIT_LS_FILES_HEX}"
        CIMPLENOTE_GIT_SHA)
endif()
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cimplenote_build_id.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/cimplenote_build_id.h"
    @ONLY)

add_library(cimplenote_window STATIC
    MainWindow.cpp
    MainWindow.h
    Theme.cpp
    Theme.h
    Icons.cpp
    Icons.h
    TabButton.cpp
    TabButton.h
    MarkdownHighlighter.cpp
    MarkdownHighlighter.h
    "${CMAKE_SOURCE_DIR}/src/core/Document.h")
target_include_directories(cimplenote_window PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cimplenote_window PUBLIC Qt6::Widgets PRIVATE Qt6::Svg)
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/resources/icons/menu.svg" PROPERTIES QT_RESOURCE_ALIAS "icons/menu.svg")
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/resources/icons/plus.svg" PROPERTIES QT_RESOURCE_ALIAS "icons/plus.svg")
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/resources/icons/x.svg" PROPERTIES QT_RESOURCE_ALIAS "icons/x.svg")
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/resources/icons/panel-left.svg" PROPERTIES QT_RESOURCE_ALIAS "icons/panel-left.svg")
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/resources/icons/panel-left-close.svg" PROPERTIES QT_RESOURCE_ALIAS "icons/panel-left-close.svg")
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/resources/icons/file-code.svg" PROPERTIES QT_RESOURCE_ALIAS "icons/file-code.svg")
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/resources/icons/file-text.svg" PROPERTIES QT_RESOURCE_ALIAS "icons/file-text.svg")
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/resources/style/app.qss" PROPERTIES QT_RESOURCE_ALIAS "style/app.qss")
qt_add_resources(cimplenote_window cimplenote_resources
    PREFIX "/"
    FILES
        "${CMAKE_SOURCE_DIR}/resources/icons/menu.svg"
        "${CMAKE_SOURCE_DIR}/resources/icons/plus.svg"
        "${CMAKE_SOURCE_DIR}/resources/icons/x.svg"
        "${CMAKE_SOURCE_DIR}/resources/icons/panel-left.svg"
        "${CMAKE_SOURCE_DIR}/resources/icons/panel-left-close.svg"
        "${CMAKE_SOURCE_DIR}/resources/icons/file-code.svg"
        "${CMAKE_SOURCE_DIR}/resources/icons/file-text.svg"
        "${CMAKE_SOURCE_DIR}/resources/style/app.qss")
cimplenote_configure_target(cimplenote_window)

qt_add_executable(CimpleNote main.cpp)
target_include_directories(CimpleNote PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(CimpleNote PRIVATE cimplenote_window)
cimplenote_configure_target(CimpleNote)
set_target_properties(CimpleNote PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE FALSE)
