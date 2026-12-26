/* The shared GRU has PyTorch's reset/update/new gate ordering. No external
   inference library. The personal decoder is trained on observed text only. */
#include "gru.h"
#include "gru_weights.h"
#include <math.h>

enum { EMB=32, MAX_LAYERS=3, WIDTH=8, INPUT=HID+WIDTH };
typedef struct {
    float in[WIDTH][INPUT],out[VOC][WIDTH];
} block;
typedef struct {
    uint32_t turns,steps,depth,added,pruned,trials,rejected,age,seen;
    float gain,remove_gain,last_bpc;
    uint32_t widths[MAX_LAYERS+1];
    float weight[VOC][HID],bias[VOC];
    block layer[MAX_LAYERS+1];
} decoder;
static decoder net;  /* One interactive profile per process. */

static float sigmoid(float x) {return 1.f/(1.f+expf(-x));}
static float clip(float v) {return fminf(1.f,fmaxf(-1.f,v));}
static int id(unsigned char c) {return c=='\n'?0:c>=32&&c<=126?c-31:1;}

void lm_step(prefix *x,int token) {
    if (x->predicted) {
        x->mix=x->next_mix[token];
        x->predicted=0;
    }
    float gates[HID*3];
    for (int j=0;j<3*HID;j++) {
        int sum=0;
        for (int i=0;i<EMB;i++) sum+=emb[token*EMB+i]*wi[j*EMB+i];
        float input=sum*(kemb*kwi)+bi[j]*kbi;
        float prev=0;
        for (int i=0;i<HID;i++) prev+=wh[j*HID+i]*x->h[i];
        prev=prev*kwh+bh[j]*kbh;
        gates[j]=j<2*HID?sigmoid(input+prev):tanhf(input+gates[j-2*HID]*prev);
    }
    for (int j=0;j<HID;j++) {
        float z=gates[j+HID];
        x->h[j]=z*x->h[j]+(1-z)*gates[j+2*HID];
    }
}
void lm_feed(prefix *x,const char *text) {
    for (;*text;text++) lm_step(x,id((unsigned char)*text));
}

static void logits(const prefix *x,float *z,float *base) {
    for (int j=0;j<VOC;j++) {
        float a=0,b=0;
        for (int i=0;i<HID;i++) {
            a+=wo[j*HID+i]*x->h[i];
            b+=net.weight[j][i]*x->h[i];
        }
        float shared=a*kwo+bo[j]*kbo;
        if (base) base[j]=shared;
        z[j]=shared+b+net.bias[j];
    }
}

static void probs(const float *z,float *p) {
    float top=z[0],s=0;
    for (int j=1;j<VOC;j++) if (top<z[j]) top=z[j];
    for (int j=0;j<VOC;j++) {p[j]=expf(z[j]-top);s+=p[j];}
    for (int j=0;j<VOC;j++) p[j]/=s;
}

typedef struct {float input[INPUT],h[WIDTH];} activation;
static void forward(const prefix *x,activation *a,unsigned l,float *z) {
    activation *v=&a[l];
    const block *w=&net.layer[l];
    memcpy(v->input,x->h,sizeof x->h);
    if (l) memcpy(v->input+HID,a[l-1].h,sizeof v->h);
    for (unsigned r=0;r<net.widths[l];r++) {
        float sum=0;
        for (int i=0;i<INPUT;i++) sum+=w->in[r][i]*v->input[i];
        v->h[r]=tanhf(sum);
        for (int j=0;j<VOC;j++) z[j]+=v->h[r]*w->out[j][r];
    }
}
void lm_probs(prefix *x,float *p) {
    float z[VOC],base[VOC],prior[VOC];
    activation a[MAX_LAYERS+1]={0};
    logits(x,z,base);
    for (unsigned l=0;l<net.depth;l++) forward(x,a,l,z);
    probs(z,p);
    if (!net.steps) return;
    /* Protect unrelated subjects with a Bayesian mixture of the shared and
       personal decoders. A small switch probability lets a topic change.
       Update the posterior only after the next character is observed. */
    probs(base,prior);
    float w=x->mix>0?x->mix:.20f;
    for (int j=0;j<VOC;j++) {
        float local=w*p[j];
        p[j]=local+(1-w)*prior[j];
        x->next_mix[j]=.002f+.99f*local/fmaxf(p[j],1e-30f);
    }
    x->predicted=1;
}

