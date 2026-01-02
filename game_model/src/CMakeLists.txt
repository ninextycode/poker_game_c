## game_model
# Create core library
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wl,-Bsymbolic")

file(GLOB_RECURSE GAMEMODEL_SOURCES "game_model/*.cpp")
list(FILTER GAMEMODEL_SOURCES EXCLUDE REGEX "game_model/pybind/.*\.cpp$")
add_library(game_model SHARED ${GAMEMODEL_SOURCES})
target_link_libraries(game_model PUBLIC ompeval)
find_package(Boost REQUIRED)



# Add include directories
# Boost library is required for game event signals support
target_include_directories(game_model PUBLIC 
    $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/game_model/include>)
target_include_directories(game_model PUBLIC ${Boost_INCLUDE_DIRS})


## game_model_py
# Create Python module

file(GLOB_RECURSE PYBIND_SOURCES "game_model/pybind/*.cpp")
pybind11_add_module(game_model_py 
    ${PYBIND_SOURCES}
)

target_include_directories(game_model_py PRIVATE 
    ${pybind11_INCLUDE_DIRS})
target_link_libraries(game_model_py PRIVATE game_model)

# Set Python module output directory
set_target_properties(game_model_py PROPERTIES
LIBRARY_OUTPUT_DIRECTORY ${PYTHON_LIBRARY_OUTPUT_DIRECTORY})


# Add learning code
file(GLOB_RECURSE LEARNING_SOURCES "learning/*.cpp")
add_library(learning SHARED ${LEARNING_SOURCES})
target_link_libraries(learning PUBLIC game_model)
target_link_libraries(learning PUBLIC game_algorithms)

# Create executables for all exec files
file(GLOB EXEC_SOURCES "exec/*.cpp")
foreach(EXEC_FILE ${EXEC_SOURCES})
    get_filename_component(EXEC_NAME ${EXEC_FILE} NAME_WE)
    add_executable(${EXEC_NAME} ${EXEC_FILE})
    target_link_libraries(${EXEC_NAME} PUBLIC learning)
endforeach()

# Add test executable
include(GoogleTest)
enable_testing()

file(GLOB_RECURSE TEST_SOURCES "tests/*.cpp")
add_executable(project_gtest ${TEST_SOURCES})
target_link_libraries(project_gtest PRIVATE game_model)
target_link_libraries(project_gtest PRIVATE GTest::gtest_main)
target_include_directories(project_gtest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
gtest_discover_tests(project_gtest)
