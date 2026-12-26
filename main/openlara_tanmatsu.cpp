// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: BSD-2-Clause
//
// OpenLara platform layer for the Tanmatsu.
//
// OpenLara is header-only: including game.h here compiles the whole engine
// into this translation unit, with the software rasterizer (gapi/sw.h)
// drawing RGB565 into a buffer the PPA then scales and rotates onto the panel.

#include "game.h"

#include <atomic>
#include <sys/stat.h>
#include <sys/types.h>

extern "C" {
#include "audio.h"
#include "badge_hid_host.h"
#include "bsp/device.h"
#include "bsp/input.h"
#include "display.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
}

#include "openlara_tanmatsu.h"

static const char* TAG = "openlara";

// ---------------------------------------------------------------------------
// OS hooks the engine expects

int osGetTimeMS() {
    return int(esp_timer_get_time() / 1000);
}

bool osJoyReady(int index) {
    return index == 0;
}

void osJoyVibrate(int index, float L, float R) {
    (void)index;
    (void)L;
    (void)R;
}

// ---------------------------------------------------------------------------
// Sound: the mixer runs on the audio task, the engine guards it with its own
// mutex (Sound::lock via OS_PTHREAD_MT).

static void sound_fill(int16_t* samples, int frames) {
    Sound::fill(reinterpret_cast<Sound::Frame*>(samples), frames);
}

// The engine tells the game when a sound has finished from inside Sound::fill.
// For a music cue that starts the level's ambient track: SD reads of a whole
// .ogg and Vorbis setup, which must not run on the audio task (stack, and I2S
// underruns while it holds the mixer lock). The pointer is parked here and
// handed to the game on its own thread. It is only compared with the current
// track, never dereferenced, so one slot is enough and a stale one is harmless.
static std::atomic<Sound::Sample*> finished_sample{nullptr};

