#define _POSIX_C_SOURCE 200809L
#include "gru.h"
#include "v4.h"
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
#include <time.h>

static void fatal(sqlite3 *db) {
    fprintf(stderr,"Pulse storage error · %s\n",sqlite3_errmsg(db));exit(1);
}
void run(sqlite3 *db,const char *sql) {
    if (sqlite3_exec(db,sql,NULL,NULL,NULL)!=SQLITE_OK) fatal(db);
}
sqlite3_stmt *query(sqlite3 *db,const char *sql,const char *a,const char *b,const char *c) {
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)!=SQLITE_OK) fatal(db);
    const char *args[]={a,b,c};
    for (int i=0;i<3;i++) if (args[i] && sqlite3_bind_text(q,i+1,args[i],-1,SQLITE_TRANSIENT)!=SQLITE_OK) fatal(db);
    return q;
}
int step(sqlite3_stmt *q) {
    int status=sqlite3_step(q);
    if (status!=SQLITE_ROW && status!=SQLITE_DONE) fatal(sqlite3_db_handle(q));
    return status;
}
void finish(sqlite3_stmt *q) {
    if (!sqlite3_stmt_readonly(q) && sqlite3_column_count(q)==0) while (step(q)==SQLITE_ROW) {}
    sqlite3 *db=sqlite3_db_handle(q);
    if (sqlite3_finalize(q)!=SQLITE_OK) fatal(db);
}
char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    size_t n=strlen(s);
    while (n && isspace((unsigned char)s[n-1])) s[--n]=0;
    return s;
}
void clean_print(const char *s) {
    if (s) for (;*s;s++) putchar((unsigned char)*s<32||*s==127?' ':(unsigned char)*s);
}

