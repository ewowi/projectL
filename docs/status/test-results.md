# Unit Test Results

**229 total | 229 passed | 0 failed** — *2026-04-21 20:39*

## Brightness Modifier

✅ **8/8 passed** — `test_brightness_mod.cpp`

- ✅ BrightnessModifierModule - setup registers frequency control
- ✅ BrightnessModifierModule - setControl updates live frequency
- ✅ BrightnessModifierModule - loop() output scales with brightness from KvStore
- ✅ BrightnessModifierModule - loop() uses KvStore default when key absent
- ✅ DriverLayer - setInput source2 registers a second producer
- ✅ DriverLayer - setInput source only still works (single source)
- ✅ SineEffectModule - loop() publishes amplitude as KvStore 'brightness'
- ✅ Phase 9 pipeline - SineEffectModule publishes brightness, BrightnessMod reads it

## Controls and KV Store

✅ **26/26 passed** — `test_controls_and_kv.cpp`

- ✅ StatefulModule - addControl registers controls correctly
- ✅ StatefulModule - clearControls resets count
- ✅ StatefulModule - setControl float writes through to field
- ✅ StatefulModule - setControl uint8 writes through to field
- ✅ StatefulModule - setControl uint32 writes through to field
- ✅ StatefulModule - setControl bool writes through to field
- ✅ StatefulModule - setControl unknown key is a no-op
- ✅ StatefulModule - setControl JsonVariant writes through to field
- ✅ StatefulModule - onUpdate is called after setControl
- ✅ StatefulModule - onUpdate is NOT called for unknown key
- ✅ StatefulModule - getSchema produces correct JSON structure
- ✅ StatefulModule - getSchema reflects current field value after setControl
- ✅ SineEffectModule - getSchema exposes frequency and amplitude
- ✅ SineEffectModule - setControl updates live frequency
- ✅ PreviewModule - getSchema exposes logEveryN
- ✅ KvStore - setFloat / getFloat round-trip
- ✅ KvStore - setUint8 / getUint8 round-trip
- ✅ KvStore - setBool / getBool round-trip
- ✅ KvStore - getFloat returns default for unknown key
- ✅ KvStore - getUint8 returns default for unknown key
- ✅ KvStore - getBool returns default for unknown key
- ✅ KvStore - getFloat returns default when key holds different type
- ✅ KvStore - exists returns true for present key, false for absent
- ✅ KvStore - setFloat updates an existing entry
- ✅ KvStore - setFloat returns false when table is full
- ✅ KvStore - clear removes all entries

## Coord3D and Pixel Addressing

✅ **7/7 passed** — `test_coord3d.cpp`

- ✅ Coord3D - default construction is (0,0,0)
- ✅ Coord3D - equality and inequality
- ✅ coords_to_index - flat 2D grid (depth=1)
- ✅ coords_to_index - 3D volume
- ✅ index_to_coords - flat 2D grid (depth=1)
- ✅ index_to_coords - 3D round-trip with coords_to_index
- ✅ coords_to_index - matches EffectsLayer pixel layout

## test_effects_2d.cpp

✅ **7/7 passed** — `test_effects_2d.cpp`

- ✅ GameOfLifeEffect - glider moves (+1,+1) after 4 generations
- ✅ GameOfLifeEffect - extinction triggers re-seed
- ✅ GameOfLifeEffect - renders non-zero pixels after loop
- ✅ NoiseEffect2D - renders non-zero pixels
- ✅ NoiseEffect2D - output varies with position (scale>0 produces spatial variation)
- ✅ DistortionWaves2DEffect - renders non-zero pixels
- ✅ DistortionWaves2DEffect - spatial variation across pixels

## Health Checks

✅ **5/5 passed** — `test_health_checks.cpp`

- ✅ SineEffectModule - healthReport format after one tick
- ✅ PreviewModule - healthReport format after one tick
- ✅ Health check - SineEffectModule and Preview checksums match
- ✅ Health check - zero-residue: PreviewModule state reset after teardown
- ✅ Scheduler - printHealthReports fires for participating modules

## HTTP Server

✅ **18/18 passed** — `test_http_server.cpp`

