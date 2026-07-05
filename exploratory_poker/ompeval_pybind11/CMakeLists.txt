# Build Python bindings for ompeval library
pybind11_add_module(ompeval_cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/pybind.cpp)

target_include_directories(ompeval_cpp PRIVATE ${CMAKE_SOURCE_DIR}/extern/ompeval/src)
target_link_libraries(ompeval_cpp PRIVATE ompeval)

set_target_properties(ompeval_cpp PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${PYTHON_LIBRARY_OUTPUT_DIRECTORY}
)

