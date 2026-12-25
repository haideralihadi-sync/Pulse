#include "pulse.h"

static int next_action(pulse *p,char path[][TOPIC],int depth,int *visited) {
    if (++*visited>NODES) {puts("Plan too large. Split the goal.");return -1;}
    const char *name=path[depth];
    sqlite3_stmt *q=query(p->db,"SELECT done FROM task WHERE name=?",name,NULL,NULL);
    int done=step(q)==SQLITE_ROW&&sqlite3_column_int(q,0);
    finish(q);
    if (done) return 0;
    q=query(p->db,"SELECT need FROM dependency WHERE goal=? ORDER BY rowid",name,NULL,NULL);
    while (step(q)==SQLITE_ROW) {
        const char *child=(const char *)sqlite3_column_text(q,0);
        if (depth==DEPTH||strlen(child)>=TOPIC) {puts("Plan too deep. Split the goal.");finish(q);return -1;}
        strcpy(path[depth+1],child);
        int r=next_action(p,path,depth+1,visited);
        if (r) {finish(q);return r;}
    }
    finish(q);
    printf("Next · %s\n",name);
    for (int i=depth-1;i>=0;i--) printf("  needed for %s\n",path[i]);
    return 1;
}

int plan(pulse *p,char *s) {
    int goal=!strncmp(s,"/goal ",6),needs=!strncmp(s,"/needs ",7),done=!strncmp(s,"/done ",6);
    if (!goal&&!needs&&!done&&strcmp(s,"/next")&&strcmp(s,"/goals")) return 0;
    if (goal||needs||done) {
        char *a=trim(s+(needs?7:6)),*b=NULL;
        if (needs) {
            b=strstr(a," <- ");
            if (!b) {puts("Use /needs goal <- prerequisite");return 1;}
            *b=0;b=trim(b+4);a=trim(a);
        }
        if (!*a||strlen(a)>=TOPIC||(b&&(!*b||strlen(b)>=TOPIC))) {puts("Use names of 1–79 bytes.");return 1;}
        if (done) {
            finish(query(p->db,"UPDATE task SET done=1 WHERE name=? AND NOT EXISTS "
              "(SELECT 1 FROM dependency d JOIN task t ON t.name=d.need WHERE d.goal=task.name AND t.done=0)",a,NULL,NULL));
            if (!sqlite3_changes(p->db)) {puts("Unknown task or unfinished prerequisite.");return 1;}
            printf("Completed · %s\n",a);
        } else {
            if (needs) {
                sqlite3_stmt *q=query(p->db,"WITH RECURSIVE below(x) AS (VALUES(?) UNION SELECT need FROM dependency JOIN below ON goal=x) SELECT 1 FROM below WHERE x=? COLLATE NOCASE LIMIT 1",b,a,NULL);
                int cycle=step(q)==SQLITE_ROW;finish(q);
                if (cycle) {puts("Rejected a dependency cycle.");return 1;}
            }
            finish(query(p->db,"INSERT OR IGNORE INTO task(name) VALUES(?)",a,NULL,NULL));
            if (needs) {
                finish(query(p->db,"INSERT OR IGNORE INTO task(name) VALUES(?)",b,NULL,NULL));
                finish(query(p->db,"INSERT OR IGNORE INTO dependency VALUES(?,?)",a,b,NULL));
                finish(query(p->db,"WITH RECURSIVE above(x) AS (VALUES(?) UNION SELECT goal FROM dependency JOIN above ON need=x)"
                    " UPDATE task SET done=0 WHERE name IN above",a,NULL,NULL));
            }
            if (goal) {
                run(p->db,"UPDATE task SET active=0");
                finish(query(p->db,"UPDATE task SET active=1,done=0 WHERE name=?",a,NULL,NULL));
            }
        }
    }
    if (!strcmp(s,"/goals")) {
        sqlite3_stmt *q=query(p->db,"SELECT name,done,active FROM task ORDER BY rowid LIMIT 128",NULL,NULL,NULL);
        while (step(q)==SQLITE_ROW) printf("[%c] %s%s\n",sqlite3_column_int(q,1)?'x':' ',sqlite3_column_text(q,0),sqlite3_column_int(q,2)?" (focus)":"");
        finish(q);return 1;
    }
    char path[DEPTH+1][TOPIC]={{0}};
    sqlite3_stmt *q=query(p->db,"SELECT name FROM task WHERE active=1 LIMIT 1",NULL,NULL,NULL);
    if (step(q)==SQLITE_ROW) snprintf(path[0],TOPIC,"%s",sqlite3_column_text(q,0));
    finish(q);
    int visited=0;
    if (!path[0][0]) puts("Choose a goal with /goal NAME.");
    else if (!next_action(p,path,0,&visited)) puts("Goal complete.");
    return 1;
}
