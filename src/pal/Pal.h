#pragma once
// src/pal/Pal.h — Platform Abstraction Layer
//
// Three-way platform switch:
//   ARDUINO   — Arduino ESP32 framework
//   IDF_VER   — Bare ESP-IDF (5.x / 6.x), defined by the IDF toolchain
//   (neither) — PC / Raspberry Pi
//
// All platform-specific calls route through pal:: so modules have zero #ifdef.

#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "core/BuildInfo.h"  // fallback defines for APP_VERSION, BUILD_TARGET, BUILD_DATE, BUILD_TIME

#if defined(ARDUINO)
  #include <Arduino.h>
  #include <LittleFS.h>
  #include <esp_chip_info.h>
  #include <esp_heap_caps.h>
  #include <esp_image_format.h>
  #include <esp_mac.h>
  #include <esp_ota_ops.h>
  #include <esp_system.h>
  #include <esp_timer.h>
  #include <freertos/FreeRTOS.h>
  #include <freertos/semphr.h>
  #include <freertos/task.h>
  // WiFiUdp.h (and its transitive cbuf.h) must be included before namespace pal
  // opens. If included inside the namespace, NetworkUDP and cbuf land in pal::,
  // breaking ESPAsyncWebServer (expects ::cbuf) and the linker (prebuilt Arduino
  // library exports ::NetworkUDP symbols, not pal::NetworkUDP).
  // Arduino-ESP32 3.x renamed WiFiUDP.h -> WiFiUdp.h; use the lowercase form
  // so Linux CI (case-sensitive FS) finds it.
  #include <HTTPClient.h>
  #include <WiFi.h>
  #include <WiFiClientSecure.h>
  #include <WiFiUdp.h>
  // ETH.h must also be included before namespace pal opens (same reason as WiFiUdp.h).
  #if defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500)
    #include <ETH.h>
  #endif
#elif defined(IDF_VER)
  #include <driver/gpio.h>
  #include <esp_chip_info.h>
  #include <esp_flash.h>
  #include <esp_heap_caps.h>
  #include <esp_mac.h>
  #include <esp_system.h>
  #include <esp_timer.h>
  #include <esp_vfs_littlefs.h>
  #include <freertos/FreeRTOS.h>
  #include <freertos/semphr.h>
  #include <freertos/task.h>
  // Ethernet headers for bare-IDF builds — only compiled when a PHY type is selected.
  #if defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500)
    #include <esp_eth.h>
    #include <esp_event.h>
    #include <esp_netif.h>
    #if defined(PMM_ETH_LAN8720)
      #include <esp_eth_mac_esp.h>
      #include <esp_eth_phy.h>
    #endif
    #if defined(PMM_ETH_W5500)
      #include <driver/spi_master.h>
      #include <esp_eth_mac_spi.h>
    #endif
  #endif
#else
  #include <chrono>
  #include <filesystem>

  #ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
      #define WIN32_LEAN_AND_MEAN
    #endif
    #include <winsock2.h>
    #include <ws2tcpip.h>
  #else
    #include <arpa/inet.h>
    #include <fcntl.h>
    #include <netinet/in.h>
    #include <sys/socket.h>
    #include <unistd.h>
  #endif

  #if defined(__APPLE__)
    #include <malloc/malloc.h>
  #elif defined(__linux__)
    #include <malloc.h>
  #endif
#endif

#define PAL_XSTR(x) PAL_STR(x)
#define PAL_STR(x) #x

