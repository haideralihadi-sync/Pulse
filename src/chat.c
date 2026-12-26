#include "pulse_chat.h"

static void zero(void *p, unsigned n) {
    uint8_t *d = p;
    while (n--) *d++ = 0;
}
static void copy(void *p, const void *q, unsigned n) {
    uint8_t *d = p;
    const uint8_t *b = q;
    while (n--) *d++ = *b++;
}
static int len(const char *s) {
    int n = 0;
    while (s[n]) ++n;
    return n;
}
static char lower(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c+32) : c;
}
static int starts(const char *s, const char *p) {
    while (*p) if (lower(*s++) != lower(*p++)) return 0;
    return 1;
}
static int eq(const char *a, const char *b) {
    return starts(a,b) && !a[len(b)];
}
static int ends(const char *a, const char *b) {
    int d = len(a) - len(b);
    return d >= 0 && eq(a+d,b);
}
static int locate(const char *s, const char *p) {
    for (int i=0; s[i]; ++i) if (starts(s+i,p)) return i;
    return -1;
}
static int has(const char *s,const char *p) { return locate(s,p)>=0; }
static int wordchar(char c) {
    c = lower(c);
    return (c>='a' && c<='z') || (uint8_t)c>=128 || (c>='0' && c<='9');
}
static int contains_word(const char *s, const char *p) {
    for (int i=0; s[i]; ++i)
        if ((!i || !wordchar(s[i-1])) && starts(s+i,p) && !wordchar(s[i+len(p)])) return 1;
    return 0;
}
static int fits(const char *s, int cap) {
    if (!s || !*s) return 0;
    for (int i=0; i<cap; ++i) {
        if (!s[i]) return 1;
        if ((uint8_t)s[i]<32 || s[i]==127) return 0;
    }
    return 0;
}
static void set(char *d, const char *s, int cap) {
    int i=0;
    while (i<cap-1 && s[i]) { d[i]=s[i]; ++i; }
    while (i<cap) d[i++]=0;
}
static char *trim(char *s) {
    while (*s==' ' || *s==',') ++s;
    int n=len(s);
    while (n && (s[n-1]==' ' || s[n-1]==',' || s[n-1]=='.' ||
                 s[n-1]=='!' || s[n-1]=='?')) s[--n]=0;
    return s;
}
static void say(mc_reply *r, const char *s) {
    int n=len(r->text), k=len(s);
    if (n+k>=MC_OUTPUT) return;
    copy(r->text+n,s,(unsigned)k+1);
}
static void sentence(mc_reply *r,const char *s) {
    say(r,s);
    if (!ends(s,".") && !ends(s,"!") && !ends(s,"?")) say(r,".");
}
static void say_key(mc_reply *r, const char *key) {
    if (starts(key,"my ")) { say(r,"Your "); say(r,key+3); }
    else say(r,key);
}
int mc_sensitive(const char *s) {
    return has(s,"password") || has(s,"passphrase") || has(s,"api key") ||
           has(s,"access token") || has(s,"credit card") || has(s,"secret key") ||
           contains_word(s,"pin") || has(s,"private key") || has(s,"seed phrase");
}

void mc_new(mc_session *s) { zero(s,sizeof *s); }
void mc_wipe(mc_memory *m,mc_session *s) { zero(m,sizeof *m); mc_new(s); }
int mc_remove(mc_memory *m, mc_session *s, int i) {
    if (i<0 || i>=MC_SLOTS || !m->items[i].kind) return 0;
    zero(&m->items[i],sizeof(mc_item));
    zero(m->edges,sizeof m->edges);
    mc_new(s);
    return 1;
}
/* Open questions use the value field for the missing relation, not an
   answer. This survives a restart without adding to the memory budget. */
static uint8_t gap_kind(const mc_item *it) {
    if (eq(it->value,"where")) return MC_PLACE;
    if (eq(it->value,"can")) return MC_CAN;
    return starts(it->key,"my ")?MC_FACT:MC_ANSWER;
}
int mc_update(mc_memory *m, mc_session *s, int i, const char *v) {
    if (i<0 || i>=MC_SLOTS || !m->items[i].kind || !fits(v,MC_VALUE) || mc_sensitive(v)) return 0;
    if (m->items[i].kind==MC_GAP) m->items[i].kind=gap_kind(&m->items[i]);
    set(m->items[i].value,v,MC_VALUE);
    zero(m->edges,sizeof m->edges);
    mc_new(s);
    s->last = (uint8_t)(i+1);
    return 1;
}

/* Online first-order word predictor. We retain a token and a short hash of
   its predecessor. There is no archive of user messages. */
static unsigned hash_word(const char *s,int n) {
    unsigned h=17;
    for (int i=0;i<n;++i) h=(h*31u+(uint8_t)lower(s[i]))&65535u;
    return h;
}
static unsigned prev(const mc_edge *e) { return e->prev[0]+256u*e->prev[1]; }
static int priority(const mc_edge *e) {
    return e->weight ? e->weight*8-e->age : -1024;
}
static void train_word(mc_memory *m,unsigned h,const char *word,int n) {
    int slot=0;
    for (int i=0;i<MC_WORDS;++i) {
        mc_edge *e=&m->edges[i];
        if (e->weight && h==prev(e) && len(e->word)==n && starts(word,e->word)) {
            if (e->weight<16) ++e->weight;
            e->age=0;
            return;
        }
        if (priority(e)<priority(&m->edges[slot])) slot=i;
    }
    mc_edge *e=&m->edges[slot];
    zero(e,sizeof *e);
    copy(e->word,word,(unsigned)n);
    e->weight=1;
    e->prev[0]=(uint8_t)h;
    e->prev[1]=(uint8_t)(h>>8);
}
static void observe(mc_memory *m,const char *input) {
    for (int i=0;i<3;++i) if (++m->turns[i]) break;
    for (int i=0;i<MC_WORDS;++i) {
        mc_edge *e=&m->edges[i];
        if (e->age<255 && e->weight) ++e->age;
    }
    unsigned h=0;
    while (*input) {
        if (!wordchar(*input)) { ++input; continue; }
        int n=1;
        while (wordchar(input[n]) || input[n]=='\'') ++n;
        if (n<MC_TOKEN && (input[0]<'0' || input[0]>'9')) train_word(m,h,input,n);
        h=hash_word(input,n);
        input+=n;
    }
}
const char *mc_suggest(const mc_memory *m, const char *input) {
    if (!fits(input,MC_INPUT) || mc_sensitive(input)) return 0;
    int end=len(input), start=end;
    while (start && (wordchar(input[start-1]) || input[start-1]=='\'')) --start;
    int k=start;
    while (k && !wordchar(input[k-1])) --k;
    int j=k;
    while (j && (wordchar(input[j-1]) || input[j-1]=='\'')) --j;
    unsigned h=k>j?hash_word(input+j,k-j):0;
    const mc_edge *best=0;
    for (int i=0;i<MC_WORDS;++i) {
        const mc_edge *e=&m->edges[i];
        if (!e->weight || prev(e)!=h || !starts(e->word,input+start) || len(e->word)<=end-start) continue;
        if (!best || priority(e)>priority(best)) best=e;
    }
    return best?best->word+(end-start):0;
}

