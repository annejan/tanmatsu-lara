// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Tanmatsu app entry: bring up the badge, mount the SD card and run OpenLara
// on its own thread with a large stack.

extern "C" {
#include "badge_hid_host.h"
#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/power.h"
#include "bsp/storage.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_pthread.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#if CONFIG_PM_ENABLE
#include "esp_pm.h"
#endif
}
#include <pthread.h>
#include "openlara_tanmatsu.h"
#include "pax_gfx.h"

static const char*   TAG          = "main";
static const char    CONTENT_DIR[] = "/sd/openlara";
static QueueHandle_t input_queue  = nullptr;
static TaskHandle_t  usb_task     = nullptr;
static volatile bool usb_started  = false;

// The BSP owns the SD card: bsp_device_initialize() already claimed its power
// regulator, and it knows how to share the SDMMC controller with ESP-Hosted.
// A card that was busy in the launcher a moment ago can need a second try.
static esp_err_t mount_sd_card(void) {
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < 3; attempt++) {
        err = bsp_storage_mount(BSP_STORAGE_TYPE_SDCARD, "/sd");
        if (err == ESP_OK) {
            return ESP_OK;
        }
        ESP_LOGW(TAG, "SD mount attempt %d failed: %s", attempt + 1, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    return err;
}

static void* openlara_thread(void*) {
    return reinterpret_cast<void*>(static_cast<intptr_t>(openlara_run(CONTENT_DIR, input_queue)));
}

static void usb_hid_host_task(void*) {
    // Let the game get through its start before the USB host claims its share.
    // A notification during the wait means the game already quit: do not start.
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(3000)) != 0) {
        usb_task = nullptr;
        vTaskDelete(nullptr);
        return;
    }

    esp_err_t err = bsp_power_set_usb_host_boost_enabled(true);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "USB host power failed: %s", esp_err_to_name(err));
        vTaskDelete(nullptr);
        return;
    }

    err = badge_hid_init(input_queue);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "USB HID host failed: %s", esp_err_to_name(err));
        bsp_power_set_usb_host_boost_enabled(false);
    } else {
        ESP_LOGI(TAG, "USB HID host started");
        usb_started = true;
    }
    usb_task = nullptr;
    vTaskDelete(nullptr);
}

static void show_error_screen(const char* title, const char* detail) {
    size_t                     h_res = 0, v_res = 0;
    bsp_display_color_format_t color_fmt;
    bsp_display_endianness_t   endian;
    if (bsp_display_get_parameters(&h_res, &v_res, &color_fmt, &endian) != ESP_OK || h_res == 0 || v_res == 0) {
        ESP_LOGE(TAG, "Failed to get display parameters for the error screen");
        return;
    }

    size_t buf_size = pax_buf_calc_size_dynamic((int)h_res, (int)v_res, PAX_BUF_16_565RGB);
    void*  fb_mem   = heap_caps_malloc(buf_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!fb_mem) {
        ESP_LOGE(TAG, "Failed to allocate the error screen buffer");
        return;
    }

    pax_buf_t buf;
    pax_buf_init(&buf, fb_mem, (int)h_res, (int)v_res, PAX_BUF_16_565RGB);

    pax_orientation_t orientation = PAX_O_UPRIGHT;
    switch (bsp_display_get_default_rotation()) {
        case BSP_DISPLAY_ROTATION_90: orientation = PAX_O_ROT_CCW; break;
        case BSP_DISPLAY_ROTATION_180: orientation = PAX_O_ROT_HALF; break;
        case BSP_DISPLAY_ROTATION_270: orientation = PAX_O_ROT_CW; break;
        default: break;
    }
    pax_buf_set_orientation(&buf, orientation);

    float cx = pax_buf_get_width(&buf) / 2.0f;
    float cy = pax_buf_get_height(&buf) / 2.0f;
    pax_background(&buf, pax_col_rgb(0, 0, 0));
    pax_center_text(&buf, pax_col_rgb(255, 80, 80), PAX_FONT_DEFAULT, 18, cx, cy - 50, title);
    pax_center_text(&buf, pax_col_rgb(220, 220, 220), PAX_FONT_DEFAULT, 14, cx, cy - 15, detail);
    pax_center_text(&buf, pax_col_rgb(150, 150, 150), PAX_FONT_DEFAULT, 14, cx, cy + 40, "Press ESC to exit");
    bsp_display_blit(0, 0, h_res, v_res, pax_buf_get_pixels(&buf));
    // The blit copies the buffer in the background: keep it until the copy is done.
    bsp_display_wait(1000);

    pax_buf_destroy(&buf);
    heap_caps_free(fb_mem);
}

