#include "gru.h"

/* Direct observations have a stable source ID. Rehearsing an observation
   increases its review interval, never its independent evidence count. */
void remember_focus(pulse *p,const char *topic) {
    if (!*topic || strlen(topic)>=TOPIC) return;
    char tmp[TOPIC];
    strcpy(tmp,topic);
    int i=0;
    while (i<3 && strcasecmp(p->focus[i],tmp)) i++;
    for (;i>0;i--) strcpy(p->focus[i],p->focus[i-1]);
    strcpy(p->focus[0],tmp);
}

static const char *verb(const char *rel,int negative) {
    if (!strcmp(rel,"can")) return negative?"cannot":"can";
    return negative?"is not":"is";
}

static int record(pulse *p,const char *subject,const char *rel,const char *object,int polarity) {
    if (!*subject || !*object || strlen(subject)>=TOPIC || strlen(object)>=TOPIC) {
        puts("Use a subject and object of 1–79 bytes each.");return 1;
    }
    sqlite3_stmt *q=query(p->db,"INSERT INTO fact(subject,rel,object,polarity) VALUES(?,?,?,?4)"
        " ON CONFLICT(subject,rel,object,polarity) DO UPDATE SET seen=min(255,seen+1) RETURNING id,seen",subject,rel,object);
    sqlite3_bind_int(q,4,polarity);
    if (step(q)==SQLITE_ROW) {
        printf("Observation #%lld · %s %s %s. Seen %d time(s).\n",sqlite3_column_int64(q,0),
            subject,verb(rel,polarity<0),object,sqlite3_column_int(q,1));
    }
    finish(q);
    remember_focus(p,subject);
    p->evidence[0]=0;
    return 1;
}

typedef struct { char term[TOPIC]; int parent,depth; sqlite3_int64 via; } node;
/* Never write a derived generalization back as an observation. Recompute
   support from distinct members so corrections take effect immediately. */
static int hypothesis(pulse *p,const char *who,const char *target) {
    sqlite3_stmt *q=query(p->db,"SELECT a.object,h.ability,h.support,h.exceptions FROM fact a "
        "JOIN patterns h ON h.category=a.object WHERE a.subject=?1 AND a.rel='is' AND a.polarity=1 "
        "AND (?2='' OR h.ability=?2) ORDER BY h.exceptions ASC,h.support DESC,h.ability LIMIT 1",
        who,target?target:"",NULL);
    if (step(q)!=SQLITE_ROW) {finish(q);return 0;}
    const char *category=(const char*)sqlite3_column_text(q,0),*ability=(const char*)sqlite3_column_text(q,1);
    int support=sqlite3_column_int(q,2),exceptions=sqlite3_column_int(q,3);
    if (exceptions) printf("Uncertain · %d examples support %s, with %d counterexample(s). Can %s %s?\n",support,ability,exceptions,who,ability);
    else printf("Hypothesis · %s might %s. I observed this in %d examples of the same class. Can you confirm?\n",who,ability,support);
    snprintf(p->pending_subject,TOPIC,"%s",who);
    snprintf(p->pending_action,TOPIC,"%s",ability);
    snprintf(p->evidence,sizeof p->evidence,"%s belongs to %s. Examples from your observations\n",who,category);
    sqlite3_stmt *examples=query(p->db,"SELECT a.id,b.id,a.subject,b.polarity FROM fact a JOIN fact b ON b.subject=a.subject "
        "WHERE a.rel='is' AND a.object=? AND a.polarity=1 AND b.rel='can' AND b.object=? "
        "AND NOT EXISTS (SELECT 1 FROM fact c WHERE c.subject=a.subject AND c.rel='is' AND c.object=a.object AND c.polarity=-1) "
        "ORDER BY b.polarity,a.id LIMIT 6",category,ability,NULL);
    while (step(examples)==SQLITE_ROW) {
        size_t n=strlen(p->evidence);
        snprintf(p->evidence+n,sizeof p->evidence-n,"#%lld + #%lld · %s %s %s\n",
            sqlite3_column_int64(examples,0),sqlite3_column_int64(examples,1),sqlite3_column_text(examples,2),
            sqlite3_column_int(examples,3)>0?"can":"cannot",ability);
    }
    finish(examples);finish(q);return 1;
}
static void trace(pulse *p,node *queue,int index,sqlite3_int64 id) {
    char *dest=p->evidence;
    size_t n=strlen(dest);
    if (n>=sizeof p->evidence-500) return;
    if (index>0) trace(p,queue,queue[index].parent,queue[index].via);
    n=strlen(dest);
    if (n>=sizeof p->evidence-500) return;
    sqlite3_stmt *q=query(p->db,"SELECT subject,rel,object,polarity,seen FROM fact WHERE id=?1",NULL,NULL,NULL);
    sqlite3_bind_int64(q,1,id);
    if (step(q)==SQLITE_ROW) snprintf(dest+n,sizeof p->evidence-n,"#%lld  %s %s %s · %d observation(s)\n",
       id,sqlite3_column_text(q,0),verb((const char*)sqlite3_column_text(q,1),sqlite3_column_int(q,3)<0),
       sqlite3_column_text(q,2),sqlite3_column_int(q,4));
    finish(q);
}

