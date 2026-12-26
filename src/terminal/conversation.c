/* Classify a whole turn before either memory engine can learn a clause.
   Keep the original spelling of names, values and explicit corrections. */
#include "pulse.h"

static int begins(const char *s,const char *prefix) {
    return !strncasecmp(s,prefix,strlen(prefix));
}

static int among(const char *s,const char *const choices[]) {
    for (int i=0;choices[i];i++) if (!strcasecmp(s,choices[i])) return 1;
    return 0;
}
#define IS(s,...) among(s,(const char *const[]){__VA_ARGS__,NULL})

/* Discard only complete introductory phrases. "History" is not "hi". */
static char *skip(char *s,const char *const phrases[]) {
    for (int i=0;phrases[i];i++) {
        size_t n=strlen(phrases[i]);
        if (begins(s,phrases[i])&&(!s[n]||strchr(" ,.!?:",s[n])))
            return s+n+strspn(s+n," ,.!?:");
    }
    return s;
}

static void normalize(char *out,const char *s) {
    char *d=out;
    while (*s) {
        if (!strncmp(s,"’",3)) {*d++='\'';s+=3;continue;}
        if (*s!=' '|| (d!=out && d[-1]!=' ')) *d++=*s;
        s++;
    }
    while (d>out && strchr(" .!?,",d[-1])) d--;
    *d=0;
}

/* Whole words indicating a request, uncertainty, or a question embedded
   in a longer sentence. Ambiguous input defaults to a read-only lookup. */
static int question_words(const char *s) {
    char word[24];
    while (*s) {
        if (!isalpha((unsigned char)*s)) {s++;continue;}
        size_t n=0;
        while (isalpha((unsigned char)*s)||*s=='\'') {
            if (n+1<sizeof word) word[n++]=*s;
            s++;
        }
        word[n]=0;
        if (IS(word,"how","what","when","where","who","whom","whose","why","which",
               "what's","whats","who's","where's","how's","whether","if","maybe",
               "might","could","would","should","wonder","guess","suppose","perhaps",
               "you","your","yourself","u","right","correct","true","tell","explain",
               "please","ask","asking","check","confirm","think","know","unsure","wondering",
               "isn't","aren't","doesn't","didn't","wasn't","isnt","arent","huh","yeah",
               "really","possible","anyone","anybody","someone","somebody")) return 1;
    }
    return 0;
}

static int declaration(const char *s) {
    static const char *const personal[]={
        "my ","call me ","i am called ","i live in ","i'm from ","i am from ","i come from ",
        "i work at ","i love ","i like ","i enjoy ","i want to ","i am building ","i'm building ",
        "i am working on ","i'm working on ","i prefer ","i am a ","i am an ","i'm a ","i'm an ",
        "my name's ","actually, ","actually ","correction: ","the answer is ",NULL};
    for (int i=0;personal[i];i++) if (begins(s,personal[i])) return 1;
    if (begins(s,"i am ")||begins(s,"i'm "))
        return isdigit((unsigned char)s[begins(s,"i am ")?5:4]);
    /* Require a short subject followed immediately by a supported
       predicate. Do not search arbitrary prose for " is " or " can ". */
    if (begins(s,"a ")) s+=2;
    else if (begins(s,"an ")) s+=3;
    else if (begins(s,"the ")) s+=4;
    size_t n=strcspn(s," ");
    if (!n||n>=TOPIC||!s[n]) return 0;
    char first[TOPIC];
    memcpy(first,s,n);first[n]=0;
    if (IS(first,"is","are","am","was","were","can","do","does","did","will","has","have",
           "may","must","i","we","there","that","this","it's","so","ok","okay","well","just",
           "say","give","write","describe","find","help","show","imagine","let's","let")) return 0;
    const char *rest=s+n;
    for (;;) {
        if (begins(rest," is ")||begins(rest," are ")||begins(rest," can ")||
            begins(rest," cannot ")||begins(rest," can't ")||begins(rest," = ")||
            begins(rest," means ")||begins(rest," lives in ")) return 1;
        if (!*rest||(!isdigit((unsigned char)rest[1])&&
            !(isupper((unsigned char)rest[1])&&isupper((unsigned char)*s)))) return 0;
        rest+=1+strcspn(rest+1," ");
    }
}

