#include "usb_keyboard.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "bsp/input.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "usb/hid_host.h"
#include "usb/hid_usage_keyboard.h"
#include "usb/usb_host.h"

static char const TAG[] = "usb-kbd";

#define USB_LIB_TASK_STACK 4096
#define USB_LIB_TASK_PRIO  2
#define USB_KBD_TASK_STACK 4096
#define USB_KBD_TASK_PRIO  3
#define HID_BG_TASK_PRIO   5
#define HID_BG_TASK_STACK  4096
#define EVENT_QUEUE_SIZE   10

// HID keycodes for navigation keys not defined in hid_usage_keyboard.h
#define HID_KEY_CAPS_LOCK  0x39
#define HID_KEY_F1         0x3A
#define HID_KEY_F2         0x3B
#define HID_KEY_F3         0x3C
#define HID_KEY_F4         0x3D
#define HID_KEY_F5         0x3E
#define HID_KEY_F6         0x3F
#define HID_KEY_F7         0x40
#define HID_KEY_F8         0x41
#define HID_KEY_F9         0x42
#define HID_KEY_F10        0x43
#define HID_KEY_F11        0x44
#define HID_KEY_F12        0x45
#define HID_KEY_PRINT_SCR  0x46
#define HID_KEY_SCROLL_LCK 0x47
#define HID_KEY_PAUSE      0x48
#define HID_KEY_INSERT     0x49
#define HID_KEY_HOME       0x4A
#define HID_KEY_PAGE_UP    0x4B
#define HID_KEY_DELETE_FWD 0x4C
#define HID_KEY_END        0x4D
#define HID_KEY_PAGE_DOWN  0x4E
#define HID_KEY_RIGHT      0x4F
#define HID_KEY_LEFT       0x50
#define HID_KEY_DOWN       0x51
#define HID_KEY_UP         0x52

typedef enum {
    APP_EVENT_HID_DEVICE = 0,
} usb_kbd_event_group_t;

typedef struct {
    usb_kbd_event_group_t    event_group;
    hid_host_device_handle_t handle;
    hid_host_driver_event_t  event;
} usb_kbd_event_t;

static QueueHandle_t event_queue = NULL;
static bool          capslock_on = false;