/* Facts are indexed by normalized subject and relation. Whole word aliases
   are resolved at question time, never by rewriting the user's answer. */
static const char *article(const char *key) {
    if (starts(key,"the ")) return key+4;
    if (starts(key,"an ")) return key+3;
    if (starts(key,"a ")) return key+2;
    return key;
}
/* Compare a small set of spelling variants without changing saved values. */
static const char *dialect(const char *s) {
    if (starts(s,"favourite") && !wordchar(s[9])) return "favorite";
    if (starts(s,"colour") && !wordchar(s[6])) return "color";
    if (starts(s,"fave") && !wordchar(s[4])) return "favorite";
    if (starts(s,"fav") && !wordchar(s[3])) return "favorite";
    return 0;
}
static int same_key(const char *a,const char *b) {
    a=article(a); b=article(b);
    while (*a && *b) {
        const char *x=dialect(a), *y=dialect(b);
        if (!x && !y) {
            while (*a && *a!=' ' && *b && *b!=' ') if (lower(*a++)!=lower(*b++)) return 0;
        } else {
            int i=0,j=0;
            while (a[i] && a[i]!=' ') ++i;
            while (b[j] && b[j]!=' ') ++j;
            if (x && y ? !eq(x,y) : x ? !(j==len(x) && starts(b,x)) : !(i==len(y) && starts(a,y))) return 0;
            a+=i; b+=j;
        }
        if (*a!=' ' || *b!=' ') break;
        ++a; ++b;
    }
    return !*a && !*b;
}
static int find(const mc_memory *m,const char *key,int kind) {
    for (int i=0;i<MC_SLOTS;++i) {
        const mc_item *it=&m->items[i];
        if (it->kind && (!kind || it->kind==kind) && same_key(it->key,key)) return i;
    }
    return -1;
}
static void touch(mc_session *s,mc_reply *r,int i) {
    s->last=r->source=(uint8_t)(i+1);
    s->pending=0;
}
static int save_item(mc_memory *m,mc_session *s,mc_reply *r,const char *key,
                     const char *value,uint8_t kind) {
    if (!fits(key,MC_KEY) || !fits(value,MC_VALUE)) return 0;
    int i=find(m,key,kind), gap=find(m,key,MC_GAP);
    if (i<0 && kind==MC_ANSWER) i=find(m,key,MC_FACT);
    if (i<0 && kind==MC_CLASS) i=find(m,key,MC_FACT);
    if (i<0 && kind==MC_FACT) i=find(m,key,MC_CLASS);
    if (i<0 && (kind==MC_FACT || kind==MC_CLASS)) i=find(m,key,MC_ANSWER);
    if (i<0 && gap>=0) i=gap;
    if (i>=0 && gap>=0 && i!=gap) zero(&m->items[gap],sizeof(mc_item));
    if (i<0) for (int j=0;j<MC_SLOTS;++j) if (!m->items[j].kind) { i=j; break; }
    if (i<0) for (int j=0;j<MC_SLOTS;++j) if (m->items[j].kind==MC_GAP) { i=j; break; }
    if (i<0) return 0;
    mc_item *it=&m->items[i];
    if (it->kind && !eq(it->value,value)) zero(m->edges,sizeof m->edges);
    set(it->key,key,MC_KEY);
    set(it->value,value,MC_VALUE);
    it->kind=kind;
    it->uses=1;
    ++r->changes;
    touch(s,r,i);
    zero(s->trail,sizeof s->trail);
    s->trail[0]=(uint8_t)(i+1);
    s->focus=(uint8_t)(i+1);
    r->type=MC_LEARN;
    return 1;
}
static void limit(mc_reply *r) {
    r->type=MC_LIMIT;
    if (r->changes) say(r,"I kept the earlier facts in this message. ");
    say(r,"I couldn't save that. Try a shorter fact or free a memory slot.");
}

