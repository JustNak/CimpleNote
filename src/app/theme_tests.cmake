cimplenote_add_qt_test(tst_theme tst_theme.cpp LIBRARIES cimplenote_window cimplenote_markdown)
add_test(NAME tst_theme_hidpi COMMAND tst_theme mutedIconStrokeFollowsScheme)
set_tests_properties(tst_theme_hidpi PROPERTIES
    ENVIRONMENT "QT_SCALE_FACTOR=2;QT_QPA_PLATFORM=offscreen")
