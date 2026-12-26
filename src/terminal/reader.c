/* Rank an extract from the user's passage or from the optional public index. */
#include "pulse.h"
#include "reading.h"

static void explain(pulse *p,const reading_result *r,int keep) {
    static const char *const route[]={"none","date","quantity","person or place","cause","general"};
    if (!r->matched) {
        snprintf(p->evidence,sizeof p->evidence,"No matching content terms across %d candidate sentences.",r->count);
        return;
    }
    snprintf(p->evidence,sizeof p->evidence,
        "Reader · %s specialist · %d of %d sentences matched\n"
        "Verifier score %.3f · cutoff %.3f · %s. Scores are not probabilities.",
        route[r->route],r->matched,r->count,r->confidence,r->threshold,keep?"returned":"abstained");
}

static int read_passage(pulse *p,char *q) {
    char *body=strchr(q,'|');
    if (!body) {puts("Use /read QUESTION | PASSAGE");return 1;}
    *body++=0;
    reading_result r;
    int keep=rank_passage(trim(q),body,&r,0);
    explain(p,&r,keep);
    if (!keep) {
        puts("I couldn't find enough support in this passage.");return 1;
    }
    body[r.end]=0;
    printf("Possible evidence · your passage\n");clean_print(body+r.start);puts("");
    return 1;
}

static int search_book(pulse *p,const char *question,int automatic) {
    if (p->temporary) return 0;
    char terms[READ_WORDS][READ_TOKEN],match[READ_WORDS*(READ_TOKEN+8)]="";
    int n=read_terms(question,terms);
    if (!n||(automatic&&n<2)) return 0;
    for (int i=0;i<n;i++) {
        if (i) strcat(match," OR ");
        strcat(match,"\"");strcat(match,terms[i]);strcat(match,"\"");
    }
    char path[1200];
    snprintf(path,sizeof path,"%s/reader.db",p->dir);
    sqlite3 *db=NULL;
    sqlite3_stmt *stmt=NULL;
    const char *sql="SELECT title,body,paragraph FROM passages WHERE passages MATCH ? "
                    "ORDER BY bm25(passages,3,1,0) LIMIT 20";
    if (sqlite3_open_v2(path,&db,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW,NULL)!=SQLITE_OK||
            sqlite3_prepare_v2(db,sql,-1,&stmt,NULL)!=SQLITE_OK) {
        sqlite3_close(db);return 0;
    }
    sqlite3_bind_text(stmt,1,match,-1,SQLITE_TRANSIENT);
    float best=-100;
    char excerpt[4096]="",title[300]="";
    int paragraph=0;
    while (sqlite3_step(stmt)==SQLITE_ROW) {
        const char *body=(const char*)sqlite3_column_text(stmt,1);
        const char *name=(const char*)sqlite3_column_text(stmt,0);
        if (!name||!body||sqlite3_column_bytes(stmt,1)>65536) continue;
        reading_result r;
        if (!rank_passage(question,body,&r,automatic?2:1)||r.confidence<=best||
                r.end-r.start>=(int)sizeof excerpt) continue;
        memcpy(excerpt,body+r.start,(size_t)(r.end-r.start));excerpt[r.end-r.start]=0;
        snprintf(title,sizeof title,"%s",name);
        paragraph=sqlite3_column_int(stmt,2);
        best=r.confidence;
        explain(p,&r,1);
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    if (!*excerpt) return 0;
    if (automatic==2) {
        if (strlen(excerpt)>=sizeof p->excerpt) return 0;
        strcpy(p->excerpt,excerpt);
        snprintf(p->citation,sizeof p->citation,"Wikipedia via SQuAD · %s · paragraph %d",title,paragraph);
        return 1;
    }
    printf("Related excerpt · Wikipedia via SQuAD 2.0 · ");clean_print(title);
    printf(" · paragraph %d\n",paragraph);
    clean_print(excerpt);puts("");
    printf("Historical snapshot · https://en.wikipedia.org/wiki/");clean_print(title);puts("");
    return 1;
}

int reading(pulse *p,char *line,int automatic) {
    if (automatic) return strchr(line,'?')&&search_book(p,line,automatic);
    if (!strncmp(line,"/read ",6)) return read_passage(p,line+6);
    if (!strncmp(line,"/wiki ",6)) {
        if (!search_book(p,line+6,0))
            puts("No strong local match. Use /read with a passage or check the optional index outside temporary mode.");
        return 1;
    }
    return 0;
}