- ✅ SineEffectModule - getSchema includes category 'effect'
- ✅ BrightnessModifierModule - getSchema includes category 'modifier'
- ✅ EffectsLayer - getSchema includes category 'layer'
- ✅ DriverLayer - getSchema includes category 'layer'
- ✅ SineEffectModule - setControl updates frequency live
- ✅ SineEffectModule - setControl ignores unknown key
- ✅ ModuleManager - getModulesJson emits id + name + category + controls
- ✅ ModuleManager - setModuleControl returns true for valid id+key
- ✅ ModuleManager - setModuleControl returns false for unknown module id
- ✅ ModuleManager - setModuleControl returns false for unknown key
- ✅ ModuleManager - flushIfDirty does not flush before debounce window
- ✅ ModuleManager - getModulesJson reflects live value after setModuleControl
- ✅ ModuleManager - flushIfDirty writes state file when debounce is 0
- ✅ ModuleManager - addModule creates a root module at runtime
- ✅ ModuleManager - addModule creates a child module with parent_id
- ✅ ModuleManager - removeModule returns HasChildren when children exist
- ✅ ModuleManager - removeModule returns NotFound for unknown id
- ✅ ModuleManager - validateControls: all slider controls have valid min < max

## REST and WebSocket Integration

✅ **13/13 passed** — `test_integration.cpp`

- ✅ integration/A: GET /api/modules returns 200 with a JSON array
- ✅ integration/A: POST /api/control with valid id+key returns 200 ok:true
- ✅ integration/A: POST /api/control with unknown module id returns 404
- ✅ integration/A: POST /api/control with unknown key returns 404
- ✅ integration/A: POST /api/control with malformed JSON returns 400
- ✅ integration/A: GET /api/types returns array of known type names
- ✅ integration/B: pixel snapshot header is stable across consecutive ticks
- ✅ integration/B: pixel snapshot contains non-zero pixels after SineEffectModule runs
- ✅ integration/B: GET /api/modules + pixel snapshot are consistent
- ✅ integration/D: POST /api/control value appears in WS state within 600 ms
- ✅ integration/E: first WS connection receives a valid state frame within 3 s
- ✅ integration/E: WS state frame contains expected module ids
- ✅ integration/D4: binary WS frame header byte and size match pixelSnapshot

## Effect and Driver Layers

✅ **29/29 passed** — `test_layers.cpp`

- ✅ EffectsLayer - zero residue after teardown
- ✅ DriverLayer - zero sources produces all-black blend
- ✅ DriverLayer - single producer passes through unchanged
- ✅ DriverLayer - two producers blend to pixel-wise saturating add
- ✅ DriverLayer - zero residue after teardown
- ✅ PreviewModule - reads blended output from DriverLayer
- ✅ GridLayout - extent() returns configured dimensions
- ✅ GridLayout - extent() via setProps
- ✅ DriverLayer - props-only sizing (no Layout children, backward compat)
- ✅ DriverLayer - GridLayout child overrides props size via onChildrenReady
- ✅ DriverLayer - onChildrenReady called via addChild (addModule path)
- ✅ EffectsLayer - onSizeChanged ignored when useDriverSize is false
- ✅ EffectsLayer - full-extent driver sizing (start=0 end=1)
- ✅ EffectsLayer - partial driver sizing via start/end props
- ✅ EffectsLayer - resizes when driver resizes via onChildrenReady
- ✅ EffectsLayer - EffectsLayer before DriverLayer setup ordering
- ✅ GridLayout - saveState/loadState round-trips width/height/depth
- ✅ DriverLayer - partial EffectsLayer (startX=0.5) does not OOB blend
- ✅ EffectsLayer - saveState/loadState round-trips start/end fractions
- ✅ EffectsLayer - onUpdate resizes buffer when start/end slider changes
- ✅ GridLayout - requestMappings straight (identity for non-serpentine)
- ✅ GridLayout - requestMappings serpentine reverses odd rows
- ✅ EffectsLayer preferredCore returns 0
- ✅ DriverLayer preferredCore returns 1
- ✅ DriverLayer healthReport contains expected fields
- ✅ DriverLayer healthReport reports source count
- ✅ StatefulModule timing_ accumulates self loop() time
- ✅ StatefulModule parent self-timing excludes child time
- ✅ StatefulModule timing resets on runSetup

## Memory and Filesystem

✅ **3/3 passed** — `test_memory_stats.cpp`