static void wait_for_esc(void) {
    bool pressed = false;
    while (!(bsp_input_read_navigation_key(BSP_INPUT_NAVIGATION_KEY_ESC, &pressed) == ESP_OK && pressed)) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

extern "C" void app_main(void) {
    gpio_install_isr_service(0);
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    bsp_configuration_t cfg            = {};
    cfg.display.requested_color_format = BSP_DISPLAY_COLOR_FORMAT_16_565RGB;
    cfg.display.num_fbs                = 2;  // the PPA draws into one while the other is on screen
    ESP_ERROR_CHECK(bsp_device_initialize(&cfg));
    ESP_ERROR_CHECK(bsp_input_get_queue(&input_queue));

    // The backlight state on the coprocessor can persist across app switches.
    bsp_display_set_backlight_brightness(100);

#if CONFIG_PM_ENABLE
    // A game wants the CPU at full speed all the time, not scaled on idle.
    esp_pm_lock_handle_t pm_lock = nullptr;
    if (esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "openlara", &pm_lock) == ESP_OK) {
        esp_pm_lock_acquire(pm_lock);
    }
#endif

    err = mount_sd_card();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SD mount failed: %s", esp_err_to_name(err));
        if (bsp_storage_get_status(BSP_STORAGE_TYPE_SDCARD) == BSP_STORAGE_STATUS_NOT_PRESENT) {
            show_error_screen("SD card not found", "Insert an SD card with the game data and restart the app");
        } else {
            show_error_screen("Could not read the SD card", "The card must be FAT32. Restart the app to try again");
        }
        wait_for_esc();
        bsp_device_restart_to_launcher();
        return;
    }

    esp_pthread_cfg_t thread_cfg = esp_pthread_get_default_config();
    thread_cfg.stack_size        = 64 * 1024;
    thread_cfg.prio              = 5;
    thread_cfg.thread_name       = "openlara";
    thread_cfg.pin_to_core       = 0;
    thread_cfg.stack_alloc_caps  = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    ESP_ERROR_CHECK(esp_pthread_set_cfg(&thread_cfg));
    pthread_t game_thread;
    ESP_ERROR_CHECK(pthread_create(&game_thread, nullptr, openlara_thread, nullptr));

    // Threads OpenLara creates itself (if any) get ordinary settings again.
    esp_pthread_cfg_t default_cfg = esp_pthread_get_default_config();
    esp_pthread_set_cfg(&default_cfg);

    // USB gamepads and keyboards feed the same BSP input queue as the built-in keys.
    if (xTaskCreatePinnedToCore(usb_hid_host_task, "usb_hid_start", 4096, nullptr, 3, &usb_task, 1) != pdPASS) {
        ESP_LOGW(TAG, "Could not start the USB HID host task");
    }

    void* thread_result = nullptr;
    pthread_join(game_thread, &thread_result);
    int rc = static_cast<int>(reinterpret_cast<intptr_t>(thread_result));
    ESP_LOGI(TAG, "OpenLara exited (%d)", rc);

    // Stop a USB start that is still waiting, and wait for one that is under way.
    for (int i = 0; i < 100 && usb_task != nullptr; i++) {
        xTaskNotifyGive(usb_task);
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    if (usb_started) {
        badge_hid_deinit();
    }
    bsp_power_set_usb_host_boost_enabled(false);

    switch (rc) {
        case OPENLARA_ERR_NO_DATA:
            show_error_screen("Tomb Raider data not found",
                              "Copy the game's DATA folder (and optionally audio/) to /openlara on the SD card");
            wait_for_esc();
            break;
        case OPENLARA_ERR_MEMORY:
            show_error_screen("OpenLara ran out of memory", "");
            wait_for_esc();
            break;
        case OPENLARA_ERR_DISPLAY:
            show_error_screen("Display setup failed", "");
            wait_for_esc();
            break;
        default:
            break;
    }

    bsp_device_restart_to_launcher();
}
