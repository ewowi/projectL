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
    test_phase1.cpp
    test_phase3.cpp
    test_phase4.cpp
    test_phase5.cpp
    test_phase6.cpp
    test_phase7.cpp
    test_phase8.cpp
    test_phase9.cpp
    test_phase10.cpp
    test_phase11.cpp
    # ModuleRegistrations.cpp compiled into the test binary (not into core)
    # to prevent the linker from dead-stripping the REGISTER_MODULE statics.
    ../src/modules/ModuleRegistrations.cpp
)
target_include_directories(tests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(tests PRIVATE core)

add_test(NAME phase1 COMMAND tests)
