add_executable(XtcPageCacheTest XtcPageCacheTest.cpp)
target_include_directories(XtcPageCacheTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/src/activities/reader
)
target_link_libraries(XtcPageCacheTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(XtcPageCacheTest)