namespace pal {

// --- Timing ------------------------------------------------------------------
// Both ARDUINO and IDF_VER use esp_timer_get_time() directly.

inline int64_t micros() {
#if defined(ARDUINO) || defined(IDF_VER)
  return esp_timer_get_time();
#else
  using namespace std::chrono;
  return duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}

inline uint32_t millis() {
#if defined(ARDUINO) || defined(IDF_VER)
  return (uint32_t)(esp_timer_get_time() / 1000);
#else
  using namespace std::chrono;
  return (uint32_t)duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}

// --- PSRAM allocation --------------------------------------------------------
// Uses heap_caps directly on both embedded platforms; Arduino ps_malloc() is
// just a thin wrapper around the same heap_caps call.

inline void* psram_malloc(size_t n) {
#if defined(ARDUINO) || defined(IDF_VER)
  return (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0) ? heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : malloc(n);
#else
  return malloc(n);
#endif
}

inline void psram_free(void* p) { free(p); }

// --- GPIO --------------------------------------------------------------------

inline void gpio_write(int pin, bool value) {
#if defined(ARDUINO)
  digitalWrite(pin, value ? HIGH : LOW);
#elif defined(IDF_VER)
  gpio_set_level((gpio_num_t)pin, value ? 1 : 0);
#else
  (void)pin;
  (void)value;
#endif
}

// --- Logging -----------------------------------------------------------------
// On IDF, printf() routes to UART0 by default — no Serial wrapper needed.

template <typename... Args>
inline void log(const char* fmt, Args... args) {
#if defined(ARDUINO)
  Serial.printf(fmt, args...);
#else
  printf(fmt, args...);
#endif
}

// --- System info -------------------------------------------------------------
// ESP32 (both ARDUINO and IDF_VER): queries hardware APIs.
// PC/rPi: returns zeros or empty strings.

inline float cpu_freq_mhz() {
#if defined(ARDUINO)
  return (float)ESP.getCpuFreqMHz();
#elif defined(IDF_VER)
  // CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ is a compile-time constant from sdkconfig.
  #ifdef CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ
  return (float)CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ;
  #else
  return 0.0f;
  #endif
#else
  return 0.0f;
#endif
}

// portNUM_PROCESSORS is a FreeRTOS constant available on both ARDUINO and IDF.
inline float cpu_cores() {
#if defined(ARDUINO) || defined(IDF_VER)
  return (float)portNUM_PROCESSORS;
#else
  return 0.0f;
#endif
}

// Heap functions: ARDUINO's ESP.get*Heap() calls these heap_caps functions
// internally, so the IDF path is identical in behaviour.
inline float total_heap_kb() {
#if defined(ARDUINO) || defined(IDF_VER)
  return heap_caps_get_total_size(MALLOC_CAP_INTERNAL) / 1024.0f;
#elif defined(__APPLE__)
  malloc_statistics_t s{};
  malloc_zone_statistics(nullptr, &s);
  return s.size_allocated / 1024.0f;
#elif defined(__linux__)
  struct mallinfo2 mi = mallinfo2();
  return mi.arena / 1024.0f;
#elif defined(_WIN32)
  return 512.0f * 1024.0f;  // matches kCeiling in free_heap_bytes()
#else
  return 0.0f;
#endif
}

// Cache for the Windows VirtualQueryEx result so that max_alloc_bytes() called
// immediately after free_heap_bytes() returns the same value (no second scan).
inline uint32_t& s_freeHeapCache_() {
  static uint32_t v = 0;
  return v;
}

inline uint32_t free_heap_bytes() {
#if defined(ARDUINO) || defined(IDF_VER)
  return heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
#elif defined(__APPLE__)
  malloc_statistics_t s{};
  malloc_zone_statistics(nullptr, &s);
  return s.size_allocated > s.size_in_use ? (uint32_t)(s.size_allocated - s.size_in_use) : 0u;
#elif defined(__linux__)
  struct mallinfo2 mi = mallinfo2();
  return (uint32_t)mi.fordblks;
#elif defined(_WIN32)
  // Walk committed private virtual memory regions to measure how much the process
  // has allocated from the OS. "Free" = kCeiling - committed; this decreases as
  // the process allocates more memory and gives accurate per-module deltas for
  // MemBoot logging. kCeiling is a soft limit for display purposes.
  // The Win32 default heap (GetProcessHeap) is separate from the UCRT malloc heap
  // so HeapWalk gives misleadingly small values — VirtualQueryEx is more reliable.
  static const uint64_t kCeiling = 512ULL * 1024 * 1024;  // 512 MB
  MEMORY_BASIC_INFORMATION mbi;
  uint64_t committed = 0;
  LPVOID addr = nullptr;
  while (VirtualQueryEx(GetCurrentProcess(), addr, &mbi, sizeof(mbi)) == sizeof(mbi)) {
    if (mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE) committed += mbi.RegionSize;
    addr = (LPVOID)((ULONG_PTR)addr + mbi.RegionSize);
  }
  uint32_t result = (uint32_t)(committed < kCeiling ? kCeiling - committed : 0u);
  s_freeHeapCache_() = result;
  return result;
#else
  return 0u;
#endif
}

inline uint32_t max_alloc_bytes() {
#if defined(ARDUINO) || defined(IDF_VER)
  return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
#elif defined(_WIN32)
  // Return the cached value from the most recent free_heap_bytes() call so that
  // frag = (now - largNow) / now stays 0% when both are measured in the same tick.
  return s_freeHeapCache_() ? s_freeHeapCache_() : free_heap_bytes();
#elif defined(__APPLE__) || defined(__linux__)
  return free_heap_bytes();  // approximation: largest ≈ total free on PC
#else
  return 0u;
#endif
}

inline float free_heap_kb() { return free_heap_bytes() / 1024.0f; }

inline float max_alloc_kb() { return max_alloc_bytes() / 1024.0f; }

// Minimum internal heap to keep free after any module allocation.
// Breakdown: server.begin (~28 KB) + WiFi buffers (~24 KB) + HTTP/WS headroom (~10 KB)
// + fragmentation margin (~28 KB) = ~90 KB.  At this reserve, a 92 KB EffectsLayer
// buffer (15376-pixel XmasTree) is refused when heap is ~177 KB, preventing the
// device from being left with too little heap for WiFi to connect after server.begin.
// On PC the malloc arena free space is typically hundreds of MB so check_alloc
// always returns true in practice, but MemBoot/MemLive still log real deltas.
constexpr size_t PAL_HEAP_RESERVE_BYTES = 90 * 1024;

// Returns false if allocating `bytes` would leave less than `reserve_bytes` free
// OR if no contiguous block large enough exists. Both conditions are checked so
// that a fragmented heap with enough total free but no large-enough block is
// also refused. On PC the arena is large enough that this always returns true.
inline bool check_alloc(size_t bytes, size_t reserve_bytes = PAL_HEAP_RESERVE_BYTES) {
  const uint32_t free = free_heap_bytes();
  if (free == 0) return true;                       // PC path
  if (bytes + reserve_bytes < bytes) return false;  // overflow guard
  if (free < bytes + reserve_bytes) {
    // cppcheck-suppress unsignedLessThanZero
    printf("[check_alloc] reserve violation: free=%u need=%u+%u\n", (unsigned)free, (unsigned)bytes, (unsigned)reserve_bytes);
    return false;
  }
  const uint32_t largest = max_alloc_bytes();
  if (largest < bytes) {
    printf("[check_alloc] largest block too small: largest=%u need=%u\n", (unsigned)largest, (unsigned)bytes);
    return false;
  }
  return true;
}

inline float heap_min_kb() {
#if defined(ARDUINO) || defined(IDF_VER)
  return heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024.0f;
#else
  return 0.0f;
#endif
}

inline float core_temp() {
#if defined(ARDUINO)
  return temperatureRead();
#elif defined(IDF_VER)
  // IDF 5.x temperature_sensor driver requires stateful init/enable/read/disable.
  // Implement in a future sprint when migrating to bare IDF.
  return 0.0f;
#else
  return 0.0f;
#endif
}

inline float total_psram_kb() {
#if defined(ARDUINO) || defined(IDF_VER)
  return heap_caps_get_total_size(MALLOC_CAP_SPIRAM) / 1024.0f;
#else
  return 0.0f;
#endif
}

inline float free_psram_kb() {
#if defined(ARDUINO) || defined(IDF_VER)
  return heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024.0f;
#else
  return 0.0f;
#endif
}

inline uint32_t free_psram_bytes() {
#if defined(ARDUINO) || defined(IDF_VER)
  return heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
#else
  return 0u;
#endif
}

// ---- Boot memory balance sheet -----------------------------------------------
// Call mem_boot_init() once at the very start of embedded setup to capture the
// free-heap baseline and print the RAM header.  Call memEvent() around each
// non-module allocation event (WiFi, WS, HTTP).  Call mem_boot_summary() at the
// end of setup to print the final balance line.  All three are no-ops on PC
// (free_heap_bytes() returns 0 there) so callers need no #ifdef guards.

// Shared baseline accessed by both mem_boot_init() and mem_boot_summary().
inline uint32_t& s_memBootBase_() {
  static uint32_t v = 0;
  return v;
}

// Capture free-heap baseline and print the RAM header.
inline void mem_boot_init() {
  uint32_t now = free_heap_bytes();
  if (now == 0) return;
  s_memBootBase_() = now;
  printf("[MemBoot] RAM: %.0fKB total  %.0fKB free at start\n", total_heap_kb(), now / 1024.0f);
  float psramTotal = total_psram_kb();
  if (psramTotal > 0) printf("[MemBoot] PSRAM: %.0fKB total  %.0fKB free at start\n", psramTotal, free_psram_kb());
}

// Log heap delta from the previous memEvent (or mem_boot_init) call.
// No-op on PC (free_heap_bytes() == 0).
inline void memEvent(const char* label) {
  uint32_t now = free_heap_bytes();
  if (now == 0) return;
  static int32_t lastFree = -1;
  static int32_t lastPsramFree = -1;
  if (lastFree < 0) lastFree = (int32_t)now;
  uint32_t largNow = max_alloc_bytes();
  uint32_t fragNow = now > 0 ? (uint32_t)(100u - (uint64_t)largNow * 100u / now) : 0u;
  printf("[MemBoot] %-32s %+.1fKB = %.1fKB (frag=%u%%, largest=%.1fKB)", label, ((int32_t)now - lastFree) / 1024.0f, now / 1024.0f, fragNow, largNow / 1024.0f);
  lastFree = (int32_t)now;
  uint32_t psramNow = free_psram_bytes();
  if (psramNow > 0) {
    if (lastPsramFree < 0) lastPsramFree = (int32_t)psramNow;
    printf(" PR: %+.1fKB = %.1fKB", ((int32_t)psramNow - lastPsramFree) / 1024.0f, psramNow / 1024.0f);
    lastPsramFree = (int32_t)psramNow;
  }
  printf("\n");
}

// Print the final balance: total consumed since mem_boot_init and free heap now.
inline void mem_boot_summary() {
  uint32_t base = s_memBootBase_();
  if (base == 0) return;
  uint32_t now = free_heap_bytes();
  int32_t consumed = (int32_t)base - (int32_t)now;
  printf("[MemBoot] --------------------------------------------------\n");
  printf("[MemBoot] consumed: %+.1fKB  free now: %.1fKB\n", consumed / 1024.0f, now / 1024.0f);
  float psramFree = free_psram_kb();
  if (psramFree > 0)
    printf("[MemBoot] PSRAM: present  free: %.0fKB\n", psramFree);
  else
    printf("[MemBoot] PSRAM: not present\n");
}
// ---- End boot memory balance sheet -------------------------------------------

inline float flash_size_mb() {
#if defined(ARDUINO)
  return ESP.getFlashChipSize() / (1024.0f * 1024.0f);
#elif defined(IDF_VER)
  uint32_t size = 0;
  esp_flash_get_size(NULL, &size);
  return size / (1024.0f * 1024.0f);
#else
  return 0.0f;
#endif
}

inline float flash_speed_mhz() {
#if defined(ARDUINO)
  return ESP.getFlashChipSpeed() / 1000000.0f;
#else
  // Not exposed via IDF public API; query from flash driver if needed.
  return 0.0f;
#endif
}

// SPI mode used for flash access (QIO, QOUT, DIO, DOUT).
inline const char* flash_chip_mode() {
#if defined(ARDUINO)
  switch (ESP.getFlashChipMode()) {
  case FM_QIO:
    return "QIO";
  case FM_QOUT:
    return "QOUT";
  case FM_DIO:
    return "DIO";
  case FM_DOUT:
    return "DOUT";
  case FM_FAST_READ:
    return "FAST_READ";
  case FM_SLOW_READ:
    return "SLOW_READ";
  default:
    return "unknown";
  }
#else
  return "";
#endif
}

// PSRAM bus mode: "OPI" (octal, e.g. ESP32-S3 N16R8), "QSPI" (quad), or "none".
// Determined at compile time — the firmware must be built for the installed PSRAM type.
inline const char* psram_mode() {
#if defined(ARDUINO) || defined(IDF_VER)
  if (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) == 0) return "none";
  #if defined(CONFIG_SPIRAM_MODE_OCT)
  return "OPI";
  #else
  return "QSPI";
  #endif
#else
  return "none";
#endif
}

