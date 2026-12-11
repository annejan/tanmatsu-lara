// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: BSD-2-Clause
//
// Puts OpenLara's software-rendered picture on the Tanmatsu panel.
//
// The panel is a 480x800 portrait DPI panel that the BSP reports with a default
// rotation of 270 degrees, so the landscape picture is turned a quarter turn in
// panel memory. The P4's Pixel Processing Accelerator (PPA) scales and rotates
// the RGB565 picture in one pass, straight into the panel driver's own
// framebuffers. With two of those, the PPA draws into the one not on screen
// and handing it back to the driver flips to it instead of copying it.
//
// The approach follows TIC-80's Tanmatsu port (src/system/tanmatsu/display.c,
// by the same author), which worked out the no-copy path through
// esp_lcd_panel_dpi.c.

#include "display.h"

#include <stdbool.h>
#include <string.h>

#include "bsp/display.h"
#include "driver/ppa.h"
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static char const TAG[] = "display";

// The PPA reads and writes through the cache, so its buffers must start and
// end on a cache line.
#define BUFFER_ALIGNMENT 64

static size_t pic_width  = 0;
static size_t pic_height = 0;

static size_t panel_width  = 0;
static size_t panel_height = 0;

static size_t scale       = 1;
static size_t blit_width  = 0;  // drawn area, in panel coordinates
static size_t blit_height = 0;
static size_t offset_x    = 0;
static size_t offset_y    = 0;

// How a picture pixel lands in panel memory, for the CPU fallback.
static bool transpose  = false;
static bool flip_outer = false;
static bool flip_inner = false;

static esp_lcd_panel_handle_t   panel_handle  = NULL;
static uint16_t*                panel_fb      = NULL;  // on screen
static uint16_t*                panel_fb_back = NULL;  // being drawn
static uint16_t*                scratch       = NULL;  // fallback when the driver's buffers are out of reach
static ppa_client_handle_t      ppa_client    = NULL;
static ppa_srm_rotation_angle_t ppa_rotation  = PPA_SRM_ROTATION_ANGLE_0;

// Handing a buffer to the driver only makes the DSI switch to it when the
// current refresh ends. Until then the old front buffer may still be scanned
// out, so it is not written again until a full refresh (about 16.7 ms at
// 60 Hz) has passed since the flip. A little more than one period is enough.
#define FLIP_SETTLE_US 16800
static int64_t last_flip_us = 0;

// Automatic rotation, on devices whose badge-bsp has it (the WHY2025 badge, with its accelerometer): the picture
// turns with the device, in quarter turns. The functions are declared weak, so the port still builds and runs with
// a badge-bsp without them, and then nothing changes.
extern esp_err_t              bsp_display_set_auto_rotation(bool enable) __attribute__((weak));
extern bsp_display_rotation_t bsp_display_get_rotation(void) __attribute__((weak));
static bsp_display_rotation_t shown_rotation = BSP_DISPLAY_ROTATION_0;

static bsp_display_rotation_t current_rotation(void) {
    static bool asked = false;
    if (!asked) {
        asked = true;
        if (bsp_display_set_auto_rotation != NULL) {
            bsp_display_set_auto_rotation(true);
        }
    }
    return bsp_display_get_rotation != NULL ? bsp_display_get_rotation() : bsp_display_get_default_rotation();
}

static size_t align_up(size_t value) {
    return (value + BUFFER_ALIGNMENT - 1) & ~(size_t)(BUFFER_ALIGNMENT - 1);
}

