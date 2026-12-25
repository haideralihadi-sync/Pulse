/* Replace adc_frame with your board's driver. This example runs on a host
   without a connected sensor. It also compiles as a freestanding object. */
#include "pulse_sense.h"
static size_t adc_frame(void *context, uint8_t *out, size_t capacity) {
    uint8_t *trace=context;
    if (capacity<8) return 0;
    for (unsigned i=0;i<8;i++) out[i]=trace[i];
    return 8;
}
int main(void) {
    ps_slot labels[2]={0};
    uint8_t input[8],up[]={1,35,70,100,140,170,200,225},down[]={230,201,168,143,100,67,30,4};
    ps_vector x;
    if (!ps_capture(PS_SERIES,adc_frame,up,input,sizeof input,&x) ||
        !ps_update(labels,2,PS_SERIES,1,&x) ||
        !ps_capture(PS_SERIES,adc_frame,down,input,sizeof input,&x) ||
        !ps_update(labels,2,PS_SERIES,2,&x)) return 1;
    up[6]=195;
    if (!ps_capture(PS_SERIES,adc_frame,up,input,sizeof input,&x)) return 1;
    return ps_match(labels,2,PS_SERIES,&x).label==1?0:1;
}