/* Render only edges selected by the proof search. The language model may
   choose phrasing but cannot add or negate an observation. */
static void explain_path(pulse *p,node *queue,int leaf,const char *rel,int no,const char *answer) {
    int path[DEPTH+1],len=0;
    for (int i=leaf;i>0;i=queue[i].parent) path[len++]=i;
    if (!len) return;
    const char *lead[]={"Your notes say that ","This follows because ","The reason is that "};
    prefix x={0};
    if (!p->core) {lm_feed(&x,p->last_question);lm_feed(&x,"\nPulse: ");}
    int k=0;
    if (!p->core) for (int i=1;i<3;i++) if (lm_loss(x,lead[i])<lm_loss(x,lead[k])) k=i;
    fputs(lead[k],stdout);
    for (int j=len-1;j>=0;j--) {
        int i=path[j];
        const char *term=queue[i].term;
        const char *parent=queue[queue[i].parent].term;
        printf("%s%s is %s %s, ",j==len-1?"":strchr("aeiou",parent[0])?"an ":"a ",parent,
               strchr("aeiou",term[0])?"an":"a",term);
    }
    printf("and %s %s %s %s%s.\n",strchr("aeiou",queue[leaf].term[0])?"an":"a",
           queue[leaf].term,verb(rel,no),!strcmp(rel,"is")?(strchr("aeiou",answer[0])?"an ":"a "):"",answer);
}
static void infer(pulse *p,const char *subject,const char *rel,const char *target) {
    node queue[NODES]={0};
    char answer[TOPIC]="";
    int count=1,best=DEPTH+1,yes=0,no=0,limit=0,other=0,leaf=0;
    if (!*subject || strlen(subject)>=TOPIC) {puts("Name a subject of up to 79 bytes.");return;}
    strcpy(queue[0].term,subject);
    p->evidence[0]=0;
    /* Breadth-first search. Only positive class edges propagate. A direct
       exception overrides inherited rules. Equal-depth opposites conflict. */
    for (int i=0;i<count;i++) {
        int d=queue[i].depth;
        if (d>best) break;
        sqlite3_stmt *q=query(p->db,"SELECT id,rel,object,polarity FROM fact WHERE subject=? "
            "AND (rel=? OR rel='is') ORDER BY id",queue[i].term,rel,NULL);
        while (step(q)==SQLITE_ROW) {
            sqlite3_int64 id=sqlite3_column_int64(q,0);
            const char *r=(const char*)sqlite3_column_text(q,1),*v=(const char*)sqlite3_column_text(q,2);
            int pos=sqlite3_column_int(q,3)>0;
            if (!strcmp(rel,r) && (!target || !strcasecmp(v,target))) {
                if (*answer && strcasecmp(answer,v)) {other=1;continue;}
                if (strlen(v)>=TOPIC) {limit=1;continue;}
                strcpy(answer,v);best=d;
                if ((pos&&!yes)||(!pos&&!no)) {trace(p,queue,i,id);leaf=i;}
                if (pos) yes=1;else no=1;
            }
            if (strcmp(r,"is") || !pos || d>=best) continue;
            int j=0;
            while (j<count && strcasecmp(queue[j].term,v)) j++;
            if (j<count) continue;
            if (d>=DEPTH || count>=NODES || strlen(v)>=TOPIC) {limit=1;continue;}
            /* A contradicted membership must never silently propagate. */
            sqlite3_stmt *op=query(p->db,"SELECT id FROM fact WHERE subject=? AND rel='is' AND object=? AND polarity=-1",queue[i].term,v,NULL);
            int disputed=step(op)==SQLITE_ROW;
            finish(op);
            if (disputed) {limit=2;continue;}
            strcpy(queue[count].term,v);
            queue[count].depth=d+1;queue[count].parent=i;queue[count++].via=id;
        }
        finish(q);
    }
    if (yes&&no) puts("Conflicting evidence at the same depth. Use /why and remove the incorrect fact with /forget ID.");
    else if (limit==1 && best!=0) puts("I reached the graph limit. Try a narrower question.");
    else if (other && !target) {
        puts("Several answers fit. Ask about one specific ability or class, or use /facts.");
        p->evidence[0]=0;
    } else if (yes||no) {
        printf("%s %s %s. %s\n",subject,verb(rel,no),answer,best?"Inferred from your examples.":"Direct observation.");
        if (best&&!p->core) explain_path(p,queue,leaf,rel,no,answer);
    } else if (limit==2) puts("A disputed class blocks this inference. Check /facts.");
    else if (strcmp(rel,"can") || !hypothesis(p,subject,target))
        printf("I lack evidence about %s. Teach a fact or use /search with a topic.\n",subject);
    remember_focus(p,subject);
}

