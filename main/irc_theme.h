#pragma once

#include <stdint.h>
#include "lvgl.h"

typedef enum {
    THEME_DARK = 0,
    THEME_LIGHT,
    THEME_C64,
    THEME_CYBERPUNK,
    THEME_COUNT,
} irc_theme_id_t;

typedef struct {
    uint32_t screen_bg;
    uint32_t text;
    uint32_t text_secondary;
    uint32_t accent;
    uint32_t input_bg;
    uint32_t input_border;
    uint32_t status_bg;
    uint32_t status_text;
    uint32_t server_bg;
    uint32_t server_text;
    uint32_t hint_bg;
    uint32_t hint_text;
    uint32_t msg_border;
    uint32_t button_bg;
    uint32_t button_text;
    uint32_t tab_bg;
    uint32_t tab_checked;
} irc_theme_t;

const char*        irc_theme_name(irc_theme_id_t id);
const irc_theme_t* irc_theme_get(irc_theme_id_t id);
irc_theme_id_t     irc_theme_load(void);
void               irc_theme_save(irc_theme_id_t id);
