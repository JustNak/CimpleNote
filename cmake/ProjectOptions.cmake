# Warnings are errors on our targets. Qt's imported targets are system
# includes, so GCC/Clang use -isystem and MSVC uses /external:I.
# /external:W0 and /external:env:INCLUDE keep that system-include treatment
# in force under /W4 /WX. They are not warning suppressions for our code.

option(CIMPLENOTE_SANITIZERS
    "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

if(CIMPLENOTE_SANITIZERS AND NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "CIMPLENOTE_SANITIZERS requires Clang")
endif()

function(cimplenote_configure_target target)
    if(MSVC)
        target_compile_options(${target} PRIVATE
            /W4
            /WX
            /permissive-
            /external:W0
            /external:env:INCLUDE)
    else()
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wshadow
            -Werror)
    endif()

    if(CIMPLENOTE_SANITIZERS)
        target_compile_options(${target} PRIVATE
            -fsanitize=address,undefined
            -fno-omit-frame-pointer
            -fno-sanitize=vptr)
        # Throwaway: main.cpp is the only translation unit of CimpleNote,
        # so this target omits -fno-sanitize-recover=all.
        if(NOT target STREQUAL "CimpleNote")
            target_compile_options(${target} PRIVATE
                -fno-sanitize-recover=all)
        endif()
        target_link_options(${target} PRIVATE
            -fsanitize=address,undefined)
    endif()
endfunction()
