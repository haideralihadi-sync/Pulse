#define _POSIX_C_SOURCE 200809L
#include "pulse.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static mt_model model;
static uint8_t bytes[MT_FILE_SIZE];

static int usage(void) {
    fprintf(stderr,
        "Usage: pulse FILE COMMAND [arguments]\n"
        "  info                         show profile and occupancy\n"
        "  teach 'phrase' 'answer'      add or correct an example\n"
        "  lessons                      train tab-separated phrase and reply pairs from stdin\n"
        "  image [DIGIT]                classify or teach grayscale pixels from stdin\n"
        "  ask 'phrase'                 compare with learned examples\n"
        "  list | forget INDEX          inspect or delete text examples\n"
        "  feed [TEXT]                  learn a stream (stdin if omitted)\n"
        "  next [CONTEXT]               forecast 12 bytes without learning\n"
        "  learn LABEL X [Y ...]        train a numeric class (0..255)\n"
        "  classify X [Y ...]           predict a numeric class\n"
        "  cluster X [Y ...]            learn an unlabeled reading\n"
        "  check X [Y ...]              compare with unlabeled groups\n");
    return 2;
}

static int restore(const char *path) {
    FILE *f = fopen(path,"rb");
    if (!f) {
        if (errno == ENOENT) return 1;
        perror(path);
        return 0;
    }
    size_t n = fread(bytes,1,sizeof bytes,f);
    int extra = fgetc(f), failed = ferror(f);
    fclose(f);
    if (extra != EOF || failed || mt_load(&model,bytes,(unsigned)n)) {
        fprintf(stderr,"%s\n",mt_error(MT_BAD_FILE));
        return 0;
    }
    return 1;
}

static int write_file(const char *path) {
    size_t n = strlen(path) + 12;
    char *tmp = malloc(n);
    if (!tmp) return 1;
    snprintf(tmp,n,"%s.XXXXXX",path);
    int fd = mkstemp(tmp);
    if (fd < 0) { perror(path); free(tmp); return 1; }
    mt_save(&model,bytes,sizeof bytes);
    int ok = write(fd,bytes,sizeof bytes) == (ssize_t)sizeof bytes;
    if (close(fd) || !ok || rename(tmp,path)) {
        perror(path);
        unlink(tmp);
        free(tmp);
        return 1;
    }
    free(tmp);
    return 0;
}

static int parse(const char *s) {
    char *end;
    long v = strtol(s,&end,10);
    return s != end && !*end && v >= 0 && v <= 255 ? (int)v : -1;
}

/* Read pairs in a single transaction. Failed input never reaches write_file. */
static int lessons(void) {
    char buf[MT_TEXT+MT_REPLY+4];
    int count = 0;
    while (fgets(buf,sizeof buf,stdin)) {
        char *tab = strchr(buf,'\t');
        if (!tab || strchr(tab+1,'\t')) return MT_INVALID;
        *tab++ = 0;
        tab[strcspn(tab,"\r\n")] = 0;
        int rc = mt_teach(&model.language,buf,tab);
        if (rc) { fprintf(stderr,"Row %d: ",count+1); return rc; }
        ++count;
    }
    return count && !ferror(stdin) ? MT_OK : MT_INVALID;
}

static int image_command(const char *label) {
    uint8_t x[MT_PIXELS];
    char word[16];
    for (int i = 0; i < MT_PIXELS; ++i) {
        if (scanf("%15s",word)!=1) return MT_INVALID;
        int value = parse(word);
        if (value < 0 || value > 16) return MT_INVALID;
        x[i] = (uint8_t)value;
    }
    if (label) return mt_draw_train(&model.images,x,parse(label));
    int best;
    int rc = mt_draw_predict(&model.images,x,&best);
    if (!rc) {
        if (best < 0) puts("Unknown");
        else printf("%d\n",best);
    }
    return rc;
}

static void show_byte(int b) {
    if (b >= 32 && b <= 126 && b != 92) putchar(b);
    else printf("\\x%02x",b);
}

static void forecast(const char *seed) {
    mt_context ctx = model.stream.tail;
    if (seed) {
        ctx.size = 0;
        while (*seed) mt_push(&ctx,(uint8_t)*seed++);
    }
    mt_prediction p = mt_next(&model.stream,&ctx);
    if (p.byte < 0) { puts("No observations yet."); return; }
    printf("Next byte ");
    show_byte(p.byte);
    printf("  |  context %d  |  support %d/%d\nForecast  ",p.order,p.hits,p.total);
    for (int i = 0; i < 12; ++i) {
        show_byte(p.byte);
        mt_push(&ctx,(uint8_t)p.byte);
        p = mt_next(&model.stream,&ctx);
    }
    putchar('\n');
}

