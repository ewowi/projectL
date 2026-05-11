# Overview — 2026-05-11 11:13

## Deploy summary

| Device | Type | Build | Flash | Run | Live | Last tested |
|--------|------|-------|-------|-----|------|-------------|
| PC (windows) | pc | — | — | — | — | 2026-05-11 10:57 |
| PC (macos) | pc | ✅ | — | ✅ | ✅ | 2026-05-11 10:57 |
| MM-70BC | esp32 | ✅ | ✅ | ✅ | ❌ | 2026-05-11 10:57 |
| MM-C1BC | esp32 | ✅ | ✅ | ❌ | ❌ | 2026-05-11 11:13 |

## Test results

| Device | Type | Unit Tests | Live Tests | Mem Free (KB) | FPS |
|--------|------|-----------|-----------|---------------|-----|
| PC (macos) | pc | ✅ 406/406 | [✅ 16/16](live-pc-macos.md) | 28452 | 141,044 |
| MM-C1BC | esp32 | ✅ 406/406 | [❌ 1/16](live-esp32dev.md) | — | — |
| MM-3C24 | esp32 | ✅ 406/406 | [❌ 15/16](live-esp32s3_n16r8.md) | 200 | 375 |
| PC (windows) | pc | ✅ 406/406 | — | — | — |

> \* stale — result from last-good run

## Detail pages

- [test-results.md](test-results.md) — full unit test breakdown by test file and complexity level
- [live-esp32dev.md](live-esp32dev.md) — live test run against MM-C1BC
- [live-esp32s3_n16r8.md](live-esp32s3_n16r8.md) — live test run against MM-3C24
- [live-pc-macos.md](live-pc-macos.md) — live test run against PC (macos)
- [live-pc-windows.md](live-pc-windows.md) — live test run against pc-windows