/* Checked decimal arithmetic. Hundredths, range +/-100000. Depth is bounded. */
#define MAX_NUM 10000000L
typedef struct { const char *p; int bad; } calc;
static void skip(calc *c) { while (*c->p==' ') ++c->p; }
static int take(calc *c,const char *op) {
    skip(c);
    if (!starts(c->p,op)) return 0;
    c->p+=len(op);
    return 1;
}
static int32_t expression(calc *c,int depth);
static int32_t atom(calc *c,int depth) {
    int neg=take(c,"-");
    int32_t v=0;
    if (take(c,"(")) {
        if (depth>4) { c->bad=1; return 0; }
        v=expression(c,depth+1);
        if (!take(c,")")) c->bad=1;
    } else {
        skip(c);
        int digits=0;
        while (*c->p>='0' && *c->p<='9') {
            if (++digits>6) { c->bad=1; return 0; }
            v=v*10+(*c->p++-'0');
        }
        v*=100;
        if (*c->p=='.') {
            ++c->p;
            for (int k=10;k;k/=10) {
                if (*c->p<'0' || *c->p>'9') break;
                v+=k*(*c->p++-'0'); ++digits;
            }
        }
        if (!digits || v>MAX_NUM) { c->bad=1; return 0; }
    }
    return neg?-v:v;
}
static int32_t product(calc *c,int depth) {
    int32_t a=atom(c,depth);
    while (!c->bad) {
        int mul=take(c,"*")||take(c,"x")||take(c,"times ")||take(c,"multiplied by ");
        int percent=!mul && (take(c,"% of ")||take(c,"percent of "));
        if (!mul && !percent && !take(c,"/") && !take(c,"divided by ")) break;
        int32_t b=atom(c,depth);
        if (c->bad) return 0;
        int neg=(a<0)!=(b<0);
        if (a<0) a=-a;
        if (b<0) b=-b;
        if (mul || percent) {
            /* Split the product at the decimal point to avoid wide division. */
            if (percent) {
                if (a>10000) { c->bad=1; return 0; }
                a=(b/10000)*a+((b%10000)*a+5000)/10000;
            } else {
                if (b && a/100>MAX_NUM/b) { c->bad=1; return 0; }
                a=(a/100)*b+((a%100)*b+50)/100;
            }
        } else {
            if (!b) { c->bad=1; return 0; }
            a=(a*100+b/2)/b;
        }
        if (a>MAX_NUM) { c->bad=1; return 0; }
        if (neg) a=-a;
    }
    return a;
}
static int32_t expression(calc *c,int depth) {
    int32_t v=product(c,depth);
    while (!c->bad) {
        if (take(c,"+") || take(c,"plus ")) v+=product(c,depth);
        else if (take(c,"-") || take(c,"minus ")) v-=product(c,depth);
        else break;
        if (v>MAX_NUM || v< -MAX_NUM) { c->bad=1; return 0; }
    }
    return v;
}
static void number(mc_reply *r,int32_t v) {
    char buf[16];
    int i=15;
    buf[i]=0;
    if (v<0) { say(r,"-"); v=-v; }
    if (v%100) {
        if (v%10) buf[--i]=(char)('0'+v%10);
        buf[--i]=(char)('0'+(v/10)%10);
        buf[--i]='.';
    }
    v/=100;
    do { buf[--i]=(char)('0'+v%10); v/=10; } while (v);
    say(r,buf+i);
}
static int calculate(mc_session *s,mc_reply *r,const char *input) {
    calc c={input,0};
    int32_t v=0;
    int follow=0;
    if (s->math && (eq(input,"double that")||eq(input,"double it")||eq(input,"halve it"))) {
        v=starts(input,"halve")?s->number/2:s->number*2;
        follow=1;
    } else if (s->math && (starts(input,"add ")||starts(input,"subtract ")||
               starts(input,"multiply that by ")||starts(input,"divide that by "))) {
        if (take(&c,"add ")) v=s->number+expression(&c,0);
        else if (take(&c,"subtract ")) v=s->number-expression(&c,0);
        else {
            /* Reuse the checked evaluator for arithmetic on the previous result. */
            int div=take(&c,"divide that by ");
            if (!div) take(&c,"multiply that by ");
            number(r,s->number);
            say(r,div?"/":"*");
            say(r,c.p);
            c.p=r->text;
            v=expression(&c,0);
            r->text[0]=0;
        }
        if (!take(&c,"to that")) take(&c,"from that");
        follow=2;
    } else {
        int explicit_calc=take(&c,"calculate ")||take(&c,"solve ")||take(&c,"compute ");
        if (!explicit_calc && !take(&c,"what is ") && !take(&c,"what's ")) take(&c,"how much is ");
        skip(&c);
        if (!explicit_calc && !((*c.p>='0' && *c.p<='9')||*c.p=='('||*c.p=='-')) return 0;
        if (!explicit_calc && !has(c.p,"+") && !has(c.p,"-") && !has(c.p,"/") &&
            !has(c.p,"*") && !has(c.p,"x") && !has(c.p," of ") && !has(c.p,"plus ") &&
            !has(c.p,"minus ") && !has(c.p,"times ") && !has(c.p,"divided by ") &&
            !has(c.p,"multiplied by ")) return 0;
        v=expression(&c,0);
    }
    skip(&c);
    if (c.bad || (follow!=1 && *c.p) || v>MAX_NUM || v< -MAX_NUM) {
        say(r,"I couldn't calculate that. Use +, -, *, / and parentheses, with up to two decimal places.");
        s->math=0;
        return 1;
    }
    s->math=1; s->number=v; s->pending=s->last=0;
    r->type=MC_CALC;
    number(r,v);
    return 1;
}

/* A bounded proof path doubles as an explanation and a cycle guard. */
static void first(mc_session *s,mc_reply *r,int i) {
    zero(s->trail,sizeof s->trail);
    s->trail[0]=(uint8_t)(i+1);
    s->focus=s->trail[0];
    touch(s,r,i);
}
static void fact_text(mc_reply *r,const mc_item *it) {
    if (it->kind==MC_ANSWER || it->kind==MC_NOTE) { sentence(r,it->value); return; }
    if (eq(it->key,"my city")) say(r,"You live in ");
    else if (eq(it->key,"my origin")) say(r,"You're from ");
    else if (eq(it->key,"my interests")) say(r,"You like ");
    else if (eq(it->key,"my work")) say(r,"You work at ");
    else if (eq(it->key,"my goal")) say(r,"Your goal is to ");
    else {
        say_key(r,it->key);
        if (it->kind==MC_CAN) say(r," can ");
        else if (eq(it->key,"my keys") || ends(it->key," shoes") || ends(it->key," glasses")) say(r," are ");
        else say(r," is ");
    }
    sentence(r,it->value);
}
static void explain(const mc_memory *m,const mc_session *s,mc_reply *r) {
    if (s->math) { say(r,"I evaluated your expression with parentheses first, then multiplication and division before addition and subtraction."); return; }
    if (!s->last || !s->trail[0]) { say(r,"Ask about something I've learned and I can show the facts I used."); return; }
    say(r,"I used what you told me. ");
    for (int k=0;k<5 && s->trail[k];++k) {
        const mc_item *it=&m->items[s->trail[k]-1];
        if (k) say(r," ");
        if (len(r->text)+len(it->key)+len(it->value)>MC_OUTPUT-32) { say(r,"…"); break; }
        if (it->kind==MC_ANSWER) { say(r,"For “"); say(r,it->key); say(r,"” you taught me “"); say(r,it->value); say(r,"”."); }
        else fact_text(r,it);
    }
    r->type=MC_REASON;
}
static const char *place_name(const char *s) {
    if (starts(s,"in ") || starts(s,"at ") || starts(s,"on ")) return s+3;
    if (starts(s,"inside ")) return s+7;
    return s;
}
static int seen(const mc_session *s,int i) {
    for (int k=0;k<5;++k) if (s->trail[k]==i+1) return 1;
    return 0;
}
static void recall(mc_memory *m,mc_session *s,mc_reply *r,int i) {
    mc_item *it=&m->items[i];
    first(s,r,i);
    r->type=MC_RECALL;
    if (it->uses<255) ++it->uses;
    fact_text(r,it);
    if (it->kind!=MC_PLACE && !eq(it->key,"my city")) return;
    for (int k=1;k<5;++k) {
        const char *next=place_name(it->value);
        i=find(m,next,MC_PLACE);
        if (i<0 || seen(s,i) || len(r->text)+len(next)+len(m->items[i].value)>MC_OUTPUT-32) break;
        s->trail[k]=(uint8_t)(i+1);
        it=&m->items[i];
        s->focus=s->trail[k];
        r->type=MC_REASON;
        say(r," "); fact_text(r,it);
    }
}
static int ability(const mc_memory *m,mc_session *s,mc_reply *r,const char *who) {
    const char *subject=who;
    uint8_t path[5]={0};
    for (int k=0;k<5;++k) {
        int i=find(m,subject,MC_CAN);
        if (i>=0) {
            path[k]=(uint8_t)(i+1);
            first(s,r,path[0]-1);
            copy(s->trail,path,sizeof path);
            r->type=k?MC_REASON:MC_RECALL;
            if (k) say(r,"Based on what you taught me, ");
            say_key(r,who); say(r," can "); sentence(r,m->items[i].value);
            return 1;
        }
        i=find(m,subject,MC_CLASS);
        if (i<0) break;
        for (int j=0;j<k;++j) if (path[j]==i+1) return 0;
        path[k]=(uint8_t)(i+1);
        subject=m->items[i].value;
    }
    return 0;
}

