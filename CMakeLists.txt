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

# cpp-httplib (header-only, PC HTTP server)
FetchContent_Declare(
    httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG        v0.18.5
    GIT_SHALLOW    TRUE
)
set(HTTPLIB_COMPILE OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(httplib)

# Frontend bundle — regenerate frontend_bundle.h when any frontend source changes.
# Requires Python3; if not found, the committed header is used as-is.
find_package(Python3 QUIET)
if(Python3_FOUND)
    add_custom_command(
        OUTPUT  ${CMAKE_SOURCE_DIR}/src/frontend/frontend_bundle.h
        COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/scripts/gen_frontend_bundle.py
        DEPENDS ${CMAKE_SOURCE_DIR}/src/frontend/index.html
                ${CMAKE_SOURCE_DIR}/src/frontend/style.css
                ${CMAKE_SOURCE_DIR}/src/frontend/app.js
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        COMMENT "Regenerating frontend_bundle.h"
    )
    add_custom_target(frontend_bundle
        DEPENDS ${CMAKE_SOURCE_DIR}/src/frontend/frontend_bundle.h
    )
else()
    # Python3 not found — use the committed frontend_bundle.h without regenerating.
    add_custom_target(frontend_bundle)
endif()

# Core library — Scheduler, ModuleManager, TypeRegistry and supporting classes.
# src/ is PUBLIC so any target linking core can include "core/Foo.h" directly.
add_library(core STATIC
    src/core/Logger.cpp
    src/core/Scheduler.cpp
    src/core/TypeRegistry.cpp
    src/core/ModuleManager.cpp
)
target_include_directories(core PUBLIC src)
target_link_libraries(core PUBLIC ArduinoJson)
# Read version from library.json — single source of truth shared with PlatformIO.
file(READ "${CMAKE_SOURCE_DIR}/library.json" _lib_json)
string(REGEX MATCH "\"version\"[ \t]*:[ \t]*\"([^\"]+)\"" _ "${_lib_json}")
set(_app_version "${CMAKE_MATCH_1}")
target_compile_definitions(core PUBLIC BUILD_TARGET="PC" APP_VERSION="${_app_version}")

# Main binary — ModuleRegistrations.cpp is in the executable (not the lib)
# to avoid the static-library dead-stripping problem with REGISTER_MODULE statics.
add_executable(projectMM
    src/main.cpp
    src/core/AppRoutes.cpp
    src/core/CoreRegistrations.cpp
    src/modules/ModuleRegistrations.cpp
)
target_link_libraries(projectMM PRIVATE core httplib)
if(WIN32)
  target_link_libraries(projectMM PRIVATE ws2_32)
  if(NOT MSVC)
    # Statically link C++ runtime + Clang/MinGW support libs (libc++, libunwind)
    # so the exe runs without llvm-mingw DLLs on the target machine.
    # MSVC runtime is always present on Windows 10+ via VC redist — no /MT needed.
    target_link_options(projectMM PRIVATE -static)
  endif()
endif()
add_dependencies(projectMM frontend_bundle)
string(TIMESTAMP BUILD_DATE "%Y-%m-%d" UTC)
string(TIMESTAMP BUILD_TIME "%H:%M:%S" UTC)
target_compile_definitions(projectMM PRIVATE
    "BUILD_DATE=\"${BUILD_DATE}\""
    "BUILD_TIME=\"${BUILD_TIME}\""
)

# PAL boundary enforcement: compile the PAL-free core headers with src_stubs/
# before src/ on the include path. Any #include "pal/..." in a listed file
# hits a stub that triggers a #error, making the violation a compile error.
# Excluded from this target (documented violations, see release-06.md Sprint 1):
#   StatefulModule.h/TypeRegistry.h/ProducerModule.h/ConsumerModule.h/ModuleManager.h
#                   -- via StatefulModule.h -> pal/Pal.h (runSetup/runLoop inline bodies)
#   Scheduler.h/cpp -- pal/MemoryStats.h, pal/Pal.h (timing, semaphore, logging)
#   PhysMap.h       -- pal/Pal.h (psram_malloc/free)
#   ModuleManager.cpp -- pal/Pal.h, pal/FileSystem.h (state persistence)
add_library(core_only OBJECT
    src/core/Logger.cpp
    tests/pal_boundary_check.cpp
)
target_include_directories(core_only PRIVATE
    tests/pal_stubs  # fake pal/ headers that #error on inclusion — must come first
    src
)
target_link_libraries(core_only PRIVATE ArduinoJson)
target_compile_definitions(core_only PRIVATE BUILD_TARGET="core_only" APP_VERSION="0.0.0")

# Tests
enable_testing()
add_subdirectory(tests)
