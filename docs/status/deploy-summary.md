# Deploy Summary — 2026-04-20 11:52

| Device | Type | Build | Flash | Run | Live |
|---|---|---|---|---|---|
| PC | pc | ✅ | — | ✅ | ✅ |
| MM-70BC | esp32 | ✅ | ✅ | ✅ | ✅ |
| MM-ESP32 | esp32 | ✅ | ✅ | ✅ | ✅ |

## Unit Tests

✅ **205/205 passed**

## Live System Tests

### test0 — Verify infrastructure modules (network, system status) are present; add any that are missing.

✅ **3/3 devices passed**

- ✅ esp32dev-MM-C1BC
- ✅ esp32s3_n16r8-MM-70BC
- ✅ pc

### test1 — Build a Ripples pipeline from scratch: DriverLayer + GridLayout + EffectsLayer + RipplesEffectModule.

✅ **3/3 devices passed**

- ✅ esp32dev-MM-C1BC
- ✅ esp32s3_n16r8-MM-70BC
- ✅ pc

### test2 — Add a second EffectsLayer (LinesEffectModule) and verify both effects run simultaneously.

✅ **3/3 devices passed**

- ✅ esp32dev-MM-C1BC
- ✅ esp32s3_n16r8-MM-70BC
- ✅ pc

### test3 — Change GridLayout depth then width and verify the pipeline resizes without crashing.

✅ **3/3 devices passed**

- ✅ esp32dev-MM-C1BC
- ✅ esp32s3_n16r8-MM-70BC
- ✅ pc
