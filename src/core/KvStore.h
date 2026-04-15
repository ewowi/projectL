#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>

// KvStore — a fixed-capacity, typed key/value store for inter-module communication.
//
// Designed for hot-path use: reads are a linear scan over a small array (Capacity = 16)
// with hash pre-filtering, so no heap allocations occur after setup() and no
// dynamic containers are touched in loop().
//
// Supported value types: float, uint8_t, bool.
// Keys are C-string literals that must outlive the entry (compile-time constants
// such as "brightness" satisfy this requirement).
//
// Thread/core safety: reads (get*) are unsynchronised — safe for single-reader
// hot-path use and tolerable under relaxed ordering on dual-core ESP32.
// Writes (set*) are protected by a std::atomic_flag spinlock so concurrent
// writers on different cores or threads do not corrupt the entry table.
//
// Usage:
//   KvStore::instance().setFloat("brightness", 0.75f);
//   float v = KvStore::instance().getFloat("brightness", 1.0f);
//
// See docs/modules/key-value.md for full API reference.

class KvStore {
public:
    static constexpr uint8_t Capacity = 16;

    // Singleton — one store shared across all modules.
    static KvStore& instance() {
        static KvStore inst;
        return inst;
    }

    // Prevent accidental copies.
    KvStore(const KvStore&)            = delete;
    KvStore& operator=(const KvStore&) = delete;

    // --- Write ------------------------------------------------------------------

    // Store or update a float. Returns false if the table is full.
    bool setFloat(const char* key, float value) {
        SpinLock lk(spinlock_);
        Entry* e = findOrCreate(key);
        if (!e) return false;
        e->type    = KvType::Float;
        e->value.f = value;
        return true;
    }

    // Store or update a uint8_t.
    bool setUint8(const char* key, uint8_t value) {
        SpinLock lk(spinlock_);
        Entry* e = findOrCreate(key);
        if (!e) return false;
        e->type    = KvType::Uint8;
        e->value.u = value;
        return true;
    }

    // Store or update a bool.
    bool setBool(const char* key, bool value) {
        SpinLock lk(spinlock_);
        Entry* e = findOrCreate(key);
        if (!e) return false;
        e->type    = KvType::Bool;
        e->value.b = value;
        return true;
    }

    // --- Read -------------------------------------------------------------------

    // Returns the stored float, or 'def' if the key is absent or wrong type.
    float getFloat(const char* key, float def = 0.0f) const {
        const Entry* e = findByKey(key);
        return (e && e->type == KvType::Float) ? e->value.f : def;
    }

    // Returns the stored uint8_t, or 'def'.
    uint8_t getUint8(const char* key, uint8_t def = 0) const {
        const Entry* e = findByKey(key);
        return (e && e->type == KvType::Uint8) ? e->value.u : def;
    }

    // Returns the stored bool, or 'def'.
    bool getBool(const char* key, bool def = false) const {
        const Entry* e = findByKey(key);
        return (e && e->type == KvType::Bool) ? e->value.b : def;
    }

    // Returns true if the key is present (regardless of type).
    bool exists(const char* key) const {
        return findByKey(key) != nullptr;
    }

    // --- Maintenance ------------------------------------------------------------

    // Remove all entries. Call in teardown() of any module that uses the store,
    // or in tests between cases, to ensure zero-residue.
    void clear() {
        for (uint8_t i = 0; i < Capacity; ++i)
            entries_[i] = Entry{};
    }

    // Number of occupied slots (for diagnostics / tests).
    uint8_t count() const {
        uint8_t n = 0;
        for (uint8_t i = 0; i < Capacity; ++i)
            if (entries_[i].type != KvType::Empty) ++n;
        return n;
    }

private:
    enum class KvType : uint8_t { Empty, Float, Uint8, Bool };

    union Value {
        float   f;
        uint8_t u;
        bool    b;
    };

    struct Entry {
        uint32_t    hash  = 0;
        const char* key   = nullptr;  // points to a string literal; must outlive entry
        KvType      type  = KvType::Empty;
        Value       value = {};
    };

    Entry entries_[Capacity] = {};

    // Spinlock protecting all set* operations.
    // std::atomic_flag has no copy/move constructors — satisfies the singleton contract.
    std::atomic_flag spinlock_ = ATOMIC_FLAG_INIT;

    // RAII spinlock guard: busy-waits on acquire, clears on release.
    struct SpinLock {
        std::atomic_flag& flag;
        explicit SpinLock(std::atomic_flag& f) : flag(f) {
            while (flag.test_and_set(std::memory_order_acquire)) {}
        }
        ~SpinLock() { flag.clear(std::memory_order_release); }
    };

    KvStore() = default;

    // FNV-1a hash — fast, simple, good distribution for short strings.
    static uint32_t fnv1a(const char* s) {
        uint32_t h = 2166136261u;
        for (; *s; ++s) h = (h ^ (uint8_t)*s) * 16777619u;
        return h;
    }

    // Linear scan — Capacity is small enough that this is faster than chaining.
    const Entry* findByKey(const char* key) const {
        const uint32_t h = fnv1a(key);
        for (uint8_t i = 0; i < Capacity; ++i) {
            const Entry& e = entries_[i];
            if (e.type == KvType::Empty) continue;
            if (e.hash == h && strcmp(e.key, key) == 0) return &e;
        }
        return nullptr;
    }

    Entry* findByKey(const char* key) {
        const uint32_t h = fnv1a(key);
        for (uint8_t i = 0; i < Capacity; ++i) {
            Entry& e = entries_[i];
            if (e.type == KvType::Empty) continue;
            if (e.hash == h && strcmp(e.key, key) == 0) return &e;
        }
        return nullptr;
    }

    // Returns an existing entry for 'key' or the first empty slot; nullptr if full.
    Entry* findOrCreate(const char* key) {
        const uint32_t h = fnv1a(key);
        Entry* empty = nullptr;
        for (uint8_t i = 0; i < Capacity; ++i) {
            Entry& e = entries_[i];
            if (e.type != KvType::Empty) {
                if (e.hash == h && strcmp(e.key, key) == 0) return &e;
            } else if (!empty) {
                empty = &e;
            }
        }
        if (empty) {
            empty->hash = h;
            empty->key  = key;
        }
        return empty;  // nullptr when full
    }
};
