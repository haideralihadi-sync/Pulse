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
    return (!word[1]&&!digit(word[0]))||strstr(list,key)!=NULL;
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

/* Across articles, loose prefix matches like German/Germany are unsafe.
   Permit only an exact stem and a short inflection on ordinary words. */
static int inflection(const char *a,const char *b) {
    size_t m=strlen(a),n=strlen(b);
    if (m>n) return inflection(b,a);
    if (m<4||n<=m||strncmp(a,b,m)) return 0;
    const char *suffix=b+m;
    return !strcmp(suffix,"s")||!strcmp(suffix,"es")||
           !strcmp(suffix,"ed")||!strcmp(suffix,"ing")||
           (a[m-1]=='e'&&!strcmp(suffix,"d"));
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

static int bits(unsigned mask) {
    int count=0;
    for (;mask;mask&=mask-1) count++;
    return count;
}

int read_features(const char *q,const char *text,sentence *out) {
    char terms[READ_WORDS][READ_TOKEN],first[READ_TOKEN]="",second[READ_TOKEN]="";
    int n=read_terms(q,terms),count=0;
    if (!n) return 0;
    const char *qe=q+strlen(q);
    const char *cursor=q;
    char part[READ_TOKEN];
    unsigned names=0,numbers=0,long_terms=0;
    int qwords=0,qneg=0;
    while (token(&cursor,qe,part)) {
        qwords++;
        if (!strcmp(part,"not")||!strcmp(part,"never")||!strcmp(part,"no")) qneg=1;
        for (int j=0;j<n;j++) if (!strcmp(part,terms[j])) {
            if (qwords>1&&upper(cursor[-(int)strlen(part)])) names|=1u<<j;
            if (digit(part[0])) numbers|=1u<<j;
            if (strlen(part)>=6) long_terms|=1u<<j;
        }
    }
    token(&q,qe,first);token(&q,qe,second);
    int date=!strcmp(first,"when")||!strcmp(second,"year")||!strcmp(second,"date");
    int number=!strcmp(second,"many")||!strcmp(second,"much")||!strcmp(second,"long");
    int person=!strcmp(first,"who")||!strcmp(first,"whose");
    int place=!strcmp(first,"where");
    int why=!strcmp(first,"why");
    const char *start=text;
    unsigned covered=0,exact=0,masks[READ_MAX],repeated=0;
    int frequencies[READ_WORDS]={0};
    while (*start&&count<READ_MAX) {
        while (space(*start)) start++;
        if (!*start) break;
        const char *end=boundary(start),*p=start;
        char word[READ_TOKEN];
        int hits=0,close=0,words=0,pairs=0,prev=-2,num=0,year=0,caps=0,reason=0,neg=0;
        int earliest=-1,last=-1,content=0,novel=0,occurrences=0;
        int ordered=0,best_run=0,run=0,prev_hit=-1,between=0,first_cap=0;
        unsigned matched=0,near=0,forms=0;
        while (token(&p,end,word)) {
            words++;
            if (stop(word)) {prev=-2;run=0;continue;}
            content++;
            int index=-1;
            for (int j=0;j<n;j++) {
                if (!strcmp(word,terms[j])) {index=j;break;}
                if (related(word,terms[j])) {
                    near|=1u<<j;
                    if (inflection(word,terms[j])) forms|=1u<<j;
                }
            }
            if (index>=0) {
                if (!(matched&(1u<<index))) hits++;
                matched|=1u<<index;
                if (index==prev+1) pairs++;
                if (prev_hit>=0&&index>prev_hit) ordered++;
                if (prev_hit>=0&&index!=prev_hit&&words-last<=4) between++;
                prev_hit=index;
                run=index==prev+1?run+1:1;
                if (run>best_run) best_run=run;
                if (earliest<0) earliest=words;
                last=words;occurrences++;
            } else {
                run=0;
                if (words==1&&upper(p[-(int)strlen(word)])) first_cap=1;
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
            masks[count]=matched|near;
            repeated|=covered&masks[count];
            covered|=masks[count];
            exact|=matched;
            for (int j=0;j<n;j++) frequencies[j]+=(masks[count]>>j)&1u;
            float v[READ_DIM]={
                (float)hits/n,(float)(hits+close)/n,hits/6.f,close/4.f,
                (float)hits/content,(float)pairs/n,(float)hits/(last-earliest+1),
                hits==n, (matched&1u)!=0, (matched&(1u<<(n-1)))!=0,
                n/8.f,words/40.f,novel/24.f,occurrences/8.f,
                num>0,year>0,caps/5.f,neg,
                date,number,person,place,why,reason,
                count==0,count/8.f,0,0,
                /* 28..39: question form, local word order and answer cues. */
                qwords/20.f,(float)n/qwords,!strcmp(first,"what"),!strcmp(first,"which"),
                !strcmp(first,"how"),qneg,(float)ordered/n,(float)best_run/n,
                (float)between/n,first_cap,num/4.f,(float)(words-last)/words,
                /* 40..47: coverage by term type. */
                (float)bits(matched&names)/n,(float)bits(matched&numbers)/n,
                (float)bits(matched&long_terms)/n,(float)bits(names)/n,(float)bits(numbers)/n,
                (float)bits(long_terms)/n,earliest>0?(float)earliest/words:0,
                (float)novel/content};
            out[count].begin=(int)(start-text);out[count].end=(int)(end-text);
            out[count].search_ok=(matched|(forms&~(names|numbers)))==((1u<<n)-1);
            for (int i=0;i<READ_DIM;i++) out[count].x[i]=v[i]>1?1:v[i];
            count++;
        }
        start=end;
    }
    int total=bits(covered);
    for (int i=0;i<count;i++) {
        float competitor=0;
        for (int j=0;j<count;j++) if (i!=j&&out[j].x[0]>competitor) competitor=out[j].x[0];
        float *x=out[i].x;
        out[i].covered=covered;
        x[26]=(float)total/n;
        x[27]=x[0]-competitor;
        /* 48..63: combine the adjacent sentences with whole-passage evidence.
           Inverse frequency is local to this passage, never the benchmark. */
        unsigned left=i?masks[i-1]:0,right=i+1<count?masks[i+1]:0;
        x[48]=(float)bits(exact)/n;
        x[49]=(float)bits(names&~covered)/n;
        x[50]=(numbers&~exact)!=0;
        x[51]=(float)bits(long_terms&~covered)/n;
        x[52]=(float)bits(repeated)/n;
        x[53]=(float)bits(masks[i]&~repeated)/n;
        x[54]=(float)bits(left&~masks[i])/n;
        x[55]=(float)bits(right&~masks[i])/n;
        x[56]=(float)bits(left|masks[i]|right)/n;
        x[57]=(float)bits(left&masks[i])/n;
        x[58]=(float)bits(right&masks[i])/n;
        x[59]=count>=12?1.f:count/12.f;
        x[60]=i+1==count;
        x[61]=covered==exact&&total==n;
        x[62]=bits(covered)==n;
        for (int j=0;j<n;j++) if (masks[i]&(1u<<j)) x[63]+=1.f/(n*frequencies[j]);
    }
    return count;
}

/* New verifier inputs. Compare sequences of question words (including function
   words) to the passage. No answer labels, external vocabulary or allocation. */
void read_signals(const char *question,const char *body,float *x) {
    char q[READ_WORDS][READ_TOKEN],word[READ_TOKEN];
    int n=0,neg=0,scale=0,chars=0;
    const char *end=question+strlen(question);
    while (n<READ_WORDS&&token(&question,end,q[n])) {
        const char *w=q[n++];
        chars+=(int)strlen(w);
        if (!strcmp(w,"not")||!strcmp(w,"no")||!strcmp(w,"never")||
            !strcmp(w,"except")||!strcmp(w,"without")) neg++;
        if (!strcmp(w,"first")||!strcmp(w,"last")||!strcmp(w,"most")||
            !strcmp(w,"least")||!strcmp(w,"only")||!strcmp(w,"all")||!strcmp(w,"always")) scale++;
    }
    memset(x,0,sizeof(float)*READ_SIGNALS);
    if (!n) return;
    end=body+strlen(body);
    int count=0,run[READ_WORDS+1]={0},best[READ_WORDS]={0},freq[READ_WORDS]={0};
    while (count<2048&&token(&body,end,word)) {
        count++;
        for (int i=n-1;i>=0;i--) {
            if (!strcmp(word,q[i])) {
                run[i+1]=run[i]+1;
                if (best[i]<run[i+1]) best[i]=run[i+1];
                freq[i]++;
            } else run[i+1]=0;
        }
    }
    int longest=0,gaps=0;
    for (int i=0;i<n;i++) {
        x[0]+=best[i]>0;
        x[1]+=best[i]>=2;
        x[2]+=best[i]>=3;
        x[3]+=freq[i]>1;
        x[4]+=!best[i]&&stop(q[i]);
        x[5]+=!best[i]&&strlen(q[i])>4;
        if (!best[i]&&i&&!best[i-1]) gaps++;
        if (longest<best[i]) longest=best[i];
    }
    for (int i=0;i<6;i++) x[i]/=n;
    x[6]=(float)longest/n;
    x[7]=(float)gaps/n;
    x[8]=neg>0;
    x[9]=scale>0;
    x[10]=(float)chars/(10*n);
    x[11]=best[n-1]>0;
    x[12]=n>1&&best[1]>0;
    x[13]=!strcmp(q[0],"what")&&n>1&&!strcmp(q[1],"is");
    x[14]=(float)count/256;
    x[15]=(float)n/(count+n);
}

int read_vocabulary(const char *q,char words[READ_VOCAB][READ_TOKEN]) {
    int n=0;
    const char *end=q+strlen(q);
    while (n<READ_VOCAB&&token(&q,end,words[n])) {
        int i=0;
        while (i<n&&strcmp(words[i],words[n])) i++;
        if (i==n) n++;
    }
    return n;
}
