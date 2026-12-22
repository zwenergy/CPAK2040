#include "volume.h"

_Static_assert(PAK_SIZE % (BLOCK * SPC) == 0 && BANKS * CHAIN < 4085 &&
               HEADER + BANKS * BLOCKS <= UINT16_MAX, "FAT12 geometry");

static void put16(uint8_t *p, unsigned value) {
    p[0] = value;
    p[1] = value >> 8;
}

static void link_cluster(uint8_t *fat, unsigned id, unsigned next) {
    uint8_t *p = fat + id * 3 / 2;
    if (id & 1) {
        p[0] |= next << 4;
        p[1] = next >> 4;
    } else {
        p[0] = next;
        p[1] = next >> 8;
    }
}

unsigned capacity(const Volume *v) {
    (void)v;
    return DISK_BLOCKS;
}

bool mount_volume(Volume *v, bool writable, unsigned target) {
    memset(v, 0, sizeof *v);
    if (target >= BANKS) {
        v->ejected = true;
        return false;
    }
    v->target = target;
    v->writable = writable;
    // Keep the working backup geometry when Windows reuses the same USB ID.
    unsigned fatsz = FAT_BLOCKS;
    unsigned rootsz = ROOT_BLOCKS;
    v->data = 1 + fatsz + rootsz;
    uint8_t *boot = v->header, *fat = boot + BLOCK, *root = fat + fatsz * BLOCK;
    memcpy(boot, "\xeb\x3c\x90" "MSDOS5.0", 11);
    put16(boot + 11, BLOCK);
    boot[13] = SPC;
    boot[14] = boot[16] = 1;
    put16(boot + 17, rootsz * DIR_PER_BLOCK);
    put16(boot + 19, capacity(v));
    boot[21] = 0xf8;
    put16(boot + 22, fatsz);
    boot[24] = boot[26] = 1;
    boot[36] = 0x80;
    boot[38] = 0x29;
    put16(boot + 39, writable ? 0x4000 + target : 0x2040);
    memcpy(boot + 43, "CPAK2040   FAT12   ", 19);
    put16(boot + 510, 0xaa55);
    memcpy(root, boot + 43, 11);
    root[11] = 8;
    link_cluster(fat, 0, 0xff8);
    link_cluster(fat, 1, 0xfff);
    for (unsigned i = 0; i < (writable ? 1 : BANKS); ++i) {
        uint8_t *entry = root + (i + 1) * 32;
        memcpy(entry, writable ? "MEMPAK  MPK" : "F01P01  MPK", 11);
        if (!writable) {
            entry[2] += i / PACKS_PER_FOLDER;
            entry[5] += i % PACKS_PER_FOLDER;
        }
        entry[11] = 0x20;
        put16(entry + 24, 0x21);
        unsigned first = 2 + i * CHAIN;
        put16(entry + 26, first);
        put16(entry + 28, PAK_SIZE);
        for (unsigned j = 0; j < CHAIN; ++j)
            link_cluster(fat, first + j, j + 1 == CHAIN ? 0xfff : first + j + 1);
    }
    // FAT12 bad-cluster markers exclude the virtual padding from allocation.
    if (writable) {
        for (unsigned c = 2 + CHAIN; c < 2 + BANKS * CHAIN; ++c)
            link_cluster(fat, c, 0xff7);
    }
    return true;
}

static bool valid(const Volume *v, uint32_t lba, uint32_t offset, uint32_t n) {
    return !v->ejected && lba < capacity(v) && offset < BLOCK && n &&
           n <= (capacity(v) - lba) * BLOCK - offset;
}

bool disk_read(const Volume *v, uint32_t lba, uint32_t offset, void *out, uint32_t n) {
    if (!valid(v,lba,offset,n)) return false;
    uint32_t pos = lba * BLOCK + offset, start = v->data * BLOCK;
    uint8_t *dst = out;
    while (n) {
        uint32_t take, base;
        const uint8_t *src;
        if (pos < start) {
            take = start - pos;
            src = v->header + pos;
        } else if (v->writable && pos - start >= PAK_SIZE) {
            memset(dst,0,n);
            return true;
        } else {
            unsigned bank = v->writable ? v->target : (pos - start) / PAK_SIZE;
            if (!bank_offset(bank,&base)) return false;
            unsigned within = (pos - start) % PAK_SIZE;
            take = PAK_SIZE - within;
            src = flash_at(base + within);
        }
        if (take > n) take = n;
        memcpy(dst,src,take);
        dst += take;
        pos += take;
        n -= take;
    }
    return true;
}

