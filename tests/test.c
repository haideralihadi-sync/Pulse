#include "pulse.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static mt_model model, other;
static uint8_t file[MT_FILE_SIZE];
static void roundtrip(void) {
    assert(!mt_save(&model,file,sizeof file));
    assert(!mt_load(&other,file,sizeof file));
    assert(!memcmp(&model,&other,sizeof model));
}

static void language(void) {
    mt_language *l = &model.language;
    mt_match a;
    assert(!mt_ask(l,"hello",&a) && !a.answer && a.index == -1);
    assert(mt_teach(l,"...","OK") == MT_INVALID && mt_teach(l,"text"," ") == MT_INVALID);
    char buf[MT_REPLY+1];
    memset(buf,'x',sizeof buf);
    buf[MT_REPLY] = 0;
    assert(mt_teach(l,buf,"a") == MT_TOO_LONG);
    assert(mt_teach(l,"a",buf) == MT_TOO_LONG);
    assert(!mt_teach(l,"Turn lights on","A"));
    assert(!mt_teach(l,"Turn lights off","B"));
    assert(!mt_ask(l,"turn lights",&a) && !a.answer && a.score == a.runner);
    assert(!mt_ask(l,"turn lights OFF!!",&a) && a.score == 100 && !strcmp(a.answer,"B"));
    assert(!mt_ask(l,"turn ligths on",&a) && a.answer && !strcmp(a.answer,"A"));
    assert(!mt_ask(l,"northern mountains",&a) && !a.answer);
    assert(!mt_teach(l,"turn lights on","new"));
    assert(!mt_ask(l,"turn lights on",&a) && !strcmp(a.answer,"new"));
    assert(!mt_teach(l,"lamp","new"));
    assert(!mt_forget(l,a.index));
    assert(mt_forget(l,a.index) == MT_INVALID && mt_forget(l,-1) == MT_INVALID);
    assert(!mt_ask(l,"lamp",&a) && !strcmp(a.answer,"new"));
    assert(!mt_teach(l,"play some music","play"));
    assert(!mt_ask(l,"stop some music",&a) && !a.answer);
    assert(!mt_teach(l,"سلام","ہیلو"));
    assert(!mt_ask(l,"سلام",&a) && !strcmp(a.answer,"ہیلو"));
    roundtrip();
    mt_init(&model);
    char id[16];
    for (int i = 0; i < MT_ANSWERS; ++i) {
        snprintf(id,sizeof id,"id %d",i);
        assert(!mt_teach(l,id,id));
    }
    assert(mt_teach(l,"extra","extra") == MT_FULL);
    assert(!mt_teach(l,"id 0","corrected"));
    for (int i = MT_ANSWERS; i < MT_EXAMPLES; ++i) {
        snprintf(id,sizeof id,"id %d",i);
        assert(!mt_teach(l,id,"corrected"));
    }
    roundtrip();
    assert(mt_teach(l,"id 0","no room") == MT_FULL);
    assert(mt_teach(l,"more","corrected") == MT_FULL);
    assert(!memcmp(&model,&other,sizeof model));
    assert(!mt_teach(l,"id 1","changed"));
    assert(!mt_ask(l,"id 1",&a) && !strcmp(a.answer,"changed"));
    assert(!mt_forget(l,1));
    assert(!mt_teach(l,"more","available again"));
}

static void sequences(void) {
    mt_stream *s = &model.stream;
    assert(mt_next(s,NULL).byte == -1);
    /* Same final A, different previous symbols. */
    for (int i = 0; i < 3000; ++i) mt_observe(s,"ABAC"[i%4]);
    mt_context ctx = {{0},0};
    mt_push(&ctx,'B'); mt_push(&ctx,'A');
    mt_prediction p = mt_next(s,&ctx);
    assert(p.byte == 'C' && p.order == 2 && p.hits == p.total);
    assert(mt_next(s,NULL).byte == 'A');
    roundtrip();
    for (int i = 0; i < 10000; ++i) mt_observe(s,(uint8_t)rand());
    for (int i = 0; i < 1000; ++i) mt_observe(s,(uint8_t)(i%2 ? 255 : 0));
    assert(mt_next(s,NULL).byte == 0);
    roundtrip();
}

