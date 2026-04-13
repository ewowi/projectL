cmake_minimum_required(VERSION 3.16)
project(projectMM CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Main binary
add_executable(projectMM src/main.cpp)

# Tests
enable_testing()
add_subdirectory(tests)
