#include "pulse_language.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static uint8_t model[ML_BYTES];

int main(int argc, char **argv) {
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");
    assert(f && fread(model,1,sizeof model,f)==sizeof model && fgetc(f)==EOF);
    fclose(f);
    assert(ml_valid(model,sizeof model) && !ml_valid(model,sizeof model-1));
    model[0]^=1;
    assert(!ml_valid(model,sizeof model));
    model[0]^=1;
    ml_context ctx;
    ml_begin(&ctx,1);
    ctx.ids[0]=255;
    assert(ml_predict(model,&ctx)==0);
    int actual;
    while (scanf("%d",&actual)==1) {
        if (actual<0) { ml_begin(&ctx,-actual); continue; }
        uint16_t predicted=ml_predict(model,&ctx);
        assert(predicted>=4);
        printf("%u\n",(unsigned)predicted);
        ml_push(model,&ctx,(uint16_t)actual);
    }
    return 0;
}
