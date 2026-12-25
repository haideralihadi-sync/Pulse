#include "pulse.h"
#include <stddef.h>
#define API(name) __attribute__((export_name(#name)))

static mt_model m;
static uint8_t buffer[MT_FILE_SIZE];
static int32_t result[16];
static uint8_t forecast[12];

/* Freestanding imports are deliberately empty, including libc. */
void *memset(void *ptr, int val, size_t len) {
    uint8_t *p = ptr;
    while (len--) *p++ = (uint8_t)val;
    return ptr;
}
void *memcpy(void *dst, const void *src, size_t len) {
    uint8_t *p = dst;
    const uint8_t *q = src;
    while (len--) *p++ = *q++;
    return dst;
}

API(input) uint8_t *input(void) { return buffer; }
API(output) int32_t *output(void) { return result; }
API(size) int model_size(void) { return sizeof m; }
API(save) int save(void) { mt_save(&m,buffer,sizeof buffer); return sizeof buffer; }
API(load) int load(unsigned n) { return mt_load(&m,buffer,n); }
API(error) const char *error(int rc) { return mt_error(rc); }

API(reset) void reset(int mode) {
    if (mode == 0) memset(&m.language,0,sizeof m.language);
    if (mode == 1) memset(&m.stream,0,sizeof m.stream);
    if (mode == 2) memset(&m.vectors,0,sizeof m.vectors);
    if (mode == 3) memset(&m.images,0,sizeof m.images);
}

API(teach) int teach(void) {
    return mt_teach(&m.language,(const char *)buffer,(const char *)buffer+MT_TEXT);
}
API(forget) int forget(int i) { return mt_forget(&m.language,i); }
API(example) const char *example(unsigned i, int answer) {
    if (i >= MT_EXAMPLES) return 0;
    mt_example *ex = &m.language.examples[i];
    if (!ex->answer) return 0;
    return answer ? m.language.replies[ex->answer-1] : ex->text;
}
API(ask) int ask(void) {
    mt_match a;
    int rc = mt_ask(&m.language,(const char *)buffer,&a);
    result[0] = a.index;
    result[1] = a.score;
    result[2] = a.runner;
    result[3] = (int32_t)(uintptr_t)a.answer;
    return rc;
}

API(feed) int feed(unsigned n) {
    if (!n || n > sizeof buffer) return MT_INVALID;
    for (unsigned i = 0; i < n; ++i) mt_observe(&m.stream,buffer[i]);
    return MT_OK;
}
API(next) uint8_t *next(unsigned n) {
    if (n > sizeof buffer) return 0;
    mt_context ctx = m.stream.tail;
    if (n) {
        ctx.size = 0;
        for (unsigned i = 0; i < n; ++i) mt_push(&ctx,buffer[i]);
    }
    mt_prediction p = mt_next(&m.stream,&ctx);
    result[0] = p.order;
    result[1] = p.hits;
    result[2] = p.total;
    if (p.byte < 0) return 0;
    for (unsigned i = 0; i < sizeof forecast; ++i) {
        forecast[i] = (uint8_t)p.byte;
        mt_push(&ctx,forecast[i]);
        p = mt_next(&m.stream,&ctx);
    }
    return forecast;
}
API(stats) int32_t *stats(void) {
    int edges = 0, symbols = 0;
    for (int i = 0; i < 256; ++i) symbols += !!m.stream.counts[i];
    for (int i = 0; i < MT_ORDER; ++i)
        for (int j = 0; j < MT_SLOTS; ++j) edges += !!m.stream.table[i][j].count;
    result[0] = symbols;
    result[1] = edges;
    result[2] = m.vectors.dimensions;
    result[3] = MT_EXAMPLES;
    result[4] = MT_ANSWERS;
    result[5] = MT_CENTERS;
    result[6] = MT_SLOTS * MT_ORDER;
    return result;
}

API(vector) int vector(int n, int learn, int labeled) {
    mt_result r;
    const char *name = labeled ? (const char *)buffer+MT_CHANNELS : 0;
    int rc = learn ? mt_learn(&m.vectors,buffer,n,name,&r)
                   : mt_predict(&m.vectors,buffer,n,labeled,&r);
    result[0] = r.index;
    result[1] = r.distance;
    result[2] = r.novel;
    result[3] = (int32_t)(uintptr_t)r.label;
    return rc;
}
API(center) const uint8_t *center(unsigned i) {
    if (i >= MT_CENTERS) return 0;
    const mt_center *c = &m.vectors.centers[i];
    if (!c->weight) return 0;
    result[0] = c->label ? (int32_t)(uintptr_t)m.vectors.labels[c->label-1] : 0;
    return c->x;
}

API(draw) int draw(int target) {
    if (target >= 0) return mt_draw_train(&m.images,buffer,target);
    int best;
    int rc = mt_draw_predict(&m.images,buffer,&best);
    result[0] = best;
    return rc;
}
API(neuron) const int8_t *neuron(unsigned k) {
    if (k > 9 || !m.images.seen[k]) return 0;
    return m.images.weights[k];
}
API(demo_weights) void demo_weights(void) {
    memcpy(&m.images,buffer,sizeof m.images);
}
