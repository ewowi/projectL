cmake_minimum_required(VERSION 3.16)
project(projectMM CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Install git hooks automatically on configure so contributors don't need a manual step.
find_package(Git QUIET)
if(GIT_FOUND)
  execute_process(
    COMMAND ${GIT_EXECUTABLE} config core.hooksPath .githooks
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    RESULT_VARIABLE _git_config_result
  )
  if(_git_config_result EQUAL 0)
    message(STATUS "Git hooks configured: .githooks")
  endif()
endif()

# Core library — Scheduler and supporting classes.
# src/ is PUBLIC so any target linking core can include "core/Foo.h" directly.
add_library(core STATIC
    src/core/Scheduler.cpp
)
target_include_directories(core PUBLIC src)

# Main binary
add_executable(projectMM src/main.cpp)
target_link_libraries(projectMM PRIVATE core)

# Tests
enable_testing()
add_subdirectory(tests)
