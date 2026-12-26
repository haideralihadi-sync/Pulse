/* Natural language stays data. Only the CLI can issue a command. */
#include "v4.h"
#include <math.h>

enum { T=V4_T, D=V4_D, V=V4_V, TOP=24, RESPONSE=192 };

static int winner(const float *logits) {
    int best=0;
    for (int i=1;i<V;i++) if (logits[i]>logits[best]) best=i;
    return best;
}

static void probe(void) {
    const token ids[]={0,2,100,200,3};
    float z[V];
    for (int mode=0;mode<2;mode++) {
        const float *h=NULL;
        if (!mode) h=v4_forward(ids,0,5)+4*D;
        else for (int i=0;i<5;i++) h=v4_forward(ids+i,i,1);
        v4_output(h,z,1);
        int top=winner(z);
        double sum=0;
        for (int i=0;i<V;i++) sum+=exp(z[i]-z[top]);
        printf("%s top %d logit %.7f logsumexp %.7f\n",mode?"Cached":"Batched",top,z[top],z[top]+log(sum));
    }
}

int v4_command(pulse *p,const char *s) {
    if (p->core||p->compact) return 0;
    if (!strcmp(s,"/lm")) v4_summary();
    else if (!strcmp(s,"/probe")) probe();
    else if (!strncmp(s,"/score ",7)) v4_score(s+7);
    else if (!strncmp(s,"/tokens ",8)) {
        token ids[LINE];
        size_t n=v4_encode(s+8,ids);
        printf("%zu tokens",n);
        for (size_t i=0;i<n;i++) printf(" %u",ids[i]);
        puts("");
    } else return 0;
    return 1;
}

/* Keep only complete earlier turns. Never reinterpret a token from user data as a role. */
static int prepare(pulse *p,token *input,int budget) {
    token prompt[LINE];
    int n=(int)v4_encode(p->pending,prompt);
    int cap=T-budget-(p->literal?1:3);
    int skip=n>cap?n-cap:0;
    if (skip) fputs("Long input · using the last part of the prompt.\n",stdout);
    n-=skip;
    int used=0;
    input[used++]=V4_BOS;
    if (!p->literal) {
        int first=0;
        while (p->history_tokens-first+n>cap) {
            do {first++;} while (first<p->history_tokens&&p->dialogue[first]!=V4_USER);
        }
        int previous=p->history_tokens-first;
        memcpy(input+used,p->dialogue+first,previous*sizeof(token));
        used+=previous;
        input[used++]=V4_USER;
    }
    memcpy(input+used,prompt+skip,n*sizeof(token));
    used+=n;
    if (!p->literal) input[used++]=V4_ASSIST;
    return used;
}

static token sample(float *z,const token *generated,int n,uint32_t *seed) {
    /* Discourage repeated trigrams without banning ordinary repeated words. */
    for (int i=0;i<n;i++) {
        z[generated[i]]-=.14f;
        if (i>=2&&generated[i-2]==generated[n-2]&&generated[i-1]==generated[n-1])
            z[generated[i]]-=4.5f;
    }
    token ids[TOP]={0};
    int size=0;
    for (token id=1;id<V;id++) {
        if (id<=V4_PAD&&!(id==V4_END&&n)) continue;
        if (!isfinite(z[id])) continue;
        if (size==TOP&&z[id]<=z[ids[TOP-1]]) continue;
        int j=size<TOP?size++:TOP-1;
        while (j>0&&z[ids[j-1]]<z[id]) {ids[j]=ids[j-1];j--;}
        ids[j]=id;
    }
    if (!size) return V4_END;
    float mass[TOP],sum=0;
    for (int i=0;i<size;i++) {
        float delta=z[ids[i]]-z[ids[0]];
        if (delta < -2.8f) {size=i;break;}
        mass[i]=expf(delta/.65f);
        sum+=mass[i];
    }
    *seed=*seed*1664525u+1013904223u;
    float r=(*seed>>8)*(sum/16777216.f);
    for (int i=0;i<size;i++) if ((r-=mass[i])<0) return ids[i];
    return ids[0];
}

/* Byte BPE can stop mid-codepoint. Discard invalid bytes and terminal controls. */
static void display_text(char *s,int len) {
    int j=0;
    for (int i=0;i<len;) {
        unsigned c=(unsigned char)s[i++];
        if (c<128) {
            if (c=='\n'||c=='\t') c=' ';
            if (c>=32&&c!=127) s[j++]=(char)c;
            continue;
        }
        if (c<194||c>244) continue;
        int more=c<224?1:c<240?2:3;
        unsigned cp=c&(127u>>(more+1));
        int start=i-1;
        while (more&&i<len&&((unsigned char)s[i]&192)==128) {
            cp=(cp<<6)|((unsigned char)s[i++]&63);
            more--;
        }
        if (more||cp<160||(c>=224&&cp<2048)||(c>=240&&cp<65536)||
            (cp>=0xd800&&cp<=0xdfff)||cp>0x10ffff||(cp>=0x202a&&cp<=0x202e)||
            (cp>=0x2066&&cp<=0x2069)) continue;
        memmove(s+j,s+start,(size_t)(i-start));j+=i-start;
    }
    s[j]=0;
}

void v4_generate(pulse *p) {
    token ids[T+1];
    int budget=p->brief<0?32:p->brief>0?RESPONSE:96;
    int prompt=prepare(p,ids,budget),n=0,bytes=0;
    float logits[V];
    const float *hidden=v4_forward(ids,0,prompt)+(prompt-1)*D;
    char answer[RESPONSE*40+1];
    uint32_t seed=401;
    for (int i=0;i<prompt;i++) seed=seed*33u+ids[i];
    while (n<budget) {
        v4_output(hidden,logits,1);
        v4_personalize(hidden,logits);
        token next=sample(logits,ids+prompt,n,&seed);
        if (next==V4_END) break;
        ids[prompt+n]=next;
        bytes+=v4_decode(next,answer+bytes);
        n++;
        if (n>=budget) break;
        hidden=v4_forward(ids+prompt+n-1,prompt+n-1,1);
    }
    display_text(answer,bytes);
    char *result=trim(answer);
    if (!*result) result="I couldn't generate a usable reply. Try a shorter question.";
    printf("Pulse 4 · unverified · %s%s\n",result,n==budget?" …":"");
    snprintf(p->evidence,sizeof p->evidence,
            "Generated locally by Pulse 4 using %d context tokens and %d new tokens. No source verified.",prompt,n);
    if (!p->literal) {
        int used=prompt+n-1;
        memcpy(p->dialogue,ids+1,used*sizeof(token));
        p->dialogue[used++]=V4_END;
        p->history_tokens=used;
        snprintf(p->history,sizeof p->history,"User: %.400s\nPulse: %.400s\n",p->pending,result);
    }
    p->pending[0]=0;
}
