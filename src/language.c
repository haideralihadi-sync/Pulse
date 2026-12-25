#include "pulse_language.h"
#include <float.h>
#if FLT_RADIX != 2 || FLT_MANT_DIG != 24 || FLT_MAX_EXP != 128
#error "MLN1 inference requires IEEE binary32."
#endif
static uint16_t symbol(const uint8_t *model,int i) {
    return (uint16_t)(model[8+2*i]+256u*model[9+2*i]);
}
static float scale(const uint8_t *p) {
    union { uint32_t u; float f; } a;
    a.u=p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
    return a.f;
}
int ml_valid(const uint8_t *model, unsigned size) {
    static const uint8_t header[8]={'M','L','N','1',112,8,8,36};
    static const int blocks[5]={896,2304,36,4032,112};
    if (!model || size!=ML_BYTES) return 0;
    for (int i=0;i<8;++i) if (model[i]!=header[i]) return 0;
    int offset=232;
    for (int i=0;i<5;++i) {
        float k=scale(model+offset);
        if (!(k>0 && k<100)) return 0;
        offset+=4+blocks[i];
    }
    return offset==ML_BYTES;
}
void ml_begin(ml_context *ctx,int field) {
    for (int j=0;j<ML_WINDOW;++j) ctx->ids[j]=(uint8_t)(field>=1 && field<=3?field:0);
}
void ml_push(const uint8_t *model,ml_context *ctx,uint16_t cp) {
    if (cp>='A' && cp<='Z') cp=(uint16_t)(cp+32);
    for (int i=1;i<ML_WINDOW;++i) ctx->ids[i-1]=ctx->ids[i];
    ctx->ids[7]=0;
    for (int i=4;i<ML_VOCAB;++i) if (symbol(model,i)==cp) {ctx->ids[7]=(uint8_t)i;break;}
}
uint16_t ml_predict(const uint8_t *model,const ml_context *ctx) {
    const uint8_t *p=model+232;
    float ek=scale(p);
    const int8_t *embed=(const int8_t *)(p+4);
    p+=900;
    float wk=scale(p);
    const int8_t *w=(const int8_t *)(p+4);
    p+=2308;
    float bk=scale(p);
    const int8_t *b=(const int8_t *)(p+4);
    p+=40;
    float vk=scale(p);
    const int8_t *v=(const int8_t *)(p+4);
    p+=4036;
    float ck=scale(p);
    const int8_t *c=(const int8_t *)(p+4);
    float hidden[36];
    for (int j=0;j<ML_WINDOW;++j) if (ctx->ids[j]>=112) return 0;
    for (int j=0;j<36;++j) {
        int32_t sum=0;
        for (int t=0;t<64;++t) sum+=embed[ctx->ids[t/8]*8+t%8]*w[t*36+j];
        float value=(float)sum*(ek*wk)+bk*b[j];
        hidden[j]=value>0?value:0;
    }
    float best=-FLT_MAX;
    int top=0;
    for (int i=4;i<ML_VOCAB;++i) {
        float z=0;
        for (int j=0;j<36;++j) z+=hidden[j]*v[j*ML_VOCAB+i];
        z=z*vk+ck*c[i];
        if (z>best) {best=z;top=i;}
    }
    return symbol(model,top);
}
