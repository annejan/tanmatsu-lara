# OpenLara for Tanmatsu

[OpenLara](https://github.com/XProger/OpenLara), the open source engine for
the classic Tomb Raider games, ported to the Tanmatsu badge (ESP32-P4) by
Nicolai Electronics and Badge.Team.

This port runs the full OpenLara engine, not the cut-down GBA engine. The
ESP32-P4 has no 3D GPU, so OpenLara's software renderer (`gapi/sw.h`) draws
the game. It renders at 400×240 in RGB565. The P4's Pixel Processing
Accelerator (PPA) then scales the picture 2× and rotates it onto the 800×480
panel.

> **Status: early work in progress.** The firmware builds. It has not been
> tested on a badge yet.

## Game data

OpenLara is an engine only. It does not include any game data. You must use
the files from your own copy of Tomb Raider (1996, PC version).

Copy the files to the SD card like this:

```
/openlara/
├── DATA/          ← the DATA folder of the PC game (*.PHD, TITLEH.PCX, ...)
└── audio/1/       ← optional: music as track_02.ogg, track_03.ogg, ...
```

Music must be Ogg Vorbis. This build does not decode MP3.

The software renderer cannot show the cutscene videos, so the app skips them.
You do not need the FMV folder.

The app saves settings and savegames in `/openlara/cache/`.

## Controls

The built-in keyboard and a USB keyboard use OpenLara's PC layout. You can
change it in the game's options menu. A USB gamepad also works.

| Key | Action |
|---|---|
| Arrow keys | Move |
| Alt | Jump |
| Ctrl | Action |
| Space | Draw weapon |
| Shift | Walk |
| C | Look |
| A | Roll |
| Esc | Inventory |
| Enter | Start |
| 5 / 9 | Quick save / quick load |
| Volume keys | Speaker volume |
| F1 | Back to the launcher |

A USB gamepad also works. It uses OpenLara's default gamepad layout, including
both analog sticks.

## Building

You need [ESP-IDF v6.0.2](https://docs.espressif.com/projects/esp-idf/en/v6.0.2/esp32p4/get-started/).
If ESP-IDF is not in `~/.espressif`, write its paths to `.IDF_PATH` and
`.IDF_TOOLS_PATH`.

```sh
make build DEVICE=tanmatsu
```

To put the app on a badge that is connected over USB:

```sh
make badgelink                  # once: get the badgelink tool
make install DEVICE=tanmatsu    # upload the app and its icon
make run DEVICE=tanmatsu        # start it
```

Do not use `make flash`. On a Tanmatsu, the `/dev/ttyACM*` port is the ESP32-C6
radio coprocessor, not the ESP32-P4.

## How it works

| File | Purpose |
|---|---|
| `main/main.cpp` | Starts the badge, mounts the SD card, runs the game thread |
| `main/openlara_tanmatsu.cpp` | Compiles the engine and supplies its OS hooks, input and game loop |
| `main/display.c` | PPA scale and rotate into the panel's double-buffered framebuffers |
| `main/audio.c` | Feeds OpenLara's 44.1 kHz stereo mixer to the codec from a task on core 1 |
| `components/openlara/` | The OpenLara engine (header-only) |

The approach in `display.c` follows the Tanmatsu port of
[TIC-80](https://github.com/nesbox/TIC-80).

### Changes to OpenLara

The engine is vendored from upstream commit
[`3b268ca`](https://github.com/XProger/OpenLara/commit/3b268ca4bf986c380f44a26ffd9218bf6d376249).
It is changed as follows:

- `core.h`: a new `__TANMATSU__` platform that uses the software renderer.
- `gapi/sw.h`: the Tanmatsu uses 16-bit RGB565 colour.
- `sound.h`: MP3 decoding is off for the Tanmatsu.
- These files are removed because this port does not use them: the GBA
  engine (`src/fixed`), the platform ports, the GPU backends, the shaders and
  minimp3.

## Licence

The Tanmatsu port is MIT licensed. The other parts keep their own licences:

| Part | Licence |
|---|---|
| Tanmatsu platform layer (`main/`, `metadata/`) | MIT |
| OpenLara engine (`components/openlara/`) | BSD-2-Clause |
| stb_vorbis | MIT or Unlicense |
| tinf | Zlib |
| USB HID host (`components/badge_hid/`) | MIT, Unlicense or CC0-1.0 (see each file) |
| Build scaffolding from tanmatsu-template | CC0-1.0 |

The project follows the [REUSE](https://reuse.software) specification. See
`REUSE.toml` and `LICENSES/`.

Tomb Raider is a trademark of its owners. This project is not affiliated with
or endorsed by them.
