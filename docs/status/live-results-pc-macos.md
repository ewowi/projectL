# Live Test Results — 2026-04-30 11:37

❌ **14/15 tests pass on all devices**

| Test | Description | Level | PC (macos) |
|------|-------------|-------|---|
| test0 | Verify infrastructure modules (network, system status) are present; add any that are missing. | `format` | ✅ |
| test1 | Build a Ripples pipeline from scratch: DriverLayer + GridLayout + EffectsLayer + RipplesEffectModule. | `integration` | ✅ |
| test2 | Add a second EffectsLayer (LinesEffectModule) and verify both effects run simultaneously. | `integration` | ✅ |
| test3 | Change GridLayout depth then width and verify the pipeline resizes without crashing. | `behavioral` | ✅ |
| test4 | Verify DeviceDiscoveryModule is running and has discovered at least one peer. | `integration` | ❌ |
| test5 | Art-Net loopback: ArtNetOut on sender DriverLayer, ArtNetIn on receiver EffectsLayer; verify packets_rx > 0. | `integration` | ✅ |
| test6 | GET / returns 200 with gzip-encoded HTML body (frontend bundle embedded in firmware). | `smoke` | ✅ |
| test7 | Two GridLayouts side by side under one DriverLayer: combined extent 8x2, driver ms_per_tick > 0. | `behavioral` | ✅ |
| scenario_base_pipeline_32x32 | Scenario replay: base-pipeline-32x32 | `behavioral` | ✅ |
| scenario_base_pipeline_64x64 | Scenario replay: base-pipeline-64x64 | `behavioral` | ✅ |
| scenario_base_pipeline_speed | Scenario replay: base-pipeline-speed | `behavioral` | ✅ |
| scenario_base_pipeline | Scenario replay: base-pipeline | `behavioral` | ✅ |
| scenario_four_layers | Scenario replay: four-layers | `behavioral` | ✅ |
| scenario_two_layers | Scenario replay: two-layers | `behavioral` | ✅ |
| scenario_xmas_tree_3d | Scenario replay: xmas-tree-3d | `behavioral` | ✅ |

## Failures

### PC (macos)

- ❌ **test4**: Verify DeviceDiscoveryModule is running and has discovered at least one peer.
  - at least 1 peer discovered (devices=0) — devices=0 — expected ≥1 (both PC and ESP32 must be running)

