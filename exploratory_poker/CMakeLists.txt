# Card-abstraction / clustering pipeline (formerly the standalone exploratory_poker repo).
# Build settings, output directories, and the externals it depends on
# (googletest, pybind11, ompeval, gtl) are all provided by the root CMakeLists.

enable_testing()

add_subdirectory(ompeval_pybind11)  # exposes ompeval to python (ompeval_cpp module)
add_subdirectory(cpp_utils)
add_subdirectory(tests)
