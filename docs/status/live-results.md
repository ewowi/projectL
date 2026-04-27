# Live Test Results

**13 tests | 13 passed | 0 failed** — *2026-04-27 09:30*

Platform: arduino-esp32 3.3.7 (esp32dev) (http://192.168.1.234:80) — version 1.4.0

## Summary

| Test | Level | Result | Checks |
|------|-------|--------|--------|
| test0 | `format` | ✅ PASS | 6/6 |
| test1 | `integration` | ✅ PASS | 17/17 |
| test2 | `integration` | ✅ PASS | 8/8 |
| test3 | `behavioral` | ✅ PASS | 10/10 |
| test4 | `integration` | ✅ PASS | 3/3 |
| test5 | `integration` | ✅ PASS | 10/10 |
| test6 | `smoke` | ✅ PASS | 4/4 |
| test7 | `behavioral` | ✅ PASS | 22/22 |
| scenario_base_pipeline_32x32 | `behavioral` | ✅ PASS | 11/11 |
| scenario_base_pipeline_speed | `behavioral` | ✅ PASS | 12/12 |
| scenario_base_pipeline | `behavioral` | ✅ PASS | 11/11 |
| scenario_two_layers | `behavioral` | ✅ PASS | 11/11 |
| scenario_xmas_tree_3d | `behavioral` | ✅ PASS | 9/9 |

## Scenarios

Scenarios are replayed via REST against a live server. Steps marked `measure` wait 1+ s for the scheduler window and collect fps and heap from the API.

> On PC, fps and heap show as `n/a` (sub-µs per tick, below float precision; `pal::free_heap_kb()` returns 0). Meaningful numbers come from ESP32 runs.

| Scenario | Step | fps | heap free (KB) |
|----------|------|-----|----------------|
| base-pipeline-32x32 | add-ripples | 819 | 117 |
| base-pipeline-32x32 | resize-32h | 899 | 105 |
| base-pipeline-speed | add-ripples | 2225 | 133 |
| base-pipeline-speed | speed-slow | 2282 | 128 |
| base-pipeline-speed | speed-default | 2258 | 132 |
| base-pipeline-speed | speed-fast | 1104 | 132 |
| base-pipeline | add-status | 814 | 132 |
| base-pipeline | add-driver | 817 | 132 |
| base-pipeline | add-ripples | 1650 | 135 |
| base-pipeline | set-speed | 1761 | 135 |
| two-layers | add-ripples | 2213 | 130 |
| two-layers | add-lines | 1622 | 119 |
| xmas-tree-3d | add-ripples | 832 | 128 |
