#pragma once
// Fallback definitions for build-system-injected macros.
// projectMM's CMakeLists.txt and inject_build_info.py provide the real values.
// When projectMM is consumed as a library (e.g. FastLED-MM via lib_deps), the
// pre-script does not run, so these fallbacks ensure the library still compiles.
#ifndef APP_VERSION
  #define APP_VERSION "0.0.0"
#endif
#ifndef BUILD_TARGET
  #define BUILD_TARGET "unknown"
#endif
#ifndef BUILD_DATE
  #define BUILD_DATE __DATE__
#endif
#ifndef BUILD_TIME
  #define BUILD_TIME __TIME__
#endif
