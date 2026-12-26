# Optional library modules and the warning/link seams they share.
# add_subdirectory runs only when that module's CMakeLists.txt exists, so
# today's build is unchanged until a later unit adds one.
#
# A module CMakeLists.txt should:
#   add_library(cimplenote_<mod> ...)
#   cimplenote_apply_warnings(cimplenote_<mod>)
#   cimplenote_configure_target(cimplenote_<mod>)  # sanitizers, if needed
#   cimplenote_register_module(cimplenote_<mod>)   # optional; well-known
#                                                  # names are linked anyway
#
# Well-known library target names, linked onto CimpleNote when they exist:
#   cimplenote_core, cimplenote_storage, cimplenote_markdown, cimplenote_search
# Extra names go on the CIMPLENOTE_MODULE_LIBS global property.
# cimplenote_link_modules(CimpleNote) is a no-op while none of those targets
# exist, so the CimpleNote link line stays identical to today.

function(cimplenote_apply_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE
            /W4
            /WX
            /permissive-)
    else()
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wshadow
            -Werror)
    endif()
endfunction()

define_property(GLOBAL PROPERTY CIMPLENOTE_MODULE_LIBS
    BRIEF_DOCS "Optional module libraries linked onto CimpleNote"
    FULL_DOCS "Target names appended by cimplenote_register_module.")

function(cimplenote_register_module lib)
    set_property(GLOBAL APPEND PROPERTY CIMPLENOTE_MODULE_LIBS "${lib}")
endfunction()

function(cimplenote_link_modules target)
    if(NOT TARGET ${target})
        return()
    endif()
    set(libs "")
    foreach(_mod IN ITEMS core storage markdown search)
        list(APPEND libs "cimplenote_${_mod}")
    endforeach()
    get_property(_extra GLOBAL PROPERTY CIMPLENOTE_MODULE_LIBS)
    foreach(_lib IN LISTS _extra)
        list(APPEND libs "${_lib}")
    endforeach()
    list(REMOVE_DUPLICATES libs)
    foreach(_lib IN LISTS libs)
        if(TARGET ${_lib})
            target_link_libraries(${target} PRIVATE ${_lib})
        endif()
    endforeach()
endfunction()

foreach(_mod IN ITEMS core storage markdown search)
    if(EXISTS "${CMAKE_SOURCE_DIR}/src/${_mod}/CMakeLists.txt")
        add_subdirectory("src/${_mod}")
    endif()
endforeach()
