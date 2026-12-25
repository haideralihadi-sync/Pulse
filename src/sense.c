#include "pulse_sense.h"

static unsigned delta(unsigned x, unsigned y) { return x>y?x-y:y-x; }
static int valid(int kind) { return kind>=PS_RGB && kind<=PS_SERIES; }
size_t ps_capacity(size_t bytes) {
    size_t n=bytes/sizeof(ps_slot);
    return n>PS_MAX_SLOTS?PS_MAX_SLOTS:n;
}

static void picture(const uint8_t *p, uint8_t *v) {
    for (unsigned j=0;j<16;j++) {
        unsigned at=(j/4)*48+(j%4)*6, edge=0;
        for (unsigned c=0;c<3;c++) {
            const uint8_t *a=p+at+c;
            v[j*3+c]=(uint8_t)((a[0]+a[3]+a[24]+a[27]+2)/4);
            edge+=delta(a[0],a[3])+delta(a[0],a[24])+delta(a[27],a[3])+delta(a[27],a[24]);
        }
        v[48+j]=(uint8_t)(edge/12);
    }
}

/* Mean absolute differences over several time lags distinguish waveform
   texture, with four time slices retaining some order. Center away DC. */
static void sound(const uint8_t *p, unsigned n, uint8_t *v) {
    const uint8_t lag[15]={1,2,3,4,5,6,8,10,12,15,19,24,32,48,60};
    for (unsigned j=0;j<4;j++) {
        unsigned begin=(unsigned)((uint32_t)j*n/4),end=(unsigned)((uint32_t)(j+1)*n/4);
        uint32_t sum=0, level=0;
        for (unsigned i=begin;i<end;i++) sum+=p[i];
        unsigned mean=(unsigned)(sum/(end-begin));
        for (unsigned i=begin;i<end;i++) level+=delta(mean,p[i]);
        v[16*j+15]=(uint8_t)(level/(end-begin));
        for (unsigned k=0;k<15;k++) {
            uint32_t d=0;
            for (unsigned i=begin+lag[k];i<end;i++) d+=delta(p[i],p[i-lag[k]]);
            d=d*124/(level+end-begin);
            v[16*j+k]=(uint8_t)(d>255?255:d);
        }
    }
}

int ps_encode(int kind, const uint8_t *p, size_t len, ps_vector *out) {
    if (!p || !out || !len || len>PS_MAX_INPUT || !valid(kind)) return 0;
    unsigned n=(unsigned)len;
    uint8_t *v=out->v;
    if (kind==PS_RGB) {
        if (n!=192) return 0;
        picture(p,v);
    } else if (kind==PS_SOUND) {
        if (n<512) return 0;
        sound(p,n,v);
    } else if (kind==PS_SERIES || kind==PS_BITS) {
        if (kind==PS_SERIES && n<2) return 0;
        if (kind==PS_BITS) {
            for (unsigned i=0;i<n;i++) if (p[i]>1) return 0;
            /* Represent exact repetitions by one period, preserving phase.
               A short sample and a longer recording of the same cycle agree. */
            for (unsigned period=1;period<=128 && period<=n/2;period++) {
                if (n%period) continue;
                unsigned i=period;
                while (i<n && p[i]==p[i-period]) i++;
                if (i==n) { n=period; break; }
            }
            if (n<=PS_DIMS) {
                for (unsigned i=0;i<PS_DIMS;i++) v[i]=(uint8_t)(255*p[i%n]);
                return 1;
            }
        }
        for (unsigned i=0;i<64;i++) {
            unsigned start=(unsigned)((uint32_t)i*n/64), end=(unsigned)((uint32_t)(i+1)*n/64);
            uint32_t total=0;
            if (end==start) end++;
            for (unsigned j=start;j<end;j++) total+=p[j];
            v[i]=(uint8_t)(total*(kind==PS_BITS?255:1)/(end-start));
        }
    } else {
        uint16_t bins[64]={0};
        unsigned prev=0,peak=0;
        for (unsigned i=0;i<n;i++) {
            unsigned b=p[i];
            if (kind==PS_TEXT && b>='A' && b<='Z') b+=32;
            unsigned a=(b*13+(b>>3))%32, pair=32+(prev*7+b*11+(b>>2))%32;
            if (++bins[a]>peak) peak=bins[a];
            if (i && ++bins[pair]>peak) peak=bins[pair];
            prev=b;
        }
        for (unsigned j=0;j<64;j++) v[j]=(uint8_t)((uint32_t)bins[j]*255/peak);
    }
    return 1;
}

int ps_capture(int kind, ps_read read_frame, void *device, uint8_t *buf,
               size_t capacity, ps_vector *out) {
    if (!read_frame || !buf || !out || !valid(kind) || !capacity || capacity>PS_MAX_INPUT) return 0;
    size_t n=read_frame(device,buf,capacity);
    return n<=capacity && ps_encode(kind,buf,n,out);
}

int ps_update(ps_slot *slots, size_t n, int kind, unsigned label, const ps_vector *x) {
    if (!slots || !x || !valid(kind) || !label || label>255 || n>PS_MAX_SLOTS) return 0;
    ps_slot *s=NULL;
    for (size_t i=0;i<n;i++) {
        if (!slots[i].count) { if (!s) s=slots+i; }
        else if (slots[i].kind==kind && slots[i].label==label) { s=slots+i; break; }
    }
    if (!s) return 0;
    s->kind=(uint8_t)kind; s->label=(uint8_t)label;
    unsigned w=s->count<15?s->count:15;
    for (unsigned i=0;i<PS_DIMS;i++)
        s->center.v[i]=(uint8_t)((s->center.v[i]*w+x->v[i]+(w+1)/2)/(w+1));
    if (s->count<255) s->count++;
    return 1;
}

ps_result ps_match(const ps_slot *slots, size_t n, int kind, const ps_vector *x) {
    ps_result r={0,101,0};
    if (!slots || !x || !valid(kind) || n>PS_MAX_SLOTS) return r;
    int second=101;
    for (size_t i=0;i<n;i++) {
        if (!slots[i].count || slots[i].kind!=kind || !slots[i].label) continue;
        uint32_t sum=0,mass=0;
        for (unsigned j=0;j<PS_DIMS;j++) {
            unsigned a=x->v[j],b=slots[i].center.v[j],d=delta(a,b);
            sum+=(uint32_t)d*d; mass+=(uint32_t)a*a+(uint32_t)b*b;
        }
        /* Normalized squared distance for sparse histograms. For signals
           use a fixed scale so that silence and black remain valid inputs. */
        if (kind<PS_TEXT || kind>PS_BYTES) mass=255UL*255*PS_DIMS;
        int dist=mass?(int)((sum*100+mass/2)/mass):0;
        if (dist<r.distance) {
            second=r.distance; r.distance=dist; r.label=slots[i].label;
        } else if (dist<second) second=dist;
    }
    r.gap=second-r.distance;
    if (r.distance>(kind>=PS_TEXT && kind<=PS_BYTES?20:5) || r.gap<2) r.label=0;
    return r;
}
