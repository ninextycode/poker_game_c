include(GoogleTest)

file(GLOB TEST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
add_executable(cpp_utils_tests ${TEST_SOURCES})

target_link_libraries(cpp_utils_tests PRIVATE
	GTest::gtest GTest::gtest_main
	cpp_utils_lib
)

add_test(NAME cpp_utils_tests COMMAND cpp_utils_tests)

gtest_discover_tests(cpp_utils_tests)  # registers each TEST with CTest

