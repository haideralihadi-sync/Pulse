#ifndef PULSE_CHAT_H
#define PULSE_CHAT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Independent of the studio state. Values are bytes, including string NULs. */
#ifdef PULSE_SMALL
#define MC_SLOTS 12
#define MC_KEY 40
#define MC_VALUE 72
#define MC_WORDS 30
#else
#define MC_SLOTS 44
#define MC_KEY 56
#define MC_VALUE 104
#define MC_WORDS 48
#endif
#define MC_INPUT 384
#define MC_OUTPUT 576
#define MC_TOKEN 16
enum { MC_FACT=1, MC_PLACE, MC_ANSWER, MC_NOTE, MC_CLASS, MC_CAN, MC_GAP };
typedef struct {
    char key[MC_KEY], value[MC_VALUE];
    uint8_t kind, uses;
} mc_item;
typedef struct {
    char word[MC_TOKEN];
    uint8_t prev[2], weight, age;
} mc_edge;
typedef struct {
    mc_item items[MC_SLOTS];
    mc_edge edges[MC_WORDS];
    uint8_t turns[3];
} mc_memory;
#define MC_BYTES (sizeof(mc_memory)+12)

/* Transient context is never part of the save file. */
typedef struct {
    char question[MC_KEY];
    int32_t number;
    uint8_t focus, last, pending, math, trail[5];
} mc_session;
enum { MC_TALK, MC_LEARN, MC_RECALL, MC_REASON, MC_CALC, MC_UNKNOWN,
       MC_PRIVATE, MC_LIMIT, MC_FORGOT, MC_HELP, MC_INFER };
typedef struct {
    char text[MC_OUTPUT];
    uint8_t type, changes, source;
} mc_reply;

void mc_new(mc_session *s);
int mc_sensitive(const char *text);
void mc_wipe(mc_memory *m, mc_session *s);
int mc_remove(mc_memory *m, mc_session *s, int index);
int mc_update(mc_memory *m, mc_session *s, int index, const char *value);
int mc_chat(mc_memory *m, mc_session *s, const char *input, mc_reply *out);
/* Answer against a snapshot. Keep follow-up context, never learn a clause
   or queue an unanswered question in the caller's persistent memory. */
int mc_ask(const mc_memory *m, mc_session *s, const char *input, mc_reply *out);
const char *mc_suggest(const mc_memory *m, const char *input);
int mc_export(const mc_memory *m, uint8_t *buf, unsigned n);
int mc_import(mc_memory *m, mc_session *s, const uint8_t *buf, unsigned n);

#ifdef __cplusplus
}
#endif
#endif
