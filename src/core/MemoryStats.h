#pragma once

#include <cstdint>

// Memory and filesystem statistics snapshot.
// Values in bytes. Zero means unavailable on this platform.
struct MemoryStats {
    // RAM: heap memory (malloc/new)
    uint64_t ram_total = 0;  // total heap capacity (ESP32 from config, PC from allocator)
    uint64_t ram_used  = 0;  // bytes allocated
    uint64_t ram_free  = 0;  // available before OOM

    // PSRAM: external SPI RAM on ESP32, zero on other platforms
    uint64_t psram_total = 0;
    uint64_t psram_used  = 0;
    uint64_t psram_free  = 0;

    // Filesystem: total and available capacity
    uint64_t fs_total = 0;
    uint64_t fs_used  = 0;
    uint64_t fs_free  = 0;
};

// getMemoryStats() — returns a snapshot of memory and filesystem usage.
// ESP32: uses esp_get_free_heap_size(), esp_get_free_external_heap_size(), and LITTLEFS stats.
// PC / rPi: uses malloc_stats() on PC, statvfs() for filesystem.
// Platform-specific implementation lives in Timing.h convention.

#ifdef ARDUINO
  #include <esp_heap_caps.h>
  // PSRAM header changed across ESP-IDF versions: prefer esp_psram.h (5.x),
  // fall back to esp32/spiram.h (4.4 LTS) or esp_spiram.h (older 4.x).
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

      // RAM stats (internal heap)
      stats.ram_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
      stats.ram_total = heap_caps_get_total_size(MALLOC_CAP_INTERNAL);
      stats.ram_used = stats.ram_total - stats.ram_free;

      // PSRAM stats (external RAM on S3/P4)
      #ifdef MM_SPIRAM_INIT_FN
      if (MM_SPIRAM_INIT_FN()) {
          stats.psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
          stats.psram_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
          stats.psram_used = stats.psram_total - stats.psram_free;
      }
      #endif

      // Filesystem stats (LittleFS) — Arduino-ESP32 API
      size_t total = LittleFS.totalBytes();
      size_t used = LittleFS.usedBytes();
      if (total > 0) {
          stats.fs_total = total;
          stats.fs_used = used;
          stats.fs_free = total - used;
      }

      return stats;
  }
#else
  #include <cstdlib>
  #include <sys/statvfs.h>

  inline MemoryStats getMemoryStats() {
      MemoryStats stats;

      // RAM: approximate via malloc_stats or available memory.
      // On most systems, we can't easily get "total" and "used" separately.
      // Use mallinfo if available, otherwise report zeros to indicate "not available".
      // For now, leave RAM stats at zero on PC/rPi (future: parse /proc/meminfo on Linux).
      stats.ram_total = 0;  // Not easily available
      stats.ram_used = 0;
      stats.ram_free = 0;

      // No PSRAM on PC/rPi

      // Filesystem stats
      struct statvfs buf;
      if (statvfs(".", &buf) == 0) {
          stats.fs_total = (uint64_t)buf.f_blocks * buf.f_frsize;
          stats.fs_free = (uint64_t)buf.f_bavail * buf.f_frsize;
          stats.fs_used = stats.fs_total - stats.fs_free;
      }

      return stats;
  }
#endif
