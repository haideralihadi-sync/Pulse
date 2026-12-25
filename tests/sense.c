#include "pulse_sense.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static size_t sample(void *ctx, uint8_t *p, size_t n) {
    if (!ctx) return n+1;
    for (size_t i=0;i<n;i++) p[i]=(uint8_t)(i%2);
    return n;
}
int main(void) {
    uint8_t p[PS_MAX_INPUT]={0};
    ps_vector a,b;
    assert(sizeof(ps_slot)==67 && ps_capacity(66)==0 && ps_capacity(1024)==15);
    assert(ps_capacity(9999)==PS_MAX_SLOTS);
    assert(!ps_encode(PS_RGB,p,191,&a));
    assert(!ps_encode(PS_SOUND,p,511,&a));
    assert(!ps_encode(PS_TEXT,p,PS_MAX_INPUT+1,&a));
    assert(!ps_encode(PS_BYTES,NULL,4,&a));
    assert(!ps_encode(PS_BITS,p,0,&a));
    assert(ps_encode(PS_BITS,p,1,&a) && a.v[63]==0);
    assert(!ps_capture(PS_BITS,sample,NULL,p,64,&a));
    assert(ps_capture(PS_BITS,sample,p,p,64,&a));
    assert(a.v[1]==255 && a.v[2]==0);
    assert(ps_encode(PS_BITS,p,8,&b) && !memcmp(&a,&b,sizeof a));
    p[2]=2;
    assert(!ps_encode(PS_BITS,p,64,&a));
    for (int k=PS_RGB;k<=PS_SERIES;k++) {
        ps_slot bank[2]={0};
        size_t len=k==PS_RGB?192:sizeof p;
        memset(p,0,len);
        assert(ps_encode(k,p,len,&a));
        assert(!ps_match(bank,2,k,&a).label);
        assert(!ps_update(bank,2,k,0,&a));
        assert(ps_update(bank,2,k,1,&a));
        assert(ps_match(bank,2,k,&a).label==1);
        assert(!ps_match(bank,2,k%7+1,&a).label);
        for (size_t i=0;i<len;i++) p[i]=(uint8_t)(k==PS_BITS?1:200+i%2*55);
        assert(ps_encode(k,p,len,&b));
        assert(!ps_match(bank,2,k,&b).label);
        assert(ps_update(bank,2,k,2,&b));
        assert(!ps_update(bank,2,k,3,&b));
        assert(ps_match(bank,2,k,&b).label==2);
        for (int i=0;i<300;i++) assert(ps_update(bank,2,k,2,&b));
        assert(bank[1].count==255);
        bank[1].center=a;
        assert(!ps_match(bank,2,k,&a).label);
    }
    puts("Seven encoders, capacity, capture, abstention, update saturation and ties passed.");
}
