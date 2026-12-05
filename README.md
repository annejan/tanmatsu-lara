# OpenLara for Tanmatsu

[OpenLara](https://github.com/XProger/OpenLara), the open source engine for
the classic Tomb Raider games, ported to the Tanmatsu badge (ESP32-P4) from
Nicolai Electronics and Badge.Team.

This port runs the full OpenLara engine, not the cut-down GBA engine. The
ESP32-P4 has no 3D GPU, so OpenLara's software renderer (`gapi/sw.h`) draws
the game. It renders at 400×240 in RGB565. The P4's Pixel Processing
Accelerator (PPA) then scales the picture 2× and rotates it onto the 800×480
panel.

> **Status: early work in progress.** The app starts on the badge and reads the
> SD card. Gameplay is still being tested.

## Game data

This repository and the app do not include any game data. OpenLara is an
engine only. You must use the files from your own copy of Tomb Raider. The
steps below use the Steam releases. The GOG releases contain the same files.

Copy the files to the SD card like this:

```
/openlara/
├── DATA/          ← the level files (*.PHD), and TITLEH.PCX if you have it
├── audio/1/       ← optional: the music, as Ogg Vorbis (see below for names)
└── cache/         ← the app makes this: settings and savegames
```

Music must be Ogg Vorbis. This build does not decode MP3.

The software renderer cannot show the cutscene videos, so the app skips them.
You do not need the FMV folder.

### From Tomb Raider (1996), the classic release

This release runs the DOS game in DOSBox. The `DATA` folder is inside
`GAME.GOG`, which is a raw CD image with 2352-byte sectors. Convert it to an
ISO image, then extract `DATA` from it with 7-Zip:

```sh
cd "$HOME/.local/share/Steam/steamapps/common/Tomb Raider (I)"
python3 - GAME.GOG /tmp/tr1.iso <<'EOF'
import sys
with open(sys.argv[1], "rb") as src, open(sys.argv[2], "wb") as dst:
    while sector := src.read(2352):
        dst.write(sector[16:16 + 2048])
EOF
7z x /tmp/tr1.iso DATA -o/path/to/sd/openlara
```

The music is in `02.mp3` to `10.mp3`. These names are CD track numbers.
OpenLara finds CD tracks by a three-digit name, so convert them to `002.ogg`
to `010.ogg`:

```sh
for n in 02 03 04 05 06 07 08 09 10; do
    ffmpeg -i $n.mp3 -c:a libvorbis -q:a 4 /path/to/sd/openlara/audio/1/0$n.ogg
done
```

This release has only these nine tracks: the title theme, the level ambience
and a few others. Some music cues are silent.

### From Tomb Raider I-III Remastered

The Remastered release keeps the original level files next to its new HD
assets. The levels in `1/DATA/*.PHD` are the classic ones with small fixes,
and OpenLara loads them. OpenLara cannot use the HD assets: `TEX/`, `PIX/`,
`FMV/` and the `.TRG`, `.PDP`, `.MAP` and `.TEX` files.

`1/TRACKS/` has the full soundtrack as Ogg Vorbis. These names are OpenLara's
own game track numbers, so they become `track_NN.ogg`. `TRACKS/EN/` has Lara's
spoken lines in English. `DE/`, `FR/` and the other folders have the same
lines in other languages.

```sh
R="$HOME/.local/share/Steam/steamapps/common/Tomb Raider I-III Remastered/1"
SD=/path/to/sd/openlara
mkdir -p "$SD/DATA" "$SD/audio/1"
cp "$R"/DATA/*.PHD "$SD/DATA/"
for f in "$R"/TRACKS/[0-9]*.OGG "$R"/TRACKS/EN/[0-9]*.OGG; do
    n=$(basename "$f" .OGG)
    cp "$f" "$SD/audio/1/track_$(printf %02d "$n").ogg"
done
```

The Remastered release has no `TITLEH.PCX`, so the title screen has no
picture. If you also have the classic release, copy its `DATA/TITLEH.PCX`.

### Tomb Raider II and III

These are not tested yet. Put only one game in `/openlara`: if
`DATA/GYM.PHD` is there, the app starts Tomb Raider 1. For Tomb Raider III,
OpenLara plays music only from `cdaudio.wad`, so the Remastered Ogg tracks do
not play.

## Controls

The built-in keyboard and a USB keyboard use OpenLara's PC layout. You can
change it in the game's options menu.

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
| F2 | Show or hide the frame rate |
| F3 | Switch between 400×240 and the full 800×480 resolution |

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
- `inventory.h`: with the software renderer, the logo and cutscene videos are
  skipped, and the title picture is copied straight into the framebuffer.
- `gapi/sw.h`: the depth buffer is on, with 16-bit depth over the full z
  range. Depth test and write follow the engine's render state.
- `gapi/sw.h`: polygons are clipped at the near plane and at a guard band
  around the screen, instead of being dropped or having their corners clamped.
- `ui.h`: the pickup models in the HUD get a fresh depth buffer.
- `utils.h`: the content folder is listed once at start, so a missing music or
  speech track does not cost hundreds of lookups on the SD card.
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
