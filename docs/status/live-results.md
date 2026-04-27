# Live Test Results

**13 tests | 13 passed | 0 failed** — *2026-04-27 12:35*

Platform: PC (PC) (http://localhost:80) — version 1.5.0

## Summary

| Test | Level | Result | Checks |
|------|-------|--------|--------|
| test0 | `format` | ✅ PASS | 5/5 |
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
| base-pipeline-32x32 | add-ripples | 133654 | n/a |
| base-pipeline-32x32 | resize-32h | 175994 | n/a |
| base-pipeline-speed | add-ripples | 137306 | n/a |
| base-pipeline-speed | speed-slow | 138293 | n/a |
| base-pipeline-speed | speed-default | 141163 | n/a |
| base-pipeline-speed | speed-fast | 141363 | n/a |
| base-pipeline | add-status | 908265 | n/a |
| base-pipeline | add-driver | 516796 | n/a |
| base-pipeline | add-ripples | 127747 | n/a |
| base-pipeline | set-speed | 137061 | n/a |
| two-layers | add-ripples | 195465 | n/a |
| two-layers | add-lines | 128634 | n/a |
| xmas-tree-3d | add-ripples | 136968 | n/a |
