cimplenote_add_qt_test(tst_shell tst_shell.cpp LIBRARIES cimplenote_window cimplenote_markdown)
add_test(NAME tst_shell_hidpi COMMAND tst_shell hidpiTabGlyphNotCropped)
set_tests_properties(tst_shell_hidpi PROPERTIES
    ENVIRONMENT "QT_SCALE_FACTOR=2;QT_QPA_PLATFORM=offscreen")
add_test(NAME tst_shell_hidpi_tab_layout COMMAND tst_shell section1013TabClosePlacement)
set_tests_properties(tst_shell_hidpi_tab_layout PROPERTIES
    ENVIRONMENT "QT_SCALE_FACTOR=2;QT_QPA_PLATFORM=offscreen")
