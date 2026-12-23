add_executable(LampLightTest LampLightTest.cpp)

target_include_directories(LampLightTest PRIVATE ../../src)

target_link_libraries(LampLightTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(LampLightTest)
