# Release 8 — ESP32-P4 and New Platform Targets

> **Theme:** Release 8 adds ESP32-P4 as a supported target, evaluates the Pixel Processing Accelerator (PPA) for hardware-accelerated blending in `DriverLayer`, and lays the groundwork for additional platform targets.

---

## Release Overview

### What was delivered in Release 7 — build on this

| Strength | Notes |
|----------|-------|
| OTA firmware update | `FirmwareUpdateModule`: file upload + GitHub releases tab; `POST /api/firmware` |
| CI release pipeline | Tagged releases + nightly pre-release with firmware assets on GitHub |
| Windows support | Native `.exe` build; `projectMM-pc-windows.zip` in CI artifacts |
| Scenario baselines | Hardware `--update-baseline` run; `"extends"` inheritance; wired into `all.py` |
| Static RAM hardening | Per-device `LOG_RING_SIZE`; WiFi buffer tuning; dual `check_alloc` guard |
| Log frontend panel | WS push of ring buffer entries; collapsible log UI |

### What Release 8 addresses

| Problem | Sprint |
|---------|--------|
| ESP32-P4 not yet targeted | Sprint 1 (ESP32-P4 target: `[env:esp32p4]`, CI job, PSRAM and PPA evaluation) |

---

## Sprints

| Sprint | Goal |
|--------|------|
| [Sprint 1](#sprint-1) | ESP32-P4 target: `[env:esp32p4]`, P4 CI job, PSRAM and PPA evaluation |

---

## Sprint 1 — ESP32-P4 Target {#sprint-1}

> **Scope:** Add `[env:esp32p4]` PlatformIO environment; verify PSRAM init and PPA availability; evaluate PPA-accelerated blending in `DriverLayer`.

**Deferred from:** Release 5 original scope (listed as "rough ideas" sprint); moved from Release 7 Sprint 4.

### Planned scope

- New `[env:esp32p4]` in `platformio.ini` with correct board, flash, and PSRAM flags.
- CI job: ESP32-P4 compile check (no flash in CI). Add `scripts/list_pio_envs.py` + `deploy/build.py --all-envs` to avoid three copies of the same ESP32 job in CI.
- PPA evaluation: benchmark `DriverLayer` blend with and without Pixel Processing Accelerator; document results.
- If PPA benefit is significant: `pal::ppa_blend()` abstraction; fall back to software blend on other targets.

---

## Release 8 Backlog

All items consolidated into the [cross-release backlog](index.md#backlog).
