#pragma once
#include "Module.h"
#include "Timing.h"
#include "pal/Pal.h"  // runSetup/runLoop inline bodies call pal::micros(), pal::free_heap_bytes()
class PhysMap;        // forward-declared; only pointer used here (full def in PhysMap.h)
#include <ArduinoJson.h>

#include <cstring>
#include <string>
#include <vector>

#include "Logger.h"

// ControlDescriptor — one registered control entry (registered via addControl).
// Stores a typed pointer to the backing class field so setControl() can write
// through it without per-tick JSON overhead.
// See docs/design.md#control-declaration-and-direct-pointer-access.
enum class CtrlType : uint8_t { Float, Uint8, Uint32, Bool, String, EditStr, FloatConst, Select };

struct ControlDescriptor {
  const char* key;     // JSON key used by REST / WebSocket and as UI label
  const char* uiType;  // "slider", "color", "select", "display", "text", "toggle"
  CtrlType type;
  uintptr_t ptr;  // raw address of the backing field (must outlive descriptor)
                  // for String/EditStr: points to a char[] buffer in the module
  float minVal;
  float maxVal;  // for EditStr: buffer capacity (maxLen); for Select: optionCount-1
  float defVal;  // snapshot of value at addControl() time (unused for String/EditStr)
  // Select-only fields. Non-Select descriptors leave these zero/null.
  const char** options;  // pointer array of option labels; flash-resident or heap-owned
  uint8_t optionCount;   // number of valid entries in options
  bool ownsOptions;      // true: heap-allocated by addControlValue(); free on clear
  bool system = false;   // true: control survives clearControls() (e.g. enabled)
};

// AutoWireSpec — one rule in a module's automatic input-wiring declaration.
// Returned by autoWireKeys() so ModuleManager can wire inputs without
// type-specific strcmp chains. nullptr inputKey marks end of list.
struct AutoWireSpec {
  const char* inputKey;    // my input key; nullptr marks end of list
  const char* searchType;  // type name to search for in owned modules
  bool allMatches;         // true = wire all matches; false = first only
  const char* backKey;     // non-null: also call found->setInput(backKey, this)
};

// StatefulModule — extends Module with JSON-driven configuration, persistence,
// and runtime control mutation.
//
// --- Lifecycle hooks (called by ModuleManager before setup()) ---
// setProps()    inject construction-time props from modules.json "props" object.
//               Default: stashes all key-value pairs into pendingProps_.
// setInput()    wire a named data-flow input to another module.
// loadState()   restore persisted controls from state/<id>.json.
//               Default: merges into pendingProps_ (overwriting any stashed props).
// saveState()   called by ModuleManager on teardown to persist controls.
//               Default: iterates all registered controls and writes their values.
//
// --- Control schema and live mutation (call addControl() in setup()) ---
// addControl()  register a control, bind it to a backing field, and apply any
//               pending prop/state value stashed before setup() ran.
//               Convention: call addControl() for a field before using it in setup().
// setControl()  write a new value through the stored pointer; calls onUpdate().
// onUpdate()    virtual hook called after setControl() updates the field.
// getSchema()   populate a JsonObject with name, schema version, and controls array.
//
// controls_ is heap-allocated on first addControl() call and grown on demand
// in steps of 4. Modules that register no controls pay nothing; modules that do
// only pay for slots they actually use.
//
// pendingProps_ accumulates values from setProps() and loadState() before setup()
// runs. Each addControl() call drains the matching pending value into the backing
// field. pendingProps_ is cleared at the end of runSetup() to release memory.
// Modules that need special handling (e.g. array-valued props, side-effect logic)
// may override setProps/loadState and call StatefulModuleBase::loadState() for the
// generic path, or write directly to pendingProps_ for custom key mapping.
class StatefulModuleBase : public Module {
 public:
  // --- Lifecycle hooks --------------------------------------------------------

  // Default: stash all props into pendingProps_ so addControl() can apply them.
  // Override only when props require special handling (e.g. array-valued keys).
  virtual void setProps(JsonObjectConst props) {
    for (auto kv : props) pendingProps_[kv.key()] = kv.value();
  }

  // Called to wire a named data-flow input to another module.
  // 'key' matches an entry in modules.json "inputs"; 'source' is the resolved module.
  virtual void setInput(const char* /*key*/, Module* /*source*/) {}

  // Default: merge saved state into pendingProps_ (overwrites any stashed props).
  // Override only when loading requires side effects beyond writing field values.
  virtual void loadState(JsonObjectConst state) {
    for (auto kv : state) pendingProps_[kv.key()] = kv.value();
  }

