<a href="https://frank2350.com/"><img src="https://raw.githubusercontent.com/rh1tech/frank/master/.github/frank-banner.svg" alt="FRANK: small boards that run old computers and consoles. frank2350.com, rh1.tech, by Mikhail Matveev" width="100%"></a>

<p align="center"><a href="https://frank2350.com/"><b>frank2350.com</b></a> · <a href="https://frank2350.com/firmware">All firmware</a> · <a href="https://rh1.tech/">rh1.tech</a></p>

# frank-redalert

An unofficial port of the GPL source release of *Command & Conquer: Red
Alert* to the RP2350, on the FRANK boards: the full 640×400 hi-res game on
HDMI (HSTX), with sound over HDMI or the board's DAC, a USB (or PS/2)
keyboard and mouse, and the game data on an SD card. It is built on
Daft-Freak's portable fork (`tiny-rebase`, which already runs the game on
RP2350 boards at 320×200), with a board layer in `FRANK/` on
[frank-sdk](https://github.com/rh1tech/frank-sdk) (the `frank-sdk`
submodule: clocks, PSRAM, recovery, the console, HDMI, sound, the microSD,
input).

This is a modified version and is not affiliated with or endorsed by
Electronic Arts. "Command & Conquer" and "Red Alert" are trademarks of
Electronic Arts Inc.; no trademark rights are granted (see `LICENSE.md`).

| Board | `BOARD` | CPU | Sound (HDMI, or) | Keyboard and mouse |
|---|---|---|---|---|
| FRANK M2 (Murmulator 2.0 pinout) | `M2` | 504 MHz | TDA1387 I2S DAC | USB (native port), PS/2 |
| FRANK Next rev A (master) | `NA` | 504 MHz | TLV320DAC3100 codec | USB hub (native port) |
| FRANK Next rev B (master) | `NB` | 504 MHz | TLV320DAC3100 codec | USB hub (native port) |
| FRANK Z0 | `FZ` | 504 MHz | TLV320DAC3100 codec | USB (PIO-USB) |
| FRANK Nano | `FN` | 504 MHz | none (HDMI only) | USB (PIO-USB) |
| UKTailwind Pico Computer 3 (no release image: frank-sdk marks it unstable) | `TW` | 504 MHz | PCM5102A I2S DAC | USB hub (native port), PS/2 |
| Olimex RP2350pc | `OL` | 504 MHz | ES8311 codec | USB hub (native port) |
| Adafruit Fruit Jam | `AF` | 504 MHz | TLV320DAC3100 codec | USB (PIO-USB) |
| Waveshare RP2350-PiZero | `Z0` | 504 MHz | an I2S module | USB (both ports; a dev build: PIO-USB) |

Pins and PSRAM/flash timings are frank-sdk's board files
(`frank-sdk/boards/*.yaml`); the CPU runs at 504 MHz on every board, which
the game needs. Every board but the PiZero (HDMI from
the PIO) needs HDMI on the HSTX pins (GPIO 12–19), and all need 8 MB of PSRAM and 16 MB of flash. Only the M2 and
the PiZero have been run with this game so far; the others are built and linted, not yet tested.

![Welcome screen](screenshots/welcome.png)
![The intro](screenshots/intro.png)
![Main menu](screenshots/menu.png)
![Soviet mission 1](screenshots/mission.png)
![Board Settings (F12)](screenshots/settings.png)
![A battle](screenshots/battle.png)

The exact frames from the board (the M2), taken over its console (`shot`,
`FRANK/tools/scripts/board_screens.txt`).

| | |
|---|---|
| CPU | RP2350 at 504 MHz, both cores |
| Memory | 520 KB SRAM, 8 MB PSRAM, 16 MB flash (M2: PSRAM 168 MHz, flash 126 MHz) |
| Video | 640×480@60 HDMI, 8-bit paletted; the game's 640×400 in the middle |
| Sound | 22050 Hz, over HDMI (44.1 kHz data islands) or the board's DAC/codec |
| Input | USB keyboard and mouse, also behind a hub; PS/2 where the board has it |
| Data | `REDALERT.MIX` and `MAIN.MIX` in `/CnCRA/` on a FAT32/exFAT SD card |