int main(int argc, char **argv) {
    if (argc < 3) return usage();
    const char *path = argv[1], *cmd = argv[2];
    if (!restore(path)) return 1;
    mt_language *lang = &model.language;
    int rc = MT_OK, changed = 0;
    if (!strcmp(cmd,"info") && argc == 3) {
        int examples = 0, replies = 0, centers = 0, edges = 0, classes = 0;
        for (int i = 0; i < 10; ++i) classes += !!model.images.seen[i];
        for (int i = 0; i < MT_EXAMPLES; ++i) examples += !!lang->examples[i].answer;
        for (int i = 0; i < MT_ANSWERS; ++i) replies += !!lang->replies[i][0];
        for (int i = 0; i < MT_CENTERS; ++i) centers += !!model.vectors.centers[i].weight;
        for (int k = 0; k < MT_ORDER; ++k)
            for (int i = 0; i < MT_SLOTS; ++i) edges += !!model.stream.table[k][i].count;
        printf("State %zu B  |  snapshot %zu B  |  profile %d\n",sizeof model,sizeof bytes,MT_PROFILE);
        printf("Examples %d/%d  |  answers %d/%d  |  transitions %d/%d  |  centers %d/%d\n",
            examples,MT_EXAMPLES,replies,MT_ANSWERS,edges,MT_ORDER*MT_SLOTS,centers,MT_CENTERS);
        printf("Image classes %d/10  |  grid %d x %d\n",classes,MT_SIDE,MT_SIDE);
    } else if (!strcmp(cmd,"lessons") && argc == 3) {
        rc = lessons();
        changed = 1;
    } else if (!strcmp(cmd,"image") && argc <= 4) {
        changed = argc == 4;
        rc = image_command(changed ? argv[3] : NULL);
    } else if (!strcmp(cmd,"list") && argc == 3) {
        for (int i = 0; i < MT_EXAMPLES; ++i) {
            mt_example *ex = &lang->examples[i];
            if (ex->answer) printf("%d\t%s\t%s\n",i,ex->text,lang->replies[ex->answer-1]);
        }
    } else if (!strcmp(cmd,"teach") && argc == 5) {
        rc = mt_teach(lang,argv[3],argv[4]);
        changed = 1;
    } else if (!strcmp(cmd,"forget") && argc == 4) {
        rc = mt_forget(lang,parse(argv[3]));
        changed = 1;
    } else if (!strcmp(cmd,"ask") && argc == 4) {
        mt_match a;
        rc = mt_ask(lang,argv[3],&a);
        if (!rc) {
            printf("%s\n",a.answer ? a.answer : "Unsure. Teach me this example.");
            if (a.index >= 0) printf("Closest: %s  |  score %d/100  |  runner-up %d\n",
                lang->examples[a.index].text,a.score,a.runner);
        }
    } else if (!strcmp(cmd,"feed") && (argc == 3 || argc == 4)) {
        if (argc == 4) {
            const char *p = argv[3];
            while (*p) { mt_observe(&model.stream,(uint8_t)*p++); changed = 1; }
        } else {
            int b;
            while ((b = getchar()) != EOF) { mt_observe(&model.stream,(uint8_t)b); changed = 1; }
            if (ferror(stdin)) { perror("stdin"); return 1; }
        }
        if (!changed) return usage();
        forecast(NULL);
    } else if (!strcmp(cmd,"next") && argc <= 4) {
        forecast(argc == 4 ? argv[3] : NULL);
    } else {
        int learn = !strcmp(cmd,"learn"), predict = !strcmp(cmd,"classify");
        int cluster = !strcmp(cmd,"cluster");
        if (!learn && !predict && !cluster && strcmp(cmd,"check")) return usage();
        int start = learn ? 4 : 3, n = argc - start;
        uint8_t x[MT_CHANNELS];
        if (n < 1 || n > MT_CHANNELS) return usage();
        for (int i = 0; i < n; ++i) {
            int val = parse(argv[start+i]);
            if (val < 0) return usage();
            x[i] = (uint8_t)val;
        }
        mt_result r;
        changed = cluster || learn;
        rc = changed ? mt_learn(&model.vectors,x,n,learn ? argv[3] : NULL,&r)
                     : mt_predict(&model.vectors,x,n,predict,&r);
        if (!rc) {
            if (r.label) printf("%s",r.label);
            else if (predict || r.index < 0) printf("Unknown");
            else printf("%s %d",r.novel ? (cluster ? "Created group" : "Unusual, nearest group") : "Group",r.index+1);
            if (r.distance <= 255) printf("  |  distance %d",r.distance);
            putchar('\n');
        }
    }
    if (rc) { fprintf(stderr,"%s\n",mt_error(rc)); return 1; }
    if (changed) {
        if (write_file(path)) return 1;
        puts("Saved.");
    }
    return 0;
}