uint16_t* display_alloc_buffer(size_t width, size_t height) {
    size_t bytes = align_up(width * height * sizeof(uint16_t));
    return heap_caps_aligned_calloc(BUFFER_ALIGNMENT, 1, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

esp_err_t display_init(size_t width, size_t height) {
    bsp_display_color_format_t color_format = 0;
    bsp_display_endianness_t   endianness   = BSP_DISPLAY_ENDIAN_LITTLE;

    esp_err_t res = bsp_display_get_parameters(&panel_width, &panel_height, &color_format, &endianness);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read the display parameters: %s", esp_err_to_name(res));
        return res;
    }
    if (color_format != BSP_DISPLAY_COLOR_FORMAT_16_565RGB) {
        ESP_LOGE(TAG, "Unsupported display colour format %d, this port needs RGB565", (int)color_format);
        return ESP_ERR_NOT_SUPPORTED;
    }
    if (endianness != BSP_DISPLAY_ENDIAN_LITTLE) {
        ESP_LOGW(TAG, "Panel is big-endian, colours will be wrong");
    }

    size_t panel_bytes = panel_width * panel_height * sizeof(uint16_t);

    if (bsp_display_get_panel(&panel_handle) == ESP_OK &&
        esp_lcd_dpi_panel_get_frame_buffer(panel_handle, 2, (void**)&panel_fb, (void**)&panel_fb_back) == ESP_OK &&
        panel_fb != NULL) {
        // Nothing but us writes these, so the letterbox is painted only when the
        // picture size changes (display_set_picture_size).
    } else {
        ESP_LOGW(TAG, "No direct framebuffer access, drawing into a scratch buffer and blitting");
        panel_fb      = NULL;
        panel_fb_back = NULL;
        scratch       = heap_caps_aligned_calloc(BUFFER_ALIGNMENT, 1, panel_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (scratch == NULL) {
            ESP_LOGE(TAG, "No memory for the scratch buffer");
            return ESP_ERR_NO_MEM;
        }
    }

    ppa_client_config_t ppa_config = {
        .oper_type             = PPA_OPERATION_SRM,
        .max_pending_trans_num = 1,
    };
    if (ppa_register_client(&ppa_config, &ppa_client) != ESP_OK) {
        ESP_LOGW(TAG, "No PPA client, scaling and rotating on the CPU instead");
        ppa_client = NULL;
    }

    ESP_LOGI(TAG, "Panel %ux%u, %s%s", (unsigned)panel_width, (unsigned)panel_height, ppa_client ? "PPA" : "CPU",
             panel_fb_back ? ", double buffered" : "");
    return display_set_picture_size(width, height);
}

esp_err_t display_set_picture_size(size_t width, size_t height) {
    pic_width  = width;
    pic_height = height;

    shown_rotation = current_rotation();
    switch (shown_rotation) {
        case BSP_DISPLAY_ROTATION_90:
            transpose    = true;
            flip_outer   = true;
            flip_inner   = false;
            ppa_rotation = PPA_SRM_ROTATION_ANGLE_90;
            break;
        case BSP_DISPLAY_ROTATION_180:
            transpose    = false;
            flip_outer   = true;
            flip_inner   = true;
            ppa_rotation = PPA_SRM_ROTATION_ANGLE_180;
            break;
        case BSP_DISPLAY_ROTATION_270:  // the Tanmatsu
            transpose    = true;
            flip_outer   = false;
            flip_inner   = true;
            ppa_rotation = PPA_SRM_ROTATION_ANGLE_270;
            break;
        case BSP_DISPLAY_ROTATION_0:
        default:
            transpose    = false;
            flip_outer   = false;
            flip_inner   = false;
            ppa_rotation = PPA_SRM_ROTATION_ANGLE_0;
            break;
    }

    size_t needed_width  = transpose ? pic_height : pic_width;
    size_t needed_height = transpose ? pic_width : pic_height;
    size_t scale_x       = panel_width / needed_width;
    size_t scale_y       = panel_height / needed_height;
    scale                = scale_x < scale_y ? scale_x : scale_y;
    if (scale < 1) {
        ESP_LOGE(TAG, "Picture %ux%u does not fit the %ux%u panel", (unsigned)pic_width, (unsigned)pic_height,
                 (unsigned)panel_width, (unsigned)panel_height);
        return ESP_ERR_NOT_SUPPORTED;
    }

    blit_width  = needed_width * scale;
    blit_height = needed_height * scale;
    offset_x    = (panel_width - blit_width) / 2;
    offset_y    = (panel_height - blit_height) / 2;


    // The letterbox changes with the size, so paint both buffers black again.
    size_t panel_bytes = panel_width * panel_height * sizeof(uint16_t);
    uint16_t* buffers[3] = {panel_fb, panel_fb_back, scratch};
    for (int i = 0; i < 3; i++) {
        if (buffers[i] != NULL) {
            memset(buffers[i], 0, panel_bytes);
            esp_cache_msync(buffers[i], panel_bytes, ESP_CACHE_MSYNC_FLAG_DIR_C2M);
        }
    }

    ESP_LOGI(TAG, "Picture %ux%u at %ux as %ux%u at %u,%u", (unsigned)pic_width, (unsigned)pic_height, (unsigned)scale,
             (unsigned)blit_width, (unsigned)blit_height, (unsigned)offset_x, (unsigned)offset_y);
    return ESP_OK;
}

static void present_cpu(const uint16_t* picture, uint16_t* target, size_t stride) {
    // outer walks the picture axis that maps to panel rows, inner the one along a row
    const size_t outer_count = transpose ? pic_width : pic_height;
    const size_t inner_count = transpose ? pic_height : pic_width;

    for (size_t outer = 0; outer < outer_count; outer++) {
        size_t    row_index = flip_outer ? (outer_count - 1 - outer) : outer;
        uint16_t* row       = target + (row_index * scale) * stride;

        for (size_t inner = 0; inner < inner_count; inner++) {
            uint16_t colour = transpose ? picture[inner * pic_width + outer] : picture[outer * pic_width + inner];
            size_t    column = flip_inner ? (inner_count - 1 - inner) : inner;
            uint16_t* out    = row + column * scale;
            for (size_t i = 0; i < scale; i++) {
                out[i] = colour;
            }
        }
        for (size_t i = 1; i < scale; i++) {
            memcpy(row + i * stride, row, blit_width * sizeof(uint16_t));
        }
    }
}

// The layer over the picture, one pixel per panel pixel. The CPU writes only
// the pixels that are drawn, so a little text costs little.
static void compose_overlay(uint16_t* draw_fb, const display_overlay_t* overlay) {
    if (overlay == NULL || overlay->pixels == NULL || overlay->x0 >= overlay->x1 || overlay->y0 >= overlay->y1) {
        return;
    }
    const size_t width  = overlay->width;
    const size_t height = overlay->height;
    if (width != pic_width * scale || height != pic_height * scale) {
        return;  // a layer for another picture size
    }

    uint16_t*    target      = draw_fb + offset_y * panel_width + offset_x;
    const size_t outer_count = transpose ? width : height;
    const size_t inner_count = transpose ? height : width;

    for (size_t y = overlay->y0; y < overlay->y1; y++) {
        const uint16_t* src = overlay->pixels + y * width;
        for (size_t x = overlay->x0; x < overlay->x1; x++) {
            uint16_t colour = src[x];
            if (colour == DISPLAY_OVERLAY_KEY) {
                continue;
            }
            size_t outer  = transpose ? x : y;
            size_t inner  = transpose ? y : x;
            size_t row    = flip_outer ? (outer_count - 1 - outer) : outer;
            size_t column = flip_inner ? (inner_count - 1 - inner) : inner;
            target[row * panel_width + column] = colour;
        }
    }
}

static void present_now(const uint16_t* picture, const display_overlay_t* overlay) {
    if (pic_width != 0 && current_rotation() != shown_rotation) {
        display_set_picture_size(pic_width, pic_height);  // the device was turned
    }
    if (picture == NULL || pic_width == 0) {
        return;
    }

    // With two buffers draw off screen; with one, into the visible one.
    uint16_t* draw_fb = panel_fb_back != NULL ? panel_fb_back : (panel_fb != NULL ? panel_fb : scratch);
    if (draw_fb == NULL) {
        return;
    }

    if (panel_fb_back != NULL && last_flip_us != 0) {
        int64_t wait = FLIP_SETTLE_US - (esp_timer_get_time() - last_flip_us);
        if (wait > 11000) {
            vTaskDelay(1);  // sleep what a tick allows, busy-wait the rest
        }
        wait = FLIP_SETTLE_US - (esp_timer_get_time() - last_flip_us);
        if (wait > 0) {
            esp_rom_delay_us((uint32_t)wait);
        }
    }

    bool drawn = false;
    if (ppa_client != NULL) {
        ppa_srm_oper_config_t operation = {
            .in =
                {
                    .buffer         = picture,
                    .pic_w          = pic_width,
                    .pic_h          = pic_height,
                    .block_w        = pic_width,
                    .block_h        = pic_height,
                    .block_offset_x = 0,
                    .block_offset_y = 0,
                    .srm_cm         = PPA_SRM_COLOR_MODE_RGB565,
                },
            .out =
                {
                    .buffer         = draw_fb,
                    .buffer_size    = panel_width * panel_height * sizeof(uint16_t),
                    .pic_w          = panel_width,
                    .pic_h          = panel_height,
                    .block_offset_x = offset_x,
                    .block_offset_y = offset_y,
                    .srm_cm         = PPA_SRM_COLOR_MODE_RGB565,
                },
            .rotation_angle = ppa_rotation,
            .scale_x        = (float)scale,
            .scale_y        = (float)scale,
            .mode           = PPA_TRANS_MODE_BLOCKING,
        };
        esp_err_t res = ppa_do_scale_rotate_mirror(ppa_client, &operation);
        if (res == ESP_OK) {
            drawn = true;
        } else {
            ESP_LOGW(TAG, "PPA operation failed (%s), falling back to the CPU", esp_err_to_name(res));
            ppa_unregister_client(ppa_client);
            ppa_client = NULL;
        }
    }

    if (!drawn) {
        present_cpu(picture, draw_fb + offset_y * panel_width + offset_x, panel_width);
    }

    compose_overlay(draw_fb, overlay);

    // For the driver's own buffers this writes the cache back and flips to the
    // buffer instead of copying it. Only the drawn band needs to go out.
    bsp_display_blit(0, offset_y, panel_width, offset_y + blit_height, draw_fb + offset_y * panel_width);
    // A flip completes at once. A copy from the scratch buffer runs in the
    // background, and the next frame must not draw into it before it is done.
    bsp_display_wait(UINT32_MAX);
    last_flip_us = esp_timer_get_time();

    if (panel_fb_back != NULL) {
        uint16_t* previous = panel_fb;
        panel_fb           = panel_fb_back;
        panel_fb_back      = previous;
    }
}

// The present task: it scales, rotates and flips one picture while the game
// renders the next one. On core 1 below the audio task, which can preempt it
// during the short busy wait for a flip to settle.
static TaskHandle_t       present_task    = NULL;
static SemaphoreHandle_t  present_idle    = NULL;
static const uint16_t*    present_picture = NULL;
static display_overlay_t  present_overlay;
static bool               present_has_overlay = false;

static void present_task_entry(void* arg) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        present_now(present_picture, present_has_overlay ? &present_overlay : NULL);
        xSemaphoreGive(present_idle);
    }
}