// US QWERTY keycode-to-ASCII table: [keycode][0=normal, 1=shifted]
static const uint8_t keycode2ascii[57][2] = {
    {0, 0},        // 0x00 HID_KEY_NO_PRESS
    {0, 0},        // 0x01 HID_KEY_ROLLOVER
    {0, 0},        // 0x02 HID_KEY_POST_FAIL
    {0, 0},        // 0x03 HID_KEY_ERROR_UNDEFINED
    {'a', 'A'},    // 0x04 HID_KEY_A
    {'b', 'B'},    // 0x05 HID_KEY_B
    {'c', 'C'},    // 0x06 HID_KEY_C
    {'d', 'D'},    // 0x07 HID_KEY_D
    {'e', 'E'},    // 0x08 HID_KEY_E
    {'f', 'F'},    // 0x09 HID_KEY_F
    {'g', 'G'},    // 0x0A HID_KEY_G
    {'h', 'H'},    // 0x0B HID_KEY_H
    {'i', 'I'},    // 0x0C HID_KEY_I
    {'j', 'J'},    // 0x0D HID_KEY_J
    {'k', 'K'},    // 0x0E HID_KEY_K
    {'l', 'L'},    // 0x0F HID_KEY_L
    {'m', 'M'},    // 0x10 HID_KEY_M
    {'n', 'N'},    // 0x11 HID_KEY_N
    {'o', 'O'},    // 0x12 HID_KEY_O
    {'p', 'P'},    // 0x13 HID_KEY_P
    {'q', 'Q'},    // 0x14 HID_KEY_Q
    {'r', 'R'},    // 0x15 HID_KEY_R
    {'s', 'S'},    // 0x16 HID_KEY_S
    {'t', 'T'},    // 0x17 HID_KEY_T
    {'u', 'U'},    // 0x18 HID_KEY_U
    {'v', 'V'},    // 0x19 HID_KEY_V
    {'w', 'W'},    // 0x1A HID_KEY_W
    {'x', 'X'},    // 0x1B HID_KEY_X
    {'y', 'Y'},    // 0x1C HID_KEY_Y
    {'z', 'Z'},    // 0x1D HID_KEY_Z
    {'1', '!'},    // 0x1E HID_KEY_1
    {'2', '@'},    // 0x1F HID_KEY_2
    {'3', '#'},    // 0x20 HID_KEY_3
    {'4', '$'},    // 0x21 HID_KEY_4
    {'5', '%'},    // 0x22 HID_KEY_5
    {'6', '^'},    // 0x23 HID_KEY_6
    {'7', '&'},    // 0x24 HID_KEY_7
    {'8', '*'},    // 0x25 HID_KEY_8
    {'9', '('},    // 0x26 HID_KEY_9
    {'0', ')'},    // 0x27 HID_KEY_0
    {'\r', '\r'},  // 0x28 HID_KEY_ENTER
    {0, 0},        // 0x29 HID_KEY_ESC
    {'\b', '\b'},  // 0x2A HID_KEY_DEL (backspace)
    {'\t', '\t'},  // 0x2B HID_KEY_TAB
    {' ', ' '},    // 0x2C HID_KEY_SPACE
    {'-', '_'},    // 0x2D HID_KEY_MINUS
    {'=', '+'},    // 0x2E HID_KEY_EQUAL
    {'[', '{'},    // 0x2F HID_KEY_OPEN_BRACKET
    {']', '}'},    // 0x30 HID_KEY_CLOSE_BRACKET
    {'\\', '|'},   // 0x31 HID_KEY_BACK_SLASH
    {'\\', '|'},   // 0x32 HID_KEY_SHARP (non-US)
    {';', ':'},    // 0x33 HID_KEY_COLON
    {'\'', '"'},   // 0x34 HID_KEY_QUOTE
    {'`', '~'},    // 0x35 HID_KEY_TILDE
    {',', '<'},    // 0x36 HID_KEY_LESS
    {'.', '>'},    // 0x37 HID_KEY_GREATER
    {'/', '?'},    // 0x38 HID_KEY_SLASH
};

static uint32_t hid_modifier_to_bsp(uint8_t hid_mod) {
    uint32_t bsp = 0;
    if (hid_mod & HID_LEFT_SHIFT) bsp |= BSP_INPUT_MODIFIER_SHIFT_L;
    if (hid_mod & HID_RIGHT_SHIFT) bsp |= BSP_INPUT_MODIFIER_SHIFT_R;
    if (hid_mod & HID_LEFT_CONTROL) bsp |= BSP_INPUT_MODIFIER_CTRL_L;
    if (hid_mod & HID_RIGHT_CONTROL) bsp |= BSP_INPUT_MODIFIER_CTRL_R;
    if (hid_mod & HID_LEFT_ALT) bsp |= BSP_INPUT_MODIFIER_ALT_L;
    if (hid_mod & HID_RIGHT_ALT) bsp |= BSP_INPUT_MODIFIER_ALT_R;
    if (hid_mod & HID_LEFT_GUI) bsp |= BSP_INPUT_MODIFIER_SUPER_L;
    if (hid_mod & HID_RIGHT_GUI) bsp |= BSP_INPUT_MODIFIER_SUPER_R;
    if (capslock_on) bsp |= BSP_INPUT_MODIFIER_CAPSLOCK;
    return bsp;
}

static bool is_alpha_key(uint8_t keycode) {
    return keycode >= HID_KEY_A && keycode <= HID_KEY_Z;
}

