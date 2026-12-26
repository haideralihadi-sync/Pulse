/* Offline learning on Pulse 4 hidden states. Compare a narrower and a wider
   head against the active one on later tokens, before taking each SGD step. */
#include "v4.h"
#include "v4_verified.h"
#include <math.h>
#include <stddef.h>

enum { D=V4_D, V=V4_V, RANK=8, LIMIT=4, TARGETS=96, QUESTION=240 };
typedef struct {
    float input[RANK][D],output[V][RANK];
} head;

typedef struct {
    uint32_t turns,steps,count,added,pruned,rejected,age,seen;
    float gain,remove_gain,last;
    head branches[LIMIT];
} personal;
static personal local;
/* Compare the active learner to the frozen decoder on later user tokens.
   Keep the trial separate so an existing personal_v4 blob remains readable. */
typedef struct {
    unsigned turns,tokens,bypassed,pauses,resumes;
    double gain,last;
} guard;
static guard control;
static float scores[TARGETS][V];

static unsigned extent(void) {
    unsigned n=local.count+(local.count<LIMIT);
    return (unsigned)offsetof(personal,branches)+n*(unsigned)sizeof(head);
}

static uint32_t checksum(void) {
    const uint8_t *p=(const uint8_t *)&local;
    uint32_t sum=2166136261u;
    unsigned n=extent();
    for (unsigned i=0;i<n;i++) sum=(sum^p[i])*16777619u;
    return sum;
}

static void initialize(unsigned index) {
    head *branch=&local.branches[index];
    memset(branch,0,sizeof *branch);
    uint32_t rng=314159u+index*71u+local.steps;
    for (int r=0;r<RANK;r++) for (int j=0;j<D;j++) {
        rng=rng*1664525u+1013904223u;
        branch->input[r][j]=(rng>>31)?.045f:-.045f;
    }
}

static void trial(void) {
    local.seen=local.age=0;
    local.remove_gain=local.gain=0;
    if (local.count<LIMIT) initialize(local.count);
}

static void reset(void) {
    memset(&local,0,sizeof local);
    memset(&control,0,sizeof control);
    local.count=1;
    initialize(0);
    trial();
}

void v4_init(pulse *p) {
    run(p->db,"CREATE TABLE IF NOT EXISTS guard_v4(model TEXT PRIMARY KEY,turns INTEGER,tokens INTEGER,"
              "bypassed INTEGER,pauses INTEGER,resumes INTEGER,gain REAL,last REAL)");
    run(p->db,"CREATE TABLE IF NOT EXISTS personal_v4(model TEXT PRIMARY KEY,params BLOB,checksum INTEGER)");
}

void v4_load(pulse *p) {
    if (p->core||p->compact) return;
    sqlite3_stmt *q=query(p->db,"SELECT params,checksum FROM personal_v4 WHERE model=?",PULSE_V4_KEY,NULL,NULL);
    if (step(q)==SQLITE_ROW) {
        int n=sqlite3_column_bytes(q,0);
        int valid=n>=(int)offsetof(personal,branches)&&n<=(int)sizeof local;
        if (valid) memcpy(&local,sqlite3_column_blob(q,0),(size_t)n);
        valid=valid&&local.count>=1&&local.count<=LIMIT&&extent()==(unsigned)n&&
              checksum()==(uint32_t)sqlite3_column_int64(q,1);
        if (!valid) {
            reset();p->compact=1;
            fputs("Damaged Pulse 4 profile. Using compact mode. Use /forget-patterns to reset.\n",stderr);
        }
    } else {
        reset();finish(q);return;
    }
    finish(q);
    if (p->compact) return;
    memset(&control,0,sizeof control);
    q=query(p->db,"SELECT turns,tokens,bypassed,pauses,resumes,gain,last FROM guard_v4 WHERE model=?",
            PULSE_V4_KEY,NULL,NULL);
    if (step(q)==SQLITE_ROW) {
        control.turns=(unsigned)sqlite3_column_int(q,0);
        control.tokens=(unsigned)sqlite3_column_int(q,1);
        control.bypassed=sqlite3_column_int(q,2)==1;
        control.pauses=(unsigned)sqlite3_column_int(q,3);
        control.resumes=(unsigned)sqlite3_column_int(q,4);
        control.gain=sqlite3_column_double(q,5);
        control.last=sqlite3_column_double(q,6);
    }
    finish(q);
}