static void sound_finished(Sound::Sample* sample) {
    finished_sample.store(sample, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// Input
//
// The built-in keyboard and USB keyboards (via badge_hid) arrive as scancodes, mapped onto the
// PC key layout OpenLara already knows (arrows, Ctrl, Alt, Shift, Space, ...),
// so its own control remapping works unchanged. The BSP also sends navigation
// events for most keys; those are only used for the keys that have no
// scancode: volume, and F1 to go back to the launcher.
//
// USB gamepads are read from the HID host's state every frame, which carries
// all buttons and both sticks rather than only the navigation subset.

static InputKey scancode_to_key(uint32_t scancode) {
    switch (scancode) {
        case BSP_INPUT_SCANCODE_ESC: return ikEscape;
        case BSP_INPUT_SCANCODE_1: return ik1;
        case BSP_INPUT_SCANCODE_2: return ik2;
        case BSP_INPUT_SCANCODE_3: return ik3;
        case BSP_INPUT_SCANCODE_4: return ik4;
        case BSP_INPUT_SCANCODE_5: return ik5;
        case BSP_INPUT_SCANCODE_6: return ik6;
        case BSP_INPUT_SCANCODE_7: return ik7;
        case BSP_INPUT_SCANCODE_8: return ik8;
        case BSP_INPUT_SCANCODE_9: return ik9;
        case BSP_INPUT_SCANCODE_0: return ik0;
        case BSP_INPUT_SCANCODE_MINUS: return ikMinus;
        case BSP_INPUT_SCANCODE_EQUAL: return ikPlus;
        case BSP_INPUT_SCANCODE_BACKSPACE: return ikBack;
        case BSP_INPUT_SCANCODE_TAB: return ikTab;
        case BSP_INPUT_SCANCODE_Q: return ikQ;
        case BSP_INPUT_SCANCODE_W: return ikW;
        case BSP_INPUT_SCANCODE_E: return ikE;
        case BSP_INPUT_SCANCODE_R: return ikR;
        case BSP_INPUT_SCANCODE_T: return ikT;
        case BSP_INPUT_SCANCODE_Y: return ikY;
        case BSP_INPUT_SCANCODE_U: return ikU;
        case BSP_INPUT_SCANCODE_I: return ikI;
        case BSP_INPUT_SCANCODE_O: return ikO;
        case BSP_INPUT_SCANCODE_P: return ikP;
        case BSP_INPUT_SCANCODE_LEFTBRACE: return ikLSB;
        case BSP_INPUT_SCANCODE_RIGHTBRACE: return ikRSB;
        case BSP_INPUT_SCANCODE_ENTER: return ikEnter;
        case BSP_INPUT_SCANCODE_ESCAPED_KPENTER: return ikEnter;
        case BSP_INPUT_SCANCODE_LEFTCTRL: return ikCtrl;
        case BSP_INPUT_SCANCODE_ESCAPED_RCTRL: return ikCtrl;
        case BSP_INPUT_SCANCODE_A: return ikA;
        case BSP_INPUT_SCANCODE_S: return ikS;
        case BSP_INPUT_SCANCODE_D: return ikD;
        case BSP_INPUT_SCANCODE_F: return ikF;
        case BSP_INPUT_SCANCODE_G: return ikG;
        case BSP_INPUT_SCANCODE_H: return ikH;
        case BSP_INPUT_SCANCODE_J: return ikJ;
        case BSP_INPUT_SCANCODE_K: return ikK;
        case BSP_INPUT_SCANCODE_L: return ikL;
        case BSP_INPUT_SCANCODE_SEMICOLON: return ikColon;
        case BSP_INPUT_SCANCODE_APOSTROPHE: return ikApos;
        case BSP_INPUT_SCANCODE_GRAVE: return ikTilda;
        case BSP_INPUT_SCANCODE_LEFTSHIFT: return ikShift;
        case BSP_INPUT_SCANCODE_RIGHTSHIFT: return ikShift;
        case BSP_INPUT_SCANCODE_BACKSLASH: return ikBSlash;
        case BSP_INPUT_SCANCODE_Z: return ikZ;
        case BSP_INPUT_SCANCODE_X: return ikX;
        case BSP_INPUT_SCANCODE_C: return ikC;
        case BSP_INPUT_SCANCODE_V: return ikV;
        case BSP_INPUT_SCANCODE_B: return ikB;
        case BSP_INPUT_SCANCODE_N: return ikN;
        case BSP_INPUT_SCANCODE_M: return ikM;
        case BSP_INPUT_SCANCODE_COMMA: return ikComma;
        case BSP_INPUT_SCANCODE_DOT: return ikDot;
        case BSP_INPUT_SCANCODE_SLASH: return ikSlash;
        case BSP_INPUT_SCANCODE_LEFTALT: return ikAlt;
        case BSP_INPUT_SCANCODE_ESCAPED_RALT: return ikAlt;
        case BSP_INPUT_SCANCODE_SPACE: return ikSpace;
        case BSP_INPUT_SCANCODE_F2: return ikF2;
        case BSP_INPUT_SCANCODE_F3: return ikF3;
        case BSP_INPUT_SCANCODE_F4: return ikF4;
        case BSP_INPUT_SCANCODE_F5: return ikF5;
        case BSP_INPUT_SCANCODE_F6: return ikF6;
        case BSP_INPUT_SCANCODE_F7: return ikF7;
        case BSP_INPUT_SCANCODE_F8: return ikF8;
        case BSP_INPUT_SCANCODE_F9: return ikF9;
        case BSP_INPUT_SCANCODE_F10: return ikF10;
        case BSP_INPUT_SCANCODE_F11: return ikF11;
        case BSP_INPUT_SCANCODE_F12: return ikF12;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_UP: return ikUp;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN: return ikDown;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_LEFT: return ikLeft;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT: return ikRight;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_HOME: return ikHome;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_END: return ikEnd;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_PGUP: return ikPrev;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_PGDN: return ikNext;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_INSERT: return ikIns;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_DEL: return ikDel;
        case BSP_INPUT_SCANCODE_KP0: return ikN0;
        case BSP_INPUT_SCANCODE_KP1: return ikN1;
        case BSP_INPUT_SCANCODE_KP2: return ikN2;
        case BSP_INPUT_SCANCODE_KP3: return ikN3;
        case BSP_INPUT_SCANCODE_KP4: return ikN4;
        case BSP_INPUT_SCANCODE_KP5: return ikN5;
        case BSP_INPUT_SCANCODE_KP6: return ikN6;
        case BSP_INPUT_SCANCODE_KP7: return ikN7;
        case BSP_INPUT_SCANCODE_KP8: return ikN8;
        case BSP_INPUT_SCANCODE_KP9: return ikN9;
        case BSP_INPUT_SCANCODE_KPPLUS: return ikNAdd;
        case BSP_INPUT_SCANCODE_KPMINUS: return ikNSub;
        case BSP_INPUT_SCANCODE_KPASTERISK: return ikNMul;
        case BSP_INPUT_SCANCODE_KPDOT: return ikNDot;
        default: return ikNone;
    }
}

static QueueHandle_t input_queue = nullptr;

// Test switches on the coloured keys: F2 shows the frame rate, F3 switches
// between the default and the full panel resolution.
static bool show_fps          = false;  // F2 shows it
static bool resolution_toggle = false;

// Returns false when the player asked to leave.
static bool poll_input(void) {
    bsp_input_event_t event;
    while (xQueueReceive(input_queue, &event, 0) == pdTRUE) {
        switch (event.type) {
            case INPUT_EVENT_TYPE_SCANCODE: {
                uint32_t raw     = event.args_scancode.scancode;
                bool     pressed = (raw & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) == 0;
                InputKey key     = scancode_to_key(raw & ~BSP_INPUT_SCANCODE_RELEASE_MODIFIER);
                if (key != ikNone) {
                    Input::setDown(key, pressed);
                }
                break;
            }
            case INPUT_EVENT_TYPE_NAVIGATION: {
                bsp_input_navigation_key_t key   = event.args_navigation.key;
                bool                       state = event.args_navigation.state;
                if (key == BSP_INPUT_NAVIGATION_KEY_F1 && state) {
                    return false;
                }
                if (key == BSP_INPUT_NAVIGATION_KEY_F2 && state) {
                    show_fps = !show_fps;
                }
                if (key == BSP_INPUT_NAVIGATION_KEY_F3 && state) {
                    resolution_toggle = true;  // applied between frames
                }
                if ((key == BSP_INPUT_NAVIGATION_KEY_VOLUME_UP || key == BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN) &&
                    state) {
                    audio_set_volume(audio_get_volume() + (key == BSP_INPUT_NAVIGATION_KEY_VOLUME_UP ? 5 : -5));
                }
                break;
            }
            default:
                break;
        }
    }
    return true;
}

static float stick_axis(uint8_t value) {
    float v = (float(value) - 128.0f) / 127.0f;
    if (v > -0.2f && v < 0.2f) return 0.0f;  // dead zone
    return clamp(v, -1.0f, 1.0f);
}

static uint32_t last_gamepad_sequence = 0;

static void poll_gamepad(void) {
    badge_hid_state_t state;
    badge_hid_get_state(&state);
    if (state.sequence == last_gamepad_sequence) {
        return;
    }
    last_gamepad_sequence = state.sequence;

    // Not state.device_connected: that goes when any USB device goes, also the
    // mouse next to a gamepad that stays. gamepad_seen is the gamepad's own.
    if (!state.gamepad_seen) {
        // Unplugged: centre the sticks too, or Lara keeps running.
        Input::setJoyPos(0, jkL, vec2(0.0f));
        Input::setJoyPos(0, jkR, vec2(0.0f));
        Input::setJoyPos(0, jkLT, vec2(0.0f));
        Input::setJoyPos(0, jkRT, vec2(0.0f));
        for (int key = jkNone + 1; key < jkMAX; key++) {
            Input::setJoyDown(0, JoyKey(key), false);
        }
        return;
    }

    const gamepad_report_t& pad = state.gamepad;
    Input::setJoyDown(0, jkA, pad.buttons.a);
    Input::setJoyDown(0, jkB, pad.buttons.b);
    Input::setJoyDown(0, jkX, pad.buttons.x);
    Input::setJoyDown(0, jkY, pad.buttons.y);
    Input::setJoyDown(0, jkLB, pad.buttons.l1);
    Input::setJoyDown(0, jkRB, pad.buttons.r1);
    Input::setJoyDown(0, jkL, pad.buttons.l3);
    Input::setJoyDown(0, jkR, pad.buttons.r3);
    Input::setJoyDown(0, jkSelect, pad.buttons.select);
    Input::setJoyDown(0, jkStart, pad.buttons.start);
    // The d-pad only: the bitfield's directions also include the left stick,
    // which goes in as an analog axis below.
    Input::setJoyDown(0, jkUp, pad.dpad_up);
    Input::setJoyDown(0, jkDown, pad.dpad_down);
    Input::setJoyDown(0, jkLeft, pad.dpad_left);
    Input::setJoyDown(0, jkRight, pad.dpad_right);
    Input::setJoyPos(0, jkL, vec2(stick_axis(pad.lx), stick_axis(pad.ly)));
    Input::setJoyPos(0, jkR, vec2(stick_axis(pad.rx), stick_axis(pad.ry)));
    // Analog triggers are not parsed by the HID host yet; the digital L2/R2
    // buttons stand in for them.
    Input::setJoyPos(0, jkLT, vec2(pad.buttons.l2 ? 1.0f : float(pad.lt) / 255.0f, 0.0f));
    Input::setJoyPos(0, jkRT, vec2(pad.buttons.r2 ? 1.0f : float(pad.rt) / 255.0f, 0.0f));
}

// ---------------------------------------------------------------------------
// Frame rate overlay

// 3x5 glyphs, one row per nibble, most significant bit on the left
static const uint8_t overlay_font[][5] = {
    {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 3, 1, 7}, {5, 5, 7, 1, 1},  // 0-4
    {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7},  // 5-9
    {0, 0, 0, 0, 2},                                                                      // .
    {0, 5, 2, 5, 0},                                                                      // x
    {0, 0, 0, 0, 0},                                                                      // space
};

// Clear a box of a UI layer: the key colour lets the picture show through
static void fill_ui_layer(uint16_t* layer, const short4& box) {
    if (box.x >= box.z || box.y >= box.w) {
        return;
    }
    for (int y = box.y; y < box.w; y++) {
        uint16_t* row = layer + y * OPENLARA_FULL_WIDTH;
        for (int x = box.x; x < box.z; x++) {
            row[x] = DISPLAY_OVERLAY_KEY;
        }
    }
}

static void draw_overlay(uint16_t* picture, int width, int height, const char* text) {
    const int scale = width / 200;  // the same size on the panel at either resolution
    const int cell  = 4 * scale;
    int       len   = (int)strlen(text);
    int       x0    = 2 * scale;
    int       y0    = height - 7 * scale;
    // Black backing, so the digits read on any background
    for (int y = y0 - scale; y < y0 + 6 * scale && y < height; y++) {
        for (int x = x0 - scale; x < x0 + len * cell && x < width; x++) {
            picture[y * width + x] = 0;
        }
    }
    for (int i = 0; i < len; i++) {
        char c     = text[i];
        int  glyph = (c >= '0' && c <= '9') ? c - '0' : (c == '.' ? 10 : (c == 'x' ? 11 : 12));
        for (int row = 0; row < 5; row++) {
            for (int col = 0; col < 3; col++) {
                if (!(overlay_font[glyph][row] & (4 >> col))) continue;
                for (int dy = 0; dy < scale; dy++) {
                    uint16_t* out = picture + (y0 + row * scale + dy) * width + x0 + i * cell + col * scale;
                    for (int dx = 0; dx < scale; dx++) {
                        out[dx] = 0xFFE0;  // yellow
                    }
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Game loop

static void make_dir(const char* path) {
    struct stat st;
    if (stat(path, &st) != 0) {
        mkdir(path, 0777);
    }
}

int openlara_run(const char* content_dir, QueueHandle_t queue) {
    input_queue = queue;

    snprintf(contentDir, sizeof(contentDir), "%s/", content_dir);
    snprintf(cacheDir, sizeof(cacheDir), "%s/cache/", content_dir);
    make_dir(content_dir);
    char dir[255];
    snprintf(dir, sizeof(dir), "%s/cache", content_dir);
    make_dir(dir);
    strcpy(saveDir, cacheDir);

    if (display_init(OPENLARA_WIDTH, OPENLARA_HEIGHT) != ESP_OK) {
        return OPENLARA_ERR_DISPLAY;
    }
    // Two pictures, big enough for either resolution: the game draws one while
    // the other is scaled onto the panel
    uint16_t* pictures[2] = {display_alloc_buffer(OPENLARA_FULL_WIDTH, OPENLARA_FULL_HEIGHT),
                             display_alloc_buffer(OPENLARA_FULL_WIDTH, OPENLARA_FULL_HEIGHT)};
    if (pictures[0] == nullptr || pictures[1] == nullptr) {
        ESP_LOGE(TAG, "No memory for the %dx%d pictures", OPENLARA_FULL_WIDTH, OPENLARA_FULL_HEIGHT);
        heap_caps_free(pictures[0]);
        heap_caps_free(pictures[1]);
        return OPENLARA_ERR_MEMORY;
    }
    int       current = 0;
    uint16_t* picture = pictures[current];

    Core::width   = OPENLARA_WIDTH;
    Core::height  = OPENLARA_HEIGHT;
    Core::defLang = 0;

    // List the game files once; every "does this exist" is then answered from memory
    Stream::init();
    ESP_LOGI(TAG, "%d content files", Stream::fileList.length);

    TR::Version version = TR::getGameVersion();
    if (version == TR::VER_UNKNOWN) {
        ESP_LOGE(TAG, "No game data found in %s", content_dir);
        Stream::deinit();
        heap_caps_free(pictures[0]);
        heap_caps_free(pictures[1]);
        return OPENLARA_ERR_NO_DATA;
    }

    ESP_LOGI(TAG, "Starting, free internal %u, PSRAM %u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

    GAPI::swColor = picture;  // before Game::init, in case it draws a loading screen
    Game::init((const char*)nullptr);
    if (Core::isQuit) {
        // The title level could not be loaded
        ESP_LOGE(TAG, "Could not load the title level");
        Game::deinit();
        Stream::deinit();
        heap_caps_free(pictures[0]);
        heap_caps_free(pictures[1]);
        return OPENLARA_ERR_NO_DATA;
    }

    GAPI::resize();
    GAPI::swColor = picture;
    Sound::callback = sound_finished;  // Game::init installed Game::stopChannel

    audio_start(sound_fill);

    int64_t fps_time   = esp_timer_get_time();
    int     fps_frames = 0;
    int64_t shown_time   = fps_time;
    int     shown_frames = 0;
    char    fps_text[24] = "";

    // Where the frame time goes, in microseconds, summed over the log period
    int64_t prof_update = 0, prof_render = 0, prof_overlay = 0, prof_present = 0;

    // The UI layers, one per picture: at 400x240 the text is drawn into these
    // at 800x480 and put over the scaled-up picture (display.c). Without the
    // memory for them, text stays in the picture.
    uint16_t* ui_layers[2] = {display_alloc_buffer(OPENLARA_FULL_WIDTH, OPENLARA_FULL_HEIGHT),
                              display_alloc_buffer(OPENLARA_FULL_WIDTH, OPENLARA_FULL_HEIGHT)};
    short4    ui_boxes[2]  = {short4(0, 0, 0, 0), short4(0, 0, 0, 0)};  // drawn last time
    if (ui_layers[0] == nullptr || ui_layers[1] == nullptr) {
        ESP_LOGW(TAG, "No memory for the UI layers, text is drawn at the picture size");
        heap_caps_free(ui_layers[0]);
        heap_caps_free(ui_layers[1]);
        ui_layers[0] = ui_layers[1] = nullptr;
    } else {
        for (int i = 0; i < 2; i++) {
            fill_ui_layer(ui_layers[i], short4(0, 0, OPENLARA_FULL_WIDTH, OPENLARA_FULL_HEIGHT));
        }
    }
    GAPI::swOverlayWidth  = OPENLARA_FULL_WIDTH;
    GAPI::swOverlayHeight = OPENLARA_FULL_HEIGHT;

    while (!Core::isQuit) {
        if (!poll_input()) {
            break;
        }
        poll_gamepad();

        if (Sound::Sample* sample = finished_sample.exchange(nullptr, std::memory_order_relaxed)) {
            Game::stopChannel(sample);
        }

        if (resolution_toggle) {
            resolution_toggle = false;
            bool full     = Core::width != OPENLARA_FULL_WIDTH;
            Core::width   = full ? OPENLARA_FULL_WIDTH : OPENLARA_WIDTH;
            Core::height  = full ? OPENLARA_FULL_HEIGHT : OPENLARA_HEIGHT;
            display_present_wait();  // the present task reads the old size
            GAPI::resize();          // depth buffer for the new size
            GAPI::swColor      = picture;
            GAPI::swColorPrev  = nullptr;  // the old frame has the old size
            GAPI::swColorStale = false;
            display_set_picture_size(Core::width, Core::height);
            shown_time   = esp_timer_get_time();
            shown_frames = 0;
            fps_text[0]  = 0;
        }

        int64_t t0 = esp_timer_get_time();
        if (Game::update()) {
            int64_t t1 = esp_timer_get_time();
            // The UI layer, at the half resolution only. It was last shown two
            // frames ago, so the present task is done with it: clear what was drawn.
            uint16_t* ui_layer = Core::width == OPENLARA_WIDTH ? ui_layers[current] : nullptr;
            if (ui_layer != nullptr) {
                fill_ui_layer(ui_layer, ui_boxes[current]);
            }
            GAPI::swOverlay    = ui_layer;
            GAPI::swOverlayBox = short4(OPENLARA_FULL_WIDTH, OPENLARA_FULL_HEIGHT, 0, 0);
            Game::render();
            GAPI::swOverlay = nullptr;  // text outside a frame goes into the picture
            int64_t t2 = esp_timer_get_time();
            GAPI::swFreshen();  // a frame that drew nothing still shows the last one
            if (show_fps && fps_text[0]) {
                draw_overlay(picture, Core::width, Core::height, fps_text);
            }
            int64_t t3 = esp_timer_get_time();
            if (ui_layer != nullptr) {
                const short4& box = GAPI::swOverlayBox;
                ui_boxes[current] = box;
                display_overlay_t overlay = {
                    .pixels = ui_layer,
                    .width  = OPENLARA_FULL_WIDTH,
                    .height = OPENLARA_FULL_HEIGHT,
                    .x0     = uint16_t(box.x < box.z ? box.x : 0),
                    .y0     = uint16_t(box.y < box.w ? box.y : 0),
                    .x1     = uint16_t(box.x < box.z ? box.z : 0),
                    .y1     = uint16_t(box.y < box.w ? box.w : 0),
                };
                display_present_async_overlay(picture, &overlay);
            } else {
                display_present_async(picture);
            }
            // Draw the next frame into the other picture while this one goes out
            GAPI::swColorPrev  = picture;
            current            = 1 - current;
            picture            = pictures[current];
            GAPI::swColor      = picture;
            GAPI::swColorStale = true;
            int64_t t4 = esp_timer_get_time();
            prof_update += t1 - t0;
            prof_render += t2 - t1;
            prof_overlay += t3 - t2;
            prof_present += t4 - t3;
            fps_frames++;
            shown_frames++;
        } else {
            vTaskDelay(1);
        }

        int64_t now = esp_timer_get_time();
        if (now - shown_time >= 1000000) {
            snprintf(fps_text, sizeof(fps_text), "%.1f %dx%d", shown_frames * 1000000.0 / double(now - shown_time),
                     Core::width, Core::height);
            shown_time   = now;
            shown_frames = 0;
        }
        if (now - fps_time >= 5000000) {
            // A release build logs warnings and errors only (main.cpp), so not this
            ESP_LOGI(TAG, "%.1f fps, free internal %u, PSRAM %u", fps_frames * 1000000.0 / double(now - fps_time),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
#ifndef OPENLARA_RELEASE
            if (fps_frames > 0) {
                // Per frame, in milliseconds. Transform and raster are part of render.
                double n   = fps_frames;
                double mhz = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ * 1000.0;
                ESP_LOGI(TAG, "ms/frame: update %.2f render %.2f (transform %.2f raster %.2f) overlay %.2f present %.2f; %.0f prims %.0f draws",
                         prof_update / 1000.0 / n, prof_render / 1000.0 / n, GAPI::swProfTransform / mhz / n,
                         GAPI::swProfRaster / mhz / n, prof_overlay / 1000.0 / n, prof_present / 1000.0 / n,
                         GAPI::swProfPrims / n, GAPI::swProfCalls / n);
            }
            prof_update = prof_render = prof_overlay = prof_present = 0;
            GAPI::swProfTransform = GAPI::swProfRaster = 0;
            GAPI::swProfPrims = GAPI::swProfCalls = 0;
#endif
            fps_time   = now;
            fps_frames = 0;
        }
    }

    display_present_wait();
    heap_caps_free(ui_layers[0]);
    heap_caps_free(ui_layers[1]);
    audio_stop();
    Game::deinit();
    Stream::deinit();
    heap_caps_free(pictures[0]);
    heap_caps_free(pictures[1]);
    return OPENLARA_OK;
}
