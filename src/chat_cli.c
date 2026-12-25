#define _POSIX_C_SOURCE 200809L
#include "pulse_chat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

static mc_memory m;
static mc_session s;
static mc_reply r;
static uint8_t bytes[MC_BYTES];

static int restore(const char *file) {
    FILE *f=fopen(file,"rb");
    if (!f) return errno==ENOENT;
    size_t n=fread(bytes,1,sizeof bytes,f);
    int ok=fgetc(f)==EOF && !ferror(f) && mc_import(&m,&s,bytes,(unsigned)n);
    fclose(f);
    return ok;
}
static int store(const char *file) {
    size_t size=strlen(file)+12;
    char *tmp=malloc(size);
    if (!tmp) return 0;
    snprintf(tmp,size,"%s.XXXXXX",file);
    int fd=mkstemp(tmp);
    if (fd<0) { free(tmp); return 0; }
    mc_export(&m,bytes,sizeof bytes);
    int ok=write(fd,bytes,sizeof bytes)==(ssize_t)sizeof bytes;
    if (close(fd) || !ok || rename(tmp,file)) { unlink(tmp); ok=0; }
    free(tmp);
    return ok;
}
int main(int argc,char **argv) {
    if (argc>2) { fputs("Usage: pulse-chat [memory.mchat]\n",stderr); return 2; }
    const char *file=argc==2?argv[1]:NULL;
    if (file && !restore(file)) {
        fputs("Cannot read this memory. Use a matching chat profile.\n",stderr);
        return 1;
    }
    int interactive=isatty(0);
    if (interactive) printf("Pulse Chat · %zu bytes · %s\n/new  /memory  /quit\n",sizeof m,file?"local save":"session only");
    char line[MC_INPUT+1];
    for (;;) {
        if (interactive) { fputs("You > ",stdout); fflush(stdout); }
        if (!fgets(line,sizeof line,stdin)) break;
        int n=(int)strcspn(line,"\r\n");
        if (n>=MC_INPUT) {
            int c;
            while ((c=getchar())!='\n' && c!=EOF) {}
            puts("Too long. Use up to 383 bytes."); continue;
        }
        line[n]=0;
        if (!n) continue;
        if (!strcmp(line,"/quit")) break;
        if (!strcmp(line,"/new")) { mc_new(&s); puts("New chat. Memories kept."); continue; }
        if (!strcmp(line,"/memory")) {
            for (int i=0;i<MC_SLOTS;++i) if (m.items[i].kind)
                printf("%d  %s -> %s\n",i,m.items[i].key,m.items[i].kind==MC_GAP?"?":m.items[i].value);
            continue;
        }
        if (!strncmp(line,"/complete ",10)) {
            const char *suffix=mc_suggest(&m,line+10);
            printf("%s%s\n",line+10,suffix?suffix:""); continue;
        }
        if (!mc_chat(&m,&s,line,&r)) { puts("Enter a shorter message."); continue; }
        printf("Pulse > %s\n",r.text);
        if (file && !store(file)) { fputs("Could not save memory.\n",stderr); return 1; }
    }
    return ferror(stdin)?1:0;
}
