## game_model
# Create core library

file(GLOB_RECURSE GAMEMODEL_SOURCES "src/*.cpp")
list(FILTER GAMEMODEL_SOURCES EXCLUDE REGEX "src/exec/.*\.cpp$")
list(FILTER GAMEMODEL_SOURCES EXCLUDE REGEX "src/tests/.*\.cpp$")
list(FILTER GAMEMODEL_SOURCES EXCLUDE REGEX "src/pybind/.*\.cpp$")
add_library(game_model SHARED ${GAMEMODEL_SOURCES})
target_link_libraries(game_model PUBLIC ompeval gtl)
find_package(Boost REQUIRED)



# Add include directories
# Boost library is required for game event signals support
target_include_directories(game_model PUBLIC 
    $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/game_model/include>)
target_include_directories(game_model PUBLIC ${Boost_INCLUDE_DIRS})
target_include_directories(game_model PUBLIC ${CMAKE_SOURCE_DIR}/extern/json/include)


## game_model_py
# Create Python module

file(GLOB_RECURSE PYBIND_SOURCES "src/pybind/*.cpp")
pybind11_add_module(game_model_py 
    ${PYBIND_SOURCES}
)

target_include_directories(game_model_py PRIVATE 
    ${pybind11_INCLUDE_DIRS})
target_link_libraries(game_model_py PRIVATE game_model)

# Set Python module output directory
set_target_properties(game_model_py PROPERTIES
LIBRARY_OUTPUT_DIRECTORY ${PYTHON_LIBRARY_OUTPUT_DIRECTORY})

# Create executables for all exec files
file(GLOB EXEC_SOURCES "exec/*.cpp")
foreach(EXEC_FILE ${EXEC_SOURCES})
    get_filename_component(EXEC_NAME ${EXEC_FILE} NAME_WE)
    add_executable(${EXEC_NAME}_game_model_exec ${EXEC_FILE})
    target_link_libraries(${EXEC_NAME}_game_model_exec PUBLIC game_model)
endforeach()

# Add test executable
include(GoogleTest)
enable_testing()

file(GLOB_RECURSE TEST_SOURCES "src/tests/*.cpp")
list(FILTER TEST_SOURCES EXCLUDE REGEX "src/tests/ignore/.*\.cpp$")
add_executable(test_game_model ${TEST_SOURCES})
target_link_libraries(test_game_model PRIVATE game_model)
target_link_libraries(test_game_model PRIVATE GTest::gtest_main)
target_include_directories(test_game_model PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/tests")
gtest_discover_tests(test_game_model)