  // Default: write all registered control values to persistent state.
  // Override only when saving requires custom keys or conditional logic.
  virtual void saveState(JsonObject state) const {
    for (uint8_t i = 0; i < controlCount_; ++i) {
      const ControlDescriptor& d = controls_[i];
      if (strcmp(d.key, "enabled") == 0) continue;  // handled by saveBaseState
      switch (d.type) {
      case CtrlType::Float:
        state[d.key] = *reinterpret_cast<const float*>(d.ptr);
        break;
      case CtrlType::Uint8:
        state[d.key] = (int)*reinterpret_cast<const uint8_t*>(d.ptr);
        break;
      case CtrlType::Uint32:
        state[d.key] = *reinterpret_cast<const uint32_t*>(d.ptr);
        break;
      case CtrlType::Bool:
        state[d.key] = *reinterpret_cast<const bool*>(d.ptr);
        break;
      case CtrlType::String:
        break;  // display-only, never persisted
      case CtrlType::FloatConst:
        break;  // static display value, never persisted
      case CtrlType::EditStr:
        state[d.key] = reinterpret_cast<const char*>(d.ptr);
        break;
      case CtrlType::Select:
        state[d.key] = (int)*reinterpret_cast<const uint8_t*>(d.ptr);
        break;
      }
    }
  }

  // --- Control schema and live mutation ---------------------------------------

  // Register a float control and apply any pending prop/state value.
  // Convention: call addControl() for a field before using it in setup().
  void addControl(float& variable, const char* key, const char* uiType, float minVal = 0.0f, float maxVal = 1.0f) {
    ensureCapacity();
    controls_[controlCount_++] = {key, uiType, CtrlType::Float, reinterpret_cast<uintptr_t>(&variable), minVal, maxVal, variable};
    applyPending_(controls_[controlCount_ - 1]);
  }

  // Register a uint8_t control and apply any pending prop/state value.
  void addControl(uint8_t& variable, const char* key, const char* uiType, float minVal, float maxVal) {
    ensureCapacity();
    controls_[controlCount_++] = {key, uiType, CtrlType::Uint8, reinterpret_cast<uintptr_t>(&variable), minVal, maxVal, (float)variable};
    applyPending_(controls_[controlCount_ - 1]);
  }

  // Register a uint32_t control and apply any pending prop/state value.
  void addControl(uint32_t& variable, const char* key, const char* uiType, float minVal = 0.0f, float maxVal = 65535.0f) {
    ensureCapacity();
    controls_[controlCount_++] = {key, uiType, CtrlType::Uint32, reinterpret_cast<uintptr_t>(&variable), minVal, maxVal, (float)variable};
    applyPending_(controls_[controlCount_ - 1]);
  }

  // Register a bool control and apply any pending prop/state value.
  void addControl(bool& variable, const char* key, const char* uiType, float minVal = 0.0f, float maxVal = 1.0f) {
    ensureCapacity();
    controls_[controlCount_++] = {key, uiType, CtrlType::Bool, reinterpret_cast<uintptr_t>(&variable), minVal, maxVal, variable ? 1.0f : 0.0f};
    applyPending_(controls_[controlCount_ - 1]);
  }

  // Register a read-only string display control backed by a char[] field.
  // 'variable' must outlive the descriptor (module lifetime).
  // String controls are display-only; setControl() and applyPending_() ignore them.
  void addControl(char* variable, const char* key, const char* uiType) {
    ensureCapacity();
    controls_[controlCount_++] = {key, uiType, CtrlType::String, reinterpret_cast<uintptr_t>(variable), 0.0f, 0.0f, 0.0f};
  }

  // Register a static float display control whose value is baked in at setup() time
  // (e.g. ESP.getCpuFreqMHz(), flash size). No backing field is needed — the value
  // is stored in the descriptor's defVal slot and never changes after registration.
  void addControl(float&& value, const char* key, const char* uiType, float minVal = 0.0f, float maxVal = 0.0f) {
    ensureCapacity();
    controls_[controlCount_++] = {key, uiType, CtrlType::FloatConst, 0, minVal, maxVal, value};
  }

  // Register a select (dropdown) control backed by a uint8_t index field.
  // options must outlive the module (use static constexpr or inline const arrays).
  // Zero heap cost: the descriptor stores a pointer directly into flash-resident data.
  void addControl(uint8_t& variable, const char* key, const char* const* options, uint8_t count) {
    ensureCapacity();
    controls_[controlCount_++] = {key, "select", CtrlType::Select, reinterpret_cast<uintptr_t>(&variable), 0.0f, (float)(count - 1), (float)variable, const_cast<const char**>(options), count, false};
    applyPending_(controls_[controlCount_ - 1]);
  }

  // Register a select control and populate options one at a time via addControlValue().
  // The options pointer array is heap-allocated on the first addControlValue() call.
  // uiType must be "select" — the argument exists only for consistency with other overloads.
  void addControl(uint8_t& variable, const char* key, const char* uiType) {
    ensureCapacity();
    controls_[controlCount_++] = {key, "select", CtrlType::Select, reinterpret_cast<uintptr_t>(&variable), 0.0f, 0.0f, (float)variable, nullptr, 0, true};
    applyPending_(controls_[controlCount_ - 1]);
  }

