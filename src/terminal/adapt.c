/* Personal, variable-order predictor. Score predictions before observing their
   labels. Contexts are fingerprints, never text used as instructions. */
#include "gru.h"
#include "v4.h"
#include "reading.h"

#define ORDERS 3
#define WORD 24
#define CAPACITY 2048

void adapt_init(pulse *p) {
    run(p->db,
        "CREATE TABLE IF NOT EXISTS transition(ctx INTEGER,word TEXT,n INTEGER,tick INTEGER,"
        "PRIMARY KEY(ctx,word)) WITHOUT ROWID;"
        "CREATE TABLE IF NOT EXISTS learner(id INTEGER PRIMARY KEY,turns INTEGER,attempts INTEGER,"
        "one REAL,two REAL,three REAL,depth INTEGER,changes INTEGER,style INTEGER);"
        "INSERT OR IGNORE INTO learner VALUES(1,0,0,0,0,0,1,0,0);"
        "CREATE TABLE IF NOT EXISTS correction(id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "question TEXT UNIQUE COLLATE NOCASE,answer TEXT);");
}

typedef struct {
    int turns,attempts,depth,changes,style;
    double reward[ORDERS];
} profile;

static profile load_profile(pulse *p) {
    profile s={0};
    sqlite3_stmt *q=query(p->db,"SELECT turns,attempts,one,two,three,depth,changes,style FROM learner WHERE id=1",NULL,NULL,NULL);
    if (step(q)==SQLITE_ROW) {
        s.turns=sqlite3_column_int(q,0);s.attempts=sqlite3_column_int(q,1);
        for (int i=0;i<ORDERS;i++) s.reward[i]=sqlite3_column_double(q,2+i);
        s.depth=sqlite3_column_int(q,5);s.changes=sqlite3_column_int(q,6);s.style=sqlite3_column_int(q,7);
    }
    finish(q);
    if (s.depth<1||s.depth>ORDERS) s.depth=1;
    return s;
}

static int next_word(const char **cursor,char word[WORD]) {
    const unsigned char *p=(const unsigned char *)*cursor;
    while (*p&&!isalpha(*p)) p++;
    if (!*p) return 0;
    int n=0;
    while (isalpha(*p)) {
        if (n<WORD-1) word[n++]=(char)tolower(*p);
        p++;
    }
    word[n]=0;*cursor=(const char *)p;
    return 1;
}

typedef struct {char text[WORD];} context_word;

static sqlite3_int64 fingerprint(const context_word *prev,int depth) {
    uint64_t key=(uint64_t)depth;
    for (int i=0;i<depth;i++) {
        for (const unsigned char *c=(const unsigned char *)prev[i].text;*c;c++) key=key*16777619u ^ *c;
        key*=16777619u;
    }
    return (sqlite3_int64)(key&INT64_MAX);
}

static void shift(context_word *prev,const char *word) {
    /* Keep each copy inside one word, including under fortified libc. */
    for (int i=ORDERS-1;i>0;i--) prev[i]=prev[i-1];
    strcpy(prev[0].text,word);
}

static int lookup(sqlite3_stmt *q,sqlite3_int64 key,char *out) {
    sqlite3_bind_int64(q,1,key);
    int n=0;
    if (step(q)==SQLITE_ROW) {
        snprintf(out,WORD,"%s",sqlite3_column_text(q,0));
        n=sqlite3_column_int(q,1);
    }
    sqlite3_reset(q);
    return n;
}

static sqlite3_stmt *predictor(pulse *p) {
    return query(p->db,"SELECT word,n FROM transition WHERE ctx=? ORDER BY n DESC,tick DESC,word LIMIT 1",NULL,NULL,NULL);
}

