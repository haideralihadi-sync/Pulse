#ifndef PULSE_H
#define PULSE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* All capacities include the trailing NUL for strings. Use one profile for
   every translation unit. The state contains only bytes and no pointers. */
#ifdef PULSE_SMALL
#define MT_PROFILE 1
#define MT_SIDE 4
#define MT_EXAMPLES 12
#define MT_TEXT 48
#define MT_ANSWERS 6
#define MT_REPLY 64
#define MT_CHANNELS 8
#define MT_CENTERS 8
#define MT_LABELS 4
#define MT_NAME 16
#define MT_SLOTS 20
#else
#define MT_PROFILE 2
#define MT_SIDE 8
#define MT_EXAMPLES 40
#define MT_TEXT 72
#define MT_ANSWERS 16
#define MT_REPLY 112
#define MT_CHANNELS 16
#define MT_CENTERS 24
#define MT_LABELS 8
#define MT_NAME 24
#define MT_SLOTS 80
#endif
#define MT_PIXELS (MT_SIDE * MT_SIDE)
#define MT_ORDER 4
#define MT_HEADER 12

enum { MT_OK = 0, MT_INVALID = -1, MT_FULL = -2, MT_DIMENSION = -3,
       MT_BAD_FILE = -4, MT_TOO_LONG = -5 };

typedef struct { char text[MT_TEXT]; uint8_t answer; } mt_example;
typedef struct {
    mt_example examples[MT_EXAMPLES];
    char replies[MT_ANSWERS][MT_REPLY];
} mt_language;
typedef struct { uint8_t key[MT_ORDER], next, count; } mt_transition;
typedef struct { uint8_t bytes[MT_ORDER], size; } mt_context;
typedef struct {
    mt_transition table[MT_ORDER][MT_SLOTS];
    uint8_t counts[256], cursor[MT_ORDER];
    mt_context tail;
} mt_stream;
typedef struct { uint8_t x[MT_CHANNELS], label, weight; } mt_center;
typedef struct {
    mt_center centers[MT_CENTERS];
    char labels[MT_LABELS][MT_NAME];
    uint8_t dimensions;
} mt_vectors;
typedef struct {
    int8_t weights[10][MT_PIXELS];
    uint8_t seen[10];
} mt_images;
typedef struct {
    mt_language language;
    mt_stream stream;
    mt_vectors vectors;
    mt_images images;
} mt_model;

#define MT_FILE_SIZE (MT_HEADER + sizeof(mt_model))

typedef struct {
    int index;             /* nearest example, -1 if none */
    int score, runner;     /* 0..100 similarities, not probabilities */
    const char *answer;    /* borrowed, NULL if abstaining */
} mt_match;
typedef struct { int byte, order, hits, total; } mt_prediction;
typedef struct {
    int index, distance, novel; /* RMS distance in input units, measured before update */
    const char *label;         /* NULL for unlabeled clusters or uncertain results */
} mt_result;

/* Zero initialization is sufficient. No allocation, dependencies or mutable globals.
   Input strings must be NUL-terminated. Output pointers are valid until mutation. */
void mt_init(mt_model *m);
int mt_teach(mt_language *l, const char *text, const char *reply);
int mt_ask(const mt_language *l, const char *text, mt_match *out);
int mt_forget(mt_language *l, int index);

void mt_push(mt_context *ctx, uint8_t byte);
void mt_observe(mt_stream *s, uint8_t byte);
/* Pass NULL for the current tail. An empty stream predicts byte -1. */
mt_prediction mt_next(const mt_stream *s, const mt_context *ctx);

/* Each channel has range 0..255. Use a NULL name for unsupervised updates.
   Labeled and unlabeled centers share capacity but compete separately. */
int mt_learn(mt_vectors *v, const uint8_t *x, int n, const char *name, mt_result *out);
int mt_predict(const mt_vectors *v, const uint8_t *x, int n, int labeled, mt_result *out);

/* Row-major grayscale features, 0..16. Training is one online update.
   The best class is -1 if there are no trained classes or a tie. */
int mt_draw_train(mt_images *im, const uint8_t *x, int target);
int mt_draw_predict(const mt_images *im, const uint8_t *x, int *best);

int mt_save(const mt_model *m, uint8_t *dst, unsigned size);
int mt_load(mt_model *m, const uint8_t *src, unsigned size);
const char *mt_error(int code);

#ifdef __cplusplus
}
#endif
#endif
