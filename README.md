# OpenLara for Tanmatsu

[OpenLara](https://github.com/XProger/OpenLara), the open source engine for
the classic Tomb Raider games, ported to the Tanmatsu badge (ESP32-P4) from
Nicolai Electronics and Badge.Team.

This port runs the full OpenLara engine, not the cut-down GBA engine. The
ESP32-P4 has no 3D GPU, so OpenLara's software renderer (`gapi/sw.h`) draws
the game. It renders at 400×240 in RGB565. The P4's Pixel Processing
Accelerator (PPA) then scales the picture 2× and rotates it onto the 800×480
panel.

> **Status: work in progress.** Tomb Raider 1 plays. Tomb Raider II and III
> start and play, but OpenLara does not have all of their moves and vehicles
> yet (see below).

The app also runs on the Konsool, which is the same hardware. It is tested
on the Tanmatsu only.

## Installing

Install OpenLara from the app repository in the badge's launcher, once
[the pull request](https://github.com/Nicolai-Electronics/app-repository/pull/239)
that adds it is merged. Or build it and put it on the badge yourself (see
[Building](#building)). Then copy your game data to the SD card.

## Game data

This repository and the app do not include any game data. OpenLara is an
engine only. You must use the files from your own copy of Tomb Raider. The
steps below use the Steam releases. The GOG releases contain the same files.

Copy the files to the SD card like this:

```
/openlara/
├── DATA/          ← Tomb Raider 1: the level files (*.PHD), and TITLEH.PCX if you have it
├── audio/1/       ← optional: the music, as MP3 or Ogg Vorbis (see below for names)
├── FMV/           ← optional: the cutscene videos
├── cache/         ← the app makes this: settings and savegames
├── TR2/           ← optional: Tomb Raider II, with its own DATA/, audio/ and cache/
├── TR3/           ← optional: Tomb Raider III
└── log.txt        ← the app writes its log here (the previous one is log.old.txt)
```

Tomb Raider 1 can also go in `/openlara/TR1/` instead. When the card holds
more than one game, the app asks which one to start, and remembers the
choice. With one game, it starts that game.

Music can be MP3 or Ogg Vorbis. When a track is there in both formats, the app
plays the Ogg file.

The cutscene videos are optional. Without the `FMV` folder, the app skips
them. They are large (120 to 250 MB for each game), so copy them with a card
reader.

### From Tomb Raider (1996), the classic release

This release runs the DOS game in DOSBox. The `DATA` and `FMV` folders are
inside `GAME.GOG`, which is a raw CD image with 2352-byte sectors. Convert it
to an ISO image, then extract the folders from it with 7-Zip:

```sh
cd "$HOME/.local/share/Steam/steamapps/common/Tomb Raider (I)"
python3 - GAME.GOG /tmp/tr1.iso <<'EOF'
import sys
with open(sys.argv[1], "rb") as src, open(sys.argv[2], "wb") as dst:
    while sector := src.read(2352):
        dst.write(sector[16:16 + 2048])
EOF
7z x /tmp/tr1.iso DATA FMV -o/path/to/sd/openlara
```

The music is in `02.mp3` to `10.mp3`, by CD track number. Copy them as they
are:

```sh
mkdir -p /path/to/sd/openlara/audio/1
cp [01][0-9].mp3 /path/to/sd/openlara/audio/1/
```

This release has only these nine tracks: the title theme, the level ambience
and a few others. Some music cues are silent.

### From Tomb Raider I-III Remastered

The Remastered release keeps the original level files next to its new HD
assets. The levels in `1/DATA/*.PHD` are the classic ones with small fixes,
and OpenLara loads them. `1/FMV/OG/` has the original cutscene videos, in
the PlayStation format, and OpenLara plays them. The classic release has the
same videos at half the size (119 MB), and the Core Design logo too. OpenLara cannot use the HD
assets: `TEX/`, `PIX/`, `FMV/HD/` and the `.TRG`, `.PDP`, `.MAP` and `.TEX`
files.

`1/TRACKS/` has the full soundtrack as Ogg Vorbis. These names are OpenLara's
own game track numbers, so they become `track_NN.ogg`. `TRACKS/EN/` has Lara's
spoken lines in English. `DE/`, `FR/` and the other folders have the same
lines in other languages.

```sh
R="$HOME/.local/share/Steam/steamapps/common/Tomb Raider I-III Remastered/1"
SD=/path/to/sd/openlara
mkdir -p "$SD/DATA" "$SD/audio/1" "$SD/FMV"
cp "$R"/DATA/*.PHD "$SD/DATA/"
cp "$R"/FMV/OG/*.FMV "$SD/FMV/"    # or the classic release's FMV/*.RPL
for f in "$R"/TRACKS/[0-9]*.OGG "$R"/TRACKS/EN/[0-9]*.OGG; do
    n=$(basename "$f" .OGG)
    cp "$f" "$SD/audio/1/track_$(printf %02d "$n").ogg"
done
```

The Remastered release has no `TITLEH.PCX`, so the title screen has no
picture. If you also have the classic release, copy its `DATA/TITLEH.PCX`.

### Tomb Raider II

From the classic Steam release `Tomb Raider (II)`: copy the level files, the
sounds and the title picture from `data/`, and the music from `music/`. The
music names are game track numbers, and the app finds them as they are.

```sh
T="$HOME/.local/share/Steam/steamapps/common/Tomb Raider (II)"
SD=/path/to/sd/openlara/TR2
mkdir -p "$SD/DATA" "$SD/audio/2" "$SD/FMV"
cp "$T"/data/*.[Tt][Rr]2 "$T/data/MAIN.SFX" "$T/data/TITLE.PCX" "$SD/DATA/"
cp "$T"/fmv/*.RPL "$SD/FMV/"
cp "$T"/music/*.mp3 "$SD/audio/2/"
```

OpenLara does not have the vehicles yet: the boat in Venice and the snowmobile.

### Tomb Raider III

From the classic Steam release `TombRaider (III)`: copy `data/`, `cuts/`,
`fmv/` and the pictures in `pix/`. Its music is in `audio/cdaudio.wad` (229 MB). This
port can also play Ogg tracks by game track number, so the smaller tracks of
the Remastered release (`3/TRACKS/`) can be used instead.

```sh
T="$HOME/.local/share/Steam/steamapps/common/TombRaider (III)"
R="$HOME/.local/share/Steam/steamapps/common/Tomb Raider I-III Remastered/3/TRACKS"
SD=/path/to/sd/openlara/TR3
mkdir -p "$SD/DATA" "$SD/cuts" "$SD/pix" "$SD/fmv" "$SD/audio/3"
cp "$T"/data/*.TR2 "$T/data/MAIN.SFX" "$SD/DATA/"
cp "$T"/cuts/*.TR2 "$SD/cuts/"
cp "$T"/pix/*.BMP "$SD/pix/"
cp "$T"/fmv/*.rpl "$SD/fmv/"
for f in "$R"/[0-9]*.OGG; do
    n=$(basename "$f" .OGG)
    cp "$f" "$SD/audio/3/track_$(printf %02d "$n").ogg"
done
```

OpenLara does not have the new moves of Tomb Raider III: crouch, crawl,
sprint and monkey swing. Lara gets stuck early in the first level, where she
must crouch under a branch.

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
| F2 | Show or hide the frame rate (hidden at start) |
| F3 | Switch between 400×240 and the full 800×480 resolution |

A USB gamepad also works. Connect it to the USB-A port; it needs no setup. It
uses OpenLara's default gamepad layout. The button names are Xbox-style: A at
the bottom, B on the right, X on the left and Y at the top.

| Button | Action |
|---|---|
| Left stick or d-pad | Move |
| Right stick | Turn the camera while you hold it |
| A | Action |
| X | Jump |
| Y | Draw weapon |
| B | Roll |
| RB | Walk |
| LB | Look (aim the view with the left stick) |
| LT / RT | Duck / dash (TR3 only) |
| Select | Inventory |
| Start | Start |

You can change the buttons in the game's options menu. F1, F2 and F3 are on
the keyboard only. With a hub, a mouse or a keyboard can be plugged in and out
beside the gamepad.

In the game picker, use the up and down arrows (or the d-pad) to choose,
Enter (or the gamepad's A button) to start, and Esc or F1 to go back to the
launcher.

## Known limitations

- **Frame rate.** About 27 to 30 frames per second at 400×240, and about 10
  at the full 800×480 (F3). Drawing the pixels takes most of the time: each
  one reads and writes depth and colour in PSRAM. Every 5 seconds the log
  (`/openlara/log.txt`) shows where the frame time goes.
- **Text over fades.** At 400×240 the text is drawn in its own 800×480 layer,
  so a fade to black does not darken it. The HUD bars and the menu pictures
  stay at the game's resolution.
- **Tomb Raider II and III are not complete in OpenLara.** OpenLara does not
  have the vehicles of Tomb Raider II, or the crouch, crawl, sprint and
  monkey swing of Tomb Raider III. These are engine features: they are for
  the [OpenLara](https://github.com/XProger/OpenLara) project, not for this
  port.

## Building

You need [ESP-IDF v6.0.2](https://docs.espressif.com/projects/esp-idf/en/v6.0.2/esp32p4/get-started/).
If ESP-IDF is not in `~/.espressif`, write its paths to `.IDF_PATH` and
`.IDF_TOOLS_PATH`.

```sh
make build DEVICE=tanmatsu      # or DEVICE=konsool
```

This is a development build: every 5 seconds the log shows the frame rate and
where the frame time goes. `make build RELEASE=1` leaves that out and logs
only warnings and errors. The GitHub releases (from a `v*` tag) are release
builds.

To put the app on a badge that is connected over USB:

```sh
make badgelink                  # once: get the badgelink tool
make install DEVICE=tanmatsu    # upload the app and its icon
make run DEVICE=tanmatsu        # start it
```

When AppFS is full, put the app on the SD card instead:

```sh
make install-sd DEVICE=tanmatsu RELEASE=1
```

This puts the app, its metadata and its icons in `/sd/apps/com.annejan.openlara/`.
The launcher shows the app and copies it into AppFS when you start it. With
"Auto-cleanup AppFS" on, the launcher removes copies that were not used for
the longest time.

Do not use `make flash`. On a Tanmatsu, the `/dev/ttyACM*` port is the ESP32-C6
radio coprocessor, not the ESP32-P4.

## How it works

| File | Purpose |
|---|---|
| `main/main.cpp` | Starts the badge, mounts the SD card, lets you choose a game, runs the game thread |
| `main/openlara_tanmatsu.cpp` | Compiles the engine and supplies its OS hooks, input and game loop |
| `main/display.c` | PPA scale and rotate into the panel's double-buffered framebuffers, from a task on core 1 while the game draws the next frame. Then the text layer goes on top, one pixel per panel pixel |
| `main/audio.c` | Feeds OpenLara's 44.1 kHz stereo mixer to the codec from a task on core 1 |
| `main/sdlog.c` | Copies the log to `/openlara/log.txt`, because the P4 has no serial console here. A task of its own writes it, so logging never waits for the card |
| `main/crash.c` | After a crash, the next start writes what happened to the log and goes back to the launcher |
| `main/fastread.c` | Reads of 16 KB or more go past stdio into an aligned buffer: level files load more than twice as fast |
| `components/openlara/` | The OpenLara engine (header-only) |

The approach in `display.c` follows the Tanmatsu port of
[TIC-80](https://github.com/nesbox/TIC-80). The SD log, the fast reads and
the crash handling came from the other game ports for the Tanmatsu: Red Alert
and Descent.

### Changes to OpenLara

The engine is vendored from upstream commit
[`3b268ca`](https://github.com/XProger/OpenLara/commit/3b268ca4bf986c380f44a26ffd9218bf6d376249).
It is changed as follows:

- `core.h`: a new `__TANMATSU__` platform that uses the software renderer.
- `gapi/sw.h`: the Tanmatsu uses 16-bit RGB565 colour.
- `sound.h`: the Tanmatsu decodes MP3 with dr_mp3 instead of minimp3, which
  is LGPL. An MP3 file can also start with an MPEG frame instead of an ID3
  tag, like the music of the Steam release of Tomb Raider II.
- `gameflow.h`: music tracks are also found by the names of the classic Steam
  releases: `02.mp3` for Tomb Raider 1, `2.mp3` for Tomb Raider II.
- `inventory.h`: with the software renderer, the title picture and the
  cutscene video frames are copied straight into the framebuffer. Videos show
  the newest frame, with no cross-fade between frames.
- `gapi/sw.h`: textures are not padded to a power of two. The padding made
  `Texture::update` read video frames with the wrong row length.
- `gapi/sw.h`: the depth buffer is on, with 16-bit depth over the full z
  range. Depth test and write follow the engine's render state.
- `gapi/sw.h`: polygons are clipped at the near plane and at a guard band
  around the screen, instead of being dropped or having their corners clamped.
- `ui.h`: the pickup models in the HUD get a fresh depth buffer.
- `ui.h`: the health, air and option bars are drawn straight into the frame.
- `ui.h`, `gapi/sw.h`: at 400×240, text is drawn into a separate layer at
  800×480, so the glyphs keep their detail. The platform puts the layer over
  the scaled-up picture, and only the box that has text is copied and cleared.
  Their textures are generated into the texture atlas of the GPU backends,
  which the software renderer does not have.
- `gapi/sw.h`: textures are perspective correct. The span is corrected every
  16 pixels and interpolated in between, as Quake did. One divide serves two
  span ends, and the texture coordinates are kept inside the texture.
- `gapi/sw.h`: faster. Back faces and primitives off the screen are culled
  before lighting, lighting skips lights out of reach, palette and lightmap
  are one table, and small divides for depth and light use a table of
  reciprocals.
- `gapi/sw.h`, `inventory.h`: the in-game inventory shows the scene behind
  it in grey, as on the other renderers. The game draws into two pictures in
  turn; a frame that does not clear the screen starts from the last one.
- `level.h`: with the software renderer, a room seen through more than one
  portal is drawn once.
- `utils.h`: the content folder is listed once at start, so a missing music or
  speech track does not cost hundreds of lookups on the SD card. The `TR1`,
  `TR2` and `TR3` folders are left out of that list: they are other games.
- `utils.h`, `core.h`: the log goes to the SD card too, without the engine's
  frame rate line every second.
- `format.h`: the software renderer also loads Tomb Raider II and III PC
  levels (upstream allows only Tomb Raider 1). Their palette is scaled to
  8 bits, flat-coloured faces use the 8-bit palette, and the 16-bit tiles are
  freed.
- `gameflow.h`: Tomb Raider III plays Ogg music tracks if there are any,
  before it tries `cdaudio.wad`.
- Fixes from open upstream pull requests:
  [#539](https://github.com/XProger/OpenLara/pull/539) ledge hanging on stacked
  rooms and steep ledges,
  [#540](https://github.com/XProger/OpenLara/pull/540) the boulder chain
  reaction and mutant egg crash in The Hive,
  [#542](https://github.com/XProger/OpenLara/pull/542),
  [#543](https://github.com/XProger/OpenLara/pull/543),
  [#544](https://github.com/XProger/OpenLara/pull/544) and
  [#546](https://github.com/XProger/OpenLara/pull/546) undefined behaviour
  (muzzle flash position, enemy joint masks, uninitialised members),
  [#545](https://github.com/XProger/OpenLara/pull/545) explosions out of view
  over sectors with no floor, and
  [#549](https://github.com/XProger/OpenLara/pull/549) a division by zero on
  an empty inventory page.
- These files are removed because this port does not use them: the GBA
  engine (`src/fixed`), the platform ports, the GPU backends, the shaders and
  minimp3.

## Licence

The Tanmatsu port is licensed under BSD-2-Clause, the same licence as
OpenLara. The other parts keep their own licences:

| Part | Licence |
|---|---|
| Tanmatsu platform layer (`main/`, `metadata/`) | BSD-2-Clause |
| OpenLara engine (`components/openlara/`) | BSD-2-Clause |
| stb_vorbis | MIT or Unlicense |
| dr_mp3 | MIT-0 or Unlicense |
| tinf | Zlib |
| USB HID host (`components/badge_hid/`) | MIT, Unlicense or CC0-1.0 (see each file) |
| Build scaffolding from tanmatsu-template | CC0-1.0 |

The project follows the [REUSE](https://reuse.software) specification. See
`REUSE.toml` and `LICENSES/`.

Tomb Raider is a trademark of its owners. This project is not affiliated with
or endorsed by them.