static float nll(float p) {return -log2f(fmaxf(p,1e-20f));}
float lm_loss(prefix x,const char *text) {
    float total=0,p[VOC];
    int n=0;
    for (;*text;text++) {
        unsigned char c=(unsigned char)*text;
        if (c>126) continue;
        lm_probs(&x,p);
        total+=nll(p[id(c)]);
        lm_step(&x,id(c));n++;
    }
    return n?total/n:0;
}

static void propose(void) {
    if (net.depth<MAX_LAYERS) {
        unsigned l=net.depth;
        block *w=&net.layer[l];
        memset(w,0,sizeof *w);
        net.widths[l]=net.trials%2?8:4;
        uint32_t state=3037u+net.trials*8783u;
        for (unsigned r=0;r<net.widths[l];r++) for (int i=0;i<INPUT;i++) {
            state=1664525u*state+1013904223u;
            w->in[r][i]=((float)(state>>16)/32768.f-1.f)*.22f;
        }
        /* Zero output preserves the parent's predictions until the first update. */
        net.trials++;
    }
    net.gain=net.remove_gain=0;
    net.age=net.seen=0;
}
static void reset(void) {memset(&net,0,sizeof net);propose();}

/* Cases shared by candidate and parent are measured BEFORE updating either.
   Each block has its own local loss gradient; previous layers are held fixed
   for the proposed block so a failed experiment cannot alter the parent. */
static void update(activation *a,unsigned l,const float *p,int label,float rate) {
    block *w=&net.layer[l];
    for (unsigned r=0;r<net.widths[l];r++) {
        float grad=0,h=a[l].h[r];
        for (int j=0;j<VOC;j++) {
            float diff=(j==label)-p[j];
            grad+=diff*w->out[j][r];
            w->out[j][r]=clip(.9999f*w->out[j][r]+rate*diff*h);
        }
        grad=rate*clip(grad)*(1-h*h);
        for (int i=0;i<INPUT;i++) w->in[r][i]=clip(w->in[r][i]+grad*a[l].input[i]);
    }
}

static float learn(prefix *x,int y) {
    float z[VOC],p[VOC],other[VOC];
    activation a[MAX_LAYERS+1]={0};
    logits(x,z,NULL);
    for (unsigned l=0;l<net.depth;l++) {
        if (l+1==net.depth) probs(z,other);
        forward(x,a,l,z);
    }
    probs(z,p);
    float loss=nll(p[y]);
    if (net.depth) net.remove_gain+=loss-nll(other[y]);
    if (net.depth<MAX_LAYERS) {
        forward(x,a,net.depth,z);
        probs(z,other);
        net.gain+=loss-nll(other[y]);
        update(a,net.depth,other,y,.045f);
    }
    for (unsigned l=0;l<net.depth;l++) update(a,l,p,y,.025f);
    /* SGD on the effective output matrix W0 + delta. Decay to the trained prior. */
    for (int j=0;j<VOC;j++) {
        float d=(j==y)-p[j];
        net.bias[j]=clip(.9998f*net.bias[j]+.012f*d);
        for (int i=0;i<HID;i++)
            net.weight[j][i]=clip(.9998f*net.weight[j][i]+.011f*d*x->h[i]);
    }
    net.seen++;net.steps++;
    lm_step(x,y);
    return loss;
}

