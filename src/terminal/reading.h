#ifndef PULSE_READING_H
#define PULSE_READING_H
#define READ_DIM 28
#define READ_MAX 48
#define READ_WORDS 24
#define READ_TOKEN 40
typedef struct {
    int begin, end;
    float x[READ_DIM];
} sentence;
int read_features(const char *question,const char *text,sentence *out);
int read_terms(const char *question,char terms[READ_WORDS][READ_TOKEN]);
int select_sentence(const char *question,const char *body,int *start,int *end,float *best,int search);
#endif
