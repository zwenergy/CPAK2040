#include "pak.h"

unsigned destination(unsigned bank, Action a) {
    if (bank >= BANKS) return BANKS;
    unsigned f = bank / PACKS_PER_FOLDER, p = bank % PACKS_PER_FOLDER;
    if (a == NEXT) return f * PACKS_PER_FOLDER + (p + 1) % PACKS_PER_FOLDER;
    if (a == FORWARD || a == BACK)
        return ((f + (a == FORWARD ? 1 : FOLDERS - 1)) % FOLDERS) * PACKS_PER_FOLDER;
    return bank;
}

Action sample(Button *b, bool raw, uint32_t now) {
    // A raw press already underway at expiry reserves the sequence until
    // debounced or rejected. At the exact deadline a new sequence starts.
    Action result = NONE;
    if (!b->down && !b->raw && b->count &&
        now - b->released >= (b->held_long ? LONG_GAP : SHORT_GAP)) {
        if (!b->invalid) {
            if (b->held_long) result = b->count == 1 ? BACKUP : RESTORE;
            else result = b->count == 1 ? NEXT : b->count == 2 ? FORWARD : BACK;
        }
        b->count = 0;
        b->invalid = false;
    }
    if (raw != b->raw) {
        b->raw = raw;
        b->edge = now;
    }
    if (raw == b->down || now - b->edge < DEBOUNCE_MS) return result;
    b->down = raw;
    if (raw) {
        b->pressed = now;
    } else {
        bool long_press = now - b->pressed >= HOLD_MS;
        if (b->count && b->held_long != long_press) b->invalid = true;
        b->held_long = long_press;
        if (b->count < 4) ++b->count;
        if (b->count > (long_press ? 2u : 3u)) b->invalid = true;
        b->released = now;
    }
    return result;
}

void indicate(Led *l, unsigned bank, Action a, uint32_t now) {
    unsigned pack = bank % PACKS_PER_FOLDER + 1;
    *l = (Led){now, a == NEXT ? pack : bank / PACKS_PER_FOLDER + 1,
               a == NEXT ? FAST : SLOW, a == NONE ? pack : 0};
}

bool light(const Led *l, bool busy, uint32_t now) {
    if (busy) return true;
    uint32_t t = now - l->start;
    unsigned span = 2 * l->half * l->pulses;
    if (t < span) return t / l->half % 2 == 0;
    // Last slow off interval plus another 300 ms makes 600 ms dark.
    if (!l->tail || t < span + SLOW) return false;
    t -= span + SLOW;
    return t < 2 * FAST * l->tail && t / FAST % 2 == 0;
}

Selection decode(const uint8_t *p) {
    unsigned n = !memcmp(p, "CPK\1", 4) && p[4] < BANKS && p[4] + p[5] == 255
               ? p[4] : 0;
    return (Selection){n, n, 0};
}

void encode(uint8_t *p, unsigned bank) {
    memset(p, 0xff, PAGE_BYTES);
    if (bank >= BANKS) return;
    memcpy(p, "CPK\1", 4);
    p[4] = bank;
    p[5] = (uint8_t)~bank;
}

bool due(const Selection *s, uint32_t now) {
    return s->bank != s->saved && now - s->changed >= SETTLE_MS;
}
