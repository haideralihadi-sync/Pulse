#ifndef PULSE_LANGUAGE_H
#define PULSE_LANGUAGE_H
#include <stdint.h>

/* MLN1, 112 Unicode symbols, eight context characters and 36 hidden units.
   All coefficient blocks are signed bytes with little-endian float scales.
   The caller can retain the model in flash. No heap, files or OS required. */
#define ML_BYTES 7632
#define ML_VOCAB 112
#define ML_WINDOW 8
typedef struct { uint8_t ids[ML_WINDOW]; } ml_context;
int ml_valid(const uint8_t *model, unsigned size);
void ml_begin(ml_context *ctx, int field); /* 1 Arabic, 2 word gloss, 3 English */
void ml_push(const uint8_t *model, ml_context *ctx, uint16_t codepoint);
uint16_t ml_predict(const uint8_t *model, const ml_context *ctx);
#endif