/* The learner queues at most three open questions, never evicting a fact.
   Repeated unknowns get priority when the user asks for a learning prompt. */
static int gap_choice(const mc_memory *m) {
    int best=-1;
    for (int i=0;i<MC_SLOTS;++i)
        if (m->items[i].kind==MC_GAP && (best<0 || m->items[i].uses>m->items[best].uses)) best=i;
    return best;
}
static void unknown(mc_memory *m,mc_session *s,mc_reply *r,const char *key,const char *intent) {
    s->last=s->pending=0;
    r->type=MC_UNKNOWN;
    if (fits(key,MC_KEY)) {
        int slot=find(m,key,MC_GAP), free_slot=-1, low=-1, count=0;
        for (int i=0;i<MC_SLOTS;++i) {
            mc_item *it=&m->items[i];
            if (!it->kind) free_slot=i;
            if (it->kind==MC_GAP) {
                ++count;
                if (low<0 || it->uses<m->items[low].uses) low=i;
            }
        }
        if (slot>=0) {
            if (m->items[slot].uses<255) ++m->items[slot].uses;
        } else if (free_slot>=0 || low>=0) {
            slot=(count>=3 || free_slot<0)?low:free_slot;
            mc_item *it=&m->items[slot];
            zero(it,sizeof *it);
            set(it->key,key,MC_KEY);
            it->kind=MC_GAP; it->uses=1;
        }
        if (slot>=0) set(m->items[slot].value,intent,MC_VALUE);
        s->pending=1;
        set(s->question,key,MC_KEY);
        say(r,"I don't know yet. What should I remember for “");
        say(r,key); say(r,"”? Reply with “Answer: …” to teach me.");
    } else say(r,"I don't know that yet. Ask a shorter question so I can learn an answer.");
}
static int is_question(const char *t) {
    static const char *const verbs[]={"who ","what ","when ","where ","which ","why ","how ",
        "whose ","is ","are ","was ","were ","am ","can ","could ","did ","does ","do ",
        "will ","should ","would ","tell me ","explain ","define ","what's ","where's ","who's ",0};
    for (int i=0;verbs[i];++i) if (starts(t,verbs[i])) return 1;
    return 0;
}
static const char *alias(const char *q) {
    if (eq(q,"what color do i like") || eq(q,"what colour do i like")) return "my favorite color";
    if (eq(q,"who am i") || eq(q,"what do you call me") || eq(q,"what am i called") ||
        eq(q,"what is my name") || eq(q,"my name")) return "my name";
    if (eq(q,"my home town") || eq(q,"my hometown") || eq(q,"where do i live") || eq(q,"where am i living") || eq(q,"what city do i live in")) return "my city";
    if (eq(q,"where am i from") || eq(q,"where do i come from")) return "my origin";
    if (eq(q,"what do i like") || eq(q,"what do i love") || eq(q,"what are my interests")) return "my interests";
    if (eq(q,"where do i work")) return "my work";
    if (eq(q,"how old am i")) return "my age";
    if (eq(q,"what do i do") || eq(q,"what is my job")) return "my occupation";
    if (eq(q,"what am i working on") || eq(q,"what am i building")) return "my project";
    if (eq(q,"what do i want to do")) return "my goal";
    return q;
}
static const char *question_key(char *t) {
    static const char *const pre[]={"what did i tell you about ","what do you remember about ","can you tell me ","could you tell me ","do you know ",
        "do you remember ","tell me about ","tell me ","remind me about ","remind me of ",
        "what do you know about ","what is ","what are ","what's ","what was ","where is ",
        "where are ","where's ","where did i put ","where did i leave ","where does ",
        "who is ","who's ","define ","explain ","what does ","what can ","how about ","what about ",0};
    const char *key=alias(t);
    for (int i=0;pre[i];++i) {
        if (starts(key,pre[i])) key=alias(key+len(pre[i]));
    }
    if (starts(t,"what does ") && ends(key," mean")) t[len(t)-5]=0;
    if (starts(t,"where does ") && ends(key," live")) t[len(t)-5]=0;
    if (starts(t,"what can ") && ends(key," do")) t[len(t)-3]=0;
    return alias(key);
}
static int minor_variant(const char *a,const char *b) {
    int n=len(a),m=len(b);
    if (n<5 || m<5 || n-m>1 || m-n>1) return 0;
    int i=0;
    while (i<n && i<m && lower(a[i])==lower(b[i])) ++i;
    if (i==n && i==m) return 1;
    if ((i<n && !wordchar(a[i])) || (i<m && !wordchar(b[i]))) return 0;
    if ((i<n && a[i]>='0' && a[i]<='9') || (i<m && b[i]>='0' && b[i]<='9')) return 0;
    if (n>m) return eq(a+i+1,b+i);
    if (n<m) return eq(a+i,b+i+1);
    return eq(a+i+1,b+i+1) || (i+1<n && lower(a[i])==lower(b[i+1]) &&
           lower(b[i])==lower(a[i+1]) && eq(a+i+2,b+i+2));
}
static int retrieve(const mc_memory *m,const char *key,int place) {
    int best=-1, high=0, tie=0;
    for (int i=0;i<MC_SLOTS;++i) {
        const mc_item *it=&m->items[i];
        if (!it->kind || it->kind==MC_GAP) continue;
        int score=0;
        if (same_key(it->key,key)) score=100;
        else if (minor_variant(article(it->key),article(key))) score=80;
        else if (starts(it->key,"my ") && eq(it->key+3,article(key))) score=70;
        else if (it->kind==MC_NOTE && len(key)>2 && contains_word(it->value,key)) score=60;
        if (!score) continue;
        if (place && it->kind==MC_PLACE) score+=8;
        if (!place && (it->kind==MC_FACT || it->kind==MC_CLASS)) score+=6;
        if (it->kind==MC_ANSWER) score+=4;
        if (score>high) { best=i; high=score; tie=0; }
        else if (score==high) tie=1;
    }
    return tie?-2:best;
}
static void summary(const mc_memory *m,mc_reply *r,int personal) {
    int n=0;
    for (int i=0;i<MC_SLOTS;++i) {
        const mc_item *it=&m->items[i];
        if (!it->kind || it->kind==MC_GAP || (personal && !starts(it->key,"my "))) continue;
        if (len(r->text)+len(it->key)+len(it->value)>MC_OUTPUT-40) { say(r,"\nMore in Memory."); break; }
        if (n++) say(r,"\n");
        if (it->kind==MC_ANSWER) { say(r,it->key); say(r," — "); }
        fact_text(r,it);
    }
    r->type=MC_RECALL;
    if (!n) say(r,personal?"I haven't learned anything about you yet. What should I call you?":
        "I haven't saved a fact yet. Try “My favorite color is blue.”");
}
/* Induce a numeric relationship from a named series. Use two distinct
   examples to propose a slope and require an independent third point.
   Verify every matching example on every use, including later corrections.
   Input bounds keep the cross-products in signed 32-bit range. */
