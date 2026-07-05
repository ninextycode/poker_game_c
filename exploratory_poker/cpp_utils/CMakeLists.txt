set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB CPP_UTILS_SOURCES_ALL "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
list(FILTER CPP_UTILS_SOURCES_ALL EXCLUDE REGEX "(pybind|main|exec)")

set(CPP_UTILS_SOURCES ${CPP_UTILS_SOURCES_ALL})

find_package(OpenMP REQUIRED)
find_package(Threads REQUIRED)
find_package(TBB REQUIRED)

add_library(cpp_utils_lib STATIC ${CPP_UTILS_SOURCES})
set_target_properties(cpp_utils_lib PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(cpp_utils_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(cpp_utils_lib PUBLIC game_model)
target_link_libraries(cpp_utils_lib PUBLIC ompeval)
target_link_libraries(cpp_utils_lib PUBLIC Threads::Threads)
target_link_libraries(cpp_utils_lib PUBLIC TBB::tbb)
target_compile_definitions(cpp_utils_lib PUBLIC _GLIBCXX_USE_TBB_PAR_BACKEND=1)
target_link_libraries(cpp_utils_lib PUBLIC OpenMP::OpenMP_CXX)
target_link_libraries(cpp_utils_lib PUBLIC gtl)

# Executables for src/exec/**/*.cpp; subdir path is prefix (slashes -> _), all under build/bin
file(GLOB_RECURSE EXEC_SOURCES CONFIGURE_DEPENDS "src/exec/*.cpp")
set(EXEC_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/src/exec")
message(STATUS "cpp_utils exec sources: ${EXEC_SOURCES}")
foreach(CPP_FILE ${EXEC_SOURCES})
    file(RELATIVE_PATH EXEC_REL "${EXEC_ROOT}" "${CPP_FILE}")
    get_filename_component(EXEC_DIR "${EXEC_REL}" DIRECTORY)
    get_filename_component(EXEC_STEM "${EXEC_REL}" NAME_WE)
    string(REPLACE "/" "_" EXEC_PREFIX "${EXEC_DIR}")
    if(EXEC_PREFIX)
        set(EXEC_NAME "${EXEC_PREFIX}_${EXEC_STEM}_explore_exec")
    else()
        set(EXEC_NAME "${EXEC_STEM}_explore_exec")
    endif()
    add_executable(${EXEC_NAME} ${CPP_FILE})
    target_include_directories(${EXEC_NAME} PRIVATE ${CMAKE_SOURCE_DIR}/solver/include)
    target_link_libraries(${EXEC_NAME} PRIVATE cpp_utils_lib)
    install(TARGETS ${EXEC_NAME} DESTINATION ${CMAKE_INSTALL_BINDIR})
endforeach()

pybind11_add_module(cpp_utils_py ${CMAKE_CURRENT_SOURCE_DIR}/src/pybind.cpp)

target_include_directories(cpp_utils_py PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(cpp_utils_py PRIVATE cpp_utils_lib)

set_target_properties(cpp_utils_py PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${PYTHON_LIBRARY_OUTPUT_DIRECTORY}
)