void display_present_async_overlay(const uint16_t* picture, const display_overlay_t* overlay) {
    if (present_task == NULL) {
        present_idle = xSemaphoreCreateBinary();
        if (present_idle == NULL ||
            xTaskCreatePinnedToCore(present_task_entry, "openlara-present", 4096, NULL, 8, &present_task, 1) != pdPASS) {
            ESP_LOGW(TAG, "No present task, presenting on the caller's thread");
            if (present_idle != NULL) {
                vSemaphoreDelete(present_idle);
                present_idle = NULL;
            }
            present_task = NULL;
            present_now(picture, overlay);
            return;
        }
        xSemaphoreGive(present_idle);
    }

    xSemaphoreTake(present_idle, portMAX_DELAY);  // the previous picture is done
    present_picture     = picture;
    present_has_overlay = overlay != NULL;
    if (overlay != NULL) {
        present_overlay = *overlay;
    }
    xTaskNotifyGive(present_task);
}

void display_present_async(const uint16_t* picture) {
    display_present_async_overlay(picture, NULL);
}

void display_present_wait(void) {
    if (present_idle != NULL) {
        xSemaphoreTake(present_idle, portMAX_DELAY);
        xSemaphoreGive(present_idle);
    }
}

void display_present(const uint16_t* picture) {
    display_present_async(picture);
    display_present_wait();
}
