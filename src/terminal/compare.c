/* Query a temporary strict order. Every inferred step has an input clause.
   No part of the passage is persisted as an observation. */
#include "pulse.h"

#define LIMIT 48
typedef struct {
    const char *forward,*reverse,*first,*last;
} relation;
static const relation orders[]={
    {"taller than","shorter than","tallest","shortest"},
    {"older than","younger than","oldest","youngest"},
    {"faster than","slower than","fastest","slowest"},
    {"heavier than","lighter than","heaviest","lightest"},
    {"larger than","smaller than","largest","smallest"},
    {"higher than","lower than","highest","lowest"},
    {"before","after","earliest","latest"},
    {"earlier than","later than","earliest","latest"}
};
typedef struct {
    const relation *type;
    char name[LIMIT][TOPIC];
    int n;
    /* One-based indices leave zero for unknown paths. */
    unsigned char next[LIMIT][LIMIT],source[LIMIT][LIMIT];
} graph;

static int entity(graph *g,const char *name) {
    if (!*name||strlen(name)>=TOPIC||!isalnum((unsigned char)*name)) return -1;
    for (const char *p=name;*p;p++)
        if (!isalnum((unsigned char)*p)&&*p!='-'&&*p!='_') return -1;
    for (int i=0;i<g->n;i++) if (!strcasecmp(g->name[i],name)) return i;
    if (g->n>=LIMIT) return -1;
    strcpy(g->name[g->n],name);
    return g->n++;
}

static int parse(graph *g,char *text,int question,int *a,int *b) {
    char *space=strchr(text,' ');
    if (!space) return 0;
    *space=0;
    int left=entity(g,text);
    if (left<0) return 0;
    char *rel=trim(space+1);
    if (!question) {
        if (strncasecmp(rel,"is ",3)) return 0;
        rel=trim(rel+3);
    }
    for (size_t i=0;i<sizeof orders/sizeof *orders;i++) {
        const relation *type=orders+i;
        if (g->type && type!=g->type) continue;
        for (int rev=0;rev<2;rev++) {
            const char *key=rev?type->reverse:type->forward;
            size_t n=strlen(key);
            if (strncasecmp(rel,key,n)||rel[n]!=' ') continue;
            int right=entity(g,trim(rel+n+1));
            if (right<0) return 0;
            *a=rev?right:left;
            *b=rev?left:right;
            g->type=type;
            return 1;
        }
    }
    return 0;
}

static void proof(pulse *p,const graph *g,int a,int b) {
    size_t used=0;
    for (int i=0;i<g->n&&a!=b;i++) {
        int next=g->next[a][b]-1;
        if (next<0||!g->source[a][next]) break;
        int written=snprintf(p->evidence+used,sizeof p->evidence-used,
                "#%d  %s is %s %s.\n",g->source[a][next],
                g->name[a],g->type->forward,g->name[next]);
        if (written<0||(size_t)written>=sizeof p->evidence-used) break;
        used+=(size_t)written;
        a=next;
    }
}

