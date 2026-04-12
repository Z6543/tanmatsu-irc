#include "irc_theme.h"
#include "esp_log.h"
#include "nvs_flash.h"

static const char* TAG = "irc-theme";

static const char* theme_names[THEME_COUNT] = {
    "Dark",
    "Light",
    "Commodore 64",
    "Cyberpunk",
};

static const irc_theme_t themes[THEME_COUNT] = {
    [THEME_DARK] =
        {
            .screen_bg      = 0x1a1a2e,
            .text           = 0xE0E0E0,
            .text_secondary = 0x999999,
            .accent         = 0x2196F3,
            .input_bg       = 0x2a2a3e,
            .input_border   = 0x555555,
            .status_bg      = 0x333333,
            .status_text    = 0xFFFFFF,
            .server_bg      = 0x1a1a2e,
            .server_text    = 0x88CCFF,
            .hint_bg        = 0x222222,
            .hint_text      = 0x999999,
            .msg_border     = 0x555555,
            .button_bg      = 0x2196F3,
            .button_text    = 0xFFFFFF,
            .tab_bg         = 0x333344,
            .tab_checked    = 0x2196F3,
        },
    [THEME_LIGHT] =
        {
            .screen_bg      = 0xF0F0F0,
            .text           = 0x212121,
            .text_secondary = 0x666666,
            .accent         = 0x1976D2,
            .input_bg       = 0xFFFFFF,
            .input_border   = 0xBDBDBD,
            .status_bg      = 0xE0E0E0,
            .status_text    = 0x212121,
            .server_bg      = 0xE8F0FE,
            .server_text    = 0x1565C0,
            .hint_bg        = 0xE0E0E0,
            .hint_text      = 0x555555,
            .msg_border     = 0xBDBDBD,
            .button_bg      = 0x1976D2,
            .button_text    = 0xFFFFFF,
            .tab_bg         = 0xD0D0D0,
            .tab_checked    = 0x1976D2,
        },
    [THEME_C64] =
        {
            .screen_bg      = 0x40318D,
            .text           = 0xA0A0FF,
            .text_secondary = 0x7B71D5,
            .accent         = 0x7B71D5,
            .input_bg       = 0x40318D,
            .input_border   = 0x7B71D5,
            .status_bg      = 0x7B71D5,
            .status_text    = 0xFFFFFF,
            .server_bg      = 0x30216D,
            .server_text    = 0xA0A0FF,
            .hint_bg        = 0x30216D,
            .hint_text      = 0x7B71D5,
            .msg_border     = 0x7B71D5,
            .button_bg      = 0x7B71D5,
            .button_text    = 0xFFFFFF,
            .tab_bg         = 0x30216D,
            .tab_checked    = 0x7B71D5,
        },
    [THEME_CYBERPUNK] =
        {
            .screen_bg      = 0x0D0D0D,
            .text           = 0x00FF41,
            .text_secondary = 0x00AA30,
            .accent         = 0xFF00FF,
            .input_bg       = 0x1a0a1a,
            .input_border   = 0xFF00FF,
            .status_bg      = 0x1a001a,
            .status_text    = 0xFF00FF,
            .server_bg      = 0x001500,
            .server_text    = 0x00FF41,
            .hint_bg        = 0x0D0D0D,
            .hint_text      = 0x00AA30,
            .msg_border     = 0xFF00FF,
            .button_bg      = 0xFF00FF,
            .button_text    = 0x0D0D0D,
            .tab_bg         = 0x1a0a1a,
            .tab_checked    = 0xFF00FF,
        },
};

const char* irc_theme_name(irc_theme_id_t id) {
    if (id >= THEME_COUNT) return "Unknown";
    return theme_names[id];
}

const irc_theme_t* irc_theme_get(irc_theme_id_t id) {
    if (id >= THEME_COUNT) id = THEME_DARK;
    return &themes[id];
}

irc_theme_id_t irc_theme_load(void) {
    nvs_handle_t nvs;
    esp_err_t    err = nvs_open("irc", NVS_READONLY, &nvs);
    if (err != ESP_OK) return THEME_DARK;

    uint8_t val = 0;
    nvs_get_u8(nvs, "theme", &val);
    nvs_close(nvs);

    if (val >= THEME_COUNT) val = 0;
    ESP_LOGI(TAG, "Loaded theme: %s", theme_names[val]);
    return (irc_theme_id_t)val;
}

void irc_theme_save(irc_theme_id_t id) {
    nvs_handle_t nvs;
    esp_err_t    err = nvs_open("irc", NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open NVS: %s", esp_err_to_name(err));
        return;
    }
    nvs_set_u8(nvs, "theme", (uint8_t)id);
    nvs_commit(nvs);
    nvs_close(nvs);
    ESP_LOGI(TAG, "Saved theme: %s", theme_names[id]);
}
