#include <assert.h>
#include <stdio.h>
#include "pak.h"

static Button b;
static uint32_t t;
static void press(unsigned length) {
    assert(!sample(&b, true, t));
    assert(!sample(&b, true, t + 25));
    assert(!sample(&b, false, t + length));
    t += length + 25;
    assert(!sample(&b, false, t));
}
static void sequence(const char *s, Action expected) {
    b = (Button){0};
    t = UINT32_MAX - 50;
    unsigned gap = 0;
    for (; *s; ++s) {
        if (gap) t += gap - 1;
        press(*s == 's' ? 1499 : 1500);
        gap = *s == 's' ? 350 : 1000;
    }
    assert(!sample(&b, false, t + gap - 1));
    assert(sample(&b, false, t + gap) == expected);
    assert(!sample(&b, false, t + gap + 1));
}
int main(void) {
    uint32_t off;
    uint8_t page[PAGE_BYTES];
    memset(page, 255, sizeof page);
    assert(decode(page).bank == 0);
    for (unsigned i = 0; i < 40; ++i) {
        assert(bank_offset(i, &off) && off == 0xc0000 + i * 32768 && !(off % 4096));
        assert(destination(i,NEXT) == i / 8 * 8 + (i + 1) % 8);
        assert(destination(i,FORWARD) == (i / 8 + 1) % 5 * 8);
        assert(destination(i,BACK) == (i / 8 + 4) % 5 * 8);
        unsigned j = i;
        for (int k = 0; k < 8; ++k) j = destination(j,NEXT);
        assert(i == j);
        encode(page,i);
        assert(decode(page).bank == i && page[255] == 255);
        page[5] ^= 1;
        assert(!decode(page).bank);
        Led l;
        indicate(&l,i,NONE,UINT32_MAX);
        unsigned slow = (i/8+1)*600;
        for (unsigned x=0; x<5500; ++x) {
            bool on = x<slow ? x%600<300 :
                x>=slow+300 && x<slow+300+(i%8+1)*240 && (x-slow-300)%240<120;
            assert(light(&l,false,x-1)==on && light(&l,true,x-1));
        }
        indicate(&l,i,NEXT,10);
        assert(light(&l,false,10) && !light(&l,false,130));
        indicate(&l,0,BACK,140);
        assert(light(&l,false,439) && !light(&l,false,440));
    }
    assert(off + PAK_SIZE == FLASH_BYTES && !bank_offset(40,&off) && !bank_offset(UINT32_MAX,&off));
    Selection s = {39,0,UINT32_MAX};
    assert(!due(&s,1998) && due(&s,1999));
    s.saved = 39;
    assert(!due(&s,3000));
    sequence("s",NEXT); sequence("ss",FORWARD); sequence("sss",BACK);
    sequence("ssss",NONE); sequence("sssss",NONE);
    sequence("l",BACKUP); sequence("ll",RESTORE); sequence("lll",NONE);
    sequence("sl",NONE); sequence("ls",NONE); sequence("sll",NONE);
    assert(!sample(&b,true,0) && !sample(&b,false,24) && !sample(&b,false,100));
    t=200;
    press(50);
    assert(sample(&b,true,t+350)==NEXT);
    assert(!sample(&b,true,t+375) && !sample(&b,false,t+400));
    assert(!sample(&b,true,t+410) && !sample(&b,false,t+420));
    assert(!sample(&b,false,t+445) && sample(&b,false,t+795)==NEXT);
    puts("PASS geometry, navigation, gestures, LED, selection");
}
