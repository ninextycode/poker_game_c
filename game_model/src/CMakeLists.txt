## game_model
# Create core library
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wl,-Bsymbolic")

file(GLOB_RECURSE GAMEMODEL_SOURCES "game_model/*.cpp")
list(FILTER GAMEMODEL_SOURCES EXCLUDE REGEX "game_model/pybind/.*\.cpp$")
add_library(game_model SHARED ${GAMEMODEL_SOURCES})
target_link_libraries(game_model PRIVATE ompeval)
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

# Create executables for all test files
file(GLOB TEST_SOURCES "tests/*.cpp")
foreach(TEST_FILE ${TEST_SOURCES})
    get_filename_component(TEST_NAME ${TEST_FILE} NAME_WE)
    add_executable(${TEST_NAME} ${TEST_FILE})
    target_link_libraries(${TEST_NAME} PUBLIC learning)
endforeach()