#pragma once
#include "pak.h"

// Serialized model. Only one owner may mutate this state. No concurrent
// access from the GPIO core is permitted without a verified handoff.
typedef struct {
    Selection choice;
    Action queue[8];
    unsigned pending, active;
    uint8_t slot[2][PAK_SIZE];
    uint32_t last_write;
    bool dirty, saving, overflow;
} Session;

typedef bool (*Store)(unsigned bank, const uint8_t *image);
typedef const uint8_t *(*Read)(uint32_t offset);
bool start_session(Session *s, Read read);
bool request(Session *s, Action action);
bool record_write(Session *s, unsigned addr, uint8_t value, uint32_t now);
bool flush_session(Session *s, uint32_t now, Store store);
Action advance(Session *s, uint32_t now, Read read);