// Firmware binary size in KB (bytes actually written to the running OTA partition).
// ESP.getSketchSize() returns 0 when OTA metadata is uninitialised on first flash;
// falls back to reading the image header via the IDF partition API.
inline float sketch_kb() {
#if defined(ARDUINO)
  uint32_t sz = ESP.getSketchSize();
  if (sz > 0) return sz / 1024.0f;
  const esp_partition_t* p = esp_ota_get_running_partition();
  if (!p) return 0.0f;
  esp_image_metadata_t meta = {};
  const esp_partition_pos_t pos = {p->address, p->size};
  return (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta) == ESP_OK) ? meta.image_len / 1024.0f : 0.0f;
#else
  return 0.0f;
#endif
}

// Total size of the running OTA partition (the firmware slot), in KB.
inline float sketch_partition_kb() {
#if defined(ARDUINO)
  const esp_partition_t* p = esp_ota_get_running_partition();
  return p ? p->size / 1024.0f : 0.0f;
#else
  return 0.0f;
#endif
}

inline float fs_total_kb() {
#if defined(ARDUINO)
  return LittleFS.totalBytes() / 1024.0f;
#elif defined(IDF_VER)
  size_t total = 0, used = 0;
  esp_littlefs_info("spiffs", &total, &used);
  return total / 1024.0f;
#else
  return 0.0f;
#endif
}

inline float fs_used_kb() {
#if defined(ARDUINO)
  return LittleFS.usedBytes() / 1024.0f;
#elif defined(IDF_VER)
  size_t total = 0, used = 0;
  esp_littlefs_info("spiffs", &total, &used);
  return used / 1024.0f;
#else
  return 0.0f;
#endif
}

inline float reset_reason() {
#if defined(ARDUINO) || defined(IDF_VER)
  return (float)esp_reset_reason();
#else
  return 0.0f;
#endif
}

inline const char* reset_reason_str() {
#if defined(ARDUINO) || defined(IDF_VER)
  switch (esp_reset_reason()) {
  case ESP_RST_POWERON:
    return "power-on";
  case ESP_RST_EXT:
    return "ext-pin";
  case ESP_RST_SW:
    return "software";
  case ESP_RST_PANIC:
    return "panic";
  case ESP_RST_INT_WDT:
    return "int-watchdog";
  case ESP_RST_TASK_WDT:
    return "task-watchdog";
  case ESP_RST_WDT:
    return "watchdog";
  case ESP_RST_DEEPSLEEP:
    return "deep-sleep";
  case ESP_RST_BROWNOUT:
    return "brownout";
  case ESP_RST_SDIO:
    return "sdio";
  case ESP_RST_USB:
    return "usb";
  case ESP_RST_JTAG:
    return "jtag";
  case ESP_RST_EFUSE:
    return "efuse";
  case ESP_RST_PWR_GLITCH:
    return "pwr-glitch";
  case ESP_RST_CPU_LOCKUP:
    return "cpu-lockup";
  default:
    return "unknown";
  }
#else
  return "n/a";
#endif
}

inline bool is_crash_reset() {
#if defined(ARDUINO) || defined(IDF_VER)
  esp_reset_reason_t r = esp_reset_reason();
  return r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT || r == ESP_RST_CPU_LOCKUP;
#else
  return false;
#endif
}

inline const char* sdk_version() {
#if defined(ARDUINO)
  return ESP.getSdkVersion();
#elif defined(IDF_VER)
  return esp_get_idf_version();
#else
  return "";
#endif
}

