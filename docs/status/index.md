# Status — 2026-05-07 11:36

## Deploy summary

| Device | Type | Build | Flash | Run | Live | Last tested |
|--------|------|-------|-------|-----|------|-------------|
| PC (windows) | pc | — | — | — | ✅ | 2026-05-06 16:54 |
| PC (macos) | pc | ✅ | — | ✅ | ✅ | 2026-05-07 11:35 |
| MM-70BC | esp32 | ✅ | ✅ | ✅ | ✅ | 2026-05-06 23:00 |
| MM-ESP32 | esp32 | ✅ | ✅ | ✅ | ✅ | 2026-05-06 23:01 |

## Test results

| Device | Type | Unit Tests | Live Tests | Mem Free (KB) | FPS |
|--------|------|-----------|-----------|---------------|-----|
| PC (windows) | pc | ✅ 401/401 | [✅ 13/13](live-results-pc-windows.md) | — | 16,424 |
| PC (macos) | pc | ✅ 401/401 | [✅ 15/15](live-results-pc-macos.md) | 36708 | 120,077 |
| MM-ESP32 | esp32 | ✅ 401/401 | [❌ 12/15](live-results-esp32dev.md) | 110 | 254 |
| MM-70BC | esp32 | ✅ 401/401 | [✅ 15/15](live-results-esp32s3_n16r8.md) | 193 | 380 |

> \* stale — result from last-good run

## Detail pages

- [test-results.md](test-results.md) — full unit test breakdown by test file and complexity level
- [live-results.md](live-results.md) — live test index: links to per-platform results
- [live-results-esp32dev.md](live-results-esp32dev.md) — live test run against MM-ESP32
- [live-results-esp32s3_n16r8.md](live-results-esp32s3_n16r8.md) — live test run against MM-70BC
- [live-results-pc-macos.md](live-results-pc-macos.md) — live test run against PC (macos)
- [live-results-pc-windows.md](live-results-pc-windows.md) — live test run against PC (windows)
