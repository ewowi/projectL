#pragma once
#include <cstdint>
#include <cstring>
#include "pal/Pal.h"

// PhysMap — flat physical-to-virtual index table for a DriverLayer's LED strip.
//
// Maps each physical LED position (strip index p) to a virtual pixel index v
// in the blended EffectsLayer space. Supported mapping types via the same table:
//
//   1:0  (physical LED has no virtual source)  map[p] == NO_VIRT  -> LED stays black
//   1:1  identity                              map[p] == p
//   1:1  shuffled (serpentine, reverse, ...)   map[p] == permuted virtual index
//   1:N  (one virtual drives N physical LEDs)  same virtIdx in multiple map[p] slots
//
// Rebuild: O(physCount), in DriverLayer::onChildrenReady() only — never on the hot path.
// Hot-path read: at() is a single array lookup.
//
// Memory: backing array is allocated via pal::psram_malloc so that large layouts
// (e.g. 12,000+ LEDs) don't exhaust contiguous internal SRAM on ESP32.
//
// Index type: always uint32_t (caps at ~4B pixels). A uint16_t optimisation
// (saves 2 B/LED; sufficient for typical strips up to 65535 pixels) is backlogged.
class PhysMap {
public:
    // Sentinel: physical LED has no virtual source; output stays black.
    static constexpr uint32_t NO_VIRT = 0xFFFFFFFFu;

    PhysMap() = default;
    ~PhysMap() { _free(); }

    PhysMap(const PhysMap&)            = delete;
    PhysMap& operator=(const PhysMap&) = delete;

    PhysMap(PhysMap&& o) noexcept : map_(o.map_), count_(o.count_) {
        o.map_ = nullptr; o.count_ = 0;
    }
    PhysMap& operator=(PhysMap&& o) noexcept {
        if (this != &o) { _free(); map_ = o.map_; count_ = o.count_; o.map_ = nullptr; o.count_ = 0; }
        return *this;
    }

    // (Re)allocate and initialise all slots to NO_VIRT.
    // If psram_malloc fails, the map stays empty (count_=0) so set()/at() are no-ops
    // and no write through a NULL pointer occurs.
    void resize(uint32_t physCount) {
        if (count_ != physCount) {
            _free();
            if (physCount > 0) {
                map_   = static_cast<uint32_t*>(pal::psram_malloc(physCount * sizeof(uint32_t)));
                count_ = map_ ? physCount : 0;  // stay empty on alloc failure
            } else {
                count_ = 0;
            }
        }
        if (map_) memset(map_, 0xFF, count_ * sizeof(uint32_t));  // 0xFF byte-fill == NO_VIRT
    }

    // Set the virtual index for physical LED p.
    void set(uint32_t p, uint32_t virtIdx) {
        if (p < count_) map_[p] = virtIdx;
    }

    // Return the virtual index for physical LED p (NO_VIRT if out of range).
    uint32_t at(uint32_t p) const {
        return (p < count_) ? map_[p] : NO_VIRT;
    }

    uint32_t physCount() const { return count_; }
    bool     empty()     const { return count_ == 0; }
    void     clear()           { _free(); map_ = nullptr; count_ = 0; }

private:
    void _free() { if (map_) { pal::psram_free(map_); map_ = nullptr; } }

    uint32_t* map_   = nullptr;
    uint32_t  count_ = 0;
};
