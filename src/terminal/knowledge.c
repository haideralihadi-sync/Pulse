#include "pulse.h"

static sqlite3 *reader(const char *path) {
    sqlite3 *db=NULL;
    if (sqlite3_open_v2(path,&db,SQLITE_OPEN_READONLY,NULL)!=SQLITE_OK) {
        sqlite3_close(db);return NULL;
    }
    sqlite3_busy_timeout(db,1500);
    return db;
}
int scripture(pulse *p,const char *s) {
    char path[1200];
    snprintf(path,sizeof path,"%s/study.db",p->dir);
    sqlite3 *db=p->temporary?NULL:reader(path);
    if (!db) {puts("Study pack unavailable. Install with make terminal-study outside temporary mode.");return 1;}
    int ref=strchr(s,':')!=NULL;
    sqlite3_stmt *q=query(db,ref?"SELECT ref,ar,en FROM verse WHERE ref=?":
        "SELECT ref,ar,en FROM verse WHERE instr(lower(en),lower(?1)) OR instr(ar,?1) LIMIT 6",s,NULL,NULL);
    int count=0;
    while (step(q)==SQLITE_ROW) {
        printf("%s  ",sqlite3_column_text(q,0));clean_print((const char*)sqlite3_column_text(q,1));
        printf("\nPickthall · ");clean_print((const char*)sqlite3_column_text(q,2));puts("");
        count++;
    }
    finish(q);
    if (!count) puts("No exact reference or phrase found. Try /quran 2:153.");
    else puts("Arabic source · Tanzil via Quranic Arabic Corpus · https://tanzil.net");
    sqlite3_close(db);
    return 1;
}

int archive(pulse *p,const char *s,int explicit_request) {
    char path[1600],terms[12][48],match[720]="";
    const char *home=getenv("HOME"),*src=getenv("PULSE_ARCHIVE");
    if (src) snprintf(path,sizeof path,"%s",src);
    else snprintf(path,sizeof path,"%s/Library/Application Support/Pulse/library.sqlite3",home?home:"");
    sqlite3 *db=p->temporary?NULL:reader(path);
    if (!db) {if (explicit_request) puts("Local research archive unavailable.");return 0;}
    int n=0;
    while (*s && n<12) {
        while (*s && !isalnum((unsigned char)*s)) s++;
        unsigned len=0;
        while (isalnum((unsigned char)*s)) {
            if (len<47) terms[n][len++]=(char)tolower((unsigned char)*s);
            s++;
        }
        if (len<2) continue;
        terms[n][len]=0;
        char check[56];
        snprintf(check,sizeof check," %s ",terms[n]);
        if (strstr(" what is are who where when how why do does can the of for from to which by an into me tell about ",check)) continue;
        int j=0;
        while (j<n && strcmp(terms[j],terms[n])) j++;
        if (j<n) continue;
        if (n) strcat(match," OR ");
        strcat(match,"\"");strcat(match,terms[n++]);strcat(match,"\"");
    }
    sqlite3_stmt *q=NULL;
    const char *sql="SELECT h.term,json_extract(h.item,'$.sources[0].text'),json_extract(h.item,'$.sources[0].url'),"
        " lower(w.excerpt) FROM words AS w JOIN history h ON w.rowid=h.id WHERE words MATCH ? ORDER BY bm25(words,8,3,1) LIMIT 12";
    if (!n||sqlite3_prepare_v2(db,sql,-1,&q,NULL)!=SQLITE_OK) {
        if (explicit_request) puts("No indexed terms or archive unavailable.");
        sqlite3_finalize(q);sqlite3_close(db);return 0;
    }
    sqlite3_bind_text(q,1,match,-1,SQLITE_TRANSIENT);
    char title[256]="",excerpt[1600]="",url[600]="";
    int best=0;
    while (sqlite3_step(q)==SQLITE_ROW) {
        const char *body=(const char*)sqlite3_column_text(q,3);
        if (!body||!sqlite3_column_text(q,1)||!sqlite3_column_text(q,2)||!sqlite3_column_text(q,0)) continue;
        int score=0;
        const char *name=(const char*)sqlite3_column_text(q,0);
        for (int j=0;j<n;j++) {
            size_t len=strlen(terms[j]);
            if (len>4 && terms[j][len-1]=='s' && terms[j][len-2]!='i' && terms[j][len-2]!='s') terms[j][len-1]=0;
            if (strstr(body,terms[j])||strstr(name,terms[j])) score++;
        }
        if (score<=best) continue;
        best=score;
        snprintf(title,sizeof title,"%s",name);
        snprintf(excerpt,sizeof excerpt,"%s",sqlite3_column_text(q,1));
        snprintf(url,sizeof url,"%s",sqlite3_column_text(q,2));
    }
    sqlite3_finalize(q);sqlite3_close(db);
    if (!best || (!explicit_request && best*3<n*2)) {
        if (explicit_request) puts("No local match.");
        return 0;
    }
    printf("Local research · ");clean_print(title);puts(" · unverified");
    clean_print(excerpt);puts("");clean_print(url);puts("");
    return 1;
}
