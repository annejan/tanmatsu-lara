// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT-0
//
// The dr_mp3 implementation, in its own translation unit like stb_vorbis.c.
// No stdio: OpenLara reads the whole file and decodes it from memory.
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "dr_mp3.h"
