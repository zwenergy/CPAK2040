#include "session.h"

static bool load(Session *s, unsigned bank, unsigned slot, Read read) {
    uint32_t off;
    if (!bank_offset(bank,&off)) return false;
    const uint8_t *src = read(off);
    if (!src) return false;
    memcpy(s->slot[slot],src,PAK_SIZE);
    return true;
}

bool start_session(Session *s, Read read) {
    memset(s,0,sizeof *s);
    s->choice = decode(read(META));
    return load(s,s->choice.bank,0,read);
}

bool request(Session *s, Action a) {
    if (a == NONE || s->overflow) return false;
    if (s->pending == sizeof s->queue / sizeof *s->queue) {
        // Reject the entire unacknowledged batch, including USB commands.
        s->pending = 0;
        s->overflow = true;
        return false;
    }
    s->queue[s->pending++] = a;
    return true;
}

bool record_write(Session *s, unsigned addr, uint8_t value, uint32_t now) {
    if (addr >= PAK_SIZE) return false;
    s->slot[s->active][addr] = value;
    s->dirty = true;
    s->last_write = now;
    return true;
}

bool flush_session(Session *s, uint32_t now, Store store) {
    if (s->saving || !s->dirty || now - s->last_write < QUIET_MS) return false;
    unsigned bank = s->choice.bank;
    uint8_t *snapshot = s->slot[s->active ^ 1];
    memcpy(snapshot,s->slot[s->active],PAK_SIZE);
    // Model writes delivered while the store is in flight. Snapshot and
    // destination remain fixed. A new write sets dirty again.
    s->saving = true;
    s->dirty = false;
    if (!store(bank,snapshot)) {
        s->last_write = now;
        s->dirty = true;
    }
    s->saving = false;
    return !s->dirty;
}

Action advance(Session *s, uint32_t now, Read read) {
    if (!s->pending || s->saving || s->dirty || s->overflow) return NONE;
    Action a = s->queue[0];
    if (a == RESTORE || a == BACKUP) {
        if (s->choice.saved != s->choice.bank) return NONE;
    } else {
        unsigned next = destination(s->choice.bank,a);
        if (!load(s,next,s->active ^ 1,read) || s->dirty) return NONE;
        s->active ^= 1;
        s->choice.bank = next;
        s->choice.changed = now;
    }
    --s->pending;
    memmove(s->queue,s->queue+1,s->pending*sizeof *s->queue);
    return a;
}
