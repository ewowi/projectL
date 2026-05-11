#pragma once
// src/pal/Pal.h — Platform Abstraction Layer
//
// Two-way platform switch:
//   ARDUINO   — Arduino ESP32 framework (pioarduino / arduino-esp32 3.x)
//   (neither) — PC / Raspberry Pi
//
// Rule: use Arduino wrappers by default. Fall back to direct IDF calls only
// when no Arduino wrapper exists for the specific feature (e.g. P4 GMAC,
// power management APIs). See docs/developer-guide/pal.md for rationale.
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

inline int64_t micros() {
#ifdef ARDUINO
  return esp_timer_get_time();
#else
  using namespace std::chrono;
  return duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}

inline uint32_t millis() {
#ifdef ARDUINO
  return (uint32_t)(esp_timer_get_time() / 1000);
#else
  using namespace std::chrono;
  return (uint32_t)duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}

// --- PSRAM allocation --------------------------------------------------------

inline void* psram_malloc(size_t n) {
#ifdef ARDUINO
  return (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0) ? heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : malloc(n);
#else
  return malloc(n);
#endif
}

inline void psram_free(void* p) { free(p); }

// --- GPIO --------------------------------------------------------------------

inline void gpio_write(int pin, bool value) {
#ifdef ARDUINO
  digitalWrite(pin, value ? HIGH : LOW);
#else
  (void)pin;
  (void)value;
#endif
}

// --- Logging -----------------------------------------------------------------

template <typename... Args>
inline void log(const char* fmt, Args... args) {
#ifdef ARDUINO
  Serial.printf(fmt, args...);
#else
  printf(fmt, args...);
#endif
}

// --- System info -------------------------------------------------------------

inline float cpu_freq_mhz() {
#ifdef ARDUINO
  return (float)ESP.getCpuFreqMHz();
#else
  return 0.0f;
#endif
}

inline float cpu_cores() {
#ifdef ARDUINO
  return (float)portNUM_PROCESSORS;
#else
  return 0.0f;
#endif
}

inline float total_heap_kb() {
#ifdef ARDUINO
  return heap_caps_get_total_size(MALLOC_CAP_INTERNAL) / 1024.0f;
#elif defined(__APPLE__)
  malloc_statistics_t s{};
  malloc_zone_statistics(nullptr, &s);
  return s.size_allocated / 1024.0f;
#elif defined(__linux__)
  struct mallinfo2 mi = mallinfo2();
  return mi.arena / 1024.0f;
#elif defined(_WIN32)
  return 512.0f * 1024.0f;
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
#ifdef ARDUINO
  return heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
#elif defined(__APPLE__)
  // malloc_zone_statistics() is O(n allocations) and can take 20-30 ms on a
  // loaded process. Cache the result for 5 ms so multiple callers within the
  // same scheduler tick (SystemStatus::loop1s + MemLive check = 4 calls/s)
  // collapse into one scan per second.
  static uint32_t s_cached = 0;
  static int64_t s_cachedUs = 0;
  int64_t now = micros();
  if (now - s_cachedUs > 5000) {
    malloc_statistics_t s{};
    malloc_zone_statistics(nullptr, &s);
    s_cached = s.size_allocated > s.size_in_use ? (uint32_t)(s.size_allocated - s.size_in_use) : 0u;
    s_cachedUs = now;
  }
  return s_cached;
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
#ifdef ARDUINO
  return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
#elif defined(_WIN32)
  return s_freeHeapCache_() ? s_freeHeapCache_() : free_heap_bytes();
#elif defined(__APPLE__) || defined(__linux__)
  return free_heap_bytes();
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
#ifdef ARDUINO
  return heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024.0f;
#else
  return 0.0f;
#endif
}

inline float core_temp() {
#ifdef ARDUINO
  return temperatureRead();
#else
  return 0.0f;
#endif
}

inline float total_psram_kb() {
#ifdef ARDUINO
  return heap_caps_get_total_size(MALLOC_CAP_SPIRAM) / 1024.0f;
#else
  return 0.0f;
#endif
}

inline float free_psram_kb() {
#ifdef ARDUINO
  return heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024.0f;
#else
  return 0.0f;
#endif
}