static int can_teach(const char *s) {
    /* A deliberately taught question/answer pair can contain a literal '?'. */
    if (begins(s,"teach ")&&strstr(s," = ")) return 1;
    if (strchr(s,'?')||strstr(s,"？")||strstr(s,"؟")) return 0;
    if (begins(s,"remember: ")||begins(s,"answer: ")||begins(s,"forget ")) return 1;
    if (question_words(s)) return 0;
    if (begins(s,"remember ")||IS(s,"yes","no")) return 1;
    char line[MC_INPUT];
    if (strlen(s)>=sizeof line) return 0;
    strcpy(line,s);
    char *part=line;
    while (*part) {
        char *end=strpbrk(part,".;!");
        while (end && end[1] && end[1]!=' ') end=strpbrk(end+1,".;!");
        if (end) *end=0;
        if (!declaration(trim(part))) return 0;
        if (!end) break;
        part=trim(end+1);
    }
    return 1;
}

static const char *social(pulse *p,const char *q) {
    if (IS(q,"hi","hello","hey","yo","good morning","good afternoon","good evening")) {
        for (int i=0;i<MC_SLOTS;i++) {
            const mc_item *it=&p->memory.items[i];
            if (it->kind==MC_FACT&&!strcasecmp(it->key,"my name")) {
                printf("Hi, ");clean_print(it->value);return "! What's on your mind?";
            }
        }
        return "Hi! What's on your mind?";
    }
    if (IS(q,"how are you","how are u","how r u","how r you","how are you doing","how you doing",
           "how are u doing","how r u doing","how you doin","how are things","how's everything",
           "how's it going","hows it going","how is it going","how have you been","how do you feel",
           "how are you feeling","how's your day","what's up","whats up","what is up","sup",
           "are you okay","are you ok"))
        return "I'm here and ready to help. How are you doing?";
    if (IS(q,"and you","what about you","how about you","you","and u","wbu"))
        return "I'm ready to chat. What's on your mind?";
    if (IS(q,"who are you","who are u","what are you","what is your name","what's your name",
           "what is your real name","who you are","what you are","what do you know about yourself",
           "whats your name","what do i call you","introduce yourself","describe yourself",
           "tell me about you","tell me about yourself","more about yourself","more about you","about yourself",
           "a bit about yourself","a little about yourself","something about yourself","about you","about u",
           "about urself","who is pulse","what is pulse","are you an ai","are you human"))
        return "I'm Pulse, an offline assistant running on this device. I can answer from your notes, check calculations and read short passages.";
    if (IS(q,"where do you live","where are you from","where are you","how old are you","what is your age",
           "who is your best friend","about your family","about your school","about your childhood",
           "what's your job","what is your job","where do you work","what did you do yesterday",
           "do you go to school","where did you go to school","about your life","about your day"))
        return "I'm software running on this device. I don't have a personal life, a hometown or a school.";
    if (IS(q,"what are you doing","what is you doing","what you doing","what are u doing",
           "what you are doing","what you're doing","what is this doing","what are you currently doing",
           "what r u doing","what are you up to","what you up to","what u doing","wyd",
           "what are you working on","what are you thinking","what are you thinking about"))
        return "I'm reading your message and replying here on your device. What would you like to talk about?";
    if (IS(q,"what can you do","what do you do","what you do","what you can do","how can you help","how can you help me",
           "what can you help me with","what are your capabilities","what else can you do",
           "what can u do","what can you do for me","what do you do for me","help"))
        return "I can do math, remember things you teach me and answer questions about a passage. Try asking “What is 15% of 240?”";
    if (IS(q,"can you help","can you help me","i need help","are you there","are you working",
           "can we talk","can we chat","can you chat","talk to me","can you talk to me",
           "i want to talk","i want to chat","i want to talk to you","i just want to chat","let's chat","let's talk"))
        return "I'm here. What's on your mind?";
    const char *state=begins(q,"i am ")?q+5:begins(q,"i'm ")?q+4:begins(q,"im ")?q+3:q;
    if (begins(state,"feeling ")) state+=8;
    const char *const positive[]={"good","great","fine","pretty good","doing well","doing good","happy","well",NULL};
    for (int i=0;positive[i];i++) {
        if (!begins(state,positive[i])) continue;
        const char *end=state+strlen(positive[i]);
        if (!*end) return "Glad to hear it. What would you like to talk about?";
        if (strchr(" ,.!?",*end) && IS(end+strspn(end," ,.!?"),"and you","what about you","how about you","wbu","and u"))
            return "Glad to hear it. I'm ready to chat. What's on your mind?";
    }
    if (IS(state,"bored","what should we talk about","give me a topic"))
        return "If you had a free day to learn one new skill, what would you pick?";
    if (IS(state,"sad","tired","lonely","stressed","not okay","not great","not good"))
        return "I'm sorry to hear that. Want to tell me what's going on?";
    /* A single capitalized word may be a name or a mood. Acknowledge
       the introduction without assigning it to the user's profile. */
    if (state!=q && isupper((unsigned char)*state) && !strchr(state,' '))
        return "Hi! What would you like to talk about?";
    if (IS(q,"do you save my questions","are you saving my questions","why are you saving my questions",
           "do you save my messages","will you remember this","do you remember our conversations"))
        return p->temporary?"This chat is temporary. Its memory disappears when you quit.":
            "I learn word patterns locally. Questions don't become facts. Check /memory and /facts, or start pulse --temporary for an unsaved chat.";
    if (IS(q,"how do you work","how do you learn","can you learn","are you learning","how do you remember things",
           "are you learning from me","can you learn from me","how do i teach you","do you have memory"))
        return p->temporary?"I'm using temporary memory. What you teach me here goes away when you quit.":
            "I learn from your wording locally. You can check saved notes with /memory and observations with /facts. Use /correct to teach me an answer.";
    if (IS(q,"are you online","can you browse the web","can you search the internet","are you connected to the internet",
           "do you have internet access","can you access the internet","are you offline","why are you offline",
           "what is the weather today","what's the weather","what is the weather","what the weather is like"))
        return "I work offline. I can check a passage you paste here, but I can't look up live information.";
    if (IS(q,"thanks","thank you","thanks a lot","thank you so much","thanks so much","that helps"))
        return "You're welcome!";
    if (IS(q,"give me an example","show me an example","like what","such as","tell me more","what else"))
        return "Try telling me “My keys are in the bag.” Then ask “Where are my keys?” or type /memory to see what I kept.";
    if (IS(q,"can i trust you","are you always right","do you make mistakes","do you make things up"))
        return "I can make mistakes. Use /why to check what I used, and verify important answers against a source.";
    if (IS(q,"ok","okay","cool","nice","got it","alright")) return "What would you like to do next?";
    if (IS(q,"bye","goodbye","good night","see you","see you later")) return "See you next time.";
    return NULL;
}