static int integer(const char *t,int32_t *out) {
    int sign=1;
    if (*t=='-') { sign=-1; ++t; }
    if (!*t || len(t)>4 || (*t=='0' && (t[1] || sign<0))) return 0;
    int32_t v=0;
    for (;*t;++t) {
        if (*t<'0' || *t>'9') return 0;
        v=v*10+(*t-'0');
    }
    *out=v*sign;
    return 1;
}
static int series_point(const char *key,int *prefix,int32_t *x) {
    int n=len(key);
    while (n>0 && key[n-1]!=' ') --n;
    if (n<2 || !integer(key+n,x)) return 0;
    *prefix=n;
    return 1;
}
static int induce(const mc_memory *m,mc_session *s,mc_reply *r,const char *key) {
    int width,count=0,conflict=0;
    int32_t query,x0=0,y0=0,dx=0,dy=0;
    if (!fits(key,MC_KEY) || !series_point(key,&width,&query)) return 0;
    char prefix[MC_KEY];
    copy(prefix,key,(unsigned)width);
    prefix[width]=0;
    uint8_t evidence[5]={0};
    for (int i=0;i<MC_SLOTS;++i) {
        const mc_item *it=&m->items[i];
        if (it->kind!=MC_FACT && it->kind!=MC_ANSWER) continue;
        int32_t x,y;
        if (!starts(it->key,prefix) || !integer(it->key+width,&x)) continue;
        if (!integer(it->value,&y)) { conflict=1; continue; }
        if (count==0) { x0=x; y0=y; }
        else if (count==1 && x!=x0) { dx=x-x0; dy=y-y0; }
        else if ((y-y0)*dx!=(x-x0)*dy) conflict=1;
        if (count && x==x0) { if (y!=y0) conflict=1; continue; }
        if (count<5) evidence[count]=(uint8_t)(i+1);
        ++count;
    }
    if (count<2 || !dx) return 0;
    s->last=0;
    s->pending=3;
    set(s->question,key,MC_KEY);
    if (conflict || count<3) {
        r->type=MC_UNKNOWN;
        say(r,conflict?"The examples disagree with a single linear rule. I won't extrapolate from them.":
            "I need a third example to check this pattern before predicting.");
        return 1;
    }
    int32_t numerator=dy*(query-x0);
    if (numerator%dx || numerator/dx>100000 || numerator/dx< -100000) return 0;
    int32_t prediction=y0+numerator/dx;
    if (prediction>100000 || prediction< -100000) return 0;
    copy(s->trail,evidence,sizeof evidence);
    s->last=evidence[0];
    r->type=MC_INFER;
    say(r,"I'd predict "); number(r,prediction*100); say(r," for "); say(r,key);
    say(r,". All "); number(r,count*100L); say(r," examples fit the same linear pattern.");
    if (dy%dx==0 && dy/dx>=-9999 && dy/dx<=9999) {
        int32_t offset=y0-(dy/dx)*x0;
        if (offset>=-100000 && offset<=100000) {
            say(r,"\n"); number(r,dy/dx*100); say(r," × "); number(r,query*100);
            if (offset) { say(r,offset>0?" + ":" - "); number(r,(offset>0?offset:-offset)*100); }
            say(r," = "); number(r,prediction*100);
        }
    }
    return 1;
}

/* Test each space-delimited input slot as a variable. Every matching
   example must copy that slot into the same position in its answer.
   Recompute on demand so edits and deletions revoke unsupported rules. */
static int transfer(const mc_memory *m,mc_session *s,mc_reply *r,const char *key) {
    if (!fits(key,MC_KEY) || !has(key," ")) return 0;
    char prefix[MC_KEY],token[MC_KEY],candidate[MC_VALUE+MC_KEY],proposal[MC_VALUE+MC_KEY];
    uint8_t evidence[5]={0};
    int found=0;
    for (int a=0;key[a];) {
        int b=a;
        while (key[b] && key[b]!=' ') ++b;
        int tail=len(key+b),count=0;
        set(prefix,key,a+1);
        uint8_t support[5]={0};
        for (int i=0;i<MC_SLOTS;++i) {
            const mc_item *it=&m->items[i];
            if (it->kind!=MC_ANSWER || !starts(it->key,prefix) || !ends(it->key,key+b)) continue;
            int n=len(it->key)-a-tail;
            if (n<=0) continue;
            set(token,it->key+a,n+1);
            if (has(token," ")) continue;
            int j=0;
            const char *v=it->value;
            while (v[j] && ((j && wordchar(v[j-1])) || !starts(v+j,token) || wordchar(v[j+n]))) ++j;
            if (!v[j] || contains_word(v+j+n,token)) { count=0; break; }
            copy(candidate,v,(unsigned)j);
            copy(candidate+j,key+a,(unsigned)(b-a));
            set(candidate+j+b-a,v+j+n,MC_VALUE-j-n);
            if (count && !eq(candidate,proposal)) { count=0; break; }
            if (!count) set(proposal,candidate,sizeof proposal);
            if (count<5) support[count]=(uint8_t)(i+1);
            ++count;
        }
        if (count>=2) {
            if (found && !eq(r->text,proposal)) { r->text[0]=0; return 0; }
            if (!found) say(r,proposal);
            found=1;
            copy(evidence,support,sizeof evidence);
        }
        a=key[b]?b+1:b;
    }
    if (!found) return 0;
    if (!ends(r->text,".") && !ends(r->text,"?") && !ends(r->text,"!")) say(r,".");
    copy(s->trail,evidence,sizeof evidence);
    s->last=evidence[0];
    set(s->question,key,MC_KEY);
    s->pending=3;
    r->type=MC_INFER;
    return 1;
}

