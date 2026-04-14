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

# ArduinoJson (header-only, used by core for config/state persistence)
include(FetchContent)
FetchContent_Declare(
    ArduinoJson
    GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git
    GIT_TAG        v7.2.1
    GIT_SHALLOW    TRUE
)
set(ARDUINOJSON_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ARDUINOJSON_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(ArduinoJson)

# Core library — Scheduler, ModuleManager, TypeRegistry and supporting classes.
# src/ is PUBLIC so any target linking core can include "core/Foo.h" directly.
add_library(core STATIC
    src/core/Scheduler.cpp
    src/core/TypeRegistry.cpp
    src/core/ModuleManager.cpp
)
target_include_directories(core PUBLIC src)
target_link_libraries(core PUBLIC ArduinoJson)

# Main binary — ModuleRegistrations.cpp is in the executable (not the lib)
# to avoid the static-library dead-stripping problem with REGISTER_MODULE statics.
add_executable(projectMM
    src/main.cpp
    src/modules/ModuleRegistrations.cpp
)
target_link_libraries(projectMM PRIVATE core)

# Copy modules.json to build directory so the binary finds it at runtime.
configure_file(data/modules.json ${CMAKE_BINARY_DIR}/modules.json COPYONLY)

# Tests
enable_testing()
add_subdirectory(tests)