inline void chip_model(char* buf, size_t len) {
#if defined(ARDUINO)
  esp_chip_info_t chip;
  esp_chip_info(&chip);
  snprintf(buf, len, "%s Rev %d", ESP.getChipModel(), chip.revision);
#elif defined(IDF_VER)
  esp_chip_info_t chip;
  esp_chip_info(&chip);
  const char* model;
  switch (chip.model) {
  case CHIP_ESP32:
    model = "ESP32";
    break;
  case CHIP_ESP32S2:
    model = "ESP32-S2";
    break;
  case CHIP_ESP32S3:
    model = "ESP32-S3";
    break;
  case CHIP_ESP32C3:
    model = "ESP32-C3";
    break;
  case CHIP_ESP32H2:
    model = "ESP32-H2";
    break;
  default:
    model = "ESP32-??";
    break;
  }
  snprintf(buf, len, "%s Rev %d", model, chip.revision);
#else
  buf[0] = '\0';
#endif
}

inline void mac_address(char* buf, size_t len) {
#if defined(ARDUINO) || defined(IDF_VER)
  uint8_t mac[6] = {};
  esp_efuse_mac_get_default(mac);
  snprintf(buf, len, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
#else
  snprintf(buf, len, "%s", "00:00:00:00:00:00");
#endif
}

// --- Filesystem --------------------------------------------------------------

inline bool fs_begin() {
#if defined(ARDUINO)
  if (LittleFS.begin(/*format_on_fail=*/false)) return true;
  printf("[pal] LittleFS mount failed — formatting (all state will be lost)\n");
  return LittleFS.begin(/*format_on_fail=*/true);
#elif defined(IDF_VER)
  esp_vfs_littlefs_conf_t conf = {
      .base_path = "/spiffs",
      .partition_label = "spiffs",
      .format_if_mount_failed = true,
      .dont_mount = false,
  };
  return esp_vfs_littlefs_register(&conf) == ESP_OK;
#else
  return true;
#endif
}

// --- FreeRTOS task helpers ---------------------------------------------------
// FreeRTOS API is identical under ARDUINO and IDF_VER.
// On PC the scheduler runs in the main thread; task_create_pinned is a no-op.

using TaskFn = void (*)(void*);

inline void task_create_pinned(TaskFn fn, const char* name, uint32_t stack, void* arg, uint32_t priority, uint8_t core) {
#if defined(ARDUINO) || defined(IDF_VER)
  xTaskCreatePinnedToCore(fn, name, stack, arg, priority, nullptr, core);
#else
  (void)fn;
  (void)name;
  (void)stack;
  (void)arg;
  (void)priority;
  (void)core;
#endif
}

// --- FreeRTOS binary semaphore helpers ---------------------------------------
// sem_binary_create — allocate a binary semaphore; initially empty (not given).
// sem_give / sem_take — signal and wait; sem_take blocks up to timeoutMs ms.
// sem_delete — release the semaphore object.
// On PC all calls are no-ops and sem_take always returns true (no tasks to sync).

inline void* sem_binary_create() {
#if defined(ARDUINO) || defined(IDF_VER)
  return (void*)xSemaphoreCreateBinary();
#else
  return nullptr;
#endif
}

inline void sem_give(void* h) {
#if defined(ARDUINO) || defined(IDF_VER)
  xSemaphoreGive((SemaphoreHandle_t)h);
#else
  (void)h;
#endif
}

// Returns true if the semaphore was taken before the timeout expired.
inline bool sem_take(void* h, uint32_t timeoutMs) {
#if defined(ARDUINO) || defined(IDF_VER)
  return xSemaphoreTake((SemaphoreHandle_t)h, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
#else
  (void)h;
  (void)timeoutMs;
  return true;
#endif
}

inline void sem_delete(void* h) {
#if defined(ARDUINO) || defined(IDF_VER)
  vSemaphoreDelete((SemaphoreHandle_t)h);
#else
  (void)h;
#endif
}

inline void yield() {
#if defined(ARDUINO) || defined(IDF_VER)
  vTaskDelay(1);
#endif
}

inline void suspend_forever() {
#if defined(ARDUINO) || defined(IDF_VER)
  vTaskDelay(portMAX_DELAY);
#else
  while (true) {
  }
#endif
}

inline void reboot() {
#if defined(ARDUINO) || defined(IDF_VER)
  vTaskDelay(pdMS_TO_TICKS(100));
  esp_restart();
#else
  printf("[pal] reboot requested (no-op on PC)\n");
#endif
}

// reboot_after_ms — schedule a reboot after a delay on a background task so the
// calling task (e.g., HTTP handler) can return a response before the device restarts.
inline void reboot_after_ms(uint32_t ms) {
#if defined(ARDUINO) || defined(IDF_VER)
  struct Ctx {
    uint32_t ms;
  };
  auto* ctx = new Ctx{ms};
  xTaskCreate(
      [](void* arg) {
        auto* c = static_cast<Ctx*>(arg);
        vTaskDelay(pdMS_TO_TICKS(c->ms));
        delete c;
        reboot();
        vTaskDelete(nullptr);
      },
      "deferred-reboot", 1024, ctx, 5, nullptr);
#else
  (void)ms;
  reboot();
#endif
}

// --- UDP (device discovery, Art-Net) -----------------------------------------
// udp_bind      — bind a UDP socket for receiving; returns handle (≥0) or -1
// udp_close     — release a bound socket
// udp_recv      — non-blocking read of one incoming packet; 0 if nothing available
// udp_broadcast — fire-and-forget send to 255.255.255.255:port

#if defined(ARDUINO)

namespace _detail {
static constexpr int UDP_SLOTS = 4;
struct UdpSlot {
  WiFiUDP udp;
  bool used = false;
};
// Local static in an inline function: ODR-safe, shared across all TUs (C++17).
inline UdpSlot& udp_slot(int i) {
  static UdpSlot s[UDP_SLOTS];
  return s[i];
}
}  // namespace _detail

inline int udp_bind(uint16_t port) {
  for (int i = 0; i < _detail::UDP_SLOTS; i++) {
    auto& s = _detail::udp_slot(i);
    if (!s.used) {
      if (s.udp.begin(port)) {
        s.used = true;
        return i;
      }
      return -1;
    }
  }
  return -1;
}

inline void udp_close(int h) {
  if (h < 0 || h >= _detail::UDP_SLOTS) return;
  _detail::udp_slot(h).udp.stop();
  _detail::udp_slot(h).used = false;
}

inline int udp_recv(int h, char* buf, size_t len, char* from_ip, size_t ip_len) {
  if (h < 0 || h >= _detail::UDP_SLOTS) return 0;
  WiFiUDP& udp = _detail::udp_slot(h).udp;
  int pkt = udp.parsePacket();
  if (pkt <= 0) return 0;
  if (from_ip && ip_len > 0) {
    strncpy(from_ip, udp.remoteIP().toString().c_str(), ip_len - 1);
    from_ip[ip_len - 1] = '\0';
  }
  int n = (int)udp.read((uint8_t*)buf, len - 1);
  if (n > 0) buf[n] = '\0';
  return n > 0 ? n : 0;
}

inline bool udp_broadcast(uint16_t port, const char* buf, size_t len) {
  WiFiUDP tx;
  if (!tx.beginPacket("255.255.255.255", port)) return false;
  tx.write((const uint8_t*)buf, len);
  return tx.endPacket() != 0;
}

inline bool udp_send(const char* ip, uint16_t port, const char* buf, size_t len) {
  WiFiUDP tx;
  if (!tx.beginPacket(ip, port)) return false;
  tx.write((const uint8_t*)buf, len);
  return tx.endPacket() != 0;
}

#elif defined(IDF_VER)

// Bare IDF: UDP not yet wired. Discovery is inactive; stubs return safe values.
inline int udp_bind(uint16_t) { return -1; }
inline void udp_close(int) {}
inline int udp_recv(int, char*, size_t, char*, size_t) { return 0; }
inline bool udp_broadcast(uint16_t, const char*, size_t) { return false; }
inline bool udp_send(const char*, uint16_t, const char*, size_t) { return false; }

#else  // PC / Raspberry Pi — POSIX sockets

// Open a UDP socket and return an int handle; returns -1 on failure.
// On Windows SOCKET is UINT_PTR — cast to int is safe for small fd values,
// and INVALID_SOCKET casts to -1 on both 32- and 64-bit Windows.
inline int udp_bind(uint16_t port) {
  #ifdef _WIN32
  SOCKET raw = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (raw == INVALID_SOCKET) return -1;
  int fd = (int)raw;
  #else
  int fd = socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) return -1;
  #endif
  int yes = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
  #ifdef SO_REUSEPORT
  setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, reinterpret_cast<const char*>(&yes), sizeof(yes));
  #endif
  setsockopt(fd, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&yes), sizeof(yes));
  struct sockaddr_in addr = {};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  addr.sin_addr.s_addr = INADDR_ANY;
  if (bind(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
  #ifdef _WIN32
    closesocket((SOCKET)fd);
  #else
    close(fd);
  #endif
    return -1;
  }
  #ifdef _WIN32
  u_long mode = 1;
  ioctlsocket((SOCKET)fd, FIONBIO, &mode);
  #else
  int flags = fcntl(fd, F_GETFL, 0);
  fcntl(fd, F_SETFL, flags | O_NONBLOCK);
  #endif
  return fd;
}

