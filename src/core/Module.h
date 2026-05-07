#pragma once
#include <cstddef>
#include <cstdint>

// Module — the unit of extensibility in projectMM.
// Every piece of work the runtime executes is a Module.
// See docs/design.md#module-lifecycle for rationale.

class Module {
 public:
  virtual ~Module() = default;

  // Identity — minimum viable manifest (phase 2).
  virtual const char* name() const = 0;
  virtual const char* category() const { return ""; }

  // Lifecycle — called by the Scheduler.
  // Only loop() is required. setup() and teardown() are opt-in: override
  // setup() when you allocate resources, teardown() when you must free them.
  // A module that only reads a shared input or writes to a KV store needs neither.
  virtual void setup() {}     // override to allocate resources on load
  virtual void loop() = 0;    // required: hot-path work each tick
  virtual void teardown() {}  // override to release resources acquired in setup()

  // Called by StatefulModuleBase::runSetup() after all children have finished their own setup().
  // Override in parent modules that need to react to children's declared properties
  // (e.g. DriverLayer reads Layout extents to size its pixel buffer).
  // Default: no-op.
  virtual void onChildrenReady() {}

  // Timed lifecycle methods — called by the Scheduler at lower frequencies than loop().
  // loop20ms() fires at ~50 Hz (every 20 ms); suitable for UI-rate work.
  // loop1s()   fires at ~1 Hz (every 1 s); suitable for slow polling (health, stats).
  // Default implementations are no-ops; override only the rate(s) needed.
  virtual void loop20ms() {}
  virtual void loop1s() {}

  // Dispatch wrappers — Scheduler calls these instead of the raw virtuals.
  // StatefulModuleBase overrides them to recurse into child modules automatically,
  // so child delegation is transparent to all concrete module implementations.
  // Default: forward to own setup/loop/teardown (no children).
  // runSetup: own setup first, then children (parent resources ready before children need them).
  // runLoop:  own loop first, then children.
  // runTeardown: children first (release references), then own teardown (free resources).
  virtual void runSetup() { setup(); }
  virtual void runLoop() { loop(); }
  virtual void runTeardown() { teardown(); }

  // Dispatch wrappers for timed methods — StatefulModuleBase overrides to recurse into children.
  virtual void runLoop20ms() { loop20ms(); }
  virtual void runLoop1s() { loop1s(); }

  // Visibility — false hides the module from REST API listings.
  // ModuleManager overrides this to exclude itself from its own output.
  virtual bool isVisible() const { return true; }

  // Health check — optional snapshot for automated correctness testing.
  // Writes a "key=value key=value ..." string into buf (nul-terminated).
  // Leave buf[0] == '\0' to opt out (default behaviour).
  // Called by the Scheduler periodically (default: every 10 s for the first 60 s).
  // buf is a Scheduler-owned scratch buffer — do not store the pointer.
  virtual void healthReport(char* buf, size_t len) const {
    if (len) buf[0] = '\0';
  }

  // Dispatch wrapper for health reports — StatefulModuleBase overrides to recurse into children.
  // Default: forward to own healthReport only (no children).
  virtual void runHealthReport(char* buf, size_t len) const { healthReport(buf, len); }

  // Emoji tags describing this module type — used by the frontend type picker for
  // chip-based filtering. Return a string of emoji from the MoonLight emoji key, e.g. "🔥🟦💫".
  // 🔥 Effect  💎 Modifier  🚥 Layout  ☸️ Driver
  // 💡 0D+  📏 1D+  🟦 2D+  🧊 3D
  // 🐙 WLED  💫 MoonLight  ⚡️ FastLED
  // Default: empty string (no tags).
  virtual const char* tags() const { return ""; }

  // Space-separated list of child categories this module accepts.
  // Used by the frontend type picker for context-aware filtering.
  // Example: "effect modifier" for EffectsLayer, "layout driver" for DriverLayer.
  // Empty string means no specific restriction.
  virtual const char* allowedChildCategories() const { return ""; }

  // Called by ModuleManager when module `m` is about to be freed.
  // Override to clear any raw pointer that references `m` (e.g. sources_[] in DriverLayer).
  // Default: no-op.
  virtual void onInputRemoved(Module* /*m*/) {}

  // Core affinity hint for FreeRTOS dispatch on dual-core ESP32.
  // 0 = Net/WiFi core (compute-heavy effects and blending).
  // 1 = App core (timing-sensitive output drivers, default).
  // ModuleManager reads this when no explicit "core" key is in the saved config.
  virtual uint8_t preferredCore() const { return 1; }

  // Size introspection — static (stack/BSS) footprint of the concrete class.
  // Concrete modules get this for free by inheriting StatefulModule<Derived> (see StatefulModuleBase.h).
  // Default returns 0 only for abstract or intermediate base classes.
  virtual size_t classSize() const { return 0; }

  // Runtime heap cost: classSize() plus the controls[] heap array and pendingProps_ document.
  // StatefulModuleBase overrides this; all other modules inherit the 0 default.
  virtual size_t baseHeapUsage() const { return 0; }

  // Dynamic (heap) footprint allocated in setup() and freed in teardown().
  // Override in modules that allocate buffers (e.g. EffectsLayer pixel arrays).
  // Default returns 0 (no heap allocations).
  virtual size_t heapSize() const { return 0; }

  // Portion of heapSize() that lives in PSRAM (subset, not additional).
  // Returns 0 on platforms without PSRAM or for modules that don't use it.
  virtual size_t psramSize() const { return 0; }

  // True only for ModifierModule subclasses (coordinate transforms).
  // Lets EffectsLayer safely cast modifier-category children without hitting
  // unrelated modifier-category modules that extend StatefulModuleBase directly.
  virtual bool isCoordinateModifier() const { return false; }

  // Runtime enable state. StatefulModuleBase overrides to return enabled_.
  // Default true so plain Module subclasses are always considered active.
  virtual bool isEnabled() const { return true; }
};
