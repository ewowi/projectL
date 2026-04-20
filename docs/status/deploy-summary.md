# Deploy Summary — 2026-04-20 22:37

| Device | Type | Build | Flash | Run | Live |
|---|---|---|---|---|---|
| PC | pc | ✅ | — | ✅ | ✅ |
| MM-70BC | esp32 | ✅ | ✅ | ✅ | ✅ |
| MM-ESP32 | esp32 | ✅ | ❌ | ❌ | ❌ |

## Unit Tests

✅ **205/205 passed**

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