  // Append a label to the most recently registered select control.
  // Must immediately follow addControl(uint8_t&, key, "select"). Reallocates the options
  // array on each call; only runs during setup() so churn is acceptable.
  void addControlValue(const char* label) {
    for (int i = (int)controlCount_ - 1; i >= 0; --i) {
      if (controls_[i].type != CtrlType::Select) continue;
      ControlDescriptor& d = controls_[i];
      const char** buf = static_cast<const char**>(realloc(d.options, (d.optionCount + 1) * sizeof(const char*)));
      if (!buf) return;
      buf[d.optionCount] = label;
      d.options = buf;
      ++d.optionCount;
      d.maxVal = (float)(d.optionCount - 1);
      return;
    }
  }

  // Register a read-only string display control backed by a string literal or
  // a stable const char* (e.g. ESP.getSdkVersion(), APP_VERSION, __TIME__).
  // The pointer must remain valid for the module's lifetime — no copy is made.
  void addControl(const char* literal, const char* key, const char* uiType) {
    ensureCapacity();
    controls_[controlCount_++] = {key, uiType, CtrlType::String, reinterpret_cast<uintptr_t>(literal), 0.0f, 0.0f, 0.0f};
  }

  // Register an editable string control and apply any pending prop/state value.
  // 'buf' must be a char[] field inside the module (must outlive the descriptor).
  // maxLen is the buffer capacity including the null terminator.
  void addControl(char* buf, size_t maxLen, const char* key, const char* uiType) {
    ensureCapacity();
    controls_[controlCount_++] = {key, uiType, CtrlType::EditStr, reinterpret_cast<uintptr_t>(buf), 0.0f, (float)maxLen, 0.0f};
    applyPending_(controls_[controlCount_ - 1]);
  }

  // Write a control value through the stored pointer (JSON variant path — used
  // by the REST/WebSocket handler in phase 10+).
  // Calls onUpdate(key) after the field is written.
  // Returns true if the key was found; false if unknown.
  // String controls are skipped (display-only; value is set directly by the module).
  // EditStr controls expect a string variant; bool/float variants are ignored.
  bool setControl(const char* key, JsonVariantConst value) {
    for (uint8_t i = 0; i < controlCount_; ++i) {
      if (strcmp(controls_[i].key, key) != 0) continue;
      if (controls_[i].type == CtrlType::String) return false;
      if (controls_[i].type == CtrlType::FloatConst) return false;
      if (controls_[i].type == CtrlType::EditStr) {
        const char* s = value.as<const char*>();
        if (s) {
          char* buf = reinterpret_cast<char*>(controls_[i].ptr);
          size_t maxLen = static_cast<size_t>(controls_[i].maxVal);
          strncpy(buf, s, maxLen - 1);
          buf[maxLen - 1] = '\0';
        }
        onUpdate(key);
        return true;
      }
      float fval = value.as<float>();
      float oldVal = readThrough(controls_[i]);
      writeThrough(controls_[i], fval);
      size_t need = controlAllocBytes(key);
      if (need > 0 && !pal::check_alloc(need)) {
        writeThrough(controls_[i], oldVal);
        LOG_SETUP("[%s] refused %s=%.4g: heap check failed\n", name(), key, fval);
        return false;
      }
      LOG_SETUP("[%s] control %s=%.4g\n", name(), key, fval);
      onUpdate(key);
      return true;
    }
    return false;
  }

  // Convenience overload for float values — avoids constructing a JsonDocument
  // at the call site (used in tests and by ModuleManager internally).
  // Returns true if the key was found; false if unknown, String, or EditStr type.
  bool setControl(const char* key, float value) {
    for (uint8_t i = 0; i < controlCount_; ++i) {
      if (strcmp(controls_[i].key, key) != 0) continue;
      if (controls_[i].type == CtrlType::String) return false;
      if (controls_[i].type == CtrlType::FloatConst) return false;
      if (controls_[i].type == CtrlType::EditStr) return false;
      float oldVal = readThrough(controls_[i]);
      writeThrough(controls_[i], value);
      size_t need = controlAllocBytes(key);
      if (need > 0 && !pal::check_alloc(need)) {
        writeThrough(controls_[i], oldVal);
        LOG_SETUP("[%s] refused %s=%.4g: heap check failed\n", name(), key, value);
        return false;
      }
      LOG_SETUP("[%s] control %s=%.4g\n", name(), key, value);
      onUpdate(key);
      return true;
    }
    return false;
  }

  // Called by setControl() after the backing field is updated.
  // Override to recompute derived values (e.g. a lookup table after frequency changes).
  virtual void onUpdate(const char* /*key*/) {}

  // Called by setControl() after writing the new value to compute how many extra
  // bytes this change would need to allocate. Return 0 to skip the heap check
  // (default). Return the byte delta (new allocation minus current) if growing;
  // return 0 for shrinking (no check needed). setControl() calls check_alloc()
  // with the returned value and auto-reverts the control if the check fails.
  virtual size_t controlAllocBytes(const char* /*key*/) const { return 0; }

  size_t baseHeapUsage() const override { return classSize() + (size_t)controlCapacity_ * sizeof(ControlDescriptor); }

  bool isEnabled() const override { return enabled_; }

  // Module category — used by the frontend for grouping and labelling.
  // Override in each leaf class. Valid values: "effect", "modifier",
  // "layout", "driver", "system". Default: "system".
  virtual const char* category() const override { return "system"; }

