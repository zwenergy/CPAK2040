#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum {
    FOLDERS = 5, PACKS_PER_FOLDER = 8, BANKS = FOLDERS * PACKS_PER_FOLDER,
    PAK_SIZE = 32768, SECTOR = 4096, PAGE_BYTES = 256,
    FLASH_BYTES = 2 * 1024 * 1024,
    PAK_BASE = FLASH_BYTES - BANKS * PAK_SIZE, META = PAK_BASE - SECTOR,
    DEBOUNCE_MS = 25, SHORT_GAP = 350, LONG_GAP = 1000, HOLD_MS = 1500,
    SETTLE_MS = 2000, QUIET_MS = 5000, FAST = 120, SLOW = 300
};
_Static_assert(BANKS == 40 && META == 0xbf000 && META % SECTOR == 0 &&
               PAK_SIZE % SECTOR == 0 && SECTOR % PAGE_BYTES == 0, "layout");

static inline bool bank_offset(unsigned bank, uint32_t *out) {
    if (bank >= BANKS) return false;
    *out = PAK_BASE + bank * PAK_SIZE;
    return true;
}

typedef enum { NONE, NEXT, FORWARD, BACK, BACKUP, RESTORE } Action;
typedef struct {
    bool raw, down, invalid, held_long;
    unsigned count;
    uint32_t edge, pressed, released;
} Button;

typedef struct {
    uint32_t start;
    unsigned pulses, half, tail;
} Led;

typedef struct {
    unsigned bank, saved;
    uint32_t changed;
} Selection;

unsigned destination(unsigned bank, Action a);
Action sample(Button *b, bool raw, uint32_t now);
void indicate(Led *led, unsigned bank, Action a, uint32_t now);
bool light(const Led *led, bool busy, uint32_t now);
Selection decode(const uint8_t *page);
void encode(uint8_t *page, unsigned bank);
bool due(const Selection *s, uint32_t now);
