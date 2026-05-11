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
    # doctest_main.cpp provides DOCTEST_CONFIG_IMPLEMENT and main().
    # All other test files include <doctest/doctest.h> only.
    doctest_main.cpp
    test_scheduler.cpp
    test_sine_effect.cpp
    test_layers.cpp
    test_memory_stats.cpp
    test_health_checks.cpp
    test_module_manager.cpp
    test_controls_and_kv.cpp
    test_http_server.cpp
    test_websocket.cpp
    test_system_info.cpp
    test_integration.cpp
    test_network.cpp
    test_stateful_module.cpp
    test_preview_e2e.cpp
    test_coord3d.cpp
    test_effects_2d.cpp
    test_artnet.cpp
    test_system_utils.cpp
    test_logger.cpp
    test_producer_consumer.cpp
    test_physmap.cpp
    test_modifiers.cpp
    test_layouts.cpp
    test_reorder.cpp
    test_observability.cpp
    test_scenarios.cpp
    test_techdebt.cpp
    # Registration files compiled into the test binary (not into core)
    # to prevent the linker from dead-stripping the REGISTER_MODULE statics.
    ../src/core/CoreRegistrations.cpp
    ../src/modules/ModuleRegistrations.cpp
)
target_include_directories(tests PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}"  # doctest/ downloaded header
    "${CMAKE_CURRENT_SOURCE_DIR}"  # ws_test_client.h and other test helpers
)
target_link_libraries(tests PRIVATE core httplib)
if(WIN32)
  target_link_libraries(tests PRIVATE ws2_32)
  if(NOT MSVC)
    target_link_options(tests PRIVATE -static)
  endif()
endif()
target_compile_definitions(tests PRIVATE BUILD_TARGET="PC")

add_test(NAME tests COMMAND tests)
