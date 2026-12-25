#include "reading.h"
#include "reader_weights.h"

#define HIDDEN 16
#define BASE (HIDDEN*READ_DIM)
#define CUTOFF reader_weights[BASE+2*HIDDEN+1]
static float score(const float *x) {
    float result=reader_weights[BASE+2*HIDDEN];
    if (x[1]==0) return -100;
    for (int j=0;j<HIDDEN;j++) {
        float value=reader_weights[BASE+j];
        for (int i=0;i<READ_DIM;i++) value+=x[i]*reader_weights[i*HIDDEN+j];
        if (value>0) result+=value*reader_weights[BASE+HIDDEN+j];
    }
    return result;
}

/* Returns byte offsets for the strongest match, even if below the threshold. */
int select_sentence(const char *question,const char *body,int *start,int *end,float *best,int search) {
    sentence rows[READ_MAX];
    int count=read_features(question,body,rows);
    *best=-100;*start=*end=0;
    for (int i=0;i<count;i++) {
        const float *x=rows[i].x;
        /* Looking across many unrelated articles adds spurious matches.
           Require all content terms and numbers for date/quantity questions. */
        if (search && (x[1]<1 || ((x[18]||x[19])&&!x[14]))) continue;
        /* Feature 10 is the number of distinct terms divided by eight. */
        if (search && x[10]==2.f/8 && x[0]==1 && x[6]<.6f) continue;
        if (search==2 && (x[0]<1 || x[6]<.4f)) continue;
        float s=score(x);
        if (s>*best) {
            *best=s;*start=rows[i].begin;*end=rows[i].end;
        }
    }
    return *best>=CUTOFF;
}