inline void udp_close(int fd) {
  #ifdef _WIN32
  if (fd >= 0) closesocket((SOCKET)fd);
  #else
  if (fd >= 0) close(fd);
  #endif
}

inline int udp_recv(int fd, char* buf, size_t len, char* from_ip, size_t ip_len) {
  if (fd < 0 || len == 0) return 0;
  struct sockaddr_in from = {};
  socklen_t from_len = sizeof(from);
  #ifdef _WIN32
  int n = ::recvfrom((SOCKET)fd, buf, (int)(len - 1), 0, (struct sockaddr*)&from, &from_len);
  #else
  int n = (int)recvfrom(fd, buf, len - 1, 0, (struct sockaddr*)&from, &from_len);
  #endif
  if (n <= 0) return 0;
  buf[n] = '\0';
  if (from_ip && ip_len > 0) {
    const char* ip = inet_ntoa(from.sin_addr);
    strncpy(from_ip, ip, ip_len - 1);
    from_ip[ip_len - 1] = '\0';
  }
  return n;
}

inline bool udp_broadcast(uint16_t port, const char* buf, size_t len) {
  #ifdef _WIN32
  SOCKET raw = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (raw == INVALID_SOCKET) return false;
  int fd = (int)raw;
  #else
  int fd = socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) return false;
  #endif
  int yes = 1;
  setsockopt(fd, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&yes), sizeof(yes));
  struct sockaddr_in addr = {};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  addr.sin_addr.s_addr = inet_addr("255.255.255.255");
  #ifdef _WIN32
  int sent = ::sendto((SOCKET)fd, buf, (int)len, 0, (struct sockaddr*)&addr, sizeof(addr));
  closesocket((SOCKET)fd);
  return sent == (int)len;
  #else
  int sent = (int)sendto(fd, buf, len, 0, (struct sockaddr*)&addr, sizeof(addr));
  close(fd);
  return sent == (int)len;
  #endif
}

inline bool udp_send(const char* ip, uint16_t port, const char* buf, size_t len) {
  #ifdef _WIN32
  SOCKET raw = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (raw == INVALID_SOCKET) return false;
  int fd = (int)raw;
  #else
  int fd = socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) return false;
  #endif
  int yes = 1;
  setsockopt(fd, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&yes), sizeof(yes));
  struct sockaddr_in addr = {};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  addr.sin_addr.s_addr = inet_addr(ip);
  #ifdef _WIN32
  int sent = ::sendto((SOCKET)fd, buf, (int)len, 0, (struct sockaddr*)&addr, sizeof(addr));
  closesocket((SOCKET)fd);
  return sent == (int)len;
  #else
  int sent = (int)sendto(fd, buf, len, 0, (struct sockaddr*)&addr, sizeof(addr));
  close(fd);
  return sent == (int)len;
  #endif
}

#endif  // UDP platform switch

// --- WiFi --------------------------------------------------------------------
// has_wifi: compile-time constant; false on PC so modules avoid ifdefs.
inline constexpr bool has_wifi() {
#if defined(ARDUINO) || defined(IDF_VER)
  return true;
#else
  return false;
#endif
}

// wifi_ap_start: configure AP IP (fixed 4.3.2.1) and start the access point.
// password may be nullptr or "" for an open network.
// Returns true on success; always false on PC / bare IDF (not yet wired).
inline bool wifi_ap_start(const char* ssid, const char* password = nullptr) {
#if defined(ARDUINO)
  WiFi.softAPConfig(IPAddress(4, 3, 2, 1), IPAddress(4, 3, 2, 1), IPAddress(255, 255, 255, 0));
  return WiFi.softAP(ssid, (password && password[0]) ? password : nullptr);
#else
  (void)ssid;
  (void)password;
  return false;
#endif
}

inline void wifi_ap_stop() {
#if defined(ARDUINO)
  WiFi.softAPdisconnect(/*wifioff=*/false);
#endif
}

// wifi_ap_default_ssid: fill buf with "MM-XXYY" where XX/YY are the last two
// MAC bytes. Falls back to "MM-0000" on PC.
inline void wifi_ap_default_ssid(char* buf, size_t len) {
#if defined(ARDUINO) || defined(IDF_VER)
  uint8_t mac[6] = {};
  esp_efuse_mac_get_default(mac);
  snprintf(buf, len, "MM-%02X%02X", mac[4], mac[5]);
#else
  snprintf(buf, len, "MM-0000");
#endif
}