void adapt_turn(pulse *p,const char *text) {
    profile s=load_profile(p);
    context_word previous[ORDERS]={0};
    char word[WORD],guess[WORD];
    sqlite3_stmt *read=predictor(p);
    sqlite3_stmt *add=query(p->db,"INSERT INTO transition VALUES(?,?,1,?) ON CONFLICT(ctx,word) "
        "DO UPDATE SET n=min(n+1,255),tick=excluded.tick",NULL,NULL,NULL);
    s.turns++;
    int seen=0;
    while (seen<128&&next_word(&text,word)) {
        guess[0]=0;
        for (int i=0;i<ORDERS;i++) {
            if (i<seen) {
                sqlite3_int64 key=fingerprint(previous,i+1);
                lookup(read,key,guess); /* Back off on a previously unseen longer context. */
                sqlite3_bind_int64(add,1,key);sqlite3_bind_text(add,2,word,-1,SQLITE_TRANSIENT);
                sqlite3_bind_int(add,3,s.turns);
                step(add);sqlite3_reset(add);
            }
            if (seen) s.reward[i]=.985*s.reward[i]+(strcmp(word,guess)==0);
        }
        if (seen) s.attempts++;
        shift(previous,word);seen++;
    }
    finish(read);sqlite3_finalize(add);
    if (s.attempts>=12) {
        int best=0;
        for (int i=1;i<ORDERS;i++) if (s.reward[i]-i*.5>s.reward[best]-best*.5) best=i;
        if (best+1!=s.depth&&s.reward[best]-best*.5>s.reward[s.depth-1]-(s.depth-1)*.5+.25) {
            s.depth=best+1;s.changes++;
        }
    }
    sqlite3_stmt *save=query(p->db,"UPDATE learner SET turns=?,attempts=?,one=?,two=?,three=?,depth=?,changes=? WHERE id=1",NULL,NULL,NULL);
    sqlite3_bind_int(save,1,s.turns);sqlite3_bind_int(save,2,s.attempts);
    for (int i=0;i<ORDERS;i++) sqlite3_bind_double(save,3+i,s.reward[i]);
    sqlite3_bind_int(save,6,s.depth);sqlite3_bind_int(save,7,s.changes);finish(save);
    sqlite3_stmt *size=query(p->db,"SELECT count(*) FROM transition",NULL,NULL,NULL);
    int count=step(size)==SQLITE_ROW?sqlite3_column_int(size,0):0;
    finish(size);
    if (count>CAPACITY) {
        sqlite3_stmt *drop=query(p->db,"DELETE FROM transition WHERE (ctx,word) IN "
            "(SELECT ctx,word FROM transition ORDER BY tick+n*2,ctx,word LIMIT ?)",NULL,NULL,NULL);
        sqlite3_bind_int(drop,1,count-CAPACITY);finish(drop);
    }
}

static void complete_word(pulse *p,const char *text) {
    profile s=load_profile(p);
    context_word prev[ORDERS]={0};
    char word[WORD],out[WORD]="";
    int seen=0,n=0;
    while (next_word(&text,word)) {shift(prev,word);seen++;}
    sqlite3_stmt *q=predictor(p);
    for (int d=s.depth;d>0;d--) if (seen>=d&&(n=lookup(q,fingerprint(prev,d),out))) break;
    finish(q);
    if (n) printf("Possible next word · %s · seen %d time(s)\n",out,n);
    else puts("No learned continuation here.");
}

void forget_patterns(pulse *p) {
    lm_forget(p);v4_forget(p);p->learn[0]=0;
    run(p->db,"DELETE FROM transition;UPDATE learner SET turns=0,attempts=0,one=0,two=0,three=0,depth=1,changes=0");
    p->history[0]=p->last_question[0]=0;
}

