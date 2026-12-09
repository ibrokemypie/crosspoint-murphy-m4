add_executable(AutoSyncPendingTest
  AutoSyncPendingTest.cpp
  ${REPO_ROOT}/lib/KOReaderSync/AutoSyncPending.cpp
  ${REPO_ROOT}/lib/KOReaderSync/AutoSyncPolicy.cpp
  ${REPO_ROOT}/lib/KOReaderSync/ProgressComparison.cpp
)

target_include_directories(AutoSyncPendingTest PRIVATE
  ${REPO_ROOT}/lib/KOReaderSync
)

target_link_libraries(AutoSyncPendingTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(AutoSyncPendingTest)