static void initialize(pulse *p) {
    const char *home=getenv("HOME"),*custom=getenv("PULSE_HOME");
    char path[1200]=":memory:";
    umask(0077);
    if (!p->temporary) {
        if (!home&&!custom) {fputs("Set HOME or PULSE_HOME.\n",stderr);exit(1);}
        int n=custom?snprintf(p->dir,sizeof p->dir,"%s",custom):snprintf(p->dir,sizeof p->dir,"%s/.pulse-v2",home);
        struct stat st;
        if (n<1||n>=(int)sizeof p->dir||(mkdir(p->dir,0700)&&errno!=EEXIST)||
          lstat(p->dir,&st)||!S_ISDIR(st.st_mode)||st.st_uid!=getuid()||(st.st_mode&0077)) {
            fputs("Use an owner-only Pulse data directory (mode 0700).\n",stderr);exit(1);
        }
        snprintf(path,sizeof path,"%s/memory.db",p->dir);
    }
    if (sqlite3_libversion_number()<3038000) {fputs("SQLite 3.38 or later required.\n",stderr);exit(1);}
    if (sqlite3_open_v2(path,&p->db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|SQLITE_OPEN_NOFOLLOW,NULL)!=SQLITE_OK) fatal(p->db);
    /* Generation and adaptation share a transaction. Leave concurrent clients
       time to finish a long reply on a CPU. */
    sqlite3_busy_timeout(p->db,60000);
    run(p->db,"PRAGMA trusted_schema=OFF;PRAGMA foreign_keys=ON;PRAGMA cache_size=-384;"
        "CREATE TABLE IF NOT EXISTS chat(id INTEGER PRIMARY KEY,data BLOB);"
        "CREATE TABLE IF NOT EXISTS fact(id INTEGER PRIMARY KEY AUTOINCREMENT,subject TEXT COLLATE NOCASE,rel TEXT,object TEXT COLLATE NOCASE,"
        "polarity INTEGER,seen INTEGER DEFAULT 1,reviews INTEGER DEFAULT 0,due INTEGER DEFAULT 0,UNIQUE(subject,rel,object,polarity));"
        "CREATE TABLE IF NOT EXISTS task(name TEXT PRIMARY KEY COLLATE NOCASE,done INTEGER DEFAULT 0,active INTEGER DEFAULT 0);"
        "CREATE TABLE IF NOT EXISTS dependency(goal TEXT COLLATE NOCASE REFERENCES task(name),need TEXT COLLATE NOCASE REFERENCES task(name),UNIQUE(goal,need));"
        "CREATE TABLE IF NOT EXISTS label(kind INTEGER,name TEXT,model BLOB,UNIQUE(kind,name));"
        "CREATE INDEX IF NOT EXISTS due ON fact(due);"
        "CREATE VIEW IF NOT EXISTS patterns AS SELECT a.object AS category,b.object AS ability,"
        "count(DISTINCT CASE WHEN b.polarity=1 THEN a.subject END) AS support,"
        "count(DISTINCT CASE WHEN b.polarity=-1 THEN a.subject END) AS exceptions "
        "FROM fact a JOIN fact b ON a.subject=b.subject WHERE a.rel='is' AND a.polarity=1 AND b.rel='can' "
        "AND NOT EXISTS(SELECT 1 FROM fact c WHERE c.subject=a.subject AND c.rel='is' AND c.object=a.object AND c.polarity=-1) "
        "GROUP BY a.object,b.object HAVING support>=2;");
    adapt_init(p);lm_init(p);v4_init(p);
    reason(p,"/auto-review",0);
}
static void load_chat(pulse *p) {
    sqlite3_stmt *q=query(p->db,"SELECT data FROM chat WHERE id=1",NULL,NULL,NULL);
    if (step(q)==SQLITE_ROW) {
        mc_session s=p->session;
        if (!mc_import(&p->memory,&p->session,sqlite3_column_blob(q,0),(unsigned)sqlite3_column_bytes(q,0))) {
            fputs("Unrecognized chat state. Original kept.\n",stderr);exit(1);
        }
        p->session=s;
    }
    finish(q);
}
static void save_chat(pulse *p) {
    uint8_t buf[MC_BYTES];
    if (!mc_export(&p->memory,buf,sizeof buf)) {fputs("Cannot encode memory.\n",stderr);exit(1);}
    sqlite3_stmt *q=query(p->db,"INSERT OR REPLACE INTO chat VALUES(1,?1)",NULL,NULL,NULL);
    sqlite3_bind_blob(q,1,buf,sizeof buf,SQLITE_TRANSIENT);finish(q);
}
static void help(void) {
    puts("Pulse 4 · offline terminal\n"
    "  Questions use local evidence. /generate and /complete sample unverified text.\n"
    "  Remember: NOTE   /memory   /facts   /why\n"
    "  Pip is a robin. A robin is a bird. A bird can fly.\n"
    "  Can Pip fly?     Why?      /facts    /patterns    /forget ID\n"
    "  /focus           /memory   /review   /ask         /new     /quit\n"
    "  /goal publish    /needs publish <- test    /done test    /next    /goals\n"
    "  /search topic    /quran 2:153    /quran patience    /device\n"
    "  /read QUESTION | PASSAGE         /wiki QUESTION\n"
    "  /think Is Ada taller than Leo? | Ada is taller than Jo. Jo is taller than Leo.\n"
    "  /series 1 2 4 8  /bits 0101      /code TEXT         /text TEXT\n"
    "  /inspect FILE    /bytes FILE     /rgb FILE          /labels\n"
    "  /teach LABEL /inspect FILE       /teach LABEL /bits 0101    /unlabel ID\n"
    "  /lm   /score TEXT   /complete PREFIX   /tokens TEXT   /probe\n"
    "  /generate REQUEST   /solve REQUEST   /model    /learning    /predict WORDS    /reflect\n"
    "  /shorter    /normal    /longer    /correct ANSWER    /corrections\n"
    "  /forget-correction ID   /forget-patterns   /reader base   /reader evolved\n"
    "  /forget-chat ID  /status   /help\n"
    "Flags: --temporary (unsaved), --core (no neural updates or generation), --compact (GRU), --evolved (experimental reader), --bench.");
}
static void reflect(pulse *p) {
    sqlite3_stmt *q=query(p->db,
        "SELECT a.id,b.id FROM fact a JOIN fact b ON a.subject=b.subject AND a.rel=b.rel "
        "AND a.object=b.object AND a.polarity<>b.polarity AND a.id<b.id ORDER BY a.id LIMIT 1",NULL,NULL,NULL);
    if (step(q)==SQLITE_ROW) {
        printf("I found a contradiction. Check observations #%lld and #%lld in /facts.\n",
               sqlite3_column_int64(q,0),sqlite3_column_int64(q,1));
        finish(q);return;
    }
    finish(q);
    q=query(p->db,"SELECT 1 FROM task WHERE active=1 AND done=0",NULL,NULL,NULL);
    int goal=step(q)==SQLITE_ROW;
    finish(q);
    if (goal) {plan(p,"/next");return;}
    q=query(p->db,"SELECT 1 FROM patterns LIMIT 1",NULL,NULL,NULL);
    int pattern=step(q)==SQLITE_ROW;
    finish(q);
    if (pattern) {reason(p,"/ask",0);return;}
    load_chat(p);
    for (int i=0;i<MC_SLOTS;i++) {
        const mc_item *it=&p->memory.items[i];
        if (it->kind==MC_GAP) {
            printf("What should I know about %s? Teach me with Teach %s = answer.\n",it->key,it->key);
            return;
        }
    }
    for (int i=0;i<MC_SLOTS;i++) {
        const mc_item *it=&p->memory.items[i];
        if (it->kind&&(!strcmp(it->key,"my project")||!strcmp(it->key,"my goal"))) {
            if (generation_available(p))
                strcpy(p->pending,"Suggest one useful next experiment for my stated project or goal. Say how to check success.");
            else printf("What is one measurable result you want for %s? Use /goal to track it.\n",it->value);
            return;
        }
    }
    puts("Tell me a goal or teach me a few examples so I can suggest a next step.");
}

