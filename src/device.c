/* Read-only host capability probe for the two native CLIs. */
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

void device(void) {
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
