# Download doctest single header into the build directory.
# This avoids pulling in doctest's CMakeLists.txt (which has a cmake_minimum_required
# version incompatible with CMake 3.30+).
set(DOCTEST_HEADER "${CMAKE_CURRENT_BINARY_DIR}/doctest/doctest.h")
if(NOT EXISTS "${DOCTEST_HEADER}")
  message(STATUS "Downloading doctest header...")
  file(DOWNLOAD
    "https://raw.githubusercontent.com/doctest/doctest/v2.4.11/doctest/doctest.h"
    "${DOCTEST_HEADER}"
    TLS_VERIFY ON
  )
endif()

add_executable(tests
    test_scheduler.cpp
    test_sine_effect.cpp
    test_layers.cpp
    test_memory_stats.cpp
    test_health_checks.cpp
    test_module_manager.cpp
    test_controls_and_kv.cpp
    test_brightness_mod.cpp
    test_http_server.cpp
    test_websocket.cpp
    test_system_info.cpp
    # ModuleRegistrations.cpp compiled into the test binary (not into core)
    # to prevent the linker from dead-stripping the REGISTER_MODULE statics.
    ../src/modules/ModuleRegistrations.cpp
)
target_include_directories(tests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(tests PRIVATE core)
target_compile_definitions(tests PRIVATE FIRMWARE_VERSION="dev")

add_test(NAME tests COMMAND tests)
