add_executable(AdcBatteryFilterTest
  AdcBatteryFilterTest.cpp
)

target_include_directories(AdcBatteryFilterTest PRIVATE
  ${REPO_ROOT}/lib/hal
)

target_link_libraries(AdcBatteryFilterTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(AdcBatteryFilterTest)
