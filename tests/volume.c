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
    assert(capacity(&v)==2566 && disk_read(&v,ROOT_LBA,0,root,BLOCK));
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
    target=18; // F03P03
    begin();
    uint8_t buf[BLOCK];
    assert(disk_read(&v,0,0,buf,BLOCK));
    assert(buf[19]+256*buf[20]==2566 && buf[22]==2 && buf[17]==48);
    buf[37]=1;
    assert(disk_write(&v,0,0,buf,BLOCK));
    assert(disk_read(&v,0,0,buf,BLOCK) && buf[37]==1);
    buf[37]=0;
    assert(disk_write(&v,0,0,buf,BLOCK));
    assert(disk_read(&v,ROOT_LBA,0,buf,BLOCK));
    buf[50]=33;
    assert(disk_write(&v,ROOT_LBA,0,buf,BLOCK) && !v.failed && !writes);
    // Event 51 showed WRITE10 at LBA 3 for three sectors. Exercise both
    // the whole request and the sector-sized callbacks used by TinyUSB.
    uint8_t dir[ROOT_BLOCKS*BLOCK];
    assert(disk_read(&v,ROOT_LBA,0,dir,sizeof dir));
    dir[54]=7;
    dir[64]=0xe5;
    dir[BLOCK]=0xe5;
    memcpy(dir+2*BLOCK,"TEMP    TMP",11);
    assert(disk_write(&v,ROOT_LBA,0,dir,sizeof dir));
    dir[46]=42;
    dir[BLOCK+32]=0xe5;
    dir[2*BLOCK]=0xe5;
    for (unsigned i=0;i<ROOT_BLOCKS;i++)
        assert(disk_write(&v,ROOT_LBA+i,0,dir+i*BLOCK,BLOCK));
    assert(!v.failed && !writes && !v.covered);
    assert(!memcmp(v.header+ROOT_LBA*BLOCK,dir,sizeof dir));
    memcpy(dir+64,"ALIAS   MPK",11);
    dir[64+26]=2;
    assert(!disk_write(&v,ROOT_LBA,0,dir,sizeof dir));
    assert(!v.failed && !writes && !v.covered);
    assert(disk_read(&v,HEADER,0,buf,BLOCK));
    assert(!memcmp(buf,flash+PAK_BASE+target*PAK_SIZE,BLOCK));
    for (unsigned c=18;c<642;++c) {
        const uint8_t *p=v.header+BLOCK+c*3/2;
        assert((((p[0]+p[1]*256)>>((c%2)*4))&4095)==0xff7);
    }
    for (unsigned i=HEADER+BLOCKS;i<DISK_BLOCKS;++i) {
        assert(disk_read(&v,i,0,buf,BLOCK));
        for (unsigned j=0;j<BLOCK;++j) assert(!buf[j]);
    }
    assert(!disk_write(&v,HEADER+BLOCKS,0,disk,1) && !writes);
    begin();
    assert(disk_write(&v,HEADER,0,disk,100));
    v.ejected = true;
    assert(!disk_write(&v,HEADER,100,disk,10) && !disk_read(&v,0,0,root,1));
    begin();
    assert(!v.covered && !writes);
    assert(!disk_read(&v,DISK_BLOCKS,0,root,1) && !disk_write(&v,HEADER+BLOCKS-1,511,disk,2));
    begin();
    assert(disk_write(&v,HEADER,0,disk,PAK_SIZE-1));
    assert(disk_write(&v,HEADER,0,disk,1));
    assert(!disk_write(&v,ROOT_LBA,0,root,512));
    begin();
    assert(disk_write(&v,HEADER,0,disk,1) && !disk_write(&v,HEADER,0,disk+1,1));
    begin();
    assert(disk_write(&v,HEADER,0,disk,PAK_SIZE));
    assert(disk_write(&v,ROOT_LBA,0,v.header+ROOT_LBA*BLOCK,512) && !writes);
    root[60] = 1;
    assert(!disk_write(&v,ROOT_LBA,0,root,512) && !writes);
    for (target=0;target<BANKS;++target) {
        begin();
        assert(disk_read(&v,ROOT_LBA,0,dir,sizeof dir));
        dir[54]=7;
        assert(disk_write(&v,ROOT_LBA,0,dir,sizeof dir));
        for (int i=63;i>=0;--i) {
            assert(disk_write(&v,HEADER+i,17,disk+i*512+17,495));
            assert(disk_write(&v,HEADER+i,0,disk+i*512,17));
            assert(disk_write(&v,HEADER+i,0,disk+i*512,512));
        }
        dir[64]=0xe5;
        assert(disk_write(&v,ROOT_LBA,0,dir,sizeof dir) && writes==target);
        dir[54]=10;
        for (unsigned i=0;i<ROOT_BLOCKS;i++)
            assert(disk_write(&v,ROOT_LBA+i,0,dir+i*BLOCK,BLOCK));
        assert(!disk_write(&v,ROOT_LBA,0,root,512) && writes==target+1);
        for (unsigned i=0;i<BANKS;++i)
            assert(!memcmp(flash+PAK_BASE+i*PAK_SIZE,
                i<=target ? disk : disk+HEADER*BLOCK+i*PAK_SIZE,PAK_SIZE));
    }
    puts("PASS disk bounds, write isolation and restore coverage");
}
