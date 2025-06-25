## game_model
# Create core library
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wl,-Bsymbolic")

file(GLOB_RECURSE GAMEMODEL_SOURCES "game_model/*.cpp")
list(FILTER GAMEMODEL_SOURCES EXCLUDE REGEX "game_model/pybind/.*\.cpp$")
add_library(game_model SHARED ${GAMEMODEL_SOURCES})
target_link_libraries(game_model PRIVATE ompeval)
find_package(Boost REQUIRED)

# Add executable for testing
file(GLOB_RECURSE LEARNING_SOURCES "learning/*.cpp")
add_executable(test_learning ${LEARNING_SOURCES})
target_link_libraries(test_learning PRIVATE game_model)
target_link_libraries(test_learning PRIVATE game_algorithms)


# Add include directories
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


# Add executable for ev testing
add_executable(test_ev tests/test_ev.cpp)
target_link_libraries(test_ev PRIVATE game_model)
target_link_libraries(test_ev PRIVATE ompeval)