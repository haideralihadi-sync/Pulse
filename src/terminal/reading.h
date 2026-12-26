#ifndef PULSE_READING_H
#define PULSE_READING_H
#define READ_DIM 64
#define READ_SIGNALS 16
#define READ_VOCAB 32
int read_vocabulary(const char *q,char words[READ_VOCAB][40]);
void read_signals(const char *question,const char *body,float *x);
#define READ_MAX 48
#define READ_WORDS 24
#define READ_TOKEN 40
typedef struct {
    int begin, end;
    float x[READ_DIM];
    unsigned covered, search_ok;
} sentence;
int read_features(const char *question,const char *text,sentence *out);
int read_terms(const char *question,char terms[READ_WORDS][READ_TOKEN]);
typedef struct {
    int start, end, count, route, matched;
    float margin, confidence, threshold;
} reading_result;
int rank_passage(const char *question,const char *body,reading_result *r,int search);
int select_sentence(const char *question,const char *body,int *start,int *end,float *best,int search);
#endif
