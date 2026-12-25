#include "pulse.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static mt_model m;
static volatile unsigned guard;
static const char *train[][2] = {
    {"turn lights on","on"}, {"switch lamp on","on"},
    {"turn lights off","off"}, {"switch lamp off","off"},
    {"set a timer","timer"}, {"start kitchen timer","timer"},
    {"play some music","music"}, {"start my playlist","music"}
};
/* Authored examples, never used for training. Empty label means abstain. */
static const char *queries[][2] = {
    {"turn the lights on","on"}, {"switch on lamp","on"}, {"lights on","on"},
    {"switch lamp off please","off"}, {"turn ligths off","off"}, {"lights off","off"},
    {"set timer","timer"}, {"start a timer","timer"}, {"start kitchn timer","timer"},
    {"play music","music"}, {"please start my playlist","music"}, {"play some musci","music"},
    {"switch lamp",""}, {"turn lights",""}, {"what time is it",""}, {"start the oven",""},
    {"stop some music",""}, {"play chess",""}
};
static uint32_t rng = 42;
static unsigned noise(void) {
    rng = rng*1664525u+1013904223u;
    return (rng>>16)%31;
}
static double micros(clock_t start,int count) {
    return 1000000.0 * (clock()-start) / CLOCKS_PER_SEC / count;
}

int main(void) {
    printf("\nProfile %d, state %zu B, snapshot %zu B\n",MT_PROFILE,sizeof m,(size_t)MT_FILE_SIZE);
    for (unsigned i = 0; i < sizeof train/sizeof *train; ++i)
        assert(!mt_teach(&m.language,train[i][0],train[i][1]));
    int correct = 0, rejected = 0, false_positive = 0;
    mt_match a;
    for (unsigned i = 0; i < sizeof queries/sizeof *queries; ++i) {
        mt_ask(&m.language,queries[i][0],&a);
        if (queries[i][1][0]) correct += a.answer && !strcmp(queries[i][1],a.answer);
        else if (!a.answer) ++rejected;
        else ++false_positive;
        if (strcmp(queries[i][1],a.answer ? a.answer : ""))
            printf("  miss: '%s' -> %s (%d/100)\n",queries[i][0],a.answer ? a.answer : "unsure",a.score);
    }
    printf("Text: %d/12 matched, %d/6 abstained on unknowns, %d false positives\n",
           correct,rejected,false_positive);
    mt_result r;
    uint8_t x[2];
    for (int k = 0; k < 4; ++k) {
        x[0] = (k&1) ? 220 : 30;
        x[1] = (k&2) ? 220 : 30;
        assert(!mt_learn(&m.vectors,x,2,(k==1 || k==2) ? "odd" : "even",&r));
        assert(!mt_learn(&m.vectors,x,2,0,&r));
    }
    int known = 0, novel = 0;
    for (int i = 0; i < 1000; ++i) {
        x[0] = (uint8_t)(((i&1) ? 205 : 15) + noise());
        x[1] = (uint8_t)(((i&2) ? 205 : 15) + noise());
        mt_predict(&m.vectors,x,2,1,&r);
        known += r.label && !strcmp(r.label, (i%4==1 || i%4==2) ? "odd" : "even");
        x[0] = (uint8_t)(110+noise());
        mt_predict(&m.vectors,x,2,0,&r);
        novel += r.novel;
    }
    printf("Synthetic XOR: %d/1000 labeled, %d/1000 distant points flagged\n",known,novel);
    int hits = 0;
    for (int i = 0; i < 1000; ++i) {
        uint8_t b = "ABACABAD"[i%8];
        hits += mt_next(&m.stream,0).byte == b;
        mt_observe(&m.stream,b);
    }
    printf("Repeating ABACABAD: %d/1000 correct before learning each byte, cold start included\n",hits);
    const int runs = 50000;
    clock_t start = clock();
    for (int i = 0; i < runs; ++i) {
        mt_ask(&m.language,queries[i%18][0],&a);
        guard += (unsigned)a.score;
    }
    double ask = micros(start,runs);
    start = clock();
    for (int i = 0; i < runs; ++i) {
        mt_teach(&m.language,train[i%8][0],train[i%8][1]);
    }
    double teach = micros(start,runs);
    start = clock();
    for (int i = 0; i < runs; ++i) {
        mt_predict(&m.vectors,x,2,0,&r);
        guard += (unsigned)r.distance;
    }
    double vec = micros(start,runs);
    start = clock();
    for (int i = 0; i < runs; ++i) {
        guard += (unsigned)mt_next(&m.stream,0).byte;
        mt_observe(&m.stream,"ABACABAD"[i%8]);
    }
    printf("Mean CPU us/op: ask %.3f, re-teach %.3f, vector %.3f, next+observe %.3f\n",
           ask,teach,vec,micros(start,runs));
    return 0;
}