static int review(pulse *p,int automatic) {
    sqlite3_stmt *q=query(p->db,"UPDATE fact SET reviews=min(16,reviews+1),"
        " due=unixepoch()+60*(1<<min(10,reviews)) WHERE id IN "
        "(SELECT id FROM fact WHERE due<=unixepoch() ORDER BY due,id LIMIT 8) RETURNING id",NULL,NULL,NULL);
    int n=0;
    while (step(q)==SQLITE_ROW) n++;
    finish(q);
    if (!automatic) printf("Reviewed %d due observations. Repetition alone adds no evidence.\n",n);
    return n;
}

static char *article(char *s) {
    if (!strncmp(s,"a ",2)) return trim(s+2);
    if (!strncmp(s,"an ",3)) return trim(s+3);
    if (!strncmp(s,"the ",4)) return trim(s+4);
    return s;
}
static char *resolve(pulse *p,char *s) {
    s=article(trim(s));
    if (!strcmp(s,"it") || !strcmp(s,"they")) return p->focus[0];
    return s;
}
static int one(pulse *p,char *s,int teach) {
    char *at;
    if (!strncmp(s,"can you ",8) || !strncmp(s,"can i ",6) ||
        !strncmp(s,"what can you ",13) || !strncmp(s,"what can i ",11)) return 0;
    if (!strncmp(s,"can ",4)) {
        char *who=article(trim(s+4));
        /* Longest known subject wins when a name contains spaces. */
        sqlite3_stmt *q=query(p->db,"SELECT subject FROM fact WHERE substr(?1,1,length(subject)+1)=subject||' ' ORDER BY length(subject) DESC LIMIT 1",who,NULL,NULL);
        int len=step(q)==SQLITE_ROW?sqlite3_column_bytes(q,0):0;
        finish(q);
        at=len?who+len:strchr(who,' ');
        if (!at) return 0;
        *at=0;infer(p,resolve(p,who),"can",trim(at+1));return 1;
    }
    if (!strncmp(s,"what can ",9)) {
        char *who=trim(s+9);
        size_t n=strlen(who);
        if (n>3 && !strcmp(who+n-3," do")) who[n-3]=0;
        infer(p,resolve(p,who),"can",NULL);return 1;
    }
    if (!strncmp(s,"is ",3) && ((at=strstr(s+3," a ")) || (at=strstr(s+3," an ")))) {
        *at=0;infer(p,resolve(p,s+3),"is",article(at+1));return 1;
    }
    if (!strncmp(s,"what is ",8) || !strncmp(s,"who is ",7)) {
        char *who=resolve(p,s+(!strncmp(s,"who",3)?7:8));
        sqlite3_stmt *q=query(p->db,"SELECT 1 FROM fact WHERE subject=? AND rel='is'",who,NULL,NULL);
        int found=step(q)==SQLITE_ROW;
        finish(q);
        if (!found) return 0;
        infer(p,who,"is",NULL);return 1;
    }
    if (!strncmp(s,"my ",3) || !strncmp(s,"i ",2) || !strncmp(s,"what ",5) ||
        !strncmp(s,"where ",6) || !strncmp(s,"who ",4) || !strncmp(s,"how ",4) ||
        !strncmp(s,"remember ",9) || !strncmp(s,"teach ",6)) return 0;
    const char *patterns[]={" cannot "," can not "," can't "," can "," is not a "," is not an "," is a "," is an "};
    for (unsigned i=0;i<8;i++) if ((at=strstr(s,patterns[i]))!=NULL) {
        *at=0;
        char *subject=resolve(p,s),*object=trim(at+strlen(patterns[i]));
        const char *rel=i<4?"can":"is";
        if (!teach) {
            /* "Pip can fly?" is a lookup. Only resolve a subject that
               already exists, never assert a premise from a question. */
            sqlite3_stmt *q=query(p->db,"SELECT 1 FROM fact WHERE subject=? LIMIT 1",subject,NULL,NULL);
            int found=step(q)==SQLITE_ROW;
            finish(q);
            if (!found) return 0;
            infer(p,subject,rel,object);
            return 1;
        }
        return record(p,subject,rel,object,(i==3||i>=6)?1:-1);
    }
    return 0;
}

