#include "pulse_sense.h"
#include <stdio.h>
#include <string.h>
void device(void);

static int read_vector(int kind, const char *name, ps_vector *x) {
    static uint8_t buf[PS_MAX_INPUT+1];
    FILE *f=fopen(name,"rb");
    if (!f) return 0;
    size_t n=fread(buf,1,sizeof buf,f);
    int ok=!ferror(f) && n<=PS_MAX_INPUT;
    fclose(f);
    if (ok && kind==PS_BITS) {
        size_t k=0;
        for (size_t i=0;i<n;i++) {
            uint8_t c=buf[i];
            if (c==' '||c=='\n'||c=='\r'||c=='\t') continue;
            if (c!='0' && c!='1') return 0;
            buf[k++]=(uint8_t)(c-'0');
        }
        n=k;
    }
    return ok && ps_encode(kind,buf,n,x);
}

int main(int argc, char **argv) {
    static const char *kinds[]={"","rgb","sound","text","code","bytes","bits","series"};
    if (argc==2 && !strcmp(argv[1],"--device")) { device(); return 0; }
    int k=1;
    while (argc>1 && k<=PS_SERIES && strcmp(kinds[k],argv[1])) k++;
    if (argc<5 || argc%2==0 || k>PS_SERIES) {
        fputs("pulse-sense --device | rgb|sound|text|code|bytes|bits|series input label example [label example ...]\n",stderr);
        return 2;
    }
    ps_slot bank[PS_MAX_SLOTS]={0};
    const char *names[PS_MAX_SLOTS]={0};
    unsigned n=0;
    ps_vector x;
    for (int i=3;i<argc;i+=2) {
        unsigned j=0;
        while (j<n && strcmp(names[j],argv[i])) j++;
        if (j>=PS_MAX_SLOTS || !argv[i][0] || !read_vector(k,argv[i+1],&x)) return 2;
        if (j==n) names[n++]=argv[i];
        if (!ps_update(bank,PS_MAX_SLOTS,k,j+1,&x)) return 2;
    }
    if (!read_vector(k,argv[2],&x)) return 2;
    ps_result r=ps_match(bank,n,k,&x);
    printf("%s · distance %d\n",r.label?names[r.label-1]:"Uncertain",r.distance);
    return 0;
}
