#include <stdio.h>
#include <string.h>
#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp_lvgl.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "hal/lcd_types.h"
#include "esp_vfs_fat.h"
#include "nvs_flash.h"
#include "wear_levelling.h"
#include "wifi_connection.h"
#include "wifi_remote.h"

#include "esp_event.h"
#include "esp_netif.h"
#include "ethernet.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "sdcard.h"
#include "irc_client.h"
#include "irc_menu.h"
#include "irc_ui.h"
#include "usb_keyboard.h"

static char const TAG[] = "main";

// Bridge naming mismatch between esp-hosted and tanmatsu-wifi components
extern esp_err_t hosted_sdio_reset_slave_callback(void);
int hosted_reset_slave_callback(void) {
    return (int)hosted_sdio_reset_slave_callback();
}

static esp_lcd_panel_handle_t       display_lcd_panel    = NULL;
static esp_lcd_panel_io_handle_t    display_lcd_panel_io = NULL;
static size_t                       display_h_res        = 0;
static size_t                       display_v_res        = 0;
static lcd_color_rgb_pixel_format_t display_color_format;
static lcd_rgb_data_endian_t        display_data_endian;
static QueueHandle_t                input_event_queue = NULL;

static irc_config_t active_config;

static void irc_event_handler(irc_event_t* event) {
    char buf[160];
    switch (event->type) {
        case IRC_EVENT_CONNECTED:
            ESP_LOGI(TAG, "IRC connected");
            irc_ui_set_status("Connected");
            break;
        case IRC_EVENT_DISCONNECTED:
            ESP_LOGW(TAG, "IRC disconnected");
            irc_ui_set_status("Disconnected");
            break;
        case IRC_EVENT_MESSAGE:
            irc_ui_add_message(event->channel,
                               event->nick, event->message);
            break;
        case IRC_EVENT_JOIN:
            irc_ui_add_channel(event->channel);
            snprintf(buf, sizeof(buf), "%s joined %s",
                     event->nick, event->channel);
            irc_ui_add_message(event->channel, "", buf);
            if (strcmp(event->nick,
                       irc_client_get_nickname()) == 0) {
                irc_ui_set_active_channel(event->channel);
            }
            break;
        case IRC_EVENT_PART:
            snprintf(buf, sizeof(buf), "%s left", event->nick);
            irc_ui_add_message(event->channel, "", buf);
            if (strcmp(event->nick,
                       irc_client_get_nickname()) == 0) {
                irc_ui_remove_channel(event->channel);
            }
            break;
        case IRC_EVENT_ERROR:
            ESP_LOGE(TAG, "IRC error: %s", event->message);
            irc_ui_add_server_message(event->message);
            break;
        case IRC_EVENT_SERVER_MSG:
            irc_ui_add_server_message(event->message);
            break;
    }
}

static void do_connect(const irc_config_t* config);

static void do_back(void) {
    ESP_LOGI(TAG, "Returning to settings menu");
    irc_client_stop();

    lvgl_lock();
    lv_group_t* group = lv_group_get_default();
    if (group) lv_group_remove_all_objs(group);
    lv_obj_t* menu_scr = lv_obj_create(NULL);
    irc_menu_init(menu_scr, do_connect);
    lv_screen_load(menu_scr);
    lvgl_unlock();
}

static void connect_task(void* arg) {
    ESP_LOGI(TAG, "connect_task started");

    char status_buf[160];
    snprintf(status_buf, sizeof(status_buf),
             "Connecting to %.127s:%d...",
             active_config.server, active_config.port);
    irc_ui_set_status(status_buf);

    esp_err_t res = irc_client_start(&active_config,
                                      irc_event_handler);
    irc_ui_hide_spinner();
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start IRC client");
        irc_ui_set_status("IRC client failed to start");
    }

    vTaskDelete(NULL);
}

static void do_connect_async(void* arg) {
    (void)arg;

    lv_group_t* group = lv_group_get_default();
    if (group) lv_group_remove_all_objs(group);
    lv_obj_t* chat_screen = lv_obj_create(NULL);
    irc_ui_init(chat_screen, do_back);
    lv_screen_load(chat_screen);

    BaseType_t ret = xTaskCreate(connect_task, "irc_connect",
                                 8192, NULL, 5, NULL);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create connect task");
    }
}

static void do_connect(const irc_config_t* config) {
    memcpy(&active_config, config, sizeof(irc_config_t));
    lv_async_call(do_connect_async, NULL);
}

static void set_status_text(lv_obj_t* label, const char* text) {
    lvgl_lock();
    lv_label_set_text(label, text);
    lvgl_unlock();
}

