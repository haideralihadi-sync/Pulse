/* Keep numerical operations and route priorities aligned with tools/train_reader.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "reading.h"
#include "reader_weights.h"

#define HIDDEN 32
#define VERIFY 16
#define EXTRA 8

static int evolved;
void select_architecture(int enabled) {evolved=REFINEMENTS?enabled:0;}
void architecture(void) {
    printf("Active reader · %s\n",evolved?"evolved":"base");
    printf("Reader · shared %d · 5 specialists · verifier %d · %d residual blocks · %d extra bytes\n",
           HIDDEN,VERIFY,REFINEMENTS,REFINEMENT_BYTES);
#if REFINEMENTS
    for (int i=0;i<REFINEMENTS;i++)
        printf("  %d. %d inputs → %d %s units\n",i+1,blocks[i].fan,blocks[i].width,
               blocks[i].smooth?"tanh":"ReLU");
#endif
}

static int route(const float *x) {
    if (x[18]) return 1;
    if (x[19]) return 2;
    if (x[20]||x[21]) return 3;
    return x[22]?4:5;
}

static float score(const float *x,int head) {
    float common=rank_bias[0],special=rank_bias[head];
    for (int j=0;j<HIDDEN;j++) {
        float value=rank_b[j];
        for (int i=0;i<READ_DIM;i++) value+=x[i]*rank_w[i*HIDDEN+j];
        if (value>0) {
            common+=value*rank_head[j];
            special+=value*rank_head[head*HIDDEN+j];
        }
    }
    return common+special;
}

static float missing_bias(const char *question,unsigned covered) {
    char terms[READ_WORDS][READ_TOKEN];
    int n=read_terms(question,terms);
    float bias=0;
    for (int i=0;i<n;i++) if (!(covered&(1u<<i))) {
        int lo=0,hi=TERM_COUNT;
        while (lo<hi) {
            int mid=(lo+hi)/2;
            int cmp=strcmp(terms[i],term_memory[mid].key);
            if (!cmp) {bias+=term_memory[mid].bias;break;}
            if (cmp<0) hi=mid;else lo=mid+1;
        }
    }
    return fmaxf(-2,fminf(2,bias));
}

static int eligible(const float *x,int search) {
    if (!x[1]) return 0;
    if (!search) return 1;
    /* Searching across articles produces more spurious matches. */
    if (x[1]<1 || ((x[18]||x[19])&&!x[14])) return 0;
    if (x[10]==2.f/8 && x[0]==1 && x[6]<.6f) return 0;
    return search!=2 || (x[0]==1 && x[6]>=.4f);
}

int rank_passage(const char *question,const char *body,reading_result *r,int search) {
    sentence rows[READ_MAX];
    float logits[READ_MAX],top=-100,second=-100;
    int winner=-1;
    *r=(reading_result){.confidence=-100,.threshold=cutoff[0]};
    r->count=read_features(question,body,rows);
    if (!r->count) return 0;
    r->route=route(rows[0].x);
    for (int i=0;i<r->count;i++) {
        if ((search&&!rows[i].search_ok)||!eligible(rows[i].x,search)) {logits[i]=-100;continue;}
        r->matched++;
        float s=logits[i]=score(rows[i].x,r->route);
        if (s>top) {second=top;top=s;winner=i;}
        else if (s>second) second=s;
    }
    if (winner<0) return 0;
    r->start=rows[winner].begin;r->end=rows[winner].end;
    if (second==-100) second=-8;
    r->margin=top-second;

    /* Stable softmax pooling. An isolated winner has unit attention mass. */
    double mass=0,exact=0,related=0;
    for (int i=0;i<r->count;i++) if (logits[i]>-100) {
        double weight=exp((double)logits[i]-top);
        mass+=weight;
        exact+=weight*rows[i].x[0];
        related+=weight*rows[i].x[1];
    }
    float input[READ_DIM+EXTRA];
    memcpy(input,rows[winner].x,sizeof rows[winner].x);
    float context[EXTRA]={top/5,second/5,r->margin/8,(float)(1/mass),
        (float)(exact/mass),(float)(related/mass),(float)r->matched/r->count,r->matched==1};
    memcpy(input+READ_DIM,context,sizeof context);
    float verdict=check_bias[0];
    for (int j=0;j<VERIFY;j++) {
        float v=check_b[j];
        for (int i=0;i<READ_DIM+EXTRA;i++) v+=input[i]*check_w[i*VERIFY+j];
        if (v>0) verdict+=v*check_head[j];
    }
    r->confidence=verdict+missing_bias(question,rows[winner].covered);
#if REFINEMENTS
    if (!evolved) return r->confidence>=r->threshold;
    float state[READ_DIM+EXTRA+READ_SIGNALS+3+4*12];
    memcpy(state,input,sizeof input);
    read_signals(question,body,state+READ_DIM+EXTRA);
    int n=READ_DIM+EXTRA+READ_SIGNALS;
    char words[READ_VOCAB][READ_TOKEN];
    int size=read_vocabulary(question,words);
    double sum=0;
    float low=0,high=0;
    for (int i=0;i<size;i++) {
        int lo=0,hi=VOCAB_COUNT;
        while (lo<hi) {
            int mid=(lo+hi)/2;
            int cmp=strcmp(words[i],lexicon[mid].word);
            if (cmp==0) {
                float z=lexicon[mid].bias;
                sum+=z;low=fminf(low,z);high=fmaxf(high,z);
                break;
            }
            if (cmp<0) hi=mid;else lo=mid+1;
        }
    }
    state[n++]=(float)sum;state[n++]=low;state[n++]=high;
    for (int k=0;k<REFINEMENTS;k++) {
        int fan=blocks[k].fan,width=blocks[k].width;
        const float *weights=blocks[k].weight,*bias=weights+width*fan;
        float shift=bias[2*width];
        for (int j=0;j<width;j++) {
            float h=bias[j];
            for (int i=0;i<fan;i++) h+=state[blocks[k].edge[i]]*weights[i*width+j];
            state[n+j]=blocks[k].smooth?tanhf(h):fmaxf(h,0);
            shift+=state[n+j]*bias[width+j];
        }
        n+=width;
        r->confidence+=shift;
    }
    r->threshold=reader_cut;
#endif
    return r->confidence>=r->threshold;
}

/* Retain the top span for evaluation even when the verifier abstains. */
int select_sentence(const char *question,const char *body,int *start,int *end,float *best,int search) {
    reading_result r;
    int keep=rank_passage(question,body,&r,search);
    *start=r.start;*end=r.end;*best=r.confidence;
    return keep;
}
