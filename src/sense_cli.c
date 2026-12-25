/* Hosted read-only capability probe and ephemeral few-shot classifier. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _POSIX_C_SOURCE 200809L
#endif
#include "pulse_sense.h"
#include <stdio.h>
#include <string.h>
#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#include <sys/utsname.h>
#endif
#ifdef __APPLE__
#include <sys/sysctl.h>
#endif

static void device(void) {
    printf("C99 · %u-bit pointers\n",(unsigned)(8*sizeof(void *)));
#if defined(__unix__) || defined(__APPLE__)
    struct utsname u;
    if (!uname(&u)) printf("Host %s %s\n",u.sysname,u.machine);
#ifdef _SC_NPROCESSORS_ONLN
    long cpu=sysconf(_SC_NPROCESSORS_ONLN);
    if (cpu>0) printf("Online processors %ld\n",cpu);
#endif
#endif
#ifdef __APPLE__
    uint64_t mem=0;
    size_t len=sizeof mem;
    if (!sysctlbyname("hw.memsize",&mem,&len,NULL,0))
        printf("Physical memory %llu MiB\n",(unsigned long long)(mem/1048576));
#elif defined(_SC_PHYS_PAGES) && defined(_SC_PAGESIZE)
    long pages=sysconf(_SC_PHYS_PAGES),size=sysconf(_SC_PAGESIZE);
    if (pages>0 && size>0)
        printf("Host memory %llu MiB\n",(unsigned long long)pages*(unsigned long long)size/1048576);
#endif
    printf("Each learned label uses %u bytes. A 1 KiB bank fits %u labels.\n",
           (unsigned)sizeof(ps_slot),(unsigned)ps_capacity(1024));
    puts("Supply a board driver and input buffer for a sensor. This probe opens no peripherals.");
}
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