void app_main(void) {
    gpio_install_isr_service(0);

    esp_err_t res = nvs_flash_init();
    if (res == ESP_ERR_NVS_NO_FREE_PAGES
        || res == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        res = nvs_flash_init();
    }
    ESP_ERROR_CHECK(res);

    bsp_configuration_t bsp_config = {};
    ESP_ERROR_CHECK(bsp_device_initialize(&bsp_config));

    res = bsp_display_get_panel(&display_lcd_panel);
    ESP_ERROR_CHECK(res);
    bsp_display_get_panel_io(&display_lcd_panel_io);
    res = bsp_display_get_parameters(&display_h_res, &display_v_res,
                                     &display_color_format,
                                     &display_data_endian);
    ESP_ERROR_CHECK(res);
    ESP_ERROR_CHECK(bsp_input_get_queue(&input_event_queue));

    lvgl_init(display_h_res, display_v_res, display_color_format,
              display_lcd_panel, display_lcd_panel_io,
              input_event_queue);

    esp_err_t usb_res = usb_keyboard_init();
    if (usb_res != ESP_OK) {
        ESP_LOGW(TAG, "USB keyboard init failed: %s",
                 esp_err_to_name(usb_res));
    }

    // Mount internal FAT filesystem (for icons)
    static wl_handle_t wl_handle = WL_INVALID_HANDLE;
    esp_vfs_fat_mount_config_t fat_cfg = {
        .format_if_mount_failed   = false,
        .max_files                = 5,
        .allocation_unit_size     = CONFIG_WL_SECTOR_SIZE,
        .disk_status_check_enable = false,
    };
    res = esp_vfs_fat_spiflash_mount_rw_wl(
        "/int", "locfd", &fat_cfg, &wl_handle);
    if (res != ESP_OK) {
        ESP_LOGW(TAG, "Internal FAT not available: %s",
                 esp_err_to_name(res));
    }

    // Mount SD card (non-fatal)
    esp_err_t sd_res = sdcard_init();
    if (sd_res != ESP_OK) {
        ESP_LOGW(TAG, "SD card not available: %s",
                 esp_err_to_name(sd_res));
    }

    // Show boot status screen
    lvgl_lock();
    lv_obj_t* boot_screen = lv_screen_active();
    lv_obj_set_flex_flow(boot_screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(boot_screen, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(boot_screen, 12, 0);

    lv_obj_t* title = lv_label_create(boot_screen);
    lv_label_set_text(title, "IRC Client");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_32, 0);

    lv_obj_t* status = lv_label_create(boot_screen);
    lv_label_set_text(status, "Initializing network...");
    lv_obj_set_width(status, lv_pct(80));
    lv_obj_set_style_text_align(status, LV_TEXT_ALIGN_CENTER, 0);
    lvgl_unlock();

    bool network_ok = false;
    bool wifi_stack_up = false;

    // Try WiFi first
    set_status_text(status, "Initializing WiFi...");
    ESP_LOGI(TAG, "Initializing WiFi coprocessor");
    if (wifi_remote_initialize() == ESP_OK) {
        set_status_text(status, "Starting WiFi stack...");
        wifi_connection_init_stack();
        wifi_stack_up = true;

        set_status_text(status, "Connecting to WiFi...");
        if (wifi_connect_try_all() == ESP_OK) {
            ESP_LOGI(TAG, "WiFi connected");
            set_status_text(status, "WiFi connected");
            network_ok = true;
        } else {
            ESP_LOGW(TAG, "WiFi connection failed");
        }
    } else {
        ESP_LOGW(TAG, "WiFi radio not responding");
    }

    // Init netif/event loop if WiFi stack didn't do it
    if (!wifi_stack_up) {
        esp_netif_init();
        esp_event_loop_create_default();
    }

    // Try Ethernet (W5500 on J4 PMOD) if available
    if (!network_ok) {
        set_status_text(status, "Trying Ethernet...");
    }
    esp_err_t eth_res = ethernet_init();
    if (eth_res == ESP_OK) {
        ESP_LOGI(TAG, "Ethernet initialized, waiting for IP...");
        if (!network_ok) {
            // Wait up to 5 seconds for Ethernet IP
            for (int i = 0; i < 50 && !ethernet_connected(); i++) {
                vTaskDelay(pdMS_TO_TICKS(100));
            }
            if (ethernet_connected()) {
                ESP_LOGI(TAG, "Ethernet connected");
                set_status_text(status, "Ethernet connected");
                network_ok = true;
            }
        }
    } else if (eth_res != ESP_ERR_NOT_FOUND) {
        ESP_LOGW(TAG, "Ethernet init failed: %s",
                 esp_err_to_name(eth_res));
    }

    if (!network_ok) {
        set_status_text(status, "No network available");
        ESP_LOGW(TAG, "No network connectivity");
        vTaskDelay(pdMS_TO_TICKS(2000));
    }

    // Switch to settings menu (even without network)
    lvgl_lock();
    lv_group_t* group = lv_group_get_default();
    if (group) lv_group_remove_all_objs(group);
    lv_obj_t* menu_scr = lv_obj_create(NULL);
    irc_menu_init(menu_scr, do_connect);
    lv_screen_load(menu_scr);
    lvgl_unlock();
}
