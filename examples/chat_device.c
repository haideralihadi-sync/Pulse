#include "pulse_chat.h"

/* A microcontroller can keep all three objects in static storage. Provide
   your own input loop and output device. The core needs no OS or heap. */
static mc_memory memory;
static mc_session session;
static mc_reply reply;

const char *handle_message(const char *line) {
    if (!mc_chat(&memory,&session,line,&reply)) return "Invalid message.";
    return reply.text; /* valid until the next call */
}

int main(void) {
    handle_message("Pip is a bird. A bird can fly.");
    mc_new(&session); /* forget only the conversation context */
    handle_message("What can Pip do?");
    if (reply.type!=MC_REASON) return 1;
    handle_message("Ride 2 = 9. Ride 4 = 15. Ride 6 = 21.");
    handle_message("What is Ride 10?");
    return reply.type==MC_INFER?0:2;
}
