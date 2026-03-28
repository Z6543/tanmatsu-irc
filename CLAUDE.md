# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

IRC client application for the **Tanmatsu** (Konsool) badge, built on ESP-IDF v5.5.1 targeting the ESP32-P4. Uses LVGL for the UI and the badge BSP (`badge-bsp`) for hardware abstraction (display, input, coprocessor). WiFi is provided via a coprocessor using `tanmatsu-wifi` / `esp-hosted`.

## Build Commands

All builds go through the Makefile. ESP-IDF must be installed at `/SSD/tanmatsu/esp-idf`.

```bash
make build                    # Build for tanmatsu (default)
make build DEVICE=mch2022     # Build for mch2022 (ESP32)
make flash                    # Build + flash (PORT=/dev/ttyACM0)
make monitor                  # Serial monitor
make flashmonitor             # Build + flash + monitor
make menuconfig               # Open sdkconfig menu
make format                   # clang-format all files in main/
make clean                    # Remove build artifacts
make prepare                  # Clone and install ESP-IDF SDK
```

The `DEVICE` variable selects the target: `tanmatsu` (esp32p4) or `mch2022` (esp32). Per-device sdkconfig fragments live in `sdkconfigs/{general,tanmatsu,mch2022}`, and the generated sdkconfig is written to `sdkconfig_<device>`.

## Architecture

All application code lives in `main/`. The `managed_components/` directory contains ESP-IDF component dependencies (managed by `idf_component.yml`) — do not edit these.

### Module structure

| File | Role |
|------|------|
| `main.c` | Entry point (`app_main`). Initializes BSP, display, LVGL, WiFi, then shows settings menu. |
| `bsp_lvgl.c/h` | LVGL display/input driver bridge to BSP. Provides `lvgl_lock()`/`lvgl_unlock()` for thread-safe LVGL access. |
| `irc_client.c/h` | TCP/TLS IRC protocol implementation. Runs in its own FreeRTOS task. Delivers events via `irc_event_cb_t` callback. |
| `irc_menu.c/h` | Settings menu screen (server, port, TLS, nick, channel). Fires `irc_menu_connect_cb_t` on connect. |
| `irc_ui.c/h` | Multi-channel chat UI. Tab bar for channels, message list, text input. |
| `irc_settings.c/h` | NVS persistence for `irc_config_t`. |
| `sdcard.c/h` | SD card mount (FAT filesystem). |

### Key patterns

- **LVGL thread safety**: All LVGL API calls outside the LVGL task must be wrapped in `lvgl_lock()` / `lvgl_unlock()`.
- **Screen transitions**: Screens are created with `lv_obj_create(NULL)`, populated, then loaded with `lv_screen_load()`. The default input group is cleared and re-populated on each transition.
- **IRC connection flow**: `irc_menu` -> `do_connect()` copies config -> `lv_async_call()` switches to chat screen -> `connect_task` (FreeRTOS task) runs `irc_client_start()`.
- **Event-driven IRC**: `irc_client` calls the event callback from its own task; the callback updates the UI (which requires `lvgl_lock`).

## Formatting

Uses clang-format (Google base style, 4-space indent, 120-column limit). Run `make format` before committing.