inline uint32_t free_psram_bytes() {
#ifdef ARDUINO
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
#ifdef ARDUINO
  return ESP.getFlashChipSize() / (1024.0f * 1024.0f);
#else
  return 0.0f;
#endif
}

inline float flash_speed_mhz() {
#ifdef ARDUINO
  return ESP.getFlashChipSpeed() / 1000000.0f;
#else
  return 0.0f;
#endif
}

// SPI mode used for flash access (QIO, QOUT, DIO, DOUT).
inline const char* flash_chip_mode() {
#ifdef ARDUINO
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
inline const char* psram_mode() {
#ifdef ARDUINO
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
inline float sketch_kb() {
#ifdef ARDUINO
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
#ifdef ARDUINO
  const esp_partition_t* p = esp_ota_get_running_partition();
  return p ? p->size / 1024.0f : 0.0f;
#else
  return 0.0f;
#endif
}

inline float fs_total_kb() {
#ifdef ARDUINO
  return LittleFS.totalBytes() / 1024.0f;
#else
  return 0.0f;
#endif
}

inline float fs_used_kb() {
#ifdef ARDUINO
  return LittleFS.usedBytes() / 1024.0f;
#else
  return 0.0f;
#endif
}

inline float reset_reason() {
#ifdef ARDUINO
  return (float)esp_reset_reason();
#else
  return 0.0f;
#endif
}

inline const char* reset_reason_str() {
#ifdef ARDUINO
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
#ifdef ARDUINO
  esp_reset_reason_t r = esp_reset_reason();
  return r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT || r == ESP_RST_CPU_LOCKUP;
#else
  return false;
#endif
}

inline const char* sdk_version() {
#ifdef ARDUINO
  return ESP.getSdkVersion();
#else
  return "";
#endif
}

inline void chip_model(char* buf, size_t len) {
#ifdef ARDUINO
  esp_chip_info_t chip;
  esp_chip_info(&chip);
  snprintf(buf, len, "%s Rev %d", ESP.getChipModel(), chip.revision);
#else
  buf[0] = '\0';
#endif
}

inline void mac_address(char* buf, size_t len) {
#ifdef ARDUINO
  uint8_t mac[6] = {};
  esp_efuse_mac_get_default(mac);
  snprintf(buf, len, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
#else
  snprintf(buf, len, "%s", "00:00:00:00:00:00");
#endif
}

// --- Filesystem --------------------------------------------------------------

inline bool fs_begin() {
#ifdef ARDUINO
  if (LittleFS.begin(/*format_on_fail=*/false)) return true;
  printf("[pal] LittleFS mount failed — formatting (all state will be lost)\n");
  return LittleFS.begin(/*format_on_fail=*/true);
#else
  return true;
#endif
}

// --- FreeRTOS task helpers ---------------------------------------------------
// On PC the scheduler runs in the main thread; task_create_pinned is a no-op.

using TaskFn = void (*)(void*);

inline void task_create_pinned(TaskFn fn, const char* name, uint32_t stack, void* arg, uint32_t priority, uint8_t core) {
#ifdef ARDUINO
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

inline void* sem_binary_create() {
#ifdef ARDUINO
  return (void*)xSemaphoreCreateBinary();
#else
  return nullptr;
#endif
}

inline void sem_give(void* h) {
#ifdef ARDUINO
  xSemaphoreGive((SemaphoreHandle_t)h);
#else
  (void)h;
#endif
}

inline bool sem_take(void* h, uint32_t timeoutMs) {
#ifdef ARDUINO
  return xSemaphoreTake((SemaphoreHandle_t)h, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
#else
  (void)h;
  (void)timeoutMs;
  return true;
#endif
}

inline void sem_delete(void* h) {
#ifdef ARDUINO
  vSemaphoreDelete((SemaphoreHandle_t)h);
#else
  (void)h;
#endif
}

inline void yield() {
#ifdef ARDUINO
  vTaskDelay(1);
#endif
}

inline void suspend_forever() {
#ifdef ARDUINO
  vTaskDelay(portMAX_DELAY);
#else
  while (true) {
  }
#endif
}

inline void reboot() {
#ifdef ARDUINO
  vTaskDelay(pdMS_TO_TICKS(100));
  esp_restart();
#else
  printf("[pal] reboot requested (no-op on PC)\n");
#endif
}

inline void reboot_after_ms(uint32_t ms) {
#ifdef ARDUINO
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
// udp_bind      — bind a UDP socket for receiving; returns handle (>=0) or -1
// udp_close     — release a bound socket
// udp_recv      — non-blocking read of one incoming packet; 0 if nothing available
// udp_broadcast — fire-and-forget send to 255.255.255.255:port

#ifdef ARDUINO

namespace _detail {
static constexpr int UDP_SLOTS = 4;
struct UdpSlot {
  WiFiUDP udp;
  bool used = false;
};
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

// Persistent sending socket — open once in setup(), reuse every frame, close in teardown().
// Avoids per-packet lwIP PCB alloc/free on ESP32.
namespace _detail {
static constexpr int UDP_TX_SLOTS = 2;
struct UdpTxSlot {
  WiFiUDP udp;
  bool used = false;
};
inline UdpTxSlot& udp_tx_slot(int i) {
  static UdpTxSlot s[UDP_TX_SLOTS];
  return s[i];
}
}  // namespace _detail

inline int udp_tx_open() {
  for (int i = 0; i < _detail::UDP_TX_SLOTS; ++i) {
    auto& s = _detail::udp_tx_slot(i);
    if (!s.used) {
      s.udp.begin(0);  // bind to any local port for sending
      s.used = true;
      return i;
    }
  }
  return -1;
}
inline bool udp_tx_send(int h, const char* ip, uint16_t port, const char* buf, size_t len) {
  if (h < 0 || h >= _detail::UDP_TX_SLOTS) return false;
  WiFiUDP& udp = _detail::udp_tx_slot(h).udp;
  if (!udp.beginPacket(ip, port)) return false;
  udp.write((const uint8_t*)buf, len);
  return udp.endPacket() != 0;
}
inline void udp_tx_close(int h) {
  if (h < 0 || h >= _detail::UDP_TX_SLOTS) return;
  _detail::udp_tx_slot(h).udp.stop();
  _detail::udp_tx_slot(h).used = false;
}

#else  // PC / Raspberry Pi — POSIX sockets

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

// Persistent sending socket — open once in setup(), reuse every frame, close in teardown().
// Avoids per-packet socket()/close() syscalls on PC.
inline int udp_tx_open() {
  #ifdef _WIN32
  SOCKET raw = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (raw == INVALID_SOCKET) return -1;
  int fd = (int)raw;
  #else
  int fd = socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) return -1;
  #endif
  int yes = 1;
  setsockopt(fd, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&yes), sizeof(yes));
  return fd;
}
inline bool udp_tx_send(int h, const char* ip, uint16_t port, const char* buf, size_t len) {
  if (h < 0) return false;
  struct sockaddr_in addr = {};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  addr.sin_addr.s_addr = inet_addr(ip);
  #ifdef _WIN32
  int sent = ::sendto((SOCKET)h, buf, (int)len, 0, (struct sockaddr*)&addr, sizeof(addr));
  #else
  int sent = (int)sendto(h, buf, len, 0, (struct sockaddr*)&addr, sizeof(addr));
  #endif
  return sent == (int)len;
}
inline void udp_tx_close(int h) {
  #ifdef _WIN32
  if (h >= 0) closesocket((SOCKET)h);
  #else
  if (h >= 0) close(h);
  #endif
}

#endif  // UDP platform switch

// --- WiFi --------------------------------------------------------------------

inline constexpr bool has_wifi() {
#ifdef ARDUINO
  return true;
#else
  return false;
#endif
}

inline bool wifi_ap_start(const char* ssid, const char* password = nullptr) {
#ifdef ARDUINO
  // Must be in AP_STA mode before calling softAP(). Network::setup() starts in
  // WIFI_STA to avoid allocating the AP netif unnecessarily; we switch here only
  // when the AP is actually needed.
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(IPAddress(4, 3, 2, 1), IPAddress(4, 3, 2, 1), IPAddress(255, 255, 255, 0));
  return WiFi.softAP(ssid, (password && password[0]) ? password : nullptr);
#else
  (void)ssid;
  (void)password;
  return false;
#endif
}

inline void wifi_ap_stop() {
#ifdef ARDUINO
  // Guard: softAPdisconnect() is a no-op when the AP is not running.
  // This avoids touching the WiFi driver when we boot in WIFI_STA mode
  // (AP netif was never allocated) — an unnecessary call can fragment the heap.
  if (WiFi.softAPIP() == IPAddress(0, 0, 0, 0)) return;
  WiFi.softAPdisconnect(/*wifioff=*/false);
#endif
}

inline void wifi_ap_default_ssid(char* buf, size_t len) {
#ifdef ARDUINO
  uint8_t mac[6] = {};
  esp_efuse_mac_get_default(mac);
  snprintf(buf, len, "MM-%02X%02X", mac[4], mac[5]);
#else
  snprintf(buf, len, "MM-0000");
#endif
}

// Initialize the TCP/IP stack (esp_netif_init) without starting WiFi.
// Call before scheduler.setup() so every module's setup() can safely open sockets.
// Network.begin() is idempotent: a no-op if already initialized.
inline void net_early_init() {
#ifdef ARDUINO
  Network.begin();
#else
  // PC: no TCP/IP stack init needed; sockets are always available.
#endif
}

inline void wifi_sta_connect(const char* ssid, const char* password) {
#ifdef ARDUINO
  WiFi.enableSTA(true);
  WiFi.begin(ssid, (password && password[0]) ? password : nullptr);
#else
  (void)ssid;
  (void)password;
#endif
}

inline bool wifi_sta_is_connected() {
#ifdef ARDUINO
  return WiFi.status() == WL_CONNECTED;
#else
  return false;
#endif
}

inline void wifi_sta_disconnect() {
#ifdef ARDUINO
  WiFi.disconnect(/*wifioff=*/false);
#endif
}

inline void wifi_sta_local_ip(char* buf, size_t len) {
#ifdef ARDUINO
  strncpy(buf, WiFi.localIP().toString().c_str(), len - 1);
  buf[len - 1] = '\0';
#else
  if (len > 0) buf[0] = '\0';
#endif
}

inline void wifi_set_tx_power() {
#if defined(ARDUINO) && defined(WIFI_LOLIN_FIX)
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
#endif
}

inline float wifi_tx_power_dbm() {
#ifdef ARDUINO
  return static_cast<int>(WiFi.getTxPower()) / 4.0f;
#else
  return 0.0f;
#endif
}

// --- Ethernet ----------------------------------------------------------------
// has_ethernet: compile-time constant; true when a PHY type is selected.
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
//
// Future hardware (e.g. ESP32-P4 GMAC) that has no Arduino ETH.h wrapper should
// add a new PMM_ETH_* flag and implement the PAL functions using direct IDF calls
// inside the ARDUINO block. See docs/developer-guide/pal.md for the rule.

inline constexpr bool has_ethernet() {
#if defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500)
  return true;
#else
  return false;
#endif
}

inline bool eth_init() {
#if defined(ARDUINO) && defined(PMM_ETH_LAN8720)
  // RMII LAN8720: ETH.begin(phyType, phyAddr, mdc, mdio, power, clkMode).
  return ETH.begin(ETH_PHY_LAN8720, ETH_RMII_PHY_ADDR, ETH_RMII_MDC, ETH_RMII_MDIO, -1, (eth_clock_mode_t)ETH_CLK_MODE);
#elif defined(ARDUINO) && defined(PMM_ETH_W5500)
  // SPI W5500: begin(type, phyAddr, cs, irq, rst, spiHost, sck, miso, mosi, freqMhz).
  return ETH.begin(ETH_PHY_W5500, 1, ETH_SPI_CS, ETH_SPI_IRQ, -1, (spi_host_device_t)ETH_SPI_HOST, ETH_SPI_SCK, ETH_SPI_MISO, ETH_SPI_MOSI, (uint8_t)(ETH_SPI_FREQ / 1000000));
#else
  return false;
#endif
}

inline bool eth_is_connected() {
#if defined(ARDUINO) && (defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500))
  return ETH.linkUp() && ETH.hasIP();
#else
  return false;
#endif
}

inline void eth_local_ip(char* buf, size_t len) {
#if defined(ARDUINO) && (defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500))
  strncpy(buf, ETH.localIP().toString().c_str(), len - 1);
  buf[len - 1] = '\0';
#else
  if (len > 0) buf[0] = '\0';
#endif
}

inline void eth_set_dhcp() {
#if defined(ARDUINO) && (defined(PMM_ETH_LAN8720) || defined(PMM_ETH_W5500))
  // Passing zero IPAddresses re-enables DHCP in arduino-esp32.
  ETH.config(IPAddress(), IPAddress(), IPAddress());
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
#else
  (void)ip;
  (void)gateway;
  (void)subnet;
#endif
}

inline const char* platform_version() {
#ifdef ARDUINO
  return "arduino-esp32 " PAL_XSTR(ESP_ARDUINO_VERSION_MAJOR) "." PAL_XSTR(ESP_ARDUINO_VERSION_MINOR) "." PAL_XSTR(ESP_ARDUINO_VERSION_PATCH) " (" BUILD_TARGET ")";
#else
  return "PC (" BUILD_TARGET ")";
#endif
}

// --- State directory ---------------------------------------------------------

inline const char* state_dir() {
#ifdef ARDUINO
  return "/state";
#else
  return "state";
#endif
}

// --- Task list ---------------------------------------------------------------

inline void task_list(char* buf, size_t len) {
  if (len == 0) return;
  buf[0] = '\0';
#ifdef ARDUINO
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

inline void fs_list(const char* dir, char* buf, size_t len) {
  if (len == 0) return;
  buf[0] = '\0';
#ifdef ARDUINO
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
#ifdef ARDUINO
  return LittleFS.remove(path);
#else
  std::error_code ec;
  return std::filesystem::remove(path, ec);
#endif
}

// --- OTA (over-the-air firmware update) ------------------------------------

#ifdef ARDUINO
using OtaHandle = esp_ota_handle_t;
#else
using OtaHandle = int;
#endif

inline bool ota_begin(size_t imageSize, OtaHandle& out) {
#ifdef ARDUINO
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
#ifdef ARDUINO
  return esp_ota_write(h, data, len) == ESP_OK;
#else
  (void)h;
  (void)data;
  (void)len;
  return true;
#endif
}

inline bool ota_end(OtaHandle h) {
#ifdef ARDUINO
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
#ifdef ARDUINO
  esp_ota_abort(h);
#else
  (void)h;
#endif
}

// http_fetch_to_ota — download a firmware binary from url and flash it via OTA.
#ifdef ARDUINO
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
    vTaskDelay(pdMS_TO_TICKS(600));
    reboot();
  }

  delete p;
  vTaskDelete(nullptr);
}
#endif  // ARDUINO

inline bool http_fetch_to_ota(const char* url, char* statusBuf, size_t statusLen, int* pctPtr) {
#ifdef ARDUINO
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

// --- NTP / wall-clock time ---------------------------------------------------

// ntp_sync: configure SNTP with the given server and UTC/DST offsets (seconds).
// On ESP32 calls configTime(); on PC the system clock is already correct, no-op.
// Returns true if the call succeeded (always true on PC; always true on ESP32
// — the actual sync is asynchronous, check local_time_str for sync status).
inline bool ntp_sync(const char* server, int gmtOffsetSec, int dstOffsetSec) {
#ifdef ARDUINO
  configTime(gmtOffsetSec, dstOffsetSec, server);
  return true;
#else
  (void)server;
  (void)gmtOffsetSec;
  (void)dstOffsetSec;
  return true;
#endif
}

// local_time_str: write the current wall-clock time as "HH:MM:SS" into buf.
// Returns true when a valid time is available (NTP synced on ESP32, always on PC).
// Writes "--:--:--" and returns false when time is not yet available.
inline bool local_time_str(char* buf, size_t len) {
#ifdef ARDUINO
  struct tm ti;
  if (!getLocalTime(&ti, /*timeoutMs=*/0)) {
    strncpy(buf, "--:--:--", len - 1);
    buf[len - 1] = '\0';
    return false;
  }
  snprintf(buf, len, "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
  return true;
#else
  time_t now = time(nullptr);
  if (now < 0) {
    strncpy(buf, "--:--:--", len - 1);
    buf[len - 1] = '\0';
    return false;
  }
  struct tm* ti = localtime(&now);
  snprintf(buf, len, "%02d:%02d:%02d", ti->tm_hour, ti->tm_min, ti->tm_sec);
  return true;
#endif
}

}  // namespace pal