Measured on the M2 (Allies mission 1, the default game speed):

| scene | frames shown a second | logic steps a second |
|---|---|---|
| mission, calm | about 60 | 20.8 |
| battle, 96 units fighting, map revealed | 28–42 | 20.0–20.8 |

The game's logic takes about 20 steps a second at the default speed, and
drew once for each. With **Smooth Motion** (on by default) the units,
aircraft and shots are also drawn on their way between two steps, as often
as the time left allows, up to the screen's 60 a second. Only the drawing
changes: the rules, the saved games and the speed of the game are the same.

## Installing

1. Copy `REDALERT.MIX` and `MAIN.MIX` (from the `INSTALL/` folder and the
   root of a Red Alert CD; tested with EA's freeware Allies CD image) to
   `/CnCRA/` on the SD card.
2. Flash your board's `<board>_frank-redalert_A_BB.uf2`: hold BOOTSEL, plug
   in, copy the UF2 to the drive. The sound plays on the board's DAC or
   codec, with the picture in plain DVI, which every monitor shows; F12
   switches it to HDMI. Del held at power-on brings DVI back and the
   sound off HDMI.
3. The first boot copies the game's main archives (13.4 MB: the art,
   sounds and texts) from the SD card to flash (the **flash cache**, 13.7 MB),
   so it takes longer; later boots reach the menu in about 15 s. Maps,
   music and movies are read from the SD card as they are needed.

The intro and briefing movies play. The Counterstrike and Aftermath menu
entries need the expansion data, which the freeware CDs do not have.

The welcome screen is the game's own title page: the boot's progress, the
flash cache's first fill and any problem (no card, no game data) appear in
its empty panel, in the game's fonts. The title art and fonts are kept in
flash once the game has run (a 256 KB splash cache below the MIX cache),
so later boots show them even with no card in the slot; a board that has
never run the game shows a plain text screen until the game's archives are
open. Without a card or the game's data it says what is missing and looks
again every few seconds, so the card can be put in with the board running.

**F12**, in the main menu or in a mission, opens **Board Settings**, a
dialog in the game's own style (the game pauses under it, as under its
Options):

| Setting | | Default |
|---|---|---|
| Sound Output | HDMI, or the board's DAC or codec (none on the FRANK Nano); the picture is plain DVI unless it is HDMI | the DAC (HDMI on the Nano) |
| Volume | Off–16 | 16 |
| Mouse Speed | 0.2x–4.0x | 1.0x |
| Invert Mouse Y | up and down swapped (the pointer follows the hand) | on |
| Swap Buttons | a left-handed mouse | off |
| Screen Shake | the 2-pixel jolt on big explosions | off |
| Smooth Motion | what moves is drawn between the game's steps too | on |
| Show FPS | the frames shown a second, above the game | off |

Its buttons: Save (to `/CnCRA/frank-redalert.ini`), Restart, OK. The mouse
works it, or the keys: Up/Down, Left/Right, Enter, Esc. The game's own
options stay in its menus and REDALERT.INI.

## Building

Needs the Pico SDK 2.2.0 (`~/pico/pico-sdk` or `PICO_SDK_PATH`), the Arm GNU
toolchain 14, CMake 3.19+, Ninja and Python 3 (SDL2 for the desktop build),
and the submodule: `git clone --recursive`, or `git submodule update --init`
(build.sh does it if it is missing).

```
./build.sh [BOARD]          # dev build (default M2): the board's console
./build.sh BOARD hid        # USB is the keyboard/mouse host (the release builds)
./build.sh host             # upstream's SDL2 desktop build (rasdl) with our harness
./release.sh [A.BB]         # every board's release UF2 in release/
./flash.sh [BOARD] [DIR]    # flash a dev build: "~BOOT~" on its console, then picotool
```