static int order_query(pulse *p,char *input) {
    graph g={0};
    char *body=strchr(input,'|');
    if (!body) return 0;
    *body++=0;
    char *q=trim(input);
    size_t len=strlen(q);
    if (len&&q[len-1]=='?') q[len-1]=0;
    int clauses=0;
    while (*body) {
        char *end=strchr(body,'.');
        if (end) *end=0;
        char *clause=trim(body);
        if (*clause) {
            int a,b;
            if (++clauses>LIMIT||!parse(&g,clause,0,&a,&b)) return 0;
            g.next[a][b]=(unsigned char)(b+1);
            if (!g.source[a][b]) g.source[a][b]=(unsigned char)clauses;
        }
        if (!end) break;
        body=end+1;
    }
    if (!clauses) return 0;
    for (int k=0;k<g.n;k++) for (int i=0;i<g.n;i++) if (g.next[i][k])
        for (int j=0;j<g.n;j++) if (g.next[k][j]&&!g.next[i][j])
            g.next[i][j]=g.next[i][k];
    if (strncasecmp(q,"is ",3)&&strncasecmp(q,"who is ",7)&&strncasecmp(q,"what is ",8)) return 0;
    for (int i=0;i<g.n;i++) if (g.next[i][i]) {
        printf("Conflicting comparisons form a cycle through %s.\n",g.name[i]);
        return 1;
    }
    if (!strncasecmp(q,"is ",3)) {
        int a,b;
        if (!parse(&g,trim(q+3),1,&a,&b)) return 0;
        if (a==b) {puts("No. A strict comparison cannot hold with itself.");return 1;}
        if (!g.next[a][b]&&!g.next[b][a]) {puts("Unknown. No comparison path connects these names.");return 1;}
        int yes=g.next[a][b]!=0;
        int from=yes?a:b,to=yes?b:a;
        printf("%s. %s is %s %s. Use /why for the proof.\n",yes?"Yes":"No",
               g.name[from],g.type->forward,g.name[to]);
        proof(p,&g,from,to);
        return 1;
    }
    if (!strncasecmp(q,"who is ",7)||!strncasecmp(q,"what is ",8)) {
        q=trim(q+(!strncasecmp(q,"who is ",7)?7:8));
        if (!strncasecmp(q,"the ",4)) q=trim(q+4);
        int reverse=!strcasecmp(q,g.type->last);
        if (!reverse&&strcasecmp(q,g.type->first)) return 0;
        for (int i=0;i<g.n;i++) {
            int j=0;
            while (j<g.n&&(i==j||(reverse?g.next[j][i]:g.next[i][j]))) j++;
            if (j!=g.n) continue;
            printf("%s is the %s among %d named items. Use /why for the proof.\n",g.name[i],q,g.n);
            /* One parent per reached node proves reachability over the whole set. */
            int queue[LIMIT]={i},tail=1;
            unsigned char visited[LIMIT]={0};
            visited[i]=1;
            for (int k=0;k<tail;k++) for (int t=0;t<g.n;t++) {
                int a=reverse?t:queue[k],b=reverse?queue[k]:t;
                if (visited[t]||!g.source[a][b]) continue;
                visited[t]=1;queue[tail++]=t;
                size_t used=strlen(p->evidence);
                snprintf(p->evidence+used,sizeof p->evidence-used,"#%d  %s is %s %s.\n",
                         g.source[a][b],g.name[a],g.type->forward,g.name[b]);
            }
            return 1;
        }
        puts("Unknown. The comparisons leave multiple possible answers.");
        return 1;
    }
    return 0;
}

void compare(pulse *p,char *input) {
    if (order_query(p,input)) return;
    puts("Use /think Is Ada taller than Leo? | Ada is taller than Jo. Jo is taller than Leo. "
         "Use single names and one comparison type, up to 48 names and 48 statements.");
}

/* Match a single predicate in every clause. Keep evidence verbatim and
   decline to treat unsupported or mixed sentences as facts. */
