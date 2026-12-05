// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: BSD-2-Clause
//
// A copy of the log on the SD card. The P4 has no serial console on the
// Tanmatsu, so this is the way to see what happened after a run: fetch the
// file over badgelink or with a card reader.

#pragma once

#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Start copying the log to `path`. The previous log is kept as `old_path`.
void sdlog_start(const char* path, const char* old_path);

/// Stop copying and close the file.
void sdlog_stop(void);

/// printf that goes to the console and, once started, to the file.
int sdlog_printf(const char* format, ...) __attribute__((format(printf, 1, 2)));

#ifdef __cplusplus
}
#endif
