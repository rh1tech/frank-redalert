# frank-redalert

An unofficial port of the GPL source release of *Command & Conquer: Red
Alert* to the RP2350, on the FRANK / Murmulator **M2** board: the full
640×400 hi-res game on HDMI (HSTX), with sound over HDMI or I2S, a USB
keyboard and mouse, and the game data on an SD card. It is built on
Daft-Freak's portable fork (`tiny-rebase`, which already runs the game on
RP2350 boards at 320×200), with a new board layer in `FRANK/`.

This is a modified version and is not affiliated with or endorsed by
Electronic Arts. "Command & Conquer" and "Red Alert" are trademarks of
Electronic Arts Inc.; no trademark rights are granted (see `LICENSE.md`).

| | |
|---|---|
| CPU | RP2350B at 504 MHz (1.65 V), both cores |
| Memory | 520 KB SRAM, 8 MB PSRAM at 168 MHz, 16 MB flash at 126 MHz |
| Video | 640×480@60 HDMI, 8-bit paletted; the game's 640×400 in the middle |
| Sound | 22050 Hz, over HDMI (44.1 kHz data islands) or the I2S DAC |
| Input | USB keyboard and mouse, also behind a hub (USB_HID builds) |
| Data | `REDALERT.MIX` and `MAIN.MIX` in `/CnCRA/` on a FAT32/exFAT SD card |

Measured on the board (Allies mission 1; `FRANK/tools/scripts/`):

| scene | fps | idle per frame |
|---|---|---|
| menu, mission, calm | 20.7–20.8 | 49–50 ms |
| battle, 96 units fighting, map revealed | 19.3–20.0 | 34–48 ms |

The game logic runs at 20 frames a second (the default game speed), and
the board keeps up with it in every scene measured: the spare time per
frame is what is left over. Sound plays with no gaps.

## Installing

1. Copy `REDALERT.MIX` and `MAIN.MIX` (from the `INSTALL/` folder and the
   root of a Red Alert CD; tested with EA's freeware Allies CD image) to
   `/CnCRA/` on the SD card.
2. Flash `m2_frank-redalert_hdmi_A_BB.uf2` (sound over HDMI) or
   `m2_frank-redalert_i2s_A_BB.uf2` (sound from the I2S DAC): hold BOOTSEL,
   plug in, copy the UF2 to the drive.
3. The first boot copies the game's main archives (13.4 MB: the art,
   sounds and texts) from the SD card to flash (the **flash cache**, 14 MB),
   so it takes longer; later boots reach the menu in about 15 s. Maps,
   music and movies are read from the SD card as they are needed.

The intro and briefing movies play. The Counterstrike and Aftermath menu
entries need the expansion data, which the freeware CDs do not have.

The game's screen shake (a 2-pixel jolt on big explosions) is off. To turn
it on, add `ScreenShake=yes` to the `[Options]` section of
`/CnCRA/REDALERT.INI` (the game writes that file the first time it saves
its options).

## Building

Needs the Pico SDK 2.2.0 (`~/pico/pico-sdk` or `PICO_SDK_PATH`), the Arm GNU
toolchain 14, CMake, Ninja and Python 3 (SDL2 for the desktop build).

```
./build.sh            # dev build: USB CDC console on the native USB, HDMI audio
./build.sh hid        # native USB is the keyboard/mouse host (no console)
./build.sh i2s        # sound from the I2S DAC (also: ./build.sh hid i2s)
./build.sh host       # upstream's SDL2 desktop build (rasdl) with our harness
./release.sh [A.BB]   # the two release UF2s in release/
./flash.sh [TARGET] [DIR]   # flash a dev build: "~BOOT~" on its console, then picotool
```

Build directories are `build/m2[-hid][-i2s]`. Options: `CPU=`, `PSRAM=`,
`FLASH=` (MHz), `CLEAN=1`. Clone setup, once: `FRANK/tools/install-hooks.sh`.

## How it works

**Screens.** The game draws into its hidden page (640×400, PSRAM) and copies
it to the visible page, which here is the HDMI frame in SRAM: core 1 scans it
out with the palette, and the mouse cursor is laid over it during the scan,
so it never has to be drawn into the picture. The drawing primitives mark
the rows they change (in 8-row bands, `FRANK/dirty.cpp`) and the copy moves
only those, with a full copy on a redraw and every 8th frame. The copy
starts just ahead of the scan line and waits whenever the scan is about to
reach the row it is copying, so no row is ever shown half copied (measured:
0 in a 96-unit battle).

**Memory.** The sprite, map tile and decompression code and the HDMI
scanout run from SRAM; the game's globals and heap live in PSRAM (dlmalloc).
The main MIX archives are read from the SD card once and then from the flash
cache through the XIP window (upstream's `PICOLIB/flash_cache.cpp`); an
archive that no longer fits there is loaded into PSRAM instead.

**Sound.** The game's mixer fills an SRAM ring from a timer on core 0; the
HDMI data-island interrupt on core 1 plays it and never waits on PSRAM. The
I2S build uses upstream's PIO I2S driver on GPIO 9–11.

**Boot guard.** A watchdog restarts a hung boot; after three failed boots in
a row the board goes to BOOTSEL by itself. A crash is kept across the reset
and printed at the next boot.

## Development and testing

The dev build has a USB CDC console on the native USB. `FRANK/tools/` drives
the board through it:

- `play.py SCRIPT [LOG]` plays a harness script (`FRANK/tools/scripts/`):
  `key`, `mouse`, `click`, `fps`, `flick on`, `prof N`, `dirty`, and game
  commands (`spawn N TYPE [enemy]`, `hunt`, `reveal`, `units`, `noend`,
  `shake on|off`),
  `record NAME SECONDS` / `snap NAME` (HDMI capture with sound).
- `console.py` (raw console, `shot`, `get`/`put` files), `prof.py` (maps PC
  samples to functions), `flicker.py`, `report.py`, `swd_bootsel.sh` (a hung
  board to BOOTSEL over SWD, nothing written to flash).

`fps` reports frame times and idle time, the screen copy's cost and rows,
the sound output (samples played, underruns), and with `flick on` every row
the HDMI scan showed half updated. The host build plays the same scripts:
`RA_SCRIPT=FILE` (run `rasdl` from `build/host/RA`, with the MIX files
linked there).

## Licenses

- The game, upstream's code and our changes to it: **GPL-3.0** with EA's
  additional terms (`LICENSE.md`). Every changed upstream file starts with
  a "Modified for frank-redalert" banner and every change is marked
  `frank-ra:`; `MODIFICATIONS.md` lists them (`FRANK/tools/check-mods.sh`
  checks the tree against the upstream commit). `docs/UPSTREAM.md` records
  the exact sources.
- Our own code (`FRANK/`, the scripts): **GPL-3.0-or-later**. The drivers
  from the other FRANK ports keep their notices
  (`FRANK/drivers/hdmi/LICENSE.pico_hdmi`; dlmalloc is public domain).
- Red Alert's game data is EA's and is not included.
