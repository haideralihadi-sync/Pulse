#include "pulse.h"

static void clear_bytes(void *p, unsigned n) {
    uint8_t *dst = (uint8_t *)p;
    while (n--) *dst++ = 0;
}

static void copy_bytes(void *dst, const void *src, unsigned n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n--) *d++ = *s++;
}

void mt_init(mt_model *m) { clear_bytes(m, sizeof *m); }

const char *mt_error(int code) {
    switch (code) {
    case MT_OK: return "OK";
    case MT_FULL: return "Memory full. Export or remove some training data first.";
    case MT_DIMENSION: return "Use the same number of channels as the first reading.";
    case MT_BAD_FILE: return "Incompatible or damaged model file.";
    case MT_TOO_LONG: return "Input exceeds the byte limit.";
    default: return "Invalid or empty input.";
    }
}

static int check_string(const char *s, unsigned limit) {
    if (!s) return MT_INVALID;
    int content = 0;
    for (unsigned i = 0; i < limit; ++i) {
        if (!s[i]) return content ? MT_OK : MT_INVALID;
        if ((uint8_t)s[i] > 32) content = 1;
    }
    return MT_TOO_LONG;
}

static int same_string(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

static void set_string(char *dst, const char *src, int cap) {
    int i = 0;
    while (src[i]) { dst[i] = src[i]; ++i; }
    while (i < cap) dst[i++] = 0;
}

/* Instance-based text classifier. Tokens are spans in the caller's strings.
   Only ASCII is folded. UTF-8 bytes are kept together within a word. */
#define MAX_WORDS ((MT_TEXT + 1) / 2)
typedef struct { uint8_t start, length; } word;
typedef struct { word items[MAX_WORDS]; int n; } words;

static int separator(uint8_t c) {
    return c <= 32 || c == '.' || c == ',' || c == '?' || c == '!' ||
           c == ':' || c == ';' || c == '"' || c == '(' || c == ')';
}

static uint8_t fold(uint8_t c) {
    return (uint8_t)(c >= 'A' && c <= 'Z' ? c + 32 : c);
}

static int tokenize(const char *s, words *w) {
    int rc = check_string(s, MT_TEXT);
    if (rc) return rc;
    int i = 0;
    w->n = 0;
    while (s[i]) {
        if (separator((uint8_t)s[i])) { ++i; continue; }
        int start = i++;
        while (s[i] && !separator((uint8_t)s[i])) ++i;
        w->items[w->n++] = (word){(uint8_t)start, (uint8_t)(i - start)};
    }
    return w->n ? MT_OK : MT_INVALID;
}

static int equal_span(const char *a, const char *b, int n) {
    for (int i = 0; i < n; ++i)
        if (fold((uint8_t)a[i]) != fold((uint8_t)b[i])) return 0;
    return 1;
}

/* One insertion, deletion, substitution or adjacent swap in a longer ASCII word.
   Numeric codes and non-ASCII tokens must match exactly. */
static int close_word(const char *a, int n, const char *b, int m) {
    if (n < 4 || m < 4 || n > m + 1 || m > n + 1) return 0;
    for (int i = 0; i < n + m; ++i) {
        uint8_t c = fold((uint8_t)(i < n ? a[i] : b[i-n]));
        if (c < 'a' || c > 'z') return 0;
    }
    int k = 0;
    while (k < n && k < m && fold((uint8_t)a[k]) == fold((uint8_t)b[k])) ++k;
    if (n > m) return equal_span(a+k+1, b+k, m-k);
    if (m > n) return equal_span(a+k, b+k+1, n-k);
    if (k == n || equal_span(a+k+1, b+k+1, n-k-1)) return 1;
    return k+1 < n && equal_span(a+k,b+k+1,1) && equal_span(a+k+1,b+k,1)
        && equal_span(a+k+2,b+k+2,n-k-2);
}

static int identical(const char *a, const words *wa, const char *b, const words *wb) {
    if (wa->n != wb->n) return 0;
    for (int i = 0; i < wa->n; ++i) {
        word u = wa->items[i], v = wb->items[i];
        if (u.length != v.length || !equal_span(a+u.start,b+v.start,u.length)) return 0;
    }
    return 1;
}

static int other_user(const mt_language *l, int id, int skip) {
    for (int i = 0; i < MT_EXAMPLES; ++i)
        if (i != skip && l->examples[i].answer == id) return 1;
    return 0;
}

int mt_forget(mt_language *l, int i) {
    if (i < 0 || i >= MT_EXAMPLES || !l->examples[i].answer) return MT_INVALID;
    int old = l->examples[i].answer;
    clear_bytes(&l->examples[i], sizeof(mt_example));
    if (!other_user(l, old, i)) clear_bytes(l->replies[old-1], MT_REPLY);
    return MT_OK;
}

int mt_teach(mt_language *l, const char *text, const char *reply) {
    words q, e;
    int rc = tokenize(text, &q);
    if (rc) return rc;
    rc = check_string(reply, MT_REPLY);
    if (rc) return rc;
    int slot = -1, id = 0;
    for (int i = 0; i < MT_EXAMPLES; ++i) {
        const mt_example *ex = &l->examples[i];
        if (!ex->answer) { if (slot < 0) slot = i; continue; }
        tokenize(ex->text, &e);
        if (identical(text, &q, ex->text, &e)) { slot = i; break; }
    }
    if (slot < 0) return MT_FULL;
    int old = l->examples[slot].answer;
    int reusable = old && !other_user(l, old, slot);
    for (int i = 0; i < MT_ANSWERS; ++i) {
        if (same_string(reply, l->replies[i])) { id = i+1; break; }
        if (!id && !l->replies[i][0]) id = i+1;
    }
    if (!id && reusable) id = old;
    if (!id) return MT_FULL;
    set_string(l->replies[id-1], reply, MT_REPLY);
    set_string(l->examples[slot].text, text, MT_TEXT);
    l->examples[slot].answer = (uint8_t)id;
    if (reusable && old != id) clear_bytes(l->replies[old-1], MT_REPLY);
    return MT_OK;
}

static int find_word(const char *q, word u, const char *text, const words *e,
                     const uint8_t *used, int fuzzy) {
    for (int j = 0; j < e->n; ++j) {
        if (used && used[j]) continue;
        word v = e->items[j];
        if (fuzzy ? close_word(q+u.start, u.length, text+v.start, v.length)
                  : u.length == v.length && equal_span(q+u.start, text+v.start, u.length))
            return j;
    }
    return -1;
}

int mt_ask(const mt_language *l, const char *text, mt_match *out) {
    words q, e;
    *out = (mt_match){-1,0,0,0};
    int rc = tokenize(text, &q);
    if (rc) return rc;
    uint8_t df[MAX_WORDS], scores[MT_ANSWERS];
    clear_bytes(df,sizeof df);
    clear_bytes(scores,sizeof scores);
    /* Track which answers have ever seen each query word. This distinguishes
       a recombination of taught words from an unsupported substitution. */
    uint16_t support[MAX_WORDS];
    clear_bytes(support,sizeof support);
    int docs = 0;
    for (int i = 0; i < MT_EXAMPLES; ++i) {
        const mt_example *ex = &l->examples[i];
        if (!ex->answer) continue;
        ++docs;
        tokenize(ex->text, &e);
        if (identical(text,&q,ex->text,&e)) {
            *out = (mt_match){i,100,0,l->replies[ex->answer-1]};
            return MT_OK;
        }
        for (int k = 0; k < q.n; ++k)
            if (find_word(text,q.items[k],ex->text,&e,0,0) >= 0) {
                ++df[k];
                support[k] |= (uint16_t)(1u << (ex->answer-1));
            }
    }
    /* Weight rare query words more heavily, and reserve 10 points for order.
       A second pass handles typos only after all exact matches are assigned. */
    int mass = 0;
    for (int k = 0; k < q.n; ++k) {
        df[k] = (uint8_t)(4 + 12*(docs-df[k])/(docs+2));
        mass += df[k];
    }
    int best = -1;
    for (int i = 0; i < MT_EXAMPLES; ++i) {
        const mt_example *ex = &l->examples[i];
        if (!ex->answer) continue;
        tokenize(ex->text, &e);
        uint8_t used[MAX_WORDS], pos[MAX_WORDS];
        clear_bytes(used,sizeof used);
        clear_bytes(pos,sizeof pos);
        int32_t gain = 0;
        int shared = 0, count = 0, adjacent = 0;
        for (int fuzzy = 0; fuzzy <= 1; ++fuzzy) {
            for (int k = 0; k < q.n; ++k) {
                if (pos[k]) continue;
                int j = find_word(text,q.items[k],ex->text,&e,used,fuzzy);
                if (j < 0) continue;
                pos[k] = (uint8_t)(j+1);
                used[j] = 1;
                shared += df[k];
                gain += df[k] * (fuzzy ? 72 : 100);
                ++count;
            }
        }
        for (int k = 1; k < q.n; ++k)
            if (pos[k-1] && pos[k] == pos[k-1]+1) ++adjacent;
        int denom = mass + shared + (e.n - count) * 12;
        int score = (int)((int32_t)gain * 18 / (10 * denom));
        if (count > 1) score += 10 * adjacent / (count-1);
        int id = ex->answer-1;
        if (e.n > count) {
            for (int k = 0; k < q.n; ++k) {
                if (!pos[k] && !(support[k] & (1u << id))) {
                    score = score * 2 / 3;
                    break;
                }
            }
        }
        if (score > 99) score = 99;
        if (score > scores[id]) scores[id] = (uint8_t)score;
        if (score > out->score) { best = id; out->score = score; out->index = i; }
    }
    for (int i = 0; i < MT_ANSWERS; ++i)
        if (i != best && scores[i] > out->runner) out->runner = scores[i];
    if (best >= 0 && out->score >= 52 && out->score - out->runner >= 8)
        out->answer = l->replies[best];
    return MT_OK;
}

/* A bounded variable-order byte model. The current byte is the training
   target for every suffix of the previous context. No training corpus needed. */
void mt_push(mt_context *ctx, uint8_t b) {
    for (int i = MT_ORDER-1; i > 0; --i) ctx->bytes[i] = ctx->bytes[i-1];
    ctx->bytes[0] = b;
    if (ctx->size < MT_ORDER) ++ctx->size;
}

static int key_equal(const mt_transition *t, const mt_context *ctx, int n) {
    for (int k = 0; k < n; ++k)
        if (t->key[k] != ctx->bytes[k]) return 0;
    return 1;
}

void mt_observe(mt_stream *s, uint8_t b) {
    if (s->counts[b] >= 127)
        for (int i = 0; i < 256; ++i) s->counts[i] >>= 1;
    ++s->counts[b];
    for (int n = 1; n <= s->tail.size; ++n) {
        mt_transition *row = s->table[n-1];
        int match = -1, victim = s->cursor[n-1];
        for (int i = 0; i < MT_SLOTS; ++i) {
            if (row[i].count < row[victim].count) victim = i;
            if (row[i].count && row[i].next == b && key_equal(&row[i], &s->tail, n)) {
                match = i;
                break;
            }
        }
        if (match >= 0) {
            if (row[match].count >= 63)
                for (int i = 0; i < MT_SLOTS; ++i)
                    if (key_equal(&row[i], &s->tail, n)) row[i].count >>= 1;
            ++row[match].count;
        } else {
            /* Rotate tie-breaking. Reduce old counts when all slots are popular. */
            if (row[victim].count > 1)
                for (int i = 0; i < MT_SLOTS; ++i) row[i].count >>= 1;
            s->cursor[n-1] = (uint8_t)((victim+1) % MT_SLOTS);
            copy_bytes(row[victim].key, s->tail.bytes, (unsigned)n);
            row[victim].next = b;
            row[victim].count = 1;
        }
    }
    mt_push(&s->tail, b);
}

mt_prediction mt_next(const mt_stream *s, const mt_context *ctx) {
    if (!ctx) ctx = &s->tail;
    mt_prediction p = {-1,0,0,0};
    for (int n = ctx->size > MT_ORDER ? MT_ORDER : ctx->size; n; --n) {
        for (int i = 0; i < MT_SLOTS; ++i) {
            const mt_transition *t = &s->table[n-1][i];
            if (!t->count || !key_equal(t, ctx, n)) continue;
            p.total += t->count;
            if (t->count > p.hits || (t->count == p.hits && s->counts[t->next] > s->counts[p.byte])) {
                p.hits = t->count;
                p.byte = t->next;
                p.order = n;
            }
        }
        if (p.total) return p;
    }
    for (int i = 0; i < 256; ++i) {
        p.total += s->counts[i];
        if (s->counts[i] > p.hits) { p.hits = s->counts[i]; p.byte = i; }
    }
    return p;
}

/* Online vector quantization. A class can occupy several disjoint regions.
   Unit scales must be set by the caller. */
#define MT_RADIUS 32
static int rms(const uint8_t *x, const uint8_t *y, int n) {
    uint32_t sum = 0;
    for (int i = 0; i < n; ++i) {
        int32_t d = (int32_t)x[i] - y[i];
        sum += (uint32_t)(d*d);
    }
    uint32_t root = 0;
    for (uint32_t step = 128; step; step >>= 1) {
        uint32_t r = root + step;
        if (r*r*(uint32_t)n <= sum) root = r;
    }
    return (int)root;
}

static int dimensions(const mt_vectors *v, const uint8_t *x, int n) {
    if (!x || n < 1 || n > MT_CHANNELS) return MT_INVALID;
    return v->dimensions && v->dimensions != n ? MT_DIMENSION : MT_OK;
}

int mt_predict(const mt_vectors *v, const uint8_t *x, int n, int labeled, mt_result *out) {
    *out = (mt_result){-1,256,1,0};
    int rc = dimensions(v,x,n);
    if (rc) return rc;
    int best = 0, runner = 256;
    for (int i = 0; i < MT_CENTERS; ++i) {
        const mt_center *c = &v->centers[i];
        if (!c->weight || !!c->label != !!labeled) continue;
        int d = rms(x,c->x,n);
        if (d < out->distance) {
            if (best != c->label) runner = out->distance;
            best = c->label;
            out->index = i;
            out->distance = d;
        } else if (c->label != best && d < runner) runner = d;
    }
    out->novel = out->distance > MT_RADIUS;
    if (best && !out->novel && (runner == 256 || runner - out->distance >= 4))
        out->label = v->labels[best-1];
    return MT_OK;
}

int mt_learn(mt_vectors *v, const uint8_t *x, int n, const char *name, mt_result *out) {
    int rc = mt_predict(v,x,n,name != 0,out);
    if (rc) return rc;
    int id = 0;
    if (name) {
        rc = check_string(name,MT_NAME);
        if (rc) return rc;
        for (int i = 0; i < MT_LABELS; ++i) {
            if (same_string(v->labels[i],name)) { id = i+1; break; }
            if (!id && !v->labels[i][0]) id = i+1;
        }
        if (!id) return MT_FULL;
    }
    int slot = -1, nearest = MT_RADIUS+1;
    for (int i = 0; i < MT_CENTERS; ++i) {
        mt_center *c = &v->centers[i];
        if (!c->weight) { if (slot < 0) slot = i; continue; }
        if (c->label != id) continue;
        int d = rms(x,c->x,n);
        if (d < nearest) { nearest = d; slot = i; }
    }
    if (slot < 0) return MT_FULL;
    mt_center *c = &v->centers[slot];
    v->dimensions = (uint8_t)n;
    if (id) set_string(v->labels[id-1],name,MT_NAME);
    c->label = (uint8_t)id;
    /* Cap historical weight so a repeatedly observed center can still move. */
    if (c->weight < 16) ++c->weight;
    for (int k = 0; k < n; ++k)
        c->x[k] = (uint8_t)(((c->weight-1)*c->x[k] + x[k] + c->weight/2) / c->weight);
    out->index = slot;
    out->label = id ? v->labels[id-1] : 0;
    return MT_OK;
}

/* Ten-unit quantized margin perceptron. The margin scales with the ink
   energy so sparse strokes and dense strokes need different score gaps. */
static int32_t dot(const int8_t *w, const uint8_t *x) {
    int32_t sum = 0;
    for (int j = 0; j < MT_PIXELS; ++j) sum += w[j] * x[j];
    return sum;
}

static int32_t energy(const uint8_t *x) {
    int32_t sum = 0;
    if (!x) return 0;
    for (int j = 0; j < MT_PIXELS; ++j) {
        if (x[j] > 16) return 0;
        sum += x[j] * x[j];
    }
    return sum;
}

static int8_t clip(int value) {
    return (int8_t)(value > 127 ? 127 : value < -127 ? -127 : value);
}

int mt_draw_train(mt_images *im, const uint8_t *x, int target) {
    int32_t norm = energy(x);
    if (!norm || target < 0 || target > 9) return MT_INVALID;
    int rival = -1;
    int32_t high = INT32_MIN;
    for (int k = 0; k < 10; ++k) {
        if (!im->seen[k] || k == target) continue;
        int32_t score = dot(im->weights[k],x);
        if (score > high) { high = score; rival = k; }
    }
    /* Seed each previously unseen class with its first example. */
    if (!im->seen[target] || (rival >= 0 && dot(im->weights[target],x) - high < norm/2 + 1)) {
        for (int j = 0; j < MT_PIXELS; ++j) {
            im->weights[target][j] = clip(im->weights[target][j]+x[j]);
            if (rival >= 0 && im->seen[target])
                im->weights[rival][j] = clip(im->weights[rival][j]-x[j]);
        }
    }
    if (im->seen[target] < 255) ++im->seen[target];
    return MT_OK;
}

int mt_draw_predict(const mt_images *im, const uint8_t *x, int *best) {
    *best = -1;
    if (!energy(x)) return MT_INVALID;
    int32_t high = INT32_MIN;
    for (int k = 0; k < 10; ++k) {
        if (!im->seen[k]) continue;
        int32_t score = dot(im->weights[k],x);
        if (score > high) { high = score; *best = k; }
        else if (score == high) *best = -1;
    }
    return MT_OK;
}

/* Byte-only state layout. The header adds a format version, profile, size in
   little endian, and FNV-1a for accidental damage detection, not authenticity. */
#include <stddef.h>
static uint32_t checksum(const uint8_t *p) {
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < sizeof(mt_model); ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

static const uint8_t signature[8] = {'M','O','T','E',2,MT_PROFILE,
    (uint8_t)(sizeof(mt_model) & 255), (uint8_t)(sizeof(mt_model) >> 8)};

int mt_save(const mt_model *m, uint8_t *dst, unsigned size) {
    if (!dst || size < MT_FILE_SIZE) return MT_INVALID;
    copy_bytes(dst,signature,8);
    copy_bytes(dst+MT_HEADER,m,sizeof *m);
    uint32_t h = checksum(dst+MT_HEADER);
    for (int k = 0; k < 4; ++k) dst[8+k] = (uint8_t)(h >> (k*8));
    return MT_OK;
}

static int valid_state(const uint8_t *p) {
    /* Read as bytes before committing so a failed load preserves the live model
       and does not require a second model on the stack. */
    const uint8_t *l = p + offsetof(mt_model,language);
    const uint8_t *s = p + offsetof(mt_model,stream);
    const uint8_t *v = p + offsetof(mt_model,vectors);
    const char *names = (const char *)(v + offsetof(mt_vectors,labels));
    const char *answers = (const char *)(l + offsetof(mt_language,replies));
    words tmp;
    for (int i = 0; i < MT_ANSWERS; ++i)
        if (answers[i*MT_REPLY] && check_string(answers+i*MT_REPLY,MT_REPLY)) return 0;
    for (int i = 0; i < MT_EXAMPLES; ++i) {
        const uint8_t *e = l + offsetof(mt_language,examples) + i*sizeof(mt_example);
        int id = e[offsetof(mt_example,answer)];
        if (id > MT_ANSWERS || (id && (!answers[(id-1)*MT_REPLY] || tokenize((const char *)e,&tmp))))
            return 0;
    }
    if (s[offsetof(mt_stream,tail) + offsetof(mt_context,size)] > MT_ORDER) return 0;
    for (int i = 0; i < MT_ORDER; ++i)
        if (s[offsetof(mt_stream,cursor) + i] >= MT_SLOTS) return 0;
    for (int i = 0; i < 256; ++i)
        if (s[offsetof(mt_stream,counts) + i] > 127) return 0;
    for (int i = 0; i < MT_ORDER*MT_SLOTS; ++i)
        if (s[offsetof(mt_stream,table) + i*sizeof(mt_transition) + offsetof(mt_transition,count)] > 63)
            return 0;
    int n = v[offsetof(mt_vectors,dimensions)];
    if (n > MT_CHANNELS) return 0;
    for (int i = 0; i < MT_LABELS; ++i)
        if (names[i*MT_NAME] && check_string(names+i*MT_NAME,MT_NAME)) return 0;
    for (int i = 0; i < MT_CENTERS; ++i) {
        const uint8_t *c = v + offsetof(mt_vectors,centers) + i*sizeof(mt_center);
        int id = c[offsetof(mt_center,label)], w = c[offsetof(mt_center,weight)];
        if (id > MT_LABELS || (id && !names[(id-1)*MT_NAME]) || w > 16 || (w && !n)) return 0;
    }
    return 1;
}

int mt_load(mt_model *m, const uint8_t *src, unsigned size) {
    if (!src || size != MT_FILE_SIZE) return MT_BAD_FILE;
    for (int i = 0; i < 8; ++i) if (src[i] != signature[i]) return MT_BAD_FILE;
    uint32_t h = checksum(src+MT_HEADER);
    for (int k = 0; k < 4; ++k)
        if (src[8+k] != (uint8_t)(h >> (k*8))) return MT_BAD_FILE;
    if (!valid_state(src+MT_HEADER)) return MT_BAD_FILE;
    copy_bytes(m,src+MT_HEADER,sizeof *m);
    return MT_OK;
}
