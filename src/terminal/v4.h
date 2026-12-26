#ifndef PULSE_V4_H
#define PULSE_V4_H
#include "pulse.h"
enum { V4_V=12288, V4_D=512, V4_L=12, V4_H=8, V4_M=1344, V4_T=512,
       V4_BOS=0, V4_END=1, V4_USER=2, V4_ASSIST=3, V4_PAD=4 };
typedef uint16_t token;
extern const unsigned char pulse_bpe[],pulse_weights[];
/* One input byte produces at most one token. Control tokens are never parsed. */
size_t v4_encode(const char *s,token *out);
int v4_decode(token id,char *out);
const float *v4_forward(const token *ids,int position,int count);
void v4_output(const float *h,float *logits,int count);
void v4_init(pulse *p);
void v4_load(pulse *p);
void v4_forget(pulse *p);
void v4_train(pulse *p,const char *prompt,const char *answer);
void v4_personalize(const float *h,float *logits);
void v4_summary(void);
void v4_score(const char *prompt);
void v4_generate(pulse *p);
int v4_command(pulse *p,const char *s);
#endif