static void turn(pulse *p,char *line) {
    char *s=trim(line);
    if (!*s) return;
    if (strcasecmp(s,"yes")&&strcasecmp(s,"no")&&strcasecmp(s,"why")&&strcasecmp(s,"why?")&&strcmp(s,"/why"))
        p->pending_subject[0]=0;
    for (const char *c=s;*c;c++) if ((unsigned char)*c<32||*c==127) {puts("Control characters rejected.");return;}
    const char *body=s;
    if (!strncmp(body,"/generate ",10)) body+=10;
    else if (!strncmp(body,"/solve ",7)) body+=7;
    else if (!strncmp(body,"/correct ",9)) body+=9;
    while (*body==' ') body++;
    if (mc_sensitive(s)||!strncasecmp(body,"don't remember ",15)||!strncasecmp(body,"do not remember ",16)
            ||!strncasecmp(body,"don’t remember ",strlen("don’t remember "))) {
        p->last_question[0]=0;
        puts("Skipped sensitive input.");return;
    }
    if (strcmp(s,"/why")&&strcasecmp(s,"why")&&strcasecmp(s,"why?")) p->evidence[0]=0;
    if (!strcmp(s,"/help")) {help();return;}
    if (!strcmp(s,"/new")) {
        p->last_question[0]=p->history[0]=p->chat_topic[0]=0;p->history_tokens=0;
        mc_new(&p->session);memset(p->focus,0,sizeof p->focus);p->evidence[0]=0;
        puts("New context. Saved memories kept.");return;
    }
    if (v4_command(p,s)||lm_command(p,s)||adaptation(p,s)) return;
    if (!strncmp(s,"/complete ",10)) {
        if (!generation_available(p)) {puts("Generation disabled.");return;}
        p->literal=1;strcpy(p->pending,s+10);return;
    }
    if (!strcmp(s,"/reflect")) {reflect(p);return;}
    if (!strcmp(s,"/reader base")||!strcmp(s,"/reader evolved")) {
        select_architecture(!strcmp(s,"/reader evolved"));architecture();return;
    }
    if (!strcmp(s,"/status")) {
        sqlite3_stmt *q=query(p->db,"SELECT (SELECT count(*) FROM fact),(SELECT count(*) FROM label),(SELECT count(*) FROM task WHERE done=0)",NULL,NULL,NULL);
        if (step(q)==SQLITE_ROW) printf("Pulse %s · %s · %d facts · %d labels · %d unfinished tasks\n",TERM_VERSION,
            p->temporary?"temporary":"local memory",sqlite3_column_int(q,0),sqlite3_column_int(q,1),sqlite3_column_int(q,2));
        finish(q);return;
    }
    if (!strcmp(s,"/focus")) {
        for (int i=0;i<4;i++) if (p->focus[i][0]) printf("%d  %s\n",i+1,p->focus[i]);
        return;
    }
    if (!strcmp(s,"/patterns")) {
        sqlite3_stmt *q=query(p->db,"SELECT category,ability,support,exceptions FROM patterns ORDER BY support DESC LIMIT 20",NULL,NULL,NULL);
        int found=0;
        while (step(q)==SQLITE_ROW) {
            printf("Hypothesis · %s can %s · %d supporting examples · %d exceptions\n",sqlite3_column_text(q,0),
                sqlite3_column_text(q,1),sqlite3_column_int(q,2),sqlite3_column_int(q,3));found++;
        }
        if (!found) puts("I need two distinct members of a class that share an ability.");
        finish(q);return;
    }
    if (!strncmp(s,"/search ",8)) {archive(p,trim(s+8),1);return;}
    if (!strncmp(s,"/quran ",7)) {scripture(p,trim(s+7));return;}
    if (!strncmp(s,"/think ",7)) {compare(p,s+7);return;}
    if (reading(p,s,0)) return;
    if (!strncasecmp(s,"explain ",8)&&isdigit((unsigned char)s[8])&&strchr(s+8,':')) {scripture(p,trim(s+8));return;}
    if (inspect(p,s)||plan(p,s)) return;
    p->review=!strncmp(s,"/solve ",7);
    p->raw=!strncmp(s,"/generate ",10);
    int explicit_request=p->review||p->raw;
    if (explicit_request) {
        s=trim(s+(p->review?7:10));
        if (!*s) {puts("Use /generate REQUEST");return;}
    }
    int chat=*s!='/'||explicit_request;
    int why=!strcasecmp(s,"why")||!strcasecmp(s,"why?");
    if (chat&&!explicit_request&&strlen(s)>=MC_INPUT&&!generation_available(p)) {
        puts("Use up to 383 bytes for core chat.");return;
    }
    if (p->raw&&!generation_available(p)) {
        puts("Generation disabled. Use /model to check the active engine.");return;
    }
    if (chat&&!why&&(explicit_request||strncasecmp(s,"forget ",7))) {
        strcpy(p->learn,s);adapt_turn(p,s);
        if (corrected(p,s)) return;
    }
    load_chat(p);
    if (p->raw) {strcpy(p->pending,s);return;}
    if (chat) {
        if (inline_question(p,s)) {p->chat_topic[0]=0;return;}
        char prompt[LINE];
        enum chat_intent intent=conversation(p,s,prompt);
        if (intent==REPLIED) return;
        int teach=intent==TEACH;
        if (!teach && strcmp(s,prompt) && inline_question(p,prompt)) return;
        /* Only original top-level slash commands may run as commands. */
        if (prompt[0]!='/' && (explain_relation(p,prompt)||reason(p,prompt,teach))) return;
        mc_reply reply;
        if (strlen(prompt)<MC_INPUT && (teach?
                mc_chat(&p->memory,&p->session,prompt,&reply):
                mc_ask(&p->memory,&p->session,prompt,&reply))) {
            if (reply.type==MC_FORGOT) forget_patterns(p);
            if (teach && (reply.changes||reply.type==MC_FORGOT)) save_chat(p);
            if (reply.type!=MC_UNKNOWN && !(reply.type==MC_TALK&&strstr(reply.text,"not sure"))) {
                if (reply.type==MC_INFER) fputs("Pattern from your examples · ",stdout);
                puts(reply.text);
                if (reply.type==MC_CALC||reply.type==MC_RECALL||reply.type==MC_REASON)
                    strcpy(p->evidence,reply.type==MC_CALC?"Checked with the native calculator.":"I used your saved notes.");
                return;
            }
        }
        p->session.pending=0;
        if (generation_available(p)) strcpy(p->pending,s);
        else if (!reading(p,s,1)) {
            puts("I don't know that yet. Can you share more context?");
            strcpy(p->evidence,"No supported answer in local memory.");
        }
        return;
    }
    if (reason(p,s,0)) return;
    if (!strcmp(s,"/memory")) {
        int count=0;
        for (int i=0;i<MC_SLOTS;i++) if (p->memory.items[i].kind) {
            printf("#%d  %s → %s\n",i,p->memory.items[i].key,p->memory.items[i].kind==MC_GAP?"?":p->memory.items[i].value);
            count++;
        }
        if (!count) puts("No saved chat memories.");
        return;
    }
    if (!strncmp(s,"/forget-chat ",13)) {
        char *end;
        long id=strtol(s+13,&end,10);
        if (*end||id<0||id>=MC_SLOTS||!mc_remove(&p->memory,&p->session,(int)id)) puts("Unknown memory slot.");
        else {save_chat(p);forget_patterns(p);puts("Removed. Cleared personal word patterns.");}
        return;
    }
    puts("Unknown command. See /help.");
}
int benchmark(void) {
    mc_memory m={0};mc_session session={0};mc_reply r;
    mc_chat(&m,&session,"Pip is a bird. A bird can fly.",&r);
    const int n=20000;
    clock_t start=clock();
    int correct=0;
    for (int i=0;i<n;i++) {
        mc_chat(&m,&session,"What can Pip do?",&r);
        if (strstr(r.text,"fly")) correct++;
    }
    double elapsed=(double)(clock()-start)/CLOCKS_PER_SEC;
    printf("Native chat rule · %d/%d matched · %.2f microseconds per turn CPU time · excludes storage and terminal I/O\n",
        correct,n,elapsed*1e6/n);
    return correct!=n;
}
static int process(pulse *p,char *s) {
    if (!strcmp(s,"/quit")||!strcmp(s,"/exit")) return 0;
    p->raw=p->literal=p->review=0;p->learn[0]=0;
    run(p->db,"BEGIN IMMEDIATE");
    /* Recovery must work even if a stored learner fails its checksum. */
    if (strcmp(s,"/forget-patterns")) {lm_load(p);v4_load(p);}
    turn(p,s);
    if (*p->pending) {
        if (!p->literal&&!p->raw&&strchr(p->pending,'?')) reading(p,p->pending,2);
        generate_reply(p);
        p->excerpt[0]=p->citation[0]=0;
    }
    if (p->learn[0]) {
        lm_train(p,p->learn,NULL);
        v4_train(p,p->learn,NULL);
    }
    run(p->db,"COMMIT");
    return 1;
}
int main(int argc,char **argv) {
    pulse p={0};
    int i=1;
    if (argc>1 && !strcmp(argv[1],"--version")) {puts("Pulse " TERM_VERSION);return 0;}
    if (argc>1 && !strcmp(argv[1],"--help")) {help();return 0;}
    if (argc>1 && !strcmp(argv[1],"--bench")) return benchmark();
    if (argc>1 && !strcmp(argv[1],"--device")) {device();return 0;}
    while (i<argc) {
        if (!strcmp(argv[i],"--temporary")) p.temporary=1;
        else if (!strcmp(argv[i],"--compact")) p.compact=1;
        else if (!strcmp(argv[i],"--core")) p.core=1;
        else if (!strcmp(argv[i],"--evolved")) select_architecture(1);
        else break;
        i++;
    }
    char line[LINE]={0};
    if (i<argc && !strncmp(argv[i],"--",2)) {help();return 2;}
    initialize(&p);
    if (i<argc) {
        for (;i<argc;i++) {
            if (strlen(argv[i])+strlen(line)+2>sizeof line) {fputs("Input too long.\n",stderr);return 2;}
            if (*line) strcat(line," ");
            strcat(line,argv[i]);
        }
        process(&p,line);
    } else {
        int tty=p.tty=isatty(0);
        if (tty) {
            printf("Pulse %s · %s · /help for commands · /quit to exit\n",TERM_VERSION,p.temporary?"temporary":"offline terminal");
            puts(p.core?"Offline core ready.":p.compact?"Pulse GRU · compact mode.":
                 "Pulse Transformer · local learning · /generate for experimental text.");
            sqlite3_stmt *goal=query(p.db,"SELECT 1 FROM task WHERE active=1 AND done=0",NULL,NULL,NULL);
            if (step(goal)==SQLITE_ROW) plan(&p,"/next");
            else puts("Hi! What would you like to talk about?");
            finish(goal);
        }
        while (1) {
            if (tty) {fputs("\nYou › ",stdout);fflush(stdout);}
            if (!fgets(line,sizeof line,stdin)) break;
            if (!strchr(line,'\n')&&!feof(stdin)) {
                int c;while ((c=getchar())!='\n'&&c!=EOF) {}
                puts("Input too long.");continue;
            }
            line[strcspn(line,"\r\n")]=0;
            if (!process(&p,trim(line))) break;
        }
    }
    sqlite3_close(p.db);
    return ferror(stdin)?1:0;
}
