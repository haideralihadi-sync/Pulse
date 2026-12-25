#include "pulse_sense.h"
#define API(f) __attribute__((export_name(#f)))
static uint8_t input[PS_MAX_INPUT];
static ps_vector x;
static ps_slot slots[PS_MAX_SLOTS];

API(data_ptr) uint8_t *data_ptr(void) { return input; }
API(bank_ptr) ps_slot *bank_ptr(void) { return slots; }
API(slot_size) int slot_size(void) { return sizeof(ps_slot); }
API(vector_ptr) uint8_t *vector_ptr(void) { return x.v; }
API(encode) int encode(int kind, unsigned length) { return ps_encode(kind,input,length,&x); }
API(teach) int teach(int n, int kind, unsigned label) { return ps_update(slots,n,kind,label,&x); }
API(match) int match(int n, int kind) {
    ps_result r=ps_match(slots,n,kind,&x);
    return r.label+256*r.distance+65536*r.gap;
}

void *memset(void *ptr, int v, size_t n) {
    uint8_t *p=ptr;
    while (n--) *p++=(uint8_t)v;
    return ptr;
}
