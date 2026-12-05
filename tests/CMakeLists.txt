qt_add_executable(tst_smoke tst_smoke.cpp)
target_link_libraries(tst_smoke PRIVATE cimplenote_window Qt6::Test)
cimplenote_configure_target(tst_smoke)
set_target_properties(tst_smoke PROPERTIES
    WIN32_EXECUTABLE FALSE
    MACOSX_BUNDLE FALSE)

add_test(NAME tst_smoke COMMAND tst_smoke)
