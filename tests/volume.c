#include <assert.h>
#include <stdio.h>
#include "volume.h"

static Volume v;
static uint8_t flash[FLASH_BYTES], disk[(HEADER+BANKS*BLOCKS)*BLOCK], root[BLOCK];
static unsigned writes, target;
const uint8_t *flash_at(uint32_t offset) {
    assert(offset >= PAK_BASE && offset < FLASH_BYTES);
    return flash+offset;
}
bool store_bank(unsigned bank, const uint8_t *image) {
    uint32_t off;
    assert(bank == target && bank_offset(bank,&off));
    ++writes;
    memcpy(flash+off,image,PAK_SIZE);
    return true;
}
static void begin(void) {
    assert(mount_volume(&v,true,target));
    assert(capacity(&v)==67 && disk_read(&v,2,0,root,BLOCK));
    root[54] = 10;
}
int main(void) {
    for (unsigned i=0;i<BANKS*PAK_SIZE;++i)
        flash[PAK_BASE+i]=(i/PAK_SIZE*7+i/512+i%251)%256;
    assert(!mount_volume(&v,true,40));
    assert(mount_volume(&v,false,0) && capacity(&v)==2566);
    assert(!disk_write(&v,6,0,root,512));
    assert(disk_read(&v,0,0,disk,sizeof disk));
    assert(!disk_read(&v,2565,511,root,2) && !disk_read(&v,0,512,root,1));
    assert(!disk_read(&v,UINT32_MAX,0,root,1) && !disk_read(&v,0,0,root,UINT32_MAX));
    FILE *f=fopen(".build/backup.img","wb");
    assert(f && fwrite(disk,1,sizeof disk,f)==sizeof disk && fclose(f)==0);
    begin();
    assert(disk_write(&v,3,0,disk,100));
    v.ejected = true;
    assert(!disk_write(&v,3,100,disk,10) && !disk_read(&v,0,0,root,1));
    begin();
    assert(!v.covered && !writes);
    assert(!disk_read(&v,67,0,root,1) && !disk_write(&v,66,511,disk,2));
    begin();
    assert(disk_write(&v,3,0,disk,PAK_SIZE-1));
    assert(disk_write(&v,3,0,disk,1));
    assert(!disk_write(&v,2,0,root,512));
    begin();
    assert(disk_write(&v,3,0,disk,1) && !disk_write(&v,3,0,disk+1,1));
    begin();
    assert(disk_write(&v,3,0,disk,PAK_SIZE));
    assert(disk_write(&v,2,0,v.header+1024,512) && !writes);
    root[60] = 1;
    assert(!disk_write(&v,2,0,root,512) && !writes);
    for (target=0;target<BANKS;++target) {
        begin();
        for (int i=63;i>=0;--i) {
            assert(disk_write(&v,3+i,17,disk+i*512+17,495));
            assert(disk_write(&v,3+i,0,disk+i*512,17));
            assert(disk_write(&v,3+i,0,disk+i*512,512));
        }
        assert(writes==target && disk_write(&v,2,0,root,512));
        assert(!disk_write(&v,2,0,root,512) && writes==target+1);
        for (unsigned i=0;i<BANKS;++i)
            assert(!memcmp(flash+PAK_BASE+i*PAK_SIZE,
                i<=target ? disk : disk+HEADER*BLOCK+i*PAK_SIZE,PAK_SIZE));
    }
    puts("PASS disk bounds, write isolation and restore coverage");
}
