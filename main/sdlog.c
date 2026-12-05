// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: BSD-2-Clause

#include "sdlog.h"

#include <stdio.h>
#include <unistd.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static FILE*             log_file  = NULL;
static SemaphoreHandle_t log_lock  = NULL;
static vprintf_like_t    old_vprintf = NULL;

static int sdlog_vprintf(const char* format, va_list args) {
    va_list copy;
    va_copy(copy, args);
    int written = vprintf(format, args);

    // Never wait from a context that cannot block, and never long: a lost
    // line is better than a stalled audio task.
    if (log_file != NULL && log_lock != NULL && xSemaphoreTake(log_lock, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (log_file != NULL) {
            vfprintf(log_file, format, copy);
            fflush(log_file);
            // Errors and warnings on the card at once, so the last ones before a
            // crash survive. Not every line: a sync can take milliseconds.
            if (format[0] == 'E' || format[0] == 'W') {
                fsync(fileno(log_file));
            }
        }
        xSemaphoreGive(log_lock);
    }
    va_end(copy);
    return written;
}

int sdlog_printf(const char* format, ...) {
    va_list args;
    va_start(args, format);
    int written = sdlog_vprintf(format, args);
    va_end(args);
    return written;
}

void sdlog_start(const char* path, const char* old_path) {
    if (log_lock == NULL) {
        log_lock = xSemaphoreCreateMutex();
    }
    if (old_path != NULL) {
        remove(old_path);
        rename(path, old_path);
    }
    FILE* file = fopen(path, "w");
    if (file == NULL) {
        return;
    }
    xSemaphoreTake(log_lock, portMAX_DELAY);
    log_file = file;
    xSemaphoreGive(log_lock);
    old_vprintf = esp_log_set_vprintf(sdlog_vprintf);
}

void sdlog_stop(void) {
    if (log_lock == NULL) {
        return;
    }
    if (old_vprintf != NULL) {
        esp_log_set_vprintf(old_vprintf);
        old_vprintf = NULL;
    }
    xSemaphoreTake(log_lock, portMAX_DELAY);
    if (log_file != NULL) {
        fclose(log_file);
        log_file = NULL;
    }
    xSemaphoreGive(log_lock);
}