int explain_relation(pulse *p,const char *s) {
    if (strlen(s)>=MC_INPUT) return 0;
    char line[MC_INPUT];
    for (size_t i=0;i<=strlen(s);i++) line[i]=(char)tolower((unsigned char)s[i]);
    char *end=strpbrk(line,".?!");if (end) *end=0;
    char *t=trim(line);
    if (!strncmp(t,"explain ",8)) t=trim(t+8);
    if (!strncmp(t,"why ",4)) t=trim(t+4);
    else if (!p->review) return 0;
    if (!strncmp(t,"can ",4)) return one(p,t,0);
    if (!strncmp(t,"is ",3)) {
        if (strstr(t+3," a ")||strstr(t+3," an ")) return one(p,t,0);
        return 0;
    }
    const char *links[]={" can "," is a "," is an "};
    for (int i=0;i<3;i++) {
        char *mid=strstr(t,links[i]);
        if (!mid) continue;
        *mid=0;
        char *who=resolve(p,t),*what=trim(mid+strlen(links[i]));
        if (!*who||!*what) return 0;
        infer(p,who,i?"is":"can",what);
        return 1;
    }
    return 0;
}

int reason(pulse *p,char *s,int teach) {
    if (teach && p->pending_subject[0] && (!strcasecmp(s,"yes") || !strcasecmp(s,"no"))) {
        int ok=record(p,p->pending_subject,"can",p->pending_action,!strcasecmp(s,"yes")?1:-1);
        p->pending_subject[0]=0;
        return ok;
    }
    if (!strcmp(s,"/ask")) {
        sqlite3_stmt *q=query(p->db,"SELECT a.subject,h.ability FROM fact a JOIN patterns h ON h.category=a.object "
            "WHERE a.rel='is' AND a.polarity=1 AND NOT EXISTS (SELECT 1 FROM fact b WHERE b.subject=a.subject "
            "AND ((b.rel='can' AND b.object=h.ability) OR (b.rel='is' AND b.object=a.object AND b.polarity=-1))) "
            "AND NOT EXISTS (SELECT 1 FROM fact c WHERE c.subject=a.object AND c.rel='can' AND c.object=h.ability) "
            "ORDER BY h.exceptions DESC,h.support DESC,a.reviews ASC,a.id LIMIT 1",NULL,NULL,NULL);
        if (step(q)==SQLITE_ROW) {
            char who[TOPIC],what[TOPIC];
            snprintf(who,TOPIC,"%s",sqlite3_column_text(q,0));
            snprintf(what,TOPIC,"%s",sqlite3_column_text(q,1));
            infer(p,who,"can",what);
        } else puts("No untested class pattern. Teach two distinct examples and one new member.");
        finish(q);return 1;
    }
    if (!strcmp(s,"/review") || !strcmp(s,"/auto-review")) {review(p,s[1]=='a');return 1;}
    if (!strcmp(s,"/facts")) {
        sqlite3_stmt *q=query(p->db,"SELECT id,subject,rel,object,polarity,seen,reviews FROM fact ORDER BY id DESC LIMIT 50",NULL,NULL,NULL);
        int count=0;
        while (step(q)==SQLITE_ROW) {
            printf("#%lld  %s %s %s · %d seen · %d reviews\n",sqlite3_column_int64(q,0),
               sqlite3_column_text(q,1),verb((const char*)sqlite3_column_text(q,2),sqlite3_column_int(q,4)<0),
               sqlite3_column_text(q,3),sqlite3_column_int(q,5),sqlite3_column_int(q,6));
            count++;
        }
        if (!count) puts("No saved observations.");
        finish(q);return 1;
    }
    if (!strncmp(s,"/forget ",8)) {
        sqlite3_stmt *q=query(p->db,"DELETE FROM fact WHERE id=?",trim(s+8),NULL,NULL);
        finish(q);
        if (sqlite3_changes(p->db)) {
            forget_patterns(p);
            puts("Fact removed. Cleared personal word patterns.");
        } else puts("Unknown fact ID.");
        p->evidence[0]=0;memset(p->focus,0,sizeof p->focus);
        return 1;
    }
    if (!strcmp(s,"/why") || ((!strcasecmp(s,"why?")||!strcasecmp(s,"why"))&&p->evidence[0])) {
        puts(p->evidence[0]?p->evidence:"No current evidence trace.");return 1;
    }
    if (s[0]=='/' || strlen(s)>=MC_INPUT) return 0;
    char line[MC_INPUT];
    for (size_t j=0;j<=strlen(s);j++) line[j]=(char)tolower((unsigned char)s[j]);
    int handled=0;
    char *cursor=line;
    while (cursor && *cursor) {
        char *end=strpbrk(cursor,".?!"),*next=NULL;
        if (end) {if (end[1] && !isspace((unsigned char)end[1])) return handled;*end=0;next=trim(end+1);}
        if (!teach&&next&&*next) return 0;
        if (!one(p,trim(cursor),teach)) return handled;
        handled=1;cursor=next;
    }
    return handled;
}
