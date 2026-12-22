#include "session.h"
#include <assert.h>
#include <stdio.h>
static Session s;
static uint8_t flash[FLASH_BYTES];
static bool race;
static const uint8_t *read_at(uint32_t off) {
    if (race) {
        race=false;
        record_write(&s,0,33,12000);
    }
    return flash+off;
}
static bool save(unsigned bank,const uint8_t *src) {
    uint32_t off;
    assert(!advance(&s,6000,read_at));
    assert(bank==0 && bank_offset(bank,&off));
    if (race) {
        race=false;
        record_write(&s,0,22,6001);
        assert(src[0]==11);
    }
    memcpy(flash+off,src,PAK_SIZE);
    return true;
}
static bool fail(unsigned bank,const uint8_t *src) {
    return bank!=0 || !src;
}
int main(void) {
    for (unsigned i=0;i<BANKS;++i) memset(flash+PAK_BASE+i*PAK_SIZE,i,PAK_SIZE);
    assert(start_session(&s,read_at));
    assert(!record_write(&s,PAK_SIZE,1,0));
    record_write(&s,0,10,0);
    request(&s,FORWARD);
    request(&s,NEXT);
    record_write(&s,0,11,1000);
    assert(!advance(&s,5000,read_at) && !flush_session(&s,5999,save));
    race=true;
    assert(!flush_session(&s,6000,save) && flash[PAK_BASE]==11);
    assert(!advance(&s,6001,read_at) && flush_session(&s,11001,save));
    assert(flash[PAK_BASE]==22);
    race=true;
    assert(!advance(&s,12000,read_at) && s.choice.bank==0);
    assert(!flush_session(&s,17000,fail) && !advance(&s,18000,read_at));
    assert(flush_session(&s,22000,save) && flash[PAK_BASE]==33);
    assert(advance(&s,22001,read_at)==FORWARD && s.choice.bank==8);
    assert(advance(&s,22002,read_at)==NEXT && s.slot[s.active][0]==9);
    request(&s,RESTORE);
    assert(!advance(&s,22003,read_at) && due(&s.choice,24002));
    encode(flash+META,s.choice.bank);
    assert(start_session(&s,read_at) && s.choice.bank==9);
    for (int i=0;i<8;++i) assert(request(&s,NEXT));
    assert(!request(&s,RESTORE) && s.overflow && !advance(&s,26000,read_at));
    puts("PASS serialized save, deferred navigation, restart, overflow");
}
