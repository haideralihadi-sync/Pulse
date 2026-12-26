/* The byte alphabet and the merge ranks are fitted by tools/v4/prepare.py. */
#include "v4.h"

enum { SLOTS=32768 };
static token ids[256],left[V4_V],right[V4_V],pairs[SLOTS];
static unsigned char bytes[261];

static token read16(const unsigned char *p) {
    return (token)(p[0]+256u*p[1]);
}

static token *slot(token a,token b) {
    unsigned i=((a*65536u+b)*2654435761u)>>17;
    while (pairs[i]&&(left[pairs[i]]!=a||right[pairs[i]]!=b)) i=(i+1)%SLOTS;
    return &pairs[i];
}

static void init(void) {
    if (ids[0]) return;
    for (int i=0;i<256;i++) {
        ids[i]=read16(pulse_bpe+8+2*i);
        bytes[ids[i]]=(unsigned char)i;
    }
    for (token i=261;i<V4_V;i++) {
        const unsigned char *p=pulse_bpe+520+4*(i-261);
        left[i]=read16(p);
        right[i]=read16(p+2);
        *slot(left[i],right[i])=i;
    }
}

static int group(unsigned char c) {
    if ((c>='a'&&c<='z')||(c>='A'&&c<='Z')) return 1;
    if ((c>='0'&&c<='9')||c==' '||c=='\r'||c=='\n'||c=='\t'||!c) return 0;
    return 2;
}

size_t v4_encode(const char *s,token *out) {
    init();
    const unsigned char *p=(const unsigned char *)s;
    size_t n=0;
    while (*p) {
        size_t start=n;
        if (*p==' '&&group(p[1])) out[n++]=ids[*p++];
        int kind=group(*p);
        do {out[n++]=ids[*p++];} while (kind&&group(*p)==kind);
        while (n>start+1) {
            token best=V4_V;
            size_t at=start;
            for (size_t i=start;i+1<n;i++) {
                token rank=*slot(out[i],out[i+1]);
                if (rank&&rank<best) {best=rank;at=i;}
            }
            if (best==V4_V) break;
            out[at]=best;
            n--;
            memmove(out+at+1,out+at+2,(n-at-1)*sizeof *out);
        }
    }
    return n;
}

int v4_decode(token id,char *out) {
    init();
    if (id<=V4_PAD||id>=V4_V) return 0;
    if (id<261) {out[0]=(char)bytes[id];return 1;}
    int n=v4_decode(left[id],out);
    return n+v4_decode(right[id],out+n);
}