static uint32_t checksum(void) {
    uint32_t hash=2166136261u;
    const unsigned char *bytes=(const unsigned char *)&net;
    for (size_t i=0;i<sizeof net;i++) hash=(hash^bytes[i])*16777619u;
    return hash;
}
void lm_init(pulse *p) {
    run(p->db,"CREATE TABLE IF NOT EXISTS personal_gru(k TEXT PRIMARY KEY,params BLOB,checksum INTEGER)");
}
void lm_load(pulse *p) {
    reset();
    if (p->core) return;
    sqlite3_stmt *q=query(p->db,"SELECT params,checksum FROM personal_gru WHERE k=?",GRU_KEY,NULL,NULL);
    if (step(q)==SQLITE_ROW) {
        int valid=sqlite3_column_bytes(q,0)==(int)sizeof net;
        if (valid) memcpy(&net,sqlite3_column_blob(q,0),sizeof net);
        valid=valid&&checksum()==(uint32_t)sqlite3_column_int64(q,1)&&net.depth<=MAX_LAYERS;
        for (int i=0;i<=MAX_LAYERS;i++) if (net.widths[i]>WIDTH) valid=0;
        if (!valid) {reset();fputs("Invalid personal GRU. Use /forget-patterns to reset.\n",stderr);p->core=1;}
    }
    finish(q);
}
void lm_forget(pulse *p) {
    run(p->db,"DELETE FROM personal_gru");
    reset();
}
void lm_train(pulse *p,const char *text,const char *answer) {
    if (p->core) return;
    prefix x={0};
    lm_feed(&x,"User: ");
    if (answer) {
        lm_feed(&x,text);
        lm_feed(&x,"\nPulse: ");
        text=answer;
    }
    float total=0;
    unsigned n=0;
    for (;*text&&n<512;text++) {
        unsigned char c=(unsigned char)*text;
        if (c<32||c>126) continue;
        total+=learn(&x,id(c));n++;
    }
    if (!n) return;
    net.turns++;net.age++;
    net.last_bpc=total/n;
    if (net.age>=4&&net.seen>=96) {
        if (net.depth&&net.remove_gain>net.seen*.012f) {
            net.depth--;net.pruned++;propose();
        } else if (net.depth<MAX_LAYERS&&net.gain>net.seen*.006f) {
            net.depth++;net.added++;propose();
        } else if (net.age>=12) {
            if (net.depth<MAX_LAYERS) net.rejected++;
            propose();
        }
    }
    sqlite3_stmt *q=query(p->db,"INSERT OR REPLACE INTO personal_gru VALUES(?,?,?)",GRU_KEY,NULL,NULL);
    sqlite3_bind_blob(q,2,&net,sizeof net,SQLITE_TRANSIENT);
    sqlite3_bind_int64(q,3,checksum());
    finish(q);
}
int lm_command(pulse *p,const char *s) {
    if (!strncmp(s,"/score ",7)) {
        if (p->core) {puts("Pulse GRU disabled.");return 1;}
        for (const unsigned char *c=(const unsigned char *)s+7;*c;c++) if (*c>126) {
            puts("Scoring supports printable ASCII only.");return 1;
        }
        prefix x={0};
        lm_feed(&x,"User: ");
        printf("Bits per character %.6f (lower is better) · evaluation only\n",lm_loss(x,s+7));
        return 1;
    }
    if (strcmp(s,"/lm")) return 0;
    if (p->core) {puts("Pulse GRU disabled.");return 1;}
    prefix x={0};
    float prob[VOC];
    lm_feed(&x,"The sky is");lm_probs(&x,prob);
    printf("Pulse GRU · %d bytes shared · %zu bytes personal · offline\n",GRU_BYTES,sizeof net);
    printf("Training · %u turns · %u gradients · last %.4f bits/character · state %08x\n",
        net.turns,net.steps,net.last_bpc,checksum());
    printf("Architecture · %u active blocks · %u added · %u pruned · %u rejected · widths",
           net.depth,net.added,net.pruned,net.rejected);
    for (unsigned i=0;i<net.depth;i++) printf(" %u",net.widths[i]);
    printf("\nTrial · %u observations · gain %.5f bits/character · probe %.8f\n",
           net.seen,net.seen?net.gain/net.seen:0,prob[1]);
    return 1;
}
