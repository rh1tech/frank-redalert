/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The MIX cache in flash (PICOLIB/picolib.h Pico_Flash_Cache_Init,
 * Pico_Flash_Cache; upstream's PICOLIB/flash_cache.cpp, made crash-safe):
 * the game's archives that RA/mixfile.cpp caches are copied from the card
 * into flash once and used from there through the XIP window.
 *
 * Upstream's cache wrote an entry's header first and its data after: a
 * copy cut short (a crash, the watchdog, power) left an entry that looked
 * whole, with old or erased flash for the rest of its data, for good - the
 * map's terrain showed other tiles' pixels in the same cells every time.
 * Here:
 *   - each entry starts on a sector of its own; every sector is erased just
 *     before it is written into (whatever an earlier attempt left there
 *     goes), so the progress bar moves from the start;
 *   - every page is read back and compared after it is written;
 *   - an entry counts only once its "complete" word is written, after all
 *     its data: an unfinished one is free space for the next copy;
 *   - the cache's magic changed: a cache written by upstream's code (or an
 *     earlier build) is started over.
 * A file that cannot be stored (no room, a write that does not read back)
 * returns NULL: RA/mixfile.cpp loads it into PSRAM instead.
 *
 * Layout from RA_FCACHE_START: a sector with the magic, then entries:
 *   page 0: entry_t (name, offset in the file, size, CRC, complete)
 *   page 1..: the data
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "pico.h"
#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"
#include "hardware/watchdog.h"

#include "file.h"
#include "frank_flash.h"

#define CACHE_START (2u * 1024 * 1024)
/* frank-kickstart keeps the installed firmware's first sector and itself
 * from here up (the last 260 KB of 16 MB): not ours to write */
#define CACHE_END 0xFBF000u
#define CACHE_SIZE (CACHE_END - CACHE_START)
#define MAGIC "RAMIXC02"
#define DONE 0x00000000u /* the complete word, written last (erased: 0xFFFFFFFF) */

typedef struct {
    char name[16];
    uint32_t offset; /* in the file */
    uint32_t size;
    uint32_t crc;
    uint32_t done;
} entry_t;

static_assert(sizeof(entry_t) <= FLASH_PAGE_SIZE, "an entry's header is one page");

/* the welcome screen's progress bar (FRANK/ui/ra_welcome.cpp) */
void Frank_Cache_Progress(const char *what, uint32_t done, uint32_t total);

static inline const uint8_t *nocache(uint32_t offs) { return (const uint8_t *)XIP_NOCACHE_NOALLOC_BASE + offs; }

static uint32_t crc32(uint32_t crc, const uint8_t *p, size_t n)
{
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1));
    }
    return ~crc;
}

static uint32_t sector_up(uint32_t v) { return (v + FLASH_SECTOR_SIZE - 1) & ~(uint32_t)(FLASH_SECTOR_SIZE - 1); }

/* one page from SRAM, read back: false if the flash does not hold it */
static bool program_page(uint32_t offs, const uint8_t *page)
{
    ra_flash_program(offs, page, FLASH_PAGE_SIZE);
    return memcmp(nocache(offs), page, FLASH_PAGE_SIZE) == 0;
}

void Pico_Flash_Cache_Init()
{
    if (memcmp(nocache(CACHE_START), MAGIC, 8) == 0) {
        printf("MIX cache found\n");
        return;
    }
    /* new, or upstream's / an earlier build's: started over. Only the
     * magic's sector now; each entry erases its own when it is written */
    printf("MIX cache: new\n");
    ra_flash_erase(CACHE_START, FLASH_SECTOR_SIZE);
    ra_flash_erase(CACHE_START + FLASH_SECTOR_SIZE, FLASH_SECTOR_SIZE); /* the first entry's header */
    static uint8_t page[FLASH_PAGE_SIZE];
    memset(page, 0xFF, sizeof(page));
    memcpy(page, MAGIC, 8);
    program_page(CACHE_START, page);
}

/* the complete entries from the start: the one for name, offset and size
 * (into *found), else the offset after the last (where the next one goes) */
static uint32_t scan(const char *name, uint32_t offset, uint32_t size, const void **found)
{
    uint32_t at = CACHE_START + FLASH_SECTOR_SIZE;
    while (at + FLASH_PAGE_SIZE <= CACHE_END) {
        const entry_t *e = (const entry_t *)nocache(at);
        if ((uint8_t)e->name[0] == 0xFF || e->done != DONE || e->size > CACHE_SIZE) break; /* free, or unfinished */
        if (found && !strncmp(e->name, name, sizeof(e->name)) && e->offset == offset && e->size == size) {
            *found = (const uint8_t *)XIP_BASE + at + FLASH_PAGE_SIZE; /* the cached window */
            return at;
        }
        at = sector_up(at + FLASH_PAGE_SIZE + e->size);
    }
    return at;
}

const uint8_t *IO_Get_Appended_File(const char *name, uint32_t &size); /* PICOLIB/file.cpp */

