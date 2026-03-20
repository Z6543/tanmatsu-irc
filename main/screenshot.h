#pragma once

#include "lvgl.h"

// Save a PPM screenshot of the active screen to /sd/
// Must be called with the LVGL lock held.
void screenshot_save(void);
