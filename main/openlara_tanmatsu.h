// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: BSD-2-Clause

#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

// Software render sizes. 400x240 scales exactly 2x to the 800x480 panel and
// is the default. The full panel resolution can be switched on while playing.
#ifndef OPENLARA_WIDTH
#define OPENLARA_WIDTH 400
#endif
#ifndef OPENLARA_HEIGHT
#define OPENLARA_HEIGHT 240
#endif
#define OPENLARA_FULL_WIDTH  800
#define OPENLARA_FULL_HEIGHT 480

enum {
    OPENLARA_OK          = 0,
    OPENLARA_ERR_DISPLAY = -1,
    OPENLARA_ERR_MEMORY  = -2,
    OPENLARA_ERR_NO_DATA = -3,
};

/// Run the game until the player quits. `content_dir` holds the game data
/// (DATA/*.PHD, audio/1/track_XX.ogg, ...), without a trailing slash.
int openlara_run(const char* content_dir, QueueHandle_t input_queue);