  // --- Optional metadata (MoonLight parity) ----------------------------------

  // Declared dimensionality: DIM_ANY (default) = works with any grid.
  // Override to restrict the module to a specific dimension in the add-module UI.
  static constexpr uint8_t DIM_ANY = 0;
  static constexpr uint8_t DIM_1D = 1;
  static constexpr uint8_t DIM_2D = 2;
  static constexpr uint8_t DIM_3D = 3;
  virtual uint8_t dim() const { return DIM_ANY; }

  // Called when the layer dimensions change after setup() (e.g. user resizes the grid).
  // Override to reallocate dimension-dependent resources. Default: no-op.
  // Coord3D is not introduced until Sprint 3; use w/h/d individually for now.
  virtual void onSizeChanged(uint16_t /*w*/, uint16_t /*h*/, uint16_t /*d*/) {}

  // Optional hook for /api/system: fill top-level fields into the system JSON object.
  // Override to contribute structured runtime metrics (fps, heap, temp, chip info, etc.).
  // Default: no-op. Only one module (SystemStatusModule) is expected to override this.
  virtual void fillSystemJson(JsonObject /*out*/) const {}

  // Populate 'out' with the module's JSON schema: name, category, schema
  // version, and a controls array. The caller adds the "id" field
  // (only ModuleManager knows the id).
  void getSchema(JsonObject out) const {
    out["name"] = name();
    out["category"] = category();
    out["schema"] = "0.1";
    JsonArray arr = out["controls"].to<JsonArray>();
    for (uint8_t i = 0; i < controlCount_; ++i) {
      const ControlDescriptor& d = controls_[i];
      JsonObject c = arr.add<JsonObject>();
      c["key"] = d.key;
      c["type"] = d.uiType;
      switch (d.type) {
      case CtrlType::Float:
        c["min"] = d.minVal;
        c["max"] = d.maxVal;
        c["default"] = d.defVal;
        c["value"] = *reinterpret_cast<const float*>(d.ptr);
        break;
      case CtrlType::Uint8:
        c["min"] = d.minVal;
        c["max"] = d.maxVal;
        c["default"] = d.defVal;
        c["value"] = *reinterpret_cast<const uint8_t*>(d.ptr);
        c["integer"] = true;
        break;
      case CtrlType::Uint32:
        c["min"] = d.minVal;
        c["max"] = d.maxVal;
        c["default"] = d.defVal;
        c["value"] = *reinterpret_cast<const uint32_t*>(d.ptr);
        c["integer"] = true;
        break;
      case CtrlType::Bool:
        c["min"] = d.minVal;
        c["max"] = d.maxVal;
        c["default"] = d.defVal;
        c["value"] = *reinterpret_cast<const bool*>(d.ptr);
        break;
      case CtrlType::FloatConst:
        c["min"] = d.minVal;
        c["max"] = d.maxVal;
        c["value"] = d.defVal;
        break;
      case CtrlType::String:
        c["value"] = reinterpret_cast<const char*>(d.ptr);
        break;
      case CtrlType::EditStr:
        c["maxLen"] = (int)d.maxVal;
        c["value"] = reinterpret_cast<const char*>(d.ptr);
        break;
      case CtrlType::Select: {
        c["value"] = *reinterpret_cast<const uint8_t*>(d.ptr);
        c["default"] = (uint8_t)d.defVal;
        JsonArray opts = c["options"].to<JsonArray>();
        for (uint8_t j = 0; j < d.optionCount; ++j) opts.add(d.options[j]);
        break;
      }
      }
    }
  }

  // Write live control values as a flat JSON object {key: value, ...}.
  // Lighter alternative to getSchema() for frequent WebSocket state broadcasts.
  void getControlValues(JsonObject out) const {
    for (uint8_t i = 0; i < controlCount_; ++i) {
      const ControlDescriptor& d = controls_[i];
      switch (d.type) {
      case CtrlType::Float:
        out[d.key] = *reinterpret_cast<const float*>(d.ptr);
        break;
      case CtrlType::Uint8:
        out[d.key] = *reinterpret_cast<const uint8_t*>(d.ptr);
        break;
      case CtrlType::Uint32:
        out[d.key] = *reinterpret_cast<const uint32_t*>(d.ptr);
        break;
      case CtrlType::Bool:
        out[d.key] = *reinterpret_cast<const bool*>(d.ptr);
        break;
      case CtrlType::FloatConst:
        out[d.key] = d.defVal;
        break;
      case CtrlType::String:
        out[d.key] = reinterpret_cast<const char*>(d.ptr);
        break;
      case CtrlType::EditStr:
        out[d.key] = reinterpret_cast<const char*>(d.ptr);
        break;
      case CtrlType::Select:
        out[d.key] = *reinterpret_cast<const uint8_t*>(d.ptr);
        break;
      }
    }
  }

  // Declare automatic wiring preferences for ModuleManager's no-explicit-inputs path.
  // Return a null-terminated AutoWireSpec array, or nullptr for no auto-wiring.
  virtual const AutoWireSpec* autoWireKeys() const { return nullptr; }

