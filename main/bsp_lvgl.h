// SPDX-FileCopyrightText: 2025 Orange-Murker
// SPDX-License-Identifier: MIT

#pragma once

#include "display/lv_display.h"
#include "esp_lcd_types.h"
#include "hal/lcd_types.h"
#include "misc/lv_types.h"

void          lvgl_lock(void);
void          lvgl_unlock(void);
lv_display_t* lvgl_get_display(void);

// Initialise LVGL display, buffers, and tick timer. Does NOT start the LVGL task —
// register any input devices first, then call lvgl_start_task().
void lvgl_init(int32_t hres, int32_t vres, lcd_color_rgb_pixel_format_t colour_fmt,
               esp_lcd_panel_handle_t lcd_panel_handle, esp_lcd_panel_io_handle_t lcd_panel_io_handle);

// Start the LVGL task. Must be called after lvgl_init() and after all input devices are registered.
void lvgl_start_task(void);

lv_display_rotation_t lvgl_get_default_rotation(void);
lv_display_rotation_t lvgl_rotation_relative_to_default(lv_display_rotation_t rotation);