static int question(mc_memory *m,mc_session *s,mc_reply *r,char *t,int asked) {
    if (eq(t,"what do you know about me") || eq(t,"what do you remember about me") ||
        eq(t,"tell me about me") || eq(t,"summarize what you know about me")) {
        summary(m,r,1); return 1;
    }
    if (eq(t,"what do you remember") || eq(t,"memory") || eq(t,"list my memories") ||
        eq(t,"what have you learned") || eq(t,"summarize our conversation")) {
        summary(m,r,0); return 1;
    }
    if (eq(t,"what should i teach you") || eq(t,"ask me something") || eq(t,"what do you want to learn")) {
        int i=gap_choice(m);
        if (i>=0) {
            set(s->question,m->items[i].key,MC_KEY); s->pending=1;
            say(r,"I still have a question about “"); say(r,s->question); say(r,"”. What should I learn? Use “Answer: …”.");
        } else say(r,"What are you working on? Tell me “My project is …” and I'll remember it.");
        return 1;
    }
    if (!asked && !is_question(t)) return 0;
    if (starts(t,"is ") || starts(t,"are ")) {
        const char *q=t+(starts(t,"is ")?3:4);
        for (int i=0;i<MC_SLOTS;++i) {
            const mc_item *it=&m->items[i];
            if (!it->kind || it->kind==MC_GAP || it->kind==MC_NOTE) continue;
            if (!starts(q,it->key) || q[len(it->key)]!=' ') continue;
            const char *v=q+len(it->key)+1;
            say(r,eq(v,it->value)?"Yes. ":"What I remember is different. ");
            recall(m,s,r,i);
            return 1;
        }
    }
    int place=starts(t,"where"), can=starts(t,"what can ");
    const char *key=question_key(t);
    if ((eq(key,"it") || eq(key,"that") || eq(key,"he") || eq(key,"she") ||
         eq(key,"they") || eq(key,"more") || eq(key,"there")) && s->focus) {
        const mc_item *it=&m->items[s->focus-1];
        key=(place && it->kind==MC_PLACE)?place_name(it->value):it->key;
    }
    if (can && ability(m,s,r,key)) return 1;
    int i=retrieve(m,key,place);
    if (!place && !can && (i<0 || !same_key(m->items[i].key,key)) && transfer(m,s,r,key)) return 1;
    if (i<0 && !place && !can && induce(m,s,r,key)) return 1;
    if (i>=0 && (can || place) && m->items[i].kind==MC_FACT && !eq(key,"my city")) {
        const char *value=m->items[i].value;
        if (can && ability(m,s,r,value)) return 1;
        int loc=find(m,value,MC_PLACE);
        if (loc>=0 && place) { recall(m,s,r,loc); return 1; }
    }
    if (i>=0 && (!can || m->items[i].kind==MC_ANSWER) &&
        (!place || m->items[i].kind==MC_PLACE || m->items[i].kind==MC_ANSWER ||
        eq(key,"my city") || eq(key,"my origin") || eq(key,"my work"))) recall(m,s,r,i);
    else if (i==-2) say(r,"More than one memory fits. Can you be more specific?");
    else {
        int location=place && !eq(key,"my city") && !eq(key,"my origin") && !eq(key,"my work");
        unknown(m,s,r,key,can?"can":location?"where":"");
    }
    return 1;
}

/* Learn declarative clauses. Questions, negative and hypothetical statements
   are deliberately not treated as positive evidence. */