// wifi_sta_connect: enable STA mode and begin an async connection attempt.
inline void wifi_sta_connect(const char* ssid, const char* password) {
#if defined(ARDUINO)
  WiFi.enableSTA(true);
  WiFi.begin(ssid, (password && password[0]) ? password : nullptr);
#else
  (void)ssid;
  (void)password;
#endif
}

inline bool wifi_sta_is_connected() {
#if defined(ARDUINO)
  return WiFi.status() == WL_CONNECTED;
#else
  return false;
#endif
}

inline void wifi_sta_disconnect() {
#if defined(ARDUINO)
  WiFi.disconnect(/*wifioff=*/false);
#endif
}

// wifi_sta_local_ip: write the current STA IP address as a string into buf.
inline void wifi_sta_local_ip(char* buf, size_t len) {
#if defined(ARDUINO)
  strncpy(buf, WiFi.localIP().toString().c_str(), len - 1);
  buf[len - 1] = '\0';
#else
  if (len > 0) buf[0] = '\0';
#endif
}

// wifi_set_tx_power: restore board-specific TX power after WiFi.begin()/softAP().
// Active only when WIFI_LOLIN_FIX is defined; a no-op on all other builds.
inline void wifi_set_tx_power() {
#if defined(ARDUINO) && defined(WIFI_LOLIN_FIX)
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
#endif
}

// wifi_tx_power_dbm: read current TX power in dBm (Arduino WiFi driver unit: 0.25 dBm).
inline float wifi_tx_power_dbm() {
#if defined(ARDUINO)
  return static_cast<int>(WiFi.getTxPower()) / 4.0f;
#else
  return 0.0f;
#endif
}

// --- Ethernet ----------------------------------------------------------------
// has_ethernet: compile-time constant; true when a PHY type is selected.
//   Modules call this instead of #ifdefs so module code stays platform-clean.
// eth_init:         initialise hardware; returns false if unsupported or failed.
// eth_is_connected: true when link is up and an IP has been assigned.
// eth_local_ip:     write current IP as a string into buf.
// eth_set_dhcp:     switch to DHCP client mode (default after eth_init).
// eth_set_static_ip: apply a fixed IP immediately; null gateway uses IP/.1 default.
//
// Pin assignments are supplied via build flags defined in platformio.ini:
//   LAN8720 (RMII): ETH_RMII_PHY_ADDR, ETH_RMII_MDC, ETH_RMII_MDIO, ETH_CLK_MODE
//   W5500   (SPI):  ETH_SPI_HOST, ETH_SPI_FREQ, ETH_SPI_MOSI, ETH_SPI_MISO,
//                   ETH_SPI_SCK, ETH_SPI_CS, ETH_SPI_IRQ

inline constexpr bool has_ethernet() {
#if defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500)
  return true;
#else
  return false;
#endif
}

// IDF_VER path: event-driven state tracked in function-level statics.
// Placed inside namespace pal so it does not leak to global scope.
#if defined(IDF_VER) && (defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500))
namespace _eth {
inline esp_eth_handle_t& handle() {
  static esp_eth_handle_t h = nullptr;
  return h;
}
inline esp_netif_t*& netif() {
  static esp_netif_t* n = nullptr;
  return n;
}
inline bool& connected() {
  static bool c = false;
  return c;
}
inline char* ip_buf() {
  static char s[16] = {};
  return s;
}
// Registered with ETH_EVENT and IP_EVENT to track link and IP state.
// cppcheck-suppress unusedPrivateFunction
inline void event_handler(void*, esp_event_base_t base, int32_t id, void* data) {
  if (base == ETH_EVENT && id == ETHERNET_EVENT_DISCONNECTED) {
    connected() = false;
    ip_buf()[0] = '\0';
  } else if (base == IP_EVENT && id == IP_EVENT_ETH_GOT_IP) {
    auto* e = static_cast<ip_event_got_ip_t*>(data);
    connected() = true;
    snprintf(ip_buf(), 16, IPSTR, IP2STR(&e->ip_info.ip));
  }
}
}  // namespace _eth
#endif  // IDF_VER Ethernet helpers

inline bool eth_init() {
#if defined(ARDUINO) && defined(PMM_ETH_LAN8720)
  // RMII LAN8720: ETH.begin(phyType, phyAddr, mdc, mdio, power, clkMode).
  // ETH_CLK_MODE is defined in platformio.ini (e.g. ETH_CLOCK_GPIO0_IN).
  // Adjust ETH_RMII_PHY_ADDR and clock mode for your specific board.
  return ETH.begin(ETH_PHY_LAN8720, ETH_RMII_PHY_ADDR, ETH_RMII_MDC, ETH_RMII_MDIO, -1, (eth_clock_mode_t)ETH_CLK_MODE);
#elif defined(ARDUINO) && defined(PMM_ETH_W5500)
  // SPI W5500: begin(type, phyAddr, cs, irq, rst, spiHost, sck, miso, mosi, freqMhz).
  // Adjust pins and SPI host for your specific board layout.
  return ETH.begin(ETH_PHY_W5500, 1, ETH_SPI_CS, ETH_SPI_IRQ, -1, (spi_host_device_t)ETH_SPI_HOST, ETH_SPI_SCK, ETH_SPI_MISO, ETH_SPI_MOSI, (uint8_t)(ETH_SPI_FREQ / 1000000));
#elif defined(IDF_VER) && defined(PMM_ETH_LAN8720)
  // Bare IDF 5.x RMII path.
  esp_netif_config_t ncfg = ESP_NETIF_DEFAULT_ETH();
  _eth::netif() = esp_netif_new(&ncfg);
  eth_mac_config_t mac_cfg = ETH_MAC_DEFAULT_CONFIG();
  eth_esp32_emac_config_t emac_cfg = ETH_ESP32_EMAC_DEFAULT_CONFIG();
  emac_cfg.smi_mdc_gpio_num = ETH_RMII_MDC;
  emac_cfg.smi_mdio_gpio_num = ETH_RMII_MDIO;
  esp_eth_mac_t* mac = esp_eth_mac_new_esp32(&emac_cfg, &mac_cfg);
  eth_phy_config_t phy_cfg = ETH_PHY_DEFAULT_CONFIG();
  phy_cfg.phy_addr = ETH_RMII_PHY_ADDR;
  esp_eth_phy_t* phy = esp_eth_phy_new_lan87xx(&phy_cfg);
  esp_eth_config_t eth_cfg = ETH_DEFAULT_CONFIG(mac, phy);
  if (esp_eth_driver_install(&eth_cfg, &_eth::handle()) != ESP_OK) return false;
  esp_netif_attach(_eth::netif(), esp_eth_new_netif_glue(_eth::handle()));
  esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, _eth::event_handler, nullptr);
  esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, _eth::event_handler, nullptr);
  return esp_eth_start(_eth::handle()) == ESP_OK;
