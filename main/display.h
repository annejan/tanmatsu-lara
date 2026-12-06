// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: BSD-2-Clause

#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/// Set up presenting a landscape RGB565 picture of width x height on the panel.
/// The picture is scaled up by the largest whole factor that fits, rotated to
/// match the panel and centred.
esp_err_t display_init(size_t width, size_t height);

/// Change the size of the pictures display_present() gets, between frames.
esp_err_t display_set_picture_size(size_t width, size_t height);

/// Allocate a picture buffer that display_present() can hand to the PPA as-is.
uint16_t* display_alloc_buffer(size_t width, size_t height);

/// Put a picture on the panel. Blocks until the PPA has finished reading it.
void display_present(const uint16_t* picture);

/// Start putting a picture on the panel and return at once. A task on core 1
/// scales and flips it. Do not write the picture until display_present_wait()
/// returns or the next display_present_async() call has returned.
void display_present_async(const uint16_t* picture);

/// A layer drawn over the picture at the panel's own resolution (the picture
/// size times its scale), such as sharp text over a scaled-up picture. Pixels
/// equal to DISPLAY_OVERLAY_KEY are not drawn. Only the box x0..x1, y0..y1 is
/// read.
#define DISPLAY_OVERLAY_KEY 0xF81F
typedef struct {
    const uint16_t* pixels;
    uint16_t        width, height;
    uint16_t        x0, y0, x1, y1;
} display_overlay_t;

/// display_present_async() with a layer over the picture. The layer is read
/// on the present task too: do not write it until display_present_wait()
/// returns or the next present call has returned.
void display_present_async_overlay(const uint16_t* picture, const display_overlay_t* overlay);

/// Wait until the picture from display_present_async() is on the panel.
void display_present_wait(void);

#ifdef __cplusplus
}
#endif