`BOARD` is one of `M2 NA NB FZ FN TW OL AF Z0`. The consoles and USB:

| Build | M2 | NA, NB, OL | TW | FZ, FN, AF |
|---|---|---|---|---|
| dev (default) | USB CDC console; PS/2 keyboard and mouse | USB CDC console; no keyboard (the console's `key`/`mouse`) | UART console; USB host | USB CDC console; USB host on PIO-USB |
| `hid` | no console; USB host + PS/2 | UART console; USB host | UART console; USB host + PS/2 | as dev |

Build directories are `build/<board>[-hid]`, the image
`RA/<board>_frank-redalert.uf2` in it. Options: `CLEAN=1`, any
`-DOPTION=...` (frank-sdk's: `-DFRANK_PSRAM_MHZ=`,
`-DFRANK_FLASH_MHZ=`, ...; the defaults are the board file's tuned ones),
`FRANK_SDK=DIR` for another frank-sdk checkout. Clone setup, once:
`FRANK/tools/install-hooks.sh`.

## How it works

**Screens.** The game draws into its hidden page (640×400, PSRAM) and copies
it to the visible page, which here is the HDMI frame in SRAM: core 1 scans it
out with the palette, and the mouse cursor is laid over it during the scan,
so it never has to be drawn into the picture. The drawing primitives mark
what they change (in blocks of 32×8 pixels, `FRANK/dirty.cpp`) and the copy
moves only those, with a full copy on a redraw and every 8th frame. The copy
starts just ahead of the scan line and waits whenever the scan is about to
reach the row it is copying, so no row is ever shown half copied (measured:
0 in a 96-unit battle).

**Smooth motion.** `FRANK/smooth.cpp` notes where everything in view is
before a logic step and after it. While the game waits for the next step, it
draws what moved part of the way, once per refresh of the screen, when there
is time for it. The objects themselves are not touched.

**Sprites.** The game unpacked a sprite each time it drew it.
`FRANK/sprites.cpp` unpacks each frame once and keeps it as runs of visible
pixels in 1 MB of PSRAM.

**Memory.** The sprite, map tile and decompression code and the HDMI
scanout run from SRAM; the game's globals and heap live in PSRAM (dlmalloc).
The main MIX archives are read from the SD card once and then from the flash
cache through the XIP window (`FRANK/flash_cache_frank.cpp`, after
upstream's `PICOLIB/flash_cache.cpp`); an archive that no longer fits
there is loaded into PSRAM instead. The cache survives a copy cut short:
each entry has sectors of its own, erased before it is written, every page
is read back, and an entry counts only once it is marked complete, after
all its data (`cache` on the console checks each entry's CRC).

**Sound.** The game's mixer and its channels' buffers are in SRAM. It fills an SRAM ring from a timer on core 0; the
HDMI data-island interrupt on core 1 plays it and never waits on PSRAM. The
board's DAC or codec plays through frank-sdk's `frank_audio` (its DMA
interrupt on core 0); the settings switch between the two while the game
runs.

**The board.** frank-sdk brings up the voltage, clocks, flash timing and
PSRAM before any C++ constructor (the game's globals are in PSRAM), and
provides the console protocol (`~BOOT~`, `~RST~`, `~C ...~`), the HDMI
output (`psx_video`), the microSD (SPI or SDIO) with FatFs, USB/PS/2 input,
and the recovery: a watchdog restarts a hung boot, three failed boots in a
row enter BOOTSEL, a hang in the game's frame loop prints where it stopped
(safe mode) and then enters BOOTSEL, and a crash is kept across the reset
and printed at the next boot.

## Development and testing

The dev build has the board's console (the USB CDC console on the native
USB; the UART on TW). `FRANK/tools/` drives the board through it:

- `play.py SCRIPT [LOG]` plays a harness script (`FRANK/tools/scripts/`):
  `key`, `mouse`, `click`, `fps`, `flick on`, `prof N`, `dirty`,
  `settings` (F12: the Board Settings dialog), and game
  commands (`spawn N TYPE [enemy]`, `hunt`, `reveal`, `units`, `noend`,
  `shake on|off`),
  `record NAME SECONDS` / `snap NAME` (HDMI capture with sound).
- The console's own checks: `sprites check` (each sprite drawn the game's way
  too and compared), `trails` (the map as drawn against a full redraw),
  `smooth on|off`, `showfps on|off`.
- `console.py` (raw console, `shot`, `get`/`put` files: on a USB console
  with no USB host beside it), `prof.py` (maps PC
  samples to functions), `flicker.py`, `report.py`, `swd_bootsel.sh` (a hung
  board to BOOTSEL over SWD, nothing written to flash).

`fps` reports frame times and idle time, the screen copy's cost and rows,
the sound output (samples played, underruns), and with `flick on` every row
the HDMI scan showed half updated. The host build plays the same scripts:
`RA_SCRIPT=FILE` (run `rasdl` from `build/host/RA`, with the MIX files
linked there).

## Credits

Command & Conquer: Red Alert
- **[Westwood Studios](https://en.wikipedia.org/wiki/Westwood_Studios)**:
  Command & Conquer: Red Alert (1996)
- **[Electronic Arts](https://www.ea.com)**: the game's source code, released
  under the GPL-3.0 with additional terms
  ([CnC_Red_Alert](https://github.com/electronicarts/CnC_Red_Alert))

The portable game code
- **[Daft-Freak](https://github.com/Daft-Freak)**:
  [CnC_and_Red_Alert](https://github.com/Daft-Freak/CnC_and_Red_Alert)
  (`tiny-rebase`), the portable fork this port is built on: the SDL2
  desktop build (`SDLLIB/`) and the first RP2350 platform layer
  (`PICOLIB/`), with drivers from the
  [32blit SDK](https://github.com/32blit/32blit-sdk) (Pimoroni)

Libraries and drivers
- **Markus F.X.J. Oberhumer**: [LZO](https://www.oberhumer.com/opensource/lzo/),
  in the game's code
- **Raspberry Pi Ltd**: the [Pico SDK](https://github.com/raspberrypi/pico-sdk)
- [frank-sdk](https://github.com/rh1tech/frank-sdk): the board code (clocks,
  PSRAM, the console, recovery, HDMI and HDMI's sound, I2S and the codecs,
  the microSD and FatFs, USB, PIO-USB and PS/2 input); its own credits
  (FatFs by ChaN, TinyUSB by Ha Thach, pico_hdmi by fliperama86, dlmalloc
  by Doug Lea and others) are in its README and `docs/provenance.md`
- The 6x8 font of the plain welcome screen: from
  [frank-msx](https://github.com/rh1tech/frank-msx), traced from murmapple

RP2350 port
- **Mikhail Matveev** ([rh1.tech](https://rh1.tech), xtreme@rh1.tech): the
  port to the FRANK boards, the hi-res 640x400 screen, the welcome screen,
  Board Settings, the flash MIX cache and the board code (from
  [frank-diablo](https://github.com/rh1tech/frank-diablo)). Sister ports:
  [frank-war2](https://github.com/rh1tech/frank-war2),
  [frank-quake2](https://github.com/rh1tech/frank-quake2),
  [frank-idtech1](https://github.com/rh1tech/frank-idtech1).

## Licenses

- The game, upstream's code and our changes to it: **GPL-3.0** with EA's
  additional terms (`LICENSE.md`). Every changed upstream file starts with
  a "Modified for frank-redalert" banner and every change is marked
  `frank-ra:`; `MODIFICATIONS.md` lists them (`FRANK/tools/check-mods.sh`
  checks the tree against the upstream commit). `docs/UPSTREAM.md` records
  the exact sources.
- Our own code (`FRANK/`, the scripts): **GPL-3.0-or-later**.
- frank-sdk (the `frank-sdk` submodule: the board code and drivers):
  **MIT**, its third-party code under its own licences
  (`frank-sdk/LICENSE`).
- Red Alert's game data is EA's and is not included.
