/* Shared by the training extractor and the offline terminal. Offsets are UTF-8 bytes. */
#include "reading.h"
#include <string.h>
/* Python loads this library in different locales. Use the same English
   token boundaries in Colab and in a native terminal. */
static int upper(unsigned char c) {return c>='A'&&c<='Z';}
static int alpha(unsigned char c) {return upper(c)||(c>='a'&&c<='z');}
static int digit(unsigned char c) {return c>='0'&&c<='9';}
static int alnum(unsigned char c) {return alpha(c)||digit(c);}
static int space(unsigned char c) {return c==' '||(c>=9&&c<=13);}

static int token(const char **cursor,const char *end,char *word) {
    const char *p=*cursor;
    while (p<end&&!alnum(*p)) p++;
    if (p==end) return 0;
    int n=0;
    while (p<end&&alnum(*p)) {
        if (n<READ_TOKEN-1) word[n++]=upper(*p)?(char)(*p+'a'-'A'):*p;
        p++;
    }
    word[n]=0;
    *cursor=p;
    return 1;
}

static int stop(const char *word) {
    static const char list[]=" what which where when by for who why whose whom with to from was were did does do are have has had is am would could can will this that then how the and as its his her they their of on at be in or an into many much during it ";
    char key[READ_TOKEN+2]=" ";
    strcat(key,word);strcat(key," ");
    return strlen(word)<2||strstr(list,key)!=NULL;
}

int read_terms(const char *q,char terms[READ_WORDS][READ_TOKEN]) {
    int n=0;
    const char *end=q+strlen(q);
    while (n<READ_WORDS&&token(&q,end,terms[n])) {
        if (stop(terms[n])) continue;
        int j=0;
        while (j<n&&strcmp(terms[j],terms[n])) j++;
        if (j==n) n++;
    }
    return n;
}

static int related(const char *a,const char *b) {
    size_t m=strlen(a),n=strlen(b),k=m<n?m:n;
    if (k<4) return 0;
    if (k>=6) k--;
    return m<=k+4&&n<=k+4&&!strncmp(a,b,k);
}

static const char *boundary(const char *s) {
    const char *p=s;
    while (*p) {
        char c=*p++;
        if (c!='.'&&c!='?'&&c!='!') continue;
        if (c=='.'&&p-s>=2&&alpha(p[-2])&&
            (p-s==2||space(p[-3])||p[-3]=='.')) continue;
        if (c=='.'&&p-s>=3&&(!strncmp(p-3,"Dr.",3)||!strncmp(p-3,"Mr.",3))) continue;
        while (*p&&(*p=='"'||*p=='\''||*p==')')) p++;
        if (!*p||space(*p)) break;
    }
    return p;
}

int read_features(const char *q,const char *text,sentence *out) {
    char terms[READ_WORDS][READ_TOKEN],first[READ_TOKEN]="",second[READ_TOKEN]="";
    int n=read_terms(q,terms),count=0;
    if (!n) return 0;
    const char *qe=q+strlen(q);
    token(&q,qe,first);token(&q,qe,second);
    int date=!strcmp(first,"when")||!strcmp(second,"year")||!strcmp(second,"date");
    int number=!strcmp(second,"many")||!strcmp(second,"much")||!strcmp(second,"long");
    int person=!strcmp(first,"who")||!strcmp(first,"whose");
    int place=!strcmp(first,"where");
    int why=!strcmp(first,"why");
    const char *start=text;
    unsigned covered=0;
    while (*start&&count<READ_MAX) {
        while (space(*start)) start++;
        if (!*start) break;
        const char *end=boundary(start),*p=start;
        char word[READ_TOKEN];
        int hits=0,close=0,words=0,pairs=0,prev=-2,num=0,year=0,caps=0,reason=0,neg=0;
        int earliest=-1,last=-1,content=0,novel=0,occurrences=0;
        unsigned matched=0,near=0;
        while (token(&p,end,word)) {
            words++;
            if (stop(word)) {prev=-2;continue;}
            content++;
            int index=-1;
            for (int j=0;j<n;j++) {
                if (!strcmp(word,terms[j])) {index=j;break;}
                if (related(word,terms[j])) near|=1u<<j;
            }
            if (index>=0) {
                if (!(matched&(1u<<index))) hits++;
                matched|=1u<<index;
                if (index==prev+1) pairs++;
                if (earliest<0) earliest=words;
                last=words;occurrences++;
            } else {
                novel++;
                if (digit(word[0])) {
                    num++;
                    if (strlen(word)==4&&(word[0]=='1'||word[0]=='2')) year++;
                }
                if (words>1&&upper(p[-(int)strlen(word)])) caps++;
                if (!strcmp(word,"because")||!strcmp(word,"due")||!strcmp(word,"since")) reason=1;
                if (!strcmp(word,"not")||!strcmp(word,"never")||!strcmp(word,"no")) neg=1;
            }
            prev=index;
        }
        if (content) {
            for (int j=0;j<n;j++) if ((near&~matched)&(1u<<j)) close++;
            covered|=matched|near;
            float v[READ_DIM]={
                (float)hits/n,(float)(hits+close)/n,hits/6.f,close/4.f,
                (float)hits/content,(float)pairs/n,(float)hits/(last-earliest+1),
                hits==n, (matched&1u)!=0, (matched&(1u<<(n-1)))!=0,
                n/8.f,words/40.f,novel/24.f,occurrences/8.f,
                num>0,year>0,caps/5.f,neg,
                date,number,person,place,why,reason,
                count==0,count/8.f,0,0};
            out[count].begin=(int)(start-text);out[count].end=(int)(end-text);
            for (int i=0;i<READ_DIM;i++) out[count].x[i]=v[i]>1?1:v[i];
            count++;
        }
        start=end;
    }
    int total=0;
    for (int j=0;j<n;j++) total+=(covered>>j)&1u;
    for (int i=0;i<count;i++) {
        float competitor=0;
        for (int j=0;j<count;j++) if (i!=j&&out[j].x[0]>competitor) competitor=out[j].x[0];
        out[i].x[26]=(float)total/n;
        out[i].x[27]=out[i].x[0]-competitor;
    }
    return count;
}