- ✅ MemoryStats - filesystem stats are available
- ✅ MemoryStats - memory sanity checks
- ✅ MemoryStats - multiple snapshots are consistent

## Module Manager

✅ **25/25 passed** — `test_module_manager.cpp`

- ✅ TypeRegistry - registered types are findable
- ✅ TypeRegistry - create returns correct type
- ✅ TypeRegistry - create returns nullptr for unknown type
- ✅ EffectsLayer - setProps sets width and height
- ✅ SineEffect - setProps and saveState/loadState round-trip
- ✅ ModuleManager - loads config and registers all modules
- ✅ ModuleManager - wires modules correctly (pipeline runs without crash)
- ✅ ModuleManager - isPermanent returns true
- ✅ ModuleManager - addModule happy path
- ✅ ModuleManager - addModule duplicate id rejected
- ✅ ModuleManager - addModule unknown type rejected
- ✅ ModuleManager - removeModule happy path
- ✅ ModuleManager - removeModule not found returns NotFound
- ✅ ModuleManager - removeModule permanent module rejected
- ✅ TypeRegistry - getTypes returns all registered type names
- ✅ ModuleManager - addModule with valid parent_id succeeds
- ✅ ModuleManager - addModule with invalid parent_id rejected
- ✅ ModuleManager - removeModule with children returns HasChildren
- ✅ ModuleManager - parent_id round-tripped through getModulesJson
- ✅ ModuleManager - child module NOT registered in Scheduler (roots-only)
- ✅ ModuleManager - child wired into parent's children_ list
- ✅ ModuleManager - addModule child: added to parent, not Scheduler
- ✅ ModuleManager - removeModule child: detached from parent, not Scheduler
- ✅ ModuleManager - auto-creates default pipeline when no modules exist
- ✅ ModuleManager - does NOT auto-create pipeline when DriverLayer+EffectsLayer exist

## Network and WiFi

✅ **31/31 passed** — `test_network.cpp`

- ✅ NetworkModule - default device_name on PC starts with MM- and has length 7
- ✅ NetworkModule - setProps overrides device_name
- ✅ NetworkModule - loadState/saveState round-trip for device_name
- ✅ NetworkModule - getSchema includes device_name and mac_address
- ✅ NetworkModule - category is network
- ✅ NetworkModule - healthReport contains device= and mac=
- ✅ EditStr - setControl round-trip via JsonVariant
- ✅ EditStr - setControl(float) returns false for EditStr type
- ✅ EditStr - getSchema includes value for non-sensitive control
- ✅ WifiStaModule - lifecycle on PC does not crash
- ✅ WifiStaModule - password absent from getControlValues (sensitive)
- ✅ WifiStaModule - password in getSchema without value field
- ✅ WifiStaModule - saveState/loadState round-trip for ssid
- ✅ WifiStaModule - category is network
- ✅ WifiStaModule - setControl ssid triggers pendingConnect via loop
- ✅ WifiStaModule - password setLen is 0 when empty, actual length when set
- ✅ WifiStaModule - password control uiType is password
- ✅ WifiApModule - lifecycle on PC does not crash
- ✅ WifiApModule - setInput network accepted without crash
- ✅ WifiApModule - category is network
- ✅ EthernetModule - lifecycle does not crash
- ✅ EthernetModule - status is unsupported after setup
- ✅ EthernetModule - category is network
- ✅ EthernetModule - healthReport contains eth=unsupported
- ✅ DeviceDiscoveryModule - lifecycle on PC does not crash
- ✅ DeviceDiscoveryModule - category is network
- ✅ DeviceDiscoveryModule - setup registers broadcast_interval, status, and 8 device controls
- ✅ DeviceDiscoveryModule - healthReport starts with devices=0
- ✅ DeviceDiscoveryModule - setInput network accepted without crash
- ✅ DeviceDiscoveryModule - broadcast_interval saveState/loadState round-trip
- ✅ DeviceDiscoveryModule - getControlValues includes status field

## Preview Pipeline

✅ **3/3 passed** — `test_preview_e2e.cpp`

- ✅ Preview pipeline - non-zero output after 50 ticks
- ✅ Preview pipeline - checksum varies across ticks
- ✅ Preview pipeline - PreviewModule listed with fps>0 via HTTP

