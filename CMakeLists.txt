cmake_minimum_required(VERSION 3.29)
project(poker_bot CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Warnings for all configs; optimizations only for Release (Debug stays unoptimized)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wpedantic -Wreturn-local-addr -Werror=return-local-addr")
# gtl::flat_hash_map uses std::hardware_destructive_interference_size in alignas
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wno-interference-size")

# perf flags
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -g -fno-omit-frame-pointer")

# Always use optimization flags for all builds, including Debug.
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3 -mbmi2 -Ofast -march=native -ffast-math -funroll-all-loops -fmodulo-sched -fstrict-aliasing")

option(ENABLE_DEBUG "Enable debug mode, do not define NDEBUG" OFF)
option(ENABLE_TIMING "Enable detailed timing instrumentation" OFF)

if(NOT ENABLE_DEBUG)
    add_compile_definitions(NDEBUG)
endif()

if(NOT ENABLE_TIMING)
    add_compile_definitions(NTIMING)
endif()

# Link-time optimization: lets the compiler inline across translation units.
# CMAKE_INTERPROCEDURAL_OPTIMIZATION adds -flto and also switches static
# archives to gcc-ar/gcc-ranlib, which plain -flto in CMAKE_CXX_FLAGS does not.
# Disable with -DENABLE_LTO=OFF when profiling with perf: cross-unit inlining
# makes per-function attribution harder to read.
option(ENABLE_LTO "Enable link-time optimization" ON)
if(ENABLE_LTO)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
endif()


# set(CMAKE_CXX_FLAGS_RELEASE
#     "${CMAKE_CXX_FLAGS_RELEASE} -O3 -Ofast -march=native -flto -ffast-math -funroll-all-loops -fmodulo-sched -fstrict-aliasing -DNDEBUG"
# )

# Set output directories
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(PYTHON_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/python_lib)

add_subdirectory(extern/googletest)
add_subdirectory(extern/gtl)
add_subdirectory(extern/ompeval/src)
add_subdirectory(extern/pybind11)
add_subdirectory(extern/game_algorithms)
add_subdirectory(extern/CLI11)
add_subdirectory(extern/pthash)
add_subdirectory(extern/xtl)
add_subdirectory(extern/xtensor)
add_subdirectory(game_model)
add_subdirectory(solver)
add_subdirectory(exploratory_poker)
