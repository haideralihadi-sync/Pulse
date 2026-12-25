#include "pulse.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static mt_model model;
static uint8_t images[1797][MT_PIXELS], target[1797];

static void require(int ok) {
    if (!ok) { fputs("Missing or malformed evaluation data.\n",stderr); exit(1); }
}

static void digits(const char *output, const char *snapshot) {
    for (int i = 0; i < 1797; ++i) {
        int accum[MT_PIXELS] = {0}, value;
        for (int k = 0; k < 64; ++k) {
            require(scanf("%d,",&value)==1 && value>=0 && value<=16);
            int j = (k/8*MT_SIDE/8)*MT_SIDE + k%8*MT_SIDE/8;
            accum[j] += value;
        }
        for (int j = 0; j < MT_PIXELS; ++j)
            images[i][j] = (uint8_t)((accum[j]*MT_PIXELS + 32)/64);
        require(scanf("%d",&value)==1 && value>=0 && value<=9);
        target[i] = (uint8_t)value;
    }
    /* Split in source order. The last 360 rows never update the model. */
    uint32_t seed = 42;
    int order[1437];
    int32_t total[10][MT_PIXELS] = {{0}};
    for (int i = 0; i < 1437; ++i) order[i] = i;
    for (int epoch = 0; epoch < 5; ++epoch) {
        for (int i = 1436; i > 0; --i) {
            seed = seed * 1664525u + 1013904223u;
            int j = (int)(seed % (unsigned)(i+1)), tmp = order[i];
            order[i] = order[j];
            order[j] = tmp;
        }
        for (int i = 0; i < 1437; ++i) {
            int k = order[i];
            require(mt_draw_train(&model.images,images[k],target[k])==MT_OK);
            for (int a = 0; a < 10; ++a)
                for (int j = 0; j < MT_PIXELS; ++j)
                    total[a][j] += model.images.weights[a][j];
        }
    }
    /* Host-side averaged perceptron. The on-device model only needs the
       final quantized weights, and accepts further single-example updates. */
    for (int k = 0; k < 10; ++k) {
        for (int j = 0; j < MT_PIXELS; ++j) {
            const int32_t count = 1437*5, v = total[k][j];
            model.images.weights[k][j] = (int8_t)((v + (v < 0 ? -count : count)/2) / count);
        }
    }
    int hits = 0, missed = 0;
    for (int i = 1437; i < 1797; ++i) {
        int prediction;
        require(!mt_draw_predict(&model.images,images[i],&prediction));
        hits += prediction == target[i];
        missed += prediction < 0;
    }
    printf("Digits %dx%d, five passes over 1437 rows: %d/360 correct (%.1f%%), %d ties\n",
           MT_SIDE,MT_SIDE,hits,hits/3.6,missed);
    if (output) {
        FILE *f = fopen(output,"wb");
        require(f && fwrite(&model.images,1,sizeof model.images,f) == sizeof model.images);
        require(!fclose(f));
    }
    if (snapshot) {
        uint8_t file[MT_FILE_SIZE];
        require(!mt_save(&model,file,sizeof file));
        FILE *f = fopen(snapshot,"wb");
        require(f && fwrite(file,1,sizeof file,f)==sizeof file);
        require(!fclose(f));
    }
}

static void iris(void) {
    char header[256];
    uint8_t data[150][4];
    int labels[150];
    const char *classes[] = {"setosa","versicolor","virginica"};
    require(fgets(header,sizeof header,stdin)!=NULL);
    for (int i = 0; i < 150; ++i) {
        for (int k = 0; k < 4; ++k) {
            double cm;
            require(scanf("%lf,",&cm)==1 && cm>=0 && cm<=8.5);
            data[i][k] = (uint8_t)(cm*30+0.5);
        }
        require(scanf("%d",labels+i)==1 && labels[i]>=0 && labels[i]<=2);
    }
    int correct = 0, unknown = 0, full = 0;
    for (int fold = 0; fold < 5; ++fold) {
        mt_init(&model);
        mt_result r;
        for (int i = 0; i < 150; ++i) if (i%5!=fold) {
            int rc = mt_learn(&model.vectors,data[i],4,classes[labels[i]],&r);
            if (rc == MT_FULL) ++full;
            else require(rc==MT_OK);
        }
        for (int i = 0; i < 150; ++i) if (i%5==fold) {
            require(!mt_predict(&model.vectors,data[i],4,1,&r));
            correct += r.label && !strcmp(r.label,classes[labels[i]]);
            unknown += !r.label;
        }
    }
    printf("Iris, five folds: %d/150 correct (%.1f%%), %d abstentions, %d rejected training rows\n",
           correct,correct/1.5,unknown,full);
}

int main(int argc,char **argv) {
    if (argc >= 2 && !strcmp(argv[1],"digits")) digits(argc>=3?argv[2]:NULL,argc>=4?argv[3]:NULL);
    else if (argc == 2 && !strcmp(argv[1],"iris")) iris();
    else return 1;
    return 0;
}
