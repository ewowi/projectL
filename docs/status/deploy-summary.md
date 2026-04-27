# Deploy Summary — 2026-04-27 00:06

| Device | Type | Build | Flash | Run | Live |
|---|---|---|---|---|---|
| PC | pc | ✅ | — | ✅ | ✅ |
| MM-70BC | esp32 | ✅ | ✅ | ✅ | ✅ |
| MM-ESP32 | esp32 | ✅ | ✅ | ❌ | ❌ |

## Unit Tests

✅ **357/357 passed** — see [full test-results](test-results.md)

| Level | Count |
|-------|-------|
| `smoke` | 13 |
| `format` | 36 |
| `behavioral` | 278 |
| `integration` | 30 |

## Live System Tests

| Level | Tests | Description |
|-------|-------|-------------|
| `format` | 1 | presence / format checks |
| `behavioral` | 7 | single-device behavior |
| `integration` | 4 | multi-module or cross-device pipeline |

> See [Testing standards](../developer-guide/standards.md#test-complexity) for the full classification guide.

### test0 — `format` — Verify infrastructure modules (network, system status) are present; add any that are missing.

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32 (last ✅ 2026-04-26T23:04:00)

### test1 — `integration` — Build a Ripples pipeline from scratch: DriverLayer + GridLayout + EffectsLayer + RipplesEffectModule.

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32 (last ✅ 2026-04-26T23:04:00)

### test2 — `integration` — Add a second EffectsLayer (LinesEffectModule) and verify both effects run simultaneously.

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32 (last ✅ 2026-04-26T23:04:00)

### test3 — `behavioral` — Change GridLayout depth then width and verify the pipeline resizes without crashing.

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32 (last ✅ 2026-04-26T23:04:00)

### test4 — `integration` — Verify DeviceDiscoveryModule is running and has discovered at least one peer.

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32 (last ✅ 2026-04-26T23:04:00)

### test5 — `integration` — Art-Net loopback: ArtNetOut on sender DriverLayer, ArtNetIn on receiver EffectsLayer; verify packets_rx > 0.

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32 (last ✅ 2026-04-26T23:04:00)

### test6 — `smoke` — GET / returns 200 with gzip-encoded HTML body (frontend bundle embedded in firmware).

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32 (last ✅ 2026-04-26T23:04:00)

### test7 — `behavioral` — Two GridLayouts side by side under one DriverLayer: combined extent 8x2, driver ms_per_tick > 0.

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32 (last ✅ 2026-04-26T23:04:00)

### scenario_base_pipeline_32x32 — `behavioral` — Scenario replay: base-pipeline-32x32

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32 (last ✅ 2026-04-26T23:04:00)

### scenario_base_pipeline_speed — `behavioral` — Scenario replay: base-pipeline-speed

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32 (last ✅ 2026-04-26T23:04:00)

### scenario_base_pipeline — `behavioral` — Scenario replay: base-pipeline

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32 (last ✅ 2026-04-26T23:04:00)

### scenario_two_layers — `behavioral` — Scenario replay: two-layers

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32 (last ✅ 2026-04-26T23:04:00)

### scenario_xmas_tree_3d — `behavioral` — Scenario replay: xmas-tree-3d

❌ **2/3 devices passed**

- ✅ PC
- ✅ MM-70BC
- ❌ MM-ESP32 (last ✅ 2026-04-26T23:04:00)
