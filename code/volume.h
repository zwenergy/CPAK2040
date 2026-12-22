#pragma once
#include "pak.h"
enum {
    BLOCK = 512, SPC = 4, BLOCKS = PAK_SIZE / BLOCK, CHAIN = BLOCKS / SPC,
    DIR_PER_BLOCK = BLOCK / 32,
    FAT_BLOCKS = ((BANKS * CHAIN + 2) * 3 + 2 * BLOCK - 1) / (2 * BLOCK),
    ROOT_BLOCKS = (BANKS + 1 + DIR_PER_BLOCK - 1) / DIR_PER_BLOCK,
    ROOT_LBA = 1 + FAT_BLOCKS, HEADER = ROOT_LBA + ROOT_BLOCKS,
    DISK_BLOCKS = HEADER + BANKS * BLOCKS
};
typedef struct {
    uint8_t header[HEADER * BLOCK], image[PAK_SIZE], seen[PAK_SIZE / 8];
    unsigned target, data, covered;
    bool writable, failed, committed, ejected;
} Volume;

// Backend offsets are relative to the beginning of flash.
const uint8_t *flash_at(uint32_t offset);
bool store_bank(unsigned bank, const uint8_t *image);
bool mount_volume(Volume *v, bool writable, unsigned target);
unsigned capacity(const Volume *v);
bool disk_read(const Volume *v, uint32_t lba, uint32_t offset, void *out, uint32_t n);
bool disk_write(Volume *v, uint32_t lba, uint32_t offset, const uint8_t *in, uint32_t n);
