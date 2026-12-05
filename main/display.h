// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT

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

#ifdef __cplusplus
}
#endif