void v4_forget(pulse *p) {
    run(p->db,"DELETE FROM personal_v4;DELETE FROM guard_v4");
    p->history_tokens=0;
    reset();
}

static float limit(float x,float bound) {
    return fminf(bound,fmaxf(x,-bound));
}

static void normalized(const float *state,float *h) {
    float sum=1.e-5f;
    for (int j=0;j<D;j++) sum+=state[j]*state[j];
    float scale=sqrtf(D/sum);
    for (int j=0;j<D;j++) h[j]=state[j]*scale;
}

static void project(const head *w,const float *h,float *features,float *residual) {
    for (int r=0;r<RANK;r++) {
        float dot=0;
        for (int j=0;j<D;j++) dot+=h[j]*w->input[r][j];
        features[r]=tanhf(dot);
    }
    for (int t=0;t<V;t++) {
        float delta=0;
        for (int r=0;r<RANK;r++) delta+=features[r]*w->output[t][r];
        residual[t]+=delta;
    }
}

void v4_personalize(const float *state,float *logits) {
    if (!local.steps||control.bypassed) return;
    float h[D],features[RANK],residual[V]={0};
    normalized(state,h);
    for (unsigned i=0;i<local.count;i++) project(&local.branches[i],h,features,residual);
    for (int t=0;t<V;t++) logits[t]+=limit(residual[t],4.f);
}

/* Return negative log likelihood and the negative gradient of cross entropy. */
static float evaluate(const float *z,const float *residual,int target,float *grad) {
    float top=-INFINITY,sum=0;
    for (int i=0;i<V;i++) {
        grad[i]=z[i]+limit(residual[i],4.f);
        if (grad[i]>top) top=grad[i];
    }
    float gap=top-grad[target];
    for (int i=0;i<V;i++) sum+=(grad[i]=expf(grad[i]-top));
    for (int i=0;i<V;i++) grad[i]=fabsf(residual[i])>=4.f?0.f:(i==target)-grad[i]/sum;
    return gap+logf(sum);
}

static void update(head *w,const float *h,const float *features,const float *grad,float rate) {
    float hidden[RANK]={0};
    for (int t=0;t<V;t++) {
        float g=grad[t];
        for (int r=0;r<RANK;r++) {
            float b=w->output[t][r];
            hidden[r]+=b*g;
            w->output[t][r]=limit(.99985f*b+rate*features[r]*g,.7f);
        }
    }
    for (int r=0;r<RANK;r++) {
        float g=limit(hidden[r],1.f)*(1-features[r]*features[r])*.0015f;
        for (int j=0;j<D;j++) w->input[r][j]=limit(w->input[r][j]+g*h[j],.16f);
    }
}

static float observe(const float *state,const float *z,int target,int correction) {
    float h[D],features[LIMIT][RANK],residual[V]={0},grad[V],other[V],less=0;
    float base=evaluate(z,residual,target,other);
    normalized(state,h);
    for (unsigned i=0;i<local.count;i++) {
        if (i&&i+1==local.count) less=evaluate(z,residual,target,other);
        project(&local.branches[i],h,features[i],residual);
    }
    float loss=evaluate(z,residual,target,grad);
    if (!correction) {
        control.gain+=base-loss;
        control.tokens++;
    }
    if (local.count>1) local.remove_gain+=loss-less;
    float rate=correction?.084f:.034f;
    if (local.count<LIMIT) {
        head *candidate=&local.branches[local.count];
        project(candidate,h,features[local.count],residual);
        local.gain+=loss-evaluate(z,residual,target,other);
        update(candidate,h,features[local.count],other,rate);
    }
    for (unsigned i=0;i<local.count;i++)
        update(&local.branches[i],h,features[i],grad,rate/sqrtf((float)local.count));
    local.steps++;local.seen++;
    return loss;
}