typedef struct { const char *pattern,*key; } mapping;
static int learn_clause(mc_memory *m,mc_session *s,mc_reply *r,char *t,int explicit_note) {
    static const mapping personal[]={
        {"my name is ","my name"},{"call me ","my name"},{"i am called ","my name"},
        {"my name's ","my name"},{"i live in ","my city"},{"i'm from ","my origin"},
        {"i am from ","my origin"},{"i come from ","my origin"},{"i work at ","my work"},
        {"i love ","my interests"},{"i like ","my interests"},{"i enjoy ","my interests"},
        {"i want to ","my goal"},{"my goal is to ","my goal"},{"i am building ","my project"},
        {"i'm building ","my project"},{"i am working on ","my project"},
        {"i'm working on ","my project"},{"i prefer ","my preference"},{0,0}
    };
    if (!*t || is_question(t) || starts(t,"if ") || starts(t,"maybe ") || starts(t,"i think ") ||
        contains_word(t,"not") || contains_word(t,"never") || contains_word(t,"don't") ||
        contains_word(t,"isn't") || contains_word(t,"might") || contains_word(t,"would")) return 0;
    const char *key=0;
    char *v=0;
    uint8_t kind=MC_FACT;
    for (int i=0;personal[i].key;++i) {
        if (starts(t,personal[i].pattern)) {
            key=personal[i].key; v=trim(t+len(personal[i].pattern)); break;
        }
    }
    if (!v && (starts(t,"i am ") || starts(t,"i'm "))) {
        v=t+(starts(t,"i am ")?5:4);
        if (ends(v," years old")) { v[len(v)-10]=0; key="my age"; }
        else if (starts(v,"a ") || starts(v,"an ")) key="my occupation";
        else if ((uint8_t)v[0]>=128 || (v[0]>='A' && v[0]<='Z')) key="my name";
        else return 0;
    }
    if (!v) {
        static const char *const predicates[]={" is called "," is named "," lives in "," is located in ",
            " means "," is "," are "," can "," = ",0};
        int pos=-1, pred=0;
        for (int i=0;predicates[i];++i) {
            int at=locate(t,predicates[i]);
            if (at>0 && (pos<0 || at<pos)) { pos=at; pred=i; }
        }
        if (pos>0) {
            v=t+pos+len(predicates[pred]);
            if (pred==2 || pred==3) v-=3;
            t[pos]=0; key=trim(t); v=trim(v);
            if ((eq(key,"it") || eq(key,"he") || eq(key,"she") || eq(key,"they")) && s->focus) {
                const mc_item *ref=&m->items[s->focus-1];
                key=ref->kind==MC_FACT?ref->value:ref->key;
            }
            if (pred==7) kind=MC_CAN;
            else if (pred==8) kind=MC_ANSWER;
            else if (place_name(v)!=v || starts(v,"under ") || starts(v,"near ") || starts(v,"behind ")) kind=MC_PLACE;
            else if (starts(v,"a ") || starts(v,"an ")) kind=MC_CLASS;
        } else if (explicit_note) {
            key=t; v=t; kind=MC_NOTE;
        } else return 0;
    }
    if (!key || !*key || !*v) return 0;
    if (!save_item(m,s,r,key,v,kind)) { limit(r); return -1; }
    return 1;
}
static int smalltalk(const mc_memory *m,mc_reply *r,const char *t) {
    int name=find(m,"my name",MC_FACT);
    if (eq(t,"hello") || eq(t,"hi") || eq(t,"hey") || eq(t,"hey pulse") ||
        eq(t,"hello pulse") || eq(t,"hi pulse") || eq(t,"good morning") || eq(t,"good evening")) {
        say(r,"Hi");
        if (name>=0) { say(r,", "); say(r,m->items[name].value); }
        say(r,name>=0?"! What would you like to work on?":"! I'm Pulse. What should I call you?");
    } else if (eq(t,"who are you") || eq(t,"what is your name") || eq(t,"what's your name")) {
        say(r,"I'm Pulse, a small offline assistant. I can remember what you teach me and connect related facts.");
    } else if (eq(t,"how are you") || eq(t,"how are you doing")) {
        say(r,"I'm ready to help. What are you working on?");
    } else if (eq(t,"thank you") || eq(t,"thanks") || eq(t,"thanks pulse")) {
        say(r,"You're welcome!");
    } else if (eq(t,"help") || eq(t,"what can you do") || eq(t,"how do you work")) {
        r->type=MC_HELP;
        say(r,"I learn from what you tell me on this device. Try these messages.\n\n"
              "“My keys are in the bag. The bag is in the car.”\n“Where are my keys?”\n“Why?”\n\n"
              "Teach me a reply pattern in two messages.\n“Teach greet Mira = Welcome, Mira”\n“Teach greet Noor = Welcome, Noor”\nThen ask “Greet Ada?”\n\n"
              "I can also calculate “15% of 240”, remember a correction like “Actually, it's blue”, or ask what to learn next.");
    } else if (eq(t,"bye") || eq(t,"goodbye")) say(r,"See you next time.");
    else return 0;
    return 1;
}
static void answer_gap(mc_memory *m,mc_session *s,mc_reply *r,const char *v) {
    if (!s->pending) { say(r,"Ask me the question first, then give me an answer to remember."); return; }
    int gap=find(m,s->question,MC_GAP);
    uint8_t kind=gap>=0?gap_kind(&m->items[gap]):starts(s->question,"my ")?MC_FACT:MC_ANSWER;
    if (!save_item(m,s,r,s->question,v,kind)) limit(r);
    else { say(r,"Learned “"); say(r,s->question); say(r,"” — "); sentence(r,v); }
}
static int immediate(const mc_memory *m,mc_session *s,mc_reply *r,const char *t) {
    if (eq(t,"why") || eq(t,"explain why") || eq(t,"how do you know") ||
        eq(t,"how did you know") || eq(t,"why is that")) { explain(m,s,r); return 1; }
    if (calculate(s,r,t)) return 1;
    s->math=0;
    if (!smalltalk(m,r,t)) return 0;
    s->pending=0;
    if (has(r->text,"What should I call you?")) {
        set(s->question,"my name",MC_KEY);
        s->pending=2;
    }
    return 1;
}
static void respond(mc_memory *m,mc_session *s,mc_reply *r,char *t,int asked) {
    if (immediate(m,s,r,t)) return;
    if (s->pending==2) {
        s->pending=0;
        if (!asked && !is_question(t) && !has(t," ") && !eq(t,"skip") && !eq(t,"no")) {
            if (!save_item(m,s,r,"my name",t,MC_FACT)) limit(r);
            else { say(r,"Nice to meet you, "); say(r,t); say(r,"."); }
            return;
        }
    }
    if (starts(t,"answer: ") || starts(t,"the answer is ")) {
        answer_gap(m,s,r,t+(starts(t,"answer: ")?8:14)); return;
    }
    if (starts(t,"teach ")) {
        char *p=t+6;
        int i=locate(p," = ");
        if (i>=1) {
            p[i]=0;
            const char *key=question_key(trim(p));
            if (!save_item(m,s,r,key,trim(p+i+3),MC_ANSWER)) limit(r);
            else say(r,"I'll remember that answer.");
            return;
        }
    }
    int correction=starts(t,"actually ") || starts(t,"actually,") || starts(t,"no,") ||
                   starts(t,"correction: ") || starts(t,"wrong,");
    if (correction) {
        t=trim(t+(starts(t,"no,")?3:starts(t,"wrong,")?6:starts(t,"actually")?9:12));
        if (starts(t,"it's ")) t+=5;
        else if (starts(t,"it is ")) t+=6;
        if (s->pending==3 || (s->pending && !has(t," is "))) { answer_gap(m,s,r,t); return; }
        if (!asked && s->last && !has(t," is ") && !has(t," are ") && !has(t," can ") &&
            !starts(t,"i ") && !starts(t,"my ")) {
            int i=s->last-1;
            if (!mc_update(m,s,i,t)) { limit(r); return; }
            first(s,r,i); r->type=MC_LEARN; r->changes=1;
            say(r,"Updated. "); fact_text(r,&m->items[i]); return;
        }
    }
    if (s->pending && !asked && (starts(t,"it's ") || starts(t,"it is "))) {
        answer_gap(m,s,r,t+(starts(t,"it's ")?5:6)); return;
    }
    if (question(m,s,r,t,asked)) return;
    if (s->pending==1 && place_name(t)!=t && !has(t," is ")) {
        int gap=find(m,s->question,MC_GAP);
        if (gap>=0 && gap_kind(&m->items[gap])==MC_PLACE) { answer_gap(m,s,r,t); return; }
    }
    if (s->pending==1 && !has(t," ") && !eq(t,"no") && !eq(t,"yes") && !eq(t,"skip")) {
        answer_gap(m,s,r,t);
        return;
    }
    s->pending=0;
    if (starts(t,"hi, ") || starts(t,"hey, ") || starts(t,"hello, ")) t+=locate(t,", ")+2;
    int note=starts(t,"remember ") || starts(t,"remember: ");
    if (note) {
        t=trim(t+(starts(t,"remember: ")?10:9));
        if (starts(t,"that ")) t+=5;
    }
    if (starts(t,"hi ") && starts(t+3,"my name is ")) t+=3;
    int missed=0;
    for (char *p=t;p && *p;) {
        char *next=0;
        for (int i=1;p[i];++i) {
            if (p[i]==';' || (p[i]=='.' && p[i+1]==' ')) { p[i]=0; next=trim(p+i+1); break; }
            if (starts(p+i," and my ") || starts(p+i," and i ") || starts(p+i," and i'm ")) {
                p[i]=0; next=p+i+5; break;
            }
        }
        int result=learn_clause(m,s,r,trim(p),note);
        if (!result) missed=1;
        if (result<0) return;
        p=next;
    }
    if (r->changes) {
        const mc_item *it=&m->items[r->source-1];
        if (r->changes>1) {
            say(r,"I've learned "); number(r,r->changes*100L); say(r," facts. Ask me about any of them.");
        } else if (eq(it->key,"my name")) {
            say(r,"Nice to meet you, "); say(r,it->value); say(r,". I'll remember your name.");
        } else { say(r,"I'll remember that. "); fact_text(r,it); }
        if (missed) say(r," I couldn't interpret every part.");
    } else {
        int i=retrieve(m,t,0);
        if ((i<0 || !same_key(m->items[i].key,t)) && transfer(m,s,r,t)) return;
        if (i>=0) recall(m,s,r,i);
        else say(r,"I'm not sure how to respond to that. You can share a fact, ask a question, or type “help” for examples.");
    }
}

