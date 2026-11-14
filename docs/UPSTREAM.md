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
change is marked `frank-ra:`, in code inside `#ifdef FRANK_M2` (or
`FRANK_RA`), so upstream's own targets build as before.

## FRANK/drivers/

From the other FRANK ports (frank-diablo, frank-castle, frank-quake2), each
file with its origin header: the HSTX HDMI output with audio data islands
(`hdmi/`, derived from pico_hdmi, `hdmi/LICENSE.pico_hdmi`), the PSRAM setup
and dlmalloc (public domain).