static float sequence(const char *prompt,const char *answer,int train,int *tokens) {
    token input[2*LINE+8]={V4_BOS,V4_USER};
    int n=(int)v4_encode(prompt,input+2),start=1;
    if (answer) {
        if (n>QUESTION) n=QUESTION;
        start=2+n;
        input[start]=V4_ASSIST;
        n=(int)v4_encode(answer,input+start+1);
        input[start+1+n++]=V4_END;
    }
    if (n>TARGETS) n=TARGETS;
    *tokens=n;
    if (!n) return 0;
    const float *hidden=v4_forward(input,0,start+n)+start*D;
    v4_output(hidden,scores[0],n);
    float total=0;
    for (int i=0;i<n;i++) {
        const float *h=hidden+i*D;
        int y=input[start+i+1];
        if (train) total+=observe(h,scores[i],y,answer!=NULL);
        else {
            float zeros[V]={0},grad[V];
            v4_personalize(h,scores[i]);
            total+=evaluate(scores[i],zeros,y,grad);
        }
    }
    return total/(n*logf(2.f));
}

void v4_score(const char *prompt) {
    int n;
    float loss=sequence(prompt,NULL,0,&n);
    printf("Bits per token %.6f · %d user tokens · evaluation only\n",loss,n);
}

void v4_train(pulse *p,const char *prompt,const char *answer) {
    if (p->core||p->compact) return;
    int n;
    local.last=sequence(prompt,answer,1,&n);
    if (!n) return;
    local.age++;local.turns++;
    /* A new branch gets no vote until it has predicted subsequent examples. */
    if (local.age>=4&&local.seen>=32) {
        if (local.count>1&&local.remove_gain>local.seen*.015f) {
            local.count--;local.pruned++;trial();
        } else if (local.count<LIMIT&&local.gain>local.seen*.012f) {
            local.count++;local.added++;trial();
        } else if (local.age>=16) {
            if (local.count<LIMIT) local.rejected++;
            trial();
        }
    }
    /* Switch only after a complete prospective trial. A bypassed head still
       learns in the background and can earn its way back on later evidence. */
    if (!answer) {
        control.turns++;
        if (control.turns>=4&&control.tokens>=64) {
            control.last=control.gain/control.tokens;
            if (!control.bypassed&&control.last<-.03) {
                control.bypassed=1;control.pauses++;
            } else if (control.bypassed&&control.last>.03) {
                control.bypassed=0;control.resumes++;
            }
            control.turns=control.tokens=0;
            control.gain=0;
        }
        sqlite3_stmt *g=query(p->db,"INSERT OR REPLACE INTO guard_v4 VALUES(?,?,?,?,?,?,?,?)",
                              PULSE_V4_KEY,NULL,NULL);
        sqlite3_bind_int64(g,2,control.turns);sqlite3_bind_int64(g,3,control.tokens);
        sqlite3_bind_int64(g,4,control.bypassed);sqlite3_bind_int64(g,5,control.pauses);
        sqlite3_bind_int64(g,6,control.resumes);sqlite3_bind_double(g,7,control.gain);
        sqlite3_bind_double(g,8,control.last);
        finish(g);
    }
    sqlite3_stmt *q=query(p->db,"INSERT OR REPLACE INTO personal_v4 VALUES(?,?,?)",PULSE_V4_KEY,NULL,NULL);
    if (sqlite3_bind_blob(q,2,&local,(int)extent(),SQLITE_TRANSIENT)!=SQLITE_OK) {
        fputs("Cannot store Pulse 4 adaptation.\n",stderr);exit(1);
    }
    sqlite3_bind_int64(q,3,checksum());
    finish(q);
}

void v4_summary(void) {
    const char *architecture=!memcmp(pulse_weights,"PVR4",4)?
        "43,665,408 shared parameters · value residuals":"43,659,776 shared parameters";
    printf("Pulse 4 · %s · 512 token context · 12,288 tokens · offline\n",architecture);
    printf("Learning · %u turns · %u token updates · last %.5f bits/token · state %08x\n",
           local.turns,local.steps,local.last,checksum());
    printf("Personal predictions · %s · %u pauses · %u resumes · last gain %.5f nats/token · %u trial tokens\n",
           control.bypassed?"paused":"active",control.pauses,control.resumes,control.last,control.tokens);
    printf("Personal output · %u active branches · rank %u · %u added · %u pruned · %u rejected · %u bytes\n",
           local.count,local.count*RANK,local.added,local.pruned,local.rejected,extent());
    printf("Trial · %u tokens · wider gain %.5f · narrower gain %.5f nats/token\n",local.seen,
           local.seen?local.gain/local.seen:0,local.seen?local.remove_gain/local.seen:0);
}
