#pragma once

#include <cstdint>

// Memory and filesystem statistics snapshot.
// Values in bytes. Zero means unavailable on this platform.
struct MemoryStats {
  uint64_t ram_total = 0;
  uint64_t ram_used = 0;
  uint64_t ram_free = 0;

  uint64_t psram_total = 0;
  uint64_t psram_used = 0;
  uint64_t psram_free = 0;

  uint64_t fs_total = 0;
  uint64_t fs_used = 0;
  uint64_t fs_free = 0;
};

// getMemoryStats() — returns a snapshot of memory and filesystem usage.
// ESP32: uses esp_heap_caps and LittleFS. PC/rPi: uses statvfs() for filesystem.

#ifdef ARDUINO
  #include <esp_heap_caps.h>
  #if __has_include(<esp_psram.h>)
    #include <esp_psram.h>
    #define MM_SPIRAM_INIT_FN esp_psram_is_initialized
  #elif __has_include(<esp32/spiram.h>)
    #include <esp32/spiram.h>
    #define MM_SPIRAM_INIT_FN esp_spiram_is_initialized
  #elif __has_include(<esp_spiram.h>)
    #include <esp_spiram.h>
    #define MM_SPIRAM_INIT_FN esp_spiram_is_initialized
  #endif
  #include <LittleFS.h>

inline MemoryStats getMemoryStats() {
  MemoryStats stats;
  stats.ram_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  stats.ram_total = heap_caps_get_total_size(MALLOC_CAP_INTERNAL);
  stats.ram_used = stats.ram_total - stats.ram_free;
  #ifdef MM_SPIRAM_INIT_FN
  if (MM_SPIRAM_INIT_FN()) {
    stats.psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    stats.psram_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    stats.psram_used = stats.psram_total - stats.psram_free;
  }
  #endif
  size_t total = LittleFS.totalBytes();
  size_t used = LittleFS.usedBytes();
  if (total > 0) {
    stats.fs_total = total;
    stats.fs_used = used;
    stats.fs_free = total - used;
  }
  return stats;
}
#elif defined(_WIN32)
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>

inline MemoryStats getMemoryStats() {
  MemoryStats stats;
  ULARGE_INTEGER freeToCaller, total, totalFree;
  if (GetDiskFreeSpaceExA(".", &freeToCaller, &total, &totalFree)) {
    stats.fs_total = total.QuadPart;
    stats.fs_free = freeToCaller.QuadPart;
    stats.fs_used = stats.fs_total > stats.fs_free ? stats.fs_total - stats.fs_free : 0;
  }
  return stats;
}
#else
  #include <sys/statvfs.h>

  #include <cstdlib>

inline MemoryStats getMemoryStats() {
  MemoryStats stats;
  struct statvfs buf;
  if (statvfs(".", &buf) == 0) {
    stats.fs_total = (uint64_t)buf.f_blocks * buf.f_frsize;
    stats.fs_free = (uint64_t)buf.f_bavail * buf.f_frsize;
    stats.fs_used = stats.fs_total - stats.fs_free;
  }
  return stats;
}
#endif