// Explorer may write all three directory sectors just to touch timestamps
// or create/remove a zero-length entry. Only MEMPAK may own data clusters.
static bool directory_write(Volume *v, unsigned lba, const uint8_t *in, unsigned n) {
    uint8_t *old = v->header + lba * BLOCK;
    if (n % BLOCK) return false;
    bool first = lba == ROOT_LBA;
    if (first) {
        // Preserve label, file name, attributes, cluster words and size.
        // Bytes 12..19 and 22..25 in each entry are case and time fields.
        for (unsigned i = 0; i < 64; i += 32) {
            if (memcmp(old+i,in+i,12) || memcmp(old+i+20,in+i+20,2) ||
                memcmp(old+i+26,in+i+26,6)) return false;
        }
    }
    for (unsigned i = first ? 64 : 0; i < n; i += 32) {
        const uint8_t *entry = in+i;
        if (!entry[0] || entry[0] == 0xe5 || entry[11] == 0x0f) continue;
        if (entry[20] || entry[21] || memcmp(entry+26,"\0\0\0\0\0\0",6) ||
            !memcmp(entry,"MEMPAK  MPK",11)) return false;
    }
    // Never use unrelated directory activity as a completion signal.
    if (first && v->covered && memcmp(old+54,in+54,4)) {
        if (v->covered != PAK_SIZE || !store_bank(v->target,v->image)) return false;
        v->committed = true;
    }
    memcpy(old,in,n);
    return true;
}

// Only fixed-chain in-place replacement is supported. An ambiguous write
// after staging starts invalidates the attempt to prevent combining images.
bool disk_write(Volume *v, uint32_t lba, uint32_t offset, const uint8_t *in, uint32_t n) {
    if (!v->writable || v->failed) return false;
    if (!valid(v,lba,offset,n)) goto reject;
    // TinyUSB delivers a multi-sector WRITE10 one sector at a time. Allow
    // unchanged trailing directory sectors while waiting for the reset.
    if (v->committed)
        return lba > ROOT_LBA && lba < HEADER && !offset && n == BLOCK &&
               !memcmp(v->header+lba*BLOCK,in,BLOCK);
    if (lba < v->data) {
        uint8_t *old = v->header + lba * BLOCK + offset;
        if (n > (v->data - lba) * BLOCK - offset) goto reject;
        if (!memcmp(old,in,n)) return true;
        // Windows may toggle FAT12 dirty/status bits on mount. Mirror only
        // these bits in SRAM. A status update can never commit an image.
        if (!lba && offset <= 37 && n > 37 - offset && n <= BLOCK - offset) {
            unsigned i = 37 - offset;
            if (!memcmp(old,in,i) && !((old[i] ^ in[i]) & ~3u) &&
                !memcmp(old+i+1,in+i+1,n-i-1)) {
                old[i] = in[i];
                return true;
            }
        }
        if (lba >= ROOT_LBA && !offset && directory_write(v,lba,in,n)) return true;
        goto reject;
    }
    unsigned pos = (lba - v->data) * BLOCK + offset;
    if (pos >= PAK_SIZE || n > PAK_SIZE - pos) goto reject;
    for (unsigned i = 0; i < n; ++i, ++pos) {
        uint8_t mask = 1u << (pos % 8);
        uint8_t *byte = &v->seen[pos / 8];
        if (*byte & mask) {
            if (v->image[pos] != in[i]) goto reject;
        } else {
            *byte |= mask;
            v->image[pos] = in[i];
            ++v->covered;
        }
    }
    return true;
reject:
    if (v->covered || lba >= v->data) v->failed = true;
    return false;
}