## Scheduler

✅ **4/4 passed** — `test_scheduler.cpp`

- ✅ phase 1 sanity
- ✅ Scheduler loopCore runs only matching-core modules
- ✅ Scheduler loop() runs all modules via loopCore(0) then loopCore(1)
- ✅ Scheduler loopCore timing is tracked per module

## Sine Effect

✅ **3/3 passed** — `test_sine_effect.cpp`

- ✅ SineEffectModule - deterministic output for fixed frequency/amplitude
- ✅ SineEffectModule - zero residue after teardown
- ✅ PreviewModule - consumer sees producer frame checksum via layers

## Stateful Module

✅ **16/18 passed** — `test_stateful_module.cpp`

- ✅ sprint9/B: SystemStatusModule has 'progress' type controls
- ✅ sprint9/B: SystemStatusModule progress controls have min=0 and max>0
- ✅ sprint9/C: SystemStatusModule has 'button' type control for reboot
- ✅ sprint9/C: SystemStatusModule reboot button is sensitive (absent from getControlValues)
- ✅ sprint9/D: SystemStatusModule string controls have string value in schema
- ❓ sprint9/E: WifiApModule loadState/saveState round-trip for ap_password
- ❓ sprint9/E: WifiApModule ap_password control is sensitive (not in getControlValues)
- ✅ sprint9/F: ModuleManager with disableStatePersistence does not write state files
- ✅ sprint9/G: SineEffectModule frequency and amplitude are uint8_t
- ✅ sprint9/G: SineEffectModule getSchema includes integer=true for frequency
- ✅ sprint9/G: SineEffectModule setControl with integer value clamps to uint8_t range
- ✅ sprint9/G: SineEffectModule saveState/loadState round-trips integer frequency
- ✅ sprint9/G: BrightnessModifierModule frequency is uint8_t
- ✅ sprint9/G: BrightnessModifierModule setControl with integer value
- ✅ sprint9: bool addControl with sensitive=true excludes value from getControlValues
- ✅ sprint7/D: meta() const on uninitialised store returns empty document
- ✅ sprint7/D: meta() stores and retrieves non-control fields
- ✅ sprint7/D: meta() store survives teardown/runSetup cycle

## System Status

✅ **14/14 passed** — `test_system_info.cpp`

- ✅ LogLevel enum ordering is cumulative
- ✅ logLevelFromString parses all valid names
- ✅ logLevelFromString rejects unknown names and nullptr
- ✅ EffectsLayer heapSize equals 2 * width * height * sizeof(RGB)
- ✅ DriverLayer heapSize equals width * height * sizeof(RGB)
- ✅ EffectsLayer heapSize is non-zero for default-constructed (10x10x10) instance
- ✅ healthReport default writes empty string into buffer
- ✅ healthReport respects buffer length limit
- ✅ SystemStatusModule lifecycle: setup / loop / teardown
- ✅ SystemStatusModule exposes key controls by name
- ✅ SystemStatusModule has no heap allocation
- ✅ SystemStatusModule classSize is sizeof(SystemStatusModule)
- ✅ SystemStatusModule healthReport writes non-empty string
- ✅ SystemStatusModule healthReport contains expected keys after loop1s sampling

## WebSocket

✅ **17/17 passed** — `test_websocket.cpp`

- ✅ getControlValues returns empty object for module with no controls
- ✅ getControlValues reflects live field values
- ✅ getControlValues updates after second setControl
- ✅ snapshot returns false before first loop()
- ✅ snapshot returns true after first loop() and fills buffer
- ✅ snapshot header: byte 0 is 0x01 (pixel frame type)
- ✅ snapshot header: width and height encoded little-endian
- ✅ snapshot payload size matches width * height * 3
- ✅ snapshot pixel values are non-zero after SineEffectModule runs
- ✅ getStateJson returns one entry per module
- ✅ getStateJson entries have id, controls, and timing fields
- ✅ getStateJson timing fps is positive after one tick
- ✅ getStateJson control values reflect live state
- ✅ pixelSnapshot returns true for consumer1 after one tick
- ✅ pixelSnapshot returns false for unknown module id
- ✅ getStateJson valid before and after runtime addModule (root)
- ✅ getStateJson valid before and after runtime removeModule (child)
