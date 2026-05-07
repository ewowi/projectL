# Live Test Results

**15 tests | 11 passed | 4 failed**, *2026-05-08 00:07*

Platform: ? (http://192.168.8.107:80), version 

## Summary

| Test | Description | Level | Result | Checks |
|------|-------------|-------|--------|--------|
| test0 | Verify infrastructure modules (network, system status) are present; add any that are missing. | `format` | ✅ PASS | 5/5 |
| test1 | Build a Ripples pipeline from scratch: DriverLayer + GridLayout + EffectsLayer + RipplesEffectModule. | `integration` | ✅ PASS | 18/18 |
| test2 | Add a second EffectsLayer (LinesEffectModule) and verify both effects run simultaneously. | `integration` | ✅ PASS | 8/8 |
| test3 | Change GridLayout depth then width and verify the pipeline resizes without crashing. | `behavioral` | ✅ PASS | 10/10 |
| test4 | Verify DeviceDiscoveryModule is running and has discovered at least one peer. | `integration` | ✅ PASS | 3/3 |
| test5 | Art-Net loopback: ArtNetOut on sender DriverLayer, ArtNetIn on receiver EffectsLayer; verify packets_rx > 0. | `integration` | ✅ PASS | 10/10 |
| test6 | GET / returns 200 with gzip-encoded HTML body (frontend bundle embedded in firmware). | `smoke` | ✅ PASS | 4/4 |
| test7 | Two GridLayouts side by side under one DriverLayer: combined extent 8x2, driver ms_per_tick > 0. | `behavioral` | ✅ PASS | 23/23 |
| scenario_base_pipeline_32x32 | Scenario replay: base-pipeline-32x32 | `behavioral` | ✅ PASS | 11/11 |
| scenario_base_pipeline_64x64 | Scenario replay: base-pipeline-64x64 | `behavioral` | ✅ PASS | 13/13 |
| scenario_base_pipeline_speed | Scenario replay: base-pipeline-speed | `behavioral` | ✅ PASS | 12/12 |
| scenario_base_pipeline | Scenario replay: base-pipeline | `behavioral` | ❌ FAIL | 4/10 |
| scenario_four_layers | Scenario replay: four-layers | `behavioral` | ❌ FAIL | 0/15 |
| scenario_two_layers | Scenario replay: two-layers | `behavioral` | ❌ FAIL | 0/11 |
| scenario_xmas_tree_3d | Scenario replay: xmas-tree-3d | `behavioral` | ❌ FAIL | 0/9 |

## Scenarios

Scenarios are replayed via REST against a live server. Steps marked `measure` wait 1+ s for the scheduler window and collect fps and heap from the API.

> On PC, fps and heap show as `n/a` (sub-µs per tick, below float precision; `pal::free_heap_kb()` returns 0). Meaningful numbers come from ESP32 runs.

| Scenario | Step | fps | heap free (KB) |
|----------|------|-----|----------------|
| base-pipeline-32x32 | add-ripples | 298 | 185 |
| base-pipeline-32x32 | resize-32h | 466 | 191 |
| base-pipeline-64x64 | add-ripples | 313 | 196 |
| base-pipeline-64x64 | resize-32h | 436 | 192 |
| base-pipeline-64x64 | resize-64h | 100 | 196 |
| base-pipeline-speed | add-ripples | 150 | 200 |
| base-pipeline-speed | speed-slow | 139 | 199 |
| base-pipeline-speed | speed-default | 138 | 199 |
| base-pipeline-speed | speed-fast | 101 | 199 |
| base-pipeline | add-status | n/a | n/a |
| base-pipeline | add-driver | n/a | n/a |
| base-pipeline | add-ripples | n/a | n/a |
| base-pipeline | set-speed | n/a | n/a |
| four-layers | add-ripples | n/a | n/a |
| four-layers | add-lines | n/a | n/a |
| four-layers | add-gameoflife | n/a | n/a |
| four-layers | add-noise | n/a | n/a |
| two-layers | add-ripples | n/a | n/a |
| two-layers | add-lines | n/a | n/a |
| xmas-tree-3d | add-ripples | n/a | n/a |

## Failures

### scenario_base_pipeline

- ❌ add-driver: addModule DriverLayer/driver1 — <urlopen error timed out>
- ❌ add-grid: addModule GridLayout/grid1 — <urlopen error timed out>
- ❌ add-preview: addModule PreviewModule/preview1 — <urlopen error timed out>
- ❌ add-effects: addModule EffectsLayer/effects1 — <urlopen error [Errno 64] Host is down>
- ❌ add-ripples: addModule RipplesEffectModule/ripples1 — <urlopen error [Errno 64] Host is down>
- ❌ set-speed: setControl ripples1.speed=75 — <urlopen error [Errno 64] Host is down>

### scenario_four_layers

- ❌ add-network: addModule NetworkModule/network1 — <urlopen error [Errno 64] Host is down>
- ❌ add-sta: addModule WifiStaModule/sta1 — <urlopen error [Errno 64] Host is down>
- ❌ add-ap: addModule WifiApModule/ap1 — <urlopen error [Errno 64] Host is down>
- ❌ add-status: addModule SystemStatusModule/sysinfo1 — <urlopen error [Errno 64] Host is down>
- ❌ add-driver: addModule DriverLayer/driver1 — <urlopen error [Errno 64] Host is down>
- ❌ add-grid: addModule GridLayout/grid1 — <urlopen error [Errno 64] Host is down>
- ❌ add-preview: addModule PreviewModule/preview1 — <urlopen error [Errno 64] Host is down>
- ❌ add-effects1: addModule EffectsLayer/effects1 — <urlopen error [Errno 64] Host is down>
- ❌ add-ripples: addModule RipplesEffectModule/ripples1 — <urlopen error [Errno 64] Host is down>
- ❌ add-effects2: addModule EffectsLayer/effects2 — <urlopen error [Errno 64] Host is down>
- ❌ add-lines: addModule LinesEffectModule/lines1 — <urlopen error [Errno 64] Host is down>
- ❌ add-effects3: addModule EffectsLayer/effects3 — <urlopen error [Errno 64] Host is down>
- ❌ add-gameoflife: addModule GameOfLifeEffect/gol1 — <urlopen error timed out>
- ❌ add-effects4: addModule EffectsLayer/effects4 — <urlopen error [Errno 64] Host is down>
- ❌ add-noise: addModule NoiseEffect2D/noise1 — <urlopen error [Errno 64] Host is down>

### scenario_two_layers

- ❌ add-network: addModule NetworkModule/network1 — <urlopen error [Errno 64] Host is down>
- ❌ add-sta: addModule WifiStaModule/sta1 — <urlopen error [Errno 64] Host is down>
- ❌ add-ap: addModule WifiApModule/ap1 — <urlopen error [Errno 64] Host is down>
- ❌ add-status: addModule SystemStatusModule/sysinfo1 — <urlopen error [Errno 64] Host is down>
- ❌ add-driver: addModule DriverLayer/driver1 — <urlopen error [Errno 64] Host is down>
- ❌ add-grid: addModule GridLayout/grid1 — <urlopen error [Errno 64] Host is down>
- ❌ add-preview: addModule PreviewModule/preview1 — <urlopen error [Errno 64] Host is down>
- ❌ add-effects1: addModule EffectsLayer/effects1 — <urlopen error [Errno 64] Host is down>
- ❌ add-ripples: addModule RipplesEffectModule/ripples1 — <urlopen error [Errno 64] Host is down>
- ❌ add-effects2: addModule EffectsLayer/effects2 — <urlopen error [Errno 64] Host is down>
- ❌ add-lines: addModule LinesEffectModule/lines1 — <urlopen error [Errno 64] Host is down>

### scenario_xmas_tree_3d

- ❌ add-network: addModule NetworkModule/network1 — <urlopen error [Errno 64] Host is down>
- ❌ add-sta: addModule WifiStaModule/sta1 — <urlopen error [Errno 64] Host is down>
- ❌ add-ap: addModule WifiApModule/ap1 — <urlopen error [Errno 64] Host is down>
- ❌ add-status: addModule SystemStatusModule/sysinfo1 — <urlopen error [Errno 64] Host is down>
- ❌ add-driver: addModule DriverLayer/driver1 — <urlopen error [Errno 64] Host is down>
- ❌ add-tree: addModule XmasTreeLayout/tree1 — <urlopen error [Errno 64] Host is down>
- ❌ add-preview: addModule PreviewModule/preview1 — <urlopen error timed out>
- ❌ add-effects: addModule EffectsLayer/effects1 — <urlopen error [Errno 64] Host is down>
- ❌ add-ripples: addModule RipplesEffectModule/ripples1 — <urlopen error [Errno 64] Host is down>

