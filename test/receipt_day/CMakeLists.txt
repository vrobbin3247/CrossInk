add_executable(ReceiptDayTest
 ReceiptDayTest.cpp
 ${REPO_ROOT}/src/activities/reader/ReceiptDay.cpp
 ${REPO_ROOT}/src/sync/SyncFiles.cpp
 ${REPO_ROOT}/lib/uzlib/src/uzlib_checksums.c
)
target_include_directories(ReceiptDayTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/stubs ${REPO_ROOT}/src/activities/reader
                           ${REPO_ROOT}/src/sync ${REPO_ROOT}/src ${REPO_ROOT}/lib/Memory ${REPO_ROOT}/lib/uzlib/src)
target_compile_definitions(ReceiptDayTest PRIVATE RECEIPT_DAY_TEST)
target_link_libraries(ReceiptDayTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(ReceiptDayTest)
