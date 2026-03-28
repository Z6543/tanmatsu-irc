# tanmatsu-template-irc

IRC client application for the [Tanmatsu](https://nicolaielectronics.nl/tanmatsu/) badge, built on ESP-IDF v5.5.1 targeting the ESP32-P4. Uses LVGL for the UI and the badge BSP (`badge-bsp`) for hardware abstraction.

## Features

- IRC over TCP (plain) or TLS
- Multi-channel tab UI via LVGL
- WiFi via the Tanmatsu coprocessor (`esp-hosted`)
- W5500 Ethernet fallback via J4 PMOD connector
- USB HID keyboard support
- Settings persistence via NVS
- Ctrl+S screenshot to SD card

## Hardware

| Target | SoC | Notes |
|--------|-----|-------|
| `tanmatsu` | ESP32-P4 | Default |
| `mch2022` | ESP32 | MCH2022 badge |

## Prerequisites

- ESP-IDF v5.5.1 at `/SSD/tanmatsu/esp-idf` (or run `make prepare` to clone and install it)
- `clang-format` for formatting

## Cloning

```bash
git clone --recurse-submodules git@github.com:Z6543/tanmatsu-template-irc.git
```

If you already cloned without submodules:

```bash
git submodule update --init
```

## Build

```bash
make build                    # Build for tanmatsu (default)
make build DEVICE=mch2022     # Build for mch2022
make flash                    # Build + flash (PORT=/dev/ttyACM0)
make flash PORT=/dev/ttyUSB0  # Flash to a different port
make flashmonitor             # Build + flash + monitor
make monitor                  # Serial monitor only
make menuconfig               # Open sdkconfig menu
make format                   # clang-format all files in main/
make clean                    # Remove build artifacts
make prepare                  # Clone and install ESP-IDF SDK
```

Per-device sdkconfig fragments live in `sdkconfigs/{general,tanmatsu,mch2022}`. The generated sdkconfig is written to `sdkconfig_<device>`.

## Architecture

All application code lives in `main/`. `managed_components/` contains ESP-IDF component manager dependencies — do not edit these.

| File | Role |
|------|------|
| `main.c` | Entry point. Initializes BSP, display, LVGL, WiFi/Ethernet, then shows the settings menu. |
| `bsp_lvgl.c/h` | LVGL display/input driver bridge to BSP. Provides `lvgl_lock()`/`lvgl_unlock()` for thread-safe LVGL access. |
| `irc_client.c/h` | TCP/TLS IRC protocol implementation in its own FreeRTOS task. Delivers events via `irc_event_cb_t`. |
| `irc_menu.c/h` | Settings menu screen (server, port, TLS, nick, channel). |
| `irc_ui.c/h` | Multi-channel chat UI — tab bar, message list, text input. |
| `irc_settings.c/h` | NVS persistence for `irc_config_t`. |
| `sdcard.c/h` | SD card mount (FAT filesystem). |
| `usb_keyboard.c/h` | USB HID keyboard driver. |
| `screenshot.c/h` | Ctrl+S screenshot capture to SD card. |

### Components

| Component | Source | Purpose |
|-----------|--------|---------|
| `components/zh4ck-usb-keyboard` | [Z6543/zh4ck-usb-keyboard](https://github.com/Z6543/zh4ck-usb-keyboard) (submodule) | Maps BSP input events to LVGL keypad indev |
| `components/zh4ck-w5500-ethernet` | local | W5500 SPI Ethernet driver for the J4 PMOD connector |

### Key patterns

- **LVGL thread safety** — all LVGL API calls outside the LVGL task must be wrapped in `lvgl_lock()` / `lvgl_unlock()`.
- **Screen transitions** — screens are created with `lv_obj_create(NULL)`, populated, then loaded with `lv_screen_load()`. The default input group is cleared and re-populated on each transition.
- **IRC connection flow** — `irc_menu` → `do_connect()` copies config → `lv_async_call()` switches to chat screen → `connect_task` FreeRTOS task runs `irc_client_start()`.
- **Event-driven IRC** — `irc_client` calls the event callback from its own task; the callback updates the UI (requires `lvgl_lock`).
- **Network fallback** — WiFi is tried first; if unavailable, W5500 Ethernet on the PMOD connector is attempted. The app launches even with no network.

## License

[CC0-1.0](https://creativecommons.org/publicdomain/zero/1.0) / public domain.