  // Base-class identity for auto-wiring by hierarchy rather than concrete type name.
  // applyAutoWire_() checks both Entry::type and moduleBaseType() against searchType.
  virtual const char* moduleBaseType() const { return "StatefulModule"; }

  // Returns raw RGB pixel bytes and frame geometry. Called only by PreviewModule::loop().
  // Default: returns false (module has no pixel data).
  // Override in DriverLayer (blended output) and ProducerModule (declared buffer).
  virtual bool pixelBuf(const uint8_t*& /*rgb*/, size_t& /*len*/, uint16_t& /*w*/, uint16_t& /*h*/, uint16_t& /*d*/) const { return false; }

  // Returns the physical-to-virtual PhysMap when pixels are not in virtual-grid order.
  // Non-null only when a non-rectangular layout (ring, wheel, tree) is in use.
  // PreviewModule uses this to reverse-map physical pixels to virtual grid positions
  // so the browser WebGL renderer sees the correct fixture shape.
  virtual const PhysMap* physicalMap() const { return nullptr; }

  // Pack current pixel output into a binary frame buffer.
  // Format: [0x02][w lo][w hi][h lo][h hi][d lo][d hi][R G B ...]
  // Default: returns false. Overridden only by PreviewModule.
  virtual bool snapshot(std::vector<uint8_t>& /*buf*/) const { return false; }

  // Zero-copy variant: returns a pointer directly into the module's PSRAM buffer.
  // Caller must not free the pointer; it is valid until the next loop() tick.
  virtual bool snapshotRaw(const uint8_t*& /*data*/, size_t& /*len*/) const { return false; }

  // Mid-lifecycle control rebuild: save non-system control values to pendingProps_
  // so addControl() restores them, preserve system controls (enabled) in place,
  // and set schemaDirty_ so the WS push fires early.
  // Call this from rebuildControls() when changing the control set at runtime.
  // Not used for hot-reload (runSetup() does its own full wipe).
  void clearControls() {
    uint8_t kept = 0;
    for (uint8_t i = 0; i < controlCount_; ++i) {
      ControlDescriptor& d = controls_[i];
      if (d.system) {
        controls_[kept++] = d;
        continue;
      }
      // Stash current value so addControl() can restore it on the next rebuild pass.
      switch (d.type) {
      case CtrlType::Float:
        pendingProps_[d.key] = *reinterpret_cast<float*>(d.ptr);
        break;
      case CtrlType::Uint8:
        pendingProps_[d.key] = *reinterpret_cast<uint8_t*>(d.ptr);
        break;
      case CtrlType::Select:
        pendingProps_[d.key] = *reinterpret_cast<uint8_t*>(d.ptr);
        break;
      case CtrlType::Uint32:
        pendingProps_[d.key] = *reinterpret_cast<uint32_t*>(d.ptr);
        break;
      case CtrlType::Bool:
        pendingProps_[d.key] = *reinterpret_cast<bool*>(d.ptr);
        break;
      case CtrlType::EditStr:
        pendingProps_[d.key] = reinterpret_cast<const char*>(d.ptr);
        break;
      case CtrlType::String:
        break;  // display-only, not restored
      case CtrlType::FloatConst:
        break;  // static display, not restored
      }
      if (d.ownsOptions && d.options) {
        free(d.options);
        d.options = nullptr;
      }
    }
    // Only signal a schema change when controls were actually removed.
    // First-call-from-setup with controlCount_==0 is not a mid-lifecycle change.
    if (controlCount_ > kept) schemaDirty_ = true;
    controlCount_ = kept;
  }

  // Override to rebuild the control schema at runtime (e.g. after a type selector changes).
  // Default is a no-op so existing modules need no changes.
  // Pattern: call clearControls(), then addControl() for the new set.
  virtual void rebuildControls() {}

  bool schemaDirty() const { return schemaDirty_; }
  void clearSchemaDirty() { schemaDirty_ = false; }

  uint8_t controlCount() const { return controlCount_; }

  bool hasControl(const char* key) const {
    for (uint8_t i = 0; i < controlCount_; ++i)
      if (strcmp(controls_[i].key, key) == 0) return true;
    return false;
  }

  // --- Child module management -----------------------------------------------
  // Called by ModuleManager during wiring when parent_id is set.
  // StatefulModule does NOT own children — ModuleManager holds unique_ptrs.
  // Lazy allocation (same pattern as controls_): children_ is null until the
  // first addChild() call, so childless modules pay only 6 bytes (ptr + 2 counts).
  void addChild(Module* child) {
    if (childCount_ >= childCapacity_) {
      uint8_t newCap = childCapacity_ + 4;
      Module** buf = new Module*[newCap];
      if (children_) {
        memcpy(buf, children_, childCount_ * sizeof(Module*));
        delete[] children_;
      }
      children_ = buf;
      childCapacity_ = newCap;
    }
    children_[childCount_++] = child;
  }

  // Reorder children to match newOrder (must be a permutation of the current
  // children list). Calls onChildrenReady() so EffectsLayer re-applies modifier
  // dims and bumps topologyGen_, which signals DriverLayer to rebuild its PhysMap.
  bool reorderChildren(Module* const* newOrder, uint8_t count) {
    if (count != childCount_) return false;
    memcpy(children_, newOrder, count * sizeof(Module*));
    onChildrenReady();
    return true;
  }

