#ifndef PULSE_TERMINAL_H
#define PULSE_TERMINAL_H
#include <sqlite3.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <strings.h>
#include <ctype.h>
#include "pulse_chat.h"
#include "pulse_sense.h"
#define TERM_VERSION "4.0.0"
#define TOPIC 80
#define LINE 2048
#define DEPTH 12
#define NODES 128
typedef struct {
    sqlite3 *db;
    char dir[1024], focus[4][TOPIC], evidence[4096];
    char pending_subject[TOPIC],pending_action[TOPIC],chat_topic[TOPIC];
    int temporary,core,tty,brief,review,raw,literal;
    int compact,history_tokens;
    uint16_t dialogue[512];
    char excerpt[850],citation[380];
    char history[3200],pending[LINE],last_question[LINE],learn[LINE];
    mc_memory memory;
    mc_session session;
} pulse;
sqlite3_stmt *query(sqlite3 *db,const char *sql,const char *a,const char *b,const char *c);
void run(sqlite3 *db,const char *sql);
int step(sqlite3_stmt *s);
void finish(sqlite3_stmt *s);
char *trim(char *s);
void clean_print(const char *s);
void remember_focus(pulse *p,const char *topic);
enum chat_intent { REPLIED, ASK, TEACH };
enum chat_intent conversation(pulse *p,const char *s,char prompt[LINE]);
int reason(pulse *p,char *s,int teach);
int explain_relation(pulse *p,const char *s);
void compare(pulse *p,char *input);
int inline_question(pulse *p,const char *text);
int plan(pulse *p,char *s);
int inspect(pulse *p,char *s);
int archive(pulse *p,const char *s,int explicit_request);
int scripture(pulse *p,const char *s);
int reading(pulse *p,char *line,int automatic);
void device(void);
void architecture(void);
void select_architecture(int enabled);
void adapt_init(pulse *p);
void adapt_turn(pulse *p,const char *text);
void forget_patterns(pulse *p);
int adaptation(pulse *p,char *s);
int corrected(pulse *p,const char *s);
int generation_available(pulse *p);
void conversation_context(pulse *p,char *out,size_t cap);
void generate_reply(pulse *p);
int benchmark(void);
#endif
