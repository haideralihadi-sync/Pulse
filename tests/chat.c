#include "pulse_chat.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static mc_memory m, before;
static mc_session s;
static mc_reply r;
static uint8_t file[MC_BYTES];

static void turn(const char *q,const char *expected) {
    assert(mc_chat(&m,&s,q,&r) && r.text[0]);
    if (!strstr(r.text,expected)) {
        fprintf(stderr,"Input %s, expected %s, got %s\n",q,expected,r.text);
        assert(0);
    }
}
static void reset(void) { mc_wipe(&m,&s); }
static void roundtrip(void) {
    before=m;
    assert(mc_export(&m,file,sizeof file));
    reset();
    assert(mc_import(&m,&s,file,sizeof file));
    assert(!memcmp(&m,&before,sizeof m));
}
static void conversation(void) {
    turn("Hello!","call you");
    turn("Nora","Nora");
    turn("Hi","Nora");
    turn("I live in Karachi and my favorite color is blue.","2 facts");
    turn("What’s my favourite colour?","blue");
    turn("Actually, it's green.","green");
    turn("What color do I like?","green");
    turn("Tell me about my city","Karachi");
    roundtrip();
    turn("Who am I?","Nora");
    turn("Where do I live?","Karachi");
    turn("What did I tell you about my favorite color?","green");
    turn("What do you know about me?","green");
    turn("Forget my name","Removed");
    turn("Who am I?","don't know");
    turn("Call me Ada","Ada");
    turn("I am 27 years old.","27");
    turn("How old am I?","27");
    turn("What is the capital of France?","don't know");
    turn("What is the capital of France?","don't know");
    turn("What is gravity?","don't know");
    roundtrip();
    turn("Ask me something","France");
    turn("Answer: Paris","Paris");
    turn("What is the capital of France?","Paris");
    turn("Gravity is an attractive force.","attractive");
    turn("Define gravity","attractive");
    turn("Teach What does CPU mean? = Central processing unit","remember");
    turn("What does CPU mean?","Central processing unit");
    turn("I like jasmine tea","tea");
    const char *next=mc_suggest(&m,"like ja");
    assert(next && !strcmp(next,"smine"));
    before=m;
    turn("My password is a secret","skipped");
    assert(!memcmp(&m,&before,sizeof m));
    turn("forget my interests","Removed");
    assert(!mc_suggest(&m,"like ja"));
    reset();
    turn("I don't like milk","not sure");
    assert(!m.items[0].kind);
    turn("Do you know my name?","don't know");
    turn("Ada","Ada");
    turn("What is my name?","Ada");
}
static void reasoning(void) {
    reset();
    turn("Pip is a canary. A canary is a bird. A bird can fly.","3 facts");
    turn("What can Pip do?","Pip can fly");
    assert(r.type==MC_REASON);
    turn("Why?","canary is a bird");
    turn("A bird can sing.","sing");
    turn("What can Pip do?","sing");
    turn("What can a bird do?","sing");
    turn("My keys are in the bag. The bag is in the car.","2 facts");
    turn("Where are my keys?","car");
    turn("How do you know?","bag");
    turn("The bag is in the kitchen","kitchen");
    turn("Where are my keys?","kitchen");
    assert(!strstr(r.text,"car"));
    turn("A is in B. B is in A.","2 facts");
    turn("Where is A?","in B");
    assert(strlen(r.text)<70);
    reset();
    turn("Where are my keys?","don't know");
    roundtrip();
    turn("Ask me something","my keys");
    turn("In the drawer","drawer");
    turn("Where are my keys?","drawer");
    turn("Mango is a bird. A bird can sing. What can Mango do?","Mango can sing");
    turn("My name is Jo. What is my name?","Jo");
    reset();
    turn("Milo is a cat. A cat is a Milo.","2 facts");
    turn("What can Milo do?","don't know");
    turn("What is 20 + 2 * (3 - 1)?","24");
    turn("Double it","48");
    turn("divide that by 4","12");
    turn("Add 5 to that","17");
    turn("What is 15% of 240?","36");
    turn("What is 1/3?","0.33");
    turn("calculate 0.5 * -4","-2");
    turn("calculate 100000 * 100000","couldn't calculate");
    turn("calculate -100000 / 0.01","couldn't calculate");
    turn("calculate (((((((1)))))))","couldn't calculate");
    turn("1/0","couldn't calculate");
    reset();
    turn("Ride 2 = 9. Ride 4 = 15.","2 facts");
    turn("What is Ride 10?","third example");
    turn("Ride 6 = 21.","remember");
    roundtrip();
    turn("What is Ride 10?","33");
    assert(r.type==MC_INFER);
    turn("Why?","Ride 2");
    turn("Actually, it is 34.","34");
    turn("What is Ride 10?","34");
    turn("What is Ride 12?","disagree");
    turn("Ride 10 = 33","remember");
    turn("What is Ride 12?","39");
    turn("Cost 3 is 7. Cost 2 is 8. Cost 1 is 9.","3 facts");
    turn("What is Cost 6?","predict 4");
    turn("Test -9999 = 9999. Test 9999 = -9999. Test 0 = 0","3 facts");
    turn("What is Test 9998?","-9998");
}
static void limits(void) {
    reset();
    char t[MC_INPUT+2];
    memset(t,'a',sizeof t);t[sizeof t-1]=0;
    assert(!mc_chat(&m,&s,t,&r));
    assert(!mc_chat(&m,&s,"...",&r));
    assert(!mc_remove(&m,&s,-1));
    assert(!mc_update(&m,&s,MC_SLOTS,"value"));
    for (int i=0;i<MC_SLOTS;++i) {
        snprintf(t,sizeof t,"Item %d is label %d",i,i);
        turn(t,"remember");
    }
    turn("Another item is new","couldn't save");
    turn("Item 0 is revised","revised");
    turn("What is Item 0?","revised");
    roundtrip();
    assert(!mc_import(&m,&s,file,MC_BYTES-1));
    for (size_t i=0;i<sizeof file;i+=17) {
        file[i]^=1;
        assert(!mc_import(&m,&s,file,sizeof file));
        file[i]^=1;
    }
    assert(!memcmp(&m,&before,sizeof m));
    before.items[0].kind=200;
    assert(mc_export(&before,file,sizeof file));
    assert(!mc_import(&m,&s,file,sizeof file));
    before=m; memset(before.items[0].key,33,MC_KEY);
    mc_export(&before,file,sizeof file);
    assert(!mc_import(&m,&s,file,sizeof file));
}
static void language(void) {
    reset();
    turn("Teach greet Mira = Welcome, Mira","remember");
    turn("Teach greet Noor = Welcome, Noor","remember");
    roundtrip();
    turn("Greet Ada?","Welcome, Ada.");
    assert(r.type==MC_INFER);
    turn("Why?","Welcome, Mira");
    assert(strstr(r.text,"Welcome, Noor"));
    turn("Actually, it is Ada is busy","Ada is busy");
    turn("Greet Ada?","Ada is busy");
    assert(r.type==MC_RECALL);
    turn("Greet Omar?","don't know");
    turn("Forget greet Ada","Removed");
    turn("Greet Mina","Welcome, Mina");
    reset();
    turn("Teach label blue now = Tag blue here","remember");
    turn("Teach label green now = Tag green here","remember");
    turn("Label amber now?","Tag amber here");
    turn("Teach test peach = pineapple","remember");
    turn("Teach test pear = spear","remember");
    turn("Test plum?","don't know");
    reset();
    turn("Teach سلم علي = أهلا علي","remember");
    turn("Teach سلم نور = أهلا نور","remember");
    turn("سلم هدى","أهلا هدى");
}
static void stress(void) {
    uint32_t seed=7;
    const char symbols[]="ab cd/e 169'() =*/.?% + -";
    char t[MC_INPUT];
    reset();
    for (int round=0;round<5000;++round) {
        int n=round%MC_INPUT;
        for (int i=0;i<n;++i) {
            seed=1664525u*seed+1013904223u;
            t[i]=symbols[(seed>>8)%(sizeof symbols-1)];
        }
        t[n]=0;
        mc_chat(&m,&s,t,&r);
        assert(memchr(r.text,0,MC_OUTPUT));
        if (!(round%100)) roundtrip();
    }
}
int main(void) {
    assert(sizeof m<=(MC_SLOTS==12?2048u:8192u));
    conversation(); reasoning(); limits(); language(); stress();
    reset();
    turn("Pip is a bird. A bird can fly.","2 facts");
    clock_t begin=clock();
    for (int i=0;i<10000;++i) turn("What can Pip do?","fly");
    printf("Chat passed, memory %zu B, file %zu B, session %zu B, reply %zu B, mean %.2f us/turn\n",
           sizeof m,sizeof file,sizeof s,sizeof r,100.0*(clock()-begin)/CLOCKS_PER_SEC);
    return 0;
}
