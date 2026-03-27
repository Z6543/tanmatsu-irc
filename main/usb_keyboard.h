#pragma once

#include "esp_err.h"

/// @brief Initialize USB host HID keyboard support
/// Starts USB host library and HID driver tasks. USB keyboards
/// connected to the USB-A port will inject input events into
/// the BSP input queue alongside the built-in keyboard.
/// @return ESP_OK on success
esp_err_t usb_keyboard_init(void);
