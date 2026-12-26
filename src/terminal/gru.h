#ifndef PULSE_GRU_H
#define PULSE_GRU_H
#include "pulse.h"

enum { VOC=96, HID=96 };
typedef struct {
    float h[HID],mix,next_mix[VOC];
    int predicted;
} prefix;
void lm_init(pulse *p);
void lm_load(pulse *p);
void lm_forget(pulse *p);
void lm_train(pulse *p,const char *text,const char *answer);
int lm_command(pulse *p,const char *line);
void lm_feed(prefix *x,const char *text);
void lm_step(prefix *x,int token);
void lm_probs(prefix *x,float *probs);
float lm_loss(prefix x,const char *text);
#endif
