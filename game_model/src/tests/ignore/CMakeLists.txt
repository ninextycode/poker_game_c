add_executable(poker_game_test test.cpp)

# Find required Boost libraries
# find_package(Boost REQUIRED)

# Link to the game_model library
target_link_libraries(poker_game_test 
    PRIVATE 
    game_model
    # ${Boost_LIBRARIES}
    pthread
)

# Add include directories
target_include_directories(poker_game_test 
    PRIVATE 
        ${CMAKE_SOURCE_DIR}/game_model/include
        ${Boost_INCLUDE_DIRS}
)


add_executable(cpp_test cpp_test.cpp)