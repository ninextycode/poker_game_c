# Solver subproject
file(GLOB_RECURSE SOLVER_SOURCES "src/*.cpp")
list(FILTER SOLVER_SOURCES EXCLUDE REGEX "src/exec/.*\.cpp$")
list(FILTER SOLVER_SOURCES EXCLUDE REGEX "src/test/.*\.cpp$")
list(FILTER SOLVER_SOURCES EXCLUDE REGEX "src/pybind/.*\.cpp$")


find_package(CURL REQUIRED)
find_package(OpenMP REQUIRED)

add_library(solver SHARED ${SOLVER_SOURCES})

target_include_directories(solver PUBLIC
    $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/solver/include>
    $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/game_model/include>
    $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/extern/json/include>
)

target_link_libraries(solver PUBLIC game_model)
target_link_libraries(solver PUBLIC game_algorithms)
target_link_libraries(solver PUBLIC CURL::libcurl)
target_link_libraries(solver PUBLIC OpenMP::OpenMP_CXX)
target_link_libraries(solver PUBLIC CLI11::CLI11)
target_link_libraries(solver PUBLIC PTHASH)
target_link_libraries(solver PUBLIC Eigen3::Eigen)

# Create executables for all exec files
file(GLOB EXEC_SOURCES "src/exec/*.cpp")
message(STATUS "Solver exec sources: ${EXEC_SOURCES}")
foreach(EXEC_FILE ${EXEC_SOURCES})
    get_filename_component(EXEC_NAME ${EXEC_FILE} NAME_WE)
    add_executable(${EXEC_NAME}_solver_exec ${EXEC_FILE})
    target_link_libraries(${EXEC_NAME}_solver_exec PUBLIC solver)
endforeach()

# Add solver tests
include(GoogleTest)

file(GLOB_RECURSE SOLVER_TEST_SOURCES "src/test/*.cpp")
if(SOLVER_TEST_SOURCES)
    add_executable(test_solver ${SOLVER_TEST_SOURCES})
    target_link_libraries(test_solver PRIVATE solver)
    target_link_libraries(test_solver PRIVATE GTest::gtest_main)
    target_include_directories(test_solver PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/test")
    gtest_discover_tests(test_solver)
endif()

# solver_py — Python module (mirrors game_model_py)
file(GLOB SOLVER_PYBIND_SOURCES "src/pybind/*.cpp")
pybind11_add_module(solver_py ${SOLVER_PYBIND_SOURCES})
target_include_directories(solver_py PRIVATE ${pybind11_INCLUDE_DIRS})
target_link_libraries(solver_py PRIVATE solver)
set_target_properties(solver_py PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${PYTHON_LIBRARY_OUTPUT_DIRECTORY})

# solver_py imports game_model_py at runtime (pybind shared types, e.g. BetType); build game_model_py first.
add_dependencies(solver_py game_model_py)
