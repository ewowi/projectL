# Overview — 2026-05-08 00:07

## Deploy summary

| Device | Type | Build | Flash | Run | Live | Last tested |
|--------|------|-------|-------|-----|------|-------------|
| PC (windows) | pc | — | — | — | — | 2026-05-07 22:01 |
| PC (macos) | pc | ✅ | — | ✅ | ✅ | 2026-05-07 23:59 |
| MM-70BC | esp32 | ✅ | ✅ | ✅ | ❌ | 2026-05-08 00:07 |
| MM-3C24 | esp32 | ✅ | ✅ | ✅ | ❌ | 2026-05-08 00:07 |
| MM-ESP32 | esp32 | ✅ | ❌ | ❌ | ❌ | 2026-05-07 22:19 |

## Test results

| Device | Type | Unit Tests | Live Tests | Mem Free (KB) | FPS |
|--------|------|-----------|-----------|---------------|-----|
| PC (macos) | pc | ✅ 401/401 | [✅ 15/15](live-pc-macos.md) | 32612 | 121,433 |
| MM-ESP32 | esp32 | ✅ 401/401 | [❌ 12/15](live-esp32dev.md) | 68 | 254 |
| MM-3C24 | esp32 | ✅ 401/401 | [❌ 11/15](live-esp32s3_n16r8.md) | 199 | 101 |
| PC (windows) | pc | ✅ 401/401 | — | — | — |

> \* stale — result from last-good run

## Detail pages

- [test-results.md](test-results.md) — full unit test breakdown by test file and complexity level
- [live-esp32dev.md](live-esp32dev.md) — live test run against MM-ESP32
- [live-esp32s3_n16r8.md](live-esp32s3_n16r8.md) — live test run against MM-3C24
- [live-pc-macos.md](live-pc-macos.md) — live test run against PC (macos)
- [live-pc-windows.md](live-pc-windows.md) — live test run against pc-windows