  // Remove a child from the list (called by ModuleManager on removeModule).
  void removeChild(Module* child) {
    for (uint8_t i = 0; i < childCount_; ++i) {
      if (children_[i] != child) continue;
      for (uint8_t j = i; j < childCount_ - 1; ++j) children_[j] = children_[j + 1];
      --childCount_;
      return;
    }
  }

  uint8_t childCount() const { return childCount_; }

  // Persist enabled_ separately from the module's own saveState/loadState so
  // that concrete modules do not need to know about it. ModuleManager calls
  // these alongside saveState/loadState.
  void saveBaseState(JsonObject state) const {
    if (!enabled_) state["enabled"] = false;  // only persist non-default to save bytes
  }
  void loadBaseState(JsonObjectConst state) {
    if (!state["enabled"].isNull()) enabled_ = (bool)state["enabled"];
  }

  // Dispatch overrides — recurse into children automatically.
  // All concrete modules call their own setup/loop/teardown; child delegation
  // is handled here without any change to existing module implementations.
  void runSetup() override {
    setupOk_ = true;  // reset for hot-reload; setup() or allocate_() may set it false via disableSelf()
    timing_.reset();
    windowedSelf_.reset();
    selfMsPerTick_ = 0.0f;
    msPerTick_ = 0.0f;
    // Full wipe before hot-reload: bypass clearControls() to avoid touching pendingProps_
    // (which already holds values from loadState()) and avoid setting schemaDirty_.
    freeOwnedOptions_();
    controlCount_ = 0;

    int myDepth = s_memBootDepth_;
    uint32_t heapBefore = pal::free_heap_bytes();
    uint32_t psramBefore = pal::free_psram_bytes();
    setup();
    uint32_t heapAfter = pal::free_heap_bytes();
    uint32_t psramAfter = pal::free_psram_bytes();
    // heapBefore == 0 on PC — skip measurement and logging entirely there.
    setupHeapDelta_ = heapBefore > 0 ? (int32_t)heapAfter - (int32_t)heapBefore : 0;
    if (heapBefore > 0) {
      uint32_t largNow = pal::max_alloc_bytes();
      uint32_t fragNow = heapAfter > 0 ? 100u - largNow * 100u / heapAfter : 0u;
      printf("[MemBoot] %*s%-24s setup %+.1fKB = %.1fKB (frag=%u%%, largest=%.1fKB)", (myDepth + 1) * 2, "", name(), setupHeapDelta_ / 1024.0f, heapAfter / 1024.0f, fragNow, largNow / 1024.0f);
      if (psramBefore > 0) {
        int32_t psramDelta = (int32_t)psramAfter - (int32_t)psramBefore;
        printf(" PR: %+.1fKB = %.1fKB", psramDelta / 1024.0f, psramAfter / 1024.0f);
      }
      printf("\n");
    }

    // Register enabled_ AFTER setup() so it picks up any pending "enabled" value.
    addControl(enabled_, "enabled", "toggle");
    controls_[controlCount_ - 1].system = true;  // survives clearControls() during rebuildControls()
    // Move enabled_ to index 0 so it is always the first control in the UI card.
    if (controlCount_ > 1) {
      ControlDescriptor enabledDesc = controls_[controlCount_ - 1];
      memmove(&controls_[1], &controls_[0], (controlCount_ - 1) * sizeof(ControlDescriptor));
      controls_[0] = enabledDesc;
    }
    ++s_memBootDepth_;
    for (uint8_t i = 0; i < childCount_; ++i) children_[i]->runSetup();
    --s_memBootDepth_;
    onChildrenReady();
    pendingProps_.clear();  // release pending store memory; all values have been consumed

    // At root level (depth 0), emit a MemLive snapshot via printf so it appears
    // in serial output for --monitor capture.  LOG_HEALTH is not used here because
    // the ring (64 entries) fills during boot and overwrites early entries before
    // /api/log can be fetched.  printf mirrors the MemBoot approach and is captured
    // by run.py --monitor regardless of USB CDC JTAG batching.
    if (myDepth == 0) {
      uint32_t freeNow = pal::free_heap_bytes();
      if (freeNow > 0) {
        uint32_t largest = pal::max_alloc_bytes();
        uint32_t frag = 100u - largest * 100u / freeNow;
        int32_t totalDelta = (int32_t)freeNow - (int32_t)heapBefore;
        printf("[MemLive] %*s%-24s setup %+.1fKB = %.1fKB (frag=%u%%, largest=%.1fKB)", (myDepth + 1) * 2, "", name(), totalDelta / 1024.0f, freeNow / 1024.0f, frag, largest / 1024.0f);
        if (psramBefore > 0) {
          uint32_t psramFreeNow = pal::free_psram_bytes();
          int32_t psramTotalDelta = (int32_t)psramFreeNow - (int32_t)psramBefore;
          printf(" PR: %+.1fKB = %.1fKB", psramTotalDelta / 1024.0f, psramFreeNow / 1024.0f);
        }
        printf("\n");
      }
    }
  }
  void runLoop() override {
    if (enabled_ && setupOk_) {
      int64_t t0 = pal::micros();
      loop();
      int64_t dt = pal::micros() - t0;
      timing_.record(dt);
      windowedSelf_.record(dt);
    }
    for (uint8_t i = 0; i < childCount_; ++i) children_[i]->runLoop();
  }
  void runTeardown() override {
    // Children release their references first (they may point into parent resources).
    for (uint8_t i = 0; i < childCount_; ++i) children_[i]->runTeardown();
    teardown();
  }
  void runLoop20ms() override {
    loop20ms();
    for (uint8_t i = 0; i < childCount_; ++i) children_[i]->runLoop20ms();
  }
  void runLoop1s() override {
    // Compute windowed self ms/tick from the accumulated window, then reset.
    // msPerTick_ defaults to selfMsPerTick_ (correct for children); Scheduler
    // overwrites it for root modules with wall-clock after this call returns.
    if (windowedSelf_.count > 0) selfMsPerTick_ = windowedSelf_.totalUs / (windowedSelf_.count * 1000.0f);
    windowedSelf_.reset();
    msPerTick_ = selfMsPerTick_;
    loop1s();
    for (uint8_t i = 0; i < childCount_; ++i) children_[i]->runLoop1s();
  }
  void runHealthReport(char* buf, size_t len) const override {
    // Print each child's health report, then recurse into grandchildren.
    // Root module's own report is printed by Scheduler before calling this.
    for (uint8_t i = 0; i < childCount_; ++i) {
      children_[i]->healthReport(buf, len);
      if (buf[0] != '\0') LOG_HEALTH("HEALTH module=%s %s\n", children_[i]->name(), buf);
      children_[i]->runHealthReport(buf, len);
    }
  }

