cmake_minimum_required(VERSION 3.25)

project(CimpleNote LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12.1 EXACT REQUIRED COMPONENTS Core Gui Widgets Svg Test)

qt_standard_project_setup()

include(cmake/ProjectOptions.cmake)

get_target_property(CIMPLENOTE_QT_CORE_TYPE Qt6::Core TYPE)
if(NOT CIMPLENOTE_QT_CORE_TYPE STREQUAL "SHARED_LIBRARY")
    message(FATAL_ERROR
        "Qt must be linked dynamically (Qt6::Core type is ${CIMPLENOTE_QT_CORE_TYPE})")
endif()

include(cmake/Modules.cmake)

include(CTest)

add_subdirectory(src/app)
cimplenote_link_modules(CimpleNote)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