static void inject_navigation(bsp_input_navigation_key_t key, uint32_t mods, bool pressed) {
    bsp_input_event_t event = {
        .type = INPUT_EVENT_TYPE_NAVIGATION,
        .args_navigation =
            {
                .key       = key,
                .modifiers = mods,
                .state     = pressed,
            },
    };
    bsp_input_inject_event(&event);
}

static void inject_keyboard_char(char ascii, uint32_t mods) {
    static char utf8_buf[2];
    utf8_buf[0]             = ascii;
    utf8_buf[1]             = '\0';
    bsp_input_event_t event = {
        .type = INPUT_EVENT_TYPE_KEYBOARD,
        .args_keyboard =
            {
                .ascii     = ascii,
                .utf8      = utf8_buf,
                .modifiers = mods,
            },
    };
    bsp_input_inject_event(&event);
}

static bsp_input_navigation_key_t keycode_to_nav(uint8_t keycode) {
    switch (keycode) {
        case HID_KEY_ENTER:
            return BSP_INPUT_NAVIGATION_KEY_RETURN;
        case HID_KEY_ESC:
            return BSP_INPUT_NAVIGATION_KEY_ESC;
        case HID_KEY_DEL:
            return BSP_INPUT_NAVIGATION_KEY_BACKSPACE;
        case HID_KEY_TAB:
            return BSP_INPUT_NAVIGATION_KEY_TAB;
        case HID_KEY_RIGHT:
            return BSP_INPUT_NAVIGATION_KEY_RIGHT;
        case HID_KEY_LEFT:
            return BSP_INPUT_NAVIGATION_KEY_LEFT;
        case HID_KEY_DOWN:
            return BSP_INPUT_NAVIGATION_KEY_DOWN;
        case HID_KEY_UP:
            return BSP_INPUT_NAVIGATION_KEY_UP;
        case HID_KEY_HOME:
            return BSP_INPUT_NAVIGATION_KEY_HOME;
        case HID_KEY_END:
            return BSP_INPUT_NAVIGATION_KEY_END;
        case HID_KEY_PAGE_UP:
            return BSP_INPUT_NAVIGATION_KEY_PGUP;
        case HID_KEY_PAGE_DOWN:
            return BSP_INPUT_NAVIGATION_KEY_PGDN;
        case HID_KEY_F1:
            return BSP_INPUT_NAVIGATION_KEY_F1;
        case HID_KEY_F2:
            return BSP_INPUT_NAVIGATION_KEY_F2;
        case HID_KEY_F3:
            return BSP_INPUT_NAVIGATION_KEY_F3;
        case HID_KEY_F4:
            return BSP_INPUT_NAVIGATION_KEY_F4;
        case HID_KEY_F5:
            return BSP_INPUT_NAVIGATION_KEY_F5;
        case HID_KEY_F6:
            return BSP_INPUT_NAVIGATION_KEY_F6;
        case HID_KEY_F7:
            return BSP_INPUT_NAVIGATION_KEY_F7;
        case HID_KEY_F8:
            return BSP_INPUT_NAVIGATION_KEY_F8;
        case HID_KEY_F9:
            return BSP_INPUT_NAVIGATION_KEY_F9;
        case HID_KEY_F10:
            return BSP_INPUT_NAVIGATION_KEY_F10;
        case HID_KEY_F11:
            return BSP_INPUT_NAVIGATION_KEY_F11;
        case HID_KEY_F12:
            return BSP_INPUT_NAVIGATION_KEY_F12;
        case HID_KEY_DELETE_FWD:
            return BSP_INPUT_NAVIGATION_KEY_NONE;
        case HID_KEY_INSERT:
            return BSP_INPUT_NAVIGATION_KEY_NONE;
        default:
            return BSP_INPUT_NAVIGATION_KEY_NONE;
    }
}