  StatefulModuleBase() = default;
  ~StatefulModuleBase() override {
    freeOwnedOptions_();
    delete[] controls_;
    delete[] children_;  // array only — modules are owned by ModuleManager
    delete meta_;
  }

  // Modules are owned by unique_ptr and never copied or moved.
  StatefulModuleBase(const StatefulModuleBase&) = delete;
  StatefulModuleBase& operator=(const StatefulModuleBase&) = delete;

 public:
  // Self-only timing: measures own loop() call, excludes children.
  // Root modules: Scheduler also records wall-clock timing (self + children).
  const ModuleTiming& timing() const { return timing_; }

  // Windowed per-second timing (reset every second by runLoop1s()).
  // msPerTick_     = wall-clock ms per tick (set by Scheduler for root modules;
  //                  equals selfMsPerTick_ for children).
  // selfMsPerTick_ = self-only ms per tick (own loop(), children excluded).
  float msPerTick() const { return msPerTick_; }
  float selfMsPerTick() const { return selfMsPerTick_; }
  void setMsPerTick(float ms) { msPerTick_ = ms; }

  // Access a child by index (0-based). Returns nullptr if out of range.
  Module* child(uint8_t i) const { return i < childCount_ ? children_[i] : nullptr; }

  // True if setup() completed with all allocations satisfied.
  bool setupOk() const { return setupOk_; }

  // Called by a module (typically inside setup() or allocate_()) when a required
  // allocation fails or is refused by pal::check_alloc(). Sets setupOk_ = false,
  // which skips loop() and surfaces as a red dot in the UI.
  void disableSelf() { setupOk_ = false; }

 public:
  // Heap consumed by own setup() call (negative = allocated). Set during runSetup();
  // zero on PC. Exposed for GET /api/memory to build the boot balance-sheet JSON.
  int32_t setupHeapDelta() const { return setupHeapDelta_; }

 protected:
  ModuleTiming timing_;
  ModuleTiming windowedSelf_;   // self-timing accumulator for current 1s window
  float selfMsPerTick_ = 0.0f;  // written at each 1s reset from windowedSelf_
  float msPerTick_ = 0.0f;      // wall-clock ms/tick; set by Scheduler for roots
  bool enabled_ = true;
  bool setupOk_ = true;       // false after disableSelf(); skips loop() and surfaces as red dot in UI
  bool schemaDirty_ = false;  // set by clearControls(); triggers early WS schema push
  int32_t setupHeapDelta_ = 0;

  ControlDescriptor* controls_ = nullptr;
  uint8_t controlCount_ = 0;
  uint8_t controlCapacity_ = 0;

  // Child modules — lazily allocated, not owned (ModuleManager owns via unique_ptr).
  Module** children_ = nullptr;
  uint8_t childCount_ = 0;
  uint8_t childCapacity_ = 0;

  // Pending prop/state values stashed by setProps()/loadState() before setup() runs.
  // Protected so subclasses with non-scalar props (e.g. array-valued) can write
  // exploded scalar keys directly (e.g. pendingProps_["startX"] = s[0]).
  // Cleared at the end of runSetup() to release memory.
  JsonDocument pendingProps_;

