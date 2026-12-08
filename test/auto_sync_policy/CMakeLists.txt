add_executable(AutoSyncPolicyTest
  AutoSyncPolicyTest.cpp
  ${REPO_ROOT}/lib/KOReaderSync/AutoSyncPolicy.cpp
)

target_include_directories(AutoSyncPolicyTest PRIVATE
  ${REPO_ROOT}/lib/KOReaderSync
)

target_link_libraries(AutoSyncPolicyTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(AutoSyncPolicyTest)