static void inject_key_event(uint8_t keycode, uint8_t hid_mod, bool pressed) {
    if (keycode == HID_KEY_CAPS_LOCK) {
        if (pressed) capslock_on = !capslock_on;
        return;
    }

    uint32_t bsp_mods = hid_modifier_to_bsp(hid_mod);

    // Navigation keys: inject press and release
    bsp_input_navigation_key_t nav = keycode_to_nav(keycode);
    if (nav != BSP_INPUT_NAVIGATION_KEY_NONE) {
        inject_navigation(nav, bsp_mods, pressed);
        return;
    }

    // Printable keys: inject keyboard event on press only
    if (pressed && keycode >= HID_KEY_A && keycode <= HID_KEY_SLASH) {
        bool shifted = (hid_mod & (HID_LEFT_SHIFT | HID_RIGHT_SHIFT)) != 0;
        // Capslock inverts shift for alpha keys only
        if (is_alpha_key(keycode) && capslock_on) shifted = !shifted;
        uint8_t ascii = keycode2ascii[keycode][shifted ? 1 : 0];
        if (ascii != 0) {
            inject_keyboard_char((char)ascii, bsp_mods);
        }
    }
}

static bool key_found(const uint8_t* src, uint8_t key, unsigned int length) {
    for (unsigned int i = 0; i < length; i++) {
        if (src[i] == key) return true;
    }
    return false;
}

static void keyboard_report_cb(const uint8_t* data, int length) {
    hid_keyboard_input_report_boot_t* report = (hid_keyboard_input_report_boot_t*)data;
    if (length < (int)sizeof(hid_keyboard_input_report_boot_t)) return;

    static uint8_t prev_keys[HID_KEYBOARD_KEY_MAX] = {0};
    static uint8_t prev_modifier                   = 0;

    // Detect modifier changes for Ctrl/Shift/Alt press-through
    (void)prev_modifier;

    for (int i = 0; i < HID_KEYBOARD_KEY_MAX; i++) {
        // Key released
        if (prev_keys[i] > HID_KEY_ERROR_UNDEFINED && !key_found(report->key, prev_keys[i], HID_KEYBOARD_KEY_MAX)) {
            inject_key_event(prev_keys[i], report->modifier.val, false);
        }
        // Key pressed
        if (report->key[i] > HID_KEY_ERROR_UNDEFINED && !key_found(prev_keys, report->key[i], HID_KEYBOARD_KEY_MAX)) {
            inject_key_event(report->key[i], report->modifier.val, true);
        }
    }

    memcpy(prev_keys, report->key, HID_KEYBOARD_KEY_MAX);
    prev_modifier = report->modifier.val;
}

static void hid_interface_cb(hid_host_device_handle_t handle, const hid_host_interface_event_t event, void* arg) {
    uint8_t               data[64]    = {0};
    size_t                data_length = 0;
    hid_host_dev_params_t dev_params;
    ESP_ERROR_CHECK(hid_host_device_get_params(handle, &dev_params));

    switch (event) {
        case HID_HOST_INTERFACE_EVENT_INPUT_REPORT:
            ESP_ERROR_CHECK(hid_host_device_get_raw_input_report_data(handle, data, sizeof(data), &data_length));
            if (HID_SUBCLASS_BOOT_INTERFACE == dev_params.sub_class && HID_PROTOCOL_KEYBOARD == dev_params.proto) {
                keyboard_report_cb(data, data_length);
            }
            break;
        case HID_HOST_INTERFACE_EVENT_DISCONNECTED:
            ESP_LOGI(TAG, "USB keyboard disconnected");
            ESP_ERROR_CHECK(hid_host_device_close(handle));
            break;
        case HID_HOST_INTERFACE_EVENT_TRANSFER_ERROR:
            ESP_LOGW(TAG, "USB keyboard transfer error");
            break;
        default:
            break;
    }
}