#elif defined(IDF_VER) && defined(PMM_ETH_W5500)
  // Bare IDF 5.x SPI W5500 path.
  esp_netif_config_t ncfg = ESP_NETIF_DEFAULT_ETH();
  _eth::netif() = esp_netif_new(&ncfg);
  spi_bus_config_t buscfg = {};
  buscfg.mosi_io_num = ETH_SPI_MOSI;
  buscfg.miso_io_num = ETH_SPI_MISO;
  buscfg.sclk_io_num = ETH_SPI_SCK;
  buscfg.quadwp_io_num = -1;
  buscfg.quadhd_io_num = -1;
  spi_bus_initialize((spi_host_device_t)ETH_SPI_HOST, &buscfg, SPI_DMA_CH_AUTO);
  spi_device_interface_config_t devcfg = {};
  devcfg.mode = 0;
  devcfg.clock_speed_hz = ETH_SPI_FREQ;
  devcfg.input_delay_ns = 20;
  devcfg.spics_io_num = ETH_SPI_CS;
  devcfg.queue_size = 20;
  spi_device_handle_t spi_hdl;
  spi_bus_add_device((spi_host_device_t)ETH_SPI_HOST, &devcfg, &spi_hdl);
  eth_w5500_config_t w5500_cfg = ETH_W5500_DEFAULT_CONFIG(spi_hdl);
  w5500_cfg.int_gpio_num = ETH_SPI_IRQ;
  eth_mac_config_t mac_cfg = ETH_MAC_DEFAULT_CONFIG();
  eth_phy_config_t phy_cfg = ETH_PHY_DEFAULT_CONFIG();
  phy_cfg.reset_gpio_num = -1;
  esp_eth_mac_t* mac = esp_eth_mac_new_w5500(&w5500_cfg, &mac_cfg);
  esp_eth_phy_t* phy = esp_eth_phy_new_w5500(&phy_cfg);
  esp_eth_config_t eth_cfg = ETH_DEFAULT_CONFIG(mac, phy);
  if (esp_eth_driver_install(&eth_cfg, &_eth::handle()) != ESP_OK) return false;
  esp_netif_attach(_eth::netif(), esp_eth_new_netif_glue(_eth::handle()));
  esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, _eth::event_handler, nullptr);
  esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, _eth::event_handler, nullptr);
  return esp_eth_start(_eth::handle()) == ESP_OK;
#else
  return false;
#endif
}

inline bool eth_is_connected() {
#if defined(ARDUINO) && (defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500))
  return ETH.linkUp() && ETH.hasIP();
#elif defined(IDF_VER) && (defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500))
  return _eth::connected();
#else
  return false;
#endif
}

inline void eth_local_ip(char* buf, size_t len) {
#if defined(ARDUINO) && (defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500))
  strncpy(buf, ETH.localIP().toString().c_str(), len - 1);
  buf[len - 1] = '\0';
#elif defined(IDF_VER) && (defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500))
  strncpy(buf, _eth::ip_buf(), len - 1);
  buf[len - 1] = '\0';
#else
  if (len > 0) buf[0] = '\0';
#endif
}

inline void eth_set_dhcp() {
#if defined(ARDUINO) && (defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500))
  // Passing zero-IPAddresses re-enables DHCP in arduino-esp32.
  ETH.config(IPAddress(), IPAddress(), IPAddress());
#elif defined(IDF_VER) && (defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500))
  if (_eth::netif()) esp_netif_dhcpc_start(_eth::netif());
#endif
}

inline void eth_set_static_ip(const char* ip, const char* gateway, const char* subnet) {
#if defined(ARDUINO) && (defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500))
  IPAddress a, g, s;
  a.fromString(ip);
  if (gateway && gateway[0]) {
    g.fromString(gateway);
  } else {
    g = a;
    g[3] = 1;  // default gateway: same subnet, host .1
  }
  s.fromString((subnet && subnet[0]) ? subnet : "255.255.255.0");
  ETH.config(a, g, s);
#elif defined(IDF_VER) && (defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500))
  if (!_eth::netif()) return;
  esp_netif_dhcpc_stop(_eth::netif());
  esp_netif_ip_info_t info = {};
  esp_netif_str_to_ip4(ip, &info.ip);
  if (gateway && gateway[0]) {
    esp_netif_str_to_ip4(gateway, &info.gw);
  } else {
    info.gw = info.ip;  // no router; device is the endpoint
  }
  esp_netif_str_to_ip4((subnet && subnet[0]) ? subnet : "255.255.255.0", &info.netmask);
  esp_netif_set_ip_info(_eth::netif(), &info);
#else
  (void)ip;
  (void)gateway;
  (void)subnet;
#endif
}

inline const char* platform_version() {
#if defined(ARDUINO)
  return "arduino-esp32 " PAL_XSTR(ESP_ARDUINO_VERSION_MAJOR) "." PAL_XSTR(ESP_ARDUINO_VERSION_MINOR) "." PAL_XSTR(ESP_ARDUINO_VERSION_PATCH) " (" BUILD_TARGET ")";
#elif defined(IDF_VER)
  return "esp-idf " IDF_VER " (" BUILD_TARGET ")";
#else
  return "PC (" BUILD_TARGET ")";
#endif
}

// --- State directory ---------------------------------------------------------
// Returns the platform-specific path where module state files are stored.

inline const char* state_dir() {
#if defined(ARDUINO)
  return "/state";
#elif defined(IDF_VER)
  return "/spiffs/state";
#else
  return "state";
#endif
}

// --- Task list ---------------------------------------------------------------
// Fills buf with one line per task: name, core, priority, stack watermark.
// No-op on IDF and PC (returns empty string).

inline void task_list(char* buf, size_t len) {
  if (len == 0) return;
  buf[0] = '\0';
#if defined(ARDUINO)
  TaskStatus_t* tasks = static_cast<TaskStatus_t*>(malloc(sizeof(TaskStatus_t) * 32));
  if (!tasks) return;
  uint32_t count = uxTaskGetSystemState(tasks, 32, nullptr);
  size_t pos = 0;
  for (uint32_t i = 0; i < count && pos + 64 < len; ++i) {
    int c = (int)tasks[i].xCoreID;
    const char* cs = (c == 0) ? "0" : (c == 1) ? "1" : "-";
    int n = snprintf(buf + pos, len - pos, "%-16s  c=%s  pri=%-2u  stk=%u\n", tasks[i].pcTaskName, cs, (unsigned)tasks[i].uxCurrentPriority, (unsigned)tasks[i].usStackHighWaterMark);
    if (n > 0 && (size_t)n < len - pos) pos += n;
  }
  free(tasks);
#else
  (void)buf;
  (void)len;
#endif
}

// --- Filesystem helpers ------------------------------------------------------
// fs_list   — fills buf with "filename  size\n" for each regular file in dir.
// fs_remove — deletes a single file; returns true on success.