static int chat(mc_memory *m,mc_session *s,const char *input,mc_reply *r,int ask_only) {
    zero(r,sizeof *r);
    if (!input) return 0;
    char text[MC_INPUT];
    int n=0;
    for (int i=0;input[i];++i) {
        if (i>=MC_INPUT-1) return 0;
        char c=input[i];
        if ((uint8_t)c==0xe2 && (uint8_t)input[i+1]==0x80 && (uint8_t)input[i+2]==0x99) {
            c=39; i+=2;
        }
        if ((uint8_t)c<32 || c==127) c=' ';
        if (c==' ' && (!n || text[n-1]==' ')) continue;
        text[n++]=c;
    }
    text[n]=0;
    int asked=has(text,"?");
    char *t=trim(text);
    if (!*t) return 0;
    if (mc_sensitive(t) || starts(t,"don't remember ") || starts(t,"do not remember ")) {
        r->type=MC_PRIVATE;
        say(r,"I skipped learning from this message. Keep sensitive information out of chat.");
        return 1;
    }
    if (ask_only) {
        if (!immediate(m,s,r,t)) question(m,s,r,t,1);
        /* A gap in the snapshot cannot be answered by a later bare word. */
        if (r->type==MC_UNKNOWN) s->pending=0;
        return 1;
    }
    if (starts(t,"forget ")) {
        const char *key=t+7;
        int i=eq(key,"that")?(int)s->last-1:find(m,key,0);
        if (mc_remove(m,s,i)) {
            r->type=MC_FORGOT; say(r,"Removed that memory and cleared learned completions.");
        } else say(r,"I couldn't find an exact match. You can review or clear saved items in Memory.");
        return 1;
    }
    /* Learn only from the user, never from generated text. Preserve original
       bytes because the clause parser splits the working buffer in place. */
    int changes=0;
    if (asked && !is_question(t)) {
        for (int i=1;t[i];++i) {
            if ((t[i]=='.' || t[i]==';' || t[i]=='!') && t[i+1]==' ' && is_question(t+i+2)) {
                t[i]=0;
                respond(m,s,r,t,0);
                if (r->type==MC_LIMIT) return 1;
                changes=r->changes;
                zero(r,sizeof *r);
                t+=i+2;
                break;
            }
        }
    }
    respond(m,s,r,t,asked);
    r->changes=(uint8_t)(r->changes+changes);
    if (r->type!=MC_LIMIT && r->type!=MC_PRIVATE) observe(m,input);
    return 1;
}

int mc_chat(mc_memory *m,mc_session *s,const char *input,mc_reply *r) {
    return chat(m,s,input,r,0);
}

int mc_ask(const mc_memory *m,mc_session *s,const char *input,mc_reply *r) {
    mc_memory view=*m;
    return chat(&view,s,input,r,1);
}

/* A snapshot has no pointers, session text, or unbounded arrays. Validate
   each record before copying anything into the live model. */
static const uint8_t ident[8]={'M','C','H','T',1,MC_SLOTS,MC_KEY,MC_VALUE};
static uint32_t digest(const uint8_t *p) {
    uint32_t h=2166136261u;
    for (unsigned i=0;i<sizeof(mc_memory);++i) h=(h^p[i])*16777619u;
    return h;
}
int mc_export(const mc_memory *m,uint8_t *buf,unsigned n) {
    if (!buf || n<MC_BYTES) return 0;
    copy(buf,ident,8); copy(buf+12,m,sizeof *m);
    uint32_t h=digest(buf+12);
    for (int k=0;k<4;++k) buf[8+k]=(uint8_t)(h>>(8*k));
    return 1;
}
int mc_import(mc_memory *m,mc_session *s,const uint8_t *buf,unsigned n) {
    if (!buf || n!=MC_BYTES) return 0;
    for (int i=0;i<8;++i) if (buf[i]!=ident[i]) return 0;
    uint32_t h=digest(buf+12);
    for (int k=0;k<4;++k) if (buf[8+k]!=(uint8_t)(h>>(8*k))) return 0;
    const uint8_t *p=buf+12;
    for (int i=0;i<MC_SLOTS;++i) {
        mc_item it;
        copy(&it,p,sizeof it); p+=sizeof it;
        if (it.kind>MC_GAP || (it.kind && (!fits(it.key,MC_KEY) ||
            (!fits(it.value,MC_VALUE) && !(it.kind==MC_GAP && !it.value[0]))))) return 0;
        if (it.kind==MC_GAP && it.value[0] && !eq(it.value,"where") && !eq(it.value,"can")) return 0;
    }
    for (int i=0;i<MC_WORDS;++i) {
        mc_edge e;
        copy(&e,p,sizeof e); p+=sizeof e;
        if (e.weight>16 || (e.weight && !fits(e.word,MC_TOKEN))) return 0;
    }
    copy(m,buf+12,sizeof *m);
    mc_new(s);
    return 1;
}