/* A conversational topic only lasts in this process. Never promote
   "I want to talk about ..." to a persistent personal goal. */
static int discussion(pulse *p,char *s) {
    static const char *const topics[]={"let's talk about","lets talk about","i want to talk about",
        "can we talk about","i'd like to talk about","let's discuss","i want to discuss",
        "i'm learning","i am learning","i need help with","help me with",NULL};
    char *topic=skip(s,topics);
    if (topic!=s && *topic && strlen(topic)<TOPIC) {
        strcpy(p->chat_topic,topic);
        printf("What part of %s would you like to start with?\n",topic);
    } else if (*p->chat_topic && IS(s,"tell me more","more","i don't know","not sure","the basics","anything")) {
        printf("Let's start with %s. What do you already know, and what would you like to figure out?\n",p->chat_topic);
        p->chat_topic[0]=0;
    } else {
        p->chat_topic[0]=0;
        return 0;
    }
    mc_new(&p->session);
    strcpy(p->evidence,"I used the topic you mentioned in this chat.");
    return 1;
}

enum chat_intent conversation(pulse *p,const char *s,char prompt[LINE]) {
    static const char *const greeting[]={"good morning","good afternoon","good evening","hello","hi","hey","yo",NULL};
    static const char *const address[]={"there","pulse",NULL};
    static const char *const polite[]={"please","pls","what can you tell me","can you please","could you please","would you please",
        "can you","could you","would you","i want you to","i want to know","i was wondering","i wonder",
        "i'd like to know","do you know","tell me","is it true that","is it true",NULL};
    static const char *const suffix[]={" right now"," at the moment"," at this moment"," today"," now"," rn"," pulse"," please"," thanks",NULL};
    char line[LINE];
    normalize(line,s);
    char *q=skip(line,greeting);
    int greeted=q!=line;
    if (greeted||begins(q,"pulse ")||begins(q,"pulse,")) q=skip(q,address);
    if (!*q && greeted) {strcpy(line,"hi");q=line;}
    char *start=q;
    /* Strip wrappers for understanding only. A request such as "can you
       tell me my name is ..." must never become a declaration. */
    while (*q) {
        char *next=skip(q,polite);
        if (next==q||!*next) break;
        q=next;
    }
    if (q!=start && begins(q,"if ")) q+=3;
    if (discussion(p,q)) return REPLIED;
    static const char prefix[]="tell me ";
    const size_t qlen=strlen(q);
    if (IS(q,"do you remember me","what about me","about me","what do you know about me","what can you remember about me"))
        strcpy(prompt,"what do you know about me");
    else if (IS(q,"what can you remember","what have you saved","what do you remember so far"))
        strcpy(prompt,"what do you remember");
    else if (q!=start&&begins(q,"about ")&&qlen<=LINE-sizeof prefix) {
        /* Reserve the terminating byte. If the prefix cannot fit, keep q intact. */
        memcpy(prompt,prefix,sizeof prefix-1);
        memcpy(prompt+sizeof prefix-1,q,qlen+1);
    } else strcpy(prompt,q);
    const char *answer=social(p,q);
    if (!answer && q!=start) answer=social(p,start);
    for (int pass=0;pass<3&&!answer;pass++) {
        size_t len=strlen(q);
        int i=0;
        for (;suffix[i];i++) {
            size_t n=strlen(suffix[i]);
            if (len<=n||strcasecmp(q+len-n,suffix[i])) continue;
            len-=n;
            while (len && strchr(" ,!?",q[len-1])) len--;
            q[len]=0;
            break;
        }
        if (!suffix[i]) break;
        answer=social(p,q);
        if (!answer && q!=start) answer=social(p,start);
    }
    if (!answer && (begins(q,"i feel ")||begins(q,"i'm feeling ")||begins(q,"i am feeling ")))
        answer="What's been making you feel that way?";
    if (!answer && (begins(q,"write ")||begins(q,"a story")||begins(q,"a joke")||begins(q,"make up ")))
        answer=p->core?"Free writing is disabled in core mode.":
            "For creative writing, try /generate followed by your request. That mode can invent details.";
    if (answer) {
        puts(answer);
        mc_new(&p->session);
        strcpy(p->evidence,"Built-in conversation reply based on Pulse's local features.");
        return REPLIED;
    }
    if (greeted&&q==start&&!p->review&&begins(prompt,"my name is ")&&!strchr(s,'?')&&can_teach(prompt)) return TEACH;
    if (p->review||greeted||q!=line||!can_teach(s)) return ASK;
    strcpy(prompt,s);
    return TEACH;
}