static void vectors(void) {
    mt_vectors *v = &model.vectors;
    uint8_t x[] = {10,10}, y[] = {230,230}, z[] = {16,5}, middle[] = {125,125};
    mt_result r;
    assert(!mt_predict(v,x,2,1,&r) && !r.label && r.novel);
    assert(mt_learn(v,x,0,0,&r) == MT_INVALID);
    assert(!mt_learn(v,x,2,0,&r) && r.novel && r.index == 0);
    assert(!mt_learn(v,z,2,0,&r) && !r.novel && r.index == 0);
    assert(!mt_predict(v,y,2,0,&r) && r.novel);
    assert(mt_learn(v,x,1,"A",&r) == MT_DIMENSION);
    assert(!mt_learn(v,x,2,"A",&r));
    assert(!mt_learn(v,y,2,"B",&r));
    assert(!mt_predict(v,z,2,1,&r) && !strcmp(r.label,"A"));
    assert(!mt_predict(v,middle,2,1,&r) && !r.label && r.novel);
    assert(!mt_learn(v,y,2,"A",&r));
    assert(!mt_predict(v,y,2,1,&r) && !r.label);
    roundtrip();
    mt_init(&model);
    for (int i = 0; i < MT_CENTERS+1; ++i) {
        uint8_t channels[MT_CHANNELS] = {0};
        for (int k = 0; k < MT_CHANNELS; ++k) channels[k] = (i>>k & 1) ? 255 : 0;
        assert(mt_learn(v,channels,MT_CHANNELS,0,&r) == (i == MT_CENTERS ? MT_FULL : MT_OK));
    }
    roundtrip();
}

static void perceptron(void) {
    mt_images *im = &model.images;
    uint8_t a[MT_PIXELS] = {16,7}, b[MT_PIXELS] = {3,16}, bad[MT_PIXELS] = {0};
    int best;
    assert(mt_draw_train(im,a,10) == MT_INVALID);
    assert(mt_draw_train(im,b,-1) == MT_INVALID);
    assert(mt_draw_train(im,bad,0) == MT_INVALID);
    bad[3] = 17;
    assert(mt_draw_predict(im,bad,&best) == MT_INVALID);
    assert(!mt_draw_predict(im,b,&best) && best == -1);
    assert(!mt_draw_train(im,a,3));
    assert(!mt_draw_train(im,b,7));
    a[0] -= 2;
    assert(!mt_draw_predict(im,a,&best) && best == 3);
    assert(!mt_draw_predict(im,b,&best) && best == 7);
    for (int i = 0; i < 1024; ++i) {
        assert(!mt_draw_train(im,a,i%2 ? 3 : 7));
    }
    assert(im->seen[3] == 255 && im->seen[7] == 255);
    roundtrip();
}

static void integrity(void) {
    roundtrip();
    assert(mt_load(&model,file,MT_FILE_SIZE-1) == MT_BAD_FILE);
    assert(mt_save(&model,file,1) == MT_INVALID);
    for (size_t i = 0; i < sizeof file; i += 37) {
        file[i] ^= 1;
        assert(mt_load(&model,file,sizeof file) == MT_BAD_FILE);
        file[i] ^= 1;
    }
    /* A valid checksum alone must not make unsafe indexes or strings acceptable. */
    other.stream.cursor[0] = MT_SLOTS;
    mt_save(&other,file,sizeof file);
    assert(mt_load(&model,file,sizeof file) == MT_BAD_FILE);
    other = model;
    other.language.examples[0].answer = MT_ANSWERS+1;
    mt_save(&other,file,sizeof file);
    assert(mt_load(&model,file,sizeof file) == MT_BAD_FILE);
    other = model;
    memset(other.language.replies[0],'a',MT_REPLY);
    mt_save(&other,file,sizeof file);
    assert(mt_load(&model,file,sizeof file) == MT_BAD_FILE);
    other = model;
    other.stream.tail.size = 123;
    mt_save(&other,file,sizeof file);
    assert(mt_load(&model,file,sizeof file) == MT_BAD_FILE);
    assert(model.stream.tail.size != 123);
}

int main(void) {
    assert(sizeof model <= (MT_PROFILE == 1 ? 2048u : 8192u));
    language();
    sequences();
    vectors();
    perceptron();
    integrity();
    printf("Profile %d passed (%zu bytes)\n",MT_PROFILE,sizeof model);
    return 0;
}