static void hid_device_event(hid_host_device_handle_t handle, const hid_host_driver_event_t event) {
    hid_host_dev_params_t dev_params;
    ESP_ERROR_CHECK(hid_host_device_get_params(handle, &dev_params));

    if (event != HID_HOST_DRIVER_EVENT_CONNECTED) return;

    // Only handle keyboards
    if (dev_params.proto != HID_PROTOCOL_KEYBOARD) {
        ESP_LOGI(TAG, "Non-keyboard HID device connected, ignoring");
        return;
    }

    ESP_LOGI(TAG, "USB keyboard connected");

    const hid_host_device_config_t dev_config = {
        .callback     = hid_interface_cb,
        .callback_arg = NULL,
    };

    ESP_ERROR_CHECK(hid_host_device_open(handle, &dev_config));
    if (HID_SUBCLASS_BOOT_INTERFACE == dev_params.sub_class) {
        ESP_ERROR_CHECK(hid_class_request_set_protocol(handle, HID_REPORT_PROTOCOL_BOOT));
        ESP_ERROR_CHECK(hid_class_request_set_idle(handle, 0, 0));
    }
    ESP_ERROR_CHECK(hid_host_device_start(handle));
}

static void hid_device_cb(hid_host_device_handle_t handle, const hid_host_driver_event_t event, void* arg) {
    const usb_kbd_event_t evt = {
        .event_group = APP_EVENT_HID_DEVICE,
        .handle      = handle,
        .event       = event,
    };
    if (event_queue) {
        xQueueSend(event_queue, &evt, 0);
    }
}

static void usb_lib_task(void* arg) {
    const usb_host_config_t host_config = {
        .skip_phy_setup = false,
        .intr_flags     = ESP_INTR_FLAG_LEVEL1,
    };
    ESP_ERROR_CHECK(usb_host_install(&host_config));
    xTaskNotifyGive(arg);

    while (true) {
        uint32_t event_flags;
        usb_host_lib_handle_events(portMAX_DELAY, &event_flags);
        if (event_flags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) {
            break;
        }
    }

    ESP_LOGI(TAG, "USB host shutting down");
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_ERROR_CHECK(usb_host_uninstall());
    vTaskDelete(NULL);
}

static void usb_keyboard_task(void* arg) {
    // Wait for USB host library to be ready
    ulTaskNotifyTake(false, portMAX_DELAY);

    const hid_host_driver_config_t hid_config = {
        .create_background_task = true,
        .task_priority          = HID_BG_TASK_PRIO,
        .stack_size             = HID_BG_TASK_STACK,
        .core_id                = 0,
        .callback               = hid_device_cb,
        .callback_arg           = NULL,
    };
    ESP_ERROR_CHECK(hid_host_install(&hid_config));

    ESP_LOGI(TAG, "USB keyboard ready, waiting for device");

    usb_kbd_event_t evt;
    while (true) {
        if (xQueueReceive(event_queue, &evt, portMAX_DELAY)) {
            if (evt.event_group == APP_EVENT_HID_DEVICE) {
                hid_device_event(evt.handle, evt.event);
            }
        }
    }
}

esp_err_t usb_keyboard_init(void) {
    event_queue = xQueueCreate(EVENT_QUEUE_SIZE, sizeof(usb_kbd_event_t));
    if (event_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create event queue");
        return ESP_ERR_NO_MEM;
    }

    TaskHandle_t kbd_task_handle = NULL;
    BaseType_t ret = xTaskCreatePinnedToCore(usb_keyboard_task, "usb_kbd", USB_KBD_TASK_STACK, NULL, USB_KBD_TASK_PRIO,
                                             &kbd_task_handle, 0);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create keyboard task");
        return ESP_FAIL;
    }

    ret = xTaskCreatePinnedToCore(usb_lib_task, "usb_host", USB_LIB_TASK_STACK, kbd_task_handle, USB_LIB_TASK_PRIO,
                                  NULL, 0);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create USB host task");
        return ESP_FAIL;
    }

    return ESP_OK;
}