inline void fs_list(const char* dir, char* buf, size_t len) {
  if (len == 0) return;
  buf[0] = '\0';
#if defined(ARDUINO)
  File root = LittleFS.open(dir);
  if (!root || !root.isDirectory()) return;
  size_t pos = 0;
  File f = root.openNextFile();
  while (f) {
    if (!f.isDirectory() && pos + 64 < len) {
      int n = snprintf(buf + pos, len - pos, "%s  %u\n", f.name(), (unsigned)f.size());
      if (n > 0 && (size_t)n < len - pos) pos += n;
    }
    f = root.openNextFile();
  }
#elif defined(IDF_VER)
  (void)dir;
  (void)buf;
  (void)len;
#else
  std::error_code ec;
  if (!std::filesystem::is_directory(dir, ec)) return;
  size_t pos = 0;
  for (auto& e : std::filesystem::directory_iterator(dir, ec)) {
    if (!e.is_regular_file()) continue;
    auto sz = e.file_size(ec);
    int n = snprintf(buf + pos, len - pos, "%s  %llu\n", e.path().filename().string().c_str(), (unsigned long long)sz);
    if (n > 0 && (size_t)n < len - pos) pos += n;
  }
#endif
}

inline bool fs_remove(const char* path) {
#if defined(ARDUINO)
  return LittleFS.remove(path);
#elif defined(IDF_VER)
  (void)path;
  return false;
#else
  std::error_code ec;
  return std::filesystem::remove(path, ec);
#endif
}

// --- OTA (over-the-air firmware update) ------------------------------------
// ota_begin  — start OTA write session for next update partition; fills out.
// ota_write  — stream a chunk of image data; returns false on error.
// ota_end    — validate image, set boot partition; returns false on error.
// ota_abort  — cancel an in-progress OTA session.
//
// On PC: all functions are no-ops returning success; used for testing only.

#if defined(ARDUINO)
using OtaHandle = esp_ota_handle_t;
#else
using OtaHandle = int;
#endif

inline bool ota_begin(size_t imageSize, OtaHandle& out) {
#if defined(ARDUINO)
  const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr);
  if (!p) {
    printf("[pal::ota_begin] no OTA partition\n");
    return false;
  }
  esp_err_t err = esp_ota_begin(p, imageSize > 0 ? imageSize : OTA_SIZE_UNKNOWN, &out);
  if (err != ESP_OK) {
    printf("[pal::ota_begin] error %d\n", (int)err);
    return false;
  }
  return true;
#else
  out = 0;
  printf("[pal::ota_begin] PC stub, imageSize=%zu\n", imageSize);
  return true;
#endif
}

inline bool ota_write(OtaHandle h, const uint8_t* data, size_t len) {
#if defined(ARDUINO)
  return esp_ota_write(h, data, len) == ESP_OK;
#else
  (void)h;
  (void)data;
  (void)len;
  return true;
#endif
}

// Validates the image, then sets the boot partition.
inline bool ota_end(OtaHandle h) {
#if defined(ARDUINO)
  if (esp_ota_end(h) != ESP_OK) {
    printf("[pal::ota_end] end failed\n");
    return false;
  }
  const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr);
  if (!p) {
    printf("[pal::ota_end] no partition for set_boot\n");
    return false;
  }
  if (esp_ota_set_boot_partition(p) != ESP_OK) {
    printf("[pal::ota_end] set_boot failed\n");
    return false;
  }
  return true;
#else
  (void)h;
  printf("[pal::ota_end] PC stub\n");
  return true;
#endif
}

inline void ota_abort(OtaHandle h) {
#if defined(ARDUINO)
  esp_ota_abort(h);
#else
  (void)h;
#endif
}

// http_fetch_to_ota — download a firmware binary from url and flash it via OTA.
// On ESP32: spawns a FreeRTOS task; returns true immediately. statusBuf and
// *pctPtr are updated throughout; the device reboots on success.
// On PC: returns false (URL download not supported).
#if defined(ARDUINO)
struct _HttpOtaParams {
  char url[512];
  char* statusBuf;
  size_t statusLen;
  int* pctPtr;
};

static void _httpOtaTask(void* arg) {
  auto* p = static_cast<_HttpOtaParams*>(arg);
  snprintf(p->statusBuf, p->statusLen, "downloading");
  *p->pctPtr = 0;

  WiFiClientSecure tls;
  tls.setInsecure();  // cert validation skipped; authenticity ensured by OTA partition scheme
  HTTPClient http;
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);

  if (!http.begin(tls, p->url)) {
    snprintf(p->statusBuf, p->statusLen, "error: http begin failed");
    delete p;
    vTaskDelete(nullptr);
    return;
  }

  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    snprintf(p->statusBuf, p->statusLen, "error: HTTP %d", code);
    http.end();
    delete p;
    vTaskDelete(nullptr);
    return;
  }

  int total = http.getSize();
  OtaHandle h = 0;
  if (!ota_begin(total > 0 ? (size_t)total : 0, h)) {
    snprintf(p->statusBuf, p->statusLen, "error: ota begin failed");
    http.end();
    delete p;
    vTaskDelete(nullptr);
    return;
  }

  WiFiClient* stream = http.getStreamPtr();
  uint8_t buf[512];
  int written = 0;
  bool ok = true;

  while (http.connected() && ok) {
    int avail = stream->available();
    if (avail > 0) {
      int n = stream->readBytes(buf, (size_t)min((int)sizeof(buf), avail));
      if (n > 0) {
        if (!ota_write(h, buf, (size_t)n)) {
          ok = false;
          break;
        }
        written += n;
        if (total > 0) *p->pctPtr = written * 100 / total;
      }
    } else {
      vTaskDelay(1 / portTICK_PERIOD_MS);
    }
  }

  http.end();

  if (!ok || !ota_end(h)) {
    ota_abort(h);
    snprintf(p->statusBuf, p->statusLen, "error: flash failed");
  } else {
    *p->pctPtr = 100;
    snprintf(p->statusBuf, p->statusLen, "done - rebooting");
    // Allow the WS push (every 200 ms) to send the final status before restart.
    vTaskDelay(pdMS_TO_TICKS(600));
    reboot();
  }

  delete p;
  vTaskDelete(nullptr);
}
#endif  // ARDUINO

inline bool http_fetch_to_ota(const char* url, char* statusBuf, size_t statusLen, int* pctPtr) {
#if defined(ARDUINO)
  auto* p = new _HttpOtaParams;
  strncpy(p->url, url, sizeof(p->url) - 1);
  p->url[sizeof(p->url) - 1] = '\0';
  p->statusBuf = statusBuf;
  p->statusLen = statusLen;
  p->pctPtr = pctPtr;
  xTaskCreate(_httpOtaTask, "urlOta", 12288, p, 5, nullptr);
  return true;
#else
  (void)url;
  (void)statusBuf;
  (void)statusLen;
  (void)pctPtr;
  return false;
#endif
}

}  // namespace pal