int adaptation(pulse *p,char *s) {
    if (!strcmp(s,"/learning")) {
        profile f=load_profile(p);
        sqlite3_stmt *q=query(p->db,"SELECT count(*) FROM transition",NULL,NULL,NULL);
        if (step(q)==SQLITE_ROW)
            printf("Personal model · %d turns · %d word predictions · %d edges · order %d · %d changes\n",
                   f.turns,f.attempts,sqlite3_column_int(q,0),f.depth,f.changes);
        finish(q);
        if (!v4_command(p,"/lm")) lm_command(p,"/lm");
        architecture();return 1;
    }
    if (!strcmp(s,"/model")) {
        puts(p->core?"Offline core only · no local generator selected or available":
             p->compact?"Pulse GRU · native C · local learning · no external model":
             "Pulse 4 Transformer · native C · local learning · no external model");
        architecture();return 1;
    }
    if (!strcmp(s,"/forget-patterns")) {forget_patterns(p);puts("Cleared personal word patterns.");return 1;}
    if (!strncmp(s,"/predict ",9)) {complete_word(p,s+9);return 1;}
    if (!strcmp(s,"/shorter")||!strcmp(s,"/longer")||!strcmp(s,"/normal")) {
        run(p->db,!strcmp(s,"/shorter")?"UPDATE learner SET style=-1":!strcmp(s,"/longer")?
            "UPDATE learner SET style=1":"UPDATE learner SET style=0");
        puts("Updated reply length preference.");return 1;
    }
    if (!strncmp(s,"/correct ",9)) {
        const char *answer=trim(s+9);
        if (!*p->last_question||!*answer||strlen(answer)>512) {
            puts("Ask a question first, then use /correct ANSWER (up to 512 bytes).");return 1;
        }
        sqlite3_stmt *q=query(p->db,"INSERT INTO correction(question,answer) VALUES(?,?) "
            "ON CONFLICT(question) DO UPDATE SET answer=excluded.answer",p->last_question,answer,NULL);
        finish(q);
        lm_train(p,p->last_question,answer);
        v4_train(p,p->last_question,answer);
        p->history[0]=0;p->history_tokens=0;
        puts("I'll use your correction for this question. See /corrections.");return 1;
    }
    if (!strcmp(s,"/corrections")) {
        sqlite3_stmt *q=query(p->db,"SELECT id,question,answer FROM correction ORDER BY id DESC",NULL,NULL,NULL);
        while (step(q)==SQLITE_ROW) printf("#%lld  %s → %s\n",sqlite3_column_int64(q,0),sqlite3_column_text(q,1),sqlite3_column_text(q,2));
        finish(q);return 1;
    }
    if (!strncmp(s,"/forget-correction ",19)) {
        sqlite3_stmt *q=query(p->db,"DELETE FROM correction WHERE id=?",trim(s+19),NULL,NULL);
        finish(q);
        if (sqlite3_changes(p->db)) {lm_forget(p);v4_forget(p);puts("Correction removed. Reset personal GRU and Transformer.");}
        else puts("Unknown correction.");
        p->history[0]=p->last_question[0]=0;return 1;
    }
    return 0;
}

int corrected(pulse *p,const char *s) {
    snprintf(p->last_question,sizeof p->last_question,"%s",s);
    sqlite3_stmt *q=query(p->db,"SELECT id,answer FROM correction WHERE question=?",s,NULL,NULL);
    int found=step(q)==SQLITE_ROW;
    if (found) {
        clean_print((const char *)sqlite3_column_text(q,1));puts("");
        snprintf(p->evidence,sizeof p->evidence,"Your correction #%lld.",sqlite3_column_int64(q,0));
    }
    finish(q);return found;
}

void conversation_context(pulse *p,char *out,size_t cap) {
    profile f=load_profile(p);
    p->brief=f.style;
    *out=0;
    /* Only stable profile fields and facts relevant to this question enter the prompt. */
    char terms[READ_WORDS][READ_TOKEN];
    int count=read_terms(p->pending,terms);
    sqlite3_stmt *graph=query(p->db,
        "SELECT subject,rel,object,polarity FROM fact WHERE instr(lower(?1),lower(subject))>0 "
        "ORDER BY id DESC LIMIT 4",p->pending,NULL,NULL);
    while (step(graph)==SQLITE_ROW) {
        const char *subject=(const char *)sqlite3_column_text(graph,0);
        const char *rel=(const char *)sqlite3_column_text(graph,1);
        const char *object=(const char *)sqlite3_column_text(graph,2);
        if (mc_sensitive(subject)||mc_sensitive(object)) continue;
        int positive=sqlite3_column_int(graph,3)>0;
        const char *verb=!strcmp(rel,"can")?(positive?"can":"cannot"):(positive?"is":"is not");
        if (strlen(out)+strlen(subject)+strlen(object)+12<cap)
            snprintf(out+strlen(out),cap-strlen(out),"%s %s %s\n",subject,verb,object);
    }
    finish(graph);
    for (int i=0;i<MC_SLOTS;i++) {
        const mc_item *it=&p->memory.items[i];
        if (!it->kind||it->kind==MC_GAP||mc_sensitive(it->key)||mc_sensitive(it->value)) continue;
        int include=!strncasecmp(it->key,"my ",3);
        for (int j=0;j<count&&!include;j++) if (strlen(terms[j])>=3) {
            size_t size=strlen(terms[j]);
            for (const char *c=it->key;*c;c++) if (!strncasecmp(c,terms[j],size)) {include=1;break;}
        }
        if (include&&strlen(out)+strlen(it->key)+strlen(it->value)+6<cap)
            snprintf(out+strlen(out),cap-strlen(out),"%s = %s\n",it->key,it->value);
    }
}
