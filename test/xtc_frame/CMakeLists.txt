add_executable(XtcFrameTest XtcFrameTest.cpp)
target_include_directories(XtcFrameTest PRIVATE ${REPO_ROOT}/lib/Xtc/Xtc)
target_link_libraries(XtcFrameTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(XtcFrameTest)
