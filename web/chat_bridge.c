#include "pulse_chat.h"
#include <stddef.h>
#define API(f) __attribute__((export_name(#f)))

static mc_memory m;
static mc_session s;
static mc_reply r;
static uint8_t buf[MC_BYTES];

void *memset(void *p, int v, size_t n) {
    uint8_t *d=p;
    while (n--) *d++=(uint8_t)v;
    return p;
}
void *memcpy(void *p, const void *q, size_t n) {
    uint8_t *d=p;
    const uint8_t *b=q;
    while (n--) *d++=*b++;
    return p;
}
API(input) uint8_t *input(void) { return buf; }
API(private_input) int private_input(void) { return mc_sensitive((const char *)buf); }
API(send) const char *send(void) {
    return mc_chat(&m,&s,(const char *)buf,&r)?r.text:0;
}
API(suggest) const char *suggest(void) { return mc_suggest(&m,(const char *)buf); }
API(info) int info(int id) {
    switch (id) {
    case 0: return sizeof m;
    case 1: return MC_SLOTS;
    case 2: return MC_VALUE-1;
    case 3: return r.type;
    case 4: return r.source-1;
    case 5: return r.changes;
    case 6: return m.turns[0]+256*m.turns[1]+65536*m.turns[2];
    case 7: return MC_INPUT-1;
    case 8: return MC_BYTES;
    default: return 0;
    }
}
API(key) const char *key(unsigned i) { return i<MC_SLOTS && m.items[i].kind?m.items[i].key:0; }
API(value) const char *value(unsigned i) { return i<MC_SLOTS && m.items[i].kind?m.items[i].value:0; }
API(kind) int kind(unsigned i) { return i<MC_SLOTS?m.items[i].kind:0; }
API(forget) int forget(int i) { return mc_remove(&m,&s,i); }
API(edit) int edit(int i) { return mc_update(&m,&s,i,(const char *)buf); }
API(reset) void reset(void) { mc_wipe(&m,&s); }
API(fresh) void fresh(void) { mc_new(&s); }
API(save) int save(void) { return mc_export(&m,buf,sizeof buf); }
API(load) int load(unsigned size) { return mc_import(&m,&s,buf,size); }
