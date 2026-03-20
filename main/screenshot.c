#include "screenshot.h"
#include "sdcard.h"
#include "esp_log.h"
#include "lvgl.h"

#include <stdio.h>
#include <time.h>

static const char* TAG = "screenshot";

void screenshot_save(void) {
    if (!sdcard_is_mounted()) {
        ESP_LOGW(TAG, "SD card not mounted, cannot save screenshot");
        return;
    }

    lv_obj_t* screen = lv_screen_active();
    if (!screen) {
        ESP_LOGE(TAG, "No active screen");
        return;
    }

    lv_draw_buf_t* buf = lv_snapshot_take(screen, LV_COLOR_FORMAT_RGB888);
    if (!buf) {
        ESP_LOGE(TAG, "Snapshot failed");
        return;
    }

    time_t t = time(NULL);
    struct tm* tm_info = localtime(&t);
    char filename[64];
    snprintf(filename, sizeof(filename),
             "/sd/irc-%04d%02d%02d%02d%02d%02d.ppm",
             tm_info->tm_year + 1900, tm_info->tm_mon + 1,
             tm_info->tm_mday, tm_info->tm_hour,
             tm_info->tm_min, tm_info->tm_sec);

    uint32_t w = buf->header.w;
    uint32_t h = buf->header.h;
    uint32_t stride = buf->header.stride;
    uint8_t* data = buf->data;

    FILE* f = fopen(filename, "wb");
    if (!f) {
        ESP_LOGE(TAG, "Cannot open %s for writing", filename);
        lv_draw_buf_destroy(buf);
        return;
    }

    fprintf(f, "P6\n%lu %lu\n255\n", (unsigned long)w, (unsigned long)h);

    for (uint32_t y = 0; y < h; y++) {
        uint8_t* row = data + y * stride;
        for (uint32_t x = 0; x < w; x++) {
            uint8_t* px = row + x * 3;
            // LVGL RGB888 is stored as B, G, R
            fputc(px[2], f);  // R
            fputc(px[1], f);  // G
            fputc(px[0], f);  // B
        }
    }

    fclose(f);
    lv_draw_buf_destroy(buf);
    ESP_LOGI(TAG, "Screenshot saved: %s", filename);
}
