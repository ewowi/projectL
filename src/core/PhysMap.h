#pragma once
#include <cstdint>
#include <vector>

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
// Index type: always uint32_t (caps at ~4B pixels). A uint16_t optimisation
// (saves 2 B/LED; sufficient for typical strips up to 65535 pixels) is backlogged.
class PhysMap {
public:
    // Sentinel: physical LED has no virtual source; output stays black.
    static constexpr uint32_t NO_VIRT = 0xFFFFFFFFu;

    // (Re)allocate and initialise all slots to NO_VIRT.
    void resize(uint32_t physCount) {
        map_.assign(physCount, NO_VIRT);
        count_ = physCount;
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
    void     clear()           { map_.clear(); count_ = 0; }

private:
    std::vector<uint32_t> map_;
    uint32_t              count_ = 0;
};
