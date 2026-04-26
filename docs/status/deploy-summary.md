# Deploy Summary — 2026-04-26 15:03

| Device | Type | Build | Flash | Run | Live |
|---|---|---|---|---|---|
| PC | pc | ✅ | — | ✅ | ✅ |
| MM-70BC | esp32 | ✅ | ✅ | ✅ | ✅ |
| MM-ESP32 | esp32 | ✅ | ✅ | ✅ | ✅ |

## Unit Tests

✅ **347/347 passed** — see [full test-results](test-results.md)

| Level | Count |
|-------|-------|
| `smoke` | 13 |
| `format` | 36 |
| `behavioral` | 269 |
| `integration` | 29 |

## Live System Tests

| Level | Tests | Description |
|-------|-------|-------------|
| `format` | 1 | presence / format checks |
| `behavioral` | 2 | single-device behavior |
| `integration` | 4 | multi-module or cross-device pipeline |

> See [Testing standards](../developer-guide/standards.md#test-complexity) for the full classification guide.

### test0 — `format` — Verify infrastructure modules (network, system status) are present; add any that are missing.

❌ **1/3 devices passed**

- ✅ PC
- ❌ MM-70BC (last ✅ 2026-04-24T17:11:08)
- ❌ MM-ESP32 (last ✅ 2026-04-24T17:11:16)

### test1 — `integration` — Build a Ripples pipeline from scratch: DriverLayer + GridLayout + EffectsLayer + RipplesEffectModule.

❌ **1/3 devices passed**

- ✅ PC
- ❌ MM-70BC (last ✅ 2026-04-24T17:11:08)
- ❌ MM-ESP32 (last ✅ 2026-04-24T17:11:16)

### test2 — `integration` — Add a second EffectsLayer (LinesEffectModule) and verify both effects run simultaneously.

❌ **1/3 devices passed**

- ✅ PC
- ❌ MM-70BC (last ✅ 2026-04-24T17:11:08)
- ❌ MM-ESP32 (last ✅ 2026-04-24T17:11:16)

### test3 — `behavioral` — Change GridLayout depth then width and verify the pipeline resizes without crashing.

❌ **1/3 devices passed**

- ✅ PC
- ❌ MM-70BC (last ✅ 2026-04-24T17:11:08)
- ❌ MM-ESP32 (last ✅ 2026-04-24T17:11:16)

### test4 — `integration` — Verify DeviceDiscoveryModule is running and has discovered at least one peer.

❌ **1/3 devices passed**

- ✅ PC
- ❌ MM-70BC (last ✅ 2026-04-24T17:11:08)
- ❌ MM-ESP32 (last ✅ 2026-04-24T17:11:16)

### test5 — `integration` — Art-Net loopback: ArtNetOut on sender DriverLayer, ArtNetIn on receiver EffectsLayer; verify packets_rx > 0.

❌ **1/3 devices passed**

- ✅ PC
- ❌ MM-70BC (last ✅ 2026-04-24T17:11:08)
- ❌ MM-ESP32 (last ✅ 2026-04-24T17:11:16)

### test6 — `smoke` — GET / returns 200 with gzip-encoded HTML body (frontend bundle embedded in firmware).

❌ **1/3 devices passed**

- ✅ PC
- ❌ MM-70BC (last ✅ 2026-04-24T17:11:08)
- ❌ MM-ESP32 (last ✅ 2026-04-24T17:11:16)

### test7 — `behavioral` — Two GridLayouts side by side under one DriverLayer: combined extent 8x2, driver fps > 0.

❌ **1/3 devices passed**

- ✅ PC
- ❌ MM-70BC (last ✅ 2026-04-24T17:11:08)
- ❌ MM-ESP32 (last ✅ 2026-04-24T17:11:16)
