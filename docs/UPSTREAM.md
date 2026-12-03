# Upstream code

## The game (everything outside `FRANK/` and `docs/`)

Daft-Freak's **CnC_and_Red_Alert**, branch `tiny-rebase`, commit
`a5df42f180c844d8ee6b87a60974a7380cba9a45` (2026-07-25):

- URL: https://github.com/Daft-Freak/CnC_and_Red_Alert/tree/tiny-rebase
- A portable fork of Electronic Arts' source release
  (https://github.com/electronicarts/CnC_Red_Alert, partly merged with
  https://github.com/electronicarts/CnC_Tiberian_Dawn), with an SDL2 desktop
  build (`SDLLIB/`) and an RP2350 platform layer (`PICOLIB/`).
- License: GPL-3.0 with EA's additional terms under section 7 (`LICENSE.md`):
  no trademark rights, and modified versions must be marked as such.

Upstream's README.md is kept as `docs/README-upstream.md` (EA's original:
`README-EA.md`). Every changed upstream file is listed in `MODIFICATIONS.md`
(made by `FRANK/tools/check-mods.sh`, which compares the tree with the commit
above): each one starts with a "Modified for frank-redalert" banner, and each
change is marked `frank-ra:`, in code inside `#ifdef FRANK_RA_BOARD` (or
`FRANK_RA`), so upstream's own targets build as before.

## frank-sdk (the `frank-sdk` submodule)

The board code: https://github.com/rh1tech/frank-sdk, at the commit the
submodule records (MIT, its third-party code under its own licences,
`frank-sdk/LICENSE`): clocks, PSRAM, the heap's dlmalloc, the console,
reboot and hang recovery, the HSTX HDMI output with audio data islands
(`psx_video`, derived from pico_hdmi), sound (I2S, codecs), the microSD and
FatFs, USB host and PS/2 input. It replaced `FRANK/drivers/` (the same
drivers, copied from frank-diablo).