const void *Pico_Flash_Cache(const char *filename, uint32_t start_offset, uint32_t size)
{
    printf("cache %s off %u size %u\n", filename, (unsigned)start_offset, (unsigned)size);

    /* files already in flash (appended to the firmware), as upstream */
    uint32_t app_size;
    const uint8_t *app = IO_Get_Appended_File(filename, app_size);
    if (app && app_size >= start_offset + size) return app + start_offset;

    const void *found = NULL;
    const uint32_t at = scan(filename, start_offset, size, &found);
    if (found) return found;
    if (strlen(filename) >= sizeof(((entry_t *)0)->name)) return NULL;

    const uint32_t end = sector_up(at + FLASH_PAGE_SIZE + size);
    if (end > CACHE_END) {
        printf("flash cache full: %s not cached\n", filename);
        return NULL;
    }
    int file = Open_File(filename, READ);
    if (file == -1) {
        printf("failed to open %s\n", filename);
        return NULL;
    }
    Seek_File(file, start_offset, SEEK_SET);
    printf("storing %s at %x...\n", filename, (unsigned)at);

    /* each sector erased as the copy reaches it (an unfinished entry of an
     * earlier try goes with it) */
    ra_flash_erase(at, FLASH_SECTOR_SIZE);

    static uint8_t page[FLASH_PAGE_SIZE]; /* SRAM: the flash is written from it */
    entry_t e;
    memset(&e, 0xFF, sizeof(e));
    memset(e.name, 0, sizeof(e.name));
    strcpy(e.name, filename);
    e.offset = start_offset;
    e.size = size;
    /* the header, without its CRC and complete word (both written last) */
    memset(page, 0xFF, sizeof(page));
    memcpy(page, &e, sizeof(e));
    bool ok = program_page(at, page);

    uint32_t crc = 0, done = 0, offs = at + FLASH_PAGE_SIZE;
    Frank_Cache_Progress(filename, 0, size);
    while (ok && done < size) {
        const uint32_t n = size - done < FLASH_PAGE_SIZE ? size - done : FLASH_PAGE_SIZE;
        memset(page, 0xFF, sizeof(page));
        if ((uint32_t)Read_File(file, page, n) != n) {
            printf("%s: short read at %u\n", filename, (unsigned)done);
            ok = false;
            break;
        }
        crc = crc32(crc, page, n);
        if ((offs & (FLASH_SECTOR_SIZE - 1)) == 0) ra_flash_erase(offs, FLASH_SECTOR_SIZE);
        if (!program_page(offs, page)) {
            printf("%s: flash write at %x does not read back\n", filename, (unsigned)offs);
            ok = false;
            break;
        }
        offs += FLASH_PAGE_SIZE;
        done += n;
        watchdog_update();
        Frank_Cache_Progress(filename, done, size);
    }
    Close_File(file);
    if (!ok) {
        Frank_Cache_Progress(filename, size, size);
        return NULL; /* not complete: free space again; RA/mixfile.cpp loads it into PSRAM */
    }

    /* complete: the CRC and the complete word into the header (erased bits
     * programmed, the rest of the page left as it is) */
    memset(page, 0xFF, sizeof(page));
    entry_t *h = (entry_t *)page;
    h->crc = crc;
    h->done = DONE;
    ra_flash_program(at, page, FLASH_PAGE_SIZE);
    const entry_t *f = (const entry_t *)nocache(at);
    if (f->done != DONE || f->crc != crc) {
        printf("%s: the header does not read back\n", filename);
        return NULL;
    }
    /* the next entry's place reads as free (not an earlier cache's bytes) */
    if (end < CACHE_END) ra_flash_erase(end, FLASH_SECTOR_SIZE);
    printf("%s stored, crc %08x\n", filename, (unsigned)crc);
    return (const void *)((const uint8_t *)XIP_BASE + at + FLASH_PAGE_SIZE);
}

/* "cache" on the console: the entries, each checked against its CRC */
extern "C" void Frank_Cache_Report(void)
{
    uint32_t at = CACHE_START + FLASH_SECTOR_SIZE, used = 0;
    int n = 0, bad = 0;
    while (at + FLASH_PAGE_SIZE <= CACHE_END) {
        const entry_t *e = (const entry_t *)nocache(at);
        if ((uint8_t)e->name[0] == 0xFF || e->done != DONE || e->size > CACHE_SIZE) break;
        const uint32_t c = crc32(0, nocache(at + FLASH_PAGE_SIZE), e->size);
        printf("CACHE %-12s at %08x %8u bytes  crc %08x %s\n", e->name, (unsigned)at, (unsigned)e->size,
               (unsigned)e->crc, c == e->crc ? "ok" : "BAD");
        bad += c != e->crc;
        n++;
        watchdog_update();
        at = sector_up(at + FLASH_PAGE_SIZE + e->size);
    }
    used = at - CACHE_START;
    printf("CACHE %d entries, %d bad, %u of %u KB used\n", n, bad, (unsigned)(used / 1024), (unsigned)(CACHE_SIZE / 1024));
}