  // Opt-in metadata store for non-control fields set once in setup() and read
  // in healthReport() / fillSystemJson() — avoids a class-member char[] buffer.
  // Lazily allocated on first call to meta(); nullptr until then, so modules
  // that never use it pay only a pointer (4–8 B) with no heap allocation.
  // Usage: meta()["ssid"] = "MM-70BC";  then  meta()["ssid"].as<const char*>()
  JsonDocument& meta() {
    if (!meta_) meta_ = new JsonDocument();
    return *meta_;
  }
  const JsonDocument& meta() const {
    static JsonDocument empty;
    return meta_ ? *meta_ : empty;
  }

 private:
  JsonDocument* meta_ = nullptr;  // lazily allocated by meta() accessor

  // Tracks runSetup() nesting depth so [MemBoot] lines are indented by hierarchy level.
  inline static int s_memBootDepth_ = 0;

  // Apply the pending prop/state value for a just-registered control, if one exists.
  // Called immediately after each addControl() inserts the descriptor.
  // defVal was already captured from the field's initializer value — this preserves
  // the compiled default for the ↺ reset button even after the pending value is applied.
  void applyPending_(const ControlDescriptor& d) {
    JsonVariantConst v = pendingProps_[d.key];
    if (v.isNull()) return;
    switch (d.type) {
    case CtrlType::Float:
      *reinterpret_cast<float*>(d.ptr) = v.as<float>();
      break;
    case CtrlType::Uint8:
    case CtrlType::Select:
      *reinterpret_cast<uint8_t*>(d.ptr) = v.as<uint8_t>();
      break;
    case CtrlType::Uint32:
      *reinterpret_cast<uint32_t*>(d.ptr) = v.as<uint32_t>();
      break;
    case CtrlType::Bool:
      *reinterpret_cast<bool*>(d.ptr) = v.as<bool>();
      break;
    case CtrlType::FloatConst:
      break;  // static display value, never written
    case CtrlType::String:
      break;  // display-only, never written by pending
    case CtrlType::EditStr: {
      const char* s = v.as<const char*>();
      if (s) {
        char* buf = reinterpret_cast<char*>(d.ptr);
        size_t maxLen = static_cast<size_t>(d.maxVal);
        strncpy(buf, s, maxLen - 1);
        buf[maxLen - 1] = '\0';
      }
      break;
    }
    }
  }

  void freeOwnedOptions_() {
    for (uint8_t i = 0; i < controlCount_; ++i)
      if (controls_[i].ownsOptions && controls_[i].options) free(controls_[i].options);
  }

  // Grow controls_ buffer by 4 slots when full.
  // Called before every addControl() insert. Amortises allocation across setup() calls.
  void ensureCapacity() {
    if (controlCount_ < controlCapacity_) return;
    uint8_t newCap = controlCapacity_ + 4;
    ControlDescriptor* buf = new ControlDescriptor[newCap]{};
    if (controls_) {
      memcpy(buf, controls_, controlCount_ * sizeof(ControlDescriptor));
      delete[] controls_;
    }
    controls_ = buf;
    controlCapacity_ = newCap;
  }

  // Write a float through a typed stored pointer.
  static float readThrough(const ControlDescriptor& d) {
    switch (d.type) {
    case CtrlType::Float:
      return *reinterpret_cast<const float*>(d.ptr);
    case CtrlType::Uint8:
    case CtrlType::Select:
      return (float)*reinterpret_cast<const uint8_t*>(d.ptr);
    case CtrlType::Uint32:
      return (float)*reinterpret_cast<const uint32_t*>(d.ptr);
    case CtrlType::Bool:
      return *reinterpret_cast<const bool*>(d.ptr) ? 1.0f : 0.0f;
    default:
      return 0.0f;
    }
  }

  static void writeThrough(const ControlDescriptor& d, float value) {
    switch (d.type) {
    case CtrlType::Float:
      *reinterpret_cast<float*>(d.ptr) = value;
      break;
    case CtrlType::Uint8:
    case CtrlType::Select:
      *reinterpret_cast<uint8_t*>(d.ptr) = (uint8_t)value;
      break;
    case CtrlType::Uint32:
      *reinterpret_cast<uint32_t*>(d.ptr) = (uint32_t)value;
      break;
    case CtrlType::Bool:
      *reinterpret_cast<bool*>(d.ptr) = (value != 0.0f);
      break;
    case CtrlType::FloatConst:
    case CtrlType::String:
    case CtrlType::EditStr:
      break;  // display-only or string — not writable via writeThrough
    }
  }
};

// CRTP base for concrete modules: inherit StatefulModule<YourClass> to get
// classSize() automatically. sizeof(Derived) is resolved at instantiation
// time when Derived is a complete type, so no manual override is needed.
//
// Usage (direct subclass):
//   class MyModule : public StatefulModule<MyModule> { ... };
//
// Usage with an intermediate base (ModifierModule, Layout, etc.):
//   class MyModifier : public StatefulModule<MyModifier, ModifierModule> { ... };
template <typename Derived, typename Base = StatefulModuleBase>
class StatefulModule : public Base {
 public:
  size_t classSize() const final { return sizeof(Derived); }
};
