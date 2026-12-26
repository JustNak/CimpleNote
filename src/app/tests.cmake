function(cimplenote_add_qt_test name)
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE cimplenote_window Qt6::Test)
    cimplenote_configure_target(${name})
    set_target_properties(${name} PROPERTIES
        WIN32_EXECUTABLE FALSE
        MACOSX_BUNDLE FALSE)
    if(MSVC)
        # A WINDOWS subsystem drops Qt Test stdout when ctest redirects the
        # handles. CONSOLE keeps that output on the pipe the Windows log reads.
        target_link_options(${name} PRIVATE "/SUBSYSTEM:CONSOLE" "/ENTRY:mainCRTStartup")
    endif()
    add_test(NAME ${name} COMMAND ${name})
endfunction()

cimplenote_add_qt_test(tst_theme)