static int find_subject(pulse *p,char *body,char *question) {
    static const struct {const char *verb,*base;} verbs[]={
        {"has","have"},{"owns","own"},{"carries","carry"},{"likes","like"},
        {"needs","need"},{"wants","want"},{"wears","wear"},{"uses","use"},
        {"plays","play"},{"studies","study"},{"collects","collect"},{"reads","read"}
    };
    if (strncasecmp(question,"what does ",10)) return 0;
    char *who=trim(question+10),*end=strchr(who,' ');
    if (!end) return 0;
    *end++=0;
    if (!*who||strlen(who)>=TOPIC) return 0;
    for (char *s=who;*s;s++) if (!isalpha((unsigned char)*s)&&*s!='-') return 0;
    const char *verb=NULL;
    for (size_t i=0;i<sizeof verbs/sizeof *verbs;i++)
        if (!strcasecmp(trim(end),verbs[i].base)) verb=verbs[i].verb;
    if (!verb) return 0;
    int total=0,matches=0;
    char evidence[sizeof p->evidence]="";
    size_t used=0;
    while (*body) {
        char *next=strchr(body,'.');
        if (next) *next++=0;
        char *clause=trim(body),*space=strchr(clause,' ');
        if (!space||space==clause||++total>LIMIT) return 0;
        for (char *s=clause;s<space;s++) if (!isalpha((unsigned char)*s)&&*s!='-') return 0;
        char *action=trim(space+1);
        size_t n=strlen(verb);
        if (strncasecmp(action,verb,n)||action[n]!=' '||!action[n+1]) return 0;
        if (strlen(who)==(size_t)(space-clause)&&!strncasecmp(who,clause,strlen(who))) {
            int len=snprintf(evidence+used,sizeof evidence-used,"#%d  %s.\n",total,clause);
            if (len<0||(size_t)len>=sizeof evidence-used) return 0;
            used+=(size_t)len;
            matches++;
        }
        if (!next) break;
        body=next;
    }
    if (!total) return 0;
    if (matches) {
        strcpy(p->evidence,evidence);
        printf("From your passage:\n%s",evidence);
    } else {
        snprintf(p->evidence,sizeof p->evidence,
                 "No matching subject in the %d supplied statements.",total);
        puts("The passage does not say.");
    }
    return 1;
}

/* Pass only two complete numeric operands to the existing calculator. An
   unrecognized suffix must never silently disappear from a calculation. */
static int in_words(pulse *p,const char *text) {
    static const struct { const char *verb,*join; char op; } forms[]={
        {"add","and",'+'},{"add","to",'+'},{"subtract","from",'-'},
        {"multiply","by",'*'},{"multiply","and",'*'},{"divide","by",'/'}
    };
    char verb[16],a[32],join[16],b[32],expression[96],tail;
    if (sscanf(text,"%15s %31s %15s %31s %c",verb,a,join,b,&tail)!=4) return 0;
    size_t n=strlen(b);
    if (n&&strchr(".?!",b[n-1])) b[n-1]=0;
    for (int i=0;i<2;i++) {
        const char *s=i?b:a;
        if (*s=='-') s++;
        if (!isdigit((unsigned char)*s)) return 0;
        s+=strspn(s,"0123456789");
        if (*s=='.'&&isdigit((unsigned char)s[1])) {
            s++;
            s+=strspn(s,"0123456789");
        }
        if (*s) return 0;
    }
    for (size_t i=0;i<sizeof forms/sizeof *forms;i++) {
        if (strcasecmp(verb,forms[i].verb)||strcasecmp(join,forms[i].join)) continue;
        char op=forms[i].op;
        snprintf(expression,sizeof expression,"%s %c %s",op=='-'?b:a,op,op=='-'?a:b);
        mc_memory memory=p->memory;
        mc_session session=p->session;
        mc_reply reply;
        if (!mc_chat(&memory,&session,expression,&reply)||reply.type!=MC_CALC) {
            puts("I couldn't calculate that. Check the range, precision and divisor.");
            return 1;
        }
        p->session=session;
        puts(reply.text);
        snprintf(p->evidence,sizeof p->evidence,"Native calculator evaluated %s.",expression);
        return 1;
    }
    return 0;
}

int inline_question(pulse *p,const char *text) {
    if (in_words(p,text)) return 1;
    size_t n=strlen(text);
    if (!n||n>=LINE||text[n-1]!='?'||strchr(text,'|')||strchr(text,'?')!=text+n-1) return 0;
    const char *dot=strrchr(text,'.');
    if (!dot||dot==text||dot[1]!=' ') return 0;
    char body[LINE],question[LINE],input[LINE+1];
    size_t size=(size_t)(dot-text);
    memcpy(body,text,size);
    body[size]=0;
    strcpy(question,dot+1);
    question[strlen(question)-1]=0;
    char *q=trim(question);
    if (!*q) return 0;
    if (snprintf(input,sizeof input,"%s|%s",q,body)>=(int)sizeof input) return 0;
    if (order_query(p,input)) return 1;
    return find_subject(p,body,q);
}
