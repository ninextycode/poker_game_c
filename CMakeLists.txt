cmake_minimum_required(VERSION 3.15)
project(poker_bot CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

# 03 - aggressive optimizations, O0 - no optimizations
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3 -Wall -Wpedantic")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Ofast -march=native -flto -ffast-math -funroll-all-loops -fmodulo-sched -fstrict-aliasing -DNDEBUG")

# set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O0 -Wall -Wpedantic")

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wreturn-local-addr -Werror=return-local-addr")

# Set output directories
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(PYTHON_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/python_lib)

add_subdirectory(extern/googletest)
add_subdirectory(extern/ompeval/src)
add_subdirectory(extern/pybind11)
add_subdirectory(extern/game_algorithms)
add_subdirectory(extern/CLI11)
add_subdirectory(game_model)
add_subdirectory(solver)
