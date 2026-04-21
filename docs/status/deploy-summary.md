# Deploy Summary — 2026-04-21 14:27

| Device | Type | Build | Flash | Run | Live |
|---|---|---|---|---|---|
| PC | pc | ✅ | — | ✅ | ✅ |
| MM-70BC | esp32 | ✅ | ✅ | ✅ | ✅ |
| MM-ESP32 | esp32 | ✅ | ❌ | ❌ | ❌ |

## Unit Tests

✅ **222/222 passed**

## Live System Tests

### test0 — Verify infrastructure modules (network, system status) are present; add any that are missing.

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32

### test1 — Build a Ripples pipeline from scratch: DriverLayer + GridLayout + EffectsLayer + RipplesEffectModule.

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32

### test2 — Add a second EffectsLayer (LinesEffectModule) and verify both effects run simultaneously.

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32

### test3 — Change GridLayout depth then width and verify the pipeline resizes without crashing.

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32

### test4 — Verify DeviceDiscoveryModule is running and has discovered at least one peer.

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32
