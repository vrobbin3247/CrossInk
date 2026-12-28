# Exercise the real device transport branch, not the simulator HTTP adapter.
add_executable(BookOrbitClientTest BookOrbitClientTest.cpp ${REPO_ROOT}/src/network/BookOrbitClient.cpp)
target_include_directories(BookOrbitClientTest PRIVATE stubs ${REPO_ROOT}/test/clipping_sync/stubs
  ${REPO_ROOT}/src ${REPO_ROOT}/lib/KOReaderSync)
target_link_libraries(BookOrbitClientTest PRIVATE crosspoint_test_common GTest::gtest_main ArduinoJson)
gtest_discover_tests(BookOrbitClientTest)
